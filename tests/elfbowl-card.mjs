#!/usr/bin/env node
// elfbowl's score card, played through romdev: whole games of ten frames, and what the card shows at the end against
// the scorer written from the rules (tests/lib/bowling-oracle.mjs, itself checked by tests/elfbowl-rules.mjs).
//
// Two computer bowlers (Hard and Easy, for strikes and spares) play a full game of 10 frames on a fixed seed. At the
// results the card beside each bowler's row is read as drawn (the debug field card.text: every box and every frame's
// total, the strings on screen) with the balls the game kept (game.rolls0, game.rolls1). Every frame's boxes and total
// must be the reference's, all ten frames shown with the tenth's fill balls, every total known, the results' total the
// reference's, and the games must hold a strike and a spare between them. --shots keeps the results frame and a frame
// of each bowler's card in play in out/elfbowl-card/<gpu>/.
//
// Control: ELFBOWL_SCORE_BROKEN=1 (a strike's bonus forgets its second ball) must fail. On GL and WebGPU.
//
//   node tests/elfbowl-card.mjs [--gpu gl|webgpu|gl,webgpu] [--shots] [--no-control | --control-only]
//   (two whole games a run: on a slow GPU lane run the game and its control in separate GPU-lock holds)
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { oracle } from './lib/bowling-oracle.mjs';

const ENV = 'ELFBOWL_SEATS=c2,c0 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=10';
const text = (v) => {
  let s = v && typeof v === 'object' ? (v.value ?? v.text ?? (v.hex ? Buffer.from(v.hex, 'hex').toString('utf8') : '')) : v;
  s = String(s);
  const z = s.indexOf('\0');
  return z >= 0 ? s.slice(0, z) : s;
};

async function play(gpu, control, dir) {
  const h = await openCart('elfbowl', { gpu, seed: 7, tag: `card${control ? '-ctl' : ''}`, load: { firstCommand: `env ${ENV}${control ? ' ELFBOWL_SCORE_BROKEN=1' : ''}` } });
  try {
    await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 40000 }], fields: ['game.done'], stopWhen: { field: 'game.done', equals: 1 } }, h.session, { timeoutMs: 3600000 });
    // the results slide in, each row a moment after the one above
    await call('frame', { op: 'step', frames: 150, ...(dir ? { looks: [{ frame: 150, shot: join(dir, `${control ? 'control-' : ''}results.png`) }] } : {}) }, h.session);
    const card = JSON.parse(text(await call('wasm', { op: 'read', name: 'card.text' }, h.session)));
    const f = {};
    for (const n of ['game.rolls0', 'game.rolls1', 'game.nrolls', 'game.totals', 'game.done']) {
      const r = await call('wasm', { op: 'read', name: n }, h.session);
      f[n] = r.values ?? r.value;
    }
    return { card, f };
  } finally { await h.close(); }
}

function judge({ card, f }) {
  const bad = [];
  let strikes = 0, spares = 0;
  for (let p = 0; p < 2; p++) {
    const rolls = f[`game.rolls${p}`].slice(0, f['game.nrolls'][p]);
    const o = oracle(rolls, 10);
    const sh = (card.sheets || []).find((s) => s.seat === p);
    if (!sh) { bad.push(`bowler ${p + 1}: no card drawn at the results`); continue; }
    if (sh.frames.length !== 10) bad.push(`bowler ${p + 1}: ${sh.frames.length} frames on the card`);
    if (o.balls.length !== 10 || o.frames[9] < 0) bad.push(`bowler ${p + 1}: the game kept ${rolls.length} balls, not a finished game of ten frames (${rolls.join(' ')})`);
    for (let k = 0; k < 10; k++) {
      const drawn = sh.frames[k] || ['', '', '', ''];
      const want = [...o.marks[k], o.frames[k] >= 0 ? String(o.frames[k]) : ''];
      if (drawn.join('|') !== want.join('|')) bad.push(`bowler ${p + 1} frame ${k + 1}: the card shows [${drawn.join(' ')}], the rules say [${want.join(' ')}] (balls ${rolls.join(' ')})`);
      strikes += want.slice(0, 3).filter((m) => m === 'X').length;
      spares += want.slice(0, 3).filter((m) => m === '/').length;
    }
    if (f['game.totals'][p] !== o.total) bad.push(`bowler ${p + 1}: the results say ${f['game.totals'][p]}, the rules ${o.total}`);
  }
  if (!strikes) bad.push('no strike in the games (the check would not see a strike scored)');
  if (!spares) bad.push('no spare in the games');
  return { bad, strikes, spares, totals: f['game.totals'].slice(0, 2) };
}

let failed = 0;
const shots = process.argv.includes('--shots');
for (const gpu of gpusArg()) {
  const dir = join(ROOT, 'out/elfbowl-card', gpu);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  if (!process.argv.includes('--control-only')) {
  const a = judge(await play(gpu, false, shots ? dir : null));
  if (a.bad.length) failed++, console.log(`FAIL elfbowl-card [${gpu}]: ${a.bad.join('; ')}`);
  else console.log(`ok   elfbowl-card [${gpu}]: two games of ten frames, ${a.strikes} strikes and ${a.spares} spares, totals ${a.totals.join(' and ')}: every frame of both cards is the rules'`);
  }
  if (process.argv.includes('--no-control')) continue;
  const c = judge(await play(gpu, true, null));
  if (c.bad.length) console.log(`ok   elfbowl-card [${gpu}] control fails as it must: ${c.bad.slice(0, 2).join('; ')}`);
  else failed++, console.log(`FAIL elfbowl-card [${gpu}] control: the broken scoring passed`);
}
process.exit(failed ? 1 : 0);
