// Sled Dash builds nothing on the GPU after its loading screen, and no frame of play is late: the release cart, loaded
// unseeded as a player's host loads it, played with pads from the title (Start, the join with one or four people, the
// hill picked, ready at the line, a race to its podium with a trick pressed in the air), every frame timed through
// romdev (frame({op:'timing'}), a span of frames a call with the frame's builds read after each frame).
//
// Checked for each run (a backend, a count of people, a hill):
//   builds   sled.builds_late: the shader modules, render and compute pipelines (WebGPU) and programs (GL) the cart
//            asked its host for with no loading screen up (games/sledrace/src/builds.c counts them where the call is
//            made). Must be 0. With --presets the graphics preset is also switched through every one and back during
//            the race.
//   steady   (--steady) the race's 95th percentile frame with one view: at most 12 ms (--p95-1), for a Navi 33 class
//            GPU on High with the machine to itself.
//   hitches  frames of play (no loading screen up) that cost over --max-hitch ms (default 33.4: two frames of a 60 Hz
//            display; GL: the frame's wall time, WebGPU: its CPU time plus the GPU time of its passes), and how many
//            were over twice the run's median. Must be none over the limit.
// --timing off skips the hitch verdict (a shared or loaded GPU: the builds are still exact).
//
//   node tests/sledrace-hitch.mjs [--gpu gl|webgpu|gl,webgpu] [--players 1,4] [--hills 0,1,2] [--presets]
//                                 [--timing off] [--max-hitch 33.4] [--cart <path>] [--json <file>]
//   node tests/sledrace-hitch.mjs --control
//       the control: the same play with the warm-up's last step left out (SLED_WARM_SKIP=1: the graphics settings, the
//       view counts and the shadow casters are not drawn under the loading screen), a race on Lantern Ridge with
//       the preset switched, which must build after loading and fail.
//   --plain: a cart from before the build counters (frame times only).
import { copyFileSync, mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sledrace-hitch', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const control = argv.includes('--control');
const gpus = opt('--gpu', control ? 'gl' : 'gl,webgpu').split(',');
const playersList = opt('--players', control ? '1' : '1,4').split(',').map(Number);
const hills = opt('--hills', control ? '2' : '0,1,2').split(',').map(Number);
const presets = argv.includes('--presets') || control, timingOn = opt('--timing', 'on') !== 'off' && !control;
// --lock: `quality lock` once the game is up: High on every cart, Auto off (two carts' steady frames compared like for like:
// Auto times the GPU itself while it runs, and may sit on another rung)
const lock = argv.includes('--lock');
const maxHitch = +opt('--max-hitch', '33.4');
// the race's 95th percentile frame with one view (CPU and GPU time added), measured on a Navi 33 (a Steam Machine) on High,
// 2026-12-08: 7.3 to 9.9 ms on WebGPU over the three hills, 6.3 to 8.0 on GL: at most 12 ms. (Four views there: 13.5 to
// 17.1 ms of CPU and GPU added, 7.3 to 8.0 of it CPU; their GPU time is tests/sledrace-frametime.mjs's to hold.)
// (--steady: for a run alone on its machine; one that shares its CPUs reads late frames that are not the cart's)
const steady = argv.includes('--steady');
const p95Max = { 1: +opt('--p95-1', '12') };
const cart = resolve(opt('--cart', cartPath('sledrace')));
const jsonOut = opt('--json', '');
const SPAN = 240;
// every preset and back, then the steps Auto takes between presets (cartwheel/quality.h's ladder): High with shadows
// Medium, Medium with ambient occlusion off, Low with effects Very Low
const PRESETS = [['quality verylow'], ['quality high'], ['quality low'], ['quality high'], ['quality medium'], ['quality high'], ['quality ultra'], ['quality high'],
  ['quality set shadows medium'], ['quality medium', 'quality set ssao off'], ['quality low', 'quality set effects verylow'], ['quality high']];
// --plain: a cart from before the build counters (v0.9.1 and older): frame times only, the loading screen told by the
// first tick (input.ticks)
const plain = argv.includes('--plain');
const FIELDS = plain ? ['input.ticks', 'sled.phase', 'sled.state', 'sled.time', 'sled.pick', 'sled.results_t', 'shell.screen', 'shell.players', 'sled.hill', 'cw.quality_rung', 'cw.quality_mode'] : ['sled.builds', 'sled.builds_late', 'sled.loading', 'sled.phase', 'sled.state', 'sled.time', 'sled.pick', 'sled.results_t', 'sled.lineup_ready',
  'shell.screen', 'shell.players', 'sled.hill', 'cw.gpu.pass_builds', 'sled.programs3d', 'sled.air_any', 'sled.events', 'cw.quality_rung', 'cw.quality_mode'];
const PHASE = ['pick', 'lineup', 'race', 'results', 'title'];
const pct = (a, p) => { const s = [...a].sort((x, y) => x - y); return s.length ? s[Math.min(s.length - 1, Math.floor(p * s.length))] : 0; };

async function run(gpu, players, hill) {
  const session = `sledrace-hitch-${process.pid}-${gpu}-${players}-${hill}`;
  // a first play: romdev keeps a cart's save by its path, and the graphics choice of an earlier run is in it, so each run
  // loads a copy of the cart under a name of its own (taken away after)
  const fresh = join(dirname(cart), `fresh-${process.pid}-${gpu}-${players}-${hill}.wasc`);
  copyFileSync(cart, fresh);
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: fresh, gpuPower: 'low-power', wgpu: gpu === 'webgpu', gpuTiming: gpu === 'webgpu',
    ...(control ? { firstCommand: 'env SLED_WARM_SKIP=1' } : {}) }, session);
  if (loaded.gpu && loaded.gpu !== gpu) throw new Error(`asked for ${gpu}, the cart runs on ${loaded.gpu}`);
  const out = { gpu, players, hill, adapter: loaded.gpuAdapter ? loaded.gpuAdapter.device : loaded.glRenderer || '', frames: [], lateBuilds: [], loading: {} };
  try {
    // the loading screen: frames until the game says it is live
    let locked = false, last = null, done = false, after = 0, pressed = false, pi = -1, presetAt = 0, total = 0, base = null;
    while (!done && total < 16000) {
      // the loading screen: short spans until the game says it is live (every frame of it timed too)
      const live = last && !last['sled.loading'], CHUNK = live ? SPAN : 20;
      if (!live && total > 6000) throw new Error('the game never came out of its loading screen');
      // the pads for this span, from where the game is
      const input = [], commands = [];
      if (lock && live && !locked) locked = true, commands.push('quality lock');
      // (the other pads stay plugged in: a host counts a pad connected while its schedule holds something, here a stick click nothing reads)
      for (let k = 1; k < players; k++) input.push({ frame: 0, buttons: `p${k + 1}.l3`, hold: CHUNK });
      const scr = live ? last['shell.screen'] : 0, ph = live ? last['sled.phase'] : 4;
      const each = (at, btn, n = players) => { for (let k = 0; k < n; k++) input.push({ frame: at + 5 * k, buttons: (k ? `p${k + 1}.` : '') + btn, hold: 3 }); };
      if (scr === 1) each(20, 'start', 1);
      else if (scr === 2) { each(20, 'south'); each(140, 'start', 1); } // every pad joins, then the first starts
      else if (pressed) { /* back at the picker: watch */ }
      else if (ph === 0) { if (last['sled.pick'] !== hill) each(20, 'right', 1); else each(20, 'south', 1); }
      else if (ph === 1) each(40, 'south');
      else if (ph === 2) {
        // the push off on GO, then a spin, a flip and a grab pressed in turn (they take in the air), the steering help steering
        for (let a = 10; a < CHUNK; a += 45) { each(a, 'west'); each(a + 15, 'north'); each(a + 30, 'east'); }
        if (presets && last['sled.state'] === 2 && total - presetAt >= CHUNK && pi < PRESETS.length - 1) { presetAt = total; commands.push(...PRESETS[++pi]); }
      } else if (ph === 3) { after += CHUNK; if (after > 2 * CHUNK) each(20, 'south', 1), pressed = true; }
      // (the podium watched, then on to the hill picker: one more span there and the run is over)
      if (pressed && ph !== 3) done = true;
      const t = await call('frame', { op: 'timing', frames: CHUNK, window: CHUNK, series: true, debugFields: FIELDS, input, commands, exclusive: timingOn, drainSeconds: timingOn ? 10 : 0, maxSeconds: 600 }, session, { timeoutMs: 900000 });
      const s = t.series;
      if (!s || !s.wallMs || s.wallMs.length !== CHUNK) throw new Error(`timing gave ${s && s.wallMs ? s.wallMs.length : 'no'} frames of ${CHUNK}${t.truncated ? ' (truncated)' : ''}`);
      for (let i = 0; i < CHUNK; i++) {
        // A frame's cost is what the cart made of it. GL: the wall time (the cart's CPU, then glFinish). WebGPU: the cart's CPU
        // time plus the GPU time of its passes: romdev's WebGPU host stalls its own event loop for 200 to 330 ms every two
        // or three seconds with any cart (its timing reply's eventLoopDelayMs; a frame of 5 ms of CPU and 10 of GPU that
        // took 250 of wall), which is the host's, counted apart as `stalls`.
        const g = s.gpuMs ? s.gpuMs[i] : null;
        const fr = { n: total + i, wall: s.wallMs[i], cpu: s.cpuMs[i], gpu: g, cost: gpu === 'gl' || g == null ? (gpu === 'gl' ? s.wallMs[i] : s.cpuMs[i]) : s.cpuMs[i] + g, cmd: i === 0 && commands.length ? commands[0] : undefined };
        for (const k of FIELDS) fr[k] = s.fields[k][i];
        if (plain) fr['sled.loading'] = fr['input.ticks'] > 0 ? 0 : 1, fr['sled.builds_late'] = 0, fr['sled.builds'] = 0, fr['sled.events'] = 0;
        out.frames.push(fr);
      }
      last = {};
      for (const k of FIELDS) last[k] = s.fields[k][CHUNK - 1];
      if (plain) last['sled.loading'] = last['input.ticks'] > 0 ? 0 : 1;
      if (!base && t.gpu) base = { clock: t.gpu.clockMhz, pinned: t.gpu.pin, noisy: t.contention && t.contention.noisy };
      if (t.contention && t.contention.noisy) out.noisy = (out.noisy || 0) + 1;
      total += CHUNK;
    }
    out.done = done, out.info = base, out.seated = last ? last['shell.players'] : 0;
    const lf = out.frames.filter((f) => f['sled.loading']);
    out.loading = { frames: lf.length, ms: Math.round(lf.reduce((a, f) => a + f.wall, 0)), builds: lf.length ? lf[lf.length - 1]['sled.builds'] : 0, worst: Math.round(Math.max(0, ...lf.map((f) => f.wall))) };
    out.log = plain ? '' : String((await call('wasm', { op: 'read', name: 'sled.builds_log' }, session).catch(() => ({}))).text || '');
    const st = await call('wasm', { op: 'read', name: 'cw.three.missing_states' }, session).catch(() => ({}));
    out.missing = String(st.text || '').replace(/\0/g, '').trim();
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
    rmSync(fresh, { force: true });
  }
  return out;
}

