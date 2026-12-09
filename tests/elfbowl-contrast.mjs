#!/usr/bin/env node
// elfbowl's text contrast: every text the game draws (the score cards and the bowler's sheet, the turn card, the setup
// card, the prompts and help lines, the power meter and its cheer, the STRIKE! / SPARE! banners, the results, the title's how-to page) reads against
// what it sits on, measured on real frames through romdev: 4.5:1, or 3:1 for large text (42 px and up at 1080 lines).
//
// With ELFBOWL_CONTRAST_AUDIT=1 the HUD notes each text it draws (games/elfbowl/src/hud.c, the debug field
// eb.contrast: box, colour, outline, size, line). At each moment below the check screenshots the frame and reads the
// field without stepping; tests/lib/contrast.mjs finds each text's ground in the frame and its ratio. The moments: the
// title's how-to page, the setup card, a turn card, a person aiming, a computer's ball rolling, the crash, the STRIKE!
// banner (a seeded game played to its first strike) and the results (a short game played to its end). Every moment must judge at least one text (a check that sees
// nothing fails), and the banners and cards named must have been judged somewhere.
//
// Control: ELFBOWL_CONTRAST_CONTROL=1 (the cards inked in a pale tan on their cream) must fail. On GL and WebGPU.
// The shell's own menus (the title's list, the join screen, pause, settings) are the engine's text, not this
// audit's: looked at by eye from the same run's pictures (out/elfbowl-contrast/<gpu>/).
//
//   node tests/elfbowl-contrast.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';
import { measureFrame } from './lib/contrast.mjs';

// [name, environment, frames to look at]: the same moments the launcher art shows (tools/make-art.sh), and more
const RUNS = [
  ['title', '', [150, 260]], // the title (the shell's own list: pictures kept for the eye), then its how-to page
  ['setup', 'ELFBOWL_SEATS=p,c0,c2', [200]],
  ['person', 'ELFBOWL_SEATS=p,c1 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5', [60, 240]],
  ['match', 'ELFBOWL_SEATS=c2,c1 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5', [20, 110, 170, 260, 380, 400, 430, 560, 700]], // 110: the computer holds the power meter, 170: its release cheered
  ['strike', 'ELFBOWL_SEATS=c2 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=10', [20, 50]], // frames after the first strike is counted: its banner
  ['solo', 'ELFBOWL_SEATS=c2 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5', [60, 240]], // frames after the game ends: the results
];

function decode(v) {
  let s = v;
  if (v && typeof v === 'object' && !Array.isArray(v)) s = v.value ?? v.text ?? v.decoded ?? v.string ?? (v.hex ? Buffer.from(v.hex, 'hex').toString('utf8') : JSON.stringify(v));
  if (Array.isArray(s)) s = Buffer.from(s).toString('utf8');
  s = String(s);
  if (/^[0-9a-f]+$/i.test(s) && s.length % 2 === 0) s = Buffer.from(s, 'hex').toString('utf8');
  const z = s.indexOf('\0');
  s = z >= 0 ? s.slice(0, z) : s;
  return s.trim() ? JSON.parse(s) : { texts: [] }; // nothing drawn by the game yet (the shell's title)
}

