// Lantern Choir against the photosensitive flash rules (WCAG 2.3.1, the Harding thresholds) on romdev, GL and WebGPU,
// two ways over the same carol sung by the computer (the count-in, a whole house with its lantern flares, the Together
// chords, the stars and the door opening, the walk to the next house):
//   - the game's flash meters (src/flash.c) on each effect that changes the light on screen as drawn (the four
//     lanterns' light together, the house bar's swell): at most 3 flashes a second each; the control (CAROLS_STROBE=1: every effect
//     an 8 Hz strobe) must exceed it;
//   - romdev's frame flash check (frame({op:'flash'})) on the pictures themselves, with its own 8 Hz strobe control.
//
//   node tests/carols-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { call, gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'carols-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const METERS = ['ring', 'house'];
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  for (const strobe of [0, 1]) {
    const h = await openCart('carols_auto', { gpu, seed: null, tag: `flash-${gpu}-${strobe}`, load: { firstCommand: `env CAROLS_SONG=1 CAROLS_STROBE=${strobe}` } });
    try {
      await h.step(strobe ? 900 : 300);
      let pic = null;
      if (!strobe) pic = await call('frame', { op: 'flash', frames: 2700 }, h.session, { timeoutMs: 1800000 });
      const st = await h.state();
      for (const m of METERS) {
        const peak = st[`fl.${m}_peak`];
        const ok = strobe ? peak > 3 : peak <= 3;
        console.log(`${ok ? 'ok  ' : 'FAIL'} carols flash meter ${gpu} ${m}: peak ${peak} a second${strobe ? ' (control: strobed, must exceed 3)' : ''}`);
        if (!ok) failed++;
      }
      if (pic) {
        const ok = pic.checkOk;
        console.log(`${ok ? 'ok  ' : 'FAIL'} carols flash frames ${gpu}: ${pic.verdict}; the 8 Hz strobe control ${pic.checkOk ? 'fails, as it must' : 'DID NOT FAIL'}${pic.problems && pic.problems.length ? ' ' + JSON.stringify(pic.problems).slice(0, 400) : ''}`);
        if (!ok) failed++;
      }
    } finally { await h.close(); }
  }
}
process.exit(failed ? 1 : 0);
