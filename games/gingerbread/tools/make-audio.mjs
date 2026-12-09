// gingerbread's sounds and music, composed and synthesised here (no samples, no recordings): our own arrangements of
// three carols in the public domain (Up on the Housetop, B. R. Hanby 1864, for play; Deck the Halls, a traditional
// Welsh air, for the title; Jingle Bells, J. L. Pierpont 1857, for the results) and every effect (a piece landing, a
// turn, crumbs, the icing, candy, a roof, the mixer's hum, the judges' cards and stars, cheers). The synthesisers
// and the sequencer are sledrace's (tools/audio/, from the cartwheel-examples racer game, MIT, same author). Every
// song is a seamless loop.
//   node games/gingerbread/tools/make-audio.mjs        writes games/gingerbread/assets/audio/*.ogg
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
const R = L.rng(0x9b1e);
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

// ── play: Up on the Housetop, C major, 124 bpm, sleigh bells, a glockenspiel tune over a bouncing bass ──
function play() {
  const S = new Song({ bpm: 124, bars: 16, swing: 0.1, tail: 3, seed: 3 });
  S.addBus('drums', { gain: 0.6, rev: 0.08 }).addBus('bells', { gain: 0.4, pan: 0.25, rev: 0.12 }).addBus('bass', { gain: 0.85, duck: 0.2 })
    .addBus('lead', { gain: 0.7, pan: -0.1, rev: 0.25, dly: 0.12 }).addBus('chords', { gain: 0.4, pan: 0.15, rev: 0.2, chorusOn: true }).addBus('pizz', { gain: 0.45, pan: 0.3, rev: 0.25 });
  const root = 60;
  const half = [[1, 'M'], [5, '7'], [1, 'M'], [5, '7'], [4, 'M'], [1, 'M'], [1, 'M'], [5, '7']];
  const prog = [...half, ...half];
  for (let b = 0; b < 16; b++) {
    S.grid('drums', b, { kick: 'x.......x.......', snare: '....x.......x...', hat: 'x.x.x.x.x.x.x.x.' }, { kick: ['kick', { f0: 120, f1: 50 }], snare: ['snare', { bright: 1.0, body: 0.4 }], hat: ['hat'] });
    for (let i = 0; i < 16; i += 4) S.put('bells', jingle(i % 8 === 0 ? 0.9 : 0.6), S.t(b, i));
  }
  bassline(S, 0, prog, root, '1...5...1...5...');
  chords(S, 'chords', keys, 0, prog, root, '..x...x...x...x.', 0.32);
  const tune = M(
    "5 . 5 . 6 . 5 . 3 . 1 . 3 . 5 .", "6 . 6 . 5 . 3 . 2 . 3 . 2 - - .",
    "5 . 5 . 6 . 5 . 3 . 1 . 3 . 5 .", "6 . 6 . 5 . 2 . 3 . 1 - - . . .",
    "4 . 4 . 6 - - . 3 . 3 . 5 - - .", "2 . 2 . 5 - - . 3 . 1 . 3 - - .",
    "5 . 5 . 6 . 5 . 3 . 1 . 3 . 5 .", "6 . 6 . 5 . 2 . 3 . 1 - - . . .",
  );
  S.line('lead', glock, 0, tune, SCALES.major, root + 12, { vel: 0.85 });
  S.line('lead', whistle, 8, tune, SCALES.major, root + 12, { vel: 0.55 });
  chords(S, 'pizz', pizz, 8, half, root, 'x.x.x.x.x.x.x.x.', 0.35);
  return finish(S.mix({ revSize: 0.8, duckDepth: 0.2 }), { rms: 0.12 });
}

// ── the title: Deck the Halls, G major, 100 bpm, celesta and pizzicato, a soft whistle ──
function title() {
  const S = new Song({ bpm: 100, bars: 16, swing: 0.08, tail: 4, seed: 5 });
  S.addBus('bells', { gain: 0.3, pan: 0.3, rev: 0.3 }).addBus('bass', { gain: 0.7 }).addBus('pizz', { gain: 0.55, pan: -0.2, rev: 0.3 })
    .addBus('lead', { gain: 0.65, rev: 0.4, dly: 0.2 }).addBus('chords', { gain: 0.32, rev: 0.35, chorusOn: true });
  const root = 67;
  const half = [[1, 'M'], [5, '7'], [1, 'M'], [5, '7'], [5, '7'], [1, 'M'], [1, 'M'], [5, '7']];
  const prog = [...half, ...half];
  for (let b = 0; b < 16; b++) for (const i of [0, 8]) S.put('bells', jingle(0.45, 0.5), S.t(b, i));
  bassline(S, 0, prog, root - 12, '1.......5.......');
  chords(S, 'pizz', pizz, 0, prog, root - 12, 'x...x.x.x...x.x.', 0.42);
  chords(S, 'chords', keys, 0, prog, root, 'x...............', 0.28);
  const tune = M(
    "5 - - 4 3 . 2 . 1 . 2 . 3 . 1 .", "2 . 3 . 4 . 2 . 3 - 2 1 7, . 1 .",
    "5 - - 4 3 . 2 . 1 . 2 . 3 . 1 .", "2 . 3 . 4 . 2 . 3 - 2 1 7, . 1 .",
    "2 - - 3 4 . 2 . 3 - - 4 5 . 2 .", "3 . 4 . 5 . 3 . 4 . 5 . 6 . 7 .",
    "5 - - 4 3 . 2 . 1 . 2 . 3 . 1 .", "6 . 6 . 6 . 6 . 5 - 4 3 2 . 1 .",
  );
  S.line('lead', celesta, 0, tune, SCALES.major, root, { vel: 0.8 });
  S.line('lead', whistle, 8, tune, SCALES.major, root, { vel: 0.5 });
  return finish(S.mix({ revSize: 0.86 }), { rms: 0.11 });
}

