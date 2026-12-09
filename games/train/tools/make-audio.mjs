// Tinsel Tracks' music and sounds, composed and synthesised here (no samples, no recordings): three public-domain
// Christmas tunes in our own arrangements (Jingle Bells for the rounds, We Wish You a Merry Christmas on the title, Deck
// the Halls at the end of a round) and every effect (the pieces laid, the switches, the wagons, the whistle, the steam).
// The synthesisers and the sequencer are the racer example's (tools/audio/, MIT, as sledrace carries them).
//   node games/train/tools/make-audio.mjs        writes games/train/assets/audio/*.ogg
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
const TMP = join(HERE, '..', '..', '..', 'out', 'train-audio');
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
/* a 3/4 tune written in 12-step bars inside the song's 16-step bars: the step index of (3/4 bar, 16th) */
const at34 = (b3, st) => { const i = b3 * 12 + st; return [Math.floor(i / 16), i % 16]; };
const W34 = (...bars) => bars.map((b, i) => { const n = b.trim().split(/\s+/).length; if (n !== 12) throw new Error(`3/4 bar ${i}: ${n} steps`); return b.trim(); }).join(' ');
const pad16 = (s) => { const n = s.split(/\s+/).length; return s + ' .'.repeat((16 - (n % 16)) % 16); };

// ── a round: "Jingle Bells" (James Lord Pierpont, 1857, public domain), our own arrangement in G, 126 bpm: sleigh
// bells on the eighths, a brushed chuff on the off-beats like the engine, a glockenspiel tune the first time round and
// a whistle with a counter-line the second ──
function play() {
  const S = new Song({ bpm: 126, bars: 32, swing: 0.1, tail: 3, seed: 3 });
  S.addBus('drums', { gain: 0.75, rev: 0.08 }).addBus('bells', { gain: 0.45, pan: 0.25, rev: 0.12 }).addBus('bass', { gain: 0.9, duck: 0.2 })
    .addBus('lead', { gain: 0.72, pan: -0.1, rev: 0.25, dly: 0.1 }).addBus('chords', { gain: 0.42, pan: 0.15, rev: 0.2, chorusOn: true }).addBus('counter', { gain: 0.42, pan: 0.3, rev: 0.3 });
  const root = 67;
  const half = [[1, 'M'], [1, 'M'], [1, 'M'], [1, 'M'], [4, 'M'], [1, 'M'], [2, '7'], [5, '7'], [1, 'M'], [1, 'M'], [1, 'M'], [1, 'M'], [4, 'M'], [1, 'M'], [5, '7'], [1, 'M']];
  const prog = [...half, ...half];
  for (let b = 0; b < 32; b++) {
    S.grid('drums', b, { kick: 'x.......x.......', snare: '..o...o...o...o.', hat: 'x.x.x.x.x.x.x.x.' }, { kick: ['kick', { f0: 110, f1: 48 }], snare: ['snare', { bright: 0.6, body: 0.2 }], hat: ['hat'] });
    for (let i = 0; i < 16; i += 2) S.put('bells', jingle(i % 4 === 0 ? 1 : 0.6), S.t(b, i));
  }
  bassline(S, 0, prog, root, '1...5...1...5...');
  chords(S, 'chords', keys, 0, prog, root, '..x...x...x...x.', 0.32);
  const tune = M(
    "3 . . . 3 . . . 3 - - - - - . .", "3 . . . 3 . . . 3 - - - - - . .",
    "3 . . . 5 . . . 1 - - - - . 2 .", "3 - - - - - - - - - - - . . . .",
    "4 . . . 4 . . . 4 - - - - . 4 .", "4 . . . 3 . . . 3 . . . 3 . 3 .",
    "3 . . . 2 . . . 2 . . . 3 . . .", "2 - - - - - . . 5 - - - - - . .",
    "3 . . . 3 . . . 3 - - - - - . .", "3 . . . 3 . . . 3 - - - - - . .",
    "3 . . . 5 . . . 1 - - - - . 2 .", "3 - - - - - - - - - - - . . . .",
    "4 . . . 4 . . . 4 - - - - . 4 .", "4 . . . 3 . . . 3 . . . 3 . 3 .",
    "5 . . . 5 . . . 4 . . . 2 . . .", "1 - - - - - - - - - - - . . . .",
  );
  S.line('lead', glock, 0, tune, SCALES.major, root + 12, { vel: 0.9 });
  S.line('lead', whistle, 16, tune, SCALES.major, root, { vel: 0.6 });
  // the second time round: a pizzicato answer in the long notes
  S.line('counter', pizz, 16, M(
    ". . . . . . . . . . 5 . 6 . 7 .", ". . . . . . . . . . 5 . 6 . 7 .",
    ". . . . . . . . . . . . . . . .", ". . . . 5 . 4 . 3 . 2 . 1 . . .",
    ". . . . . . . . . . . . . . . .", ". . . . . . . . . . . . . . . .",
    ". . . . . . . . . . . . . . . .", ". . . . . . 7, . . . . . . . 2 .",
    ". . . . . . . . . . 5 . 6 . 7 .", ". . . . . . . . . . 5 . 6 . 7 .",
    ". . . . . . . . . . . . . . . .", ". . . . 5 . 4 . 3 . 2 . 1 . . .",
    ". . . . . . . . . . . . . . . .", ". . . . . . . . . . . . . . . .",
    ". . . . . . . . . . . . . . . .", ". . . . 5 . 3 . 5 . 1' . . . . .",
  ), SCALES.major, root + 12, { vel: 0.6 });
  return finish(S.mix({ revSize: 0.8, duckDepth: 0.25 }), { rms: 0.12 });
}

