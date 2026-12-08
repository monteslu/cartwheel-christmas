// Look at sledrace through romdev (its own session on 127.0.0.1:7331, so the person can watch and no other agent's
// host is touched): load a cart, run a pad schedule over a range of frames, take screenshots at chosen frames, print
// the debug fields at each.
//
//   node tests/sledrace-look.mjs [--app sledrace_auto] [--gpu gl|webgpu] [--env K=V,K=V] [--shots 600,900,...]
//        [--out out/look] [--input '[{"frame":60,"buttons":["south"],"until":64}]'] [--fields sled.phase,sled.time]
//        [--cmds '@300 quality low']
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const app = opt('--app', 'sledrace_auto'), gpu = opt('--gpu', 'gl');
const env = opt('--env', ''), out = resolve(ROOT, opt('--out', 'out/look'));
const shots = opt('--shots', '600').split(',').map(Number);
const fields = opt('--fields', 'sled.phase,sled.state,sled.time,sled.place,sled.s,sled.v,props.placed').split(',');
const input = JSON.parse(opt('--input', '[]'));
const cmds = opt('--cmds', '');
const tag = opt('--tag', gpu);
mkdirSync(out, { recursive: true });
const session = `sledrace-look-${process.pid}`;
const envText = env ? 'env ' + env.split(',').join(' ') : null;
const t0 = Date.now();
const loaded = await call('loadMedia', { platform: 'wasmcart', path: cartPath(app), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, ...(envText ? { firstCommand: envText } : {}) }, session);
console.log(`loaded ${app} on ${loaded.gpu}${loaded.firstCommandReply ? ' env: ' + JSON.stringify(loaded.firstCommandReply) : ''}`);
try {
  const looks = shots.map((f) => ({ frame: f, shot: join(out, `${tag}-${f}.png`), fields }));
  for (const c of cmds.split(';').filter(Boolean)) {
    const m = c.trim().match(/^@(\d+)\s+(.*)$/);
    if (m) looks.push({ frame: +m[1], commands: [m[2]] });
  }
  looks.sort((a, b) => a.frame - b.frame);
  const last = Math.max(...shots) + 1;
  const steps = [];
  // the pad schedule as sequence steps
  let f = 0;
  const ev = input.slice().sort((a, b) => a.frame - b.frame);
  for (const e of ev) {
    if (e.frame > f) steps.push({ input: { ports: [{}] }, frames: e.frame - f });
    const port = {};
    for (const b of e.buttons || [e.button]) port[b] = true;
    const ports = [];
    for (let p = 0; p <= (e.port || 0); p++) ports.push(p === (e.port || 0) ? port : {});
    steps.push({ input: { ports }, frames: e.until - e.frame });
    f = e.until;
  }
  if (last > f) steps.push({ input: { ports: [{}] }, frames: last - f });
  const r = await call('input', { op: 'sequence', steps, looks }, session, { timeoutMs: 1800000 });
  for (const l of r.lookResults || []) console.log(`frame ${l.frame}: ${JSON.stringify(l.fields)}${l.replies && l.replies.length ? ' ' + JSON.stringify(l.replies.map((x) => x.reply)) : ''}`);
  const log = await call('frame', { op: 'cartLog' }, session).catch(() => null);
  if (log) {
    const lines = (Array.isArray(log) ? log : log.lines || log.log || []).map(String).filter((s) => /error|warn/i.test(s));
    if (lines.length) console.log('cart log:\n' + lines.slice(-20).join('\n'));
  }
} finally {
  await call('host', { op: 'shutdown' }, session).catch(() => {});
}
console.log(`${((Date.now() - t0) / 1000).toFixed(1)} s`);
void spawnSync;
