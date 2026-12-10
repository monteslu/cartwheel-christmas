// Snowpal Scramble (snowball): a newcomer plays a whole first round with a pad alone, from what the screen shows, on
// romdev (GL and WebGPU). One person (pad 0) against three Easy computer snowmen, a 40 second round.
//
// The bot reads only the on-screen cues the HUD publishes (hud.c: cue.ready, the "{throw} ready" bubble over the
// person's snowman; cue.throw, the "{throw} throw" bubble; cue.marker, where the person's own tag is; cue.target, the
// ring over the snowman a throw will hit). It says ready when asked, walks toward the ring's snowman until it is
// near, and taps throw while a ring is up, as a small child would. The whole round is one romdev request
// (input({op:'policy'})).
// Pass: the round reaches the awards, the person scored hits (player.hits) and stars, and the throw cue was shown.
// CONTROL that must fail: the same bot with the cues hidden (SNOWBALL_NO_CUES=1) scores no hit.
//
//   node tests/snowball-newcomer.mjs [--gpu gl|webgpu|both]
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { existsSync } from 'node:fs';
import { call } from './lib/romdev.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const CART = join(ROOT, 'build/cart-wgpu/carts/snowball.wasc');
const GPUS = opt('--gpu', 'both') === 'both' ? ['gl', 'webgpu'] : [opt('--gpu', 'gl')];
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART} (scripts/build.sh snowball)`); process.exit(1); }

const FIELDS = ['game.state', 'cue.ready', 'cue.throw', 'cue.target', 'cue.marker', 'player.stars', 'player.hits'];
const BOT = `(() => {
  let saw_throw = 0, readied = 0, look = 0;
  return (f, h, t) => {
    look++;
    const ports = [{}];
    const p = ports[0];
    if (f['cue.ready'][0] === 1) { if (look % 2) p.south = true; readied = 1; }
    if (f['cue.throw'][0] === 1) saw_throw = 1;
    const mx = f['cue.marker'][0], my = f['cue.marker'][1], tx = f['cue.target'][0], ty = f['cue.target'][1];
    if (f['game.state'] >= 10 && tx >= 0 && mx >= 0) { /* (not under the loading screen or the title: the fields are 0 until the game draws) */
      const dx = tx - mx, dy = ty - (my + 190), d = Math.hypot(dx, dy);
      if (d > 420) { p.axes = { lx: dx / d, ly: dy / d }; }
      if (look % 2) p.south = true;
    } else if (mx >= 0 && f['game.state'] >= 20) {
      /* no ring yet: walk toward the middle of the yard, where the others are */
      const dx = 960 - mx, dy = 560 - my, d = Math.hypot(dx, dy);
      if (d > 80) p.axes = { lx: dx / d, ly: dy / d };
    }
    return { ports, hold: 6, result: { saw_throw, readied } };
  };
})()`;

async function run(gpu, control) {
  const session = `sb-newcomer-${gpu}-${control ? 'control' : 'run'}-${process.pid}`;
  const env = `env SNOWBALL_SEATS=p,c0,c0,c0 SNOWBALL_ROUND=40 SNOWBALL_SEED=3${control ? ' SNOWBALL_NO_CUES=1' : ''}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: env }, session);
  if ((loaded.gpu || gpu) !== gpu) throw new Error(`asked for ${gpu}, ran on ${loaded.gpu}`);
  try {
    await call('frame', { op: 'step', frames: 30 }, session); /* the game's fields exist from its init on */
    const r = await call('input', { op: 'policy', script: BOT, fields: FIELDS, every: 6, maxFrames: 4200, stopWhen: { field: 'game.state', atLeast: 30 } }, session, { timeoutMs: 900000 });
    const f = r.fields || {};
    return { state: f['game.state'], stars: (f['player.stars'] || [])[0], hits: (f['player.hits'] || [])[0], result: r.result || {}, frames: r.framesRun };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

let failed = 0;
for (const gpu of GPUS) {
  const a = await run(gpu, false);
  const ok = a.state >= 30 && a.hits >= 3 && a.stars >= 3 && a.result.saw_throw === 1 && a.result.readied === 1;
  console.log(`${ok ? 'ok  ' : 'FAIL'} newcomer ${gpu}: state ${a.state} after ${a.frames} frames, ${a.hits} hits, ${a.stars} stars, throw cue ${a.result.saw_throw}, said ready ${a.result.readied}`);
  if (!ok) failed++;
  const c = await run(gpu, true);
  const caught = !(c.hits >= 3);
  console.log(`${caught ? 'CONTROL' : 'FAIL control'} newcomer ${gpu} with the cues hidden: ${c.hits} hits, ${c.stars} stars${caught ? ' (caught)' : ' (not caught: the check cannot fail)'}`);
  if (!caught) failed++;
}
process.exit(failed ? 1 : 0);
