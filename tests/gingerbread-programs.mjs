// Gingerbread Builders never draws without a program: the release cart, loaded unseeded as a player's host loads it,
// played with a pad through the title, the join, the mode card (Contest, then a second run Together), the round card
// and a round to the judges, with the graphics preset switched through every one of them and back each way during the
// round (High -> Very Low -> High -> Low -> High -> Medium -> High -> Ultra -> High), on GL and on WebGPU. It fails
// when the engine's list of states with no program (cw.three.missing_states) is not empty at any look, when the cart's
// log reports a missing program, or when the red band of the engine's banner shows across the top of a frame.
//
//   node tests/gingerbread-programs.mjs [--gpu gl|webgpu|gl,webgpu] [--cart <app>]
//   node tests/gingerbread-programs.mjs --control
//       the control: builds gingerbread_progctl, the same game from a copy of the program table with one line taken
//       out, and runs the same play on GL; it must fail.
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync, existsSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const control = argv.includes('--control');
if (control && !process.env.GB_PROGCTL_BUILT) {
  // the control cart: one state the game draws everywhere (the gingerbread pieces, instanced and normal mapped) left out
  const dir = join(ROOT, 'out/progctl-gb/programs');
  mkdirSync(dir, { recursive: true });
  const src = readFileSync(join(ROOT, 'games/gingerbread/programs/gingerbread.txt'), 'utf8');
  const lines = src.split('\n');
  const DROP = lines.find((l) => /^standard\+map\+rep\+instbig\+nmap\+/.test(l));
  if (!DROP) { console.error('FAIL control: the table has no gingerbread piece line to take out'); process.exit(1); }
  const shaders = join(ROOT, 'games/gingerbread/shaders');
  if (existsSync(shaders)) { mkdirSync(join(ROOT, 'out/progctl-gb/shaders'), { recursive: true }); for (const f of readdirSync(shaders)) copyFileSync(join(shaders, f), join(ROOT, 'out/progctl-gb/shaders', f)); }
  writeFileSync(join(dir, 'gingerbread_progctl.txt'), lines.filter((l) => l !== DROP).join('\n').replace(/^# closure:.*$/m, '') + '\n# closure: off\n');
  const run = (cmd, args, env = {}) => {
    const r = spawnSync(cmd, args, { cwd: ROOT, stdio: 'inherit', env: { ...process.env, ...env } });
    if (r.status !== 0) { console.error(`FAIL control: ${cmd} ${args.join(' ')} exited ${r.status}`); process.exit(1); }
  };
  run('node', [join(ROOT, 'deps/cartwheel-sdk/linux-x64/tools/programs.mjs'), '--table', join(dir, 'gingerbread_progctl.txt')]);
  const tree = join(ROOT, 'build/cart-wgpu');
  run('cmake', ['-B', tree, `-DGB_PROGRAMS_CONTROL=${join(dir, 'gingerbread_progctl.txt')}`]);
  try { run('ninja', ['-C', tree, 'gingerbread_progctl']); } finally { spawnSync('cmake', ['-B', tree, '-UGB_PROGRAMS_CONTROL'], { cwd: ROOT, stdio: 'ignore' }); }
  process.env.GB_PROGCTL_BUILT = '1';
}
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'gingerbread-programs', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

const app = control ? 'gingerbread_progctl' : argv.includes('--cart') ? argv[argv.indexOf('--cart') + 1] : 'gingerbread';
const PRESETS = ['high', 'verylow', 'high', 'low', 'high', 'medium', 'high', 'ultra', 'high'];
// the player: Start and confirm through the menus, the mode it wants on the mode card, Go on the round card; in play it
// steers a little and drops; the run ends when the judges have been to every house of round one
const script = (mode) => `(() => {
  let n = 0, pi = 0, presetAt = 0, seen = new Set(), bad = [], judged = 0, lastPh = -1;
  const PRESETS = ${JSON.stringify(PRESETS)};
  return (f, h, t) => {
    n++;
    const ph = f['gb.phase'], st = f['gb.state'], scr = f['shell.screen'];
    const miss = String(f['cw.three.missing_states'] || '').replace(/\\0/g, '').trim();
    if (miss) for (const l of miss.split('\\n')) if (l && !bad.includes(l)) bad.push(l);
    if (lastPh === 3 && ph !== 3) judged = 1;
    lastPh = ph;
    let port = {}, commands;
    if (scr === 3 && ph === 2) {
      seen.add('play' + f['gb.mode']);
      if (st === 1) port = n % 30 < 10 ? { left: true } : n % 30 < 20 ? { right: true } : { south: true };
      if (st === 1 && n - presetAt > 200) { presetAt = n; pi = (pi + 1) % PRESETS.length; commands = ['quality ' + PRESETS[pi]]; seen.add(PRESETS[pi]); }
    } else if (scr === 3 && ph === 3) seen.add('judge');
    else if (scr === 3 && ph === 0) { if (f['gb.pick'] !== ${mode}) { if (n % 12 === 0) port = { right: true }; } else if (n % 12 === 6) port = { south: true }; }
    else if (scr === 3 && ph === 1) { if (n % 12 === 6) port = { south: true }; }
    else if (n % 12 === 6) port = n % 24 === 6 && scr !== 2 ? { start: true } : (scr === 2 ? (n % 48 === 6 ? { start: true } : { south: true }) : { start: true });
    const stop = judged || bad.length > 0;
    return { ports: [port], hold: 2, commands, stop, shot: n % 600 === 0, result: { judged, seen: [...seen], bad } };
  };
})()`;

// the banner: a band of the engine's red (about #8e1010) right across the top of the frame (the top 5%, averaged)
function bannerIn(png) {
  const img = readImage(png);
  let r = 0, g = 0, b = 0, n = 0;
  for (let y = 0; y < Math.floor(img.h * 0.05); y++) for (let x = 0; x < img.w; x += 4) { const i = (y * img.w + x) * 4; r += img.rgba[i], g += img.rgba[i + 1], b += img.rgba[i + 2], n++; }
  return r / n > 110 && g / n < 50 && b / n < 50;
}

let failed = 0;
for (const gpu of control ? ['gl'] : gpusArg(process.argv))
  for (const mode of control ? [0] : [0, 1]) {
    const session = `gingerbread-programs-${process.pid}-${gpu}-${mode}`;
    const shots = join(ROOT, `out/gingerbread-programs/${app}-${gpu}-${mode}`);
    mkdirSync(shots, { recursive: true });
    await call('loadMedia', { platform: 'wasmcart', path: cartPath(app), gpuPower: 'low-power', wgpu: gpu === 'webgpu' }, session);
    try {
      let up = false;
      for (let k = 0; k < 20 && !up; k++) {
        await call('frame', { op: 'step', frames: 60 }, session);
        up = await call('wasm', { op: 'read', name: 'gb.phase' }, session).then(() => true, () => false);
      }
      if (!up) throw new Error('the game never started (no gb.phase after 1200 frames)');
      const fields = ['gb.phase', 'gb.state', 'gb.mode', 'gb.pick', 'shell.screen', 'cw.three.missing_states'];
      const r = await call('input', { op: 'policy', script: script(mode), fields, every: 2, maxFrames: 30000, shots: { dir: shots, end: true } }, session, { timeoutMs: 2400000 });
      const res = r.result || {};
      const log = await call('frame', { op: 'cartLog' }, session).catch(() => null);
      const lines = (Array.isArray(log) ? log : (log && (log.lines || log.log)) || []).map(String).filter((s) => /no program|not drawn|missing state/i.test(s));
      const bannerShots = (r.shots || []).map((s) => (typeof s === 'string' ? s : s.path)).filter(bannerIn);
      const visited = (res.seen || []).sort().join(' ');
      const problems = [];
      if ((res.bad || []).length) problems.push(`states with no program: ${res.bad.join(', ')}`);
      if (lines.length) problems.push(`the log: ${lines.slice(0, 4).join(' | ')}`);
      if (bannerShots.length) problems.push(`the banner in ${bannerShots.length} frame(s): ${bannerShots[0]}`);
      if (!control && !res.judged) problems.push(`the round never reached its judges (${r.framesRun} frames, saw ${visited})`);
      if (problems.length) { failed++; console.log(`${control ? 'ok   control (a table line taken out) fails as it must:' : 'FAIL gingerbread programs'} ${app} ${gpu} mode ${mode}: ${problems.join('; ')}`); }
      else console.log(`${control ? 'FAIL control:' : 'ok  '} gingerbread programs ${app} ${gpu} mode ${mode}: ${r.framesRun} frames, no missing program (saw ${visited})`);
    } finally {
      await call('host', { op: 'shutdown' }, session).catch(() => {});
    }
  }
if (control) rmSync(cartPath('gingerbread_progctl'), { force: true });
if (control) process.exit(failed ? 0 : 1);
process.exit(failed ? 1 : 0);
