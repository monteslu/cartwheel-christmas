// Elf Toyworks never draws without a program: the release cart, loaded unseeded as a player's host loads it, played
// with a pad through the title, the join, the ready card, a night on each layout in turn (Cosy Start, Busy Belts,
// Sleigh Eve) to its results, with the graphics preset switched through every one of them and back each way during
// the nights (High -> Very Low -> High -> Low -> High -> Medium -> High -> Ultra -> High), on GL and on WebGPU. It
// fails when the engine's list of states with no program (cw.three.missing_states) is not empty at any look, when the
// cart's log reports a missing program, or when the red band of the engine's banner shows across the top of a frame.
// The nights are short (WS_SECS=45) so the run stays a few minutes.
//
//   node tests/workshop-programs.mjs [--gpu gl|webgpu|gl,webgpu] [--cart <app>]
//   node tests/workshop-programs.mjs --control
//       the control: builds workshop_progctl, the same game from a copy of the program table with one line taken out
//       (out/progctl/programs/workshop_progctl.txt), and runs the same play on GL; it must fail.
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const control = argv.includes('--control');
if (control && !process.env.WS_PROGCTL_BUILT) {
  // the control cart: the table's lines for the workshop's lacquered wood (drawn on every station) left out
  const dir = join(ROOT, 'out/progctl/programs');
  mkdirSync(dir, { recursive: true });
  const src = readFileSync(join(ROOT, 'games/workshop/programs/workshop.txt'), 'utf8');
  const lines = src.split('\n');
  // every light count of it (three.c draws a light count with the smallest program that covers it)
  const DROP = lines.filter((l) => l.startsWith('physical+map+vcol+rep+shadow+cc+'));
  if (!DROP.length) { console.error('FAIL control: the table has no physical+map+vcol+rep+shadow+cc line to take out'); process.exit(1); }
  writeFileSync(join(dir, 'workshop_progctl.txt'), lines.filter((l) => !DROP.includes(l)).join('\n').replace(/^# closure:.*$/m, '') + '\n# closure: off\n');
  const run = (cmd, args, env = {}) => {
    const r = spawnSync(cmd, args, { cwd: ROOT, stdio: 'inherit', env: { ...process.env, ...env } });
    if (r.status !== 0) { console.error(`FAIL control: ${cmd} ${args.join(' ')} exited ${r.status}`); process.exit(1); }
  };
  run('node', [join(ROOT, 'deps/cartwheel-sdk/linux-x64/tools/programs.mjs'), '--table', join(dir, 'workshop_progctl.txt')]);
  const tree = join(ROOT, 'build/cart-wgpu');
  run('cmake', ['-B', tree, `-DWS_PROGRAMS_CONTROL=${join(dir, 'workshop_progctl.txt')}`]);
  try { run('ninja', ['-C', tree, 'workshop_progctl']); } finally { spawnSync('cmake', ['-B', tree, '-UWS_PROGRAMS_CONTROL'], { cwd: ROOT, stdio: 'ignore' }); }
  console.log(`control: left out ${DROP.length} line(s): ${DROP[0]} ...`);
  process.env.WS_PROGCTL_BUILT = '1';
}
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'workshop-programs', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

const app = control ? 'workshop_progctl' : argv.includes('--cart') ? argv[argv.indexOf('--cart') + 1] : 'workshop';
const PRESETS = ['high', 'verylow', 'high', 'low', 'high', 'medium', 'high', 'ultra', 'high'];
// the player: Start and confirm through the menus, ready on the card, then stands and watches the helpers work (and
// wanders a little); after the results, grab on to the next night. game.state = mode * 10 + the night's state.
const script = `(() => {
  let n = 0, nights = 0, lastMode = -1, presetAt = 0, pi = 0, seen = new Set(), bad = [];
  const PRESETS = ${JSON.stringify(PRESETS)};
  return (f, h, t) => {
    n++;
    const st = f['game.state'], mode = Math.floor(st / 10), scr = f['shell.screen'];
    const miss = String(f['cw.three.missing_states'] || '').replace(/\\0/g, '').trim();
    if (miss) for (const l of miss.split('\\n')) if (l && !bad.includes(l)) bad.push(l);
    if (lastMode === 3 && mode !== 3) nights++;
    lastMode = mode;
    let port = {}, commands;
    if (scr === 3 && mode === 2) {
      seen.add('night' + f['game.night']);
      if (n % 40 < 10) port = { left: true }; else if (n % 40 < 20) port = { up: true };
      if (n - presetAt > 200) { presetAt = n; pi = (pi + 1) % PRESETS.length; commands = ['quality ' + PRESETS[pi]]; seen.add(PRESETS[pi]); }
    } else if (scr === 3 && mode === 3) {
      seen.add('results' + f['game.night']);
      if (n % 12 === 0) port = { south: true };
    } else if (n % 12 === 6) port = n % 24 === 6 && scr !== 3 ? { start: true } : { south: true };
    const stop = nights >= 3 || bad.length > 0;
    return { ports: [port], hold: 2, commands, stop, shot: n % 600 === 0, result: { nights, seen: [...seen], bad } };
  };
})()`;

function bannerIn(png) {
  const img = readImage(png); // (in JS: the job may run where ImageMagick is not installed)
  const rows = Math.max(1, Math.round(img.h * 0.05));
  let r = 0, g = 0, b = 0, n = 0;
  for (let y = 0; y < rows; y++) for (let x = 0; x < img.w; x += 4) { const i = (y * img.w + x) * 4; r += img.rgba[i], g += img.rgba[i + 1], b += img.rgba[i + 2], n++; }
  return r / n > 110 && g / n < 50 && b / n < 50;
}

let failed = 0;
for (const gpu of control ? ['gl'] : gpusArg(process.argv)) {
  const session = `workshop-programs-${process.pid}-${gpu}`;
  const shots = join(ROOT, `out/workshop-programs/${app}-${gpu}`);
  rmSync(shots, { recursive: true, force: true });
  mkdirSync(shots, { recursive: true });
  await call('loadMedia', { platform: 'wasmcart', path: cartPath(app), gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: 'env WS_SECS=45' }, session);
  try {
    let up = false;
    for (let k = 0; k < 20 && !up; k++) {
      await call('frame', { op: 'step', frames: 60 }, session);
      up = await call('wasm', { op: 'read', name: 'game.state' }, session).then(() => true, () => false);
    }
    if (!up) throw new Error('the game never started (no game.state after 1200 frames)');
    const fields = ['game.state', 'game.night', 'shell.screen', 'cw.three.missing_states'];
    const r = await call('input', { op: 'policy', script, fields, every: 2, maxFrames: 30000, shots: { dir: shots, end: true } }, session, { timeoutMs: 2400000 });
    const res = r.result || {};
    const log = await call('frame', { op: 'cartLog' }, session).catch(() => null);
    const lines = (Array.isArray(log) ? log : (log && (log.lines || log.log)) || []).map(String).filter((s) => /no program|not drawn|missing state/i.test(s));
    const bannerShots = (r.shots || []).map((s) => (typeof s === 'string' ? s : s.path)).filter(bannerIn);
    const visited = (res.seen || []).sort().join(' ');
    const problems = [];
    if ((res.bad || []).length) problems.push(`states with no program: ${res.bad.join(', ')}`);
    if (lines.length) problems.push(`the log: ${lines.slice(0, 4).join(' | ')}`);
    if (bannerShots.length) problems.push(`the banner in ${bannerShots.length} frame(s): ${bannerShots[0]}`);
    if (!control && !(res.nights >= 3)) problems.push(`only ${res.nights} of 3 nights worked to the results (${r.framesRun} frames, saw ${visited})`);
    if (problems.length) { failed++; console.log(`${control ? 'ok   control (a table line taken out) fails as it must:' : 'FAIL workshop programs'} ${app} ${gpu}: ${problems.join('; ')}`); }
    else console.log(`${control ? 'FAIL control:' : 'ok  '} workshop programs ${app} ${gpu}: ${r.framesRun} frames, no missing program (saw ${visited})`);
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
if (control) rmSync(cartPath('workshop_progctl'), { force: true });
if (control) process.exit(failed ? 0 : 1);
process.exit(failed ? 1 : 0);
