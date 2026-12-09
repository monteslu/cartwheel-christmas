// Twinkle Tree's sounds and music, composed and synthesised here (no samples, no recordings): three arrangements of
// our own of two traditional carols in the public domain, "O Christmas Tree" (O Tannenbaum, German folk tune, words
// 1824) and "Joy to the World" (melody as published by Lowell Mason, 1839), and every effect (glass clinks, pops with
// glitter, chimes for the lights, the bells of a lit tree). The synthesisers and the sequencer are the cartwheel-examples
// racer game's (tools/audio/, MIT), as the sledrace game ships them. Every song is a seamless loop.
//   node games/ornaments/tools/make-audio.mjs [name ...]     writes games/ornaments/assets/audio/*.ogg
import { mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import * as L from './audio/audiolib.mjs';
import { useSR } from './audio/audiolib.mjs';
import { Song, synth, pluck, mallet, organ, flute, SCALES, CHORD, finish } from './audio/musiclib.mjs';

useSR(32000);
const SR = 32000;
const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'audio');
const TMP = join(HERE, '..', 'out', 'audio');
mkdirSync(OUT, { recursive: true });
const R = L.rng(0x7a11);
const noise = () => R.noise();
const nbuf = (sec) => { const a = L.buf(sec); for (let i = 0; i < a.length; i++) a[i] = noise(); return a; };

// ── instruments ───────────────────────────────────────────────────────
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
const musicbox = mallet({ ratios: [1, 3.0, 6.2], amps: [1, 0.3, 0.1], dec: 4.5, knock: 0.15, bell: 0.5 });
const pizz = pluck({ bright: 0.5, damp: 0.994, ring: 0.25 });
const bass = synth({ osc: [['tri', 0, 1]], sub: 0.4, a: 0.005, d: 0.15, s: 0.6, r: 0.08, cut: 900, q: 0.6 });
const strings = synth({ osc: [['saw', -7, 0.5], ['saw', 7, 0.5], ['saw', 0, 0.4]], a: 0.25, d: 0.3, s: 0.8, r: 0.5, cut: 1600, q: 0.5 });
const brass = synth({ osc: [['saw', -6, 0.6], ['saw', 6, 0.6]], a: 0.03, d: 0.2, s: 0.7, r: 0.12, cut: 2200, q: 0.7, envAmt: 0.8 });
const keys = organ({ bars: [1, 0.6, 0.35, 0.2, 0.08, 0.1], r: 0.06 });
const whistle = flute({ breath: 0.08, vibRate: 5.5, vibDepth: 0.01 });

// ── O Christmas Tree, in three-four: sixteen measures of twelve sixteenths (twelve bars of the sequencer's four-four)
// degrees of F major ("1" F, "5," the C under it); the pickup into each phrase ends the measure before it
const TREE = [
  '1 - - 1 1 - - - 2 - - -', '3 - - 3 3 - - - - - 3 -', '2 - 3 - 4 - - - 7, - - -', '2 - - - 1 - - - 5, - - -',
  '1 - - 1 1 - - - 2 - - -', '3 - - 3 3 - - - - - 3 -', '2 - 3 - 4 - - - 7, - - -', '2 - - - 1 - - - 5 - - -',
  '5 - - 5 3 - - - 6 - - -', '5 - - 4 4 - - - - - 4 -', '4 - - 4 2 - - - 5 - - -', '4 - - 3 3 - - - 5, - - -',
  '1 - - 1 1 - - - 2 - - -', '3 - - 3 3 - - - - - 3 -', '2 - 3 - 4 - - - 7, - - -', '2 - - - 1 - - - 5, - - -',
];
// the harmony a measure: [degree, chord]
const TREE_CH = [[1, 'M'], [1, 'M'], [5, '7'], [1, 'M'], [1, 'M'], [1, 'M'], [5, '7'], [1, 'M'], [1, 'M'], [5, '7'], [2, 'm'], [1, 'M'], [1, 'M'], [1, 'M'], [5, '7'], [1, 'M']];
const tune = (ms) => { for (const [i, m] of ms.entries()) if (m.trim().split(/\s+/).length !== 12) throw new Error(`measure ${i} is not 12 steps`); return ms.join(' '); };
// a note at an absolute sixteenth
const at = (S, bus, inst, step, len, midi, vel) => S.n(bus, inst, Math.floor(step / 16), step % 16, len, midi, vel);
const deg = (d, root) => root + SCALES.major[((d - 1) % 7 + 7) % 7] + 12 * Math.floor((d - 1) / 7);
// oom-pah-pah: the root low on the first beat, the chord on the second and third
function waltz(S, root, { bassBus = 'bass', chordBus = 'chords', chordInst = pizz, vel = 0.5 } = {}) {
  TREE_CH.forEach(([d, q], m) => {
    const r = deg(d, root - 24);
    at(S, bassBus, bass, m * 12, 3, r, 0.9);
    at(S, bassBus, bass, m * 12 + 8, 2, r + 7, 0.45);
    for (const beat of [4, 8]) for (const t of CHORD[q]) at(S, chordBus, chordInst, m * 12 + beat, 2, deg(d, root - 12) + t, vel);
  });
}

