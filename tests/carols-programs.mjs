// Lantern Choir never draws without a program and builds nothing on the GPU after its loading screen: the release cart,
// loaded unseeded as a player's host loads it, played with a pad from the title (Start, the join, a carol picked, the
// carol sung through the pad to its results, the next carol picked and sung) with the graphics preset switched through
// every one and back while singing (High -> Very Low -> High -> Low -> High -> Medium -> High -> Ultra -> High), on GL
// and on WebGPU. It fails when:
//   - the engine's list of states with no program (cw.three.missing_states) is not empty at any look, or the red band
//     of the engine's banner shows across the top of a frame;
//   - the cart asked its host for a program, shader module or pipeline with no loading screen up (cn.builds_late,
//     src/builds.c counts them where the call is made).
//
//   node tests/carols-programs.mjs [--gpu gl|webgpu|gl,webgpu] [--default]   (--default: no preset switched, Auto)
//   node tests/carols-programs.mjs --control
//       two controls, which must both fail: the warm-up's last step left out (CAROLS_WARM_SKIP=1: the presets and the
//       shadow casters not drawn under the loading screen, so the preset switches build in play), and the game built
//       from its program table with one line taken out (carols_progctl, built here), which must show a missing program.
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const control = argv.includes('--control');
if (control && !process.env.CAROLS_PROGCTL_BUILT) {
  const dir = join(ROOT, 'out/progctl/programs');
  mkdirSync(dir, { recursive: true });
  const src = readFileSync(join(ROOT, 'games/carols/programs/carols.txt'), 'utf8').split('\n');
  /* the states the houses' walls draw with: the commonest material on screen */
  const drop = src.filter((l) => /^standard\+fog\+l\d+\+xcluster_csm(_plain)?$/.test(l));
  if (!drop.length) { console.error('FAIL control: no house-wall state in the table to take out'); process.exit(1); }
  writeFileSync(join(dir, 'carols_progctl.txt'), src.filter((l) => !drop.includes(l)).join('\n').replace(/^# closure:.*$/m, '') + '\n# closure: off\n');
  const run = (cmd, args) => {
    const r = spawnSync(cmd, args, { cwd: ROOT, stdio: 'inherit' });
    if (r.status !== 0) { console.error(`FAIL control: ${cmd} ${args.join(' ')} exited ${r.status}`); process.exit(1); }
  };
  run('node', [join(ROOT, 'deps/cartwheel-sdk/linux-x64/tools/programs.mjs'), '--table', join(dir, 'carols_progctl.txt')]);
  const tree = join(ROOT, 'build/cart-wgpu');
  run('cmake', ['-B', tree, `-DCAROLS_PROGRAMS_TABLE=${join(dir, 'carols_progctl.txt')}`]);
  try { run('ninja', ['-C', tree, 'carols']); copyFileSync(cartPath('carols'), join(ROOT, 'out/progctl/carols_progctl.wasc')); }
  finally { spawnSync('cmake', ['-B', tree, '-UCAROLS_PROGRAMS_TABLE'], { cwd: ROOT, stdio: 'ignore' }); spawnSync('ninja', ['-C', tree, 'carols'], { cwd: ROOT, stdio: 'ignore' }); }
  process.env.CAROLS_PROGCTL_BUILT = '1';
}
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'carols-programs', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

/* --default: the graphics left on the game's own setting (Auto), no preset switched (the pre-merge run) */
const PRESETS = argv.includes('--default') ? [] : ['high', 'verylow', 'high', 'low', 'high', 'medium', 'high', 'ultra', 'high'];
/* the player: through the menus with Start and confirm, then sings: presses sing (or ring on a bell) as each note
 * reaches the ring; on the results, confirm on; two carols */
const script = `(() => {
  let n = 0, carols = 0, lastPh = -1, presetAt = 0, pi = 0, bad = [], seen = new Set(), wait = 0, btn = 'south', lastY = -1;
  const PRESETS = ${JSON.stringify(PRESETS)};
  return (f) => {
    n++;
    const ph = f['cn.phase'];
    const miss = String(f['cw.three.missing_states'] || '').replace(/\\0/g, '').trim();
    if (miss) for (const l of miss.split('\\n')) if (l && !bad.includes(l)) bad.push(l);
    if (lastPh === 3 && ph !== 3) carols++;
    lastPh = ph;
    let port = {}, commands;
    const screen = f['shell.screen'];
    if (ph === 2 && f['cn.live_ms'] > -100) {
      seen.add('sing' + f['cn.song']);
      const y = f['cue.y'][0], ring = f['cue.ring_y'][0], kind = f['cue.kind'][0];
      if (wait > 0 && --wait === 0) port[btn] = true;
      else if ((kind === 1 || kind === 2) && y >= ring - 8 && y !== lastY) { lastY = y; btn = kind === 2 ? 'west' : 'south'; wait = 1; }
      if (PRESETS.length && n - presetAt > 420) { presetAt = n; pi = (pi + 1) % PRESETS.length; commands = ['quality ' + PRESETS[pi]]; seen.add(PRESETS[pi]); }
    } else if (ph === 3) {
      seen.add('results');
      if (n % 30 === 0) port = { south: true };
    } else if (n % 20 === 10) port = screen === 2 ? { start: true } : { south: true }; /* the join screen starts with Start; the title, the pick: confirm */
    return { ports: [port], hold: 1, commands, stop: carols >= 2 || bad.length > 0, shot: n % 900 === 0, result: { carols, seen: [...seen], bad } };
  };
})()`;

/* the banner: a band of the engine's red (about #8e1010) right across the top 5% of the frame */
function bannerIn(png) {
  const img = readImage(png);
  const rows = Math.max(1, Math.floor(img.h * 0.05));
  let R = 0, G = 0, B = 0, n = 0;
  for (let y = 0; y < rows; y++) for (let x = 0; x < img.w; x += 4) { const i = (y * img.w + x) * 4; R += img.rgba[i], G += img.rgba[i + 1], B += img.rgba[i + 2], n++; }
  R /= n, G /= n, B /= n;
  return R > 110 && G < 50 && B < 50;
}

async function run(gpu, { path, env, tag }) {
  const session = `carols-programs-${process.pid}-${gpu}-${tag}`;
  const shots = join(ROOT, `out/carols-programs/${tag}-${gpu}`);
  rmSync(shots, { recursive: true, force: true });
  mkdirSync(shots, { recursive: true });
  /* a copy of the cart under a name of its own: romdev keeps a save by the cart's path */
  const copy = join(ROOT, `out/carols-programs/${tag}-${gpu}.wasc`);
  copyFileSync(path, copy);
  await call('loadMedia', { platform: 'wasmcart', path: copy, gpuPower: 'low-power', wgpu: gpu === 'webgpu', ...(env ? { firstCommand: `env ${env}` } : {}) }, session);
  try {
    let up = false;
    for (let k = 0; k < 20 && !up; k++) {
      await call('frame', { op: 'step', frames: 60 }, session);
      up = await call('wasm', { op: 'read', name: 'cn.phase' }, session).then(() => true, () => false);
    }
    if (!up) throw new Error('the game never started (no cn.phase after 1200 frames)');
    const fields = ['cn.phase', 'cn.song', 'cn.live_ms', 'shell.screen', 'cue.y', 'cue.ring_y', 'cue.kind', 'cw.three.missing_states'];
    const r = await call('input', { op: 'policy', script, fields, every: 1, maxFrames: 30000, shots: { dir: shots, end: true } }, session, { timeoutMs: 3600000 });
    const res = r.result || {};
    const late = await call('wasm', { op: 'read', name: 'cn.builds_late' }, session).then((x) => x.value ?? x, () => -1);
    const log = await call('wasm', { op: 'read', name: 'cn.builds_log' }, session).then((x) => String(x.value ?? x.decoded ?? '').replace(/\0/g, ''), () => '');
    const banners = (r.shots || []).map((s) => (typeof s === 'string' ? s : s.path)).filter(bannerIn);
    const problems = [];
    if ((res.bad || []).length) problems.push(`states with no program: ${res.bad.join(', ')}`);
    if (banners.length) problems.push(`the banner in ${banners.length} frame(s): ${banners[0]}`);
    if (late !== 0) problems.push(`${late} build(s) after loading: ${log.split('\n').filter((l) => / - /.test(l)).slice(-4).join(' | ')}`);
    return { problems, carols: res.carols, seen: (res.seen || []).sort().join(' '), frames: r.framesRun };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
    rmSync(copy, { force: true });
  }
}

let failed = 0;
if (!control) {
  for (const gpu of gpusArg(process.argv)) {
    const r = await run(gpu, { path: cartPath('carols'), tag: 'release' });
    if (!(r.carols >= 2)) r.problems.push(`only ${r.carols} of 2 carols sung to the results (${r.frames} frames, saw ${r.seen})`);
    if (r.problems.length) { failed++; console.log(`FAIL carols programs ${gpu}: ${r.problems.join('; ')}`); }
    else console.log(`ok   carols programs ${gpu}: ${r.frames} frames, 2 carols, no missing program, nothing built after loading (saw ${r.seen})`);
  }
} else {
  const a = await run('gl', { path: cartPath('carols'), env: 'CAROLS_WARM_SKIP=1', tag: 'warmskip' });
  const b = await run('gl', { path: join(ROOT, 'out/progctl/carols_progctl.wasc'), tag: 'progctl' });
  const aBuilds = a.problems.some((p) => /after loading/.test(p)), bMissing = b.problems.some((p) => /no program|banner/.test(p));
  console.log(`${aBuilds ? 'ok  ' : 'FAIL'} control (warm-up skipped): ${aBuilds ? 'fails as it must: ' + a.problems.join('; ').slice(0, 300) : 'passed'} (${a.frames} frames, ${a.carols} carols, saw ${a.seen})`);
  console.log(`${bMissing ? 'ok  ' : 'FAIL'} control (a table line taken out): ${bMissing ? 'fails as it must: ' + b.problems.join('; ').slice(0, 300) : 'passed'}`);
  if (!aBuilds || !bMissing) failed++;
  rmSync(join(ROOT, 'out/progctl'), { recursive: true, force: true });
}
process.exit(failed ? 1 : 0);