// what a frame was doing, for a line of the report
function where(fr) {
  const scr = fr['shell.screen'];
  if (fr['sled.loading']) return 'loading';
  if (scr === 1) return 'title';
  if (scr === 2) return 'join';
  if (scr !== 3) return `screen ${scr}`;
  const ph = PHASE[fr['sled.phase']] || '?';
  return ph === 'race' ? `race ${['line', 'count', 'go', 'done'][fr['sled.state']] || ''} ${fr['sled.time'].toFixed(1)} s` : ph;
}

function judge(o) {
  const play = o.frames.filter((f) => !f['sled.loading']);
  const race = play.filter((f) => f['shell.screen'] === 3 && f['sled.phase'] === 2 && f['sled.state'] === 2);
  const walls = play.map((f) => f.cost), med = pct(walls, 0.5);
  const stalls = play.filter((f) => f.wall > maxHitch && f.cost <= maxHitch).length;
  const late = [];
  let prev = 0;
  let prevEv = 0;
  for (const f of o.frames) {
    const ev = f['sled.events'] | 0, d = f['sled.builds_late'] - prev;
    if (d > 0) late.push({ n: f.n, builds: d, where: where(f), wall: f.wall, cpu: f.cpu, events: ev & ~prevEv, cmd: f.cmd });
    prev = f['sled.builds_late'], prevEv = ev;
  }
  // when each thing first happened (the frame, and where the run was): the screens and phases, and each race event
  const EV = { 1: 'present', 2: 'gate', 4: 'snowman', 8: 'jump', 16: 'landing', 32: 'trick', 64: 'wobble', 128: 'finish', 1024: 'go' };
  const firsts = [];
  let seen = 0, lastW = '';
  for (const f of o.frames) {
    const w = where(f).replace(/ [0-9.]+ s$/, '');
    if (w !== lastW) firsts.push({ n: f.n, what: w }), lastW = w;
    if (f['sled.state'] === 1) seen = 0;
    const ev = f['sled.events'] | 0;
    for (const b of Object.keys(EV)) if ((ev & b) && !(seen & b)) firsts.push({ n: f.n, what: `first ${EV[b]}` });
    seen |= ev;
  }
  const over = play.filter((f) => f.cost > maxHitch).map((f) => ({ n: f.n, wall: f.cost, cpu: f.cpu, gpu: f.gpu, where: where(f), cmd: f.cmd }));
  const over2 = play.filter((f) => f.cost > 2 * med).length;
  const rw = race.map((f) => f.cost), rc = race.map((f) => f.cpu), rg = race.map((f) => f.gpu).filter((x) => x != null);
  const mean = (a) => (a.length ? a.reduce((x, y) => x + y, 0) / a.length : 0);
  const rungs = race.map((f) => f['cw.quality_rung']), auto = race.some((f) => f['cw.quality_mode'] === 2);
  return { rung: [Math.min(...rungs), Math.max(...rungs)], auto, frames: o.frames.length, play: play.length, race: race.length, median: med, p95: pct(walls, 0.95), p99: pct(walls, 0.99), max: Math.max(0, ...walls),
    raceWall: { mean: mean(rw), p50: pct(rw, 0.5), p95: pct(rw, 0.95), p99: pct(rw, 0.99), max: Math.max(0, ...rw) }, raceCpu: { mean: mean(rc), p95: pct(rc, 0.95) },
    raceGpu: { mean: mean(rg), p95: pct(rg, 0.95) }, firsts, stalls, late, lateTotal: late.reduce((a, l) => a + l.builds, 0), over, over2 };
}

