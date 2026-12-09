// Twinkle Tree's core moment, played and looked at as a burst of frames on romdev (GL and WebGPU): computer kids
// decorate (the autopilot plays the person's tree), and the first pop is caught: a line of three swells and bursts
// into glitter, the ones above drop, and the tree's next stage of lights swells in. Checked: a burst happened
// (orn.bursts), the glitter is on screen in the frames after it (bright, coloured pixels round the burst's place,
// orn.burst_xy, against the frame before it), and the tree lit a stage (orn.stage_lit) within a second of the pop.
// The frames are kept (out/ornaments-pop/<gpu>/) to be looked at. The control (ORN_NOMATCH=1: nothing ever pops) must
// fail: no burst in the frames given.
//
//   node tests/ornaments-pop.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ornaments-pop', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
// bright, saturated pixels (glitter is drawn several times white in its colour) in a box round (cx, cy)
function sparkles(png, cx, cy) {
  const img = readImage(png), R = Math.round(img.h * 0.11);
  let n = 0;
  for (let y = Math.max(0, Math.round(cy * img.h) - R); y < Math.min(img.h, Math.round(cy * img.h) + R); y++)
    for (let x = Math.max(0, Math.round(cx * img.w) - R); x < Math.min(img.w, Math.round(cx * img.w) + R); x++) {
      const i = (y * img.w + x) * 4, r = img.rgba[i], g = img.rgba[i + 1], b = img.rgba[i + 2];
      if (Math.max(r, g, b) > 235 && Math.max(r, g, b) - Math.min(r, g, b) > 40) n++;
    }
  return n;
}

async function run(gpu, control) {
  const session = `ornaments-pop-${process.pid}-${gpu}-${control}`;
  const dir = join(ROOT, `out/ornaments-pop/${gpu}${control ? '-control' : ''}`);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('ornaments_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1,
    firstCommand: `env ORN_PLAYERS=1 ORN_CPU=2 ORN_SEED=4${control ? ' ORN_NOMATCH=1' : ''}` }, session);
  try {
    // to the frame before the first burst (a pop swells for 9 ticks, then bursts)
    const a = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 3000 }], stopWhen: { field: 'orn.bursts', atLeast: 1 }, fields: ['orn.bursts', 'orn.stage_lit', 'orn.burst_xy'] }, session, { timeoutMs: 1800000 });
    if (!a.stopped) return { bursts: a.fields['orn.bursts'] || 0 };
    const before = a.fields['orn.stage_lit'][0], xy = a.fields['orn.burst_xy'];
    // the burst, frame by frame
    const looks = [];
    for (let f = 0; f <= 60; f += 3) looks.push({ frame: f, shot: join(dir, `burst-${String(f).padStart(2, '0')}.png`), fields: ['orn.stage_lit', 'orn.bursts'] });
    const b = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 61 }], looks }, session, { timeoutMs: 1800000 });
    const L = b.lookResults;
    const s0 = sparkles(L[0].shots[0].path || L[0].shots[0], xy[0], xy[1]);
    const peak = Math.max(...L.slice(1, 6).map((l) => sparkles(l.shots[0].path || l.shots[0], xy[0], xy[1])));
    const after = Math.max(...L.map((l) => l.fields['orn.stage_lit'][0]));
    return { bursts: a.fields['orn.bursts'], s0, peak, before, after, dir };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const o = await run(gpu, false);
  const ok = o.bursts >= 1 && o.peak >= o.s0 + 25 && o.after > o.before;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ornaments pop ${gpu}: ${o.bursts} burst(s); glitter pixels ${o.s0} before, ${o.peak} at the burst; stages lit ${o.before} -> ${o.after}; frames in ${o.dir}`);
  if (!ok) failed++;
}
{
  const c = await run('gl', true);
  if (c.bursts === 0) console.log('ok   control (nothing ever pops) fails as it must: no burst in 3000 frames');
  else { failed++; console.log(`FAIL control: ${c.bursts} burst(s) with nothing able to pop`); }
}
process.exit(failed ? 1 : 0);
