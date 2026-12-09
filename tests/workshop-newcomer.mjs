// Elf Toyworks: a newcomer works a whole first night alone with a pad, from what the screen shows, on romdev (GL and
// WebGPU). One person (pad 0), no computer helper (WS_ALONE=1), Cosy Start, the release cart from its ready card.
//
// The bot reads only the on-screen cues the HUD publishes (hud.c): cue.prompt, the button bubble over the person's elf
// (3 "{grab} ready", 1 "{grab}", 2 "hold {work}"); cue.arrow, where the arrow over the next place for the toy in hand
// is on the screen; cue.elf, where the elf's head is. It says ready when asked, walks toward the arrow (around what is
// in the way when it stops moving), presses grab when the bubble says so with the arrow close by, and holds work while
// the bubble says hold: a third of a second late (its view is three looks old) and missing one press in five, as a
// small child would. The whole night is one romdev request (input({op:'policy'})).
// Pass: the night reaches the results with at least one star and a present in the sleigh.
// CONTROL that must fail: the same bot with the cues hidden (WS_NO_CUES=1) earns nothing.
//
//   node tests/workshop-newcomer.mjs [--gpu gl|webgpu|gl,webgpu]
import { existsSync } from 'node:fs';
import { call, cartPath, gpusArg } from './lib/romdev.mjs';

const CART = cartPath('workshop');
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART} (scripts/build.sh workshop)`); process.exit(1); }
const FIELDS = ['game.state', 'game.stars', 'game.score', 'cue.prompt', 'cue.arrow', 'cue.elf', 'player.delivered'];
const BOT = `(() => {
  let look = 0, last = null, still = 0, detour = 0, dx0 = 0, dy0 = 0, saw = { arrow: 0, grab: 0, work: 0 };
  return (f, h, t) => {
    look++;
    const v = h.length ? h[0] : f; /* what it saw three looks ago */
    const p = {};
    const pr = v['cue.prompt'][0], ax = v['cue.arrow'][0], ay = v['cue.arrow'][1], ex = v['cue.elf'][0], ey = v['cue.elf'][1];
    if (pr === 3) { if (rng() > 0.2) p.south = true; return { ports: [p], hold: 6 }; }
    if (ax >= 0) saw.arrow = 1;
    const near = ax >= 0 && ex >= 0 && Math.hypot(ax - ex, ay - ey - 40) < 190;
    if (pr === 2) { saw.work = 1; p.west = true; return { ports: [p], hold: 6, result: saw }; }
    if (pr === 1 && near) { saw.grab = 1; if (rng() > 0.2) p.south = true; }
    if (ax >= 0 && ex >= 0) {
      /* toward the arrow (the elf's feet are about 120 px under its head on the screen) */
      let dx = ax - ex, dy = ay - ey; /* the arrow floats over its station as high as the head over the elf's feet */
      const d = Math.hypot(dx, dy);
      if (last && Math.hypot(ex - last[0], ey - last[1]) < 4 && d > 120) still++; else still = 0;
      last = [ex, ey];
      if (still > 3 && !detour) { detour = 10; const s = rng() < 0.5 ? 1 : -1; dx0 = -dy / d * s; dy0 = dx / d * s; }
      if (detour) { detour--; p.axes = { lx: dx0, ly: dy0 }; }
      else if (d > 40) p.axes = { lx: dx / d, ly: dy / d };
    }
    return { ports: [p], hold: 6, result: saw };
  };
})()`;

async function run(gpu, control) {
  const session = `ws-newcomer-${gpu}-${control ? 'control' : 'run'}-${process.pid}`;
  const env = `env WS_SEATS=p WS_ALONE=1 WS_NIGHT=1 WS_SEED=3${control ? ' WS_NO_CUES=1' : ''}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: env }, session);
  if ((loaded.gpu || gpu) !== gpu) throw new Error(`asked for ${gpu}, ran on ${loaded.gpu}`);
  try {
    let up = false;
    for (let k = 0; k < 20 && !up; k++) {
      await call('frame', { op: 'step', frames: 60 }, session);
      up = await call('wasm', { op: 'read', name: 'game.state' }, session).then(() => true, () => false);
    }
    if (!up) throw new Error('the game never started');
    const r = await call('input', { op: 'policy', script: BOT, fields: FIELDS, every: 6, delay: 3, seed: 7, maxFrames: 12000, stopWhen: { field: 'game.state', atLeast: 30 } }, session, { timeoutMs: 2400000 });
    const f = r.fields || {};
    return { state: f['game.state'], stars: f['game.stars'], score: f['game.score'], delivered: (f['player.delivered'] || [])[0], saw: r.result || {}, frames: r.framesRun };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const a = await run(gpu, false);
  const ok = a.state >= 30 && a.stars >= 1 && a.delivered >= 1;
  console.log(`${ok ? 'ok  ' : 'FAIL'} workshop newcomer ${gpu}: state ${a.state} after ${a.frames} frames, ${a.delivered} presents, score ${a.score}, ${a.stars} star(s); cues seen ${JSON.stringify(a.saw)}`);
  if (!ok) failed++;
  const c = await run(gpu, true);
  const caught = c.stars === 0 && !(c.delivered > 0);
  console.log(`${caught ? 'ok   control (no cues) earns nothing, as it must' : 'FAIL control earned without cues'}: ${c.delivered} presents, ${c.stars} stars`);
  if (!caught) failed++;
}
process.exit(failed ? 1 : 0);
