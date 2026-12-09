#!/usr/bin/env node
// elfbowl's aim on the pad, through romdev: the line turns smoothly, eases in and out, and covers the lane.
//
// A person (the helper off) on the turn card presses on, then holds right on the d-pad, lets go, holds left, lets go,
// then pushes the stick a little and lets go. Every frame the line's angle is read (shot.aim_deg). The line must:
//   - never move more than 0.2 degrees from one frame to the next (the whole range is 12: no jumps),
//   - never change its pace by more than 0.03 degrees a frame (no steps, no snaps: it eases in and out),
//   - reach both ends of its range (the d-pad covers the lane, gutters included) and come to rest when let go,
// (The stick's light push is judged in tests/elfbowl-sim.mjs on bw_shot_pad itself: romdev hands a cart the d-pad, not
// analog stick deflection; the push stays in the schedule and must not move the line in steps either.)
// Control: ELFBOWL_AIM_STEPPED=1 (the line jumps a degree at a time) must fail. --shots keeps a frame every 10 of
// the sweep in out/elfbowl-aim/<gpu>/. On GL and WebGPU.
//
//   node tests/elfbowl-aim.mjs [--gpu gl|webgpu|gl,webgpu] [--shots]
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, ROOT } from './lib/romdev.mjs';

const MAX_STEP = 0.2, MAX_JERK = 0.03;
// the schedule after the turn card: [frames, port]
const LEGS = [[90, { right: true }], [30, {}], [180, { left: true }], [30, {}], [60, { axes: { lx: 0.35 } }], [40, {}]];

async function sweep(gpu, control, dir) {
  const h = await openCart('elfbowl', { gpu, seed: 5, tag: `aim${control ? '-ctl' : ''}`,
    load: { firstCommand: `env ELFBOWL_SEATS=p ELFBOWL_SKIP_SETUP=1 ELFBOWL_HELPER=0${control ? ' ELFBOWL_AIM_STEPPED=1' : ''}` } });
  try {
    // to the aim: the turn card, then a press on
    await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 2400 }], fields: ['game.state'], stopWhen: { field: 'game.state', equals: 2 } }, h.session, { timeoutMs: 600000 });
    await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 30 }, { input: { ports: [{ south: true }] }, frames: 3 }, { input: { ports: [{}] }, frames: 600 }],
      fields: ['game.state'], stopWhen: { field: 'game.state', equals: 3 } }, h.session, { timeoutMs: 600000 });
    await call('frame', { op: 'step', frames: 20 }, h.session);
    const total = LEGS.reduce((s, l) => s + l[0], 0);
    const looks = [];
    for (let f = 0; f <= total; f++) looks.push({ frame: f, fields: ['shot.aim_deg', 'game.state'], ...(dir && f % 10 === 0 ? { shot: join(dir, `${control ? 'control-' : ''}aim-${String(f).padStart(3, '0')}.png`) } : {}) });
    const r = await call('input', { op: 'sequence', steps: LEGS.map(([frames, port]) => ({ input: { ports: [port] }, frames })), looks }, h.session, { timeoutMs: 1800000 });
    return r.lookResults.map((l) => ({ f: l.frame, a: l.fields['shot.aim_deg'], st: l.fields['game.state'] }));
  } finally { await h.close(); }
}

function judge(rows) {
  const bad = [];
  if (rows.some((r) => r.st !== 3)) bad.push('left the aim during the sweep');
  let step = 0, jerk = 0;
  for (let i = 1; i < rows.length; i++) {
    const d = rows[i].a - rows[i - 1].a;
    step = Math.max(step, Math.abs(d));
    if (i > 1) jerk = Math.max(jerk, Math.abs(d - (rows[i - 1].a - rows[i - 2].a)));
  }
  const lo = Math.min(...rows.map((r) => r.a)), hi = Math.max(...rows.map((r) => r.a));
  const at = (f) => rows.find((r) => r.f === f).a;
  // the d-pad's pace in the middle of the left hold, the stick's in the middle of its push
  const padPace = Math.abs(at(200) - at(190)) / 10, stickPace = Math.abs(at(360) - at(350)) / 10;
  const rest = Math.abs(at(330) - at(329)); // a frame, half a second after the d-pad was let go
  if (step > MAX_STEP) bad.push(`the line jumped ${step.toFixed(3)} degrees in a frame (> ${MAX_STEP})`);
  if (jerk > MAX_JERK) bad.push(`its pace changed ${jerk.toFixed(3)} degrees a frame at once (> ${MAX_JERK}): a step or a snap`);
  if (lo > -5.5 || hi < 5.5) bad.push(`it covered ${lo.toFixed(2)} to ${hi.toFixed(2)} degrees, not the lane (+-5.5)`);
  if (rest > 0.01) bad.push(`it still turned ${rest.toFixed(3)} degrees a frame half a second after it was let go`);
  return { bad, step, jerk, lo, hi, padPace, stickPace };
}

let failed = 0;
const shots = process.argv.includes('--shots');
for (const gpu of gpusArg()) {
  const dir = join(ROOT, 'out/elfbowl-aim', gpu);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  const a = judge(await sweep(gpu, false, shots ? dir : null));
  const text = `largest step ${a.step.toFixed(3)} deg/frame, largest change of pace ${a.jerk.toFixed(4)}, range ${a.lo.toFixed(2)}..${a.hi.toFixed(2)}, d-pad ${a.padPace.toFixed(3)} and then ${a.stickPace.toFixed(3)} after a light push`;
  if (a.bad.length) failed++, console.log(`FAIL elfbowl-aim [${gpu}]: ${text}: ${a.bad.join('; ')}`);
  else console.log(`ok   elfbowl-aim [${gpu}]: ${text}`);
  const c = judge(await sweep(gpu, true, null));
  if (c.bad.length) console.log(`ok   elfbowl-aim [${gpu}] control fails as it must: ${c.bad.join('; ')}`);
  else failed++, console.log(`FAIL elfbowl-aim [${gpu}] control: the stepped line passed (largest step ${c.step.toFixed(3)})`);
}
process.exit(failed ? 1 : 0);
