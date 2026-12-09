#!/usr/bin/env node
// elfbowl's scoring, the order of balls and the order of bowlers, against a scorer written here from the rules of
// ten-pin bowling (not from the game's code), for games of 5 frames (the short game) and 10.
//
// Checking the cart's score against the cart's score proves nothing, so this file keeps its own scorer, and that scorer is
// checked against canonical games (300, 150, 0, 90, the classic worked sheet, the last frame's fill balls) before it judges
// anything. Then the C rules (games/elfbowl/tools/rules_check.c over src/rules.c) score the canonical games, 2000 random
// games of each length played ball by ball and 300 unfinished ones, and every total, frame total and sheet mark must
// match. Then 300 random matches of 2 to 4 players: each player bowls a whole frame before the lane passes, round the
// table, and each player's total is the oracle's.
//
// Control: elfbowl_rules_check_broken (a strike's bonus forgets its second ball) must fail.
//
// THE THROW's rules too (games/elfbowl/tools/shot_check.c over src/shot.c): the power meter climbs from its floor to full
// in BW_POWER_RISE s and back, and the power let go at is what it showed, so a quick release throws a weak ball and a
// release near the top a strong one (40%+ faster), a tap still throws (the floor; the helper's floor is firmer), the
// sweet band is near the top; the nudge winds spin no further than a full curve and stops at its budget; the bend goes
// the way it is wound. Control: elfbowl_shot_check_broken (the release ignores the meter) must fail.
//
//   node tests/elfbowl-rules.mjs [--bin <dir with elfbowl_rules_check>]
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, statSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { oracle } from './lib/bowling-oracle.mjs';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..');

function findBin(name, tool = 'rules_check', src = 'rules.c', broken = 'ELFBOWL_RULES_BROKEN') {
  const i = process.argv.indexOf('--bin');
  if (i > 0) return join(process.argv[i + 1], name);
  const walk = (d, depth) => {
    if (depth > 4 || !existsSync(d)) return null;
    for (const e of readdirSync(d)) {
      const p = join(d, e);
      if (e === name && statSync(p).isFile()) return p;
      if (statSync(p).isDirectory()) { const r = walk(p, depth + 1); if (r) return r; }
    }
    return null;
  };
  const r = walk(join(ROOT, 'build/native/games/elfbowl'), 0);
  if (r) return r;
  // no native build (CI runs the rules before any build): the rules alone, compiled here with the system's C compiler
  const out = join(ROOT, 'out/elfbowl-rules'), bin = join(out, name), G = join(ROOT, 'games/elfbowl');
  mkdirSync(out, { recursive: true });
  execFileSync(process.env.CC || 'cc', ['-O2', '-std=c11', ...(name.endsWith('_broken') ? [`-D${broken}=1`] : []), '-o', bin, join(G, `tools/${tool}.c`), join(G, `src/${src}`), '-lm'], { stdio: 'inherit' });
  return bin;
}

function randomGame(rand, nf) {
  const rolls = [];
  const pick = (n) => { const r = rand(); if (r < 0.25) return n; if (r < 0.35) return 0; return Math.floor(rand() * (n + 1)); };
  for (let f = 0; f < nf; f++) {
    const a = pick(10);
    rolls.push(a);
    if (f < nf - 1) { if (a < 10) rolls.push(pick(10 - a)); } else {
      const b = pick(a === 10 ? 10 : 10 - a);
      rolls.push(b);
      if (a === 10) rolls.push(pick(b === 10 ? 10 : 10 - b));
      else if (a + b === 10) rolls.push(pick(10));
    }
  }
  return rolls;
}