// ── the title: a music box and strings, slow and warm ──
function title() {
  const S = new Song({ bpm: 84, bars: 12, swing: 0, tail: 4, seed: 5 });
  S.addBus('bass', { gain: 0.55 }).addBus('chords', { gain: 0.45, pan: -0.2, rev: 0.35 }).addBus('pad', { gain: 0.3, rev: 0.45, chorusOn: true })
    .addBus('lead', { gain: 0.7, rev: 0.45, dly: 0.18 }).addBus('bells', { gain: 0.25, pan: 0.3, rev: 0.4 });
  const root = 65; // F
  waltz(S, root, { chordInst: celesta, vel: 0.35 });
  TREE_CH.forEach(([d, q], m) => { for (const t of CHORD[q]) at(S, 'pad', strings, m * 12, 12, deg(d, root - 12) + t, 0.22); });
  S.line('lead', musicbox, 0, tune(TREE), SCALES.major, root + 12, { vel: 0.8 });
  for (let m = 0; m < 16; m += 4) S.put('bells', jingle(0.5, 0.6), S.t(Math.floor(m * 12 / 16), (m * 12) % 16));
  return finish(S.mix({ revSize: 0.88 }), { rms: 0.1 });
}

// ── play: brisk, sleigh bells on every beat, the tune on the glockenspiel, then the whistle with it ──
function play() {
  const S = new Song({ bpm: 132, bars: 24, swing: 0, tail: 3, seed: 3 });
  S.addBus('drums', { gain: 0.6, rev: 0.1 }).addBus('bells', { gain: 0.42, pan: 0.25, rev: 0.12 }).addBus('bass', { gain: 0.85 })
    .addBus('chords', { gain: 0.5, pan: -0.15, rev: 0.2 }).addBus('lead', { gain: 0.72, rev: 0.25, dly: 0.1 }).addBus('lead2', { gain: 0.5, pan: 0.15, rev: 0.3 });
  const root = 65;
  for (let pass = 0; pass < 2; pass++) {
    const off = pass * 192;
    TREE_CH.forEach(([d, q], m) => {
      const s = off + m * 12, r = deg(d, root - 24);
      at(S, 'bass', bass, s, 3, r, 0.9), at(S, 'bass', bass, s + 8, 2, r + 7, 0.5);
      for (const beat of [4, 8]) for (const t of CHORD[q]) at(S, 'chords', pizz, s + beat, 2, deg(d, root - 12) + t, 0.5);
      for (const beat of [0, 4, 8]) S.put('bells', jingle(beat ? 0.6 : 1), S.t(Math.floor((s + beat) / 16), (s + beat) % 16));
      S.drum('drums', 'kick', Math.floor(s / 16), s % 16, 0.7, { f0: 120, f1: 50 });
    });
  }
  const t1 = tune(TREE);
  S.line('lead', glock, 0, t1 + ' ' + t1, SCALES.major, root + 12, { vel: 0.9 });
  S.line('lead2', whistle, 12, t1, SCALES.major, root, { vel: 0.5 });
  return finish(S.mix({ revSize: 0.8, duckDepth: 0.2 }), { rms: 0.12 });
}

