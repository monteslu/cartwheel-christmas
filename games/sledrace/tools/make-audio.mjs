// sledrace's sounds and music, composed and synthesised here (no samples, no third-party music): a jolly race theme
// with sleigh bells, a cosy title theme, a results fanfare, and the effects (bells and snow hiss that follow speed,
// presents, gates, landings, tricks, the countdown). The synthesisers and the sequencer are the racer example's
// (tools/audio/, MIT). Every song is a seamless loop.
//   node games/sledrace/tools/make-audio.mjs        writes games/sledrace/assets/audio/*.ogg
import { mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import * as L from './audio/audiolib.mjs';
import { useSR } from './audio/audiolib.mjs';
import { Song, synth, pluck, mallet, organ, flute, SCALES, CHORD, finish, DRUM } from './audio/musiclib.mjs';

useSR(32000);
const SR = 32000;
const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'audio');
const TMP = join(HERE, 'out', 'audio');
mkdirSync(OUT, { recursive: true });
const R = L.rng(0x51ed);
const noise = () => R.noise();
const nbuf = (sec) => { const a = L.buf(sec); for (let i = 0; i < a.length; i++) a[i] = noise(); return a; };

// ── instruments ───────────────────────────────────────────────────────
/* sleigh bells: a cluster of small inharmonic jingles, each a burst of bright partials */
function jingle(v = 1, len = 0.35) {
  const out = L.buf(len);
  for (let k = 0; k < 7; k++) {
    const f0 = 3800 + R() * 3600, t0 = R() * 0.03, d = 14 + R() * 10;
    for (let i = Math.round(t0 * SR); i < out.length; i++) {
      const t = i / SR - t0;
      out[i] += (Math.sin(L.TAU * f0 * t) + 0.6 * Math.sin(L.TAU * f0 * 1.51 * t) + 0.4 * Math.sin(L.TAU * f0 * 2.27 * t)) * Math.exp(-t * d) * 0.12;
    }
  }
  const n = nbuf(len); L.hp(n, 6000);
  for (let i = 0; i < out.length; i++) out[i] += n[i] * Math.exp(-i / SR * 40) * 0.25;
  return out.map((x) => x * v);
}
const glock = mallet({ ratios: [1, 2.76, 5.4, 8.9], amps: [1, 0.4, 0.18, 0.08], dec: 3.2, knock: 0.2, bell: 0.6 });
const celesta = mallet({ ratios: [1, 4.0, 10.2], amps: [1, 0.25, 0.08], dec: 2.4, knock: 0.1, bell: 0.3 });
const pizz = pluck({ bright: 0.5, damp: 0.994, ring: 0.25 });
const bass = synth({ osc: [['tri', 0, 1]], sub: 0.4, a: 0.005, d: 0.15, s: 0.6, r: 0.08, cut: 900, q: 0.6 });
const brass = synth({ osc: [['saw', -6, 0.6], ['saw', 6, 0.6]], a: 0.03, d: 0.2, s: 0.7, r: 0.12, cut: 2200, q: 0.7, envAmt: 0.8 });
const keys = organ({ bars: [1, 0.6, 0.35, 0.2, 0.08, 0.1], r: 0.06 });
const whistle = flute({ breath: 0.08, vibRate: 5.5, vibDepth: 0.01 });

const M = (...bars) => bars.map((b, i) => { const n = b.trim().split(/\s+/).length; if (n !== 16) throw new Error(`bar ${i}: ${n} steps`); return b.trim(); }).join(' ');
function chords(S, bus, inst, bar0, prog, root, pat = 'x...x...x...x...', vel = 0.6, oct = 0) {
  prog.forEach(([deg, q], k) => {
    const r = root + SCALES.major[(deg - 1) % 7] + 12 * oct;
    for (let i = 0; i < 16; i++) if (pat[i] === 'x') for (const t of CHORD[q]) S.n(bus, inst, bar0 + k, i, 2, r + t, vel);
  });
}
function bassline(S, bar0, prog, root, pat = '1...5...1...5.3.') {
  prog.forEach(([deg, q], k) => {
    const r = root - 24 + SCALES.major[(deg - 1) % 7], t = CHORD[q];
    for (let i = 0; i < 16; i++) {
      const c = pat[i];
      if (c === '.') continue;
      const m = c === '1' ? r : c === '5' ? r + 7 : c === '3' ? r + t[1] : c === '8' ? r + 12 : r;
      S.n('bass', bass, bar0 + k, i, 2, m, 0.9);
    }
  });
}

