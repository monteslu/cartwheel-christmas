#!/usr/bin/env node
// One frame of Twinkle Tree's auto cart through romdev at a chosen MOMENT, for the launcher art: loaded as a player's
// host loads it (no seed, so the preferred size sets the render size), the test switches sent, the free camera set,
// then stepped until a debug field reaches a value (a tree lit, a pop) and a few frames more, in ranges (never a call a
// frame), and the frame written as a PNG.
//
//   node games/ornaments/tools/art-shot.mjs <out.png> --size 3840x2160 --env "ORN_PLAYERS=1 ..." [--cam "cam ..."]
//        [--until orn.lights:0:8] [--after 12] [--max 9000]
import { resolve, join, dirname } from 'node:path';
import { mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { call } from '../../../tests/lib/romdev.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = resolve(HERE, '../../..');
const a = process.argv.slice(2);
const opt = (k, d) => (a.includes(k) ? a[a.indexOf(k) + 1] : d);
const out = resolve(a[0]);
const [w, h] = opt('--size', '1920x1080').split('x').map(Number);
const env = opt('--env', ''), cam = opt('--cam', ''), until = opt('--until', ''), after = +opt('--after', '0'), max = +opt('--max', '9000');
const session = `orn-art-${process.pid}`;
mkdirSync(dirname(out), { recursive: true });
await call('loadMedia', { platform: 'wasmcart', path: join(ROOT, 'build/cart-wgpu/carts/ornaments_auto.wasc'), preferredSize: { width: w, height: h }, gpuPower: 'low-power',
  ...(env ? { firstCommand: `env ${env}` } : {}) }, session);
try {
  let up = false;
  for (let k = 0; k < 30 && !up; k++) {
    await call('frame', { op: 'step', frames: 30 }, session);
    up = await call('wasm', { op: 'read', name: 'orn.phase' }, session).then(() => true, () => false);
  }
  if (!up) throw new Error('the game never started');
  if (cam) await call('wasm', { op: 'command', text: cam }, session);
  if (until) {
    const [field, index, value] = until.split(':');
    const r = await call('frame', { op: 'step', frames: max, stopWhen: { field, ...(index === '' ? {} : { index: +index }), atLeast: +value } }, session, { timeoutMs: 1800000 });
    if (!r.stopped) throw new Error(`${field}[${index}] never reached ${value} in ${max} frames`);
  }
  if (after > 0) await call('frame', { op: 'step', frames: after }, session);
  await call('frame', { op: 'screenshot', path: out }, session);
  console.log(`${out}: ${w}x${h} ${env} ${cam} until ${until} +${after}`);
} finally {
  await call('host', { op: 'shutdown' }, session).catch(() => {});
}
