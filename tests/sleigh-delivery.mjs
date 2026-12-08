// Dropping a present is the moment the game is about (romdev, GL and WebGPU): a present big enough to read across a
// room while it falls, a delivery that counts and lights its house at once, and a first-time child's presses that land.
// Each part is measured on this build and on the control, the v0.6.0 release cart (the build before this work), and
// each part's check must pass here and fail on the control where the control is what it fixes:
//
//   1. size: a present's drawn size while it falls, measured from the picture: two runs of the same street, one that
//      drops and one that does not, a frame apart in nothing else; the largest blob that differs is the present
//      (its side, the square root of its area, in pixels of the 1920x1080 frame). A third run that does not drop
//      either must differ from the second by nothing (the measurement's own control). Here at least 48 px; the
//      control's present is smaller and fails it.
//   2. roof: a present dropped onto a roof (no aim help; dropped when the marker is just past a chimney, on its
//      roof): the ticks from the drop to the score changing and to the house being lit. Until it lands both builds
//      run the same rules on the same inputs, so they drop the same present onto the same roof; this build's
//      fx.land_kind says it was a roof (the scenario's own check). A roof landing counts when it touches the roof
//      here: at most 60 ticks from the drop (the fall is about 50); the control counted it only after a 40-tick
//      slide and fails. This build's own fields also give the time from the landing to the score (at most 1 tick)
//      and to the house glowing full (at most 15 ticks).
//   3. newcomer: a first-time child alone on Maple Lane at the default help, playing from the screen: it steers
//      toward the next chimney, presses when the marker turns gold (seen a quarter second late) and now and then
//      presses at random. At least four of its first five presents must land, and at least 85% of all of them; the
//      same child on the control lands fewer and fails.
//
//   node tests/sleigh-delivery.mjs [--gpu gl|webgpu|gl,webgpu] [--control <cart>]  (default control: the v0.6.0
//   release's sleigh.wasc, fetched into build/control/v0.6.0/)
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sleigh-delivery', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

const ci = process.argv.indexOf('--control');
let control = ci >= 0 ? process.argv[ci + 1] : join(ROOT, 'build/control/v0.6.0/sleigh.wasc');
if (!existsSync(control)) {
  mkdirSync(join(ROOT, 'build/control/v0.6.0'), { recursive: true });
  const g = spawnSync('gh', ['release', 'download', 'v0.6.0', '-p', 'sleigh.wasc', '-D', join(ROOT, 'build/control/v0.6.0'), '--clobber'], { cwd: ROOT, encoding: 'utf8' });
  if (g.status !== 0 || !existsSync(control)) { console.log(`FAIL no control cart: gh release download v0.6.0 sleigh.wasc: ${g.stderr}`); process.exit(1); }
}
const SHOTS = join(ROOT, 'out/sleigh-delivery');
rmSync(SHOTS, { recursive: true, force: true });
mkdirSync(SHOTS, { recursive: true });

let n = 0;
async function load(cart, gpu, env) {
  const session = `sleigh-delivery-${gpu}-${process.pid}-${++n}`;
  await call('loadMedia', { platform: 'wasmcart', path: cart, wgpu: gpu === 'webgpu', gpuPower: 'low-power', deterministicSeed: 11,
    firstCommand: `env ${Object.entries(env).map(([k, v]) => `${k}=${v}`).join(' ')}` }, session);
  return session;
}
const close = (session) => call('host', { op: 'shutdown' }, session).catch(() => {});
// into the street: the map picks it and flies (SLEIGH_AUTOSTREET), then on to the street's tick `at`
async function toStreet(session, at) {
  await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 600 }], stopWhen: { field: 'sl.state', equals: 1 }, fields: ['sl.state'] }, session);
  const r = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 600 }], stopWhen: { field: 'sl.ticks', atLeast: at }, fields: ['sl.state', 'sl.ticks'] }, session);
  if (r.fields['sl.state'] !== 1) throw new Error(`never reached the street (state ${r.fields['sl.state']})`);
}

