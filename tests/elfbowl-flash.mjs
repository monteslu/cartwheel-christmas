#!/usr/bin/env node
// elfbowl's flash check: the celebrations swell and fade, never flash (WCAG 2.3.1's general flash threshold, and the
// Harding test's reading of it). A computer bowler (Hard) bowls in elfbowl through romdev until a strike, and the five
// seconds from the strike's count (the banner, the confetti, the warm glow, the cheer) are filmed, a frame every 2 (30 a
// second), and measured: the frame
// cut into windows the size of a quarter of a 10 degree field at the couch (WCAG's area: 341 x 256 of 1024 x 768, scaled
// to the frame), each window's mean relative luminance followed frame to frame. A flash is a pair of opposing changes
// of 0.1 or more where the darker side is below 0.8; more than three in any one second in any window fails.
//
// Control: ELFBOWL_FLASH_CONTROL=1 (the strike's warm glow strobing at 5 Hz) must fail. On GL and on WebGPU.
//
//   node tests/elfbowl-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

const LIN = Array.from({ length: 256 }, (_, i) => { const c = i / 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; });
const SPAN = 300, EVERY = 2;

/** each window's mean relative luminance in one frame */
function windows(img) {
  const ww = Math.round((img.w * 341) / 1024), wh = Math.round((img.h * 256) / 768), out = [];
  for (let y0 = 0; y0 + wh <= img.h; y0 += Math.round(wh / 2))
    for (let x0 = 0; x0 + ww <= img.w; x0 += Math.round(ww / 2)) {
      let s = 0, n = 0;
      for (let y = y0; y < y0 + wh; y += 4) for (let x = x0; x < x0 + ww; x += 4) {
        const i = (y * img.w + x) * 4;
        s += 0.2126 * LIN[img.rgba[i]] + 0.7152 * LIN[img.rgba[i + 1]] + 0.0722 * LIN[img.rgba[i + 2]]; n++;
      }
      out.push(s / n);
    }
  return out;
}
/** the most flashes (pairs of opposing 0.1 changes, the darker under 0.8) in any one second of any window */
function worstFlashes(series, fps) {
  let worst = 0;
  for (const L of series) {
    // the turning points of the series, keeping only swings of 0.1 or more
    const ev = [];
    let lo = L[0], hi = L[0], loT = 0, hiT = 0, dir = 0;
    for (let t = 1; t < L.length; t++) {
      const v = L[t];
      if (v > hi) hi = v, hiT = t;
      if (v < lo) lo = v, loT = t;
      if (dir >= 0 && hi - v >= 0.1 && Math.min(hi, v) < 0.8) { ev.push(t); dir = -1; lo = v; loT = t; hi = v; }
      else if (dir <= 0 && v - lo >= 0.1 && Math.min(lo, v) < 0.8) { ev.push(t); dir = 1; hi = v; hiT = t; lo = v; }
    }
    for (let i = 0; i < ev.length; i++) {
      let n = 0;
      for (let j = i; j < ev.length && ev[j] - ev[i] < fps; j++) n++;
      worst = Math.max(worst, Math.floor(n / 2));
    }
  }
  return worst;
}

async function film(gpu, control) {
  const dir = join(ROOT, 'out/elfbowl-flash', `${gpu}${control ? '-control' : ''}`);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  const h = await openCart('elfbowl', { gpu, seed: 3, tag: control ? 'flash-ctl' : 'flash', load: { firstCommand: `env ELFBOWL_SEATS=c2 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=10${control ? ' ELFBOWL_FLASH_CONTROL=1' : ''}` } });
  try {
    let balls = 0, strikes = 0;
    for (let ball = 0; ball < 22; ball++) {
      // to the end of the next ball: the count, and (on a strike) the celebration starting
      const w = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 4000 }], fields: ['game.strikes', 'game.balls', 'game.done'], stopWhen: { field: 'game.balls', atLeast: balls + 1 } }, h.session, { timeoutMs: 1800000 });
      balls = w.fields['game.balls'];
      if (process.env.FLASH_DEBUG) console.log(JSON.stringify(w.fields), w.framesRun, w.stopped);
      if (w.fields['game.strikes'] > strikes) {
        const looks = [];
        for (let k = 0; k < SPAN / EVERY; k++) looks.push({ frame: k * EVERY + 1, shot: join(dir, `f${String(k).padStart(3, '0')}.png`) });
        await call('frame', { op: 'step', frames: SPAN, looks }, h.session, { timeoutMs: 1800000 });
        const series = [];
        for (let k = 0; k < SPAN / EVERY; k++) {
          const wv = windows(readPng(join(dir, `f${String(k).padStart(3, '0')}.png`)));
          wv.forEach((v, i) => { (series[i] ||= []).push(v); });
        }
        const peak = Math.max(...series.map((q) => Math.max(...q) - Math.min(...q)));
        return { ball, flashes: worstFlashes(series, 60 / EVERY), peak, dir };
      }
      strikes = w.fields['game.strikes'];
      if (w.fields['game.done']) break;
    }
    return { ball: -1 };
  } finally { await h.close(); }
}

let failed = 0;
for (const gpu of gpusArg()) {
  const a = await film(gpu, false);
  if (a.ball < 0) { failed++; console.log(`FAIL elfbowl-flash [${gpu}]: no strike to film in a whole game`); }
  else if (a.flashes > 3) { failed++; console.log(`FAIL elfbowl-flash [${gpu}]: ${a.flashes} flashes in one second (frames in ${a.dir})`); }
  else console.log(`ok   elfbowl-flash [${gpu}]: the strike on ball ${a.ball + 1}: ${a.flashes} flashes in any second (largest swing ${a.peak.toFixed(3)} in a window)`);
  const c = await film(gpu, true);
  if (c.ball < 0) { failed++; console.log(`FAIL elfbowl-flash control [${gpu}]: no strike to film`); }
  else if (c.flashes > 3) console.log(`ok   elfbowl-flash control [${gpu}]: the strobing glow: ${c.flashes} flashes in a second, caught as it must be`);
  else { failed++; console.log(`FAIL elfbowl-flash control [${gpu}]: a 5 Hz strobe read as ${c.flashes} flashes: the check cannot see one`); }
}
process.exit(failed ? 1 : 0);
