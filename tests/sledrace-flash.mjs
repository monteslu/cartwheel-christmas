// sledrace against the photosensitive flash rules (WCAG 2.3.1, the Harding thresholds), on romdev, GL and WebGPU: a
// race from the countdown over the jumps, tricks, presents and gates to the finish, with the game's flash meters
// (src/flash.c) measuring every effect that changes the light on screen (the countdown's numbers, the toasts, the
// speed lines) as drawn, frame by frame. Each must stay at 3 flashes a second or fewer. The control (SLED_STROBE=1:
// every effect an 8 Hz strobe) must exceed it, or the meters could not see a strobe.
//
//   node tests/sledrace-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sledrace-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const METERS = ['countdown', 'toast', 'speed'];
async function run(gpu, strobe) {
  const h = await openCart('sledrace_auto', { gpu, tag: `flash-${gpu}-${strobe}`, load: { firstCommand: `env SLED_PLAYERS=1 SLED_HILL=2 SLED_SEED=3 SLED_STROBE=${strobe}` } });
  try {
    await h.step(strobe ? 1500 : 5400);
    const st = await h.state();
    return Object.fromEntries(METERS.map((m) => [m, { peak: st[`fl.${m}_peak`], flashes: st[`fl.${m}_flashes`] }]));
  } finally { await h.close(); }
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const a = await run(gpu, 0), c = await run(gpu, 1);
  for (const m of METERS) {
    const ok = a[m].peak <= 3, ctl = c[m].peak > 3;
    console.log(`${ok ? 'ok  ' : 'FAIL'} sledrace flash ${gpu} ${m}: peak ${a[m].peak} a second (${a[m].flashes} in the race); control peak ${c[m].peak}${ctl ? ' (fails, as it must)' : ' CONTROL DID NOT FAIL'}`);
    if (!ok || !ctl) failed++;
  }
}
process.exit(failed ? 1 : 0);