// ── the race: D major, 152 bpm, sleigh bells on the eighths, a glockenspiel tune over bouncing bass ──
function race() {
  const S = new Song({ bpm: 152, bars: 16, swing: 0.08, tail: 3, seed: 3 });
  S.addBus('drums', { gain: 0.8, rev: 0.08 }).addBus('bells', { gain: 0.5, pan: 0.25, rev: 0.12 }).addBus('bass', { gain: 0.9, duck: 0.2 })
    .addBus('lead', { gain: 0.75, pan: -0.1, rev: 0.25, dly: 0.12 }).addBus('chords', { gain: 0.45, pan: 0.15, rev: 0.2, chorusOn: true }).addBus('brass', { gain: 0.4, rev: 0.2 });
  const root = 62;
  const A = [[1, 'M'], [4, 'M'], [5, '7'], [1, 'M'], [6, 'm'], [4, 'M'], [2, 'm'], [5, '7']];
  const B = [[4, 'M'], [1, 'M'], [4, 'M'], [5, '7'], [6, 'm'], [2, 'm'], [5, '7'], [1, 'M']];
  const prog = [...A, ...B];
  for (let b = 0; b < 16; b++) {
    S.grid('drums', b, { kick: 'x.......x.......', snare: '....x.......x...', hat: b % 4 === 3 ? 'x.x.x.x.x.xxx.x.' : 'x.x.x.x.x.x.x.x.' }, { kick: ['kick', { f0: 130, f1: 50 }], snare: ['snare', { bright: 1.2, body: 0.4 }], hat: ['hat'] });
    for (let i = 0; i < 16; i += 2) S.put('bells', jingle(i % 4 === 0 ? 1 : 0.65), S.t(b, i));
  }
  bassline(S, 0, prog, root, '1...5...1.5.3...');
  chords(S, 'chords', keys, 0, prog, root, '..x...x...x...x.', 0.35);
  // the tune: two eight-bar phrases (degrees of D major; ' an octave up)
  S.line('lead', glock, 0, M(
    "3 . 3 . 5 . 3 . 2 . 1 . 2 . 3 .", "4 . 6 . 6 . 5 - 4 . 3 . 2 . . .",
    "5 . 5 . 4 . 3 . 4 . 5 . 2 . . .", "3 . 3 . 4 . 5 . 1' - - . . . . .",
    "6 . 6 . 5 . 6 . 1' . 6 . 5 . 3 .", "4 . 4 . 6 . 4 . 3 . 2 . 1 . . .",
    "2 . 3 . 4 . 2 . 5 . 4 . 3 . 2 .", "5 - - . 7, . 2 . 5 - - . . . . .",
  ), SCALES.major, root + 12, { vel: 0.9 });
  S.line('lead', glock, 8, M(
    "1' . 7 . 6 . 7 . 1' . 5 . 3 . 5 .", "6 . 5 . 4 . 6 . 5 - - . . . . .",
    "4 . 5 . 6 . 4 . 3 . 4 . 5 . 3 .", "2 . 3 . 4 . 6 . 5 - - . . . . .",
    "3 . 3 . 5 . 3 . 6 . 5 . 4 . 3 .", "2 . 4 . 6 . 4 . 2 . 1 . 7, . 6, .",
    "5, . 7, . 2 . 4 . 6 . 5 . 4 . 2 .", "1 - - . 3 . 5 . 1' - - . . . . .",
  ), SCALES.major, root + 12, { vel: 0.9 });
  // brass answers at the ends of the phrases
  for (const b of [3, 7, 11, 15]) for (const [i, d] of [[8, 5], [10, 6], [12, 7]]) S.n('brass', brass, b, i, 2, root + SCALES.major[(d - 1) % 7], 0.6);
  return finish(S.mix({ revSize: 0.8, duckDepth: 0.25 }), { rms: 0.13 });
}

