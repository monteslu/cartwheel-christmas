// Gingerbread Builders builds nothing on the GPU after its loading screen: the release cart, loaded unseeded as a
// player's host loads it, played with pads from the title (Start, the join with one or four people, Contest picked,
// Go on the round card, a round built with the pads to its judges), every frame timed through romdev
// (frame({op:'timing'}), a span of frames a call with the frame's builds read after each frame), the graphics preset
// switched through every one and the steps Auto takes between them during the round.
//
// Checked for each run (a backend, a count of people):
//   builds   gb.builds_late: the shader modules, render and compute pipelines (WebGPU) and programs (GL) the cart asked
//            its host for with no loading screen up (games/gingerbread/src/builds.c counts them where the call is
//            made). Must be 0.
//   hitches  frames of play over --max-hitch ms (default 33.4; GL: wall time, WebGPU: CPU plus GPU time). With
//            --timing off (a shared GPU) only the builds are judged.
//
//   node tests/gingerbread-hitch.mjs [--gpu gl|webgpu|gl,webgpu] [--players 1,4] [--timing off] [--max-hitch 33.4]
//   node tests/gingerbread-hitch.mjs --control
//       the same play on GL with the warm-up's last step left out (GB_WARM_SKIP=1), which must build after loading.
import { copyFileSync, rmSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'gingerbread-hitch', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const control = argv.includes('--control');
const gpus = opt('--gpu', control ? 'gl' : 'gl,webgpu').split(',');
const playersList = opt('--players', control ? '1' : '1,4').split(',').map(Number);
const timingOn = opt('--timing', 'on') !== 'off' && !control;
const maxHitch = +opt('--max-hitch', '33.4');
const cart = resolve(opt('--cart', cartPath('gingerbread')));
const SPAN = 240;
const PRESETS = [['quality verylow'], ['quality high'], ['quality low'], ['quality high'], ['quality medium'], ['quality high'], ['quality ultra'], ['quality high'],
  ['quality set shadows medium'], ['quality medium', 'quality set ssao off'], ['quality low', 'quality set effects verylow'], ['quality high']];
const FIELDS = ['gb.builds', 'gb.builds_late', 'gb.loading', 'gb.phase', 'gb.state', 'gb.pick', 'gb.judge_board', 'shell.screen', 'shell.players'];

async function run(gpu, players) {
  const session = `gingerbread-hitch-${process.pid}-${gpu}-${players}`;
  const fresh = join(dirname(cart), `fresh-${process.pid}-${gpu}-${players}.wasc`);
  copyFileSync(cart, fresh);
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: fresh, gpuPower: 'low-power', wgpu: gpu === 'webgpu', gpuTiming: gpu === 'webgpu',
    ...(control ? { firstCommand: 'env GB_WARM_SKIP=1' } : {}) }, session);
  if (loaded.gpu && loaded.gpu !== gpu) throw new Error(`asked for ${gpu}, the cart runs on ${loaded.gpu}`);
  const out = { frames: [], adapter: loaded.gpuAdapter ? loaded.gpuAdapter.device : loaded.glRenderer || '' };
  try {
    let last = null, done = false, total = 0, pi = -1, presetAt = 0, judged = false;
    while (!done && total < 20000) {
      const live = last && !last['gb.loading'], CHUNK = live ? SPAN : 20;
      if (!live && total > 6000) throw new Error('the game never came out of its loading screen');
      const input = [], commands = [];
      for (let k = 1; k < players; k++) input.push({ frame: 0, buttons: `p${k + 1}.l3`, hold: CHUNK });
      const scr = live ? last['shell.screen'] : 0, ph = live ? last['gb.phase'] : 5;
      const each = (at, btn, n = players) => { for (let k = 0; k < n; k++) input.push({ frame: at + 5 * k, buttons: (k ? `p${k + 1}.` : '') + btn, hold: 3 }); };
      if (scr === 1) each(20, 'start', 1);
      else if (scr === 2) { each(20, 'south'); each(140, 'start', 1); }
      else if (ph === 0 || ph === 1) each(40, 'south', 1);
      else if (ph === 2) {
        for (let a = 10; a < CHUNK; a += 40) { each(a, 'left'); each(a + 12, 'east'); each(a + 24, 'south'); }
        if (last['gb.state'] === 1 && total - presetAt >= CHUNK && pi < PRESETS.length - 1) { presetAt = total; commands.push(...PRESETS[++pi]); }
      } else if (ph === 3) judged = true;
      if (judged && ph !== 3) done = true;
      const t = await call('frame', { op: 'timing', frames: CHUNK, window: CHUNK, series: true, debugFields: FIELDS, input, commands, exclusive: timingOn, drainSeconds: timingOn ? 10 : 0, maxSeconds: 600 }, session, { timeoutMs: 900000 });
      const s = t.series;
      if (!s || !s.wallMs || s.wallMs.length !== CHUNK) throw new Error(`timing gave ${s && s.wallMs ? s.wallMs.length : 'no'} frames of ${CHUNK}`);
      for (let i = 0; i < CHUNK; i++) {
        const g = s.gpuMs ? s.gpuMs[i] : null;
        const fr = { n: total + i, wall: s.wallMs[i], cpu: s.cpuMs[i], cost: gpu === 'gl' || g == null ? (gpu === 'gl' ? s.wallMs[i] : s.cpuMs[i]) : s.cpuMs[i] + g, cmd: i === 0 && commands.length ? commands[0] : undefined };
        for (const k of FIELDS) fr[k] = s.fields[k][i];
        out.frames.push(fr);
      }
      last = {};
      for (const k of FIELDS) last[k] = s.fields[k][CHUNK - 1];
      total += CHUNK;
    }
    out.done = done, out.seated = last ? last['shell.players'] : 0;
    out.log = String((await call('wasm', { op: 'read', name: 'gb.builds_log' }, session).catch(() => ({}))).text || '');
    const st = await call('wasm', { op: 'read', name: 'cw.three.missing_states' }, session).catch(() => ({}));
    out.missing = String(st.text || '').replace(/\0/g, '').trim();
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
  try { o = await run(gpu, players); } catch (e) { failed++; console.log(`FAIL gingerbread hitch ${name}: ${e.message}`); continue; }
  const play = o.frames.filter((f) => !f['gb.loading']);
  const late = o.frames.length ? o.frames[o.frames.length - 1]['gb.builds_late'] : 0;
  const over = play.filter((f) => f.cost > maxHitch);
  const lf = o.frames.filter((f) => f['gb.loading']);
  const problems = [];
  if (o.seated !== players) problems.push(`${o.seated} of ${players} people were seated`);
  if (!o.done) problems.push(`the round never reached its judges in ${o.frames.length} frames`);
  if (o.missing) problems.push(`states with no program: ${o.missing.split('\n').join(', ')}`);
  if (late) problems.push(`${late} built after loading: ${o.log.split('\n').filter((l) => / - /.test(l)).slice(0, 6).join(' | ')}`);
  if (timingOn && over.length) problems.push(`${over.length} frame(s) over ${maxHitch} ms: ${over.slice(0, 6).map((h) => `${h.cost.toFixed(1)} ms at frame ${h.n}${h.cmd ? ' (' + h.cmd + ')' : ''}`).join('; ')}`);
  const line = `${name} on ${o.adapter}: loading ${lf.length} frames, ${play.length} frames of play, max ${Math.max(0, ...play.map((f) => f.cost)).toFixed(1)} ms, ${late} built after loading`;
  if (control) console.log(late ? `ok   control (a warm-up step left out) fails as it must: ${line}` : `FAIL control: nothing was built after loading (${line})`);
  else console.log(`${problems.length ? 'FAIL' : 'ok  '} gingerbread hitch ${line}${problems.length ? '\n     ' + problems.join('\n     ') : ''}`);
  if (control ? !late : problems.length) failed++;
}
process.exit(failed ? 1 : 0);