// ── the title: "We Wish You a Merry Christmas" (traditional English carol, public domain), our own arrangement: a
// gentle waltz in C, celesta tune over pizzicato and a soft organ ──
function title() {
  const S = new Song({ bpm: 112, bars: 13, swing: 0.0, tail: 4, seed: 5 });
  S.addBus('bells', { gain: 0.3, pan: 0.3, rev: 0.3 }).addBus('bass', { gain: 0.7 }).addBus('pizz', { gain: 0.5, pan: -0.2, rev: 0.3 })
    .addBus('lead', { gain: 0.65, rev: 0.4, dly: 0.15 }).addBus('chords', { gain: 0.3, rev: 0.35, chorusOn: true });
  const root = 60;
  const tune = pad16(W34(
    ". . . . . . . . 5, . . .",
    "1 . . . 1 . 2 . 1 . 7, .", "6, . . . 6, . . . 6, . . .", "2 . . . 2 . 3 . 2 . 1 .", "7, . . . 5, . . . 5, . . .",
    "3 . . . 3 . 4 . 3 . 2 .", "1 . . . 6, . . . 5, . 5, .", "6, . . . 2 . . . 7, . . .", "1 - - - - - - - 5, . . .",
    "1 . . . 1 . . . 1 . . .", "7, - - - - - - . 7, . . .", "1 . . . 7, . . . 6, . . .", "5, - - - - - - . 2 . . .",
    "3 . . . 2 . . . 1 . . .", "5 . . . 5, . . . 5, . 5, .", "6, . . . 2 . . . 7, . . .", "1 - - - - - - - - . . .",
  ));
  S.line('lead', celesta, 0, tune, SCALES.major, root + 12, { vel: 0.8 });
  // the waltz under it: bass on one, chords on two and three, a chord a 3/4 bar
  const prog = [[5, 'M'], [1, 'M'], [4, 'M'], [2, '7'], [5, 'M'], [3, '7'], [6, 'm'], [5, '7'], [1, 'M'], [1, 'M'], [5, 'M'], [6, 'm'], [5, 'M'], [4, 'M'], [1, 'M'], [5, '7'], [1, 'M']];
  prog.forEach(([deg, q], b3) => {
    const r = root + SCALES.major[(deg - 1) % 7];
    let [bar, st] = at34(b3, 0);
    S.n('bass', bass, bar, st, 4, r - 12, 0.8);
    for (const beat of [4, 8]) {
      [bar, st] = at34(b3, beat);
      for (const t of CHORD[q]) S.n('pizz', pizz, bar, st, 2, r + t, 0.4);
    }
    [bar, st] = at34(b3, 0);
    for (const t of CHORD[q]) S.n('chords', keys, bar, st, 10, r + t, 0.22);
    [bar, st] = at34(b3, 0);
    S.put('bells', jingle(0.4, 0.5), S.t(bar, st));
  });
  return finish(S.mix({ revSize: 0.86 }), { rms: 0.11 });
}

