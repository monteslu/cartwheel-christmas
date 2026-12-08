// A soak: four computer helpers fly all five streets of the night one after another on one cart (romdev, GL and
// WebGPU). Every street must end and be counted (no trap, no stall), the cart must draw everything it is asked to
// (render.skipped 0) and its memory must not keep growing from street to street. The control is the same cart with a
// town that never scrolls (SLEIGH_STALL=1: a street that cannot end, the trap the soak is there to catch): its first
// street must not be counted, so the soak's street count fails on it.
//
//   node tests/sleigh-soak.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sleigh-soak', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const session = `sleigh-soak-${gpu}-${process.pid}`;
  try {
    await call('loadMedia', { platform: 'wasmcart', path: cartPath('sleigh_auto'), wgpu: gpu === 'webgpu', gpuPower: 'low-power', deterministicSeed: 7,
      firstCommand: 'env SLEIGH_SEATS=c0,c1,c2,c1 SLEIGH_SEED=21 SLEIGH_STREET=0' }, session);
    const mem = [];
    let done = 0, f = {};
    for (let street = 1; street <= 5; street++) {
      const r = await call('input', { op: 'policy', script: '() => ({ ports: [{}] })', every: 60, maxFrames: 7000,
        fields: ['sl.streets_done', 'sl.total_lit', 'sl.total_houses', 'sl.street', 'render.skipped', 'wasm.memory'],
        stopWhen: { field: 'sl.streets_done', atLeast: street } }, session);
      f = r.fields;
      done = f['sl.streets_done'];
      const info = await call('wasm', { op: 'info' }, session);
      mem.push(info.memory ? info.memory.bytes : 0);
      console.log(`  ${gpu} street ${street}: done ${done}, ${f['sl.total_lit']}/${f['sl.total_houses']} lit so far, memory ${(mem.at(-1) / 1048576).toFixed(0)} MB, skipped ${f['render.skipped']}`);
      if (done < street) break;
    }
    const grew = mem.length >= 3 && mem.at(-1) > mem[1] * 1.25;
    if (done >= 5 && !grew && !f['render.skipped']) console.log(`ok   sleigh soak ${gpu}: five streets flown, ${f['sl.total_lit']}/${f['sl.total_houses']} houses lit`);
    else { failed++; console.log(`FAIL sleigh soak ${gpu}: ${done} streets, memory ${mem.map((m) => (m / 1048576).toFixed(0)).join(' ')} MB, skipped ${f['render.skipped']}`); }
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
  // the control: the same cart and seats with the town stalled; the soak's first street must not be counted
  const cs = `sleigh-soak-control-${gpu}-${process.pid}`;
  try {
    await call('loadMedia', { platform: 'wasmcart', path: cartPath('sleigh_auto'), wgpu: gpu === 'webgpu', gpuPower: 'low-power', deterministicSeed: 7,
      firstCommand: 'env SLEIGH_SEATS=c0,c1,c2,c1 SLEIGH_SEED=21 SLEIGH_STREET=0 SLEIGH_STALL=1' }, cs);
    const r = await call('input', { op: 'policy', script: '() => ({ ports: [{}] })', every: 60, maxFrames: 5000,
      fields: ['sl.streets_done', 'sl.state', 'sl.scroll'], stopWhen: { field: 'sl.streets_done', atLeast: 1 } }, cs);
    const c = r.fields;
    if (c['sl.streets_done'] < 1 && c['sl.state'] === 1) console.log(`ok   control ${gpu}: a stalled town counts no street in 5000 frames (scroll ${c['sl.scroll'].toFixed(1)} m), so the soak's count fails on it as it must`);
    else { failed++; console.log(`FAIL control ${gpu}: a stalled town still counted ${c['sl.streets_done']} street(s) (state ${c['sl.state']})`); }
  } finally {
    await call('host', { op: 'shutdown' }, cs).catch(() => {});
  }
}
process.exit(failed ? 1 : 0);
