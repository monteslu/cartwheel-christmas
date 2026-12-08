// Snowpal Scramble (snowball): the photosensitive flash check over busy play, on romdev (GL and WebGPU): the
// self-playing cart, four computer snowmen at Hard in a short round so the yard is full of hits, flops, rebuilds,
// gifts and falling stars, checked frame by frame against WCAG 2.3.1 / Harding (frame({op:'flash'}), one request).
// Two windows: the busy middle of a round, and the storm with the awards after it.
// CONTROL that must fail: romdev's 8 Hz full-screen strobe over the same frames (checkOk needs it to fail).
//
//   node tests/snowball-flash.mjs [--gpu gl|webgpu|both]
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { existsSync } from 'node:fs';
import { call } from './lib/romdev.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const CART = join(ROOT, 'build/cart-wgpu/carts/snowball_auto.wasc');
const GPUS = opt('--gpu', 'both') === 'both' ? ['gl', 'webgpu'] : [opt('--gpu', 'gl')];
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART} (scripts/build.sh snowball_auto)`); process.exit(1); }

let failed = 0;
for (const gpu of GPUS) {
  for (const [name, warmup, frames] of [['busy', 600, 900], ['storm+awards', 1350, 1200]]) {
    const session = `sb-flash-${gpu}-${process.pid}-${name}`;
    await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: 'env SNOWBALL_SEATS=c2,c2,c2,c2 SNOWBALL_ROUND=30 SNOWBALL_SEED=11' }, session);
    try {
      const r = await call('frame', { op: 'flash', warmup, frames }, session, { timeoutMs: 1200000 });
      const ok = r.verdict === 'ok' && r.checkOk === true;
      console.log(`${ok ? 'ok  ' : 'FAIL'} flash ${gpu} ${name}: verdict ${r.verdict}, control ${r.control && r.control.verdict}, checkOk ${r.checkOk}${r.problems && r.problems.length ? ' problems: ' + JSON.stringify(r.problems).slice(0, 400) : ''}`);
      if (r.control && r.control.verdict !== 'ok') console.log(`CONTROL flash ${gpu} ${name}: the 8 Hz strobe fails (caught)`);
      if (!ok) failed++;
    } finally {
      await call('host', { op: 'shutdown' }, session).catch(() => {});
    }
  }
}
process.exit(failed ? 1 : 0);