async function check(gpu, control, dir) {
  const found = new Map(), judgedTexts = new Set(), empty = [];
  let judged = 0, minRatio = Infinity, minAt = '';
  for (const [name, env, frames] of RUNS) {
    if (control && name !== 'setup' && name !== 'match') continue; // the control: the cards of two moments are enough to fail
    const h = await openCart('elfbowl', { gpu, seed: 3, tag: `contrast-${name}`, load: { firstCommand: `env ELFBOWL_CONTRAST_AUDIT=1 ${control ? 'ELFBOWL_CONTRAST_CONTROL=1 ' : ''}${env}` } });
    try {
      let at = 0;
      if (name === 'strike') await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 20000 }], fields: ['game.strikes'], stopWhen: { field: 'game.strikes', atLeast: 1 } }, h.session, { timeoutMs: 1800000 });
      if (name === 'solo') await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 12000 }], fields: ['game.done'], stopWhen: { field: 'game.done', atLeast: 1 } }, h.session, { timeoutMs: 1800000 });
      for (const f of frames) {
        if (name === 'title' && at === 150) {
          // to the how-to page as a player would: Down to the item under Play, then accept
          const steps = [{ input: { ports: [{ down: true }] }, frames: 4 }, { input: { ports: [{}] }, frames: 30 }, { input: { ports: [{ south: true }] }, frames: 4 }];
          await call('input', { op: 'sequence', steps: [...steps, { input: { ports: [{}] }, frames: f - at - 38 }] }, h.session);
        } else await call('frame', { op: 'step', frames: f - at }, h.session, { timeoutMs: 1800000 });
        at = f;
        const png = join(dir, `${control ? 'control-' : ''}${name}-f${f}.png`);
        await h.shot(png);
        const r = await call('wasm', { op: 'read', name: 'eb.contrast' }, h.session);
        const audit = decode(r && (r.value ?? r.decoded ?? r.text ?? r));
        const rows = measureFrame(readPng(png), audit);
        let here = 0;
        for (const row of rows) {
          if (row.skip) continue;
          here++, judged++, judgedTexts.add(row.text);
          if (row.ratio < minRatio) minRatio = row.ratio, minAt = `"${row.text}" (${row.at}) ${row.fill} on ${row.ground}`;
          const key = `${row.at}|${row.fill}|${row.ground}`;
          if (!row.ok && (!found.has(key) || found.get(key).ratio > row.ratio)) found.set(key, { ...row, frame: `${name}@${f}` });
        }
        if (!here && !(name === 'title' && f === 150)) empty.push(`${name}@${f}`);
      }
    } finally { await h.close(); }
  }
  return { fails: [...found.values()].sort((a, b) => a.ratio - b.ratio), judged, judgedTexts, empty, minRatio, minAt };
}

let failed = 0;
for (const gpu of gpusArg()) {
  const dir = join(ROOT, 'out/elfbowl-contrast', gpu);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  const a = await check(gpu, false, dir);
  writeFileSync(join(dir, 'findings.json'), JSON.stringify({ ...a, judgedTexts: [...a.judgedTexts] }, null, 1));
  const bad = [];
  if (a.empty.length) bad.push(`no text judged at ${a.empty.join(', ')}`);
  for (const want of ['STRIKE!', 'Red', 'Bowl!', 'Get ready!', 'HOW TO PLAY', 'Power', 'Great!']) if (!a.judgedTexts.has(want)) bad.push(`"${want}" never judged`);
  if (a.fails.length) bad.push(`${a.fails.length} text colour(s) under the rule:\n` + a.fails.map((r) => `     ${r.ratio.toFixed(2)}:1 < ${r.need} "${r.text}" ${r.fill} on ${r.ground}${r.outlined ? ' (outline)' : ''} ${r.px.toFixed(0)} px at ${r.at}, ${r.frame}`).join('\n'));
  if (bad.length) failed++, console.log(`FAIL elfbowl-contrast [${gpu}]: ${a.judged} judged; ${bad.join('; ')}`);
  else console.log(`ok   elfbowl-contrast [${gpu}]: ${a.judged} texts judged (${a.judgedTexts.size} different), lowest ${a.minRatio.toFixed(2)}:1, ${a.minAt}`);
  const c = await check(gpu, true, dir);
  if (c.fails.length) console.log(`ok   elfbowl-contrast [${gpu}] control fails as it must: ${c.fails.length} text colour(s) under the rule, e.g. ${c.fails[0].ratio.toFixed(2)}:1 "${c.fails[0].text}" ${c.fails[0].fill} on ${c.fails[0].ground}`);
  else failed++, console.log(`FAIL elfbowl-contrast [${gpu}] control: the pale card ink passed (${c.judged} judged)`);
}
process.exit(failed ? 1 : 0);
