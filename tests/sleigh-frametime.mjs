// Starlight Sleigh's GPU frame time through romdev (GL and WebGPU), against the 60 fps budget: four sleighs over Town
// Square (the busiest street: the most houses, the big tree, every lamp, porch and window light), the measured window
// the middle of the street where the most houses are lit (frames 1400 to 2000), on High and on Very Low, 1920x1080.
// With a timing scale for the GPU it runs on (CW_GPU_TIMING_SCALE_*, the GPU pool sets it), the frame time is judged
// in the reference GPU's milliseconds; the raw ms are printed beside it. The bar keeps a margin under the 16.7 ms
// frame: 12 ms (--budget).
//
//   node tests/sleigh-frametime.mjs [--gpu gl|webgpu|gl,webgpu] [--budget 12] [--cart <wasc>]
// The control that must fail: the same numbers against a tenth of the budget.
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { romdevTiming, timingScale, scaleMs, fmtMs } from '../deps/cartwheel-engine/tools/lib/romdev-timing.mjs';

if (!process.env.CW_GPU_SUITE_INNER && !process.env.CW_SUITE_LOCK_HELD) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sleigh-frametime', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const cart = opt('--cart', cartPath('sleigh_auto')), budget = +opt('--budget', '12');
const env = 'env SLEIGH_SEATS=c2,c1,c2,c1 SLEIGH_SEED=5 SLEIGH_STREET=3';
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const scale = timingScale(gpu);
  for (const q of ['high', 'verylow']) {
    const label = `four sleighs, Town Square, ${q}`;
    const t = await romdevTiming({ cart, gpu, seed: null, preferredSize: { width: 1920, height: 1080 }, firstCommand: env,
      commands: [`quality ${q}`], warmup: 1400, frames: 600, window: 600, debugFields: ['sl.street', 'sl.lit'] });
    if (!(t.gpuMs && t.gpuMs.mean > 0)) { failed++; console.log(`FAIL sleigh frame time ${gpu} ${label}: no GPU time`); continue; }
    // the scene really was Town Square mid-flight with houses lit (their porch and window lights on)
    const st = t.fields && t.fields["sl.street"], lit = t.fields && t.fields["sl.lit"];
    if (!st || st.min !== 3 || st.max !== 3 || !lit || !(lit.max >= 6)) { failed++; console.log(`FAIL ${label}: not mid-flight over a lit Town Square: street ${JSON.stringify(st)}, lit ${JSON.stringify(lit)}`); }
    else console.log(`     ${label}: Town Square, ${lit.min} to ${lit.max} houses lit over the window`);
    // the reference GPU's ms: through the fit inside its band, and past it the fit's line, flagged
    const judged = scale ? scaleMs(t.gpuMs.mean, scale) : t.gpuMs.mean, judgedP95 = scale ? scaleMs(t.gpuMs.p95, scale) : t.gpuMs.p95;
    const ok = judged <= budget, ctl = judged <= budget / 10;
    console.log(`${ok ? 'ok  ' : 'FAIL'} sleigh frame time ${gpu} ${label}: ${fmtMs(t.gpuMs.mean, scale)} mean, raw p95 ${t.gpuMs.p95.toFixed(2)} ms` +
      `${scale ? `, ${judged.toFixed(2)} ms mean / ${judgedP95.toFixed(2)} ms p95 in reference ms (${scale.gpuName})` : ''}, budget ${budget} ms` +
      `${t.contention && t.contention.noisy ? ' NOISY' : ''}`);
    if (!ok) failed++;
    if (ctl) { failed++; console.log(`FAIL control: ${judged.toFixed(2)} ms fits a tenth of the budget: the check cannot fail`); }
    else console.log(`ok   control: ${judged.toFixed(2)} ms against ${(budget / 10).toFixed(2)} ms fails as it must`);
  }
}
process.exit(failed ? 1 : 0);
