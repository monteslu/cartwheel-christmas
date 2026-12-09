// Elf Toyworks' text contrast on its own frames through romdev: every word the HUD draws (the score, the clock, the
// countdown, the button bubbles, the CPU tags, the end banner, the results) holds 4.5:1 against what it sits on, 3:1
// from 42 px at 1080 lines. The game notes each text it draws (the debug field hud.contrast: its box, colour, outline
// and size) and the frame of that very look says what is behind it (tests/lib/contrast.mjs). A night on each layout
// with people and computer elves, through the results; GL and WebGPU. The control draws every word a dusky mid tone with no
// outline (WS_LOW_CONTRAST=1): it must fail.
//
//   node tests/workshop-contrast.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/workshop-contrast]
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { measureFrame } from './lib/contrast.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'workshop-contrast', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const out = resolve(ROOT, argv.includes('--out') ? argv[argv.indexOf('--out') + 1] : 'out/workshop-contrast');
mkdirSync(out, { recursive: true });
const RUNS = [
  { tag: "n1", env: "WS_SEATS=c1,c2 WS_NIGHT=1 WS_SEED=3 WS_SECS=40", frames: [150, 300, 700, 1500, 2400, 2800, 2900, 3200] },
  { tag: "n3", env: "WS_SEATS=c0,c1,c2,c1 WS_NIGHT=3 WS_SEED=2 WS_SECS=40", frames: [250, 1200, 2000, 2650, 2950] },
];

async function run(gpu, r, extra) {
  const session = `workshop-contrast-${process.pid}-${gpu}-${r.tag}`;
  await call('loadMedia', { platform: 'wasmcart', path: cartPath('workshop_auto'), gpuPower: 'low-power', wgpu: gpu === 'webgpu', deterministicSeed: 1, firstCommand: `env ${r.env}${extra}` }, session);
  try {
    const looks = r.frames.map((f) => ({ frame: f, shot: join(out, `${gpu}-${r.tag}${extra ? '-ctl' : ''}-${f}.png`), fields: ['hud.contrast'] }));
    const res = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: Math.max(...r.frames) + 1 }], looks }, session, { timeoutMs: 1800000 });
    const rows = [];
    for (const l of res.lookResults || []) {
      const txt = String(l.fields['hud.contrast'] || '').split('\0')[0]; // (the field holds this frame's JSON, then a zero)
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
  if (!judged) { failed++; console.log(`FAIL workshop contrast ${gpu}: no text could be judged`); }
  else if (uniq.length) { failed++; console.log(`FAIL workshop contrast ${gpu}: ${uniq.length} text(s) under the rule of ${judged} judged:\n  ${uniq.slice(0, 30).join('\n  ')}`); }
  else console.log(`ok   workshop contrast ${gpu}: ${judged} texts judged, every one at the rule or better`);
}
// the control: every word a dusky mid tone
{
  const r = { tag: "n1", env: "WS_SEATS=c1,c2 WS_NIGHT=1 WS_SEED=3 WS_SECS=40", frames: [700, 1500] };
  const rows = (await run('gl', r, ' WS_LOW_CONTRAST=1')).filter((m) => !m.skip);
  const pills = rows.filter((m) => !m.ok);
  if (pills.length) console.log(`ok   control (every word a dusky mid tone) fails as it must: ${pills.slice(0, 3).map((m) => `"${m.text}" ${m.ratio.toFixed(2)}:1`).join(', ')}`);
  else { failed++; console.log(`FAIL control: every word a dusky mid tone passed (${rows.length} texts judged)`); }
}
process.exit(failed ? 1 : 0);