// ── the round's end: "Deck the Halls" (Welsh traditional, public domain), our own arrangement: a bright fanfare in C,
// brass chords, glockenspiel, bells ──
function end() {
  const S = new Song({ bpm: 124, bars: 8, swing: 0.05, tail: 3, seed: 9 });
  S.addBus('drums', { gain: 0.7, rev: 0.1 }).addBus('bells', { gain: 0.45, rev: 0.2 }).addBus('bass', { gain: 0.8 })
    .addBus('brass', { gain: 0.5, rev: 0.25 }).addBus('lead', { gain: 0.75, rev: 0.3 });
  const root = 60;
  const prog = [[1, 'M'], [1, 'M'], [5, '7'], [1, 'M'], [1, 'M'], [1, 'M'], [5, '7'], [1, 'M']];
  for (let b = 0; b < 8; b++) {
    S.grid('drums', b, { kick: 'x.......x.......', snare: '....x.......x...', hat: 'x.x.x.x.x.x.x.x.' });
    for (let i = 0; i < 16; i += 4) S.put('bells', jingle(0.8), S.t(b, i));
  }
  bassline(S, 0, prog, root, '1...5...1...5...');
  chords(S, 'brass', brass, 0, prog, root, 'x.....x.....x...', 0.42);
  S.line('lead', glock, 0, M(
    "5 - - - - . 4 . 3 . . . 2 . . .", "1 . . . 2 . . . 3 . . . 1 . . .",
    "2 . 3 . 4 . 2 . 3 - - - - . 2 .", "1 . . . 7, . . . 1 - - - - - . .",
    "5 - - - - . 4 . 3 . . . 2 . . .", "1 . . . 2 . . . 3 . . . 1 . . .",
    "2 . 3 . 4 . 2 . 3 - - - - . 2 .", "1 . . . 7, . . . 1 - - - - - . .",
  ), SCALES.major, root + 12, { vel: 0.9 });
  return finish(S.mix({ revSize: 0.82 }), { rms: 0.13 });
}