// ── the results: Jingle Bells' chorus, F major, 132 bpm, bright and bouncy, eight bars that loop ──
function results() {
  const S = new Song({ bpm: 132, bars: 8, swing: 0.06, tail: 3, seed: 9 });
  S.addBus('drums', { gain: 0.7, rev: 0.1 }).addBus('bells', { gain: 0.5, rev: 0.2 }).addBus('bass', { gain: 0.8 })
    .addBus('brass', { gain: 0.5, rev: 0.25 }).addBus('lead', { gain: 0.75, rev: 0.3 });
  const root = 65;
  const prog = [[1, 'M'], [1, 'M'], [4, 'M'], [5, '7'], [1, 'M'], [1, 'M'], [4, 'M'], [5, '7']];
  for (let b = 0; b < 8; b++) {
    S.grid('drums', b, { kick: 'x.....x.x.......', snare: '....x.......x.x.', hat: 'x.x.x.x.x.x.x.x.' });
    for (let i = 0; i < 16; i += 2) S.put('bells', jingle(i % 4 === 0 ? 0.9 : 0.55), S.t(b, i));
  }
  bassline(S, 0, prog, root, '1.5.1.5.1.5.3.5.');
  chords(S, 'brass', brass, 0, prog, root, 'x.....x.....x...', 0.42);
  S.line('lead', glock, 0, M(
    "3 . 3 . 3 - - . 3 . 3 . 3 - - .", "3 . 5 . 1 . . 2 3 - - - - - - .",
    "4 . 4 . 4 . . 4 4 . 3 . 3 . 3 3", "3 . 2 . 2 . 3 . 2 - - . 5 - - .",
    "3 . 3 . 3 - - . 3 . 3 . 3 - - .", "3 . 5 . 1 . . 2 3 - - - - - - .",
    "4 . 4 . 4 . . 4 4 . 3 . 3 . 3 3", "5 . 5 . 4 . 2 . 1 - - - - - - .",
  ), SCALES.major, root + 12, { vel: 0.9 });
  return finish(S.mix({ revSize: 0.82 }), { rms: 0.13 });
}

