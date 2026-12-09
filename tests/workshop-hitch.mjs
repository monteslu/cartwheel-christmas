// Elf Toyworks builds nothing on the GPU after its loading screen, and no frame of a night is late: the release cart,
// loaded unseeded as a player's host loads it (a fresh copy: no save from an earlier run), played with a pad from the
// title (Start, the join, ready on the card, a night with the graphics preset switched through every one and the
// steps Auto takes between them, the results, the next night's card), then a span of a night timed frame by frame
// through romdev (frame({op:'timing'})).
//
//   builds   ws.builds_late: the shader modules, render and compute pipelines (WebGPU) and programs (GL) the cart asked
//            its host for with no loading screen up (src/builds.c counts them where the call is made). Must be 0.
//   hitches  frames of the timed span over --max-hitch ms (default 33.4; GL: wall time, WebGPU: CPU plus the GPU time
//            of its passes). Must be none. --timing off skips this verdict (a shared GPU).
//
//   node tests/workshop-hitch.mjs [--gpu gl|webgpu|gl,webgpu] [--timing off] [--max-hitch 33.4]
//   node tests/workshop-hitch.mjs --control
//       the same play with the warm-up's last step left out (WS_WARM_SKIP=1): it must build in play and fail.
import { copyFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'workshop-hitch', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const control = argv.includes('--control');
const gpus = opt('--gpu', control ? 'gl' : 'gl,webgpu').split(',');
const timingOn = opt('--timing', 'on') !== 'off' && !control;
const maxHitch = +opt('--max-hitch', '33.4');
const PRESETS = ['quality verylow', 'quality high', 'quality low', 'quality high', 'quality medium', 'quality high', 'quality ultra', 'quality high',
  'quality set shadows medium', 'quality medium', 'quality set ssao off', 'quality low', 'quality set effects verylow', 'quality high'];
const script = `(() => {
  let n = 0, nights = 0, lastMode = -1, presetAt = 0, pi = -1, seen = new Set();
  const PRESETS = ${JSON.stringify(PRESETS)};
  return (f, h, t) => {
    n++;
    const st = f['game.state'], mode = Math.floor(st / 10), scr = f['shell.screen'];
    if (lastMode === 3 && mode !== 3) nights++;
    lastMode = mode;
    let port = {}, commands;
    if (scr === 3 && mode === 2) {
      seen.add('night');
      port = n % 60 < 30 ? { left: true } : { up: true, west: n % 4 < 2 };
      if (n - presetAt > 120 && pi < PRESETS.length - 1) { presetAt = n; commands = [PRESETS[++pi]]; seen.add(PRESETS[pi]); }
    } else if (scr === 3 && mode === 3) { seen.add('results'); if (n % 12 === 0) port = { south: true }; }
    else if (scr === 3 && mode === 1) { seen.add('ready'); if (n % 12 === 0) port = { south: true }; }
    else if (n % 12 === 6) port = n % 24 === 6 && scr !== 3 ? { start: true } : { south: true };
    const stop = nights >= 1 && mode === 1;
    return { ports: [port], hold: 2, commands, stop, result: { seen: [...seen], late: f['ws.builds_late'], builds: f['ws.builds'] } };
  };
})()`;

let failed = 0;
for (const gpu of gpus) {
  const session = `workshop-hitch-${process.pid}-${gpu}`;
  const cart = cartPath('workshop'), fresh = join(dirname(cart), `fresh-${process.pid}-${gpu}.wasc`);
  copyFileSync(cart, fresh);
  try {
    const loaded = await call('loadMedia', { platform: 'wasmcart', path: fresh, gpuPower: 'low-power', wgpu: gpu === 'webgpu', gpuTiming: gpu === 'webgpu',
      firstCommand: `env WS_SECS=50${control ? ' WS_WARM_SKIP=1' : ''}` }, session);
    if (loaded.gpu && loaded.gpu !== gpu) throw new Error(`asked for ${gpu}, the cart runs on ${loaded.gpu}`);
    let up = false;
    for (let k = 0; k < 40 && !up; k++) {
      await call('frame', { op: 'step', frames: 30 }, session);
      up = await call('wasm', { op: 'read', name: 'ws.live' }, session).then((r) => (r.value ?? r) === 1, () => false);
    }
    if (!up) throw new Error('the game never came out of its loading screen');
    const fields = ['game.state', 'shell.screen', 'ws.builds_late', 'ws.builds'];
    const r = await call('input', { op: 'policy', script, fields, every: 2, maxFrames: 12000 }, session, { timeoutMs: 2400000 });
    const res = r.result || {};
    // then a night timed: the ready card is up; ready, and time the night's frames
    let over = [], timed = 0;
    if (timingOn) {
      await call('input', { op: 'sequence', steps: [{ input: { ports: [{ south: true }] }, frames: 4 }, { input: { ports: [{}] }, frames: 240 }] }, session);
      const t = await call('frame', { op: 'timing', frames: 900, window: 300, series: true, exclusive: true, drainSeconds: 10, maxSeconds: 600 }, session, { timeoutMs: 900000 });
      const s = t.series || {};
      for (let i = 0; i < (s.wallMs || []).length; i++) {
        const cost = gpu === 'gl' ? s.wallMs[i] : s.cpuMs[i] + (s.gpuMs ? s.gpuMs[i] || 0 : 0);
        timed++;
        if (cost > maxHitch) over.push(cost.toFixed(1));
      }
    }
    const late = await call('wasm', { op: 'read', name: 'ws.builds_late' }, session);
    const lateN = late.value ?? late;
    const log = await call('wasm', { op: 'read', name: 'ws.builds_log' }, session).catch(() => ({}));
    const problems = [];
    if (!(res.seen || []).includes('results')) problems.push(`the night never reached its results (saw ${(res.seen || []).join(' ')})`);
    if (lateN) problems.push(`${lateN} built after loading: ${String(log.text || '').split('\n').filter((l) => / - /.test(l)).slice(0, 5).join(' | ')}`);
    if (over.length) problems.push(`${over.length} of ${timed} timed frames over ${maxHitch} ms: ${over.slice(0, 8).join(', ')}`);
    const line = `${gpu}: ${res.builds} builds under loading, ${lateN} after; ${timed} frames timed${over.length ? '' : `, none over ${maxHitch} ms`}; saw ${(res.seen || []).length} steps`;
    if (control) {
      const caught = lateN > 0;
      console.log(caught ? `ok   control (a warm-up step left out) fails as it must: ${line}` : `FAIL control: nothing built in play with the warm-up left out (${line})`);
      if (!caught) failed++;
    } else {
      console.log(`${problems.length ? 'FAIL' : 'ok  '} workshop hitch ${line}${problems.length ? '\n     ' + problems.join('\n     ') : ''}`);
      if (problems.length) failed++;
    }
  } catch (e) { failed++; console.log(`FAIL workshop hitch ${gpu}: ${e.message}`); }
  finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
    rmSync(fresh, { force: true });
  }
}
process.exit(failed ? 1 : 0);