// 1. size: the largest blob two frames differ in, as the side of a square of its area
function blob(fa, fb) {
  const a = readPng(fa), b = readPng(fb), w = a.w, h = a.h, on = new Uint8Array(w * h);
  for (let i = 0; i < w * h; i++) {
    const d = Math.abs(a.rgba[i * 4] - b.rgba[i * 4]) + Math.abs(a.rgba[i * 4 + 1] - b.rgba[i * 4 + 1]) + Math.abs(a.rgba[i * 4 + 2] - b.rgba[i * 4 + 2]);
    on[i] = d > 60 ? 1 : 0;
  }
  let best = 0, bbox = null;
  const stack = [];
  for (let s = 0; s < w * h; s++) {
    if (!on[s]) continue;
    on[s] = 0, stack.push(s);
    let area = 0, x0 = w, x1 = 0, y0 = h, y1 = 0;
    while (stack.length) {
      const p = stack.pop(), x = p % w, y = (p / w) | 0;
      area++, x0 = Math.min(x0, x), x1 = Math.max(x1, x), y0 = Math.min(y0, y), y1 = Math.max(y1, y);
      for (const q of [p - 1, p + 1, p - w, p + w]) if (q >= 0 && q < w * h && on[q] && Math.abs((q % w) - x) <= 1) { on[q] = 0; stack.push(q); }
    }
    if (area > best) best = area, bbox = [x0, y0, x1 - x0 + 1, y1 - y0 + 1];
  }
  const k = 1080 / h;
  return { side: Math.sqrt(best) * k, bbox };
}
async function sizeRun(cart, gpu, tag, drop, fields) {
  const s = await load(cart, gpu, { SLEIGH_SEATS: 'p', SLEIGH_SEED: '3', SLEIGH_AUTOSTREET: '1' });
  try {
    await toStreet(s, 150);
    const shot = join(SHOTS, `${tag}.png`);
    const steps = [{ input: { ports: [{ south: drop }] }, frames: 3 }, { input: { ports: [{}] }, frames: 21 }];
    const r = await call('input', { op: 'sequence', steps, looks: [{ frame: 24, shot }], fields }, s);
    return { shot, fields: r.fields };
  } finally { await close(s); }
}
async function size(cart, gpu, label, isNew) {
  const fields = isNew ? ['fx.present_px', 'sl.drops'] : ['sl.drops'];
  const d = await sizeRun(cart, gpu, `${label}-${gpu}-drop`, true, fields);
  const a = await sizeRun(cart, gpu, `${label}-${gpu}-still`, false, ['sl.drops']);
  const b = await sizeRun(cart, gpu, `${label}-${gpu}-still2`, false, ['sl.drops']);
  if (d.fields['sl.drops'] !== 1 || a.fields['sl.drops'] !== 0) throw new Error(`size runs: ${d.fields['sl.drops']} and ${a.fields['sl.drops']} drops, expected 1 and 0`);
  return { present: blob(d.shot, a.shot), noise: blob(a.shot, b.shot), drawn: d.fields['fx.present_px'] };
}

