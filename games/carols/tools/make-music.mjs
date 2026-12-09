// Lantern Choir's carols: four public-domain melodies in our own arrangements, sung by four synthesised parts, and the
// charts the game plays from the very same notes. Nothing is sampled or downloaded: the voices are additive formant
// synthesis ("la" and "oo" and "doo"), the handbells and the band are the racer example's synthesisers
// (tools/audio/, MIT).
//
//   node games/carols/tools/make-music.mjs            writes games/carols/assets/audio/<carol>_{band,p0..p3}.ogg
//                                                     and games/carols/src/songs.gen.h
//   node games/carols/tools/make-music.mjs --charts   only the charts (src/songs.gen.h), no audio
//
// Each carol: a two-bar intro (the count-in), the tune sung at three houses with a two-bar walk between them, and a
// two-bar ending. Five stems start together in the game on one mixer frame: the band (stereo) and the four parts
// (mono): 0 melody, 1 harmony, 2 handbells, 3 low voice. A part's stem holds exactly the notes of its chart, so a note
// in the game is heard where it is drawn (tests/carols-sync.mjs checks the onsets in the decoded audio).
import { mkdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import * as L from './audio/audiolib.mjs';
import { pluck, mallet, synth, finish } from './audio/musiclib.mjs';

L.useSR(32000);
const SR = 32000, TAU = Math.PI * 2;
const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'audio');
const GEN = join(HERE, '..', 'src', 'songs.gen.h');
const TMP = join(HERE, 'out');
const chartsOnly = process.argv.includes('--charts');
const sfxOnly = process.argv.includes('--sfx');
mkdirSync(OUT, { recursive: true });

// ── the carols ──────────────────────────────────────────────────────────
// melody: bars split by '|', notes "E4/1" (name, octave, beats; '.' for a dotted value is written out as 1.5), "r/1" a
// rest. chords: one string per bar, chords spread evenly over the bar. pickup: beats before bar 1.
const NOTE = { C: 0, 'C#': 1, D: 2, 'D#': 3, E: 4, F: 5, 'F#': 6, G: 7, 'G#': 8, A: 9, 'A#': 10, B: 11 };
const CH = { C: [0, 4, 7], F: [5, 9, 0], G: [7, 11, 2], G7: [7, 11, 2, 5], D: [2, 6, 9], D7: [2, 6, 9, 0], Am: [9, 0, 4], E: [4, 8, 11], E7: [4, 8, 11, 2], Dm: [2, 5, 9], A: [9, 1, 4], Em: [4, 7, 11] };

