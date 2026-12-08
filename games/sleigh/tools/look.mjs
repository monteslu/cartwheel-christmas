#!/usr/bin/env node
// A look at the cart through romdev (127.0.0.1:7331): load it, step to each frame named, screenshot there, print the
// game's debug fields. One session, ranges only (one step a shot), the host shut down at the end.
//
//   node games/sleigh/tools/look.mjs [--app sleigh_auto] [--gpu gl|webgpu] [--env K=V ...] [--cmd "@frame request" ...]
//        [--pad "from-to:buttons" ...] --shots 600,1200 --out <dir> [--fields sl.,cue.]
// --pad holds buttons on pad 0 over a frame range (buttons: south,up,down,left,right,... joined with +).
import { mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { call, cartPath } from '../../../tests/lib/romdev.mjs';

const a = process.argv.slice(2);
const opt = (k, d) => { const i = a.indexOf(k); return i >= 0 ? a[i + 1] : d; };
const all = (k) => a.flatMap((x, i) => (x === k ? [a[i + 1]] : []));
const app = opt('--app', 'sleigh_auto'), gpu = opt('--gpu', 'webgpu');
const shots = opt('--shots', '600').split(',').map(Number);
const out = resolve(opt('--out', 'out/look'));
const prefixes = opt('--fields', 'sl.,cue.,fl.').split(',');
const env = all('--env');
const cmds = all('--cmd').map((c) => { const m = /^@(\d+) (.*)$/.exec(c); return { frame: +m[1], text: m[2] }; });
const pads = all('--pad').map((p) => { const m = /^(\d+)-(\d+):(.*)$/.exec(p); return { from: +m[1], to: +m[2], buttons: m[3].split('+') }; });
mkdirSync(out, { recursive: true });
const session = `sleigh-look-${process.pid}`;
const load = { platform: 'wasmcart', path: cartPath(app), wgpu: gpu === 'webgpu', gpuPower: 'low-power', preferredSize: { width: 1920, height: 1080 } };
if (env.length) load.firstCommand = `env ${env.join(' ')}`;
try {
  const l = await call('loadMedia', load, session);
  console.log(`loaded ${app} on ${l.gpu}`);
  const last = Math.max(...shots, ...cmds.map((c) => c.frame));
  const timeline = [];
  for (const p of pads) timeline.push({ frame: p.from, buttons: p.buttons, until: p.to });
  const looks = shots.map((f) => ({ frame: f, shot: `${out}/${app}-${gpu}-${f}.png` }));
  for (const c of cmds) {
    const at = looks.find((l) => l.frame === c.frame);
    if (at) (at.commands ||= []).unshift(c.text); else looks.push({ frame: c.frame, commands: [c.text] });
  }
  looks.sort((x, y) => x.frame - y.frame);
  // the pad held over each stretch between the --pad ranges' edges
  const edges = [...new Set([0, last + 1, ...pads.flatMap((p) => [p.from, p.to])])].filter((f) => f <= last + 1).sort((x, y) => x - y);
  const steps = [];
  for (let i = 0; i + 1 < edges.length; i++) {
    const port = {};
    for (const p of pads) if (p.from <= edges[i] && p.to > edges[i]) for (const b of p.buttons) port[b] = true;
    steps.push({ input: { ports: [port] }, frames: edges[i + 1] - edges[i] });
  }
  const r = await call('input', { op: 'sequence', steps, looks }, session);
  void timeline;
  for (const lr of r.lookResults || []) for (const rep of lr.replies || []) console.log(`@${lr.frame} ${rep.text}: ${JSON.stringify(rep.reply).slice(0, 300)}`);
  const st = await call('wasm', { op: 'debugState' }, session);
  const fields = st.fields || st;
  const pick = {};
  for (const f of Array.isArray(fields) ? fields : Object.values(fields)) if (f && f.name && prefixes.some((p) => f.name.startsWith(p))) pick[f.name] = f.value;
  console.log(JSON.stringify(pick));
  for (const l of looks) if (l.shot) console.log(`shot ${l.shot}`);
  const status = await call('catalog', { op: 'status' }, session);
  const errs = (status.recentCartLog || []).filter((x) => /error|NOT DRAWN|warn/i.test(x));
  if (errs.length) console.log(errs.slice(-8).join('\n'));
} finally {
  await call('host', { op: 'shutdown' }, session).catch(() => {});
}
