// A child plays one whole solo street from the pad through romdev, from the title (an unseeded load, as a player's host
// loads the cart), with frames shot every 4 frames for two seconds from each of its first four drops: the fall, the
// landing and the celebration, the core moment as a frame burst.
//   node games/sleigh/tools/play-street.mjs <cart> <gl|webgpu> <outdir> [street]
import { mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { call } from '../../../tests/lib/romdev.mjs';
const [cartArg, gpu, dirArg, street = '0'] = process.argv.slice(2);
const cart = resolve(cartArg), dir = resolve(dirArg); /* romdev runs in its own directory: absolute paths */
mkdirSync(dir, { recursive: true });
const session = `sleigh4-street-${gpu}-${process.pid}`;
const BOT = `(() => {
  let pulse = 0, lastLand = 0, lastDrop = 0, burst = 0, bursts = 0, aim = 0, last = 999, log = [];
  return (f, hist, t) => {
    const sc = f['shell.screen'];
    const tap = (b) => { pulse++; return { ports: [pulse % 2 ? { [b]: true } : {}], hold: 4 }; };
    if (f['sl.streets_done'] >= 1 && f['sl.state'] === 2 && t.frame > 0) return { ports: [{}], stop: f['sl.state'] === 2 && burst <= 0, shot: burst-- > 0, result: { log } };
    if (sc === 1) return tap('south');
    if (sc === 2) return f['shell.players'] < 1 ? tap('south') : tap('start');
    if (sc !== 3) return { ports: [{}], hold: 4 };
    if (f['sl.state'] === 0) { if (f['sl.pick'] < ${street}) return tap('right'); if (f['sl.pick'] > ${street}) return tap('left'); return tap('south'); }
    if (f['sl.state'] === 2) return tap('south');
    const view = hist.length ? hist[0] : f;
    if (f['sl.drops'] > lastDrop) { lastDrop = f['sl.drops']; if (bursts < 4 && burst <= 0) { burst = 30; bursts++; } }
    if (f['fx.landings'] > lastLand) { lastLand = f['fx.landings']; log.push([t.frame, f['sl.score'], f['sl.chimneys'], f['sl.doorsteps'], f['sl.stockings']]); }
    const dx = view['cue.dx'][0], on = view['cue.on'][0], sy = view['cue.sy'][0], p = {};
    if (Math.abs(dx - last) > 3) aim = (rng() - 0.5) * 1.6;
    last = dx;
    if (dx + aim > 0.6) p.right = true; else if (dx + aim < -0.6) p.left = true;
    if (sy > 14.5) p.down = true; else if (sy < 12) p.up = true;
    if ((on && rng() > 0.1) || rng() < 0.012) p.south = true;
    const shot = burst > 0; if (burst > 0) burst--;
    return { ports: [p], hold: 4, shot, result: { log } };
  };
})()`;
try {
  await call('loadMedia', { platform: 'wasmcart', path: cart, wgpu: gpu === 'webgpu', gpuPower: 'low-power' }, session);
  /* an unseeded load warms up under the loading screen first: the game's fields come once it has started */
  for (let i = 0; ; i++) {
    const st = await call('wasm', { op: 'debugState' }, session);
    if ((st.fields || []).some((f) => f.name === 'sl.state') && (st.fields || []).some((f) => f.name === 'shell.screen')) break;
    if (i > 60) throw new Error('the game never started (no sl.state field after 3600 frames)');
    await call('frame', { op: 'step', frames: 60 }, session);
  }
  const r = await call('input', { op: 'policy', script: BOT, every: 4, delay: 4, seed: 9, maxFrames: 9000,
    fields: ['shell.screen', 'shell.players', 'sl.state', 'sl.pick', 'sl.streets_done', 'cue.dx', 'cue.on', 'cue.sy', 'fx.landings', 'sl.score', 'sl.chimneys', 'sl.doorsteps', 'sl.stockings', 'sl.poofs', 'sl.drops', 'sl.lit', 'sl.houses', 'cw.three.undrawn', 'fx.present_px', 'fx.lit_delay', 'fx.land_to_score'],
    shots: { dir, prefix: `${gpu}-` } }, session, { timeoutMs: 1800000 });
  console.log(JSON.stringify(r.fields));
  console.log(JSON.stringify(r.result));
  console.log('stopped', JSON.stringify(r.stopped), 'shots', (r.shots || []).length);
} finally { await call('host', { op: 'shutdown' }, session).catch(() => {}); }
