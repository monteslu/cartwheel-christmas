// Starlight Sleigh never shows the engine's red "N draw state(s) have no program and are not drawn" banner (romdev, GL
// and WebGPU): the cart (build it with RELEASE=1 to check the one that ships) loaded as a player's host loads it, with
// no seed, and played from the pad through the title, joining, the town map, a whole street with presents delivered
// down chimneys, onto roofs and doorsteps, the results and back to the map; then a while on each other street (the
// harbour, the square, the farm...). On each graphics preset (Very Low to Ultra), switched to High half way through the
// street and back. It fails if the banner's red band is ever in a frame (a frame every 4 seconds, its top band read),
// if cw.three.undrawn is ever above 0, or if the cart's log reports a draw with no program; the states missing are
// printed. Its control is the same cart built with one line taken out of its program table
// (games/sleigh/tools/banner-control.sh), which must fail each of the three checks.
//
//   node tests/sleigh-banner.mjs [--gpu gl|webgpu|gl,webgpu] [--presets verylow,low,medium,high,ultra]
//        [--control <cart> | --no-control | --control-only]
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sleigh-banner', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const arg = (k) => { const i = process.argv.indexOf(k); return i >= 0 ? process.argv[i + 1] : null; };
const PRESETS = (arg('--presets') || 'verylow,low,medium,high,ultra').split(',');
const SHOTS = join(ROOT, 'out/sleigh-banner');

// the red band across the top: most of a row band near the top is the banner's dark red
function band(file) {
  const img = readPng(file), y0 = Math.round(img.h * 0.02), y1 = Math.round(img.h * 0.07);
  let red = 0, all = 0;
  for (let y = y0; y < y1; y++)
    for (let x = 0; x < img.w; x += 4) {
      const i = (y * img.w + x) * 4, r = img.rgba[i], g = img.rgba[i + 1], b = img.rgba[i + 2];
      all++;
      if (r > 90 && r > 2.5 * g && r > 2.5 * b) red++;
    }
  return red / all;
}

// a player from the pad: through the title and joining, the map (to the street asked for), a street (steering to the
// next chimney, a present when the marker is gold, now and then one at random), the results; the most undrawn states
// seen and their names come back
const PLAYER = (street, once) => `(() => {
  let worst = 0, states = '', streets = 0, pulse = 0;
  return (f, h, t) => {
    if (f['cw.three.undrawn'] > worst) { worst = f['cw.three.undrawn']; states = f['cw.three.missing_states']; }
    const res = { worst, states, streets: f['sl.streets_done'], screen: f['shell.screen'], state: f['sl.state'] };
    const tap = (b) => { pulse++; return { ports: [pulse % 2 ? { [b]: true } : {}], hold: 4, result: res }; };
    const sc = f['shell.screen'];
    if (${once} && f['sl.streets_done'] >= 1 && f['sl.state'] === 0) return { ports: [{}], stop: true, result: res };
    if (sc === 1) return tap('south');                                   /* the title: Play */
    if (sc === 2) return f['shell.players'] < 1 ? tap('south') : tap('start'); /* join, then start */
    if (sc !== 3) return { ports: [{}], hold: 6, result: res };          /* loading, a page */
    const st = f['sl.state'];
    if (st === 0) {                                                      /* the map: walk to the street, fly */
      if (f['sl.pick'] < ${street}) return tap('right');
      if (f['sl.pick'] > ${street}) return tap('left');
      return tap('south');
    }
    if (st === 2) return tap('south');                                   /* the results: on to the map */
    const dx = f['cue.dx'][0], on = f['cue.on'][0], sy = f['cue.sy'][0], p = {};
    if (dx > 0.6) p.right = true; else if (dx < -0.6) p.left = true;
    if (sy > 14.5) p.down = true; else if (sy < 12) p.up = true;
    if (on || rng() < 0.02) p.south = (t.look % 2) === 0;
    return { ports: [p], hold: 3, result: res };
  };
})()`;
const FIELDS = ['cw.three.undrawn', 'cw.three.missing_states', 'shell.screen', 'shell.players', 'sl.state', 'sl.pick', 'sl.streets_done', 'sl.street',
  'cue.dx', 'cue.on', 'cue.sy', 'sl.drops', 'sl.chimneys', 'sl.doorsteps', 'sl.stockings'];