// ── the results: Joy to the World's opening as a bright fanfare in D, eight bars that loop ──
function results() {
  const S = new Song({ bpm: 112, bars: 8, swing: 0, tail: 3, seed: 9 });
  S.addBus('drums', { gain: 0.6, rev: 0.12 }).addBus('bells', { gain: 0.4, rev: 0.2 }).addBus('bass', { gain: 0.8 })
    .addBus('brass', { gain: 0.5, rev: 0.25 }).addBus('lead', { gain: 0.75, rev: 0.3 });
  const root = 62;
  const prog = [[1, 'M'], [5, '7'], [1, 'M'], [1, 'M'], [4, 'M'], [5, '7'], [1, 'M'], [1, 'M']];
  prog.forEach(([d, q], b) => {
    S.grid('drums', b, { kick: 'x.......x.......', snare: '....x.......x...', hat: 'x.x.x.x.x.x.x.x.' });
    for (let i = 0; i < 16; i += 4) S.put('bells', jingle(0.7), S.t(b, i));
    const r = deg(d, root - 24);
    S.n('bass', bass, b, 0, 4, r, 0.9), S.n('bass', bass, b, 8, 4, r + 7, 0.6);
    for (const i of [0, 6, 12]) for (const t of CHORD[q]) S.n('brass', brass, b, i, 3, deg(d, root - 12) + t, 0.4);
  });
  S.line('lead', glock, 0, [
    "1' - - - 7 - - 6 5 - - - - - 4 -", '3 - - - 2 - - - 1 - - - - - 5 -',
    '6 - - - - - 6 - 7 - - - - - 7 -', "1' - - - - - - - . . . . . . 1' -",
    "1' - 7 - 6 - 5 - 5 - - 4 3 - - -", "1' - 7 - 6 - 5 - 5 - - 4 3 - - -",
    '3 - 3 - 3 - 3 - 3 - 4 - 5 - - -', "4 - 3 - 2 - 1 - 1' - - - . . . .",
  ].join(' '), SCALES.major, root + 12, { vel: 0.9 });
  return finish(S.mix({ revSize: 0.82 }), { rms: 0.12 });
}

