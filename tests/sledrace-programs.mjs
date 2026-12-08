// Sled Dash never draws without a program: the release cart, loaded unseeded as a player's host loads it, played with a
// pad through the title, the join, the hill picker and the sled pick at the line, a race on each hill in turn (Cocoa
// Bend, Pinewood Run, Lantern Ridge) to the podium after each, with the graphics preset switched through every one of
// them and back each way during the races (High -> Very Low -> High -> Low -> High -> Medium -> High -> Ultra -> High),
// on GL and on WebGPU. It fails when the engine's list of states with no program (cw.three.missing_states) is not
// empty at any look, when the cart's log reports a missing program, or when the red band of the engine's banner shows
// across the top of a frame.
//
//   node tests/sledrace-programs.mjs [--gpu gl|webgpu|gl,webgpu] [--cart <app>]
//   node tests/sledrace-programs.mjs --control
//       the control: builds sledrace_progctl, the same game from a copy of the program table with one line taken out
//       (out/progctl/programs/sledrace_progctl.txt, regenerated), and runs the same play on GL; it must fail.
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const control = argv.includes('--control');
if (control && !process.env.SLED_PROGCTL_BUILT) {
  // the control cart: one state the game draws everywhere (the instanced Blender props on the lane side) left out
  // (out/progctl/programs beside a copy of the game's shaders, so the table finds its extensions as the real one does)
  const dir = join(ROOT, 'out/progctl/programs');
  mkdirSync(join(ROOT, 'out/progctl/shaders'), { recursive: true });
  mkdirSync(dir, { recursive: true });
  for (const f of ['snowcap.mjs', 'sparkle.mjs']) copyFileSync(join(ROOT, 'games/sledrace/shaders', f), join(ROOT, 'out/progctl/shaders', f));
  const DROP = 'standard+vcol+instbig+senv+l0001+xcsm_plain';
  const src = readFileSync(join(ROOT, 'games/sledrace/programs/sledrace.txt'), 'utf8');
  if (!src.split('\n').includes(DROP)) { console.error(`FAIL control: the table has no line ${DROP} to take out`); process.exit(1); }
  writeFileSync(join(dir, 'sledrace_progctl.txt'), src.split('\n').filter((l) => l !== DROP).join('\n').replace(/^# closure:.*$/m, '') + '\n# closure: off\n');
  const run = (cmd, args, env = {}) => {
    const r = spawnSync(cmd, args, { cwd: ROOT, stdio: 'inherit', env: { ...process.env, ...env } });
    if (r.status !== 0) { console.error(`FAIL control: ${cmd} ${args.join(' ')} exited ${r.status}`); process.exit(1); }
  };
  run('node', [join(ROOT, 'deps/cartwheel-sdk/linux-x64/tools/programs.mjs'), '--table', join(dir, 'sledrace_progctl.txt')]);
  const tree = join(ROOT, 'build/cart-wgpu');
  run('cmake', ['-B', tree, `-DSLED_PROGRAMS_CONTROL=${join(dir, 'sledrace_progctl.txt')}`]);
  try { run('ninja', ['-C', tree, 'sledrace_progctl']); } finally { spawnSync('cmake', ['-B', tree, '-USLED_PROGRAMS_CONTROL'], { cwd: ROOT, stdio: 'ignore' }); }
  copyFileSync(join(dir, 'sledrace_progctl.txt'), join(dir, 'sledrace_progctl.txt.used'));
  process.env.SLED_PROGCTL_BUILT = '1';
}
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sledrace-programs', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

const app = control ? 'sledrace_progctl' : argv.includes('--cart') ? argv[argv.indexOf('--cart') + 1] : 'sledrace';
const PRESETS = ['high', 'verylow', 'high', 'low', 'high', 'medium', 'high', 'ultra', 'high'];
// the player: Start and confirm through the menus, steps right on the picker to the hill it wants, ready at the line,
// the push off held through GO, then the steering help steers; after the podium, confirm on to the next hill
const script = `(() => {
  let n = 0, hill = 0, lastPh = -1, presetAt = 0, pi = 0, seen = new Set(), bad = [], banner = 0;
  const PRESETS = ${JSON.stringify(PRESETS)};
  return (f, h, t) => {
    n++;
    const ph = f['sled.phase'], st = f['sled.state'];
    const miss = String(f['cw.three.missing_states'] || '').replace(/\\0/g, '').trim();
    if (miss) for (const l of miss.split('\\n')) if (l && !bad.includes(l)) bad.push(l);
    if (lastPh === 3 && ph !== 3) hill++;
    lastPh = ph;
    let port = {}, commands;
    if (ph === 2) {
      seen.add('race' + f['sled.hill']);
      if (st === 1 || (st === 2 && f['sled.time'] < 1)) port = { south: true };
      if (st === 2 && n - presetAt > 220) { presetAt = n; pi = (pi + 1) % PRESETS.length; commands = ['quality ' + PRESETS[pi]]; seen.add(PRESETS[pi]); }
    } else if (ph === 3) {
      seen.add('podium' + f['sled.hill']);
      if (f['sled.results_t'] > 240 && n % 12 === 0) port = { south: true };
    } else if (ph === 0 && f['sled.pick'] !== hill % 3) {
      if (n % 12 === 0) port = { right: true };
    } else if (n % 12 === 6) port = n % 24 === 6 && !seen.has("race0") && ph !== 1 ? { start: true } : { south: true }; // Start only on the title and the join (in the line-up it pauses)
    const stop = hill >= 3 || bad.length > 0;
    return { ports: [port], hold: 2, commands, stop, shot: n % 600 === 0, result: { hill, seen: [...seen], bad } };
  };
})()`;

// the banner: a band of the engine's red (about #8e1010) right across the top of the frame
function bannerIn(png) {
  const r = spawnSync('convert', [png, '-crop', '100%x5%+0+0', '+repage', '-scale', '1x1!', '-format', '%[fx:int(255*r)] %[fx:int(255*g)] %[fx:int(255*b)]', 'info:'], { encoding: 'utf8' });
  const [R, G, B] = r.stdout.trim().split(/\s+/).map(Number);
  return R > 110 && G < 50 && B < 50;
}

let failed = 0;
for (const gpu of control ? ['gl'] : gpusArg(process.argv)) {
  const session = `sledrace-programs-${process.pid}-${gpu}`;
  const shots = join(ROOT, `out/sledrace-programs/${app}-${gpu}`);
  mkdirSync(shots, { recursive: true });
  // unseeded: the host's own clock and the cart's own warm-up, as a player's host loads it
  await call('loadMedia', { platform: 'wasmcart', path: cartPath(app), gpuPower: 'low-power', wgpu: gpu === 'webgpu' }, session);
  try {
    // an unseeded load warms up under its loading screen first: the game's debug fields appear when it starts
    let up = false;
    for (let k = 0; k < 20 && !up; k++) {
      await call('frame', { op: 'step', frames: 60 }, session);
      up = await call('wasm', { op: 'read', name: 'sled.phase' }, session).then(() => true, () => false);
    }
    if (!up) throw new Error('the game never started (no sled.phase after 1200 frames)');
    const fields = ['sled.phase', 'sled.state', 'sled.time', 'sled.hill', 'sled.pick', 'sled.results_t', 'cw.three.missing_states'];
    const r = await call('input', { op: 'policy', script, fields, every: 2, maxFrames: 40000, shots: { dir: shots, end: true } }, session, { timeoutMs: 2400000 });
    const res = r.result || {};
    const log = await call('frame', { op: 'cartLog' }, session).catch(() => null);
    const lines = (Array.isArray(log) ? log : (log && (log.lines || log.log)) || []).map(String).filter((s) => /no program|not drawn|missing state/i.test(s));
    const bannerShots = (r.shots || []).map((s) => (typeof s === 'string' ? s : s.path)).filter(bannerIn);
    const visited = (res.seen || []).sort().join(' ');
    const problems = [];
    if ((res.bad || []).length) problems.push(`states with no program: ${res.bad.join(', ')}`);
    if (lines.length) problems.push(`the log: ${lines.slice(0, 4).join(' | ')}`);
    if (bannerShots.length) problems.push(`the banner in ${bannerShots.length} frame(s): ${bannerShots[0]}`);
    if (!control && !(res.hill >= 3)) problems.push(`only ${res.hill} of 3 hills raced to the podium (${r.framesRun} frames, saw ${visited})`);
    if (problems.length) { failed++; console.log(`${control ? 'ok   control (a table line taken out) fails as it must:' : 'FAIL sledrace programs'} ${app} ${gpu}: ${problems.join('; ')}`); }
    else console.log(`${control ? 'FAIL control:' : 'ok  '} sledrace programs ${app} ${gpu}: ${r.framesRun} frames, no missing program (saw ${visited})`);
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
// the control passes when its play fails; its cart is taken away (no survey or smoke run should find it)
if (control) rmSync(cartPath('sledrace_progctl'), { force: true });
if (control) process.exit(failed ? 0 : 1);
process.exit(failed ? 1 : 0);
