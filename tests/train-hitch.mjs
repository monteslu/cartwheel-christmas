// Tinsel Tracks builds nothing on the GPU after its loading screen, and no frame of play is late: the release cart,
// loaded unseeded as a player's host loads it (a fresh copy, so no earlier run's save), played with a pad from the
// title (Start, the join, the map) through rounds on the first three stops (a player who walks to the gold tile and
// lays the piece shown), each new stop built under its own loading screen.
//   builds   train.builds_late: the shader modules, render and compute pipelines (WebGPU) and programs (GL) the cart
//            asked its host for with no loading screen up (games/train/src/builds.c counts them where the call is
//            made). Must be 0. With --presets the graphics preset is switched through every one and back in play.
//   hitches  a span of 600 frames of play timed (frame({op:'timing'})): no frame over --max-hitch ms (default 33.4; GL
//            the wall time, WebGPU the CPU time plus the GPU time). --timing off skips it (a shared GPU).
//
//   node tests/train-hitch.mjs [--gpu gl|webgpu|gl,webgpu] [--presets] [--timing off] [--max-hitch 33.4]
//   node tests/train-hitch.mjs --control
//       the control: the warm-up's last step left out (TRAIN_WARM_SKIP=1), the presets switched: it must build in play.
import { copyFileSync, rmSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'train-hitch', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const control = argv.includes('--control');
const gpus = opt('--gpu', control ? 'gl' : 'gl,webgpu').split(',');
const presets = argv.includes('--presets') || control, timingOn = opt('--timing', 'on') !== 'off' && !control;
const maxHitch = +opt('--max-hitch', '33.4');
const cart = resolve(opt('--cart', cartPath('train')));
const PRESETS = ['verylow', 'high', 'low', 'high', 'medium', 'high', 'ultra', 'high'];
const ROUNDS = control ? 1 : 3;
const script = (rounds, timedAlready = false) => `(() => {
  let n = 0, done = 0, lastPh = -1, presetAt = 0, pi = -1, timed = ${timedAlready}; /* (the second call, after the timed span: never stop for it again) */
  const PRESETS = ${JSON.stringify(presets ? PRESETS : [])};
  return (f) => {
    n++;
    const ph = f['train.phase'], st = f['train.state'];
    if (lastPh === 2 && ph !== 2) done++;
    lastPh = ph;
    let port = {}, commands;
    if (ph === 1) {
      const cur = f['train.cursor'], cc = f['train.cue_c'], cr = f['train.cue_r'];
      port = { north: true };
      if (cc >= 0 && n % 4 === 0) {
        if (cur[0] < cc) port.right = true; else if (cur[0] > cc) port.left = true;
        else if (cur[1] < cr) port.down = true; else if (cur[1] > cr) port.up = true;
        else port.south = true;
      }
      if (st === 1 && PRESETS.length && n - presetAt > 200 && pi < PRESETS.length - 1) { presetAt = n; commands = ['quality ' + PRESETS[++pi]]; }
    } else if (ph === 2) { if (n % 40 === 0) port = { south: true }; }
    else if (n % 12 === 6) port = n % 24 === 6 && ph === 3 ? { start: true } : { south: true };
    /* stop once in the first round's run for the timed span (the caller times it, then goes on) */
    const stopTimed = ${timingOn} && !timed && ph === 1 && st === 1 && f['train.round_ticks'] > 900;
    if (stopTimed) timed = true;
    return { ports: [port], hold: 2, commands, stop: done >= ${rounds} || stopTimed, result: { done, timedNow: stopTimed } };
  };
})()`;

let failed = 0;
for (const gpu of gpus) {
  const session = `train-hitch-${process.pid}-${gpu}`;
  const fresh = join(dirname(cart), `fresh-${process.pid}-${gpu}.wasc`);
  copyFileSync(cart, fresh);
  const problems = [];
  let timing = null, frames = 0, late = 0, log = '';
  try {
    await call('loadMedia', { platform: 'wasmcart', path: fresh, gpuPower: 'low-power', wgpu: gpu === 'webgpu', gpuTiming: gpu === 'webgpu', ...(control ? { firstCommand: 'env TRAIN_WARM_SKIP=1' } : {}) }, session);
    let up = false;
    for (let k = 0; k < 30 && !up; k++) {
      await call('frame', { op: 'step', frames: 60 }, session);
      up = await call('wasm', { op: 'read', name: 'train.phase' }, session).then(() => true, () => false);
    }
    if (!up) throw new Error('the game never started');
    const fields = ['train.phase', 'train.state', 'train.level', 'train.cursor', 'train.cue_c', 'train.cue_r', 'train.round_ticks', 'train.builds_late'];
    let pol = await call('input', { op: 'policy', script: script(ROUNDS), fields, every: 2, maxFrames: 40000 }, session, { timeoutMs: 2400000 });
    frames += pol.framesRun;
    if (pol.result && pol.result.timedNow) {
      const t = await call('frame', { op: 'timing', frames: 600, window: 600, series: true, input: [{ frame: 0, buttons: 'north', hold: 600 }], exclusive: true, drainSeconds: 10, maxSeconds: 600 }, session, { timeoutMs: 900000 });
      const s = t.series, cost = s.wallMs.map((w, i) => (gpu === 'gl' ? w : s.cpuMs[i] + (s.gpuMs ? s.gpuMs[i] || 0 : 0)));
      timing = { max: Math.max(...cost), p95: [...cost].sort((a, b) => a - b)[Math.floor(cost.length * 0.95)], over: cost.filter((c) => c > maxHitch).length };
      frames += 600;
      pol = await call('input', { op: 'policy', script: script(ROUNDS, true), fields, every: 2, maxFrames: 40000 }, session, { timeoutMs: 2400000 });
      frames += pol.framesRun;
    }
    late = pol.fields['train.builds_late'];
    log = String((await call('wasm', { op: 'read', name: 'train.builds_log' }, session).catch(() => ({}))).text || '');
    if (!(pol.result && pol.result.done >= ROUNDS)) problems.push(`only ${pol.result ? pol.result.done : 0} of ${ROUNDS} rounds played to the end`);
  } catch (e) { problems.push(e.message); } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
    rmSync(fresh, { force: true });
  }
  if (late) problems.push(`${late} built after loading: ${log.split('\n').filter((l) => / - /.test(l)).slice(0, 4).join(' | ')}`);
  if (timing && timing.over) problems.push(`${timing.over} frame(s) of play over ${maxHitch} ms (max ${timing.max.toFixed(1)})`);
  const line = `${gpu}${presets ? ' presets' : ''}: ${frames} frames, ${late} built after loading${timing ? `, play frames p95 ${timing.p95.toFixed(2)} max ${timing.max.toFixed(2)} ms` : ''}`;
  if (control) {
    const ok = late > 0;
    console.log(ok ? `ok   control (the warm-up's last step left out) builds in play as it must: ${line}` : `FAIL control: nothing built in play (${line})`);
    if (!ok) failed++;
  } else {
    console.log(`${problems.length ? 'FAIL' : 'ok  '} train hitch ${line}${problems.length ? '\n     ' + problems.join('\n     ') : ''}`);
    if (problems.length) failed++;
  }
}
process.exit(failed ? 1 : 0);