// ── the title: G major, 108 bpm, celesta and pizzicato, a soft whistle ──
function title() {
  const S = new Song({ bpm: 108, bars: 16, swing: 0.12, tail: 4, seed: 5 });
  S.addBus('bells', { gain: 0.35, pan: 0.3, rev: 0.3 }).addBus('bass', { gain: 0.7 }).addBus('pizz', { gain: 0.6, pan: -0.2, rev: 0.3 })
    .addBus('lead', { gain: 0.65, rev: 0.4, dly: 0.2 }).addBus('chords', { gain: 0.35, rev: 0.35, chorusOn: true });
  const root = 67;
  const prog = [[1, 'M'], [6, 'm'], [4, 'M'], [5, '7'], [1, 'M'], [3, 'm'], [4, 'M'], [5, '7'], [4, 'M'], [5, 'M'], [3, 'm'], [6, 'm'], [2, 'm'], [5, '7'], [1, 'M'], [1, 'M']];
  for (let b = 0; b < 16; b++) for (const i of [0, 6, 8, 14]) S.put('bells', jingle(0.5, 0.5), S.t(b, i));
  bassline(S, 0, prog, root - 12, '1.......5.......');
  chords(S, 'pizz', pizz, 0, prog, root - 12, 'x...x.x.x...x.x.', 0.45);
  chords(S, 'chords', keys, 0, prog, root, 'x...............', 0.3);
  S.line('lead', celesta, 0, M(
    "5 . . 3 4 . 5 . 6 . 5 . 3 . . .", "6 . . 5 6 . 1' . 3' . 2' . 1' . . .",
    "6 . . 5 4 . 6 . 5 . 4 . 3 . . .", "2 . . 3 4 . 5 . 2 - - . . . . .",
    "5 . . 3 4 . 5 . 6 . 5 . 3 . . .", "5 . . 6 7 . 1' . 2' . 1' . 7 . . .",
    "6 . . 5 4 . 3 . 4 . 6 . 1' . . .", "7 . . 6 5 . 4 . 2 - - . . . . .",
  ), SCALES.major, root, { vel: 0.8 });
  S.line('lead', whistle, 8, M(
    "1' - - . 7 . 6 . 5 - - . 4 . 3 .", "5 - - . 6 . 7 . 1' - - . . . . .",
    "3' - - . 2' . 1' . 7 - - . 6 . 5 .", "6 - - . 4 . 6 . 5 - - . . . . .",
    "4 - - . 5 . 6 . 2 - - . 3 . 4 .", "5 - - . 4 . 3 . 2 - - . . . . .",
    "1 . . 3 5 . 1' . 3' . 2' . 1' . 5 .", "1' - - - - - - - . . . . . . . .",
  ), SCALES.major, root, { vel: 0.55 });
  return finish(S.mix({ revSize: 0.86 }), { rms: 0.11 });
}