// ── effects ───────────────────────────────────────────────────────────
const env = (t, a, d) => (t < a ? t / a : Math.exp(-(t - a) * d));
const tone = (f, t) => Math.sin(L.TAU * f * t);
/* a wooden knock: a short resonant body with a click */
function knock(f, dec, v = 1) {
  const a = L.buf(0.35), n = nbuf(0.35);
  L.bp(n, f * 3, 1.2);
  for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(f, t) * 0.7 + tone(f * 2.3, t) * 0.3) * env(t, 0.001, dec) * v + n[i] * env(t, 0.0005, 60) * 0.5 * v; }
  return a;
}
/* a steam whistle: two pipes a third apart, breathy, swelling in and out */
function whistleSfx(len = 0.9, f0 = 523, f1 = 659) {
  const a = L.buf(len), n = nbuf(len);
  L.bp(n, 2600, 0.8);
  for (let i = 0; i < a.length; i++) {
    const t = i / SR, e = Math.min(1, t / 0.06) * Math.min(1, (len - t) / 0.18), vib = 1 + 0.004 * Math.sin(L.TAU * 6 * t);
    a[i] = (tone(f0 * vib, t) + 0.8 * tone(f1 * vib, t) + 0.35 * tone(f0 * 2 * vib, t) + 0.2 * tone(f1 * 3, t)) * 0.22 * e + n[i] * 0.25 * e;
  }
  return a;
}
const SFX = {
  /* a piece laid: two wooden knocks and a steel clink */
  place: () => { const a = knock(190, 30); L.addInto(a, knock(240, 34, 0.7), Math.round(0.05 * SR)); const b = L.buf(0.35); for (let i = 0; i < b.length; i++) { const t = i / SR; b[i] = (tone(2350, t) + 0.6 * tone(3480, t)) * env(t, 0.001, 22) * 0.18; } return L.mixArrays(a, b); },
  /* taken back: a knock up into a little pop */
  take: () => { const a = knock(260, 28, 0.8); const b = L.buf(0.25); for (let i = 0; i < b.length; i++) { const t = i / SR, f = 500 + 900 * t; b[i] = tone(f, t) * env(t, 0.004, 18) * 0.3; } return L.mixArrays(a, b); },
  /* nothing can go there: a soft low bonk */
  cant: () => { const a = L.buf(0.3); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(180 - 60 * t, t) + 0.4 * tone(270, t)) * env(t, 0.004, 14) * 0.45; } return a; },
  /* a switch thrown: a clunk and a latch */
  switch: () => { const a = knock(120, 24); L.addInto(a, knock(420, 40, 0.6), Math.round(0.11 * SR)); const n = nbuf(0.3); L.bp(n, 3000, 1); for (let i = 0; i < n.length; i++) n[i] *= env(i / SR - 0.11 > 0 ? i / SR - 0.11 : 0, 0.001, 50) * (i / SR > 0.11 ? 0.4 : 0); return L.mixArrays(a, n); },
  /* a crate: a jingle and a rising chime */
  crate: () => { const a = L.buf(0.9); [0, 4, 7, 12].forEach((s, k) => { const f = 880 * Math.pow(2, s / 12); for (let i = Math.round(k * 0.06 * SR); i < a.length; i++) { const t = i / SR - k * 0.06; a[i] += (tone(f, t) + 0.3 * tone(f * 2.76, t)) * env(t, 0.004, 6) * 0.22; } }); L.addInto(a, jingle(0.8, 0.5), 0); return a; },
  /* a wagon coupled: the clank of the coupler, then a bright chime */
  couple: () => { const a = knock(95, 16); const n = nbuf(0.6); L.bp(n, 1900, 2); for (let i = 0; i < n.length; i++) n[i] *= env(i / SR, 0.001, 18) * 0.6; L.addInto(a, n, 0); const b = L.buf(1.2); [0, 4, 7, 12, 16].forEach((s, k) => { const f = 784 * Math.pow(2, s / 12); for (let i = Math.round((0.18 + k * 0.05) * SR); i < b.length; i++) { const t = i / SR - 0.18 - k * 0.05; b[i] += (tone(f, t) + 0.25 * tone(f * 3, t)) * env(t, 0.004, 4) * 0.2; } }); return L.mixArrays(a, b); },
  /* the whistle: toot toot */
  whistle: () => { const a = L.buf(1.2); L.addInto(a, whistleSfx(0.32), 0); L.addInto(a, whistleSfx(0.7), Math.round(0.42 * SR)); return a; },
  /* the train stops at the end of the track and asks for more: a short questioning toot */
  ask: () => whistleSfx(0.45, 587, 740),
  /* a chuff: a puff of steam */
  chuff: () => { const a = nbuf(0.28); L.bp(a, 900, 0.5); const b = nbuf(0.28); L.lp(b, 300); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (a[i] * 0.7 + b[i] * 0.6) * env(t, 0.006, 16); } return a; },
  /* over the bridge: a hollow wooden rumble */
  bridge: () => { const a = L.buf(1.4); for (let k = 0; k < 8; k++) L.addInto(a, knock(110 + (k % 2) * 15, 18, 0.5), Math.round(k * 0.16 * SR)); return a; },
  /* into the tunnel: a deep whoosh */
  tunnel: () => { const a = nbuf(1.2); L.lp(a, 500); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 1.2)) * 0.9; } return a; },
  /* the train pulls in: a bell and a fanfare */
  arrive: () => { const a = L.buf(2.2); [0, 4, 7, 12, 16, 19].forEach((s, k) => { const f = 523.25 * Math.pow(2, s / 12); for (let i = Math.round(k * 0.08 * SR); i < a.length; i++) { const t = i / SR - k * 0.08; a[i] += (tone(f, t) + 0.3 * tone(f * 2.76, t)) * env(t, 0.005, 2) * 0.15; } }); L.addInto(a, jingle(1, 0.9), Math.round(0.35 * SR)); L.addInto(a, whistleSfx(0.8), Math.round(0.9 * SR)); return a; },
  /* out of track: a slow falling slide */
  sad: () => { const a = L.buf(1.3); for (let i = 0; i < a.length; i++) { const t = i / SR, f = 520 * Math.pow(0.5, t / 1.1); a[i] = (tone(f, t) + 0.3 * tone(f * 2, t)) * env(t, 0.02, 1.6) * 0.35; } return a; },
  star: () => { const a = L.buf(0.9); [0, 7, 12].forEach((s, k) => { const f = 1046.5 * Math.pow(2, s / 12); for (let i = Math.round(k * 0.05 * SR); i < a.length; i++) { const t = i / SR - k * 0.05; a[i] += (tone(f, t) + 0.3 * tone(f * 2.76, t)) * env(t, 0.004, 5) * 0.25; } }); return a; },
  count: () => { const a = L.buf(0.35); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(880, t) + 0.3 * tone(1760, t)) * env(t, 0.005, 9) * 0.4; } return a; },
  ui_move: () => { const a = L.buf(0.12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = tone(1318, t) * env(t, 0.002, 30) * 0.3; } return a; },
  ui_select: () => { const a = L.buf(0.3); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(1046, t) * env(t, 0.002, 14) + tone(1568, t) * env(Math.max(0, t - 0.06), 0.002, 12) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  ui_back: () => { const a = L.buf(0.25); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(784, t) * env(t, 0.002, 16) + tone(523, t) * env(Math.max(0, t - 0.06), 0.002, 14) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  /* the cursor stepping: a soft tick */
  step: () => { const a = knock(520, 60, 0.35); return a; },
};

const only = process.argv.slice(2);
const want = (n) => !only.length || only.includes(n);
for (const [name, fn] of [['music_play', play], ['music_title', title], ['music_end', end]]) {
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
void DRUM;
void organ;
void flute;