const CAROLS = [
  {
    id: 'jingle', title: 'Jingle Bells', credit: 'Jingle Bells (James Lord Pierpont, 1857), public domain', bpm: 126, meter: 4, key: 0, pickup: 0, bells: false, sleigh: true, seed: 11,
    melody: [
      'E4/1 E4/1 E4/2', 'E4/1 E4/1 E4/2', 'E4/1 G4/1 C4/1.5 D4/0.5', 'E4/4',
      'F4/1 F4/1 F4/1.5 F4/0.5', 'F4/1 E4/1 E4/1 E4/0.5 E4/0.5', 'E4/1 D4/1 D4/1 E4/1', 'D4/2 G4/2',
      'E4/1 E4/1 E4/2', 'E4/1 E4/1 E4/2', 'E4/1 G4/1 C4/1.5 D4/0.5', 'E4/4',
      'F4/1 F4/1 F4/1.5 F4/0.5', 'F4/1 E4/1 E4/1 E4/0.5 E4/0.5', 'G4/1 G4/1 F4/1 D4/1', 'C4/4',
    ],
    chords: ['C', 'C', 'C', 'C', 'F', 'C', 'D7', 'G7', 'C', 'C', 'C', 'C', 'F', 'C', 'G7', 'C'],
  },
  {
    id: 'deck', title: 'Deck the Halls', credit: 'Deck the Halls (Welsh traditional, 16th century), public domain', bpm: 112, meter: 4, key: 2, pickup: 0, bells: true, sleigh: false, seed: 23,
    melody: [
      'G4/1.5 F4/0.5 E4/1 D4/1', 'C4/1 D4/1 E4/1 C4/1', 'D4/0.5 E4/0.5 F4/0.5 D4/0.5 E4/1.5 D4/0.5', 'C4/1 B3/1 C4/2',
      'G4/1.5 F4/0.5 E4/1 D4/1', 'C4/1 D4/1 E4/1 C4/1', 'D4/0.5 E4/0.5 F4/0.5 D4/0.5 E4/1.5 D4/0.5', 'C4/1 B3/1 C4/2',
      'D4/1.5 E4/0.5 F4/1 D4/1', 'E4/1.5 F4/0.5 G4/1 D4/1', 'E4/0.5 F#4/0.5 G4/1 A4/0.5 B4/0.5 C5/1', 'B4/1 A4/1 G4/2',
      'G4/1.5 F4/0.5 E4/1 D4/1', 'C4/1 D4/1 E4/1 C4/1', 'A4/0.5 A4/0.5 A4/0.5 A4/0.5 G4/1.5 F4/0.5', 'E4/1 D4/1 C4/2',
    ],
    chords: ['C', 'C', 'G7 C', 'G7 C', 'C', 'C', 'G7 C', 'G7 C', 'G', 'C G', 'D G', 'D G', 'C', 'C', 'F G', 'G7 C'],
  },
  {
    id: 'joy', title: 'Joy to the World', credit: 'Joy to the World (melody Antioch, arranged by Lowell Mason, 1839), public domain', bpm: 112, meter: 4, key: 0, pickup: 0, bells: true, sleigh: false, seed: 41,
    melody: [
      'C5/2 B4/1.5 A4/0.5', 'G4/3 F4/1', 'E4/2 D4/2', 'C4/3 G4/1',
      'A4/3 A4/1', 'B4/3 B4/1', 'C5/3 C5/1', 'C5/1 B4/1 A4/1 G4/1',
      'G4/1.5 F4/0.5 E4/1 C5/1', 'C5/1 B4/1 A4/1 G4/1', 'G4/1.5 F4/0.5 E4/1 E4/1', 'E4/1 E4/1 E4/1 E4/0.5 F4/0.5',
      'G4/3 F4/0.5 E4/0.5', 'D4/1 D4/1 D4/1 D4/0.5 E4/0.5', 'F4/3 E4/0.5 D4/0.5', 'C4/1 C5/2 A4/1',
      'G4/1.5 F4/0.5 E4/1 F4/1', 'E4/2 D4/2', 'C4/4',
    ],
    chords: ['C', 'C G', 'C G', 'C G', 'F', 'G', 'C', 'C G', 'C', 'C G', 'C', 'C', 'C', 'G', 'G7', 'C F', 'C G7', 'C G7', 'C'],
  },
  {
    id: 'wish', title: 'We Wish You a Merry Christmas', credit: 'We Wish You a Merry Christmas (English traditional), public domain', bpm: 150, meter: 3, key: 2, pickup: 1, bells: true, sleigh: true, seed: 37,
    pickupNote: 'G3/1',
    melody: [
      'C4/1 C4/0.5 D4/0.5 C4/0.5 B3/0.5', 'A3/1 A3/1 A3/1', 'D4/1 D4/0.5 E4/0.5 D4/0.5 C4/0.5', 'B3/1 G3/1 G3/1',
      'E4/1 E4/0.5 F4/0.5 E4/0.5 D4/0.5', 'C4/1 A3/1 G3/0.5 G3/0.5', 'A3/1 D4/1 B3/1', 'C4/2 G3/1',
      'C4/1 C4/0.5 D4/0.5 C4/0.5 B3/0.5', 'A3/1 A3/1 A3/1', 'D4/1 D4/0.5 E4/0.5 D4/0.5 C4/0.5', 'B3/1 G3/1 G3/1',
      'E4/1 E4/0.5 F4/0.5 E4/0.5 D4/0.5', 'C4/1 A3/1 G3/0.5 G3/0.5', 'A3/1 D4/1 B3/1', 'C4/3',
    ],
    chords: ['C', 'F', 'D7', 'G', 'E7', 'Am Am F', 'F G G', 'C', 'C', 'F', 'D7', 'G', 'E7', 'Am Am F', 'F G G', 'C'],
  },
];

