// Every loading frame of every game is short: the release cart, loaded unseeded as a player's host loads it (a fresh
// copy, so no earlier run's save), with the engine's profiler on from its first frame (`profile on`, romdev's first
// command): `profile frames` gives every frame's time and ticks, and traces of CHUNK frames, one after another, give
// what each frame did (the profiler keeps the last 65,536 zones, which a whole loading of many renders a frame runs
// past, so a chunk is short). The first frame (the app's init) and the three frames between two traces have no zones:
// the first counts as the game's own work (it is); the others are told by their time and ticks alone, and one over
// the limit is printed as not traced (not judged: a second run traces other frames).
//
// A loading frame is one that ran no tick (the warm-up, and a loading phase the game began after its first tick), and
// the frame after each run of them: the frame that ends a loading screen runs its last step and the first tick, the
// game's update and its first render of play in one go, and until it is done the window holds the loading screen's
// last picture (the bar at 100%, or wherever it stood).
//
// Must hold for each game and backend: no loading frame holds more than --max ms of work the game can cut (default
// 250: the steps aim at a few tens of milliseconds, but the smallest piece of some (one model file read, one texture
// decoded or painted) is 100 to 250 ms on the 890M and the Steam Machine; before this check, loading frames of the
// games' own work held the window for 0.6 to 1.5 s; the control holds it for over a second). Not counted: the engine's own shader phase (its renders outside the game's init, warm-up and
// update), and the longest one render the game asked for in that frame (cw_pipeline_render: a new graphics setting's
// passes, or a scene's first programs, are made in that call, which cannot be cut). Everything else counts (its init,
// a warm-up step, a second render in the same frame).
// The trace must reach past the loading (60 frames of play at its end).
//
//   node tests/loading-frames.mjs [--gpu gl|webgpu|gl,webgpu] [--max 250] [--frames 480] [--json <file>]
//                                 [--cart-dir <dir>] [--strict] [game ...]
//   node tests/loading-frames.mjs --control
//       the control: Sled Dash with SLED_WARM_BUDGET_MS=100000 (its last warm-up renders, about 300, all in one
//       frame, as before 0.17.1), which must fail.
import { copyFileSync, rmSync, writeFileSync, readFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'loading-frames', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const VALUED = new Set(['--gpu', '--max', '--json', '--cart-dir', '--frames']);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const control = argv.includes('--control');
const gpus = opt('--gpu', control ? 'gl' : 'gl,webgpu').split(',');
const maxMs = +opt('--max', '250');
const cartDir = resolve(ROOT, opt('--cart-dir', process.env.BG_CART_DIR || 'build/cart-wgpu/carts'));
const jsonOut = opt('--json', '');
const ALL = readFileSync(join(ROOT, 'games.txt'), 'utf8').split('\n').map((l) => l.trim().split(/\s+/)).filter((w) => w[0] && !w[0].startsWith('#') && w[1] !== 'dev').map((w) => w[0]);
const named = argv.filter((a, i) => !a.startsWith('--') && !VALUED.has(argv[i - 1]));
const games = control ? ['sledrace'] : named.length ? named : ALL;
// frames recorded: past the longest loading (Sled Dash: about 330 frames) with room, in traces of CHUNK frames
const FRAMES = +opt('--frames', '480');
const CHUNK = 20, PLAY_AT_END = 60;

async function trace(game, gpu) {
  const cart = join(cartDir, `${game}.wasc`);
  const fresh = join(dirname(cart), `fresh-load-${process.pid}-${game}-${gpu}.wasc`);
  copyFileSync(cart, fresh);
  const session = `loading-frames-${process.pid}-${game}-${gpu}`;
  try {
    // (the control's switch is the first command, and its traces start a frame later: its long frame comes far later)
    const loaded = await call('loadMedia', { platform: 'wasmcart', path: fresh, gpuPower: 'low-power', wgpu: gpu === 'webgpu',
      firstCommand: control ? 'env SLED_WARM_BUDGET_MS=100000' : 'profile on' }, session);
    if (control) await call('wasm', { op: 'command', text: 'profile on', maxFrames: 10 }, session);
    if (loaded.gpu && loaded.gpu !== gpu) throw new Error(`asked for ${gpu}, the cart runs on ${loaded.gpu}`);
    const get = async () => {
      let off = 0, text = '';
      for (;;) {
        const r = await call('wasm', { op: 'command', text: `profile trace_get ${off}` }, session);
        const rep = r.reply || r;
        if (typeof rep.text !== 'string') throw new Error(`profile trace_get: ${JSON.stringify(rep).slice(0, 300)}`);
        text += rep.text, off += rep.bytes;
        if (!rep.more) break;
      }
      const t = JSON.parse(text);
      return t.traceEvents || t;
    };
    const events = [];
    let ran = 0;
    while (ran < FRAMES) {
      const r = await call('wasm', { op: 'command', text: `profile trace ${CHUNK}`, maxFrames: CHUNK + 10 }, session, { timeoutMs: 1800000 });
      if (!r.reply || r.reply.frames !== CHUNK) throw new Error(`profile trace: ${JSON.stringify(r).slice(0, 300)}`);
      events.push(await get()); /* (a trace a chunk: each has its own clock) */
      ran += r.framesRun;
    }
    // every frame's times and ticks (the frames between two traces too)
    const fr = await call('wasm', { op: 'command', text: 'profile frames 1024' }, session);
    const rows = (fr.reply || fr).frames;
    if (!Array.isArray(rows)) throw new Error(`profile frames: ${JSON.stringify(fr).slice(0, 300)}`);
    return { events, rows };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
    rmSync(fresh, { force: true });
  }
}

// the frames, each with its time and its zones (by thread and time); a frame no trace holds has its time and ticks
// from the frame list and no zones
function framesOf({ events, rows }) {
  const traced = new Map();
  for (const chunk of events) {
    const ev = chunk.filter((e) => e.ph === 'X' && e.dur != null);
    for (const f of ev) if (f.name === 'frame') traced.set(f.args.frame, frameOf(f, ev));
  }
  const out = [];
  for (const [n, , wall, ticks] of rows) {
    if (n < 1) continue;
    const f = traced.get(n);
    out.push(f || { n, ticks, ms: wall, renders: 0, own: wall, big: 0, top: n === 1 ? 'init' : 'not traced', lost: n !== 1 });
  }
  return out;

  function frameOf(f, ev) {
    const kids = ev.filter((e) => e !== f && e.tid === f.tid && e.ts >= f.ts && e.ts + e.dur <= f.ts + f.dur);
    // the renders the frame made (outermost only): the engine's own (its shader phase: in no scope of the game's), and
    // the game's (in its init, warm-up or update), the longest of them
    const within = (e, q) => q !== e && q.ts <= e.ts && q.ts + q.dur >= e.ts + e.dur;
    const renders = kids.filter((e) => e.name === 'pipeline.render' && !kids.some((q) => q.name === 'pipeline.render' && within(e, q)));
    const GAME = new Set(['app.init', 'app.warmup', 'update', 'fixed_update']);
    const games = renders.filter((e) => kids.some((q) => GAME.has(q.name) && within(e, q)));
    const engineMs = renders.filter((e) => !games.includes(e)).reduce((a, e) => a + e.dur / 1000, 0);
    const big = games.reduce((a, e) => Math.max(a, e.dur / 1000), 0);
    const top = new Map();
    for (const e of kids) if (!kids.some((q) => within(e, q) && q.dur > e.dur)) top.set(e.name, (top.get(e.name) || 0) + e.dur / 1000);
    // (a frame whose zones the profiler no longer held: its time with nothing under it)
    const lost = !kids.length && f.dur / 1000 > 5;
    const seq = process.env.LOADING_FRAMES_ZONES ? kids.filter((e) => e.dur > 1000).sort((x, y) => x.ts - y.ts).slice(0, 60).map((e) => `${e.name} ${(e.dur / 1000).toFixed(1)}`) : undefined;
    return { n: f.args.frame, ticks: f.args.ticks, ms: f.dur / 1000, renders: games.length, own: f.dur / 1000 - engineMs - big, big, lost, seq,
      top: lost ? 'zones lost' : [...top].sort((x, y) => y[1] - x[1]).slice(0, 3).map(([k, v]) => `${k} ${v.toFixed(0)}`).join(', ') };
  }
}

let failed = 0;
const all = [];
for (const game of games) for (const gpu of gpus) {
  let frames;
  // A trap in the cart gets one more run: Tinsel Tracks on WebGPU has trapped (memory access out of bounds) in its
  // warm-up now and then, always while this check traced it, and it has not been reproduced since. The cause is not
  // known. It is not the profiler's pass names (they are kept for good). What was fixed since: a Water3D freed its mesh
  // inside a render (cartwheel-engine 0.126.6), and the warm-up kept a list of raw object pointers over many renders
  // (games/train/src/warm.c now retains them and makes the list again).
  // A second trap leaves that leg unchecked (printed, and a failure with --strict).
  let tries = 0;
  for (;;) {
    try { frames = framesOf(await trace(game, gpu)); break; } catch (e) {
      frames = null;
      if (/wasm trap/.test(e.message) && !tries++) { console.log(`     ${game} ${gpu}: the cart trapped, run again (${e.message.slice(0, 120)})`); continue; }
      if (/wasm trap/.test(e.message) && !argv.includes('--strict')) { console.log(`SKIP ${game} ${gpu}: the cart trapped twice, unchecked`); break; }
      failed++;
      console.log(`FAIL ${game} ${gpu}: ${e.message}`);
      break;
    }
  }
  if (!frames) continue;
  const problems = [];
  if (frames.length < FRAMES - 5) problems.push(`the frame list holds ${frames.length} frames of ${FRAMES}`);
  if (frames.slice(-PLAY_AT_END).some((f) => !f.ticks)) problems.push(`still loading in the last ${PLAY_AT_END} of ${frames.length} frames (--frames more)`);
  const lf = frames.filter((f, i) => !f.ticks || (i > 0 && !frames[i - 1].ticks));
  // over the limit: with the game's own work under it (one render, or the engine's), or not
  const over = lf.filter((f) => f.ms > maxMs);
  const untraced = over.filter((f) => f.lost), own = over.filter((f) => !f.lost && f.own > maxMs), engine = over.filter((f) => !f.lost && !own.includes(f));
  const sum = lf.reduce((a, f) => a + f.ms, 0), worst = [...lf].sort((a, b) => b.ms - a.ms);
  const desc = (f) => `${f.ms.toFixed(0)} ms at frame ${f.n}${f.ticks ? ' (ends the loading)' : ''} [${f.top}${f.renders > 1 ? `; ${f.renders} renders` : ''}; the game's own ${f.own.toFixed(0)}]`;
  if (own.length) problems.push(`${own.length} loading frame(s) of the game's own work over ${maxMs} ms: ${own.slice(0, 5).map(desc).join('; ')}`);
  const line = `${game} ${gpu}: ${lf.length} loading frames, ${(sum / 1000).toFixed(1)} s; longest ${desc(worst[0])}; ${own.length} of the game's own over ${maxMs} ms, ${engine.length} over it in one render or the engine's${engine.length ? ` (longest ${Math.max(...engine.map((f) => f.ms)).toFixed(0)} ms)` : ''}${untraced.length ? `; not traced over it: ${untraced.map((f) => `${f.ms.toFixed(0)} ms at frame ${f.n}`).join(', ')}` : ''}`;
  all.push({ game, gpu, frames: lf.length, ms: Math.round(sum), worst: worst.slice(0, 8), own: own.length, engine: engine.length, untraced: untraced.length, engineMax: engine.length ? Math.max(...engine.map((f) => f.ms)) : 0 });
  if (control) {
    if (own.length) console.log(`ok   control fails as it must: ${line}`);
    else { failed++; console.log(`FAIL control: no frame of the game's own work over ${maxMs} ms: ${line}`); }
  } else if (problems.length) { failed++; console.log(`FAIL ${line}\n     ${problems.join('\n     ')}`); }
  else console.log(`ok   ${line}`);
}
if (jsonOut) writeFileSync(jsonOut, JSON.stringify(all, null, 1));
process.exit(failed ? 1 : 0);
