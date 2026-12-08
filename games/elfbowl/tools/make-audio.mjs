#!/usr/bin/env node
// elfbowl's sounds and music, synthesized here sample by sample and encoded to Ogg Vorbis with ffmpeg. Nothing is
// downloaded or sampled. The elves' voices are formant synthesis (a pulse train through vowel resonances, pitched up
// for small voices); the bells are inharmonic partials that ring and decay; the music is an original tune written below
// note by note, rendered as one seamless loop (its echoes wrap round to its start).
//
//   node games/elfbowl/tools/make-audio.mjs        writes games/elfbowl/assets/sounds/*.ogg and assets/music/workshop.ogg
//
// The roll, gutter, crash, clatter and clack sounds are games-for-dad bowling's (CREDITS) and are not made here.
import { execFileSync } from 'node:child_process';
import { mkdirSync, writeFileSync, rmSync, mkdtempSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const SND = join(HERE, '../assets/sounds'), MUS = join(HERE, '../assets/music');
const TMP = mkdtempSync(join(HERE, '../../../out/.audio-'));
const RATE = 44100, TAU = Math.PI * 2;
let seed = 7;
const rnd = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed / 4294967296; };
const noise = () => rnd() * 2 - 1;

function encode(path, data, q = 5) {
  // normalise to -1 dBFS peak, write a WAV, encode
  let peak = 1e-9;
  for (const v of data) peak = Math.max(peak, Math.abs(v));
  const g = 0.89 / peak, n = data.length, buf = Buffer.alloc(44 + n * 2);
  buf.write('RIFF', 0); buf.writeUInt32LE(36 + n * 2, 4); buf.write('WAVEfmt ', 8); buf.writeUInt32LE(16, 16);
  buf.writeUInt16LE(1, 20); buf.writeUInt16LE(1, 22); buf.writeUInt32LE(RATE, 24); buf.writeUInt32LE(RATE * 2, 28);
  buf.writeUInt16LE(2, 32); buf.writeUInt16LE(16, 34); buf.write('data', 36); buf.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) buf.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round(data[i] * g * 32767))), 44 + i * 2);
  const wav = join(TMP, 'x.wav');
  writeFileSync(wav, buf);
  execFileSync('ffmpeg', ['-y', '-loglevel', 'error', '-i', wav, '-c:a', 'libvorbis', '-q:a', String(q), path]);
  console.log(`  ${path.split('/').slice(-2).join('/')} ${(n / RATE).toFixed(2)} s`);
}

// a two-pole resonator (a band-pass) for formants
function resonator(f, bw) {
  const r = Math.exp(-Math.PI * bw / RATE);
  let y1 = 0, y2 = 0;
  return (x, ff = f) => {
    const c = 2 * r * Math.cos((TAU * ff) / RATE);
    const y = (1 - r) * x + c * y1 - r * r * y2;
    y2 = y1; y1 = y;
    return y;
  };
}
// vowels (an elf's formants: an adult's scaled up for a small voice)
const V = { ee: [300, 2600, 3300], ih: [400, 2100, 2900], eh: [550, 1900, 2600], ae: [750, 1750, 2600], ah: [800, 1250, 2700], aw: [620, 1000, 2600], oo: [330, 900, 2400], w: [300, 650, 2300] };
const ELF = 1.3;
/** a voice: f0(t) Hz, vowel(t) -> [f1, f2, f3], amp(t); a breathy pulse train through three formants */
function voice(dur, f0, vowel, amp, breath = 0.08) {
  const n = Math.round(dur * RATE), out = new Float32Array(n);
  const R = [resonator(500, 90), resonator(1500, 120), resonator(2500, 180)];
  let ph = 0, lp = 0;
  for (let i = 0; i < n; i++) {
    const t = i / RATE, f = f0(t) * (1 + 0.012 * Math.sin(TAU * 5.5 * t));
    ph += f / RATE;
    if (ph >= 1) ph -= 1;
    const pulse = (ph < 0.4 ? Math.sin((Math.PI * ph) / 0.4) : 0) - 0.4 + breath * noise();
    lp += 0.5 * (pulse - lp);
    const fm = vowel(t).map((x) => x * ELF);
    const s = R[0](lp, fm[0]) * 1.0 + R[1](lp, fm[1]) * 0.55 + R[2](lp, fm[2]) * 0.25;
    out[i] = s * amp(t);
  }
  return out;
}
const mix = (dst, src, at = 0, g = 1) => { const o = Math.round(at * RATE); for (let i = 0; i < src.length && o + i < dst.length; i++) dst[o + i] += src[i] * g; return dst; };
const blend = (a, b, k) => a.map((x, i) => x + (b[i] - x) * k);
const env = (t, a, d, dur) => Math.min(1, t / a) * Math.min(1, Math.max(0, (dur - t) / d));
const glide = (a, b, t0, t1) => (t) => blend(a, b, Math.min(1, Math.max(0, (t - t0) / (t1 - t0))));

