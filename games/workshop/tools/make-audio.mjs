// workshop's sounds and music, synthesised here (no samples, no recordings). The music is our own arrangements of
// public-domain carols: "Up on the Housetop" (Benjamin Hanby, 1864) for the nights, "Deck the Halls" (traditional
// Welsh) for the title, "Jingle Bells" (James Lord Pierpont, 1857) for the results. The synthesisers and the
// sequencer are sledrace's (tools/audio/, from the cartwheel-examples racer game, MIT).
//   node games/workshop/tools/make-audio.mjs [name ...]     writes games/workshop/assets/audio/*.ogg
import { mkdirSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import * as L from './audio/audiolib.mjs';
import { useSR } from './audio/audiolib.mjs';
import { Song, synth, pluck, mallet, organ, flute, SCALES, CHORD, finish } from './audio/musiclib.mjs';

useSR(32000);
const SR = 32000;
const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'audio');
const TMP = join(HERE, 'out', 'audio');
mkdirSync(OUT, { recursive: true });
const R = L.rng(0x70ee);
const noise = () => R.noise();
const nbuf = (sec) => { const a = L.buf(sec); for (let i = 0; i < a.length; i++) a[i] = noise(); return a; };

// ── instruments ──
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
const xylo = mallet({ ratios: [1, 3.93, 9.0], amps: [1, 0.3, 0.1], dec: 7, knock: 0.45, bell: 0 });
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

// ── the nights: "Up on the Housetop" in C, 132 bpm, a bouncing workshop band: xylophone tune, pizzicato, bells ──
function play() {
  const S = new Song({ bpm: 132, bars: 16, swing: 0.1, tail: 3, seed: 4 });
  S.addBus('drums', { gain: 0.7, rev: 0.08 }).addBus('bells', { gain: 0.42, pan: 0.25, rev: 0.12 }).addBus('bass', { gain: 0.9, duck: 0.2 })
    .addBus('lead', { gain: 0.78, pan: -0.1, rev: 0.22, dly: 0.1 }).addBus('pizz', { gain: 0.5, pan: 0.2, rev: 0.2 }).addBus('brass', { gain: 0.38, rev: 0.2 });
  const root = 60;
  const verse = [[1, 'M'], [4, 'M'], [1, 'M'], [5, '7'], [4, 'M'], [5, '7'], [1, 'M'], [5, '7']];
  const prog = [...verse, ...verse.slice(0, 7), [1, 'M']];
  for (let b = 0; b < 16; b++) {
    S.grid('drums', b, { kick: 'x.......x.......', snare: '....x.......x...', hat: 'x.x.x.x.x.x.x.x.' }, { kick: ['kick', { f0: 120, f1: 50 }], snare: ['snare', { bright: 1.0, body: 0.5 }], hat: ['hat'] });
    for (let i = 0; i < 16; i += 4) S.put('bells', jingle(i % 8 === 0 ? 0.9 : 0.6), S.t(b, i));
  }
  bassline(S, 0, prog, root, '1...5...1...5...');
  chords(S, 'pizz', pizz, 0, prog, root - 12, '..x...x...x...x.', 0.4);
  const tune = M(
    "5 . 5 . 6 . 5 . 3 . 1 . 3 . 5 .", "6 . 6 . 5 . 3 . 5 - - - . . . .",
    "5 . 5 . 6 . 5 . 3 . 1 . 3 . 5 .", "6 . 6 . 5 . 3 . 2 - - - . . . .",
    "4 . 4 . 6 - - . 3 . 3 . 5 - - .", "2 . 2 . 5 - - . 1 . 1 . 3 - - .",
    "5 . 5 . 6 . 5 . 3 . 1 . 3 . 5 .", "6 . 6 . 5 . 3 . 2 . 3 . 1 - - .",
  );
  S.line('lead', xylo, 0, tune, SCALES.major, root + 12, { vel: 0.9 });
  S.line('lead', glock, 8, tune, SCALES.major, root + 12, { vel: 0.8 });
  for (const b of [4, 5, 12, 13]) for (const [i, d] of [[0, 4], [4, 6]]) S.n('brass', brass, b, i, 3, root + SCALES.major[(d - 1) % 7], 0.55);
  return finish(S.mix({ revSize: 0.75, duckDepth: 0.2 }), { rms: 0.12 });
}

