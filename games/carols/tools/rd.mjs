// A look at the cart through romdev on a session of its own (the MCP connection's session can be shared): load the
// cart, run one input sequence with looks (screenshots, fields, debug requests at chosen frames), print the results,
// shut the host down.
//
//   node games/carols/tools/rd.mjs [--cart carols_auto] [--gpu gl|webgpu] [--env "CAROLS_SONG=0 ..."]
//        [--frames N] [--press "frame:button:hold,..."] [--shots f1,f2,...] [--fields a,b] [--cmd "frame:request"]... [--out dir]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { call, cartPath, ROOT } from '../../../tests/lib/romdev.mjs';

const a = process.argv.slice(2);
const opt = (k, d) => (a.includes(k) ? a[a.indexOf(k) + 1] : d);
const cmds = a.flatMap((x, i) => (x === '--cmd' ? [a[i + 1]] : []));
const app = opt('--cart', 'carols_auto'), gpu = opt('--gpu', 'webgpu'), env = opt('--env', '');
const frames = +opt('--frames', 600), out = opt('--out', join(ROOT, 'out/looks'));
const fields = opt('--fields', 'cn.phase,cn.live_ms').split(',').filter(Boolean);
const shots = opt('--shots', String(frames)).split(',').filter(Boolean).map(Number);
mkdirSync(out, { recursive: true });
const session = `carols-look-${process.pid}`;
await call('loadMedia', { platform: 'wasmcart', path: cartPath(app), gpuPower: 'low-power', wgpu: gpu === 'webgpu', ...(env ? { firstCommand: `env ${env}` } : {}) }, session);
try {
  /* presses: frame:button:hold on port 0 (p2.button for another port) as steps */
  const press = opt('--press', '').split(',').filter(Boolean).map((s) => { const [f, b, h] = s.split(':'); return { f: +f, b, h: +(h || 3) }; }).sort((x, y) => x.f - y.f);
  const steps = [];
  let at = 0;
  for (const p of press) {
    if (p.f > at) steps.push({ input: { ports: [{}] }, frames: p.f - at });
    const ports = [{}, {}, {}, {}];
    const m = /^p(\d)\.(.*)$/.exec(p.b);
    ports[m ? +m[1] - 1 : 0][m ? m[2] : p.b] = true;
    steps.push({ input: { ports }, frames: p.h });
    at = p.f + p.h;
  }
  if (frames > at) steps.push({ input: { ports: [{}] }, frames: frames - at });
  const looks = [];
  for (const c of cmds) { const k = c.indexOf(':'); looks.push({ frame: +c.slice(0, k), commands: [c.slice(k + 1)] }); }
  for (const f of shots) looks.push({ frame: f, shot: join(out, `${app}-${f}.png`), fields });
  looks.sort((x, y) => x.frame - y.frame);
  const r = await call('input', { op: 'sequence', steps, looks, fields }, session, { timeoutMs: 1800000 });
  for (const l of r.lookResults || []) console.log(l.frame, l.shots && l.shots.length ? l.shots[0].path || l.shots[0] : '', JSON.stringify(l.fields || l.replies || ''));
  console.log('end', JSON.stringify(r.fields));
} finally { await call('host', { op: 'shutdown' }, session).catch(() => {}); }
