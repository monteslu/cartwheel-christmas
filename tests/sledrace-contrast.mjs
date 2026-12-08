// Sled Dash's text contrast on its own frames through romdev: every word the game draws (the race HUD, the countdown,
// the words that pop up, the jump sign, the prompts, the line-up, the finish, the podium's name tags and award pills,
// the course map) holds 4.5:1 against what it sits on, 3:1 from 42 px at 1080 lines. The game notes each text it
// draws (SLED_CONTRAST_AUDIT=1: the debug field sled.contrast, its box, colour, outline and size) and the frame of
// that very look says what is behind it (tests/lib/contrast.mjs). One player on Cocoa Bend from the line-up through
// the podium, four players on Lantern Ridge, three on Pinewood Run (the map); GL and WebGPU.
// The control draws the award pills as they were (an outlined dark word on gold, SLED_PILL_OLD=1): it must fail.
//
//   node tests/sledrace-contrast.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/sledrace-contrast]
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { measureFrame } from './lib/contrast.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sledrace-contrast', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const out = resolve(ROOT, argv.includes('--out') ? argv[argv.indexOf('--out') + 1] : 'out/sledrace-contrast');
mkdirSync(out, { recursive: true });
const RUNS = [
  { tag: 'h0p1', env: 'SLED_HILL=0 SLED_PLAYERS=1 SLED_SEED=3', frames: [150, 330, 700, 900, 1300, 1700, 2100, 2600, 3300, 4000, 4500, 4700, 4800, 4900] },
  { tag: 'h2p4', env: 'SLED_HILL=2 SLED_PLAYERS=4 SLED_SEED=2', frames: [330, 1200, 2400, 3600] },
  { tag: 'h1p3', env: 'SLED_HILL=1 SLED_PLAYERS=3 SLED_SEED=6', frames: [1500, 3000] },
];

async function run(gpu, r, extra) {
  const session = `sledrace-contrast-${process.pid}-${gpu}-${r.tag}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('sledrace_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, firstCommand: `env SLED_CONTRAST_AUDIT=1 ${r.env}${extra}` }, session);
  try {
    const looks = r.frames.map((f) => ({ frame: f, shot: join(out, `${gpu}-${r.tag}${extra ? '-ctl' : ''}-${f}.png`), fields: ['sled.contrast'] }));
    const res = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: Math.max(...r.frames) + 1 }], looks }, session, { timeoutMs: 1800000 });
    const rows = [];
    for (const l of res.lookResults || []) {
      const txt = String(l.fields['sled.contrast'] || '').split('\0')[0]; // (the field holds this frame's JSON, then a zero)
      if (!txt) continue;
      const audit = JSON.parse(txt);
      const img = readImage(l.shots[0].path || l.shots[0]);
      for (const m of measureFrame(img, audit)) rows.push({ frame: l.frame, ...m });
    }
    return rows;
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  let judged = 0, bad = [];
  for (const r of RUNS) {
    const rows = await run(gpu, r, '');
    writeFileSync(join(out, `${gpu}-${r.tag}.json`), JSON.stringify(rows, null, 1));
    for (const m of rows) {
      if (m.skip) continue;
      judged++;
      if (!m.ok) bad.push(`${r.tag}@${m.frame} "${m.text}" ${m.fill} on ${m.ground} ${m.ratio.toFixed(2)}:1 (needs ${m.need}, ${m.px.toFixed(0)} px)`);
    }
  }
  const uniq = [...new Set(bad.map((b) => b.replace(/@\d+/, '')))];
  if (!judged) { failed++; console.log(`FAIL sledrace contrast ${gpu}: no text could be judged`); }
  else if (uniq.length) { failed++; console.log(`FAIL sledrace contrast ${gpu}: ${uniq.length} text(s) under the rule of ${judged} judged:\n  ${uniq.slice(0, 30).join('\n  ')}`); }
  else console.log(`ok   sledrace contrast ${gpu}: ${judged} texts judged, every one at the rule or better`);
}
// the control: the award pills as they were
{
  const r = { tag: 'h0p1', env: 'SLED_HILL=0 SLED_PLAYERS=1 SLED_SEED=3', frames: [4750, 4850] };
  const rows = (await run('gl', r, ' SLED_PILL_OLD=1')).filter((m) => !m.skip);
  const pills = rows.filter((m) => !m.ok);
  if (pills.length) console.log(`ok   control (the old award pills) fails as it must: ${pills.slice(0, 3).map((m) => `"${m.text}" ${m.ratio.toFixed(2)}:1`).join(', ')}`);
  else { failed++; console.log(`FAIL control: the old award pills passed (${rows.length} texts judged)`); }
}
process.exit(failed ? 1 : 0);