// ── the title: "Deck the Halls" in F, 112 bpm, celesta and a soft whistle over pizzicato ──
function title() {
  const S = new Song({ bpm: 112, bars: 16, swing: 0.06, tail: 4, seed: 6 });
  S.addBus('bells', { gain: 0.3, pan: 0.3, rev: 0.3 }).addBus('bass', { gain: 0.7 }).addBus('pizz', { gain: 0.55, pan: -0.2, rev: 0.3 })
    .addBus('lead', { gain: 0.7, rev: 0.4, dly: 0.18 }).addBus('chords', { gain: 0.32, rev: 0.35, chorusOn: true });
  const root = 65;
  const prog = [[1, 'M'], [5, '7'], [1, 'M'], [5, '7'], [1, 'M'], [5, '7'], [1, 'M'], [1, 'M'], [5, 'M'], [5, 'M'], [6, 'm'], [5, '7'], [1, 'M'], [5, '7'], [4, 'M'], [1, 'M']];
  for (let b = 0; b < 16; b++) for (const i of [0, 8]) S.put('bells', jingle(0.45, 0.5), S.t(b, i));
  bassline(S, 0, prog, root - 12, '1.......5.......');
  chords(S, 'pizz', pizz, 0, prog, root - 12, 'x...x...x...x...', 0.42);
  chords(S, 'chords', keys, 0, prog, root, 'x.......x.......', 0.25);
  const line = M(
    "5 - - - - - 4 . 3 - - - 2 - - -", "1 - - - 2 - - - 3 - - - 1 - - -",
    "2 . 3 . 4 . 2 . 3 - - - - - 2 .", "1 - - - 7, - - - 1 - - - - - - -",
    "5 - - - - - 4 . 3 - - - 2 - - -", "1 - - - 2 - - - 3 - - - 1 - - -",
    "2 . 3 . 4 . 2 . 3 - - - - - 2 .", "1 - - - 7, - - - 1 - - - - - - -",
    "2 - - - - - 3 . 4 - - - 2 - - -", "3 - - - - - 4 . 5 - - - 2 - - -",
    "3 - 4 - 5 - - - 6 - 7 - 1' - - -", "7 - - - 6 - - - 5 - - - - - - -",
    "5 - - - - - 4 . 3 - - - 2 - - -", "1 - - - 2 - - - 3 - - - 1 - - -",
    "6 . 6 . 6 . 6 . 5 - - - - - 4 .", "3 - - - 2 - - - 1 - - - - - - -",
  );
  S.line('lead', celesta, 0, line, SCALES.major, root, { vel: 0.8 });
  S.line('lead', whistle, 8, M(
    "2 - - - - - 3 . 4 - - - 2 - - -", "3 - - - - - 4 . 5 - - - 2 - - -",
    "3 - 4 - 5 - - - 6 - 7 - 1' - - -", "7 - - - 6 - - - 5 - - - - - - -",
    "5 - - - - - 4 . 3 - - - 2 - - -", "1 - - - 2 - - - 3 - - - 1 - - -",
    "6 . 6 . 6 . 6 . 5 - - - - - 4 .", "3 - - - 2 - - - 1 - - - - - - -",
  ), SCALES.major, root, { vel: 0.4 });
  return finish(S.mix({ revSize: 0.86 }), { rms: 0.11 });
}