// 2. roof: no aim help; the sleigh holds still and drops when the marker is just past the next chimney (on its
// roof); the policy looks every tick, so the drop, the score and the light are timed to the tick
const ROOF_BOT = `(() => {
  let dropTick = -1, score0 = 0, lit0 = 0, scoreTick = -1, litTick = -1, pressed = 0;
  return (f) => {
    const t = f['sl.ticks'];
    if (dropTick < 0) {
      const dx = f['cue.dx'][0];
      if (!pressed && t > 150 && dx > -1.4 && dx < -1.0) { pressed = 1; score0 = f['sl.score']; lit0 = f['sl.lit']; return { ports: [{ south: true }], hold: 1 }; }
      if (pressed && f['sl.drops'] > 0) dropTick = t - 1;
      return { ports: [{}], hold: 1 };
    }
    if (scoreTick < 0 && f['sl.score'] > score0) scoreTick = t;
    if (litTick < 0 && f['sl.lit'] > lit0) litTick = t;
    /* on until the house has glowed full and the present reached the doorstep */
    const done = scoreTick >= 0 && litTick >= 0 && f['sl.doorsteps'] + f['sl.chimneys'] + f['sl.poofs'] > 0 && t - Math.max(scoreTick, litTick) > 45;
    return { ports: [{}], hold: 1, stop: done || t - dropTick > 300, result: { dropTick, scoreTick, litTick } };
  };
})()`;
async function roof(cart, gpu, isNew) {
  const s = await load(cart, gpu, { SLEIGH_SEATS: 'p', SLEIGH_SEED: '3', SLEIGH_AUTOSTREET: '1', SLEIGH_HELP: '0' });
  try {
    await toStreet(s, 60);
    const fields = ['sl.ticks', 'cue.dx', 'sl.score', 'sl.lit', 'sl.drops', 'sl.doorsteps', 'sl.chimneys', 'sl.poofs', ...(isNew ? ['fx.land_to_score', 'fx.lit_delay', 'fx.land_tick', 'fx.land_kind'] : [])];
    const r = await call('input', { op: 'policy', script: ROOF_BOT, every: 1, maxFrames: 1500, fields }, s);
    const res = r.result || {};
    return { ...res, toScore: res.scoreTick - res.dropTick, toLit: res.litTick - res.dropTick, doorsteps: r.fields['sl.doorsteps'], chimneys: r.fields['sl.chimneys'],
      landToScore: r.fields['fx.land_to_score'], litDelay: r.fields['fx.lit_delay'], kind: r.fields['fx.land_kind'], fall: isNew ? r.fields['fx.land_tick'] - res.dropTick : undefined };
  } finally { await close(s); }
}

// 3. newcomer: steers toward the next chimney from the screen (cue.dx), presses when it saw the marker turn gold a
// quarter second ago (15 frames: the history of the last looks), aims a little off, and presses at random now and then
const CHILD = `(() => {
  let aim = 0, last = 999, drops = 0, seen = [0, 0, 0, 0, 0], outcomes = [], goldPress = [];
  return (f, hist, t) => {
    const view = hist.length ? hist[0] : f;
    if (f['sl.state'] !== 1) return { ports: [{ south: (t.look % 10) < 2 }], hold: 3 };
    const tally = [f['sl.chimneys'], f['sl.stockings'], f['sl.doorsteps'], f['sl.poofs']];
    for (let k = 0; k < 4; k++) while (tally[k] > seen[k]) { seen[k]++; outcomes.push(k); }
    if (f['sl.drops'] > drops) drops = f['sl.drops'];
    const dx = view['cue.dx'][0], on = view['cue.on'][0], sy = view['cue.sy'][0];
    if (Math.abs(dx - last) > 3) aim = (rng() - 0.5) * 1.6;
    last = dx;
    const p = {};
    if (dx + aim > 0.6) p.right = true; else if (dx + aim < -0.6) p.left = true;
    if (sy > 14.5) p.down = true; else if (sy < 12) p.up = true;
    const gold = on && rng() > 0.1, random = !on && rng() < 0.012;
    if (gold || random) { p.south = true; goldPress.push(gold ? 1 : 0); }
    return { ports: [p], hold: 3, result: { outcomes, presses: goldPress.length } };
  };
})()`;
async function newcomer(cart, gpu) {
  const s = await load(cart, gpu, { SLEIGH_SEATS: 'p', SLEIGH_SEED: '3' });
  try {
    const r = await call('input', { op: 'policy', script: CHILD, every: 3, delay: 5, seed: 7, maxFrames: 7000,
      fields: ['sl.state', 'cue.dx', 'cue.on', 'cue.sy', 'sl.chimneys', 'sl.stockings', 'sl.doorsteps', 'sl.poofs', 'sl.drops', 'sl.streets_done', 'sl.lit', 'sl.houses'],
      stopWhen: { field: 'sl.streets_done', atLeast: 1 } }, s);
    const f = r.fields, landed = f['sl.chimneys'] + f['sl.stockings'] + f['sl.doorsteps'], all = landed + f['sl.poofs'];
    const outcomes = (r.result && r.result.outcomes) || [];
    return { drops: f['sl.drops'], landed, all, rate: all ? landed / all : 0, first5: outcomes.slice(0, 5), lit: f['sl.lit'], houses: f['sl.houses'], done: f['sl.streets_done'] };
  } finally { await close(s); }
}

