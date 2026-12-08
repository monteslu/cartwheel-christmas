// Makes snowball's sounds and music, all synthesized here (no recordings, no third-party content): the effects as
// WAV, two music loops (the yard's and the title's: original tunes written out below, on a glockenspiel, plucked
// strings, a soft bass and sleigh bells) as Ogg Vorbis through ffmpeg.
//
//   node games/snowball/tools/make-audio.mjs
// The oscillators, filters and the seeded noise follow cartwheel-examples' bomberdude tools/make-audio.mjs.
import { writeFileSync, mkdirSync, rmSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { rng } from '../../../deps/cartwheel-engine/tools/lib/rng.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const D = join(HERE, '..', 'assets', 'audio');
const TMP = join(HERE, '..', '..', '..', 'out', 'snowball-audio');
mkdirSync(D, { recursive: true });
mkdirSync(TMP, { recursive: true });
const SR = 48000;
const TAU = 2 * Math.PI;
const noise = rng(0x5b0).noise;

function wav(path, a) {
  const n = a.length;
  const b = Buffer.alloc(44 + n * 2);
  b.write('RIFF', 0); b.writeUInt32LE(36 + n * 2, 4); b.write('WAVE', 8); b.write('fmt ', 12);
  b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(SR, 24);
  b.writeUInt32LE(SR * 2, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) b.writeInt16LE(Math.round(Math.max(-1, Math.min(1, a[i])) * 32767), 44 + i * 2);
  writeFileSync(path, b);
}
const buf = (sec) => new Float32Array(Math.ceil(sec * SR));
const norm = (a, peak = 0.9) => { let m = 0; for (const v of a) m = Math.max(m, Math.abs(v)); for (let i = 0; i < a.length; i++) a[i] *= peak / (m || 1); return a; };
const lowpass = (a, hz) => { const k = 1 - Math.exp(-TAU * hz / SR); let y = 0; for (let i = 0; i < a.length; i++) { y += k * (a[i] - y); a[i] = y; } return a; };
const highpass = (a, hz) => { const k = 1 - Math.exp(-TAU * hz / SR); let y = 0; for (let i = 0; i < a.length; i++) { y += k * (a[i] - y); a[i] -= y; } return a; };
function finish(a, peak = 0.7) {
  highpass(a, 25);
  const att = Math.floor(0.002 * SR), rel = Math.min(Math.floor(0.015 * SR), a.length >> 1);
  for (let i = 0; i < att && i < a.length; i++) a[i] *= i / att;
  for (let i = 0; i < rel; i++) a[a.length - 1 - i] *= i / rel;
  return norm(a, peak);
}
const lpSweep = (a, f0, f1) => {
  let y = 0;
  for (let i = 0; i < a.length; i++) {
    const hz = f0 * Math.pow(f1 / f0, i / a.length), k = 1 - Math.exp(-TAU * hz / SR);
    y += k * (a[i] - y);
    a[i] = y;
  }
  return a;
};
const env = (t, a, d) => (t < a ? t / a : Math.exp(-(t - a) * d));
function sfx(name, sec, fn, post, peak) {
  const a = buf(sec);
  for (let i = 0; i < a.length; i++) a[i] = fn(i / SR, i);
  wav(join(D, name + '.wav'), finish(post ? post(a) : a, peak));
}
const bell = (f, t) => Math.sin(TAU * f * t + 1.2 * Math.sin(TAU * f * 3.01 * t) * Math.exp(-t * 6)) * Math.exp(-t * 3.5);
const glock = (f, t) => (Math.sin(TAU * f * t) + 0.35 * Math.sin(TAU * f * 2.76 * t) * Math.exp(-t * 9) + 0.2 * Math.sin(TAU * f * 5.4 * t) * Math.exp(-t * 20)) * Math.exp(-t * 3.2);
/* sleigh bells: a cluster of short inharmonic jingles */
function jingle(t, seedShift = 0) {
  let v = 0;
  const parts = [3150, 4320, 5070, 6230, 7400];
  for (let k = 0; k < parts.length; k++) {
    const dt = t - k * 0.004 - seedShift * 0.001;
    if (dt > 0) v += Math.sin(TAU * parts[k] * dt + k) * Math.exp(-dt * (38 + k * 4));
  }
  return v * 0.4 + noise() * Math.exp(-t * 60) * 0.25;
}

// ── effects ──
// throw: a quick airy whoosh that rises then falls
sfx('throw', 0.28, (t) => noise() * Math.sin(Math.PI * Math.min(1, t / 0.28)) ** 2, (a) => lpSweep(highpass(a, 500), 1800, 5000), 0.5);
// splat: a soft crunchy thump of snow
for (const [name, len, lo] of [['splat', 0.32, 140], ['splat_big', 0.5, 95]]) {
  sfx(name, len, (t) => noise() * env(t, 0.002, 14) * (0.7 + 0.3 * Math.sin(TAU * 31 * t)) + Math.sin(TAU * lo * t * (1 - t)) * env(t, 0.002, 18) * 0.6,
    (a) => lpSweep(a, 3800, 500), 0.75);
}
// hit: the splat on a snowman with a little "boink" so a child hears it landed
sfx('hit', 0.45, (t) => noise() * env(t, 0.002, 16) * 0.6 + Math.sin(TAU * (700 - 500 * t) * t) * env(t, 0.003, 9) * 0.5, (a) => lpSweep(a, 5000, 900), 0.75);
// flop: a big soft poof and a low tumbling bump-bump
sfx('flop', 0.9, (t) => {
  let v = noise() * env(t, 0.004, 5) * 0.7;
  for (const [ft, f] of [[0.0, 110], [0.18, 90], [0.32, 75]]) if (t > ft) v += Math.sin(TAU * f * (t - ft)) * env(t - ft, 0.003, 14) * 0.7;
  return v;
}, (a) => lpSweep(a, 2400, 400), 0.8);
// rebuild: a swirl of rising bells
sfx('rebuild', 1.0, (t) => {
  const notes = [784, 988, 1175, 1568, 1976];
  let v = noise() * env(t, 0.2, 3) * 0.12;
  notes.forEach((f, k) => { const tt = t - k * 0.08; if (tt > 0) v += glock(f, tt) * 0.4; });
  return v;
}, (a) => lowpass(a, 9000), 0.6);
// star: a bright twinkle
sfx('star', 0.7, (t) => {
  let v = 0;
  [[0, 1568], [0.07, 2093], [0.14, 2637]].forEach(([ft, f]) => { const tt = t - ft; if (tt > 0) v += glock(f, tt) * 0.5; });
  return v;
}, null, 0.55);
// star landing: a soft high chime
sfx('star_land', 0.6, (t) => glock(2349, t) * 0.4 + glock(3136, t) * 0.2, null, 0.35);
// gift: a ribbon tug, a jingle of bells and a cheerful two-note pop
sfx('gift', 0.9, (t) => {
  let v = 0;
  for (let k = 0; k < 6; k++) { const tt = t - k * 0.05; if (tt > 0) v += jingle(tt, k) * 0.6; }
  for (const [ft, f] of [[0.18, 1047], [0.3, 1568]]) if (t > ft) v += glock(f, t - ft) * 0.5;
  return v;
}, null, 0.6);
sfx('gift_pop', 0.35, (t) => Math.sin(TAU * (300 + 900 * t) * t) * env(t, 0.003, 12) * 0.6 + noise() * env(t, 0.002, 40) * 0.3, (a) => lowpass(a, 4000), 0.5);
// slide: a long swish over snow
sfx('slide', 0.45, (t) => noise() * env(t, 0.02, 5), (a) => lpSweep(highpass(a, 300), 2600, 1200), 0.45);
// steps: three soft crunches
for (let k = 0; k < 3; k++) {
  sfx('step' + k, 0.12, (t) => noise() * env(t, 0.002, 40) * (1 + 0.5 * Math.sin(TAU * (60 + k * 13) * t)), (a) => lpSweep(highpass(a, 400 + k * 150), 3000, 900), 0.3);
}
// shield: ice clinks
sfx('shield', 0.8, (t) => {
  let v = 0;
  [[0, 2794, 1], [0.05, 3520, 0.7], [0.11, 4186, 0.5]].forEach(([ft, f, g]) => { const tt = t - ft; if (tt > 0) v += bell(f, tt) * g; });
  return v * 0.5;
}, null, 0.5);
// crown: a tiny royal fanfare
function fanfare(name, notes, step, tail = 1.6) {
  sfx(name, notes.length * step + 0.9, (t) => {
    let v = 0;
    notes.forEach((f, k) => {
      const tt = t - k * step;
      if (tt < 0) return;
      const last = k === notes.length - 1;
      v += (Math.sin(TAU * f * tt) + 0.45 * Math.sin(TAU * f * 2 * tt) + 0.2 * Math.sin(TAU * f * 3 * tt)) * env(tt, 0.012, last ? tail : 7) * 0.35;
      v += glock(f * 2, tt) * 0.15;
    });
    return v;
  }, (a) => lowpass(a, 6000), 0.6);
}
fanfare('crown', [784, 988, 1175], 0.09);
fanfare('win', [523, 659, 784, 1047, 784, 1047, 1319], 0.14, 1.2);
// storm: a gust of wind that swells and fades
sfx('storm', 2.6, (t) => noise() * Math.sin(Math.PI * t / 2.6) ** 2 * (0.7 + 0.3 * Math.sin(TAU * 0.9 * t)), (a) => { lowpass(lowpass(a, 900), 1400); return highpass(a, 120); }, 0.5);
// countdown: soft blips; go: a bright jingle and chord; time: a cheerful whistle down
sfx('tick', 0.25, (t) => glock(1047, t) * 0.6, null, 0.45);
sfx('go', 0.9, (t) => {
  let v = jingle(t) * 0.7;
  for (const f of [523, 659, 784, 1047]) v += glock(f, t) * 0.25;
  return v;
}, null, 0.65);
sfx('time', 0.8, (t) => Math.sin(TAU * (1800 - 900 * t) * t + 0.4 * Math.sin(TAU * 30 * t)) * env(t, 0.01, 2.5) * 0.6, (a) => lowpass(a, 5000), 0.5);
// menus
sfx('move', 0.1, (t) => glock(1319, t) * 0.5, null, 0.35);
sfx('select', 0.35, (t) => glock(1047, t) * 0.4 + glock(1568, Math.max(0, t - 0.05)) * (t > 0.05 ? 0.4 : 0), null, 0.5);
sfx('back', 0.3, (t) => glock(988, t) * 0.4 + (t > 0.06 ? glock(784, t - 0.06) * 0.4 : 0), null, 0.45);

// ── music: written-out tunes ──
const midi = (n) => 440 * Math.pow(2, (n - 69) / 12);
const N = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
// "E5/1" = E in octave 5 for 1 beat; "-/1" a rest
const parse = (s) => s.trim().split(/\s+/).map((w) => {
  const [n, d] = w.split('/');
  if (n === '-') return { rest: true, beats: +d };
  const m = /^([A-G])(#|b)?(\d)$/.exec(n);
  return { note: 12 * (+m[3] + 1) + N[m[1]] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0), beats: +d };
});
// chords per bar: root (midi) and quality
const CH = { C: [48, [0, 4, 7]], F: [53, [0, 4, 7]], G: [55, [0, 4, 7]], Am: [57, [0, 3, 7]], Dm: [50, [0, 3, 7]], Em: [52, [0, 3, 7]], G7: [55, [0, 4, 7, 10]], E7: [52, [0, 4, 7, 10]], D7: [50, [0, 4, 7, 10]] };

const SONGS = {
  // the yard: bouncy, 4/4, 16 bars
  play: {
    bpm: 148,
    lead: `G4/1 C5/1 E5/1 G5/1  A5/1 G5/1 E5/2  F5/1 E5/1 D5/1 C5/1  D5/3 -/1
           G4/1 C5/1 E5/1 G5/1  A5/1 C6/1 A5/1 G5/1  F5/1 E5/1 D5/1 E5/1  C5/3 -/1
           E5/1 E5/1 F5/1 G5/1  A5/2 A5/2  G5/1 F5/1 E5/1 D5/1  E5/3 -/1
           C5/1 D5/1 E5/1 C5/1  F5/1 E5/1 D5/1 C5/1  B4/1 G4/1 A4/1 B4/1  C5/3 -/1`,
    chords: 'C F G G C Am Dm C Am F C C Am Dm G C',
  },
  // the title: gentle, a waltz, 16 bars
  title: {
    bpm: 112, beatsPerBar: 3,
    lead: `E5/1 G5/1 E5/1  D5/2 C5/1  D5/1 E5/1 G5/1  A5/3
           G5/1 E5/1 C5/1  D5/2 E5/1  D5/1 C5/1 B4/1  C5/3
           E5/1 E5/1 F5/1  G5/2 E5/1  A5/1 G5/1 F5/1  E5/3
           D5/1 E5/1 F5/1  E5/2 C5/1  D5/1 B4/1 G4/1  C5/3`,
    chords: 'C G G F C G G C Am Em F C Dm C G C',
  },
};

function song(name, sg) {
  const bpb = sg.beatsPerBar || 4, beat = 60 / sg.bpm;
  const lead = parse(sg.lead), chords = sg.chords.split(/\s+/);
  const bars = chords.length, len = bars * bpb * beat;
  const a = buf(len), bass = buf(len), drums = buf(len);
  const place = (target, start, dur, fn) => {
    const s0 = Math.floor(start * SR), n = Math.floor(dur * SR);
    const fade = Math.min(Math.floor(0.006 * SR), n >> 1);
    for (let i = 0; i < n; i++) { const j = (s0 + i) % target.length; target[j] += fn(i / SR) * Math.min(1, (n - i) / fade); }
  };
  // the tune on a glockenspiel doubled an octave down by a soft flute-like sine
  let t = 0;
  for (const n of lead) {
    if (!n.rest) {
      const f = midi(n.note);
      place(a, t, n.beats * beat + 0.8, (tt) => glock(f, tt) * 0.32 + Math.sin(TAU * f / 2 * tt) * env(tt, 0.03, 2.2) * 0.12 * Math.min(1, (n.beats * beat - tt) * 8 + 1));
    }
    t += n.beats * beat;
  }
  // plucked chords on the off beats, the bass on the downbeats
  chords.forEach((c, bar) => {
    const [root, q] = CH[c];
    for (let b = 0; b < bpb; b++) {
      const t0 = (bar * bpb + b) * beat;
      if (b === 0 || (bpb === 4 && b === 2)) {
        const f = midi(root - 12 + (b === 2 ? 7 : 0));
        place(bass, t0, beat * 0.95, (tt) => (Math.sin(TAU * f * tt) + 0.3 * Math.sin(TAU * 2 * f * tt)) * env(tt, 0.006, 4) * 0.5);
      } else
        for (const iv of q) {
          const f = midi(root + 12 + iv);
          place(a, t0, beat * 0.8, (tt) => Math.sin(TAU * f * tt + 1.4 * Math.sin(TAU * f * 2 * tt) * Math.exp(-tt * 10)) * env(tt, 0.004, 9) * 0.07);
        }
      // sleigh bells on every beat (a shake on the off eighths in the yard's tune), a soft kick on the downbeat
      place(drums, t0, 0.2, (tt) => jingle(tt, b) * (b === 0 ? 0.5 : 0.35));
      if (bpb === 4) place(drums, t0 + beat / 2, 0.15, (tt) => jingle(tt, b + 3) * 0.2);
      if (b === 0) place(drums, t0, 0.3, (tt) => Math.sin(TAU * 58 * (1 + 1.5 * Math.exp(-tt * 30)) * tt) * env(tt, 0.002, 14) * 0.6);
      if (bpb === 4 && b % 2 === 1) place(drums, t0, 0.2, (tt) => noise() * env(tt, 0.001, 26) * 0.18);
    }
  });
  lowpass(bass, 700);
  highpass(drums, 60);
  for (let i = 0; i < a.length; i++) a[i] = a[i] + bass[i] + drums[i] * 0.6;
  const dl = Math.floor(beat * 0.75 * SR); /* a soft echo, wrapped round the loop */
  const dry = Float32Array.from(a);
  for (let i = 0; i < a.length; i++) a[i] += dry[(i - dl + a.length) % a.length] * 0.16;
  norm(lowpass(a, 10000), 0.7);
  const tmp = join(TMP, name + '.wav');
  wav(tmp, a);
  const res = spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-i', tmp, '-c:a', 'libvorbis', '-q:a', '4', join(D, `music_${name}.ogg`)]);
  if (res.status !== 0) throw new Error('ffmpeg failed: ' + res.stderr);
  rmSync(tmp);
}
for (const [name, sg] of Object.entries(SONGS)) song(name, sg);
rmSync(TMP, { recursive: true, force: true });
console.log('wrote the effects and', Object.keys(SONGS).length, 'music loops to', D);
