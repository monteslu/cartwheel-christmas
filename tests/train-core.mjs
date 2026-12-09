// Tinsel Tracks' core moments, played and filmed through romdev on GL and WebGPU: a kid lays a piece (it drops in with
// a bounce and a puff of snow), the train runs onto it, over the river on a bridge (the Frozen River), through the
// mountain (Mountain Pass), a switch thrown and the train taking the loop past the station, a toy wagon hopping onto
// the train (the Switch Yard), and the arrival at the station with confetti. For each, the run stops the moment it
// happens (train.events, one bit a kind: 1 a piece laid, 2 a wagon coupled, 4 onto a bridge, 8 into a tunnel, 16
// arrived) and takes a burst of frames from there (out/train-core/<gpu>/<moment>-<k>.png, to look at); a burst whose
// frames are all alike fails (nothing moved). The control (TRAIN_IDLE=1 TRAIN_CPU=0: nobody lays track) must see no
// event.
//
//   node tests/train-core.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, gpusArg, openCart, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'train-core', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const MOMENTS = [
  { name: 'place', level: 0, bit: 1 },
  { name: 'bridge', level: 1, bit: 4 },
  { name: 'tunnel', level: 2, bit: 8 },
  { name: 'couple', level: 3, bit: 2, also: 'train.switches' },
  { name: 'arrive', level: 3, bit: 16, burst: [0, 30, 60, 100, 150, 200] },
];
/* the mean absolute difference of two frames, 0..255 a channel */
function diff(a, b) {
  const x = readImage(a), y = readImage(b);
  if (x.w !== y.w || x.h !== y.h) throw new Error(`${a} and ${b} differ in size`);
  const n = Math.min(x.rgba.length, y.rgba.length);
  let s = 0;
  for (let i = 0; i < n; i++) s += Math.abs(x.rgba[i] - y.rgba[i]);
  return s / n;
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const out = join(ROOT, 'out/train-core', gpu);
  mkdirSync(out, { recursive: true });
  for (const m of MOMENTS) {
    const h = await openCart('train_auto', { gpu, tag: `core-${m.name}-${gpu}`, load: { firstCommand: `env TRAIN_PLAYERS=1 TRAIN_LEVEL=${m.level} TRAIN_SEED=2 TRAIN_CPU=2` } });
    try {
      /* run until the event's bit is set: a policy that looks every 2 frames and stops on it */
      const pol = await call('input', { op: 'policy', fields: ['train.events', 'train.switches'], every: 2, maxFrames: 9000,
        script: `(f) => ({ ports: [{}], stop: (f['train.events'] & ${m.bit}) !== 0 })` }, h.session, { timeoutMs: 900000 });
      const ev = pol.fields['train.events'];
      if (!(ev & m.bit)) { failed++; console.log(`FAIL train core ${gpu} ${m.name}: never happened in ${pol.framesRun} frames (events ${ev})`); continue; }
      const burst = m.burst || [0, 6, 12, 20, 30, 45];
      const looks = burst.map((f, k) => ({ frame: f, shot: join(out, `${m.name}-${k}.png`) }));
      const s = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: burst[burst.length - 1] + 1 }], looks, fields: ['train.switches'] }, h.session);
      const shots = s.lookResults.map((l) => l.shots[0].path);
      const moved = diff(shots[0], shots[shots.length - 1]);
      const ok = moved > 0.4 && (!m.also || s.fields[m.also] > 0);
      if (!ok) failed++;
      console.log(`${ok ? 'ok  ' : 'FAIL'} train core ${gpu} ${m.name}: at frame ${pol.framesRun}, the burst moved ${moved.toFixed(2)}${m.also ? `, ${m.also} ${s.fields[m.also]}` : ''} (${shots[0]})`);
    } finally { await h.close(); }
  }
}
// the control: nobody lays track: no event at all
{
  const h = await openCart('train_auto', { gpu: 'gl', tag: 'core-control', load: { firstCommand: 'env TRAIN_PLAYERS=1 TRAIN_LEVEL=3 TRAIN_IDLE=1 TRAIN_CPU=0' } });
  try {
    await h.step(3000);
    const ev = (await h.state())['train.events'];
    if (ev === 0) console.log('ok   control (nobody lays track) sees no event, as it must');
    else { failed++; console.log(`FAIL control: events ${ev} with nobody laying track`); }
  } finally { await h.close(); }
}
process.exit(failed ? 1 : 0);