const OUT = ['chimney', 'stocking', 'doorstep', 'street'];
const EV_ROOF = 13; /* src/sim.h sl_event_kind */
let failed = 0;
const ok = (good, line) => { if (!good) failed++; console.log(`${good ? 'ok  ' : 'FAIL'} ${line}`); };
for (const gpu of gpusArg(process.argv)) {
  const builds = [['this build', cartPath('sleigh'), true], ['control v0.6.0', control, false]];
  const res = {};
  for (const [label, cart, isNew] of builds) {
    const sz = await size(cart, gpu, isNew ? 'new' : 'control', isNew);
    const rf = await roof(cart, gpu, isNew);
    const nc = await newcomer(cart, gpu);
    res[label] = { sz, rf, nc };
    console.log(`${gpu} ${label}: present ${sz.present.side.toFixed(1)} px (box ${sz.present.bbox}${isNew ? `, drawn ${sz.drawn.toFixed(1)} px` : ''}), noise ${sz.noise.side.toFixed(1)} px; ` +
      `roof drop to score ${rf.toScore} ticks, to lit ${rf.toLit}${isNew ? ` (${rf.kind === EV_ROOF ? 'on a roof' : `NOT a roof: landing kind ${rf.kind}`}, fall ${rf.fall}, landing to score ${rf.landToScore}, to full glow ${rf.litDelay})` : ''}; ` +
      `newcomer ${nc.landed}/${nc.all} landed (${(nc.rate * 100).toFixed(0)}%), first five: ${nc.first5.map((k) => OUT[k]).join(', ')}, ${nc.lit}/${nc.houses} houses lit`);
  }
  const a = res['this build'], c = res['control v0.6.0'];
  ok(a.sz.noise.side < 6 && c.sz.noise.side < 6, `${gpu} size measurement: two runs without a drop differ by ${a.sz.noise.side.toFixed(1)} / ${c.sz.noise.side.toFixed(1)} px (under 6)`);
  ok(a.sz.present.side >= 48, `${gpu} a falling present is ${a.sz.present.side.toFixed(1)} px across (at least 48)`);
  ok(c.sz.present.side < 48, `${gpu} control: the v0.6.0 present (${c.sz.present.side.toFixed(1)} px) fails the size check`);
  ok(a.rf.kind === EV_ROOF, `${gpu} the roof scenario lands on a roof (landing kind ${a.rf.kind})`);
  ok(a.rf.doorsteps >= 1 && a.rf.toScore <= 60 && a.rf.toLit <= 60, `${gpu} a roof landing counts and lights its house ${a.rf.toScore} / ${a.rf.toLit} ticks after the drop (at most 60)`);
  ok(a.rf.landToScore <= 1 && a.rf.litDelay > 0 && a.rf.litDelay <= 15, `${gpu} from the landing: the score ${a.rf.landToScore} ticks, the house glowing full ${a.rf.litDelay} ticks (at most 1 and 15)`);
  ok(c.rf.doorsteps >= 1 && c.rf.toScore > 60, `${gpu} control: v0.6.0 counted the roof landing ${c.rf.toScore} ticks after the drop, failing the check`);
  ok(a.nc.done >= 1 && a.nc.first5.length === 5 && a.nc.rate >= 0.85, `${gpu} a newcomer lands ${a.nc.landed} of ${a.nc.all} (${(a.nc.rate * 100).toFixed(0)}%, at least 85%), first five ${a.nc.first5.map((k) => OUT[k]).join(', ')}`);
  ok(a.nc.first5.filter((k) => k !== 3).length >= 4, `${gpu} at least four of a newcomer's first five presents land`);
  ok(c.nc.rate < 0.85, `${gpu} control: the same child on v0.6.0 lands ${c.nc.landed} of ${c.nc.all} (${(c.nc.rate * 100).toFixed(0)}%), failing the newcomer check`);
}
process.exit(failed ? 1 : 0);