async function play(cart, gpu, preset, tag, { short = false } = {}) {
  const session = `sleigh-banner-${tag}-${process.pid}`;
  const dir = join(SHOTS, tag);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  const out = { worst: 0, states: new Set(), red: 0, redShot: null, logs: [], legs: [] };
  /* the cart's log since the last drain (wc_log lines, frame-stamped): a draw with no program is logged by the engine */
  const drain = async () => {
    const ev = await call('wasm', { op: 'events' }, session);
    for (const e of (ev && ev.log) || []) if (/no program|NOT DRAWN/i.test(e.text || '')) out.logs.push(e.text);
  };
  const look = (r) => {
    const res = r.result || {};
    if (res.worst > out.worst) out.worst = res.worst;
    for (const s of String(res.states || '').split(/[\s,;]+/).filter(Boolean)) out.states.add(s);
  };
  const shotsCheck = () => {
    for (const f of readdirSync(dir).filter((n) => n.endsWith('.png')).sort()) {
      const k = band(join(dir, f));
      if (k > out.red) out.red = k, out.redShot = join(dir, f);
    }
  };
  try {
    /* as a player's host loads it: no seed */
    await call('loadMedia', { platform: 'wasmcart', path: cart, wgpu: gpu === 'webgpu', gpuPower: 'low-power' }, session);
    /* an unseeded load warms up under the loading screen first: the game's fields come once it has started */
    for (let i = 0; ; i++) {
      const st = await call('wasm', { op: 'debugState' }, session);
      if ((st.fields || []).some((f) => f.name === 'sl.state') && (st.fields || []).some((f) => f.name === 'shell.screen')) break;
      if (i > 60) throw new Error('the game never started (no sl.state field after 3600 frames)');
      await call('frame', { op: 'step', frames: 60 }, session);
    }
    await call('wasm', { op: 'command', text: `quality ${preset}`, maxFrames: 30 }, session);
    const street = PRESETS.indexOf(preset) % 5;
    /* the whole path once: title, join, map, a street, results, map; High half way through the street and back */
    const r = await call('input', { op: 'policy', script: PLAYER(street, true), every: 4, maxFrames: short ? 900 : 9000, fields: FIELDS, seed: 3,
      ...(short ? {} : { looks: [{ frame: 2400, commands: ['quality high'] }, { frame: 3000, commands: [`quality ${preset}`] }] }),
      shots: { dir, every: 240, end: true } }, session, { timeoutMs: 1800000 });
    look(r);
    await drain();
    out.legs.push(`street ${street}: ${r.result && r.result.streets} done, ended on screen ${r.result && r.result.screen}`);
    if (!short) {
      /* each other street a while, presents and all */
      for (let s = 0; s < 5; s++) {
        if (s === street) continue;
        await call('wasm', { op: 'command', text: `street ${s}`, maxFrames: 30 }, session);
        const q = await call('input', { op: 'policy', script: PLAYER(s, false), every: 4, maxFrames: 700, fields: FIELDS, seed: 5 + s,
          shots: { dir, every: 240, end: true, prefix: `s${s}-` } }, session, { timeoutMs: 900000 });
        look(q);
        await drain();
        out.legs.push(`street ${s}: ${q.fields['sl.street'] === s ? 'flown' : `NOT REACHED (on ${q.fields['sl.street']})`}, ${q.fields['sl.drops']} drops`);
        if (q.fields['sl.street'] !== s) out.unreached = true;
      }
    }
    shotsCheck();
    out.played = r.result && r.result.streets >= 1;
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
  if (out.red < 0.5) rmSync(dir, { recursive: true, force: true }); /* keep only frames that show the band */
  return out;
}

let failed = 0;
const ok = (good, line) => { if (!good) failed++; console.log(`${good ? 'ok  ' : 'FAIL'} ${line}`); };
const cart = cartPath('sleigh');
for (const gpu of gpusArg(process.argv)) {
  for (const preset of process.argv.includes('--control-only') ? [] : PRESETS) {
    const o = await play(cart, gpu, preset, `${gpu}-${preset}`);
    const states = [...o.states];
    console.log(`  ${gpu} ${preset}: ${o.legs.join('; ')}`);
    ok(o.played && !o.unreached && o.worst === 0 && o.red < 0.5 && o.logs.length === 0,
      `${gpu} ${preset}: undrawn ${o.worst}${states.length ? ` (${states.join(' ')})` : ''}, red band ${(o.red * 100).toFixed(0)}% of the top${o.redShot ? ` (${o.redShot})` : ''}, ${o.logs.length} log lines about missing programs${o.logs[0] ? `: ${o.logs[0]}` : ''}`);
  }
  if (process.argv.includes('--no-control')) continue;
  let control = arg('--control');
  if (!control) {
    const b = spawnSync(join(ROOT, 'games/sleigh/tools/banner-control.sh'), [], { encoding: 'utf8' });
    if (b.status !== 0) { ok(false, `control build: ${b.stderr.slice(-2000)}`); continue; }
    control = b.stdout.trim().split('\n').pop();
  }
  if (!existsSync(control)) { ok(false, `no control cart ${control}`); continue; }
  const c = await play(control, gpu, 'high', `${gpu}-control`, { short: true });
  ok(c.worst > 0 && c.red >= 0.5 && c.logs.length > 0,
    `${gpu} control (a table line taken out): undrawn ${c.worst} (${[...c.states].join(' ')}), red band ${(c.red * 100).toFixed(0)}%, ${c.logs.length} log lines: each check must catch it`);
}
process.exit(failed ? 1 : 0);
