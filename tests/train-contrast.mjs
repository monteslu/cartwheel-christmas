// Tinsel Tracks' text contrast on its own frames through romdev: every word the game draws (the track count, the
// countdown, the words that pop up, the prompts, the round's end and the award pills) holds 4.5:1 against what it sits
// on, 3:1 from 42 px at 1080 lines. The game notes each text it draws (TRAIN_CONTRAST_AUDIT=1: the debug field
// train.contrast) and the frame of that very look says what is behind it (tests/lib/contrast.mjs). One person on the
// Snowy Meadow from the countdown through the round's end; four on the North Pole at sunset; GL and WebGPU. The control
// draws the award pills pale (TRAIN_PILL_OLD=1): it must fail.
//
//   node tests/train-contrast.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/train-contrast]
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { measureFrame } from './lib/contrast.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'train-contrast', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const out = resolve(ROOT, argv.includes('--out') ? argv[argv.indexOf('--out') + 1] : 'out/train-contrast');
mkdirSync(out, { recursive: true });
const RUNS = [
  { tag: 's0p1', env: 'TRAIN_LEVEL=0 TRAIN_PLAYERS=1 TRAIN_SEED=3', frames: [60, 150, 250, 400, 900, 1500, 2100, 2700, 3300, 3500, 3600, 3700] },
  { tag: 's5p4', env: 'TRAIN_LEVEL=5 TRAIN_PLAYERS=4 TRAIN_SEED=2', frames: [200, 1200, 2400, 3600] },
];

async function run(gpu, r, extra) {
  const session = `train-contrast-${process.pid}-${gpu}-${r.tag}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('train_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, firstCommand: `env TRAIN_CONTRAST_AUDIT=1 ${r.env}${extra}` }, session);
  try {
    const looks = r.frames.map((f) => ({ frame: f, shot: join(out, `${gpu}-${r.tag}${extra ? '-ctl' : ''}-${f}.png`), fields: ['train.contrast'] }));
    const res = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: Math.max(...r.frames) + 1 }], looks }, session, { timeoutMs: 1800000 });
    const rows = [];
    for (const l of res.lookResults || []) {
      const txt = String(l.fields['train.contrast'] || '').split('\0')[0]; // (the field holds this frame's JSON, then a zero)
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
  if (!judged) { failed++; console.log(`FAIL train contrast ${gpu}: no text could be judged`); }
  else if (uniq.length) { failed++; console.log(`FAIL train contrast ${gpu}: ${uniq.length} text(s) under the rule of ${judged} judged:\n  ${uniq.slice(0, 30).join('\n  ')}`); }
  else console.log(`ok   train contrast ${gpu}: ${judged} texts judged, every one at the rule or better`);
}
// the control: the award pills as they were
{
  const r = { tag: 's0p1', env: 'TRAIN_LEVEL=0 TRAIN_PLAYERS=1 TRAIN_SEED=3', frames: [3600, 3700] };
  const rows = (await run('gl', r, ' TRAIN_PILL_OLD=1')).filter((m) => !m.skip);
  const pills = rows.filter((m) => !m.ok);
  if (pills.length) console.log(`ok   control (the old award pills) fails as it must: ${pills.slice(0, 3).map((m) => `"${m.text}" ${m.ratio.toFixed(2)}:1`).join(', ')}`);
  else { failed++; console.log(`FAIL control: the old award pills passed (${rows.length} texts judged)`); }
}
process.exit(failed ? 1 : 0);