let failed = 0;
const all = [];
for (const gpu of gpus) for (const players of playersList) for (const hill of hills) {
  const name = `${gpu} ${players} ${players === 1 ? 'person' : 'people'} hill ${hill}${presets ? ' presets' : ''}`;
  let o;
  try { o = await run(gpu, players, hill); } catch (e) { failed++; console.log(`FAIL sledrace hitch ${name}: ${e.message}`); continue; }
  const j = judge(o);
  all.push({ name, gpu, players, hill, presets, adapter: o.adapter, loading: o.loading, info: o.info, noisy: o.noisy || 0, ...j, log: o.log, series: jsonOut && argv.includes('--series') ? o.frames.map((f) => [f.wall, f.cpu, f.gpu]) : undefined });
  const problems = [];
  if (o.seated !== players) problems.push(`${o.seated} of ${players} people were seated`);
  if (!o.done) problems.push(`the race never reached its podium in ${o.frames.length} frames`);
  if (o.missing) problems.push(`states with no program: ${o.missing.split('\n').join(', ')}`);
  if (j.lateTotal) problems.push(`${j.lateTotal} built after loading: ${j.late.slice(0, 6).map((l) => `${l.builds} at frame ${l.n} (${l.where}${l.cmd ? ', ' + l.cmd : ''}, ${l.wall ? l.wall.toFixed(1) + ' ms' : ''})`).join('; ')}`);
  if (timingOn && j.over.length) problems.push(`${j.over.length} frame(s) over ${maxHitch} ms: ${j.over.slice(0, 6).map((h) => `${h.wall.toFixed(1)} ms (cpu ${h.cpu.toFixed(1)}) at frame ${h.n} (${h.where}${h.cmd ? ', ' + h.cmd : ''})`).join('; ')}`);
  if (timingOn && steady && p95Max[players] && j.raceWall.p95 > p95Max[players]) problems.push(`the race's 95th percentile frame is ${j.raceWall.p95.toFixed(2)} ms, over ${p95Max[players]} ms for ${players} view(s)`);
  const line = `${name} on ${o.adapter}: loading ${o.loading.frames} frames ${(o.loading.ms / 1000).toFixed(1)} s ${o.loading.builds} builds; ${j.play} frames of play, frame median ${j.median.toFixed(2)} p95 ${j.p95.toFixed(2)} p99 ${j.p99.toFixed(2)} max ${j.max.toFixed(1)} ms; race frame mean ${j.raceWall.mean.toFixed(2)} p95 ${j.raceWall.p95.toFixed(2)}, cpu ${j.raceCpu.mean.toFixed(2)}, gpu ${j.raceGpu.mean.toFixed(2)} p95 ${j.raceGpu.p95.toFixed(2)}; ${j.over2} over twice the median, ${j.over.length} over ${maxHitch} ms; graphics ${j.auto ? 'Auto' : 'fixed'} rung ${j.rung[0]}${j.rung[1] !== j.rung[0] ? ' to ' + j.rung[1] : ''}; ${j.lateTotal} built after loading${j.stalls ? `; ${j.stalls} stall(s) of the host` : ''}${o.noisy ? `; NOISY in ${o.noisy} span(s)` : ''}`;
  if (control) console.log(problems.some((p) => /built after loading/.test(p)) ? `ok   control (a warm-up step left out) fails as it must: ${problems.join('; ')}` : `FAIL control: nothing was built after loading with a warm-up step left out (${line})`);
  else console.log(`${problems.length ? 'FAIL' : 'ok  '} sledrace hitch ${line}${problems.length ? '\n     ' + problems.join('\n     ') : ''}`);
  if (control ? !problems.some((p) => /built after loading/.test(p)) : problems.length) failed++;
}
if (jsonOut) { mkdirSync(dirname(resolve(jsonOut)), { recursive: true }); writeFileSync(resolve(jsonOut), JSON.stringify(all)); }
process.exit(failed ? 1 : 0);
