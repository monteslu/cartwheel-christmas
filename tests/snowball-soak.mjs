// Snowpal Scramble (snowball): a soak on romdev. The self-playing cart plays round after round (four computer snowmen,
// 30 second rounds) for 12000 frames in steps of 3000: every round must end and start again (game.rounds climbs), the
// cart's memory must stay flat after the first round (no leak per round), and nothing traps. CONTROL that must fail:
// the same reading taken with a round length the soak cannot finish (SNOWBALL_ROUND=600) shows no round ending.
//
//   node tests/snowball-soak.mjs [--gpu gl|webgpu]
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { existsSync } from 'node:fs';
import { call } from './lib/romdev.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const CART = join(ROOT, 'build/cart-wgpu/carts/snowball_auto.wasc');
const gpu = opt('--gpu', 'gl');
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART}`); process.exit(1); }

async function soak(round, steps) {
  const session = `sb-soak-${gpu}-${round}-${process.pid}`;
  await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: `env SNOWBALL_SEATS=c1,c0,c2,c1 SNOWBALL_ROUND=${round}` }, session);
  const out = [];
  try {
    for (let k = 0; k < steps; k++) {
      const r = await call('frame', { op: 'step', frames: 3000, fields: ['game.rounds', 'game.state', 'wasm.memory'] }, session, { timeoutMs: 1200000 });
      const mem = r.fields['wasm.memory'];
      out.push({ rounds: r.fields['game.rounds'], state: r.fields['game.state'], bytes: typeof mem === 'object' ? mem.bytes ?? mem[0] : mem });
    }
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
  return out;
}

const runs = await soak(30, 4);
console.log(runs.map((r, i) => `  after ${(i + 1) * 3000} frames: ${r.rounds} rounds, state ${r.state}, memory ${r.bytes}`).join('\n'));
const last = runs[runs.length - 1];
const grew = typeof runs[1].bytes === 'number' && typeof last.bytes === 'number' ? last.bytes - runs[1].bytes : 0;
const ok = last.rounds >= 4 && grew <= 0;
console.log(`${ok ? 'ok  ' : 'FAIL'} soak ${gpu}: ${last.rounds} rounds in 12000 frames, memory grew ${grew} bytes after the first round`);
const ctl = await soak(600, 1);
const caught = ctl[0].rounds < 1;
console.log(`${caught ? 'CONTROL' : 'FAIL control'} soak ${gpu} with rounds too long to end: ${ctl[0].rounds} rounds${caught ? ' (caught)' : ''}`);
process.exit(ok && caught ? 0 : 1);
