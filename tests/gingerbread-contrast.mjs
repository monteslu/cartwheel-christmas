// Gingerbread Builders' text contrast on its own frames through romdev: every word the game draws (the panels, the
// clock, the prompts, the words that pop up, the round card, the countdown, the judges' word, the awards and the
// winner's line) holds 4.5:1 against what it sits on, 3:1 from 42 px at 1080 lines. The game notes each text it draws
// (GB_CONTRAST_AUDIT=1: the debug field gb.contrast, its box, colour, outline and size) and the frame of that very look
// says what is behind it (tests/lib/contrast.mjs). One person in a Contest round from the card to the podium, four people,
// three Together; GL and WebGPU. The control draws the panels' names with no outline (GB_TEXT_OLD=1): it must fail.
//
//   node tests/gingerbread-contrast.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { measureFrame } from './lib/contrast.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'gingerbread-contrast', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const out = join(ROOT, 'out/gingerbread-contrast');
mkdirSync(out, { recursive: true });
const RUNS = [
  { tag: 'p1', env: 'GB_PLAYERS=1 GB_MODE=0 GB_SEED=3 GB_ROUNDS=1', play: [100, 300, 700, 1500, 3000, 4500], after: true },
  { tag: 'p4', env: 'GB_PLAYERS=4 GB_MODE=0 GB_SEED=2 GB_ROUNDS=1 GB_ROUND=2', play: [300, 900, 2000, 3500], after: false },
  { tag: 't3', env: 'GB_PLAYERS=3 GB_MODE=1 GB_SEED=6 GB_ROUNDS=1', play: [400, 1500, 3000], after: true },
];

async function looks(session, gpu, tag, frames) {
  const res = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: Math.max(...frames) + 1 }],
    looks: frames.map((f) => ({ frame: f, shot: join(out, `${gpu}-${tag}-${f}.png`), fields: ['gb.contrast'] })) }, session, { timeoutMs: 1800000 });
  return res.lookResults || [];
}
async function run(gpu, r, extra) {
  const session = `gingerbread-contrast-${process.pid}-${gpu}-${r.tag}${extra ? '-ctl' : ''}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('gingerbread_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, firstCommand: `env GB_CONTRAST_AUDIT=1 ${r.env}${extra}` }, session);
  try {
    let all = await looks(session, gpu, r.tag + (extra ? '-ctl' : ''), r.play);
    if (r.after) {
      // the judges, then the podium: stepped to each, then looked at
      for (const [ph, at] of [[3, [60, 260, 520]], [4, [90, 300]]]) {
        await call('frame', { op: 'step', frames: 20000, stopWhen: { field: 'gb.phase', equals: ph } }, session, { timeoutMs: 1800000 });
        all = all.concat(await looks(session, gpu, `${r.tag}-ph${ph}`, at));
      }
    }
    const rows = [];
    for (const l of all) {
      const txt = String(l.fields['gb.contrast'] || '').split('\0')[0];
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
  if (!judged) { failed++; console.log(`FAIL gingerbread contrast ${gpu}: no text could be judged`); }
  else if (uniq.length) { failed++; console.log(`FAIL gingerbread contrast ${gpu}: ${uniq.length} text(s) under the rule of ${judged} judged:\n  ${uniq.slice(0, 30).join('\n  ')}`); }
  else console.log(`ok   gingerbread contrast ${gpu}: ${judged} texts judged, every one at the rule or better`);
}
{
  const r = { tag: 'p1', env: 'GB_PLAYERS=4 GB_MODE=0 GB_SEED=3 GB_ROUNDS=1', play: [700, 1500], after: false };
  const rows = (await run('gl', r, ' GB_TEXT_OLD=1')).filter((m) => !m.skip);
  const names = rows.filter((m) => !m.ok);
  if (names.length) console.log(`ok   control (names with no outline) fails as it must: ${names.slice(0, 3).map((m) => `"${m.text}" ${m.ratio.toFixed(2)}:1`).join(', ')}`);
  else { failed++; console.log(`FAIL control: the outline-less names passed (${rows.length} texts judged)`); }
}
process.exit(failed ? 1 : 0);