// ── the results: "Jingle Bells" (its chorus) in G, 138 bpm, brass and bells ──
function results() {
  const S = new Song({ bpm: 138, bars: 8, swing: 0.05, tail: 3, seed: 9 });
  S.addBus('drums', { gain: 0.7, rev: 0.1 }).addBus('bells', { gain: 0.5, rev: 0.2 }).addBus('bass', { gain: 0.8 })
    .addBus('brass', { gain: 0.5, rev: 0.25 }).addBus('lead', { gain: 0.8, rev: 0.3 });
  const root = 67;
  const prog = [[1, 'M'], [1, 'M'], [4, 'M'], [2, '7'], [1, 'M'], [1, 'M'], [4, 'M'], [5, '7']];
  const prog2 = [[1, 'M'], [1, 'M'], [4, 'M'], [2, '7'], [1, 'M'], [1, 'M'], [5, '7'], [1, 'M']];
  for (let b = 0; b < 8; b++) {
    S.grid('drums', b, { kick: 'x.......x.......', snare: '....x.......x...', hat: 'x.x.x.x.x.x.x.x.' });
    for (let i = 0; i < 16; i += 2) S.put('bells', jingle(i % 4 === 0 ? 0.9 : 0.6), S.t(b, i));
  }
  bassline(S, 0, prog.slice(0, 4).concat(prog2.slice(4)), root, '1...5...1...5...');
  chords(S, 'brass', brass, 0, prog.slice(0, 4).concat(prog2.slice(4)), root - 12, '..x...x...x...x.', 0.4);
  S.line('lead', glock, 0, M(
    "3 . 3 . 3 - - - 3 . 3 . 3 - - -", "3 . 5 . 1 - - 2 3 - - - - - - -",
    "4 . 4 . 4 - - 4 4 . 3 . 3 . 3 3", "3 . 2 . 2 . 3 . 2 - - - 5 - - -",
    "3 . 3 . 3 - - - 3 . 3 . 3 - - -", "3 . 5 . 1 - - 2 3 - - - - - - -",
    "4 . 4 . 4 - - 4 4 . 3 . 3 . 3 3", "5 . 5 . 4 . 2 . 1 - - - - - - -",
  ), SCALES.major, root + 12, { vel: 0.9 });
  return finish(S.mix({ revSize: 0.82 }), { rms: 0.13 });
}

