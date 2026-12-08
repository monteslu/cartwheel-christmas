// Starlight Sleigh against the photosensitive flash rules (WCAG 2.3.1 and the Harding thresholds), through the
// engine's flash-check on romdev, GL and WebGPU: the busiest stretch of a four-sleigh flight over Town Square, presents
// landing every second, houses lighting up, sparkles, the big tree's star. flash-check runs its own control on the
// same frames with an 8 Hz full-screen strobe added, which must fail; it exits 0 only when the run passes and the
// control fails. Then the game's own flash meters (src/flash_meter.c: house windows swelling on, the big tree, the
// popping stars) over the same run must read at most 3 flashes a second, and their control (`flash_strobe glow`:
// the window glow switched on and off every 4 ticks) must read more.
//
//   node tests/sleigh-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sleigh-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const ENV = { SLEIGH_SEATS: 'c2,c1,c2,c1', SLEIGH_SEED: '5', SLEIGH_STREET: '3' };
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--app', 'sleigh_auto', '--frames', '1500', '--from', '1200',
    '--gpu', gpu, '--host', 'romdev', '--env', JSON.stringify(ENV), '--label', `sleigh ${gpu}`],
  { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT } });
  const out = `${r.stdout || ''}${r.stderr || ''}`;
  console.log(out.trim());
  if (r.status !== 0) { failed++; console.log(`FAIL sleigh flash ${gpu} (exit ${r.status})`); }
  else console.log(`ok   sleigh flash ${gpu}: no strobe, and the strobe control failed as it must`);
  /* the game's meters over a whole street, then their control */
  for (const control of [false, true]) {
    const session = `sleigh-meters-${gpu}-${control}-${process.pid}`;
    try {
      await call('loadMedia', { platform: 'wasmcart', path: cartPath('sleigh_auto'), wgpu: gpu === 'webgpu', gpuPower: 'low-power', deterministicSeed: 3,
        firstCommand: `env ${Object.entries(ENV).map(([k, v]) => `${k}=${v}`).join(' ')}` }, session);
      const looks = control ? [{ frame: 1300, commands: ['flash_strobe glow'] }] : [];
      const s = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 1600 }], ...(looks.length ? { looks } : {}),
        fields: ['fl.glow_flashes', 'fl.glow_peak', 'fl.tree_flashes', 'fl.pop_flashes', 'fl.pop_peak', 'sl.lit'] }, session);
      const f = s.fields;
      const worst = Math.max(f['fl.glow_flashes'], f['fl.tree_flashes'], f['fl.pop_flashes']);
      const line = `glow ${f['fl.glow_flashes']} (peak ${f['fl.glow_peak']}), tree ${f['fl.tree_flashes']}, pops ${f['fl.pop_flashes']} (peak ${f['fl.pop_peak']}), ${f['sl.lit']} houses lit`;
      if (!control && worst <= 3 && f['fl.glow_peak'] > 0.9 && f['fl.pop_peak'] > 0.9) console.log(`ok   sleigh meters ${gpu}: ${line}`);
      else if (control && f['fl.glow_flashes'] > 3) console.log(`ok   meters control ${gpu}: the strobed glow reads ${f['fl.glow_flashes']} flashes a second`);
      else { failed++; console.log(`FAIL sleigh meters ${gpu}${control ? ' control' : ''}: ${line}`); }
    } finally {
      await call('host', { op: 'shutdown' }, session).catch(() => {});
    }
  }
}
process.exit(failed ? 1 : 0);