/** a bell: inharmonic partials, each with its own decay */
function bell(f, dur, g = 1, bright = 1) {
  const n = Math.round(dur * RATE), out = new Float32Array(n);
  const P = [[1, 1, 3], [2.0, 0.55, 4.5], [2.76, 0.35 * bright, 6], [5.4, 0.22 * bright, 9], [8.9, 0.12 * bright, 14]];
  for (let i = 0; i < n; i++) {
    const t = i / RATE;
    let v = 0;
    for (const [m, a, d] of P) v += a * Math.exp(-t * d) * Math.sin(TAU * f * m * t);
    out[i] = v * g * Math.min(1, t * 800);
  }
  return out;
}
/** sleigh bells: many tiny jingles, shaken */
function sleigh(dur, shakes, g = 1) {
  const out = new Float32Array(Math.round(dur * RATE));
  for (let s = 0; s < shakes; s++) {
    const at = (s / shakes) * dur * 0.85 + rnd() * 0.02;
    for (let k = 0; k < 7; k++) {
      const f = 2400 + rnd() * 3200, n = Math.round(0.14 * RATE), o = Math.round((at + rnd() * 0.03) * RATE);
      for (let i = 0; i < n && o + i < out.length; i++) {
        const t = i / RATE;
        out[o + i] += g * 0.18 * Math.exp(-t * 32) * (Math.sin(TAU * f * t) + 0.5 * Math.sin(TAU * f * 1.51 * t)) * (1 - s / shakes * 0.5);
      }
    }
  }
  return out;
}
const freq = (m) => 440 * Math.pow(2, (m - 69) / 12);

