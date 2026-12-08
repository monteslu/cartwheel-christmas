// A new player's first race, alone, through romdev: the release cart (not the self-playing build) from its title,
// with a pad: Start through the title and the join, a hill picked, ready at the line, the push off held on GO, the
// steering help steering, a spin pressed in the air off each jump. Frame bursts (a frame every two) are taken at the
// moments that make or break the feel: the push start, a turn, each jump from the lip to the landing, a present grab,
// a snowman bump, a pass, the finish. Writes out/sledrace-play/<n>-<moment>-<frame>.png and prints what happened.
//
//   node games/sledrace/tools/playthrough.mjs [--gpu gl|webgpu] [--hill 0..2]
import { mkdirSync, readdirSync, renameSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { call, cartPath, ROOT } from '../../../tests/lib/romdev.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'gl'), hill = +opt('--hill', '0');
const out = resolve(ROOT, 'out/sledrace-play');
rmSync(out, { recursive: true, force: true });
mkdirSync(out, { recursive: true });
const session = `sledrace-play-${process.pid}`;
await call('loadMedia', { platform: 'wasmcart', path: cartPath('sledrace'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1 }, session);

// the player, as a closure kept across looks (the policy's script runs in romdev's sandbox)
const script = `(() => {
  let n = 0, burst = 0, label = '', last = null, pushed = 0, turned = false, jumps = 0, bursts = {};
  const hill = ${hill};
  const want = (name, looks, cap) => { bursts[name] = (bursts[name] || 0) + 1; if (bursts[name] <= cap) { burst = looks; label = name; } };
  return (f, h, t) => {
    n++;
    const ph = f['sled.phase'], st = f['sled.state'];
    let port = {}, log;
    if (ph !== 2) {
      // menus: the title, the join, the hill picker (move to the hill), the line-up (ready): a press every 24 frames
      const pick = f['sled.pick'];
      if (ph === 0 && pick !== hill && n % 12 === 0) port = { right: true };
      else if (n % 12 === 6) port = n % 24 === 6 && ph !== 1 ? { start: true } : { south: true }; // (Start pauses in the line-up)
    } else {
      // racing: hold the push off through the countdown and a second after GO, a spin off each jump, else let the help steer
      if (st === 1 || (st === 2 && f['sled.time'] < 1.0)) port = { south: true };
      if (f['sled.air'][0] && !f['sled.trick_now'][0] && n % 3 === 0) port = { west: true };
      if (last) {
        if (st === 2 && last['sled.state'] === 1) want('pushstart', 40, 1);
        if (st === 2 && f['sled.time'] > 14 && !turned) { turned = true; want('turn', 30, 1); }
        if (f['sled.air'][0] && !last['sled.air'][0]) { jumps++; want('jump', 70, 2); }
        if (f['sled.presents'][0] > last['sled.presents'][0]) want('present', 14, 2);
        if (f['sled.bumps'][0] > last['sled.bumps'][0]) want('snowman', 24, 1);
        if (f['sled.place'][0] < last['sled.place'][0] && f['sled.time'] > 3) want('pass', 24, 2);
        if (f['sled.finish'][0] > 0 && !(last['sled.finish'][0] > 0)) want('finish', 50, 1);
      }
    }
    let shot = false;
    if (burst > 0) { burst--; shot = true; log = label; }
    last = f;
    const done = ph === 3 && f['sled.results_t'] > 200;
    return { ports: [port], hold: 2, shot, log, stop: done, result: { jumps, bursts } };
  };
})()`;
try {
  const fields = ['sled.phase', 'sled.state', 'sled.time', 'sled.pick', 'sled.air', 'sled.trick_now', 'sled.presents', 'sled.bumps', 'sled.place', 'sled.finish', 'sled.results_t', 'sled.players', 'sled.human', 'sled.best_air', 'sled.air_h', 'sled.trick_rot', 'sled.s', 'sled.v'];
  const r = await call('input', { op: 'policy', script, fields, every: 2, maxFrames: 20000, shots: { dir: out, prefix: 'f' } }, session, { timeoutMs: 1800000 });
  console.log(`ran ${r.framesRun} frames, stopped: ${JSON.stringify(r.stopped)}`);
  console.log('result', JSON.stringify(r.result));
  const f = r.fields;
  console.log(`players ${f['sled.players']}, humans ${JSON.stringify(f['sled.human'])}, places ${JSON.stringify(f['sled.place'])}, finish ${JSON.stringify(f['sled.finish'].map((x) => +x.toFixed(1)))}`);
  console.log(`best air ${JSON.stringify(f['sled.best_air'].map((x) => +x.toFixed(2)))}, air height ${JSON.stringify(f['sled.air_h'].map((x) => +x.toFixed(2)))}, trick turn ${JSON.stringify(f['sled.trick_rot'].map((x) => +x.toFixed(2)))}`);
  // name each shot by the moment it belongs to (the logs, in order, are the shots' labels)
  const logs = (r.logs || []).map((l) => (typeof l === 'string' ? l : l.log || l.text || ''));
  const shots = (r.shots || []).map((s) => (typeof s === 'string' ? s : s.path));
  shots.forEach((p, k) => {
    const frame = (p.match(/(\d+)\.png$/) || [])[1] || k;
    renameSync(p, join(out, `${String(k).padStart(3, '0')}-${logs[k] || 'shot'}-${frame}.png`));
  });
  console.log(`${shots.length} shots in ${out}: ${readdirSync(out).length} files`);
} finally {
  await call('host', { op: 'shutdown' }, session).catch(() => {});
}
