#!/usr/bin/env node
// elfbowl's strike look: the celebration keeps the elves and the deck rich and colourful, never washes them out. A
// computer bowler (Hard) bowls through romdev until a strike, and the frame at the top of the celebration's warm glow
// (24 frames after the count) is measured against the same strike with the glow left out (ELFBOWL_FX_OFF=glow, the
// same seed, so the same ball): the mean saturation of the picture below the score cards, and its share of washed
// pixels (bright, pale and warm: value over 0.85, saturation under 0.45, red the largest). The glow may add at most 4
// points of washed pixels and take at most 0.035 of saturation.
//
// Control: ELFBOWL_STRIKE_OLD_GLOW=1 (the strong orange swell that washed the strike out) must fail. On GL and WebGPU.
//
//   node tests/elfbowl-strike.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

const PEAK = 24, MAX_WASH = 4, MAX_SAT_DROP = 0.035;

function measure(file) {
  const img = readPng(file);
  let S = 0, wash = 0, n = 0;
  for (let y = Math.floor(img.h * 0.15); y < img.h; y += 2) for (let x = 0; x < img.w; x += 2) {
    const i = (y * img.w + x) * 4, r = img.rgba[i] / 255, g = img.rgba[i + 1] / 255, b = img.rgba[i + 2] / 255;
    const mx = Math.max(r, g, b), mn = Math.min(r, g, b), s = mx ? (mx - mn) / mx : 0;
    S += s; n++;
    if (mx > 0.85 && s < 0.45 && r >= g && r >= b) wash++;
  }
  return { sat: S / n, wash: (100 * wash) / n };
}

async function strikeFrame(gpu, extra, file) {
  const h = await openCart('elfbowl', { gpu, seed: 3, tag: 'strike', load: { firstCommand: `env ELFBOWL_SEATS=c2 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=10 ${extra}` } });
  try {
    let balls = 0, strikes = 0;
    for (let ball = 0; ball < 22; ball++) {
      const w = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 4000 }], fields: ['game.strikes', 'game.balls', 'game.done'], stopWhen: { field: 'game.balls', atLeast: balls + 1 } }, h.session, { timeoutMs: 1800000 });
      balls = w.fields['game.balls'];
      if (w.fields['game.strikes'] > strikes) {
        await call('frame', { op: 'step', frames: PEAK, looks: [{ frame: PEAK, shot: file }] }, h.session, { timeoutMs: 600000 });
        return { ball, ...measure(file) };
      }
      strikes = w.fields['game.strikes'];
      if (w.fields['game.done']) break;
    }
    return { ball: -1 };
  } finally { await h.close(); }
}

let failed = 0;
for (const gpu of gpusArg()) {
  const dir = join(ROOT, 'out/elfbowl-strike', gpu);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  const base = await strikeFrame(gpu, 'ELFBOWL_FX_OFF=glow', join(dir, 'no-glow.png'));
  if (base.ball < 0) { failed++; console.log(`FAIL elfbowl-strike [${gpu}]: no strike in a whole game`); continue; }
  const judge = (r) => {
    const dw = r.wash - base.wash, ds = base.sat - r.sat;
    return { ok: dw <= MAX_WASH && ds <= MAX_SAT_DROP, text: `washed ${r.wash.toFixed(1)}% (+${dw.toFixed(1)} over no glow), saturation ${r.sat.toFixed(3)} (${ds >= 0 ? '-' : '+'}${Math.abs(ds).toFixed(3)})` };
  };
  const a = await strikeFrame(gpu, '', join(dir, 'strike.png'));
  if (a.ball !== base.ball) { failed++; console.log(`FAIL elfbowl-strike [${gpu}]: the strike came on ball ${a.ball + 1}, not ${base.ball + 1}: the runs differ`); continue; }
  const ja = judge(a);
  if (ja.ok) console.log(`ok   elfbowl-strike [${gpu}]: the strike on ball ${a.ball + 1}: ${ja.text}`);
  else { failed++; console.log(`FAIL elfbowl-strike [${gpu}]: the strike washes out: ${ja.text} (frames in ${dir})`); }
  const c = await strikeFrame(gpu, 'ELFBOWL_STRIKE_OLD_GLOW=1', join(dir, 'control.png'));
  const jc = c.ball === base.ball ? judge(c) : { ok: true, text: `no matching strike (ball ${c.ball + 1})` };
  if (!jc.ok) console.log(`ok   elfbowl-strike control [${gpu}]: the old orange swell: ${jc.text}, caught as it must be`);
  else { failed++; console.log(`FAIL elfbowl-strike control [${gpu}]: the old orange swell passed: ${jc.text}`); }
}
process.exit(failed ? 1 : 0);
