// The jumps of a race on Lantern Ridge as frame bursts, for looking at how the camera holds the rider: the self-playing
// cart with one view and with four, a frame every four while the first person's sled is in the air, each named with
// the sled's height over the snow. Writes out/sledrace-air/<views>v/<n>-<height>m.png.
//
//   node games/sledrace/tools/jump-burst.mjs [--gpu gl|webgpu] [--views 1,4] [--hill 2]
import { mkdirSync, renameSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { call, cartPath, ROOT } from '../../../tests/lib/romdev.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'gl'), hill = +opt('--hill', '2');
for (const views of opt('--views', '1,4').split(',').map(Number)) {
  const out = resolve(ROOT, `out/sledrace-air/${views}v`);
  rmSync(out, { recursive: true, force: true });
  mkdirSync(out, { recursive: true });
  const session = `sledrace-burst-${process.pid}-${views}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('sledrace_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1,
    firstCommand: `env SLED_PLAYERS=${views} SLED_HILL=${hill} SLED_SEED=3 SLED_LOOPS=1` }, session);
  try {
    const script = `(() => { let heights = []; return (f) => {
      const air = f['sled.air'][0] && f['sled.state'] === 2, y = f['view.rider_y'];
      if (air) heights.push(+y.toFixed(2));
      return { ports: [{}], shot: !!air, stop: f['sled.races_done'] >= 1 || f['sled.finish'][0] > 0, result: { heights } };
    }; })()`;
    const r = await call('input', { op: 'policy', script, fields: ['sled.air', 'sled.state', 'view.rider_y', 'sled.races_done', 'sled.finish'], every: 4, maxFrames: 9000, shots: { dir: out, prefix: 'f' } }, session, { timeoutMs: 1500000 });
    const shots = (r.shots || []).map((s) => (typeof s === 'string' ? s : s.path)), hs = (r.result && r.result.heights) || [];
    shots.forEach((p, k) => renameSync(p, join(out, `${String(k).padStart(3, '0')}-${(hs[k] ?? 0).toFixed(2)}m.png`)));
    console.log(`${views} view(s): ${shots.length} frames in the air in ${out}, highest ${Math.max(0, ...hs).toFixed(2)} m`);
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
