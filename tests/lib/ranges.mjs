// Fixed input plans for the gates, as ranges: one input sequence (its look in the same call) or one frame step that
// stops on a debug field, never a press then a read, never a call a frame.
//
//   const f = (await seq(h, tapPlan([[5, 'down'], [20, 'south']], 50), { fields })).fields;
//   const r = await stepTo(h, 54000, { fields, stopWhen: { field: 'game.replay_done', equals: 1 } });
import { call } from './romdev.mjs';

/** steps: [{ports?: [pad, ...], pointer?: {x, y, left}, frames}] (a step without ports holds every pad released). */
export async function seq(h, steps, { fields, stopWhen } = {}) {
  const frames = steps.reduce((n, s) => n + s.frames, 0);
  return call('input', {
    op: 'sequence',
    steps: steps.map((s) => ({ input: { ports: s.ports || [{}], ...(s.pointer ? { pointer: s.pointer } : {}) }, frames: s.frames })),
    ...(fields ? { fields } : {}), ...(stopWhen ? { stopWhen } : {}),
  }, h.session, { timeoutMs: 600000 + frames * 50 });
}

/** n frames (at most, with stopWhen) in one call, the fields read after them. */
export async function stepTo(h, frames, { fields, stopWhen } = {}) {
  return call('frame', { op: 'step', frames, ...(fields ? { fields } : {}), ...(stopWhen ? { stopWhen } : {}) }, h.session, { timeoutMs: 600000 + frames * 50 });
}

/** Taps on a span of `total` frames: [[at, button | [buttons], len = 3], ...] (frames from the span's start), the old
 * timeline entries {frame: at, buttons, until: at + len} as sequence steps. */
export function tapPlan(taps, total) {
  const steps = [];
  let t = 0;
  for (const [at, b, len = 3] of taps) {
    if (at > t) steps.push({ frames: at - t });
    const p = {};
    for (const x of [].concat(b)) p[x] = true;
    steps.push({ ports: [p], frames: len });
    t = at + len;
  }
  if (total > t) steps.push({ frames: total - t });
  return steps;
}

/** The fields under `prefix` without it ({'cr.turn': 1} -> {turn: 1}). */
export function strip(f, prefix) {
  const o = {};
  for (const [k, v] of Object.entries(f || {})) if (k.startsWith(prefix)) o[k.slice(prefix.length)] = v;
  return o;
}

/** Step until `test` (source of a function of the look, {field: value} -> bool) holds, looking every `every` frames,
 * at most maxFrames: one input({op:'policy'}) call that presses nothing. Returns {met, framesRun, fields}. */
export async function waitUntil(h, { fields, test, every = 6, maxFrames = 30000 }) {
  const script = `(() => { const ok = (${test}); return (f) => (ok(f) ? { stop: true } : { hold: ${every} }); })()`;
  const r = await call('input', { op: 'policy', script, fields, maxFrames, every, timeoutMs: 2000 }, h.session, { timeoutMs: 600000 + maxFrames * 50 });
  return { met: !!(r.stopped && r.stopped.reason === 'script'), framesRun: r.framesRun, fields: r.fields };
}