// ── effects ──
const env = (t, a, d) => (t < a ? t / a : Math.exp(-(t - a) * d));
const tone = (f, t) => Math.sin(L.TAU * f * t);
const arp = (len, notes, gap, base, dec, vol) => { const a = L.buf(len); notes.forEach((s, k) => { const f = base * Math.pow(2, s / 12); for (let i = Math.round(k * gap * SR); i < a.length; i++) { const t = i / SR - k * gap; a[i] += (tone(f, t) + 0.3 * tone(f * 2.76, t)) * env(t, 0.004, dec) * vol; } }); return a; };
function seamLoop(a, fade = 0.08) {
  const n = Math.round(fade * SR), out = a.slice(0, a.length - n);
  for (let i = 0; i < n; i++) { const k = i / n; out[i] = out[i] * k + a[a.length - n + i] * (1 - k); }
  return out;
}
const SFX = {
  /* a hammer on wood: a knock, a woody resonance, a tick of metal */
  hammer: () => { const a = nbuf(0.32); L.bp(a, 1100, 0.9); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.001, 45) * 0.8 + (tone(420, t) * 0.6 + tone(760, t) * 0.3) * env(t, 0.001, 28) + tone(2900, t) * env(t, 0.0005, 60) * 0.25; } return a; },
  built: () => arp(0.9, [0, 4, 7, 12], 0.06, 659, 6, 0.24),
  spray: () => { const a = nbuf(0.9); L.bp(a, 3800, 0.5); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.min(1, t / 0.05) * Math.min(1, (0.9 - t) / 0.25) * 0.55; } return a; },
  painted: () => { const a = arp(0.8, [0, 7, 12, 16], 0.05, 784, 7, 0.22); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] += tone(300 + 900 * t, t) * env(t, 0.01, 9) * 0.12; } return a; },
  fold: () => { const a = nbuf(0.25); L.hp(a, 1800); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= env(t, 0.003, 14) * (0.6 + 0.4 * Math.sin(L.TAU * 70 * t)) * 0.7; } return a; },
  wrapped: () => { const a = arp(0.9, [0, 4, 7, 12, 16], 0.045, 880, 6, 0.2); L.addInto(a, jingle(0.8, 0.5), Math.round(0.08 * SR)); for (let i = 0; i < 2400; i++) a[i] += tone(220 - i / 30, i / SR) * env(i / SR, 0.002, 30) * 0.4; return a; },
  deliver: () => { const a = arp(1.4, [0, 4, 7, 12, 16, 19], 0.06, 523.25, 3, 0.18); L.addInto(a, jingle(1, 0.9), 0); L.addInto(a, jingle(0.8, 0.7), Math.round(0.25 * SR)); return a; },
  extra: () => { const a = arp(0.8, [0, 4, 7], 0.06, 523.25, 5, 0.18); L.addInto(a, jingle(0.7, 0.5), 0); return a; },
  grab: () => { const a = L.buf(0.14); for (let i = 0; i < a.length; i++) { const t = i / SR, f = 500 + 1600 * t * 6; a[i] = tone(f, t) * env(t, 0.003, 30) * 0.4; } return a; },
  put: () => { const a = nbuf(0.2); L.lp(a, 900); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.001, 35) * 0.7 + tone(180, t) * env(t, 0.001, 30) * 0.6; } return a; },
  nope: () => { const a = L.buf(0.4); for (let i = 0; i < a.length; i++) { const t = i / SR, f = t < 0.15 ? 330 : 262; a[i] = (Math.sign(tone(f, t)) * 0.25 + tone(f, t) * 0.4) * env(t % 0.15, 0.005, 12) * 0.5; } L.lp(a, 1800); return a; },
  drop: () => { const a = nbuf(0.5); L.lp(a, 600); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.002, 12) * 0.8 + tone(110 - 40 * t, t) * env(t, 0.002, 15) * 0.6 + tone(1300, t) * env(Math.max(0, t - 0.06), 0.002, 30) * (t > 0.06 ? 0.15 : 0); } return a; },
  jam: () => { const a = nbuf(0.9); L.bp(a, 500, 1.2); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.002, 6) * 0.7 + (tone(140, t) + tone(207, t)) * env(t, 0.002, 9) * 0.35; } const s = nbuf(0.9); L.hp(s, 3000); for (let i = 0; i < s.length; i++) { const t = i / SR; a[i] += s[i] * Math.max(0, Math.sin(Math.PI * Math.min(1, (t - 0.15) / 0.7))) * 0.25 * (t > 0.15 ? 1 : 0); } return a; },
  bang: () => { const a = nbuf(0.45); L.bp(a, 700, 1); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.001, 30) * 0.6 + (tone(330, t) + 0.6 * tone(523, t) + 0.3 * tone(1210, t)) * env(t, 0.001, 9) * 0.35; } return a; },
  unjam: () => { const a = nbuf(0.9); L.bp(a, 1400, 0.6); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.5)) * 0.4 * (t < 0.5 ? 1 : 0); } L.addInto(a, arp(0.8, [0, 5, 9, 12], 0.05, 698, 6, 0.2), Math.round(0.25 * SR)); return a; },
  flip_warn: () => { const a = L.buf(1.0); for (const [s, at] of [[0, 0], [0, 0.3]]) for (let i = Math.round(at * SR); i < a.length; i++) { const t = i / SR - at; a[i] += (tone(988 * Math.pow(2, s / 12), t) + 0.4 * tone(1976, t)) * env(t, 0.004, 6) * 0.3; } return a; },
  flip: () => { const a = L.buf(0.7); for (let i = 0; i < a.length; i++) { const t = i / SR, f = 160 + 200 * Math.sin(Math.PI * t / 0.7); a[i] = (tone(f, t) * 0.5 + 0.2 * Math.sign(tone(f * 2, t))) * Math.sin(Math.PI * t / 0.7) * 0.5; } L.lp(a, 2000); return a; },
  shop_move: () => { const a = nbuf(1.6); L.lp(a, 300); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * Math.sin(Math.PI * t / 1.6) * 0.9 + tone(70, t) * Math.sin(Math.PI * t / 1.6) * 0.3 * (0.7 + 0.3 * Math.sin(L.TAU * 6 * t)); } return a; },
  order: () => { const a = L.buf(0.7); for (const [f, at] of [[1318.5, 0], [1760, 0.1]]) for (let i = Math.round(at * SR); i < a.length; i++) { const t = i / SR - at; a[i] += (tone(f, t) + 0.3 * tone(f * 2.76, t)) * env(t, 0.003, 7) * 0.3; } return a; },
  dash: () => { const a = nbuf(0.35); L.bp(a, 1600, 0.7); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.35)) * 0.6; } return a; },
  step: () => { const a = nbuf(0.09); L.lp(a, 1200); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.001, 60) * 0.6 + tone(200, t) * env(t, 0.001, 70) * 0.3; } return a; },
  count: () => { const a = L.buf(0.35); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(880, t) + 0.3 * tone(1760, t)) * env(t, 0.005, 9) * 0.4; } return a; },
  go: () => { const a = arp(1.2, [0, 4, 7, 12], 0, 523.25, 2.2, 0.14); L.addInto(a, jingle(1, 0.6), 0); return a; },
  time: () => { const a = L.buf(2.0); L.addInto(a, jingle(1, 0.8), 0); L.addInto(a, jingle(1, 0.8), Math.round(0.35 * SR)); L.addInto(a, arp(1.6, [0, 4, 7, 12, 16, 19, 24], 0.08, 523.25, 2.5, 0.14), Math.round(0.2 * SR)); return a; },
  star: () => arp(0.9, [0, 7, 12, 19], 0.05, 1046.5, 5, 0.22),
  ui_move: () => { const a = L.buf(0.12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = tone(1318, t) * env(t, 0.002, 30) * 0.3; } return a; },
  ui_select: () => { const a = L.buf(0.3); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(1046, t) * env(t, 0.002, 14) + tone(1568, t) * env(Math.max(0, t - 0.06), 0.002, 12) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  ui_back: () => { const a = L.buf(0.25); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(784, t) * env(t, 0.002, 16) + tone(523, t) * env(Math.max(0, t - 0.06), 0.002, 14) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  /* the belts' soft hum and the rollers' tick: a loop the game plays under a night */
  belt_loop: () => { const a = L.buf(2.0); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(60, t) * 0.5 + tone(120, t) * 0.2) * 0.3; } for (let k = 0; k < 8; k++) { const at = Math.round(k * 0.25 * SR); for (let i = 0; i < 1600 && at + i < a.length; i++) a[at + i] += tone(1800, i / SR) * env(i / SR, 0.001, 80) * 0.08; } return seamLoop(a); },
};

const only = process.argv.slice(2);
const want = (n) => !only.length || only.includes(n);
for (const [name, fn] of [['music_play', play], ['music_title', title], ['music_results', results]]) {
  if (!want(name)) continue;
  const ch = fn();
  L.writeOgg(join(OUT, name + '.ogg'), ch, TMP, 4, SR);
  console.log(name, (ch[0].length / SR).toFixed(1) + ' s');
}
for (const [name, fn] of Object.entries(SFX)) {
  if (!want(name)) continue;
  const a = fn();
  L.norm(a, name.endsWith('_loop') ? 0.5 : 0.85);
  L.writeOgg(join(OUT, name + '.ogg'), [a], TMP, 5, SR);
}
console.log('effects', Object.keys(SFX).filter(want).length);
rmSync(join(HERE, 'out'), { recursive: true, force: true });
