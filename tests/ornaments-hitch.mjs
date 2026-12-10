// Twinkle Tree builds nothing on the GPU after its loading screen: the release cart, loaded unseeded as a player's host
// loads it, played with pads from the title (Start, the join with one or four people, a night with the hook moved,
// ornaments dropped and swapped, through pops, chains and lit trees to the night's results), every frame timed through
// romdev (frame({op:'timing'}), a span of frames a call, the frame's builds read after each frame), with the graphics
// preset switched through every one and through the steps Auto takes between them during the night.
//
//   builds   orn.builds_late: the shader modules, render and compute pipelines (WebGPU) and programs (GL) the cart
//            asked its host for with no loading screen up (games/ornaments/src/builds.c counts them where the call is
//            made). Must be 0.
//   hitches  frames of play over --max-hitch ms (default 33.4) are reported; with --timing on (a GPU to itself) they fail.
//
//   node tests/ornaments-hitch.mjs [--gpu gl|webgpu|gl,webgpu] [--players 1,4] [--timing on] [--max-hitch 33.4]
//   ORN_HITCH_ENV="ORN_NO_PROBE=1" node tests/ornaments-hitch.mjs ...   the game's test switches for an experiment
//   ORN_HITCH_ENV="ORN_WARM_FACES_OFF=1" node tests/ornaments-hitch.mjs --gpu webgpu --players 4
//       a control for the elves' faces: the warm-up draws no face part alone on one elf, and the open eyes' shine is
//       built in play the first time a rung under High is reached (WebGPU); must fail
//   node tests/ornaments-hitch.mjs --control
//       the same play with the warm-up's last step left out (ORN_WARM_SKIP=1), which must build after loading and fail.
import { copyFileSync, rmSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ornaments-hitch', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const control = argv.includes('--control');
const gpus = opt('--gpu', control ? 'gl' : 'gl,webgpu').split(',');
const playersList = opt('--players', control ? '1' : '1,4').split(',').map(Number);
const timingOn = opt('--timing', 'off') === 'on' && !control;
const maxHitch = +opt('--max-hitch', '33.4');
const cart = resolve(opt('--cart', cartPath('ornaments')));
const SPAN = 240;
const PRESETS = [['quality verylow'], ['quality high'], ['quality low'], ['quality high'], ['quality medium'], ['quality high'], ['quality ultra'], ['quality high'],
  ['quality set shadows medium'], ['quality medium', 'quality set ssao off'], ['quality low', 'quality set effects verylow'], ['quality high']];
const FIELDS = ['orn.builds', 'orn.builds_late', 'orn.loading', 'orn.phase', 'orn.state', 'orn.results_t', 'shell.screen', 'shell.players', 'orn.bursts'];
const pct = (a, p) => { const s = [...a].sort((x, y) => x - y); return s.length ? s[Math.min(s.length - 1, Math.floor(p * s.length))] : 0; };

async function run(gpu, players) {
  const session = `ornaments-hitch-${process.pid}-${gpu}-${players}`;
  const fresh = join(dirname(cart), `fresh-${process.pid}-${gpu}-${players}.wasc`); /* a first play: no save from an earlier run */
  copyFileSync(cart, fresh);
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: fresh, gpuPower: 'low-power', wgpu: gpu === 'webgpu', gpuTiming: gpu === 'webgpu',
    ...(control ? { firstCommand: 'env ORN_WARM_SKIP=1' } : process.env.ORN_HITCH_ENV ? { firstCommand: 'env ' + process.env.ORN_HITCH_ENV } : {}) }, session);
  if (loaded.gpu && loaded.gpu !== gpu) throw new Error(`asked for ${gpu}, the cart runs on ${loaded.gpu}`);
  const out = { frames: [], adapter: loaded.gpuAdapter ? loaded.gpuAdapter.device : loaded.glRenderer || '' };
  try {
    let last = null, total = 0, pi = -1, done = false, seenResults = false;
    while (!done && total < 20000) {
      const live = last && !last['orn.loading'], CHUNK = live ? SPAN : 20;
      if (!live && total > 6000) throw new Error('the game never came out of its loading screen');
      const input = [], commands = [];
      for (let k = 1; k < players; k++) input.push({ frame: 0, buttons: `p${k + 1}.l3`, hold: CHUNK });
      const scr = live ? last['shell.screen'] : 0, ph = live ? last['orn.phase'] : 0;
      const each = (at, btn, n = players) => { for (let k = 0; k < n; k++) input.push({ frame: at + 5 * k, buttons: (k ? `p${k + 1}.` : '') + btn, hold: 3 }); };
      if (scr === 1) each(20, 'start', 1);
      else if (scr === 2) { each(20, 'south'); each(140, 'start', 1); }
      else if (ph === 1) {
        for (let a = 10; a < CHUNK - 20; a += 30) { each(a, (a / 30) % 3 === 1 ? 'left' : 'right'); each(a + 12, (a / 30) % 5 === 3 ? 'west' : 'south'); }
        if (last['orn.state'] === 1 && pi < PRESETS.length - 1) commands.push(...PRESETS[++pi]);
      } else if (ph === 2) { seenResults = true; if (last['orn.results_t'] > 120) each(20, 'south', 1); }
      if (seenResults && ph !== 2 && pi >= PRESETS.length - 1) done = true;
      const t = await call('frame', { op: 'timing', frames: CHUNK, window: CHUNK, series: true, debugFields: FIELDS, input, commands, exclusive: timingOn, drainSeconds: timingOn ? 10 : 0, maxSeconds: 600 }, session, { timeoutMs: 900000 });
      const s = t.series;
      if (!s || !s.wallMs || s.wallMs.length !== CHUNK) throw new Error(`timing gave ${s && s.wallMs ? s.wallMs.length : 'no'} frames of ${CHUNK}`);
      for (let i = 0; i < CHUNK; i++) {
        const g = s.gpuMs ? s.gpuMs[i] : null;
        const fr = { n: total + i, wall: s.wallMs[i], cpu: s.cpuMs[i], cost: gpu === 'gl' || g == null ? (gpu === 'gl' ? s.wallMs[i] : s.cpuMs[i]) : s.cpuMs[i] + g, cmd: i === 0 && commands.length ? commands.join(' + ') : undefined };
        for (const k of FIELDS) fr[k] = s.fields[k][i];
        out.frames.push(fr);
      }
      last = {};
      for (const k of FIELDS) last[k] = s.fields[k][CHUNK - 1];
      total += CHUNK;
    }
    out.done = done, out.seated = last ? last['shell.players'] : 0, out.presets = pi + 1;
    out.log = String((await call('wasm', { op: 'read', name: 'orn.builds_log' }, session).catch(() => ({}))).text || '');
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
    rmSync(fresh, { force: true });
  }
  return out;
}

