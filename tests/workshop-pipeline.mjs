// Elf Toyworks' core moment through romdev, GL and WebGPU: a toy's whole road. One Hard computer elf alone on Cosy
// Start; the cart counts each step of the road as it happens (ws.road: trays dropped, hammer hits, toys built, painted,
// wrapped, delivered; ws.road_first: the frame of the first of each). The run must see every step, the first of each
// in the road's order (a tray drops before a hit, a hit before a toy is built, ... before one lands in the sleigh), and
// it keeps a burst of frames around each first step (out/workshop-pipeline/<gpu>/) to look at.
// The control (WS_NO_HAMMER=1: benches that never build) must stall at the hammer: nothing built, nothing delivered.
//
//   node tests/workshop-pipeline.mjs [--gpu gl|webgpu|gl,webgpu] [--no-shots]
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'workshop-pipeline', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const shots = !process.argv.includes('--no-shots');
const STEPS = ['drop', 'hit', 'built', 'painted', 'wrapped', 'delivered'];
// the policy: watch the road; for a burst after each first step, a shot every 6 frames
const script = `(() => {
  let seen = [0,0,0,0,0,0], burst = 0, which = -1;
  return (f, h, t) => {
    const road = f['ws.road'] || [];
    let shot = false, log;
    for (let k = 0; k < 6; k++) if (road[k] > 0 && !seen[k]) { seen[k] = 1; burst = 8; which = k; log = 'first ' + k + ' at ' + t.frameCount; }
    if (burst > 0) { burst--; shot = ${shots}; }
    const done = road[5] > 0 && burst === 0;
    return { ports: [{}], hold: 6, shot, stop: done, log, result: { road, first: f['ws.road_first'] } };
  };
})()`;

async function run(gpu, control) {
  const session = `workshop-pipeline-${process.pid}-${gpu}-${control}`;
  const dir = join(ROOT, `out/workshop-pipeline/${gpu}${control ? '-control' : ''}`);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('workshop_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1,
    firstCommand: `env WS_SEATS=c2 WS_ALONE=1 WS_NIGHT=1 WS_SEED=11 WS_SECS=150${control ? ' WS_NO_HAMMER=1' : ''}` }, session);
  try {
    const r = await call('input', { op: 'policy', script, fields: ['ws.road', 'ws.road_first'], every: 6, maxFrames: control ? 5400 : 9000, shots: { dir, prefix: 'road' } }, session, { timeoutMs: 1800000 });
    return { road: r.fields['ws.road'], first: r.fields['ws.road_first'], frames: r.framesRun, shots: (r.shots || []).length, dir };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const a = await run(gpu, false);
  const ordered = a.first.every((f, k) => f > 0 && (k === 0 || f >= a.first[k - 1]));
  const ok = a.road.every((n) => n > 0) && ordered;
  console.log(`${ok ? 'ok  ' : 'FAIL'} workshop pipeline ${gpu}: ${STEPS.map((s, k) => `${s} ${a.road[k]} (first frame ${a.first[k]})`).join(', ')}; ${a.shots} frames kept in ${a.dir}`);
  if (!ok) failed++;
  const c = await run(gpu, true);
  const caught = c.road[0] > 0 && c.road[2] === 0 && c.road[5] === 0;
  console.log(`${caught ? 'ok   control (benches that never build) stalls as it must' : 'FAIL control did not stall'}: ${STEPS.map((s, k) => `${s} ${c.road[k]}`).join(', ')}`);
  if (!caught) failed++;
}
process.exit(failed ? 1 : 0);
