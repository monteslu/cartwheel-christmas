// Where a frame of a race goes, at one view and at four, on WebGPU and on GL (the self-playing cart mid-race on Lantern
// Ridge): the draw calls, the shadow casters, the engine's CPU ms per frame phase (perf) and its passes (pipeline).
//
//   node games/sledrace/tools/perf-probe.mjs
import { call, cartPath } from '../../../tests/lib/romdev.mjs';
for (const [pl, hill] of [[1, 2], [4, 2]]) for (const gpu of ['webgpu', 'gl']) {
  const s = `sledperf-cpu-${process.pid}-${pl}-${gpu}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('sledrace_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, firstCommand: `env SLED_PLAYERS=${pl} SLED_HILL=${hill} SLED_SEED=2` }, s);
  try {
    await call('frame', { op: 'step', frames: 1500 }, s);
    await call('wasm', { op: 'command', text: 'perf reset' }, s);
    const r = await call('frame', { op: 'step', frames: 300, fields: ['render.draw_calls', 'cw.csm.caster_draws', 'shadow.casters', 'cw.views_submits'] }, s);
    const p = await call('wasm', { op: 'command', text: 'perf' }, s);
    const pipe = await call('wasm', { op: 'command', text: 'pipeline' }, s);
    console.log(`== ${pl} people hill ${hill} ${gpu}`, JSON.stringify(r.fields));
    console.log(JSON.stringify(p.reply).slice(0, 900));
    const passes = (pipe.reply.passes || []).map((x) => `${x.name}:${(x.cpu_ms_avg ?? x.cpu_ms ?? 0).toFixed ? (x.cpu_ms_avg ?? x.cpu_ms ?? 0).toFixed(2) : ''}/${x.gpu_ms_avg != null ? x.gpu_ms_avg.toFixed(2) : ''}`);
    console.log(passes.join(' ') || JSON.stringify(pipe.reply).slice(0, 1500));
  } finally { await call('host', { op: 'shutdown' }, s).catch(() => {}); }
}