function mulberry(seed) {
  return () => {
    seed |= 0; seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

// ── the oracle against the canonical games first ───────────────────────
const CANON = [
  { name: 'perfect game', nf: 10, rolls: Array(12).fill(10), total: 300 },
  { name: 'all fives (spares)', nf: 10, rolls: Array(21).fill(5), total: 150 },
  { name: 'gutter game', nf: 10, rolls: Array(20).fill(0), total: 0 },
  { name: 'nine and a miss', nf: 10, rolls: Array(10).fill([9, 0]).flat(), total: 90 },
  { name: 'worked sheet', nf: 10, rolls: [10, 7, 3, 9, 0, 10, 0, 8, 8, 2, 0, 6, 10, 10, 10, 8, 1], total: 167,
    frames: [20, 39, 48, 66, 74, 84, 90, 120, 148, 167] },
  { name: 'strike then short in the tenth', nf: 10, rolls: [...Array(18).fill(0), 10, 5, 3], total: 18 },
  { name: 'strike, miss, spare in the tenth', nf: 10, rolls: [...Array(18).fill(0), 10, 0, 10], total: 20, last: ['X', '-', '/'] },
  { name: 'spare then strike in the tenth', nf: 10, rolls: [...Array(18).fill(0), 7, 3, 10], total: 20, last: ['7', '/', 'X'] },
  // the short game: five frames, the fifth with the fill balls; a perfect short game is 7 strikes and 150
  { name: 'perfect short game', nf: 5, rolls: Array(7).fill(10), total: 150 },
  { name: 'short all fives', nf: 5, rolls: Array(11).fill(5), total: 75 },
  { name: 'short worked sheet', nf: 5, rolls: [10, 7, 3, 9, 0, 10, 0, 8], total: 74, frames: [20, 39, 48, 66, 74] },
  { name: 'short: spare then strike in the fifth', nf: 5, rolls: [...Array(8).fill(0), 7, 3, 10], total: 20, last: ['7', '/', 'X'] },
];
const fails = [];
for (const c of CANON) {
  const o = oracle(c.rolls, c.nf);
  if (o.total !== c.total) fails.push(`oracle: ${c.name}: ${o.total}, the rules say ${c.total}`);
  if (c.frames && o.frames.slice(0, c.frames.length).join() !== c.frames.join()) fails.push(`oracle: ${c.name}: frames ${o.frames}, expected ${c.frames}`);
  if (c.last && o.marks[c.nf - 1].join() !== c.last.join()) fails.push(`oracle: ${c.name}: last frame ${o.marks[c.nf - 1]}, expected ${c.last}`);
}
if (fails.length) {
  console.error('the oracle itself is wrong; nothing below would mean anything:\n  ' + fails.join('\n  '));
  process.exit(1);
}

function runC(bin, lines) {
  return execFileSync(bin, { input: lines.join('\n') + '\n', encoding: 'utf8', maxBuffer: 1 << 28 }).trim().split('\n');
}
function parseGame(line) {
  const t = line.split(' '), at = (k) => t.indexOf(k);
  return {
    total: +t[at('score') + 1],
    frames: t.slice(at('frames') + 1, at('frames') + 11).map(Number),
    marks: t[at('marks') + 1].split('|').map((s) => (s === '_' ? '' : s)),
    sheet: t.slice(at('sheet') + 1, at('sheet') + 11).map(Number),
    played: +t[at('played') + 1],
    done: +t[at('done') + 1],
  };
}

function judge(bin) {
  const rand = mulberry(20261208);
  const games = CANON.map((c) => ({ nf: c.nf, rolls: c.rolls, complete: true }));
  for (const nf of [5, 10]) {
    for (let k = 0; k < 2000; k++) games.push({ nf, rolls: randomGame(rand, nf), complete: true });
    for (let k = 0; k < 300; k++) { const g = randomGame(rand, nf); games.push({ nf, rolls: g.slice(0, 1 + Math.floor(rand() * (g.length - 1))), complete: false }); }
  }
  const res = runC(bin, games.map((g) => `F${g.nf} ${g.rolls.join(' ')}`)).map(parseGame);
  const bad = [];
  res.forEach((r, k) => {
    const { nf, rolls, complete } = games[k];
    const o = oracle(rolls, nf);
    const id = `game ${k} (${nf} frames) [${rolls.join(' ')}]`;
    if (r.played !== rolls.length) bad.push(`${id}: the game took ${r.played} balls of ${rolls.length}`);
    if (complete && !r.done) bad.push(`${id}: the game did not end`);
    if (!complete && r.done) bad.push(`${id}: the game ended early`);
    if (r.total !== o.total) bad.push(`${id}: total ${r.total}, oracle ${o.total}`);
    if (r.frames.join() !== o.frames.join()) bad.push(`${id}: frames ${r.frames}, oracle ${o.frames}`);
    if (r.sheet.join() !== o.frames.join()) bad.push(`${id}: sheet totals ${r.sheet}, oracle ${o.frames}`);
    if (r.marks.join('|') !== o.marks.flat().join('|')) bad.push(`${id}: marks ${r.marks.join('|')}, oracle ${o.marks.flat().join('|')}`);
  });
  // matches: 2..4 players, each bowls a whole frame before the lane passes, round the table
  const matches = [];
  for (let k = 0; k < 300; k++) {
    const players = 2 + (k % 3), nf = k % 2 ? 5 : 10;
    matches.push({ players, nf, games: Array.from({ length: players }, () => randomGame(rand, nf)) });
  }
  const mres = runC(bin, matches.map((m) => `M${m.players} F${m.nf} ${m.games.map((g) => g.join(' ')).join('|')}`));
  mres.forEach((line, k) => {
    const m = matches[k], t = line.split(' ');
    const order = t.slice(1, t.indexOf('totals')).map(Number);
    const totals = t.slice(t.indexOf('totals') + 1, t.indexOf('done')).map(Number);
    const want = [];
    const os = m.games.map((g) => oracle(g, m.nf));
    for (let f = 0; f < m.nf; f++) for (let p = 0; p < m.players; p++) for (let b = 0; b < os[p].balls[f]; b++) want.push(p);
    const id = `match ${k} (${m.players} players, ${m.nf} frames)`;
    if (order.join() !== want.join()) bad.push(`${id}: bowlers ${order.join('')}, the rules say ${want.join('')}`);
    if (totals.join() !== os.map((o) => o.total).join()) bad.push(`${id}: totals ${totals}, oracle ${os.map((o) => o.total)}`);
    if (t[t.indexOf('done') + 1] !== '1') bad.push(`${id}: the match did not end`);
  });
  return { bad, n: res.length, nm: mres.length };
}

const good = judge(findBin('elfbowl_rules_check'));
const control = judge(findBin('elfbowl_rules_check_broken'));
let ok = true;
if (good.bad.length) {
  ok = false;
  console.error(`FAIL: ${good.bad.length} disagreements with the oracle:\n  ` + good.bad.slice(0, 12).join('\n  '));
} else console.log(`ok: ${good.n} games (${CANON.length} canonical, 2000 random and 300 unfinished of 5 and of 10 frames) and ${good.nm} matches of 2-4 players score and pass the lane as the oracle does`);
if (!control.bad.length) {
  ok = false;
  console.error('FAIL: the control (a strike forgets its second bonus ball) passed: this check cannot see a scoring bug');
} else console.log(`ok: the control fails as it must (${control.bad.length} disagreements)`);

// ── the throw ─────────────────────────────────────────────────────────
function throwRules(bin) {
  const L = execFileSync(bin, { encoding: 'utf8' }).trim().split('\n').map((l) => JSON.parse(l));
  const bad = [], pw = (h) => L.filter((l) => l.kind === 'power' && l.helper === h);
  for (const h of [0, 1]) {
    const p = pw(h), floor = h ? 0.6 : 0.3, at = (fr) => p.find((l) => l.frames === fr);
    if (p.length < 8) { bad.push(`helper ${h}: ${p.length} power rows`); continue; }
    for (const l of p) if (Math.abs(l.power - l.fill) > 1e-3) bad.push(`helper ${h}, held ${l.frames} frames: let go at ${l.power}, the meter showed ${l.fill}`);
    const tap = at(1), weak = at(15), strong = at(60), over = at(100);
    if (!tap.goes || Math.abs(tap.power - floor) > 0.02) bad.push(`helper ${h}: a tap threw ${tap.power} (goes ${tap.goes}), the floor is ${floor}`);
    if (!(strong.speed >= weak.speed * 1.4)) bad.push(`helper ${h}: held a second ${strong.speed} px/s against a quarter second ${weak.speed}: the release must set the power`);
    if (!(at(63).power > 0.97)) bad.push(`helper ${h}: held its rise the meter reached ${at(63).power}, not full`);
    if (!(over.power < strong.power - 0.2)) bad.push(`helper ${h}: held on past full the meter did not come back down (${over.power})`);
    for (let k = 1; k < p.length; k++) if (p[k].frames <= 63 && p[k].power < p[k - 1].power) bad.push(`helper ${h}: the meter fell on its way up at ${p[k].frames} frames`);
    const sweet = p.filter((l) => l.sweet);
    if (!sweet.length || sweet.some((l) => l.power < 0.75)) bad.push(`helper ${h}: the sweet band at ${sweet.map((l) => l.power)}`);
  }
  const n = L.filter((l) => l.kind === 'nudge');
  if (n.length !== 3 || Math.abs(n[0].curve - 1) > 1e-3 || Math.abs(n[1].curve - 0.5) > 1e-3 || Math.abs(n[2].curve - 0.5) > 1e-3 || Math.abs(n[2].used - 1.5) > 1e-3)
    bad.push(`the nudge: ${JSON.stringify(n)} (want a full curve right, then half back with the budget of 1.5 spent, then nothing)`);
  const b = L.filter((l) => l.kind === 'bend');
  const bx = (c) => (b.find((l) => l.curve === c) || {}).x;
  if (!(bx(0) === 0 && bx(1) < -100 && bx(-1) > 100 && Math.abs(bx(0.5) * 2 - bx(1)) < 1)) bad.push(`the bend: ${JSON.stringify(b)} (+ spin bends toward -x, in proportion)`);
  return { bad, n: L.length };
}
const tg = throwRules(findBin('elfbowl_shot_check', 'shot_check', 'shot.c', 'ELFBOWL_SHOT_BROKEN'));
const tc = throwRules(findBin('elfbowl_shot_check_broken', 'shot_check', 'shot.c', 'ELFBOWL_SHOT_BROKEN'));
if (tg.bad.length) ok = false, console.error(`FAIL the throw:\n  ${tg.bad.join('\n  ')}`);
else console.log(`ok: the throw: the power let go at is the meter's, a quarter-second release throws far softer than a full one, a tap throws the floor, the meter turns back down past full; the nudge stops at a full curve and its budget`);
if (!tc.bad.length) ok = false, console.error('FAIL: the throw control (the release ignores the meter) passed');
else console.log(`ok: the throw control fails as it must (${tc.bad.length} problems, e.g. ${tc.bad[0]})`);
process.exit(ok ? 0 : 1);