// ── effects ───────────────────────────────────────────────────────────
const env = (t, a, d) => (t < a ? t / a : Math.exp(-(t - a) * d));
const tone = (f, t) => Math.sin(L.TAU * f * t);
function seamLoop(a, fade = 0.08) {
  const n = Math.round(fade * SR), out = a.slice(0, a.length - n);
  for (let i = 0; i < n; i++) { const k = i / n; out[i] = out[i] * k + a[a.length - n + i] * (1 - k); }
  return out;
}
/* a woody knock: a gingerbread piece set down (pitch, how hard) */
function knock(f0, len, hard) {
  const a = nbuf(len); L.lp(a, 600 + 900 * hard);
  for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = a[i] * env(t, 0.002, 30) * (0.5 + 0.5 * hard) + tone(f0 * (1 - 0.2 * t), t) * env(t, 0.002, 22) * 0.8 + tone(f0 * 2.3, t) * env(t, 0.001, 40) * 0.25; }
  return a;
}
const chime = (notes, base, gap, dec, amp) => { const a = L.buf(gap * notes.length + 0.8); notes.forEach((s, k) => { const f = base * Math.pow(2, s / 12); for (let i = Math.round(k * gap * SR); i < a.length; i++) { const t = i / SR - k * gap; a[i] += (tone(f, t) + 0.3 * tone(f * 2.76, t)) * env(t, 0.004, dec) * amp; } }); return a; };
const SFX = {
  land: () => knock(180, 0.3, 0.4),
  thud: () => knock(120, 0.45, 1),
  turn: () => { const a = L.buf(0.18); for (let i = 0; i < a.length; i++) { const t = i / SR, f = 900 + 1400 * t; a[i] = tone(f, t) * env(t, 0.004, 22) * 0.3; } return a; },
  /* a piece crumbling on the counter: a tumble of little knocks and a dry crunch */
  crumble: () => { const a = L.buf(0.9); for (let k = 0; k < 9; k++) L.addInto(a, knock(200 + R() * 300, 0.2, 0.3 + R() * 0.4).map((x) => x * (0.9 - k * 0.07)), Math.round((k * 0.07 + R() * 0.03) * SR)); const c = nbuf(0.9); L.bp(c, 3000, 0.6); for (let i = 0; i < a.length; i++) a[i] += c[i] * env(i / SR, 0.01, 6) * 0.25; return a; },
  /* the icing: a squeeze of the bag (a soft rising hiss) and a little sparkle */
  ice: () => { const a = nbuf(0.8); L.bp(a, 1800, 0.5); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.55)) * 0.45 * (t < 0.55 ? 1 : 0); } L.addInto(a, chime([0, 7, 12], 1568, 0.05, 9, 0.15), Math.round(0.45 * SR)); return a; },
  got_icing: () => chime([0, 4, 7, 12], 1046.5, 0.05, 7, 0.22),
  candy: () => chime([0, 12], 1318.5, 0.06, 10, 0.25),
  roof: () => { const a = chime([0, 4, 7, 12, 16], 784, 0.06, 5, 0.2); L.addInto(a, jingle(0.8, 0.5), Math.round(0.1 * SR)); return a; },
  /* the stand mixer: a motor's hum with a rattle in it (a loop) */
  mixer: () => { const a = L.buf(1.6); const n = nbuf(1.6); L.bp(n, 400, 0.8); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (0.5 * Math.sin(L.TAU * 110 * t) + 0.3 * Math.sin(L.TAU * 220 * t) + 0.15 * Math.sign(Math.sin(L.TAU * 55 * t))) * 0.35 + n[i] * (0.4 + 0.4 * Math.sin(L.TAU * 12 * t)) * 0.5; } return seamLoop(a); },
  star: () => chime([0, 7, 12], 1760, 0.045, 8, 0.2),
  card: () => { const a = nbuf(0.25); L.bp(a, 2500, 0.8); for (let i = 0; i < a.length; i++) a[i] *= env(i / SR, 0.003, 18) * 0.5; return a; },
  /* little voices: a cheer (a rising happy chord of hums) and a kind "aww" (falling) */
  cheer: () => { const a = L.buf(0.9); [0, 4, 7].forEach((s) => { for (let i = 0; i < a.length; i++) { const t = i / SR, f = 392 * Math.pow(2, s / 12) * (1 + 0.15 * t), v = Math.sin(Math.PI * Math.min(1, t / 0.9)); a[i] += (Math.sin(L.TAU * f * t) + 0.4 * Math.sin(L.TAU * f * 2 * t) + 0.2 * Math.sin(L.TAU * f * 3 * t)) * v * 0.12 * (1 + 0.1 * Math.sin(L.TAU * 6 * t)); } }); return a; },
  aww: () => { const a = L.buf(0.8); for (let i = 0; i < a.length; i++) { const t = i / SR, f = 440 * (1 - 0.35 * t), v = Math.sin(Math.PI * Math.min(1, t / 0.8)); a[i] = (Math.sin(L.TAU * f * t) + 0.5 * Math.sin(L.TAU * f * 2 * t) + 0.25 * Math.sin(L.TAU * f * 3 * t)) * v * 0.22; } return a; },
  slide: () => { const a = nbuf(0.5); L.bp(a, 1200, 0.4); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.5)) * 0.4; } return a; },
  whoosh: () => { const a = nbuf(0.35); L.bp(a, 900, 0.5); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] *= Math.sin(Math.PI * Math.min(1, t / 0.35)) * 0.35; } return a; },
  tick: () => { const a = L.buf(0.12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = tone(1760, t) * env(t, 0.001, 40) * 0.35; } return a; },
  fanfare: () => { const a = chime([0, 4, 7, 12, 16, 19], 523.25, 0.08, 2.5, 0.16); L.addInto(a, jingle(1, 0.8), Math.round(0.3 * SR)); return a; },
  count: () => { const a = L.buf(0.35); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(880, t) + 0.3 * tone(1760, t)) * env(t, 0.005, 9) * 0.4; } return a; },
  go: () => { const a = L.buf(1.2); [0, 4, 7, 12].forEach((s) => { const f = 523.25 * Math.pow(2, s / 12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] += (tone(f, t) + 0.5 * tone(f * 2, t) + 0.2 * tone(f * 3, t)) * env(t, 0.01, 2.2) * 0.14; } }); L.addInto(a, jingle(1, 0.6), 0); return a; },
  ui_move: () => { const a = L.buf(0.12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = tone(1318, t) * env(t, 0.002, 30) * 0.3; } return a; },
  ui_select: () => { const a = L.buf(0.3); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(1046, t) * env(t, 0.002, 14) + tone(1568, t) * env(Math.max(0, t - 0.06), 0.002, 12) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
  ui_back: () => { const a = L.buf(0.25); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (tone(784, t) * env(t, 0.002, 16) + tone(523, t) * env(Math.max(0, t - 0.06), 0.002, 14) * (t > 0.06 ? 1 : 0)) * 0.28; } return a; },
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
  L.norm(a, name === 'mixer' ? 0.6 : 0.85);
  L.writeOgg(join(OUT, name + '.ogg'), [a], TMP, 5, SR);
}
rmSync(join(HERE, 'out'), { recursive: true, force: true });
console.log('effects', Object.keys(SFX).filter(want).length);
