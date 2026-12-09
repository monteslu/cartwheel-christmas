// Twinkle Tree never draws without a program: the release cart, loaded unseeded as a player's host loads it, played
// with a pad through the title and the join into a night (the hook moved, ornaments dropped and swapped), with the
// graphics preset switched through every one of them and back each way (High -> Very Low -> High -> Low -> High ->
// Medium -> High -> Ultra -> High), on to the night's results, on GL and on WebGPU; then a second run with four
// people. It fails when the engine's list of states with no program (cw.three.missing_states) is not empty at any
// look, when the cart's log reports a missing program, or when the red band of the engine's banner shows across the
// top of a frame.
//
//   node tests/ornaments-programs.mjs [--gpu gl|webgpu|gl,webgpu] [--cart <app>]
//   node tests/ornaments-programs.mjs --control
//       the control: builds ornaments_progctl, the same game from a copy of the program table with one line taken out
//       (out/progctl/programs/ornaments_progctl.txt, regenerated), and runs the same play on GL; it must fail.
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const control = argv.includes('--control');
if (control && !process.env.ORN_PROGCTL_BUILT) {
  const dir = join(ROOT, 'out/progctl-orn/programs');
  mkdirSync(dir, { recursive: true });
  const src = readFileSync(join(ROOT, 'games/ornaments/programs/ornaments.txt'), 'utf8');
  // one state every frame of the room draws: the ornaments' instanced glass (the first physical instanced state)
  const DROP = src.split('\n').find((l) => /^physical\+.*inst.*vcol|^physical\+vcol.*inst/.test(l)) || src.split('\n').find((l) => /^physical\+/.test(l));
  if (!DROP) { console.error('FAIL control: the table has no physical state to take out'); process.exit(1); }
  writeFileSync(join(dir, 'ornaments_progctl.txt'), src.split('\n').filter((l) => l !== DROP && !l.startsWith('# closure')).join('\n') + '\n# closure: off\n');
  console.log(`control: the table without ${DROP}`);
  const run = (cmd, args, env = {}) => {
    const r = spawnSync(cmd, args, { cwd: ROOT, stdio: 'inherit', env: { ...process.env, ...env } });
    if (r.status !== 0) { console.error(`FAIL control: ${cmd} ${args.join(' ')} exited ${r.status}`); process.exit(1); }
  };
  run('node', [join(ROOT, 'deps/cartwheel-sdk/linux-x64/tools/programs.mjs'), '--table', join(dir, 'ornaments_progctl.txt')]);
  const tree = join(ROOT, 'build/cart-wgpu');
  run('cmake', ['-B', tree, `-DORN_PROGRAMS_CONTROL=${join(dir, 'ornaments_progctl.txt')}`]);
  try { run('ninja', ['-C', tree, 'ornaments_progctl']); } finally { spawnSync('cmake', ['-B', tree, '-UORN_PROGRAMS_CONTROL'], { cwd: ROOT, stdio: 'ignore' }); }
  process.env.ORN_PROGCTL_BUILT = '1';
}
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ornaments-programs', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

const app = control ? 'ornaments_progctl' : argv.includes('--cart') ? argv[argv.indexOf('--cart') + 1] : 'ornaments';
const PRESETS = ['high', 'verylow', 'high', 'low', 'high', 'medium', 'high', 'ultra', 'high'];
// the player: Start and confirm through the menus (the other pads join too), then in the night the hook moved and an
// ornament dropped or swapped every few looks, the preset switched now and then; at the results, on to the next night
const script = (players) => `(() => {
  let n = 0, presetAt = 0, pi = 0, seen = new Set(), bad = [], results = 0, lastPh = -1;
  const PRESETS = ${JSON.stringify(PRESETS)};
  return (f, h, t) => {
    n++;
    const ph = f['orn.phase'], st = f['orn.state'], scr = f['shell.screen'];
    const miss = String(f['cw.three.missing_states'] || '').replace(/\\0/g, '').trim();
    if (miss) for (const l of miss.split('\\n')) if (l && !bad.includes(l)) bad.push(l);
    if (lastPh === 2 && ph !== 2) results++;
    lastPh = ph;
    let ports = [{}], commands;
    for (let k = 1; k < ${players}; k++) ports.push({});
    if (scr === 3 && ph === 1) {
      seen.add('night' + f['orn.night']);
      if (st === 1) {
        const b = n % 9 === 0 ? 'south' : n % 9 === 3 ? (n % 18 < 9 ? 'left' : 'right') : n % 27 === 6 ? 'west' : null;
        if (b) for (let k = 0; k < ${players}; k++) ports[k] = { [b]: true };
        if (n - presetAt > 220 && pi < PRESETS.length - 1) { presetAt = n; pi++; commands = ['quality ' + PRESETS[pi]]; seen.add(PRESETS[pi]); }
      }
    } else if (scr === 3 && ph === 2) {
      seen.add('results' + f['orn.night']);
      if (f['orn.results_t'] > 120 && n % 12 === 0) ports[0] = { south: true };
    } else if (scr === 2) {
      if (n % 12 === 6) for (let k = 0; k < ${players}; k++) ports[k] = { south: true };
      if (n % 24 === 18) ports[0] = { start: true };
    } else if (n % 12 === 6) ports[0] = { start: true };
    const stop = results >= 1 && pi >= PRESETS.length - 1 || bad.length > 0;
    return { ports, hold: 2, commands, stop, shot: n % 300 === 0, result: { results, seen: [...seen], bad, pi } };
  };
})()`;

