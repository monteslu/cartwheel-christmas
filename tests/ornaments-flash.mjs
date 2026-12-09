// Twinkle Tree against the photosensitive flash rules (WCAG 2.3.1, the Harding thresholds), on romdev, GL and WebGPU:
// a night from the count in through pops, chains, lights coming on and the trees lit, with the game's flash meters
// (src/flash.c) measuring every effect that changes the light on screen (the count in, the words that pop up, the
// trees' lights, the star, the glitter) as drawn, frame by frame. Each must stay at 3 flashes a second or fewer. The
// control (ORN_STROBE=1: every effect an 8 Hz strobe) must exceed it, or the meters could not see a strobe.
//
//   node tests/ornaments-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ornaments-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const METERS = ['countdown', 'toast', 'lights', 'star', 'glitter'];
async function run(gpu, strobe) {
  const h = await openCart('ornaments_auto', { gpu, tag: `flash-${gpu}-${strobe}`, load: { firstCommand: `env ORN_PLAYERS=4 ORN_CPU=2 ORN_SEED=3 ORN_STROBE=${strobe}` } });
  try {
    await h.step(strobe ? 1500 : 4800);
    const st = await h.state();
    return { lit: st['orn.lights'], m: Object.fromEntries(METERS.map((m) => [m, { peak: st[`fl.${m}_peak`], flashes: st[`fl.${m}_flashes`] }])) };
  } finally { await h.close(); }
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const a = await run(gpu, 0), c = await run(gpu, 1);
  const lit = (a.lit || []).reduce((x, y) => x + y, 0);
  if (!lit) { failed++; console.log(`FAIL ornaments flash ${gpu}: no tree lit a light in the run (lights ${JSON.stringify(a.lit)})`); }
  for (const m of METERS) {
    const ok = a.m[m].peak <= 3, ctl = c.m[m].peak > 3;
    console.log(`${ok ? 'ok  ' : 'FAIL'} ornaments flash ${gpu} ${m}: peak ${a.m[m].peak} a second (${a.m[m].flashes} in the night); control peak ${c.m[m].peak}${ctl ? ' (fails, as it must)' : ' CONTROL DID NOT FAIL'}`);
    if (!ok || !ctl) failed++;
  }
}
process.exit(failed ? 1 : 0);
