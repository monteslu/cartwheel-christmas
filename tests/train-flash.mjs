// Tinsel Tracks against the photosensitive flash rules (WCAG 2.3.1, the Harding thresholds), on romdev, GL and WebGPU:
// a round on the Switch Yard from the countdown to the station, with the game's flash meters (src/flash.c) measuring
// every effect that changes the light on screen as drawn (the countdown, the pop-up words, the stars swelling in at
// the end, the low-track number (on a round started with no track), the gold cue tile). Each must stay at 3 flashes a
// second or fewer. The control
// (TRAIN_STROBE=1: every effect an 8 Hz strobe) must exceed it, or the meters could not see a strobe.
//
//   node tests/train-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'train-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const METERS = ['countdown', 'toast', 'star', 'low', 'cue'];
/* the low-track number shows only with three pieces or fewer left, which a round with crates rarely reaches: its meter
 * is read on a round started with no track (TRAIN_NO_SUPPLY=1), the number low from the first frame */
const LOW_RUN = { env: 'TRAIN_NO_SUPPLY=1', frames: 1500 };
async function run(gpu, strobe, { env = '', frames = 5600 } = {}) {
  const h = await openCart('train_auto', { gpu, tag: `flash-${gpu}-${strobe}${env ? '-low' : ''}`, load: { firstCommand: `env TRAIN_PLAYERS=1 TRAIN_LEVEL=3 TRAIN_SEED=3 TRAIN_CPU=1 TRAIN_STROBE=${strobe} ${env}` } });
  try {
    await h.step(frames); /* (the control too: the stars swell only at the round's end) */
    const st = await h.state();
    return Object.fromEntries(METERS.map((m) => [m, { peak: st[`fl.${m}_peak`], flashes: st[`fl.${m}_flashes`] }]));
  } finally { await h.close(); }
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const a = await run(gpu, 0), c = await run(gpu, 1);
  a.low = (await run(gpu, 0, LOW_RUN)).low, c.low = (await run(gpu, 1, LOW_RUN)).low;
  for (const m of METERS) {
    if (a[m].peak === undefined) { failed++; console.log(`FAIL train flash ${gpu} ${m}: no meter`); continue; }
    const ok = a[m].peak <= 3, ctl = c[m].peak > 3;
    console.log(`${ok && ctl ? 'ok  ' : 'FAIL'} train flash ${gpu} ${m}: peak ${a[m].peak} a second (${a[m].flashes} in the round); control peak ${c[m].peak}${ctl ? ' (fails, as it must)' : ' CONTROL DID NOT FAIL'}`);
    if (!ok || !ctl) failed++;
  }
}
process.exit(failed ? 1 : 0);