// ── effects ───────────────────────────────────────────────────────────
const env = (t, a, d) => (t < a ? t / a : Math.exp(-(t - a) * d));
const tone = (f, t) => Math.sin(L.TAU * f * t);
/* a glass bauble struck: inharmonic partials that ring and shimmer */
function glass(f, len = 0.8, v = 1) {
  const a = L.buf(len);
  const P = [[1, 1], [2.32, 0.5], [4.25, 0.3], [6.63, 0.18], [9.38, 0.08]];
  for (let i = 0; i < a.length; i++) {
    const t = i / SR;
    let s = 0;
    for (const [r, g] of P) s += Math.sin(L.TAU * f * r * t + r) * g * Math.exp(-t * (5 + r * 2.5));
    a[i] = s * env(t, 0.0015, 0) * 0.3 * v;
  }
  return a;
}
/* a shower of tiny high glints, falling in pitch: glitter */
function sparkle(len = 0.9, n = 26, f0 = 5200) {
  const a = L.buf(len);
  for (let k = 0; k < n; k++) {
    const t0 = (k / n) * len * 0.75 + R() * 0.03, f = f0 * (1.25 - 0.5 * k / n) * (0.9 + 0.2 * R());
    for (let i = Math.round(t0 * SR); i < a.length; i++) { const t = i / SR - t0; a[i] += tone(f, t) * Math.exp(-t * 38) * 0.08 * (1 - 0.6 * k / n); }
  }
  return a;
}
const SFX = {
  move: () => { const a = L.buf(0.1); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(2637, t) * 0.6 + tone(3951, t) * 0.25) * env(t, 0.001, 40) * 0.35; } return a; },
  drop: () => { const a = nbuf(0.42); L.bp(a, 2600, 0.6); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.42)) * 0.35; } L.addInto(a, glass(1760, 0.4, 0.35), 0); return a; },
  land: () => { const a = glass(1318.5, 0.7, 0.9); const n = nbuf(0.3); L.bp(n, 3500, 0.8); for (let i = 0; i < n.length; i++) a[i] += n[i] * Math.exp(-i / SR * 25) * 0.25; return a; },
  pop: () => { const a = L.buf(1.2); L.addInto(a, glass(1568, 0.6, 0.8), 0); L.addInto(a, glass(2093, 0.6, 0.6), Math.round(0.03 * SR)); L.addInto(a, sparkle(1.0), Math.round(0.05 * SR)); const n = nbuf(0.15); L.hp(n, 4000); for (let i = 0; i < n.length; i++) a[i] += n[i] * Math.exp(-i / SR * 40) * 0.5; return a; },
  chain: () => { const a = L.buf(1.3); [0, 4, 7, 12, 16].forEach((s, k) => L.addInto(a, glass(784 * Math.pow(2, s / 12), 0.7, 0.7), Math.round(k * 0.07 * SR))); L.addInto(a, sparkle(1.0, 34, 6000), Math.round(0.2 * SR)); return a; },
  light: () => { const a = L.buf(1.4); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(523.25, t) + 0.5 * tone(784, t) + 0.3 * tone(1046.5, t)) * env(t, 0.08, 2.2) * 0.22; } L.addInto(a, glass(2093, 0.6, 0.5), 0); return a; },
  lit: () => { const a = L.buf(2.6); [0, 4, 7, 12, 16, 19, 24].forEach((s, k) => L.addInto(a, glass(523.25 * Math.pow(2, s / 12), 1.2, 0.7), Math.round(k * 0.09 * SR))); for (let k = 0; k < 8; k++) L.addInto(a, jingle(0.8, 0.5), Math.round((0.5 + k * 0.17) * SR)); L.addInto(a, sparkle(1.6, 50, 6400), Math.round(0.4 * SR)); return a; },
  swap: () => { const a = L.buf(0.3); L.addInto(a, glass(1046.5, 0.25, 0.6), 0); L.addInto(a, glass(1396.9, 0.25, 0.6), Math.round(0.07 * SR)); return a; },
  bonk: () => { const a = L.buf(0.35); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(196, t) + 0.5 * tone(294, t)) * env(t, 0.002, 18) * 0.5; } const n = nbuf(0.08); L.lp(n, 900); for (let i = 0; i < n.length; i++) a[i] += n[i] * Math.exp(-i / SR * 60) * 0.4; return a; },
  dump: () => { const a = nbuf(0.9); L.lp(a, 1400); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.02, 5) * 0.4 + tone(110 - 30 * t, t) * env(Math.max(0, t - 0.25), 0.002, 12) * (t > 0.25 ? 0.5 : 0); } L.addInto(a, glass(880, 0.5, 0.4), Math.round(0.28 * SR)); return a; },
  count: () => { const a = L.buf(0.4); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(880, t) + 0.3 * tone(1760, t)) * env(t, 0.005, 9) * 0.4; } L.addInto(a, jingle(0.4, 0.3), 0); return a; },
  go: () => { const a = L.buf(1.2); [0, 4, 7, 12].forEach((s) => { const f = 523.25 * Math.pow(2, s / 12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] += (tone(f, t) + 0.5 * tone(f * 2, t) + 0.2 * tone(f * 3, t)) * env(t, 0.01, 2.2) * 0.14; } }); L.addInto(a, jingle(1, 0.6), 0); return a; },
  ui_move: () => { const a = L.buf(0.12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = tone(1318, t) * env(t, 0.002, 30) * 0.3; } return a; },
  ui_select: () => { const a = L.buf(0.3); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(1046, t) * env(t, 0.002, 14) + tone(1568, t) * env(Math.max(0, t - 0.06), 0.002, 12) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  ui_back: () => { const a = L.buf(0.25); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(784, t) * env(t, 0.002, 16) + tone(523, t) * env(Math.max(0, t - 0.06), 0.002, 14) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  cheer: () => { const a = L.buf(1.8); [0, 4, 7, 12, 7, 12, 16].forEach((s, k) => L.addInto(a, glass(659.25 * Math.pow(2, s / 12), 0.6, 0.6), Math.round(k * 0.11 * SR))); for (let k = 0; k < 6; k++) L.addInto(a, jingle(0.7, 0.4), Math.round(k * 0.22 * SR)); return a; },
};

const only = process.argv.slice(2);
const want = (n) => !only.length || only.includes(n);
for (const [name, fn] of [['music_title', title], ['music_play', play], ['music_results', results]]) {
  if (!want(name)) continue;
  const ch = fn();
  L.writeOgg(join(OUT, name + '.ogg'), ch, TMP, 4, SR);
  console.log(name, (ch[0].length / SR).toFixed(1) + ' s');
}
for (const [name, fn] of Object.entries(SFX)) {
  if (!want(name)) continue;
  const a = fn();
  L.norm(a, 0.85);
  L.writeOgg(join(OUT, name + '.ogg'), [a], TMP, 5, SR);
}
console.log('effects', Object.keys(SFX).filter(want).length);
