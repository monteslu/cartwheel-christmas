// Lantern Choir's text contrast on its own frames through romdev, GL and WebGPU: every word the game draws (the carol's
// name and the count-in, the words over the lanterns, the house numbers, the prompts, the results) holds 4.5:1 against
// what it sits on, 3:1 from 42 px at 1080 lines. The game notes each text it draws (CAROLS_CONTRAST_AUDIT=1: the debug
// field cn.contrast, its box, colour, outline and size) and the frame of that very look says what is behind it
// (tests/lib/contrast.mjs). Two carols from the count-in to the results. The control draws the words over the lanterns
// dark with no outline (CAROLS_CONTRAST_CONTROL=1): it must fail.
//
//   node tests/carols-contrast.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { measureFrame } from './lib/contrast.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'carols-contrast', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const out = join(ROOT, 'out/carols-contrast');
mkdirSync(out, { recursive: true });
const RUNS = [
  { tag: 'jingle', env: 'CAROLS_SONG=0 CAROLS_PEOPLE=1', frames: [130, 200, 260, 700, 1400, 2300, 2500, 4400, 6700, 6900, 7000, 7100] },
  { tag: 'wish', env: 'CAROLS_SONG=3 CAROLS_PEOPLE=1', frames: [150, 260, 900, 1700, 4300, 4500] },
];
async function run(gpu, r, extra) {
  const session = `carols-contrast-${process.pid}-${gpu}-${r.tag}${extra ? '-ctl' : ''}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('carols_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: `env CAROLS_CONTRAST_AUDIT=1 ${r.env}${extra}` }, session);
  try {
    const looks = r.frames.map((f) => ({ frame: f, shot: join(out, `${gpu}-${r.tag}${extra ? '-ctl' : ''}-${f}.png`), fields: ['cn.contrast'] }));
    const res = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: Math.max(...r.frames) + 1 }], looks }, session, { timeoutMs: 1800000 });
    const rows = [];
    for (const l of res.lookResults || []) {
      const txt = String(l.fields['cn.contrast'] || '').split('\0')[0];
      if (!txt) continue;
      const img = readImage(l.shots[0].path || l.shots[0]);
      for (const m of measureFrame(img, JSON.parse(txt))) rows.push({ frame: l.frame, ...m });
    }
    return rows;
  } finally { await call('host', { op: 'shutdown' }, session).catch(() => {}); }
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  let judged = 0;
  const bad = [];
  for (const r of RUNS)
    for (const m of await run(gpu, r, '')) {
      if (m.skip) continue;
      judged++;
      if (!m.ok) bad.push(`${r.tag} "${m.text}" ${m.fill} on ${m.ground} ${m.ratio.toFixed(2)}:1 (needs ${m.need}, ${m.px.toFixed(0)} px)`);
    }
  const uniq = [...new Set(bad)];
  if (judged < 20) { failed++; console.log(`FAIL carols contrast ${gpu}: only ${judged} texts could be judged`); }
  else if (uniq.length) { failed++; console.log(`FAIL carols contrast ${gpu}: ${uniq.length} under the rule of ${judged} judged:\n  ${uniq.slice(0, 30).join('\n  ')}`); }
  else console.log(`ok   carols contrast ${gpu}: ${judged} texts judged, every one at the rule or better`);
}
{
  const rows = (await run('gl', { tag: 'jingle', env: 'CAROLS_SONG=0 CAROLS_PEOPLE=1', frames: [700, 1400, 2300] }, ' CAROLS_CONTRAST_CONTROL=1')).filter((m) => !m.skip);
  const under = rows.filter((m) => !m.ok);
  if (under.length) console.log(`ok   control (dark words, no outline) fails as it must: ${under.slice(0, 3).map((m) => `"${m.text}" ${m.ratio.toFixed(2)}:1`).join(', ')}`);
  else { failed++; console.log(`FAIL control: dark words passed (${rows.length} texts judged)`); }
}
rmSync(out, { recursive: true, force: true });
process.exit(failed ? 1 : 0);
