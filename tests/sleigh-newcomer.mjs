// A newcomer finishes the first street from on-screen cues alone (romdev, GL and WebGPU).
//
// The game `sleigh` with two people seated (SLEIGH_SEATS=p,p): pad 0 is a bot that plays only from what the screen
// shows, read through the cue fields the HUD draws from: cue.on (the player's marker has turned gold: over a chimney
// or a stocking, with the drop button shown over the sleigh), cue.dx (how far the next chimney without a present is
// from the marker, as the player sees it) and cue.sy (the sleigh's height). It has a reaction delay (it acts on what it
// saw 12 to 18 frames ago), aims a little off each time, misses one press in six and mashes now and then. It starts
// on the town map like anyone (presses drop to fly), and pad 1 joins and never touches anything: an idle seat must
// hold nothing up. It must light at least three quarters of Maple Lane's houses (two stars); the control is the same
// bot with its drop button never pressed, which lights none and must fail the same check.
//
//   node tests/sleigh-newcomer.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sleigh-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

const BOT = (drops) => `(() => {
  let aim = 0, lastTarget = 999, mash = 0, t0 = 0;
  return (f, hist, t) => {
    const seen = hist.length ? hist[0] : f;            /* what the screen showed a moment ago */
    const state = f['sl.state'];
    if (state !== 1) {                                 /* the map or the results: press to go on */
      return { ports: [{ south: (t.look % 6) < 2 }, {}], hold: 6 };
    }
    const dx = seen['cue.dx'][0], on = seen['cue.on'][0], sy = seen['cue.sy'][0];
    if (Math.abs(dx - lastTarget) > 3) { aim = (rng() - 0.5) * 1.6; }
    lastTarget = dx;
    const e = dx + aim;
    const p = {};
    if (e > 0.6) p.right = true; else if (e < -0.6) p.left = true;
    if (sy > 14.5) p.down = true; else if (sy < 12) p.up = true;
    const press = ${drops} && ((on && rng() > 0.17) || rng() < 0.03);
    if (press) p.south = true;
    return { ports: [p, {}], hold: 6 };
  };
})()`;

async function run(gpu, drops) {
  const session = `sleigh-newcomer-${gpu}-${drops ? 'bot' : 'control'}-${process.pid}`;
  try {
    await call('loadMedia', { platform: 'wasmcart', path: cartPath('sleigh'), wgpu: gpu === 'webgpu', gpuPower: 'low-power', deterministicSeed: 11,
      firstCommand: 'env SLEIGH_SEATS=p,p SLEIGH_SEED=3' }, session);
    const r = await call('input', { op: 'policy', script: BOT(drops), every: 6, delay: 2, seed: 5, maxFrames: 6000,
      fields: ['sl.state', 'cue.dx', 'cue.on', 'cue.sy', 'sl.streets_done', 'sl.total_lit', 'sl.total_houses', 'sl.human_drops', 'sl.street', 'cue.prompt'],
      stopWhen: { field: 'sl.streets_done', atLeast: 1 } }, session);
    return r.fields;
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const bot = await run(gpu, true), ctl = await run(gpu, false);
  const ok = (f) => f['sl.streets_done'] >= 1 && f['sl.street'] === 0 && f['sl.total_lit'] * 4 >= f['sl.total_houses'] * 3 && f['sl.total_houses'] === 12;
  const line = (f) => `street ${f['sl.street']} done ${f['sl.streets_done']}, ${f['sl.total_lit']}/${f['sl.total_houses']} houses lit, ${f['sl.human_drops']} drops`;
  if (ok(bot)) console.log(`ok   sleigh newcomer ${gpu}: ${line(bot)}`);
  else { failed++; console.log(`FAIL sleigh newcomer ${gpu}: ${line(bot)}`); }
  if (!ok(ctl) && ctl['sl.streets_done'] >= 1) console.log(`ok   control ${gpu}: never dropping fails the check (${line(ctl)})`);
  else { failed++; console.log(`FAIL control ${gpu} did not fail as it must: ${line(ctl)}`); }
}
process.exit(failed ? 1 : 0);