function main() {
  mkdirSync(SND, { recursive: true }); mkdirSync(MUS, { recursive: true });
  console.log('sounds:');
  // whee: "w" into a long "ee", the pitch rising and wobbling with delight
  {
    const d = 0.8;
    encode(join(SND, 'whee.ogg'), voice(d, (t) => 360 + 420 * Math.min(1, t / 0.45) - 60 * Math.max(0, t - 0.55), glide(V.w, V.ee, 0.02, 0.14), (t) => env(t, 0.03, 0.25, d)));
  }
  // eek: a short, high, surprised "ee" with a soft "k"
  {
    const d = 0.32, v = voice(d, (t) => 720 + 220 * Math.min(1, t / 0.08), () => V.ee, (t) => env(t, 0.01, 0.06, d - 0.04));
    for (let i = 0; i < 0.03 * RATE; i++) v[v.length - Math.round(0.035 * RATE) + i] += 0.05 * noise() * (1 - i / (0.03 * RATE));
    encode(join(SND, 'eek.ogg'), v);
  }
  // giggle: "hee hee hee hee", each a little lower
  {
    const out = new Float32Array(Math.round(0.85 * RATE));
    for (let k = 0; k < 5; k++) {
      const d = 0.11, f = 560 - k * 28;
      const v = voice(d, (t) => f + 60 * Math.sin((Math.PI * t) / d), (t) => (t < 0.02 ? V.eh : V.ee), (t) => env(t, 0.012, 0.04, d), 0.25 + (k === 0 ? 0.2 : 0));
      mix(out, v, k * 0.15);
    }
    encode(join(SND, 'giggle.ogg'), out);
  }
  // yay: a little crowd cheering, and a patter of claps
  {
    const d = 1.6, out = new Float32Array(Math.round(d * RATE));
    for (let k = 0; k < 6; k++) {
      const f = 380 + k * 55 + rnd() * 30, dd = 1.0 + rnd() * 0.4;
      mix(out, voice(dd, (t) => f * (1 + 0.25 * Math.min(1, t / 0.3)) * (1 - 0.1 * Math.max(0, t - 0.6)), glide(V.ih, V.ae, 0.03, 0.18), (t) => env(t, 0.05, 0.4, dd)), rnd() * 0.12, 0.5);
    }
    for (let c = 0; c < 26; c++) {
      const at = 0.15 + rnd() * 1.3, n = Math.round(0.03 * RATE), o = Math.round(at * RATE);
      for (let i = 0; i < n && o + i < out.length; i++) out[o + i] += 0.3 * noise() * Math.exp(-i / (0.006 * RATE));
    }
    encode(join(SND, 'yay.ogg'), out);
  }
  // aww: a kind, falling "aww" from a few elves
  {
    const d = 1.0, out = new Float32Array(Math.round(d * RATE));
    for (let k = 0; k < 4; k++) {
      const f = 430 + k * 40;
      mix(out, voice(0.9, (t) => f * (1 - 0.28 * Math.min(1, t / 0.8)), () => V.aw, (t) => env(t, 0.08, 0.35, 0.9), 0.15), k * 0.03, 0.5);
    }
    encode(join(SND, 'aww.ogg'), out);
  }
  // boing: a spring, wobbling down
  {
    const d = 0.6, n = Math.round(d * RATE), out = new Float32Array(n);
    let ph = 0;
    for (let i = 0; i < n; i++) {
      const t = i / RATE, f = 180 + 260 * Math.exp(-t * 7) + 30 * Math.sin(TAU * 14 * t) * Math.exp(-t * 4);
      ph += f / RATE;
      out[i] = (Math.sin(TAU * ph) + 0.3 * Math.sin(TAU * ph * 2)) * Math.exp(-t * 5) * Math.min(1, t * 400);
    }
    encode(join(SND, 'boing.ogg'), out);
  }
  // hop: a small, quick boing
  {
    const d = 0.22, n = Math.round(d * RATE), out = new Float32Array(n);
    let ph = 0;
    for (let i = 0; i < n; i++) {
      const t = i / RATE, f = 420 + 500 * (t / d);
      ph += f / RATE;
      out[i] = Math.sin(TAU * ph) * Math.exp(-t * 14) * Math.min(1, t * 600);
    }
    encode(join(SND, 'hop.ogg'), out);
  }
  // star: a twinkle up a major arpeggio of bells
  {
    const out = new Float32Array(Math.round(1.4 * RATE));
    [84, 88, 91, 96, 100].forEach((m, k) => mix(out, bell(freq(m), 1.1, 0.6), k * 0.07));
    encode(join(SND, 'star.ogg'), out);
  }
  // turn: a two-note chime
  {
    const out = new Float32Array(Math.round(1.3 * RATE));
    mix(out, bell(freq(79), 1.1, 0.7, 0.6), 0); mix(out, bell(freq(84), 1.1, 0.7, 0.6), 0.16);
    encode(join(SND, 'turn.ogg'), out);
  }
  // jingle: the bells on the elves' hats, shaken by the crash
  encode(join(SND, 'jingle.ogg'), sleigh(0.9, 6, 1));
  // the strike: sleigh bells and a bright fanfare of bells and a little brass-like chord climbing
  {
    const d = 2.6, out = new Float32Array(Math.round(d * RATE));
    mix(out, sleigh(2.0, 14, 0.9), 0);
    [72, 76, 79, 84].forEach((m, k) => mix(out, bell(freq(m), 1.4, 0.7), k * 0.11));
    const chord = [72, 76, 79, 84].map(freq), n = Math.round(1.4 * RATE), o = Math.round(0.46 * RATE);
    for (let i = 0; i < n; i++) {
      const t = i / RATE, e = Math.min(1, t / 0.05) * Math.exp(-t * 1.6);
      let v = 0;
      for (const f of chord) for (let h = 1; h <= 6; h++) v += Math.sin(TAU * f * h * t * (1 + 0.002 * Math.sin(TAU * 5 * t))) / (h * h * 0.7 + 0.3);
      out[o + i] += 0.07 * v * e;
    }
    encode(join(SND, 'strike.ogg'), out);
  }
  // the spare: three bells rising and a shake
  {
    const out = new Float32Array(Math.round(1.8 * RATE));
    mix(out, sleigh(1.0, 6, 0.6), 0.1);
    [76, 79, 84].forEach((m, k) => mix(out, bell(freq(m), 1.3, 0.7), k * 0.12));
    encode(join(SND, 'spare.ogg'), out);
  }

  // ── the music: "Workshop" (original), 132 bpm, 32 bars in C major, a glockenspiel tune over pizzicato bass, a soft
  // celesta pad and sleigh bells on the off-beats. The chords and the tune are written here; the loop is seamless. ──
  console.log('music:');
  const BPM = 132, BEAT = 60 / BPM, BARS = 32, LEN = BARS * 4 * BEAT, N = Math.round(LEN * RATE);
  const out = new Float32Array(N);
  const put = (src, at, g) => { const o = Math.round(at * RATE); for (let i = 0; i < src.length; i++) out[(o + i) % N] += src[i] * g; };
  // chords: one a bar (root, the rest of the triad), a sixteen-bar song played twice with a lift the second time
  const C = { C: [48, 52, 55], Am: [45, 48, 52], F: [41, 45, 48], G: [43, 47, 50], Dm: [50, 53, 57], E: [40, 44, 47], G7: [43, 47, 53], C7: [48, 52, 58] };
  const PROG = ['C', 'Am', 'F', 'G', 'C', 'Am', 'Dm', 'G7', 'F', 'C', 'Dm', 'G', 'E', 'Am', 'Dm', 'G7'];
  // the tune: [beat in bar, MIDI, beats] for each bar of the sixteen
  const TUNE = [
    [[0, 76, 1], [1, 79, 1], [2, 84, 1.5], [3.5, 83, 0.5]], [[0, 81, 1], [1, 79, 1], [2, 76, 2]],
    [[0, 77, 1], [1, 81, 1], [2, 84, 1], [3, 81, 1]], [[0, 79, 3], [3, 74, 1]],
    [[0, 76, 1], [1, 79, 1], [2, 84, 1.5], [3.5, 86, 0.5]], [[0, 88, 1], [1, 86, 1], [2, 84, 2]],
    [[0, 81, 1], [1, 84, 0.5], [1.5, 81, 0.5], [2, 77, 1], [3, 74, 1]], [[0, 79, 2], [2, 77, 1], [3, 74, 1]],
    [[0, 72, 0.5], [0.5, 74, 0.5], [1, 77, 1], [2, 81, 1], [3, 84, 1]], [[0, 84, 1], [1, 83, 0.5], [1.5, 84, 0.5], [2, 79, 2]],
    [[0, 77, 1], [1, 81, 1], [2, 86, 1], [3, 84, 1]], [[0, 83, 2], [2, 79, 1], [3, 83, 1]],
    [[0, 80, 1], [1, 83, 1], [2, 88, 1], [3, 86, 1]], [[0, 84, 1], [1, 81, 1], [2, 76, 1], [3, 81, 1]],
    [[0, 77, 1], [1, 81, 1], [2, 84, 1], [3, 86, 1]], [[0, 83, 1], [1, 79, 1], [2, 74, 1], [3, 71, 1]],
  ];
  const glock = (m, dur) => {
    const f = freq(m), n = Math.round((dur + 1.2) * RATE), s = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      s[i] = (Math.sin(TAU * f * t) + 0.35 * Math.sin(TAU * f * 3.95 * t) * Math.exp(-t * 6) + 0.18 * Math.sin(TAU * f * 2 * t)) * Math.exp(-t * 2.4) * Math.min(1, t * 900);
    }
    return s;
  };
  const pizz = (m) => {
    const f = freq(m), n = Math.round(0.5 * RATE), s = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      let v = 0;
      for (let h = 1; h <= 5; h++) v += Math.sin(TAU * f * h * t) * Math.exp(-t * (6 + h * 3)) / h;
      s[i] = v * Math.min(1, t * 500);
    }
    return s;
  };
  const pad = (ms, dur) => {
    const n = Math.round(dur * RATE), s = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / RATE, e = Math.min(1, t / 0.3) * Math.min(1, (dur - t) / 0.4);
      let v = 0;
      for (const m of ms) { const f = freq(m + 12); v += Math.sin(TAU * f * t) + 0.25 * Math.sin(TAU * f * 2 * t + 0.3) + 0.12 * Math.sin(TAU * f * 3 * t); }
      s[i] = v * e;
    }
    return s;
  };
  for (let bar = 0; bar < BARS; bar++) {
    const ch = C[PROG[bar % 16]], t0 = bar * 4 * BEAT, lift = bar >= 16 ? 1 : 0;
    put(pad(ch, 4 * BEAT), t0, 0.035);
    // the bass: root on 1, fifth on 3, walking notes on the second half
    put(pizz(ch[0] - 12), t0, 0.32); put(pizz(ch[2] - 12), t0 + 2 * BEAT, 0.26);
    if (bar % 2) put(pizz(ch[1] - 12), t0 + 3 * BEAT, 0.2);
    // chords on the off-beats (a light comp)
    for (const b of [1, 3]) for (const m of ch) put(pizz(m + 12), t0 + b * BEAT, 0.05);
    // sleigh bells on every off-beat eighth
    for (let e = 0; e < 8; e++) if (e % 2 || lift) put(sleigh(0.18, 1, 0.45), t0 + e * BEAT * 0.5, e % 2 ? 0.5 : 0.25);
    for (const [b, m, d] of TUNE[bar % 16]) {
      put(glock(m, d * BEAT), t0 + b * BEAT, 0.16);
      if (lift) put(glock(m + 12, d * BEAT), t0 + b * BEAT + 0.012, 0.05); // the second time, an octave sparkle
    }
  }
  // a short room echo, wrapped round the loop
  const echo = new Float32Array(N), dl = Math.round(0.27 * RATE);
  for (let k = 0; k < 2; k++) for (let i = 0; i < N; i++) echo[(i + dl) % N] += (k ? echo[i] : out[i]) * 0.22;
  for (let i = 0; i < N; i++) out[i] += echo[i];
  encode(join(MUS, 'workshop.ogg'), out, 4);
  rmSync(TMP, { recursive: true, force: true });
}
main();
