// The rider stays in the picture through every jump: a race on each hill with one, two and four views (the self-playing
// cart, so the computer's tricks turn the riders in the air), and for every frame drawn with a person's rider in the
// air the rider and the sled as one ball (0.9 m round a point half a metre over the sled: the sled's length and the
// kid sat on it, turned any way by a spin or a flip) through that view's camera as drawn: view.air_cut counts the
// frames where the top of the view cut the ball (every frame of a flight) or a side or the bottom did (once the flight
// is a quarter second old: on the snow the chase camera holds the sled's tail at the bottom edge and swings to a side in
// a turn, and the frame comes round the sled over that quarter second rather than jolt at the lip), view.air_room is the least room it had (the share of the half field
// of view left to the nearest edge). No frame may be cut, some frames must have been in the air, and the highest
// flight must be a real one (2 m on Lantern Ridge, whose giant jump is the test).
//
//   node tests/sledrace-air.mjs [--gpu gl|webgpu] [--hills 0,1,2] [--views 1,2,4]
// The control is the camera of before (SLED_CAM_OLD=1), which rose part of the way with the sled and did not turn
// to keep the rider: on Lantern Ridge it must cut the rider and fail.
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sledrace-air', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'gl'), hills = opt('--hills', '0,1,2').split(',').map(Number), viewsList = opt('--views', '1,2,4').split(',').map(Number);

async function run(hill, views, old) {
  const session = `sledrace-air-${process.pid}-${hill}-${views}-${old ? 1 : 0}`;
  const env = `env SLED_PLAYERS=${views} SLED_HILL=${hill} SLED_SEED=3 SLED_LOOPS=1${old ? ' SLED_CAM_OLD=1' : ''}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('sledrace_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, firstCommand: env }, session);
  try {
    const fields = ['view.air_frames', 'view.air_cut', 'view.air_room', 'view.air_worst', 'sled.air_h', 'sled.races_done', 'sled.players'];
    const r = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 9000 }], fields, stopWhen: { field: 'sled.races_done', equals: 1, every: 30 } }, session, { timeoutMs: 1500000 });
    const f = r.fields;
    return { frames: f['view.air_frames'], cut: f['view.air_cut'], room: f['view.air_room'], worst: f['view.air_worst'], high: Math.max(...f['sled.air_h'].slice(0, views)), done: f['sled.races_done'], players: f['sled.players'] };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
const fmt = (m) => `${m.frames} frames in the air, ${m.cut} with the rider cut by an edge, least room ${(m.room * 100).toFixed(1)}% of the half view (${['the top', 'a side', 'the bottom'][m.worst[1]]}, ${m.worst[0].toFixed(2)} s into a flight, ${m.worst[2].toFixed(2)} m up, view ${m.worst[3] + 1}), highest ${m.high.toFixed(2)} m`;
let failed = 0;
for (const hill of hills) for (const views of viewsList) {
  const m = await run(hill, views, false);
  const ok = m.done === 1 && m.players === views && m.frames > 60 && m.cut === 0 && (hill !== 2 || m.high >= 2);
  console.log(`${ok ? 'ok  ' : 'FAIL'} sledrace air ${gpu} hill ${hill}, ${views} view(s): ${fmt(m)}${m.done === 1 ? '' : ' (the race did not end)'}`);
  if (!ok) failed++;
}
const c = await run(2, 1, true);
if (c.cut === 0) { failed++; console.log(`FAIL control: the old camera cut no rider: ${fmt(c)}`); }
else console.log(`ok   control (the camera of before) fails as it must: ${fmt(c)}`);
process.exit(failed ? 1 : 0);