// ── the results: a bright fanfare in C, 126 bpm, eight bars that loop ──
function results() {
  const S = new Song({ bpm: 126, bars: 8, swing: 0.05, tail: 3, seed: 9 });
  S.addBus('drums', { gain: 0.7, rev: 0.1 }).addBus('bells', { gain: 0.45, rev: 0.2 }).addBus('bass', { gain: 0.8 })
    .addBus('brass', { gain: 0.55, rev: 0.25 }).addBus('lead', { gain: 0.75, rev: 0.3 });
  const root = 60;
  const prog = [[1, 'M'], [4, 'M'], [1, 'M'], [5, '7'], [6, 'm'], [4, 'M'], [5, '7'], [1, 'M']];
  for (let b = 0; b < 8; b++) {
    S.grid('drums', b, { kick: 'x.....x.x.......', snare: '....x.......x.x.', hat: 'x.x.x.x.x.x.x.x.' });
    for (let i = 0; i < 16; i += 4) S.put('bells', jingle(0.8), S.t(b, i));
  }
  bassline(S, 0, prog, root, '1.5.1.5.1.5.3.5.');
  chords(S, 'brass', brass, 0, prog, root, 'x.....x.....x...', 0.45);
  S.line('lead', glock, 0, M(
    "1 . 3 . 5 . 1' - - . 5 . 1' - - .", "6 . 1' . 6 . 4 - - . 5 . 6 . 5 .",
    "3 . 5 . 1' . 3' - - . 2' . 1' . 5 .", "4 . 5 . 6 . 7 - - . 2' . 7 . 5 .",
    "6 . 5 . 6 . 1' - - . 6 . 3 . 6 .", "4 . 6 . 1' . 4' - - . 3' . 2' . 1' .",
    "7 . 2' . 5 . 7 . 2' . 4' . 2' . 7 .", "1' - - - 5 - - - 1' - - - . . . .",
  ), SCALES.major, root + 12, { vel: 0.9 });
  return finish(S.mix({ revSize: 0.82 }), { rms: 0.13 });
}