const INTRO_BARS = 2, WALK_BARS = 2, END_BARS = 2, HOUSES = 3;
const midiOf = (tok) => { const m = /^([A-G]#?)(-?\d)$/.exec(tok); if (!m) throw new Error('bad note ' + tok); return 12 * (+m[2] + 1) + NOTE[m[1]]; };
function parseBar(str) {
  return str.trim().split(/\s+/).map((t) => { const [n, b] = t.split('/'); return { rest: n === 'r', midi: n === 'r' ? 0 : midiOf(n), beats: +b }; });
}

// one carol's parts as notes in beats from the song's start: {beat, dur, midi, kind 0 star 1 bell, hold, together, few}
function arrange(c) {
  const meter = c.meter, secBeats = c.melody.length * meter, walk = WALK_BARS * meter;
  const bars = c.melody.map(parseBar);
  bars.forEach((b, i) => { const s = b.reduce((a, n) => a + n.beats, 0); if (Math.abs(s - meter) > 1e-6) throw new Error(`${c.id} bar ${i + 1}: ${s} beats`); });
  if (c.chords.length !== bars.length) throw new Error(`${c.id}: ${c.chords.length} chords for ${bars.length} bars`);
  const chordAt = (bar, beatInBar) => { const cs = c.chords[bar].split(' '); return CH[cs[Math.min(cs.length - 1, Math.floor(beatInBar * cs.length / meter))]]; };
  const houses = [];
  for (let h = 0; h < HOUSES; h++) {
    const s0 = INTRO_BARS * meter + h * (secBeats + walk);
    const parts = [[], [], [], []];
    // melody: every note (the pickup sung in the walk before, but charted with this house)
    const mel = [];
    if (c.pickup) { const p = parseBar(c.pickupNote)[0]; mel.push({ beat: s0 - c.pickup, dur: p.beats, midi: p.midi, bar: -1, inBar: 0 }); }
    bars.forEach((b, bi) => { let at = 0; for (const n of b) { if (!n.rest) mel.push({ beat: s0 + bi * meter + at, dur: n.beats, midi: n.midi, bar: bi, inBar: at }); at += n.beats; } });
    const last = mel[mel.length - 1];
    const tog = (n) => n.bar >= 0 && n.inBar === 0 && n.bar % 4 === 0;
    for (const n of mel) parts[0].push({ beat: n.beat, dur: n.dur, midi: n.midi + c.key, kind: 0, hold: n.dur >= 2, together: tog(n), bar: n.bar, inBar: n.inBar });
    // harmony: the melody's rhythm with notes under a beat merged into the beat they start; the chord tone a third to a
    // sixth under the melody
    for (let i = 0; i < mel.length; i++) {
      const n = mel[i];
      if (n.bar < 0) continue;
      if (parts[1].length) { const p = parts[1][parts[1].length - 1]; if (n.beat < p.beat + 1 - 1e-6) { p.dur = n.beat + n.dur - p.beat; p.hold = p.dur >= 2; continue; } }
      const ch = chordAt(n.bar, n.inBar);
      let best = null;
      for (let m = n.midi - 9; m <= n.midi - 3; m++) if (ch.includes(((m % 12) + 12) % 12)) best = best === null || Math.abs(m - (n.midi - 4)) < Math.abs(best - (n.midi - 4)) ? m : best;
      if (best === null) best = n.midi - 5;
      parts[1].push({ beat: n.beat, dur: n.dur, midi: best + c.key, kind: 0, hold: n.dur >= 2, together: tog(n), bar: n.bar, inBar: n.inBar });
    }
    // handbells: a chord tone a beat (the last bar: one ring), arpeggiated up the chord; the back half of the bar on
    // the off beats only in the "more" charts
    bars.forEach((b, bi) => {
      for (let k = 0; k < (bi === bars.length - 1 ? 1 : meter); k++) {
        const ch = chordAt(bi, k), tone = ch[k % ch.length];
        let m = 72 + tone; if (m > 79) m -= 12;
        const few = meter === 4 ? k % 2 === 0 : k === 0;
        parts[2].push({ beat: s0 + bi * meter + k, dur: bi === bars.length - 1 ? meter : 1, midi: m + c.key, kind: c.bells ? 1 : 0, hold: false, together: k === 0 && bi % 4 === 0, few, bar: bi, inBar: k });
      }
    });
    // the low voice: the chord's root on the bar's first beat (and the third in 4/4), the last bar of each phrase held
    bars.forEach((b, bi) => {
      const phraseEnd = bi % 4 === 3;
      const beats = phraseEnd ? [0] : meter === 4 ? [0, 2] : [0];
      for (const k of beats) {
        const ch = chordAt(bi, k);
        let m = 48 + ch[0]; if (m > 55) m -= 12;
        const dur = phraseEnd ? meter : meter === 4 ? 2 : meter;
        parts[3].push({ beat: s0 + bi * meter + k, dur, midi: m + c.key, kind: 0, hold: phraseEnd, together: k === 0 && bi % 4 === 0, few: k === 0, bar: bi, inBar: k });
      }
    });
    // "few" (the easy charts): at most one note a beat in the melody (Together notes always), every harmony note
    for (const p of [parts[0], parts[1]]) {
      let lastKept = -1e9;
      for (const n of p) { n.few = n.together || n.beat - lastKept >= 1 - 1e-6; if (n.few) lastKept = n.beat; }
    }
    // every part has a note on each Together beat
    const togBeats = new Set(parts[0].filter((n) => n.together).map((n) => n.beat));
    for (let p = 1; p < 4; p++) for (const tb of togBeats) if (!parts[p].some((n) => Math.abs(n.beat - tb) < 1e-6 && n.together)) throw new Error(`${c.id} house ${h} part ${p}: no Together note at beat ${tb}`);
    // a Together chord at the end: every part's last note holds to the end (the bells ring)
    for (const p of parts) { const n = p[p.length - 1]; n.together = true; n.few = true; }
    houses.push({ s0: s0 - c.pickup, s1: s0 + secBeats, parts });
  }
  return { houses, totalBeats: (INTRO_BARS + HOUSES * c.melody.length + (HOUSES - 1) * WALK_BARS + END_BARS) * meter, secBeats, walk };
}

// ── the voices ──────────────────────────────────────────────────────────
const VOWEL = {
  la: [[750, 90, 1], [1150, 100, 0.55], [2850, 140, 0.22], [3300, 220, 0.12]],
  oo: [[330, 70, 1], [760, 90, 0.32], [2450, 140, 0.08], [3200, 240, 0.05]],
  oh: [[480, 80, 1], [830, 90, 0.5], [2650, 140, 0.15], [3200, 240, 0.08]],
};
const formant = (fs, f) => { let g = 0; for (const [F, bw, a] of fs) { const x = (f - F) / (bw * 0.6); g += a / (1 + x * x); } return g; };
const R = L.rng(0xca401);
// one sung note: an ensemble of three singers, each a harmonic series shaped by the vowel's formants; a consonant at the
// front ('l': the first formant slides up from low, 'd': a short burst) and vibrato that grows in on long notes
function sing(f, dur, { vowel = 'la', cons = 'l', vel = 1, n = 3, bright = 1 }) {
  const rel = 0.09, len = Math.ceil((dur + rel) * SR), out = new Float32Array(len);
  const V = VOWEL[vowel], nh = Math.max(4, Math.floor(4200 / f));
  for (let s = 0; s < n; s++) {
    const det = (s - (n - 1) / 2) * 0.0045 + (R() - 0.5) * 0.002, vr = 4.8 + R() * 1.1, vph = R() * TAU, jit = Math.floor(R() * 0.006 * SR);
    const amps = new Float32Array(nh + 1), amps0 = new Float32Array(nh + 1);
    for (let k = 1; k <= nh; k++) { const fk = f * k; amps[k] = Math.pow(k, -0.9 * (2 - bright)) * formant(V, fk); amps0[k] = Math.pow(k, -1.3) * formant([[260, 60, 1], [V[1][0] * 0.8, 90, 0.3]], fk); }
    let ph = R() * TAU;
    for (let i = jit; i < len; i++) {
      const t = (i - jit) / SR;
      const vib = 1 + 0.0055 * Math.min(1, Math.max(0, (t - 0.22) * 3)) * Math.sin(TAU * vr * t + vph);
      ph += TAU * f * (1 + det) * vib / SR;
      // the consonant's slide: low formants for the first 45 ms ('l') blend into the vowel
      const c = cons === 'l' ? Math.min(1, t / 0.045) : 1;
      let v = 0;
      for (let k = 1; k <= nh; k++) v += Math.sin(ph * k) * (amps[k] * c + amps0[k] * (1 - c));
      const a = Math.min(1, t / 0.018), e = t > dur ? Math.max(0, 1 - (t - dur) / rel) ** 2 : 1, swell = 0.85 + 0.15 * Math.min(1, t / 0.4);
      out[i] += v * a * e * swell / n;
    }
  }
  if (cons === 'd') for (let i = 0; i < 0.012 * SR && i < len; i++) out[i] += R.noise() * 0.25 * (1 - i / (0.012 * SR));
  return out.map((x) => x * vel * 0.35);
}
const handbell = mallet({ ratios: [1, 2.0, 3.01, 4.2, 5.4], amps: [1, 0.55, 0.25, 0.12, 0.08], dec: 1.6, knock: 0.15, bell: 1 });
const celesta = mallet({ ratios: [1, 4.0, 10.2], amps: [1, 0.25, 0.08], dec: 2.4, knock: 0.1, bell: 0.3 });
const glock = mallet({ ratios: [1, 2.76, 5.4, 8.9], amps: [1, 0.4, 0.18, 0.08], dec: 3.2, knock: 0.2, bell: 0.6 });
const pizz = pluck({ bright: 0.45, damp: 0.995, ring: 0.3 });
const pad = synth({ osc: [['saw', -7, 0.5], ['saw', 7, 0.5]], a: 0.35, d: 0.6, s: 0.8, r: 0.6, cut: 1500, q: 0.6 });
const block = (v = 1) => { const a = L.buf(0.12); for (let i = 0; i < a.length; i++) { const t = i / SR; a[i] = (Math.sin(TAU * 1250 * t) * 0.8 + Math.sin(TAU * 2450 * t) * 0.3) * Math.exp(-t * 55); } return a.map((x) => x * v * 0.5); };
function jingle(v = 1, len = 0.3) {
  const out = L.buf(len);
  for (let k = 0; k < 7; k++) {
    const f0 = 3800 + R() * 3600, t0 = R() * 0.025, d = 16 + R() * 10;
    for (let i = Math.round(t0 * SR); i < out.length; i++) { const t = i / SR - t0; out[i] += (Math.sin(TAU * f0 * t) + 0.6 * Math.sin(TAU * f0 * 1.51 * t)) * Math.exp(-t * d) * 0.1; }
  }
  return out.map((x) => x * v);
}
const mtof = L.mtof;

// ── rendering ───────────────────────────────────────────────────────────
function render(c, A) {
  const spb = 60 / c.bpm, N = Math.ceil((A.totalBeats * spb + 2.5) * SR);
  const at = (beat) => Math.round(beat * spb * SR);
  const band = [new Float32Array(N), new Float32Array(N)], bandRev = new Float32Array(N);
  const stems = [0, 1, 2, 3].map(() => new Float32Array(N));
  const put = (dst, a, beat, g = 1) => L.addInto(dst, a, at(beat), g);
  const putSt = (a, beat, g, pan, rev) => { const p = (pan + 1) * Math.PI / 4; put(band[0], a, beat, g * Math.cos(p)); put(band[1], a, beat, g * Math.sin(p)); if (rev) put(bandRev, a, beat, g * rev); };
  // the parts
  const VO = [{ vowel: 'la', cons: 'l', vel: 1.0, bright: 1.1 }, { vowel: 'oo', cons: 'l', vel: 0.9, bright: 0.9 }, null, { vowel: 'oh', cons: 'd', vel: 1.15, bright: 0.8, n: 2 }];
  for (const H of A.houses)
    H.parts.forEach((p, pi) => {
      for (const n of p) {
        const durS = Math.max(0.12, n.dur * spb - (n.hold ? 0.02 : 0.06));
        const a = pi === 2 ? handbell(mtof(n.midi), durS, n.together ? 1 : 0.85) : sing(mtof(n.midi), pi === 3 && !n.hold ? Math.min(durS, spb * 1.4) : durS, VO[pi]);
        put(stems[pi], a, n.beat);
      }
    });
  // the band: a soft pad and a pizzicato bass under every bar, celesta arpeggios that grow house by house, sleigh bells
  const meter = c.meter, beats = A.totalBeats;
  const chordOfBeat = (b) => {
    for (let h = 0; h < A.houses.length; h++) {
      const s0 = A.houses[h].s0 + c.pickup;
      if (b >= s0 && b < A.houses[h].s1) { const rel = b - s0, bar = Math.floor(rel / meter), cs = c.chords[bar].split(' '); return { ch: CH[cs[Math.min(cs.length - 1, Math.floor((rel - bar * meter) * cs.length / meter))]], house: h }; }
    }
    // intro, walks and the ending: the tonic, the walks with a turn to the dominant
    const bar0 = Math.floor(b / meter);
    const inWalk = A.houses.some((H) => b >= H.s1 && b < H.s1 + A.walk);
    return { ch: inWalk && bar0 % 2 === 1 ? CH.G7 : CH.C, house: -1 };
  };
  for (let bar = 0; bar * meter < beats; bar++) {
    for (let k = 0; k < meter; k++) {
      const b = bar * meter + k, { ch, house } = chordOfBeat(b);
      const tonic = 36 + ch[0] + c.key + (ch[0] > 7 ? -12 : 0);
      const intro = b < INTRO_BARS * meter, end = b >= beats - END_BARS * meter;
      if (k === 0) {
        const len = meter * spb;
        for (const t of ch.slice(0, 3)) putSt(pad(mtof(60 + t + c.key - (t > 7 ? 12 : 0)), len * 0.98, 0.32), b, 0.5, 0, 0.6);
      }
      if (end && bar * meter + meter >= beats) continue;
      if (k === 0 || (meter === 4 && k === 2)) putSt(pizz(mtof(tonic + (k === 2 ? 7 : 0)), spb * 0.9, 0.9), b, 0.9, -0.15, 0.25);
      // the count-in: a wood block on every beat of the intro (the beat before each house too)
      if (intro) putSt(block(k === 0 ? 1 : 0.7), b, 0.8, 0.2, 0.1);
      // celesta: on the beat at the first house, eighths at the second, eighths with a glockenspiel top at the third
      if (house >= 0 || (!intro && !end)) {
        const lvl = house < 0 ? 0 : house;
        const tones = [...ch, ch[0] + 12].map((t) => 72 + t + c.key - (t > 7 ? 12 : 0));
        putSt(celesta(mtof(tones[k % tones.length]), spb * 0.5, 0.35), b, 0.6, 0.3, 0.5);
        if (lvl >= 1 || house < 0) putSt(celesta(mtof(tones[(k + 2) % tones.length]), spb * 0.4, 0.25), b + 0.5, 0.55, 0.35, 0.5);
        if (lvl >= 2 && k === 0) putSt(glock(mtof(tones[0] + 12), spb, 0.3), b, 0.45, -0.3, 0.6);
      }
      if (c.sleigh || house >= 1) { putSt(jingle(k % 2 ? 0.45 : 0.7), b, 0.5, 0.4, 0.2); if (house >= 2) putSt(jingle(0.3), b + 0.5, 0.45, 0.4, 0.2); }
    }
  }
  // the ending: a glockenspiel run up the tonic chord and a held chord
  const endBeat = beats - END_BARS * meter;
  [0, 4, 7, 12, 16, 19, 24].forEach((t, i) => putSt(glock(mtof(72 + t + c.key - 12), spb, 0.4), endBeat + i * 0.25, 0.55, 0.2 - i * 0.06, 0.6));
  // mix: the band's reverb; the parts each their own room (dry and wet in the stem, so a part fades out whole)
  const [rl, rr] = L.reverb(bandRev, { room: 0.86, damp: 0.4, predelay: 0.02 });
  for (let i = 0; i < N; i++) band[0][i] += rl[i] * 0.9, band[1][i] += rr[i] * 0.9;
  finish(band, { rms: 0.06, peak: 0.7 });
  const GAIN = [0.105, 0.08, 0.08, 0.085];
  stems.forEach((s, pi) => {
    const [wl, wr] = L.reverb(s.map((x) => x * 0.5), { room: 0.82, damp: 0.45, predelay: 0.015 });
    for (let i = 0; i < N; i++) s[i] += (wl[i] + wr[i]) * 0.5;
    L.hp(s, 60, 0.7);
    // a level of its own: the loudness of its notes (not of the gaps)
    let sum = 0, cnt = 0;
    for (let i = 0; i < N; i++) if (Math.abs(s[i]) > 1e-3) sum += s[i] * s[i], cnt++;
    const k = GAIN[pi] / Math.sqrt(sum / Math.max(1, cnt));
    for (let i = 0; i < N; i++) s[i] = Math.tanh(s[i] * k / 0.9) * 0.9;
  });
  return { band, stems, N };
}

// ── the charts as C ─────────────────────────────────────────────────────
const FL_HOLD = 1, FL_TOGETHER = 2, FL_FEW = 4;
let h = `/* Generated by games/carols/tools/make-music.mjs: do not edit. The four carols' charts, from the notes their audio
 * was rendered from (assets/audio/<carol>_band.ogg and _p0.._p3.ogg). Times in ms from the song's first sample. */
#ifndef CAROLS_SONGS_GEN_H
#define CAROLS_SONGS_GEN_H
`;
const songRows = [];
for (const c of CAROLS) {
  const A = arrange(c), spb = 60000 / c.bpm, ms = (b) => Math.round(b * spb);
  for (let p = 0; p < 4; p++) {
    const rows = [];
    A.houses.forEach((H, hi) => {
      for (const n of H.parts[p]) {
        const flags = (n.hold ? FL_HOLD : 0) | (n.together ? FL_TOGETHER : 0) | (n.few ? FL_FEW : 0);
        const len = n.hold ? Math.round((n.dur - 0.35) * spb) : 0;
        rows.push(`{${ms(n.beat)},${len},${n.kind},${flags},${n.midi},${hi}}`);
      }
    });
    h += `static const cn_note SONG_${c.id.toUpperCase()}_P${p}[] = {\n  ${rows.join(',').replace(/((?:[^,]*,){48})/g, '$1\n  ')}\n};\n`;
  }
  const houses = A.houses.map((H) => `{${ms(H.s0)},${ms(H.s1)}}`).join(',');
  songRows.push(`  { "${c.id}", "${c.title}", ${c.bpm}, ${c.meter}, ${c.bells ? 1 : 0}, ${ms(A.totalBeats)}, ${ms(INTRO_BARS * c.meter)}, { ${houses} },\n    { SONG_${c.id.toUpperCase()}_P0, SONG_${c.id.toUpperCase()}_P1, SONG_${c.id.toUpperCase()}_P2, SONG_${c.id.toUpperCase()}_P3 },\n    { ${[0, 1, 2, 3].map((p) => `(int)(sizeof SONG_${c.id.toUpperCase()}_P${p} / sizeof(cn_note))`).join(', ')} } }`);
  if (!chartsOnly && !sfxOnly) {
    const t0 = Date.now();
    const { band, stems } = render(c, A);
    L.writeOgg(join(OUT, `${c.id}_band.ogg`), band, TMP, 4);
    stems.forEach((s, p) => L.writeOgg(join(OUT, `${c.id}_p${p}.ogg`), [s], TMP, 4));
    console.log(`${c.id}: ${(A.totalBeats * 60 / c.bpm).toFixed(1)} s, ${A.houses[0].parts.map((p) => p.length).join('/')} notes a house, ${((Date.now() - t0) / 1000).toFixed(1)} s`);
  }
}
h += `#define CN_SONGS ${CAROLS.length}\nstatic const cn_song CN_SONG[CN_SONGS] = {\n${songRows.join(',\n')}\n};\n#endif\n`;
writeFileSync(GEN, h);
console.log('wrote', GEN);

// ── the sounds ──────────────────────────────────────────────────────────
// a cheer: kids' voices saying "yay", each its own pitch, the vowel gliding from "eh" to "ee" as the pitch rises
function yay(f0, len = 0.7) {
  const n = Math.ceil(len * SR), out = new Float32Array(n);
  let ph = 0;
  for (let i = 0; i < n; i++) {
    const t = i / SR, u = Math.min(1, t / len), f = f0 * (1 + 0.35 * Math.sin(Math.min(1, t / 0.25) * Math.PI / 2) - 0.12 * u);
    ph += TAU * f / SR;
    const F = [[530 - 230 * u, 80, 1], [1850 + 450 * u, 120, 0.6], [2700, 200, 0.2]];
    let v = 0;
    for (let k = 1; k * f < 5000; k++) v += Math.sin(ph * k) * Math.pow(k, -0.8) * formant(F, f * k);
    const e = Math.min(1, t / 0.03) * Math.max(0, 1 - Math.max(0, t - len * 0.55) / (len * 0.45));
    out[i] = v * e * 0.3;
  }
  return out;
}
const mix = (len, parts) => { const o = L.buf(len); for (const [a, at, g] of parts) L.addInto(o, a, Math.round(at * SR), g); return o; };
const SFX = {
  ui_move: () => mix(0.4, [[celesta(mtof(84), 0.2, 0.5), 0, 0.8]]),
  ui_select: () => mix(0.8, [[celesta(mtof(79), 0.2, 0.6), 0, 0.8], [celesta(mtof(86), 0.3, 0.6), 0.09, 0.8]]),
  ui_back: () => mix(0.7, [[celesta(mtof(84), 0.2, 0.5), 0, 0.7], [celesta(mtof(77), 0.3, 0.5), 0.09, 0.7]]),
  star: () => mix(1.6, [72, 76, 79, 84, 88].map((m, i) => [glock(mtof(m + 12), 0.4, 0.5), i * 0.07, 0.7])),
  together: () => mix(1.8, [[0, 0], [4, 0.04], [7, 0.08], [12, 0.12], [16, 0.16]].map(([m, t]) => [handbell(mtof(84 + m), 0.8, 0.5), t, 0.35])),
  door: () => mix(2.6, [[yay(520), 0.25, 0.9], [yay(610, 0.75), 0.3, 0.8], [yay(455, 0.65), 0.33, 0.8], [yay(700, 0.6), 0.38, 0.6],
    ...[60, 64, 67, 72, 76].map((m, i) => [glock(mtof(m + 12), 0.6, 0.45), i * 0.06, 0.6])]),
  results: () => mix(3.2, [[yay(540, 0.9), 0.1, 0.9], [yay(640, 0.85), 0.16, 0.8], [yay(470, 0.8), 0.2, 0.8], [yay(760, 0.7), 0.28, 0.6],
    ...[72, 76, 79, 84, 88, 91, 96].map((m, i) => [glock(mtof(m), 0.5, 0.45), i * 0.08, 0.6])]),
};
if (!chartsOnly)
  for (const [name, fn] of Object.entries(SFX)) {
    const a = fn();
    const [rl, rr] = L.reverb(a.map((x) => x * 0.4), { room: 0.7, damp: 0.5 });
    const st = [a.map((x, i) => x + rl[i]), a.map((x, i) => x + rr[i])];
    L.norm(st[0], 0.7), L.norm(st[1], 0.7);
    L.writeOgg(join(OUT, name + '.ogg'), st, TMP, 4);
    console.log('wrote', name);
  }
