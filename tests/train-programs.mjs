// Tinsel Tracks never draws without a program: the release cart, loaded unseeded as a player's host loads it, played
// with a pad through the title, the join and the map, then a round on each of the six stops in turn (a player who walks
// to the gold tile and lays the piece shown, the whistle held to hurry), to the round's end after each, with the
// graphics preset switched through every one and back each way during the rounds, on GL and on WebGPU. It fails when
// the engine's list of states with no program (cw.three.missing_states) is not empty at any look, when the cart's log
// reports a missing program, or when the red band of the engine's banner shows across the top of a frame.
//
//   node tests/train-programs.mjs [--gpu gl|webgpu|gl,webgpu] [--cart <app>]
//   node tests/train-programs.mjs --control
//       the control: builds train_progctl, the same game from a copy of the program table with one line taken out
//       (out/progctl/programs/train_progctl.txt, regenerated), and runs the same play on GL; it must fail.
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const control = argv.includes('--control');
if (control && !process.env.TRAIN_PROGCTL_BUILT) {
  // the control cart: one state the game draws everywhere (the land: the snow with its vertex colours and the sparkle)
  // left out (out/progctl/programs beside a copy of the game's shaders, so the table finds its extensions as the real one does)
  const dir = join(ROOT, 'out/progctl/programs');
  mkdirSync(join(ROOT, 'out/progctl/shaders'), { recursive: true });
  mkdirSync(dir, { recursive: true });
  for (const f of ['sparkle.mjs']) copyFileSync(join(ROOT, 'games/train/shaders', f), join(ROOT, 'out/progctl/shaders', f));
  const DROP = process.env.TRAIN_DROP || 'standard+map+vcol+rep+nmap+senv+l0001+xcsm_plain_sparkle';
  if (!DROP.trim()) { console.error('FAIL control: TRAIN_DROP is empty (no line to take out)'); process.exit(1); }
  const src = readFileSync(join(ROOT, 'games/train/programs/train.txt'), 'utf8');
  if (!src.split('\n').includes(DROP)) { console.error(`FAIL control: the table has no line ${DROP} to take out`); process.exit(1); }
  writeFileSync(join(dir, 'train_progctl.txt'), src.split('\n').filter((l) => l !== DROP).join('\n').replace(/^# closure:.*$/m, '') + '\n# closure: off\n');
  const run = (cmd, args, env = {}) => {
    const r = spawnSync(cmd, args, { cwd: ROOT, stdio: 'inherit', env: { ...process.env, ...env } });
    if (r.status !== 0) { console.error(`FAIL control: ${cmd} ${args.join(' ')} exited ${r.status}`); process.exit(1); }
  };
  run('node', [join(ROOT, 'deps/cartwheel-sdk/linux-x64/tools/programs.mjs'), '--table', join(dir, 'train_progctl.txt')]);
  const tree = join(ROOT, 'build/cart-wgpu');
  run('cmake', ['-B', tree, `-DTRAIN_PROGRAMS_CONTROL=${join(dir, 'train_progctl.txt')}`]);
  try { run('ninja', ['-C', tree, 'train_progctl']); } finally { spawnSync('cmake', ['-B', tree, '-UTRAIN_PROGRAMS_CONTROL'], { cwd: ROOT, stdio: 'ignore' }); }
  copyFileSync(join(dir, 'train_progctl.txt'), join(dir, 'train_progctl.txt.used'));
  process.env.TRAIN_PROGCTL_BUILT = '1';
}
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'train-programs', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

const app = control ? 'train_progctl' : argv.includes('--cart') ? argv[argv.indexOf('--cart') + 1] : 'train';
const PRESETS = ['high', 'verylow', 'high', 'low', 'high', 'medium', 'high', 'ultra', 'high'];
// the player: Start and confirm through the menus and the map, then in a round walks to the gold tile and lays the piece
// it shows (the whistle held, to hurry); at the round's end confirms on to the next stop
const script = `(() => {
  let n = 0, rounds = 0, lastPh = -1, presetAt = 0, pi = 0, seen = new Set(), bad = [];
  const PRESETS = ${JSON.stringify(PRESETS)};
  return (f, h, t) => {
    n++;
    const ph = f['train.phase'], st = f['train.state'];
    const miss = String(f['cw.three.missing_states'] || '').replace(/\\0/g, '').trim();
    if (miss) for (const l of miss.split('\\n')) if (l && !bad.includes(l)) bad.push(l);
    if (lastPh === 2 && ph !== 2) rounds++;
    lastPh = ph;
    let port = {}, commands;
    if (ph === 1) {
      seen.add('stop' + f['train.level']);
      const cur = f['train.cursor'], cc = f['train.cue_c'], cr = f['train.cue_r'];
      port = { north: true };
      if (cc >= 0 && n % 4 === 0) {
        if (cur[0] < cc) port.right = true; else if (cur[0] > cc) port.left = true;
        else if (cur[1] < cr) port.down = true; else if (cur[1] > cr) port.up = true;
        else port.south = true;
      }
      if (st === 1 && n - presetAt > 260) { presetAt = n; pi = (pi + 1) % PRESETS.length; commands = ['quality ' + PRESETS[pi]]; seen.add(PRESETS[pi]); }
    } else if (ph === 2) {
      seen.add('end' + f['train.level']);
      if (n % 40 === 0) port = { south: true };
    } else if (n % 12 === 6) port = n % 24 === 6 && ph === 3 ? { start: true } : { south: true };
    const stop = rounds >= 6 || bad.length > 0;
    return { ports: [port], hold: 2, commands, stop, shot: n % 600 === 0, result: { rounds, seen: [...seen], bad } };
  };
})()`;

/* the banner: a band of the engine's red (about #8e1010) right across the top 5% of the frame (read in JS: no image
 * tool needed on the host that runs it) */
function bannerIn(png) {
  const img = readImage(png);
  const rows = Math.max(1, Math.floor(img.h * 0.05));
  let R = 0, G = 0, B = 0, n = 0;
  for (let y = 0; y < rows; y++) for (let x = 0; x < img.w; x += 4) { const i = (y * img.w + x) * 4; R += img.rgba[i], G += img.rgba[i + 1], B += img.rgba[i + 2], n++; }
  R /= n, G /= n, B /= n;
  return R > 110 && G < 50 && B < 50;
}

let failed = 0;
for (const gpu of control ? ['gl'] : gpusArg(process.argv)) {
  const session = `train-programs-${process.pid}-${gpu}`;
  const shots = join(ROOT, `out/train-programs/${app}-${gpu}`);
  mkdirSync(shots, { recursive: true });
  // unseeded: the host's own clock and the cart's own warm-up, as a player's host loads it
  await call('loadMedia', { platform: 'wasmcart', path: cartPath(app), gpuPower: 'low-power', wgpu: gpu === 'webgpu' }, session);
  try {
    // an unseeded load warms up under its loading screen first: the game's debug fields appear when it starts
    let up = false;
    for (let k = 0; k < 20 && !up; k++) {
      await call('frame', { op: 'step', frames: 60 }, session);
      up = await call('wasm', { op: 'read', name: 'train.phase' }, session).then(() => true, () => false);
    }
    if (!up) throw new Error('the game never started (no train.phase after 1200 frames)');
    const fields = ['train.phase', 'train.state', 'train.level', 'train.cursor', 'train.cue_c', 'train.cue_r', 'cw.three.missing_states'];
    const r = await call('input', { op: 'policy', script, fields, every: 2, maxFrames: 60000, shots: { dir: shots, end: true } }, session, { timeoutMs: 2400000 });
    const res = r.result || {};
    const log = await call('frame', { op: 'cartLog' }, session).catch(() => null);
    const lines = (Array.isArray(log) ? log : (log && (log.lines || log.log)) || []).map(String).filter((s) => /no program|not drawn|missing state/i.test(s));
    const bannerShots = (r.shots || []).map((s) => (typeof s === 'string' ? s : s.path)).filter(bannerIn);
    const visited = (res.seen || []).sort().join(' ');
    const problems = [];
    if ((res.bad || []).length) problems.push(`states with no program: ${res.bad.join(', ')}`);
    if (lines.length) problems.push(`the log: ${lines.slice(0, 4).join(' | ')}`);
    if (bannerShots.length) problems.push(`the banner in ${bannerShots.length} frame(s): ${bannerShots[0]}`);
    if (!control && !(res.rounds >= 6)) problems.push(`only ${res.rounds} of 6 stops played to the end (${r.framesRun} frames, saw ${visited})`);
    if (problems.length) { failed++; console.log(`${control ? 'ok   control (a table line taken out) fails as it must:' : 'FAIL train programs'} ${app} ${gpu}: ${problems.join('; ')}`); }
    else console.log(`${control ? 'FAIL control:' : 'ok  '} train programs ${app} ${gpu}: ${r.framesRun} frames, no missing program (saw ${visited})`);
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
// the control passes when its play fails; its cart is taken away (no survey or smoke run should find it)
if (control) rmSync(cartPath('train_progctl'), { force: true });
if (control) process.exit(failed ? 0 : 1);
process.exit(failed ? 1 : 0);
