// sledrace's GPU frame time mid-race through romdev (GL and WebGPU), against the 60 fps budget (16.7 ms): one view on
// Pinewood Run (the forest) on the High preset, and four split views on Lantern Ridge on Medium (four views on High
// measured 17 ms on WebGPU and 20 ms on GL on the 890M, so Auto, the default, settles a step down there). With a timing scale for the
// GPU it runs on (CW_GPU_TIMING_SCALE_*), the reference GPU's equivalent is judged.
//
//   node tests/sledrace-frametime.mjs [--gpu gl|webgpu|gl,webgpu] [--budget 16.7]
// The control that must fail: the same numbers against a budget of a tenth of the frame.
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { romdevTiming, timingScale, fmtMs } from '../deps/cartwheel-engine/tools/lib/romdev-timing.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sledrace-frametime', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const cart = opt('--cart', cartPath('sledrace_auto')), budget = +opt('--budget', '16.7');
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const scale = timingScale(gpu);
  for (const [label, env, at, q] of [['one view, Pinewood Run, High', 'SLED_PLAYERS=1 SLED_HILL=1', 1500, 'high'], ['four views, Lantern Ridge, Medium', 'SLED_PLAYERS=4 SLED_HILL=2', 1500, 'medium'], ['four views, Lantern Ridge, High (reported)', 'SLED_PLAYERS=4 SLED_HILL=2', 1500, 'high']]) {
    const t = await romdevTiming({ cart, gpu, commands: [`env ${env} SLED_SEED=2`, `quality ${q}`, 'pipeline'], warmup: at - 60, frames: 60, window: 60 });
    if (!(t.gpuMs && t.gpuMs.mean > 0)) { failed++; console.log(`FAIL sledrace frame time ${gpu} ${label}: no GPU time`); continue; }
    const judged = t.scaledMs ? t.scaledMs.mean : t.gpuMs.mean;
    const ok = judged <= budget, ctl = judged <= budget / 10;
    console.log(`${ok ? 'ok  ' : label.includes('reported') ? 'over' : 'FAIL'} sledrace frame time ${gpu} ${label}: ${fmtMs(t.gpuMs.mean, scale)} mean, p95 ${t.gpuMs.p95.toFixed(2)} ms raw (budget ${budget} ms)${t.contention && t.contention.noisy ? ' NOISY' : ''}`);
    if (!ok && !label.includes('reported')) failed++;
    if (ctl) { failed++; console.log(`FAIL control: ${judged.toFixed(2)} ms fits a tenth of the frame: the check cannot fail`); }
  }
}
process.exit(failed ? 1 : 0);
