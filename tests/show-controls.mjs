// Settings, Show controls (the engine's row, cw_shell_desc.prompts_setting) in each game that shows its controls
// during play: the game's self-playing cart, seeded, with one person, through romdev. The pause menu is opened in
// play, then Settings, then the row ("shell.item" says the menu stands on it), and the row is turned Off (left) or
// left On (right); then play goes on to a frame where the reminder shows. Both runs press on the same frames, so
// their pictures are the same but for the reminder. Must hold for each game and backend:
//   - play goes on where it was (opening Settings in play once ended Twinkle Tree's night: the picture had no reminder);
//   - by default the reminder shows (shell.prompts 1 before anything is pressed);
//   - with the row Off, the picture differs from the On one where the reminder stands, and nowhere else (so every
//     other prompt, and the world, is as it was);
//   - the choice is saved: the cart closed and loaded again still has the row as it was left (Off and On both).
// The control in every run: two runs with the row On, which the same comparison must call a failure (no reminder went).
//
//   node tests/show-controls.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/show-controls] [game ...]
import { copyFileSync, mkdirSync, rmSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'show-controls', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const VALUED = new Set(['--gpu', '--out']);
const out = resolve(ROOT, argv.includes('--out') ? argv[argv.indexOf('--out') + 1] : 'out/show-controls');
mkdirSync(out, { recursive: true });
const named = argv.filter((a, i) => !a.startsWith('--') && !VALUED.has(argv[i - 1]));

// open: the frame Start is pressed; pause: rows of the pause menu over Settings; after: presses once play goes on
// ([frames after, button]); look: frames after play goes on that the picture is taken; box: where the reminder is, in
// a 1920x1080 picture [x0, y0, x1, y1]. Elf Toyworks has no reminder (its prompts ask for something now): no row.
const GAMES = {
  carols: { env: 'CAROLS_SONG=0 CAROLS_PEOPLE=1', open: 120, pause: 1, look: 90, box: [0, 900, 1920, 1080] },
  elfbowl: { env: 'ELFBOWL_SEATS=p,c0 ELFBOWL_SKIP_SETUP=1', open: 120, pause: 3, after: [[20, 'south']], look: 120, box: [300, 980, 1620, 1070] },
  gingerbread: { env: 'GB_SEED=3', open: 420, pause: 1, look: 60, box: [0, 900, 700, 1080] },
  ornaments: { env: 'ORN_PLAYERS=1 ORN_SEED=3', open: 300, pause: 1, look: 60, box: [200, 960, 1200, 1080] },
  sledrace: { env: 'SLED_PLAYERS=1 SLED_HILL=0 SLED_SEED=3', open: 440, pause: 1, look: 60, box: [300, 940, 1620, 1080] },
  sleigh: { env: 'SLEIGH_SEATS=p,c0 SLEIGH_STREET=0 SLEIGH_AUTOSTREET=1', open: 200, pause: 3, look: 30, box: [200, 940, 1720, 1080] },
  snowball: { env: 'SNOWBALL_SEATS=p,c0,c0,c0 SNOWBALL_SEED=11', open: 250, pause: 2, look: 40, box: [100, 300, 1000, 900] },
  train: { env: 'TRAIN_PLAYERS=1 TRAIN_LEVEL=0 TRAIN_SEED=3', open: 360, pause: 1, look: 60, box: [200, 980, 1720, 1080] },
};
const PLAY = 3, SETTINGS = 5, ROW = 6; /* cw_shell_screen; the row's place: after Graphics, Music, Effects, Text size, Text background and Controls */

let n = 0;
async function run(game, gpu, dir, name) {
  const g = GAMES[game], cart = cartPath(`${game}_auto`);
  const fresh = join(dirname(cart), `show-controls-${process.pid}-${++n}-${game}.wasc`);
  copyFileSync(cart, fresh);
  let session = `show-controls-${process.pid}-${n}-${game}-${gpu}`;
  const load = (seed) => call('loadMedia', { platform: 'wasmcart', path: fresh, gpuPower: 'low-power', wgpu: gpu === 'webgpu', ...seed, firstCommand: `env ${g.env}` }, session);
  const read = async (f) => { const r = await call('wasm', { op: 'read', name: f }, session); const v = r.value ?? r.values ?? r; return Array.isArray(v) ? v[0] : v; };
  let frame = 1;
  const to = async (f, presses = []) => {
    const timeline = presses.map(([at, b]) => ({ frame: at, buttons: [b], until: at + 3 }));
    if (timeline.length) await call('input', { op: 'timeline', timeline, untilFrame: f }, session, { timeoutMs: 900000 });
    else if (f > frame) await call('frame', { op: 'step', frames: f - frame }, session, { timeoutMs: 900000 });
    frame = f;
  };
  const expect = async (f, want, what) => { const v = await read(f); if (v !== want) throw new Error(`${what}: ${f} is ${v}, not ${want}`); };
  const shot = async (tag) => {
    const file = join(out, `${game}-${gpu}-${name}-${tag}.png`);
    await call('frame', { op: 'screenshot', path: file }, session);
    return file;
  };
  try {
    await load({ deterministicSeed: 1 });
    await to(60);
    await expect('shell.prompts', 1, 'the default');
    await to(g.open - 1);
    await expect('shell.screen', PLAY, 'in play');
    // Start, down to Settings, in, down to the row, left (Off) or right (On stays)
    let t = g.open;
    const presses = [], tap = (b) => { presses.push([t, b]); t += 12; };
    tap('start'), t += 20;
    for (let i = 0; i < g.pause; i++) tap('down');
    tap('south'), t += 10;
    for (let i = 0; i < ROW; i++) tap('down');
    tap(dir);
    await to(t, presses);
    await expect('shell.screen', SETTINGS, 'the pause menu to Settings');
    await expect('shell.item', ROW, 'down to Show controls');
    await expect('shell.prompts', dir === 'left' ? 0 : 1, `the row after ${dir}`);
    await shot('settings');
    // back to the pause menu, back to play
    const back = [[t + 2, 'east'], [t + 24, 'start']];
    await to(t + 60, back);
    await expect('shell.screen', PLAY, 'back to play');
    const from = frame;
    await to(from + g.look, (g.after || []).map(([at, b]) => [from + at, b]));
    const pic = await shot('play');
    // closed and loaded again, as a player's host loads it (a seeded cart starts from no save): the choice was saved
    await call('host', { op: 'shutdown' }, session);
    session += '-again';
    const again = await load({});
    if (!again.saveRestored) throw new Error('romdev restored no save');
    frame = 1;
    await to(20);
    await expect('shell.prompts', dir === 'left' ? 0 : 1, 'saved, after the cart is loaded again');
    return pic;
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
    rmSync(fresh, { force: true });
  }
}

// what is wrong between the picture with the row On and the one with it Off, or '' (and what differed)
function judge(a, b, box) {
  const A = readImage(a), B = readImage(b);
  if (A.w !== B.w || A.h !== B.h) return { problem: 'pictures of two sizes' };
  const k = A.w / 1920;
  let inside = 0, outside = 0, where = [1e9, 1e9, -1, -1];
  for (let y = 0; y < A.h; y++) for (let x = 0; x < A.w; x++) {
    const i = (y * A.w + x) * 4;
    if (Math.max(Math.abs(A.rgba[i] - B.rgba[i]), Math.abs(A.rgba[i + 1] - B.rgba[i + 1]), Math.abs(A.rgba[i + 2] - B.rgba[i + 2])) < 12) continue;
    where = [Math.min(where[0], x / k), Math.min(where[1], y / k), Math.max(where[2], x / k), Math.max(where[3], y / k)].map(Math.round);
    if (x >= box[0] * k && y >= box[1] * k && x < box[2] * k && y < box[3] * k) inside++; else outside++;
  }
  const problem = inside < 400 * k * k ? `the reminder still shows (${inside} pixels differ where it stands)` : outside > 100 * k * k ? `${outside} pixels differ away from the reminder` : '';
  return { problem, text: `${inside} pixels gone in [${where}], ${outside} changed elsewhere` };
}

let failed = 0;
for (const gpu of gpusArg()) for (const game of named.length ? named : Object.keys(GAMES)) {
  try {
    const on = await run(game, gpu, 'right', 'on'), off = await run(game, gpu, 'left', 'off'), on2 = await run(game, gpu, 'right', 'control');
    const j = judge(on, off, GAMES[game].box), c = judge(on, on2, GAMES[game].box);
    if (j.problem) { failed++; console.log(`FAIL ${game} ${gpu}: ${j.problem} (${j.text})`); }
    else console.log(`ok   ${game} ${gpu}: Off hides the reminder and nothing else (${j.text}), the choice kept over a load`);
    if (c.problem) console.log(`ok   ${game} ${gpu} control (On both times) fails as it must: ${c.problem}`);
    else { failed++; console.log(`FAIL ${game} ${gpu} control: the row left On passed (${c.text})`); }
  } catch (e) { failed++; console.log(`FAIL ${game} ${gpu}: ${e.message}`); }
}
process.exit(failed ? 1 : 0);