// the banner: a band of the engine's red (about #8e1010) right across the top 5% of the frame (its mean colour)
function bannerIn(png) {
  const img = readImage(png), rows = Math.max(1, Math.round(img.h * 0.05));
  let R = 0, G = 0, B = 0;
  for (let y = 0; y < rows; y++) for (let x = 0; x < img.w; x++) { const i = (y * img.w + x) * 4; R += img.rgba[i], G += img.rgba[i + 1], B += img.rgba[i + 2]; }
  const n = rows * img.w;
  return R / n > 110 && G / n < 50 && B / n < 50;
}

let failed = 0;
for (const gpu of control ? ['gl'] : gpusArg(process.argv))
  for (const players of control ? [1] : [1, 4]) {
    const session = `ornaments-programs-${process.pid}-${gpu}-${players}`;
    const shots = join(ROOT, `out/ornaments-programs/${app}-${gpu}-${players}`);
    rmSync(shots, { recursive: true, force: true });
    mkdirSync(shots, { recursive: true });
    await call('loadMedia', { platform: 'wasmcart', path: cartPath(app), gpuPower: 'low-power', wgpu: gpu === 'webgpu' }, session);
    try {
      let up = false;
      for (let k = 0; k < 20 && !up; k++) {
        await call('frame', { op: 'step', frames: 60 }, session);
        up = await call('wasm', { op: 'read', name: 'orn.phase' }, session).then(() => true, () => false);
      }
      if (!up) throw new Error('the game never started (no orn.phase after 1200 frames)');
      const fields = ['orn.phase', 'orn.state', 'orn.night', 'orn.results_t', 'shell.screen', 'cw.three.missing_states'];
      const r = await call('input', { op: 'policy', script: script(players), fields, every: 2, maxFrames: 30000, shots: { dir: shots, end: true } }, session, { timeoutMs: 2400000 });
      const res = r.result || {};
      const log = await call('frame', { op: 'cartLog' }, session).catch(() => null);
      const lines = (Array.isArray(log) ? log : (log && (log.lines || log.log)) || []).map(String).filter((s) => /no program|not drawn|missing state/i.test(s));
      const bannerShots = (r.shots || []).map((s) => (typeof s === 'string' ? s : s.path)).filter(bannerIn);
      const visited = (res.seen || []).sort().join(' ');
      const problems = [];
      if ((res.bad || []).length) problems.push(`states with no program: ${res.bad.join(', ')}`);
      if (lines.length) problems.push(`the log: ${lines.slice(0, 4).join(' | ')}`);
      if (bannerShots.length) problems.push(`the banner in ${bannerShots.length} frame(s): ${bannerShots[0]}`);
      if (!control && !(res.results >= 1 && res.pi >= PRESETS.length - 1)) problems.push(`the play did not reach a night's results with every preset (${r.framesRun} frames, saw ${visited})`);
      if (problems.length) { failed++; console.log(`${control ? 'ok   control (a table line taken out) fails as it must:' : 'FAIL ornaments programs'} ${app} ${gpu} ${players}p: ${problems.join('; ')}`); }
      else console.log(`${control ? 'FAIL control:' : 'ok  '} ornaments programs ${app} ${gpu} ${players}p: ${r.framesRun} frames, no missing program (saw ${visited})`);
    } finally {
      await call('host', { op: 'shutdown' }, session).catch(() => {});
    }
  }
if (control) rmSync(cartPath('ornaments_progctl'), { force: true });
if (control) process.exit(failed ? 0 : 1);
process.exit(failed ? 1 : 0);