// ── effects ───────────────────────────────────────────────────────────
const env = (t, a, d) => (t < a ? t / a : Math.exp(-(t - a) * d));
const tone = (f, t) => Math.sin(L.TAU * f * t);
function seamLoop(a, fade = 0.08) { /* a crossfade of the tail onto the head so it loops without a click */
  const n = Math.round(fade * SR), out = a.slice(0, a.length - n);
  for (let i = 0; i < n; i++) { const k = i / n; out[i] = out[i] * k + a[a.length - n + i] * (1 - k); }
  return out;
}
const SFX = {
  /* the bells on the sled: a jingle loop the game plays faster and louder with speed */
  bells_loop: () => { const a = L.buf(2.1); for (let k = 0; k < 12; k++) L.addInto(a, jingle(0.6 + 0.4 * (k % 2), 0.4), Math.round((k * 0.175 + R() * 0.02) * SR)); return seamLoop(a); },
  /* runners on snow: a soft filtered hiss with a slow crunch */
  snow_loop: () => { const a = nbuf(2.2); L.bp(a, 2400, 0.5); const c = nbuf(2.2); L.lp(c, 500); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * (0.6 + 0.4 * Math.sin(L.TAU * 1.3 * t)) * 0.5 + c[i] * 0.4; } return seamLoop(a); },
  present: () => { const a = L.buf(0.7); [0, 4, 7, 12].forEach((s, k) => { const f = 1046.5 * Math.pow(2, s / 12); for (let i = Math.round(k * 0.055 * SR); i < a.length; i++) { const t = i / SR - k * 0.055; a[i] += (tone(f, t) + 0.3 * tone(f * 2.76, t)) * env(t, 0.004, 7) * 0.25; } }); return a; },
  gate: () => { const a = nbuf(0.8); L.bp(a, 1800, 0.7); const b = L.buf(0.8); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.8)) * 0.6; b[i] = (tone(1568, t) + tone(2093, t)) * env(t, 0.01, 4) * 0.18 * (t > 0.15 ? 1 : 0); } return L.mixArrays(a, b); },
  poof: () => { const a = nbuf(0.6); L.lp(a, 1400); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.005, 9) * 0.9 + tone(90 - 40 * t, t) * env(t, 0.002, 14) * 0.6; } return a; },
  land: () => { const a = nbuf(0.45); L.lp(a, 900); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.003, 12) * 0.9 + tone(70, t) * env(t, 0.002, 18) * 0.7; } return a; },
  launch: () => { const a = nbuf(0.5); L.bp(a, 1200, 0.6); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.5)) * 0.5; } return a; },
  trick: () => { const a = L.buf(0.5); for (let i = 0; i < a.length; i++) { const t = i / SR, f = 880 * (1 + t * 1.2); a[i] = (tone(f, t) + 0.4 * tone(f * 2, t)) * env(t, 0.005, 6) * 0.35; } return a; },
  trick_land: () => { const a = L.buf(0.9); [0, 4, 7, 12, 16].forEach((s, k) => { const f = 784 * Math.pow(2, s / 12); for (let i = Math.round(k * 0.045 * SR); i < a.length; i++) { const t = i / SR - k * 0.045; a[i] += (tone(f, t) + 0.25 * tone(f * 3, t)) * env(t, 0.004, 5) * 0.22; } }); return a; },
  wobble: () => { const a = L.buf(0.6); for (let i = 0; i < a.length; i++) { const t = i / SR, f = 220 + 60 * Math.sin(L.TAU * 9 * t); a[i] = Math.sin(L.TAU * f * t) * env(t, 0.01, 5) * 0.4; } return a; },
  bump: () => { const a = nbuf(0.3); L.lp(a, 700); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.002, 20) + tone(120, t) * env(t, 0.002, 25) * 0.5; } return a; },
  count: () => { const a = L.buf(0.35); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(880, t) + 0.3 * tone(1760, t)) * env(t, 0.005, 9) * 0.4; } return a; },
  go: () => { const a = L.buf(1.2); [0, 4, 7, 12].forEach((s) => { const f = 523.25 * Math.pow(2, s / 12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] += (tone(f, t) + 0.5 * tone(f * 2, t) + 0.2 * tone(f * 3, t)) * env(t, 0.01, 2.2) * 0.14; } }); L.addInto(a, jingle(1, 0.6), 0); return a; },
  finish: () => { const a = L.buf(1.6); [0, 4, 7, 12, 16, 19].forEach((s, k) => { const f = 523.25 * Math.pow(2, s / 12); for (let i = Math.round(k * 0.07 * SR); i < a.length; i++) { const t = i / SR - k * 0.07; a[i] += (tone(f, t) + 0.3 * tone(f * 2.76, t)) * env(t, 0.005, 2.5) * 0.16; } }); L.addInto(a, jingle(1, 0.8), Math.round(0.3 * SR)); return a; },
  ui_move: () => { const a = L.buf(0.12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = tone(1318, t) * env(t, 0.002, 30) * 0.3; } return a; },
  ui_select: () => { const a = L.buf(0.3); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(1046, t) * env(t, 0.002, 14) + tone(1568, t) * env(Math.max(0, t - 0.06), 0.002, 12) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  ui_back: () => { const a = L.buf(0.25); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(784, t) * env(t, 0.002, 16) + tone(523, t) * env(Math.max(0, t - 0.06), 0.002, 14) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  berm: () => { const a = nbuf(0.5); L.bp(a, 900, 0.6); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.5)) * 0.6; } return a; },
};

const only = process.argv.slice(2);
const want = (n) => !only.length || only.includes(n);
for (const [name, fn] of [['music_race', race], ['music_title', title], ['music_results', results]]) {
  if (!want(name)) continue;
  const ch = fn();
  L.writeOgg(join(OUT, name + '.ogg'), ch, TMP, 4, SR);
  console.log(name, (ch[0].length / SR).toFixed(1) + ' s');
}
for (const [name, fn] of Object.entries(SFX)) {
  if (!want(name)) continue;
  const a = fn();
  L.norm(a, name.endsWith('_loop') ? 0.6 : 0.85);
  L.writeOgg(join(OUT, name + '.ogg'), [a], TMP, 5, SR);
}
console.log('effects', Object.keys(SFX).filter(want).length);
void DRUM;