let failed = 0;
for (const gpu of gpus) for (const players of playersList) {
  const name = `${gpu} ${players} ${players === 1 ? 'person' : 'people'}`;
  let o;
  try { o = await run(gpu, players); } catch (e) { failed++; console.log(`FAIL ornaments hitch ${name}: ${e.message}`); continue; }
  const play = o.frames.filter((f) => !f['orn.loading']);
  const late = [];
  let prev = 0;
  for (const f of o.frames) { const d = f['orn.builds_late'] - prev; if (d > 0) late.push(`${d} at frame ${f.n}${f.cmd ? ' (' + f.cmd + ')' : ''}`); prev = f['orn.builds_late']; }
  const lateTotal = prev;
  const costs = play.map((f) => f.cost), over = play.filter((f) => f.cost > maxHitch);
  const problems = [];
  if (o.seated !== players) problems.push(`${o.seated} of ${players} people were seated`);
  if (!o.done) problems.push(`the night never reached its results with every preset in ${o.frames.length} frames`);
  if (lateTotal) problems.push(`${lateTotal} built after loading: ${late.slice(0, 6).join('; ')}\n       ${o.log.split('\n').filter((l) => / - /.test(l)).slice(0, 6).join('\n       ')}`);
  if (timingOn && over.length) problems.push(`${over.length} frame(s) over ${maxHitch} ms`);
  const lf = o.frames.filter((f) => f['orn.loading']);
  const line = `${name} on ${o.adapter}: loading ${lf.length} frames, ${lf.length ? lf[lf.length - 1]['orn.builds'] : 0} builds; ${play.length} frames of play (${o.presets} preset steps), median ${pct(costs, 0.5).toFixed(2)} p95 ${pct(costs, 0.95).toFixed(2)} max ${Math.max(0, ...costs).toFixed(1)} ms, ${over.length} over ${maxHitch} ms${timingOn ? '' : ' (timing not judged: a shared GPU)'}; ${lateTotal} built after loading`;
  if (control) {
    const ok = lateTotal > 0;
    console.log(ok ? `ok   control (the warm-up's last step left out) fails as it must: ${lateTotal} built after loading` : `FAIL control: nothing was built after loading with the warm-up step left out (${line})`);
    if (!ok) failed++;
  } else {
    console.log(`${problems.length ? 'FAIL' : 'ok  '} ornaments hitch ${line}${problems.length ? '\n     ' + problems.join('\n     ') : ''}`);
    if (problems.length) failed++;
  }
}
process.exit(failed ? 1 : 0);
