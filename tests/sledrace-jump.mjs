// The jump's motion through romdev: a race on Lantern Ridge (four kickers, the giant jump), and at the end of it the
// most any racer flew: the longest time in the air, the highest the sled rose over the snow under it, and the most the
// rider and the sled turned in one trick (spin and flip, radians, as drawn). A jump has to read as a jump: at least
// 0.7 s in the air, a metre over the snow, and a whole turn in a trick. GL and WebGPU (the same simulation, so the same
// numbers). The control flattens every kicker (SLED_FLAT=1): nobody leaves the snow, and the check must fail.
//
//   node tests/sledrace-jump.mjs [--gpu gl|webgpu|gl,webgpu]
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sledrace-jump', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

const MIN = { air_t: 0.7, air_h: 1.0, rot: 6.0 };
async function run(gpu, flat) {
  const session = `sledrace-jump-${process.pid}-${gpu}-${flat}`;
  const env = `env SLED_PLAYERS=1 SLED_HILL=2 SLED_SEED=3 SLED_LOOPS=1${flat ? ' SLED_FLAT=1' : ''}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('sledrace_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, firstCommand: env }, session);
  try {
    const fields = ['sled.best_air', 'sled.air_h', 'sled.trick_rot', 'sled.tricks', 'sled.state'];
    // stop at the finish of the first racer over the line (the race state goes to done), else at the frame budget
    const r = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 7000 }], fields, stopWhen: { field: 'sled.state', equals: 3, every: 30 } }, session, { timeoutMs: 1200000 });
    const f = r.fields;
    const max = (a) => Math.max(...a);
    return { air_t: max(f['sled.best_air']), air_h: max(f['sled.air_h']), rot: max(f['sled.trick_rot']), tricks: f['sled.tricks'].reduce((a, b) => a + b, 0) };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
const pass = (m) => m.air_t >= MIN.air_t && m.air_h >= MIN.air_h && m.rot >= MIN.rot;
const fmt = (m) => `air ${m.air_t.toFixed(2)} s, ${m.air_h.toFixed(2)} m over the snow, a trick turned ${m.rot.toFixed(2)} rad (${m.tricks} tricks)`;
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const m = await run(gpu, false);
  const ok = pass(m);
  console.log(`${ok ? 'ok  ' : 'FAIL'} sledrace jump ${gpu}: ${fmt(m)} (at least ${MIN.air_t} s, ${MIN.air_h} m, ${MIN.rot} rad)`);
  if (!ok) failed++;
}
const c = await run('gl', true);
if (pass(c)) { failed++; console.log(`FAIL control: with every kicker flat the jump still passes: ${fmt(c)}`); }
else console.log(`ok   control (kickers flat) fails as it must: ${fmt(c)}`);
process.exit(failed ? 1 : 0);
