// Lantern Choir's audio timing on romdev, GL and WebGPU: does a note sound when the game says it does? A carol is
// played by the computer carolers (carols_auto) and one part is heard alone (the cart's `solo` request); romdev records
// what the host plays (frame({op:'video'}): the picture and the game audio of the very same frames, frame N's samples at
// frame N's time; the audio is taken out of the mp4 with ffmpeg) while the game's song clock (cn.live_ms, the clock
// the notes are drawn and judged on) is read at the first recorded frame. Each onset found in the audio is set against
// the chart's notes (src/songs.gen.h, written with the audio by tools/make-music.mjs) on that clock:
//   - at least 75% of the chart's notes in the window have an onset within 45 ms (a ringing bell can hide the next);
//   - the median offset is within 25 ms (the clock neither leads nor lags what is heard).
// Parts checked: the handbells (p2, a sharp strike) and the low voice (p3, a sung "doo" with its consonant). The control is the same audio
// against the chart moved 150 ms later: it must fail, or the check could not see a clock that is off.
//
//   node tests/carols-sync.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { readFileSync, mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { call, gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'carols-sync', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = join(ROOT, 'out', 'carols-sync');
mkdirSync(OUT, { recursive: true });

// the charts: { JINGLE: [[t, len, kind, flags, midi, house], ...] per part }
function charts() {
  const src = readFileSync(join(ROOT, 'games/carols/src/songs.gen.h'), 'utf8');
  const out = {};
  for (const m of src.matchAll(/static const cn_note SONG_(\w+)_P(\d)\[\] = \{([^;]*)\};/g)) {
    out[`${m[1]}_${m[2]}`] = [...m[3].matchAll(/\{(-?\d+),(-?\d+),(\d+),(\d+),(-?\d+),(\d+)\}/g)].map((x) => x.slice(1).map(Number));
  }
  return out;
}
function wav(path) {
  const b = readFileSync(path);
  let p = 12, rate = 0, ch = 0, bits = 0, data = null;
  while (p < b.length) {
    const id = b.toString('ascii', p, p + 4), n = b.readUInt32LE(p + 4);
    if (id === 'fmt ') ch = b.readUInt16LE(p + 10), rate = b.readUInt32LE(p + 12), bits = b.readUInt16LE(p + 22);
    if (id === 'data') data = b.subarray(p + 8, p + 8 + n);
    p += 8 + n + (n & 1);
  }
  if (!data || bits !== 16) throw new Error(`${path}: ${bits}-bit WAV, expected 16`);
  const frames = data.length / 2 / ch, mono = new Float32Array(frames);
  for (let i = 0; i < frames; i++) { let s = 0; for (let c = 0; c < ch; c++) s += data.readInt16LE((i * ch + c) * 2); mono[i] = s / ch / 32768; }
  return { rate, mono };
}
// onsets: rises of the 5 ms energy envelope (log), peaks of its rise at least 90 ms apart
function onsets({ rate, mono }) {
  const hop = Math.round(rate * 0.005), n = Math.floor(mono.length / hop), env = new Float32Array(n);
  for (let k = 0; k < n; k++) { let s = 0; for (let i = 0; i < hop; i++) s += mono[k * hop + i] ** 2; env[k] = Math.log10(1e-7 + s / hop); }
  const rise = new Float32Array(n);
  for (let k = 3; k < n; k++) rise[k] = Math.max(0, env[k] - Math.min(env[k - 3], env[k - 2], env[k - 1]));
  const sorted = [...rise].filter((x) => x > 0).sort((a, b) => a - b), thr = Math.max(0.35, sorted[Math.floor(sorted.length * 0.9)] * 0.5 || 0);
  const out = [];
  for (let k = 1; k < n - 1; k++) {
    if (rise[k] < thr || rise[k] < rise[k - 1] || rise[k] < rise[k + 1]) continue;
    const t = (k - 2) * hop / rate * 1000; /* the rise began about two hops back */
    if (out.length && t - out[out.length - 1] < 90) continue;
    out.push(t);
  }
  return out;
}
function score(notes, ons, t0, t1, shift) {
  const want = notes.filter((n) => n[0] + shift > t0 + 200 && n[0] + shift < t1 - 200);
  const offs = [];
  let hit = 0;
  for (const n of want) {
    let best = 1e9;
    for (const o of ons) if (Math.abs(o - (n[0] + shift)) < Math.abs(best)) best = o - (n[0] + shift);
    if (Math.abs(best) <= 45) hit++, offs.push(best);
  }
  offs.sort((a, b) => a - b);
  const median = offs.length ? offs[offs.length >> 1] : 1e9;
  return { notes: want.length, hit, share: want.length ? hit / want.length : 0, median, ok: want.length >= 12 && hit / want.length >= 0.75 && Math.abs(median) <= 25 };
}

const C = charts();
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  for (const part of [2, 3]) {
    const h = await openCart('carols_auto', { gpu, seed: null, tag: `sync-${gpu}-${part}`, load: { firstCommand: 'env CAROLS_SONG=0 CAROLS_CPU=2' } });
    try {
      await h.step(420); /* the loading screen, the count-in, into the first house */
      await h.command(`solo p${part}`);
      const ms0 = (await h.read('cn.live_ms')) + 1000 / 60; /* the recording starts with the next frame */
      const mp4 = join(OUT, `${gpu}-p${part}.mp4`), path = join(OUT, `${gpu}-p${part}.wav`);
      await call('frame', { op: 'video', frames: 900, path: mp4, video: { crf: 40, preset: 'ultrafast' } }, h.session, { timeoutMs: 900000 });
      const x = spawnSync('ffmpeg', ['-loglevel', 'error', '-y', '-i', mp4, '-ac', '1', '-c:a', 'pcm_s16le', path]);
      if (x.status !== 0) throw new Error(`ffmpeg: ${x.stderr}`);
      rmSync(mp4, { force: true });
      const ons = onsets(wav(path));
      const t1 = ms0 + 900 * 1000 / 60;
      const notes = C[`JINGLE_${part}`];
      const a = score(notes, ons.map((o) => o + ms0), ms0, t1, 0), c = score(notes, ons.map((o) => o + ms0), ms0, t1, 150);
      console.log(`${a.ok ? 'ok  ' : 'FAIL'} carols sync ${gpu} part ${part}: ${a.hit}/${a.notes} notes heard within 45 ms, median ${a.median.toFixed(1)} ms (${ons.length} onsets from ${ms0} ms); control (chart 150 ms late): ${(c.share * 100).toFixed(0)}% median ${c.median > 1e8 ? 'none' : c.median.toFixed(1)}${c.ok ? ' CONTROL DID NOT FAIL' : ' (fails, as it must)'}`);
      if (!a.ok || c.ok) failed++;
      rmSync(path, { force: true });
    } finally { await h.close(); }
  }
}
process.exit(failed ? 1 : 0);
