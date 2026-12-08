// A soak: four computer helpers fly all five streets of the night one after another on one cart (romdev, GL and
// WebGPU). Every street must end and be counted (no trap, no stall), the cart must draw everything it is asked to
// (render.skipped 0) and its memory must not keep growing from street to street. The control stops two streets
// short and must fail the same count.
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
    const ok = (n) => n >= 5;
    if (ok(done) && !grew && !f['render.skipped']) console.log(`ok   sleigh soak ${gpu}: five streets flown, ${f['sl.total_lit']}/${f['sl.total_houses']} houses lit`);
    else { failed++; console.log(`FAIL sleigh soak ${gpu}: ${done} streets, memory ${mem.map((m) => (m / 1048576).toFixed(0)).join(' ')} MB, skipped ${f['render.skipped']}`); }
    if (ok(done - 2)) { failed++; console.log(`FAIL control ${gpu}: three streets passed the five-street count`); }
    else console.log(`ok   control ${gpu}: ${done - 2} streets fails the count as it must`);
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
process.exit(failed ? 1 : 0);
