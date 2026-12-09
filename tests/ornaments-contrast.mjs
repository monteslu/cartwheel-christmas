// Twinkle Tree's text contrast on its own frames through romdev: every word the game draws (the name tags, the count
// in, the words that pop up at a tree's foot, the prompts, the night's results and the final results) holds 4.5:1
// against what it sits on, 3:1 from 42 px at 1080 lines. The game notes each text it draws (ORN_CONTRAST_AUDIT=1: the
// debug field orn.contrast, its box, colour, outline and size) and the frame of that very look says what is behind it
// (tests/lib/contrast.mjs). One person beside a computer kid through a whole night to its results, four people;
// GL and WebGPU. The control draws the words with no outline and no shadow (ORN_TEXT_PLAIN=1): it must fail.
//
//   node tests/ornaments-contrast.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/ornaments-contrast]
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { measureFrame } from './lib/contrast.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ornaments-contrast', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const out = resolve(ROOT, argv.includes('--out') ? argv[argv.indexOf('--out') + 1] : 'out/ornaments-contrast');
mkdirSync(out, { recursive: true });
// frames: the count in, early play (the prompts), pops and chains (the words), the lit trees, the night's results
const RUNS = [
  { tag: 'p1', env: 'ORN_PLAYERS=1 ORN_SEED=3 ORN_CPU=2', frames: [100, 200, 400, 900, 1500, 2100, 2700, 3300, 3900, 4400, 4700] },
  { tag: 'p4', env: 'ORN_PLAYERS=4 ORN_SEED=2 ORN_CPU=2', frames: [200, 1200, 2400, 3600, 4500] },
];

async function run(gpu, r, extra) {
  const session = `ornaments-contrast-${process.pid}-${gpu}-${r.tag}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('ornaments_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, firstCommand: `env ORN_CONTRAST_AUDIT=1 ${r.env}${extra}` }, session);
  try {
    const looks = r.frames.map((f) => ({ frame: f, shot: join(out, `${gpu}-${r.tag}${extra ? '-ctl' : ''}-${f}.png`), fields: ['orn.contrast'] }));
    const res = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: Math.max(...r.frames) + 1 }], looks }, session, { timeoutMs: 1800000 });
    const rows = [];
    for (const l of res.lookResults || []) {
      const txt = String(l.fields['orn.contrast'] || '').split('\0')[0];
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
  let judged = 0;
  const bad = [];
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
  if (judged < 20) { failed++; console.log(`FAIL ornaments contrast ${gpu}: only ${judged} texts could be judged`); }
  else if (uniq.length) { failed++; console.log(`FAIL ornaments contrast ${gpu}: ${uniq.length} text(s) under the rule of ${judged} judged:\n  ${uniq.slice(0, 30).join('\n  ')}`); }
  else console.log(`ok   ornaments contrast ${gpu}: ${judged} texts judged, every one at the rule or better`);
}
{
  const rows = (await run('gl', { tag: 'p1', env: 'ORN_PLAYERS=1 ORN_SEED=3 ORN_CPU=2', frames: [100, 900, 2100, 4700] }, ' ORN_TEXT_PLAIN=1')).filter((m) => !m.skip);
  const low = rows.filter((m) => !m.ok);
  if (low.length) console.log(`ok   control (words with no outline) fails as it must: ${low.slice(0, 3).map((m) => `"${m.text}" ${m.ratio.toFixed(2)}:1`).join(', ')}`);
  else { failed++; console.log(`FAIL control: words with no outline passed (${rows.length} texts judged)`); }
}
process.exit(failed ? 1 : 0);
