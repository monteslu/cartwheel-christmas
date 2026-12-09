// Elf Toyworks against the photosensitive flash rules (WCAG 2.3.1, the Harding thresholds), on romdev, GL and WebGPU:
// a whole short night on Sleigh Eve (the countdown, orders swelling in and out, belts about to turn, the paint shop
// moving, jams, the sleigh leaving), with the game's flash meters (hud.c: hud_flash) measuring every effect that
// changes the light as drawn, frame by frame: the countdown, the end banner, the order cards, the warnings. Each must
// stay at 3 flashes a second or fewer. The control (WS_STROBE=1, every effect an 8 Hz strobe) must exceed it.
//
//   node tests/workshop-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'workshop-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const METERS = ['count', 'banner', 'cards', 'warn', 'belt'];
async function run(gpu, strobe) {
  const h = await openCart('workshop_auto', { gpu, tag: `flash-${gpu}-${strobe}`, load: { firstCommand: `env WS_SEATS=c1,c1,c2 WS_NIGHT=3 WS_SEED=3 WS_SECS=80 WS_STROBE=${strobe}` } });
  try {
    await h.step(strobe ? 1500 : 5600);
    const st = await h.state();
    return Object.fromEntries(METERS.map((m) => [m, { peak: st[`fl.${m}_peak`], flashes: st[`fl.${m}_flashes`] }]));
  } finally { await h.close(); }
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const a = await run(gpu, 0), c = await run(gpu, 1);
  for (const m of METERS) {
    const ok = a[m].peak <= 3, ctl = c[m].peak > 3;
    console.log(`${ok ? 'ok  ' : 'FAIL'} workshop flash ${gpu} ${m}: peak ${a[m].peak} a second (${a[m].flashes} in the night); control peak ${c[m].peak}${ctl ? ' (fails, as it must)' : ' CONTROL DID NOT FAIL'}`);
    if (!ok || !ctl) failed++;
  }
}
process.exit(failed ? 1 : 0);
