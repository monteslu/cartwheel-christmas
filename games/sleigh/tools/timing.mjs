#!/usr/bin/env node
// Frame time of the cart through romdev's timing op (one call): a busy street with four sleighs, after a warm-up.
//   node games/sleigh/tools/timing.mjs [--gpu gl|webgpu] [--street 3] [--quality high]
import { call, cartPath } from '../../../tests/lib/romdev.mjs';
const a = process.argv.slice(2);
const opt = (k, d) => { const i = a.indexOf(k); return i >= 0 ? a[i + 1] : d; };
const gpu = opt('--gpu', 'webgpu'), street = opt('--street', '3'), q = opt('--quality', '');
const session = `sleigh-timing-${process.pid}`;
try {
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('sleigh_auto'), wgpu: gpu === 'webgpu', gpuPower: 'low-power', gpuTiming: true,
    preferredSize: { width: 1920, height: 1080 }, firstCommand: `env SLEIGH_SEATS=c1,c2,c0,c1 SLEIGH_SEED=5 SLEIGH_STREET=${street}` }, session);
  const r = await call('frame', { op: 'timing', warmup: 1200, frames: 600, commands: q ? [`quality ${q}`] : [], debugFields: ['render.draws', 'render.skipped'] }, session);
  const pick = (o) => o && `mean ${o.mean?.toFixed?.(2)} p95 ${o.p95?.toFixed?.(2)} max ${o.max?.toFixed?.(2)}`;
  console.log(`${gpu} street ${street} ${q || 'auto'}: wall ${pick(r.wallMs)} | cpu ${pick(r.cpuMs)} | gpu ${pick(r.gpuMs)}`);
  console.log(JSON.stringify({ debug: r.debugFields, gpuInfo: r.gpu && (r.gpu.adapter || r.gpu.renderer) }).slice(0, 600));
} finally {
  await call('host', { op: 'shutdown' }, session).catch(() => {});
}
