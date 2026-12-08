// Snowpal Scramble (snowball): no draw is ever left without a program, on romdev (GL and WebGPU, every preset).
//
// The engine skips a draw whose program state no table of the app has, says so in the log ("draw state(s) have no
// program") and paints a red band across the top of the picture. This plays the cart as a player's host loads it
// (no seed: the warm-up spread under the loading screen, nothing locked) through the menus: the title, Play, Join
// with pad 1, Start, ready, a whole 40 second solo round against the computer snowmen with pad 1 walking and
// throwing (taps and big balls: throws, splats, hits, flops and rebuilds, gifts, stars, the storm of the last 20
// seconds), Time! and the awards. Each graphics preset is set with the debug channel's `quality <preset>` before
// the title; a run also switches High to Very Low and back half way through the round (a player's Settings, or Auto
// stepping down in play).
// At every look (every 120 frames): cw.three.undrawn (the banner's count) must be 0 and cw.three.missing_states
// empty; the top band of the screenshot must not be the banner's red; the cart's log (wasm events) must never say
// "have no program".
// CONTROL that must fail: the same run (High, both backends) on a cart built with one line of the program table
// removed (--control-cart; `node tests/snowball-programs.mjs --make-control` builds it, then puts the table back).
//
//   node tests/snowball-programs.mjs [--cart <wasc>] [--gpu gl|webgpu|both] [--presets a,b] [--shots <dir>]
//        [--control-cart <wasc>] [--make-control]
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { existsSync, mkdirSync, readFileSync, writeFileSync, copyFileSync, rmSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { call } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const CART = resolve(opt('--cart', join(ROOT, 'build/cart-wgpu/carts/snowball.wasc')));
const GPUS = opt('--gpu', 'both') === 'both' ? ['gl', 'webgpu'] : [opt('--gpu', 'gl')];
const PRESETS = opt('--presets', 'verylow,low,medium,high,ultra').split(',');
const SHOTS = resolve(opt('--shots', join(ROOT, 'build/snowball-programs')));
const CONTROL_CART = resolve(opt('--control-cart', join(ROOT, 'build/snowball-programs/control/snowball.wasc')));
const TABLE = join(ROOT, 'games/snowball/programs/snowball.txt');
/* the line the control drops: the snowballs' shadows in the storm's fog (every preset and backend draws it once the
 * storm comes in; a cart without it showed the banner on both, 2026-12-08) */
const DROP = 'basic+trans+instbig+fog2';
mkdirSync(SHOTS, { recursive: true });

/* --make-control: build the control cart (the table less DROP), copy it out, put the table back and rebuild */
if (argv.includes('--make-control')) {
  const table = readFileSync(TABLE, 'utf8');
  const lines = table.split('\n');
  const at = lines.findIndex((l) => l.trim() === DROP);
  if (at < 0) { console.error(`FAIL the table has no line ${DROP} to drop`); process.exit(1); }
  const gen = join(ROOT, 'deps/cartwheel-sdk/linux-x64/tools/programs.mjs');
  const build = () => spawnSync(join(ROOT, 'scripts/build.sh'), ['snowball'], { env: { ...process.env, TARGETS: 'cart-wgpu' }, stdio: 'inherit' });
  const regen = () => spawnSync(process.execPath, [gen, '--table', TABLE], { cwd: ROOT, env: { ...process.env, CW_PROJECT_ROOT: ROOT }, stdio: 'inherit' });
  try {
    /* closure off, or the regeneration's variant closure derives the dropped state again from the other materials */
    writeFileSync(TABLE, ['# closure: off (the programs gate\'s control)', ...lines.filter((_, i) => i !== at)].join('\n'));
    if (regen().status !== 0 || build().status !== 0) throw new Error('the control build failed');
    mkdirSync(dirname(CONTROL_CART), { recursive: true });
    copyFileSync(join(ROOT, 'build/cart-wgpu/carts/snowball.wasc'), CONTROL_CART);
  } finally {
    writeFileSync(TABLE, table);
    if (regen().status !== 0 || build().status !== 0) { console.error('FAIL restoring the table and the cart'); process.exit(1); }
  }
  console.log(`control cart (no ${DROP}): ${CONTROL_CART}`);
  process.exit(0);
}
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART} (scripts/build.sh snowball)`); process.exit(1); }

const FIELDS = ['game.state', 'cw.three.undrawn', 'cw.three.missing_states', 'world.stats', 'player.hits'];
const idle = (frames, p = {}) => ({ input: { ports: [p] }, frames });
const press = (b, frames = 4) => ({ input: { ports: [{ [b]: true }] }, frames });
/* the round: walk about in a slow square, tapping throw and now and then holding it for a big ball */
function roundSteps() {
  const dirs = [{ right: true }, { down: true }, { left: true }, { up: true }];
  const s = [];
  for (let k = 0; k < 40; k++) {
    s.push(idle(30, dirs[(k >> 1) % 4]));
    s.push(k % 5 === 4 ? press('south', 44) : press('south', 3));
    s.push(idle(k % 5 === 4 ? 6 : 27));
  }
  return s; /* 40 * 60 = 2400 frames */
}

function redBand(file) {
  const { w, h, rgba } = readPng(file);
  const y = Math.round(h * 0.03); /* the band is the top 44 of 540 lines */
  let red = 0;
  for (let x = 0; x < w; x++) {
    const i = (y * w + x) * 4;
    if (rgba[i] > 100 && rgba[i + 1] < 50 && rgba[i + 2] < 50) red++;
  }
  return red / w;
}

async function run(cart, gpu, preset, tag) {
  const session = `sb-programs-${tag}-${gpu}-${preset}-${process.pid}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: cart, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: 'env SNOWBALL_ROUND=40' }, session);
  if ((loaded.gpu || gpu) !== gpu) throw new Error(`asked for ${gpu}, ran on ${loaded.gpu}`);
  try {
    /* title (the loading screen and its spread warm-up first), Play, Join, Start, ready, the count, the round, Time!,
     * the awards */
    const steps = [idle(400), press('south'), idle(90), press('south'), idle(60), press('start'), idle(120), press('south'), idle(180),
      ...roundSteps(), idle(500)];
    const total = steps.reduce((n, s) => n + s.frames, 0);
    const looks = [{ frame: 2, commands: [`quality ${preset}`] }];
    const half = 870 + 1200;
    if (preset === 'high') looks.push({ frame: half, commands: ['quality verylow'] }, { frame: half + 300, commands: ['quality high'] });
    for (let f = 120; f < total; f += 120) looks.push({ frame: f, fields: FIELDS, shot: join(SHOTS, `${tag}-${gpu}-${preset}-${f}.png`) });
    looks.sort((a, b) => a.frame - b.frame);
    await call('wasm', { op: 'events' }, session).catch(() => ({}));
    const r = await call('input', { op: 'sequence', steps, looks }, session, { timeoutMs: 1800000 });
    const ev = await call('wasm', { op: 'events' }, session);
    const logs = (ev.events || ev.lines || []).map((e) => e.text || '').filter((t) => /have no program|not drawn/i.test(t));
    const out = { looks: 0, undrawn: 0, states: new Set(), band: 0, bandFrame: -1, logs, states_seen: [], maxState: 0, hits: 0 };
    for (const l of r.lookResults || []) {
      if (!l.fields) continue;
      out.looks++;
      const f = l.fields;
      out.undrawn = Math.max(out.undrawn, f['cw.three.undrawn'] || 0);
      for (const s of String(f['cw.three.missing_states'] || '').split('\n').map((x) => x.trim()).filter(Boolean)) out.states.add(s);
      out.maxState = Math.max(out.maxState, f['game.state']);
      out.hits = Math.max(out.hits, (f['player.hits'] || []).reduce((a, b) => a + Math.max(0, b), 0));
      const shot = l.shots && l.shots[0] && l.shots[0].path;
      if (shot) { const b = redBand(shot); if (b > out.band) out.band = b, out.bandFrame = l.frame; }
    }
    /* keep the pictures only where something is wrong */
    if (!(out.undrawn || out.states.size || out.band > 0.5 || logs.length))
      for (const l of r.lookResults || []) for (const s of l.shots || []) rmSync(s.path, { force: true });
    return out;
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

const bad = (o) => o.undrawn > 0 || o.states.size > 0 || o.band > 0.5 || o.logs.length > 0;
const show = (o) => `${o.looks} looks, reached state ${o.maxState} (32 the awards), ${o.hits} hits; undrawn ${o.undrawn}, red band ${(o.band * 100).toFixed(0)}% of the top row${o.bandFrame >= 0 ? ` (frame ${o.bandFrame})` : ''}, ${o.logs.length} log lines${o.states.size ? `; missing: ${[...o.states].join(' | ')}` : ''}`;
let failed = 0;
for (const gpu of GPUS)
  for (const preset of PRESETS) {
    const o = await run(CART, gpu, preset, 'run');
    const ok = !bad(o) && o.maxState >= 30 && o.hits >= 3;
    console.log(`${ok ? 'ok  ' : 'FAIL'} programs ${gpu} ${preset}${preset === 'high' ? ' (to Very Low and back in play)' : ''}: ${show(o)}`);
    if (!ok) failed++;
  }
if (!existsSync(CONTROL_CART)) { console.error(`FAIL no control cart ${CONTROL_CART} (node tests/snowball-programs.mjs --make-control)`); process.exit(1); }
for (const gpu of GPUS) {
  const o = await run(CONTROL_CART, gpu, 'high', 'control');
  const caught = bad(o);
  console.log(`${caught ? 'CONTROL' : 'FAIL control'} programs ${gpu} high on the cart without ${DROP}: ${show(o)}${caught ? ' (caught)' : ' (not caught: the check cannot fail)'}`);
  if (!caught) failed++;
}
process.exit(failed ? 1 : 0);
