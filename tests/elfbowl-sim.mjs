#!/usr/bin/env node
// elfbowl's alley without a window: the elves (the physics bodies sim.c builds from ELF_PROFILE) give real pin action,
// aim matters, the pinsetter leaves what stood where it stood, and the world is deterministic.
//
//   pin action  elfbowl_simcheck rolls eight full-power straight balls across the rack. The ball itself can touch three
//               or four elves; a pocket hit must take 7+, an edge hit 3+, and not every aim may strike (aim that
//               cannot miss is aim that does not matter). Control: elfbowl_simcheck_nopins (the elves pass through each
//               other) must fail the same rule.
//   pinsetter   after a ball that leaves elves standing, every standing elf is back where it stood (within 4 px), every
//               fallen one swept away; after a fresh rack all ten stand on their spots.
//   determinism two runs give the same world hash.
//
//   node tests/elfbowl-sim.mjs [--bin <dir with elfbowl_simcheck>]
import { execFileSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..');
const i = process.argv.indexOf('--bin');
const BIN = i > 0 ? process.argv[i + 1] : join(ROOT, 'build/native/games/elfbowl');
const run = (name) => {
  const p = join(BIN, name);
  if (!existsSync(p)) throw new Error(`${p}: build it (TARGETS=native scripts/build.sh ${name})`);
  return execFileSync(p, { encoding: 'utf8', maxBuffer: 1 << 26 }).trim().split('\n').filter((l) => l.startsWith('{')).map((l) => JSON.parse(l));
};

function pinAction(lines) {
  const bad = [], aims = lines.filter((l) => l.kind === 'aim');
  if (aims.length !== 8) bad.push(`${aims.length} aim rolls, expected 8`);
  for (const a of aims) {
    const pocket = Math.abs(Math.abs(a.target) - 48) < 1 || a.target === 24;
    if (pocket && a.down < 7) bad.push(`${a.label}: ${a.down} elves down, a pocket hit must take 7+`);
    if (!pocket && a.down < 3) bad.push(`${a.label}: ${a.down} elves down, any hit on the rack must take 3+`);
  }
  if (aims.length && aims.every((a) => a.down === 10)) bad.push('every aim strikes: aim would not matter');
  return bad;
}
function pinsetter(lines) {
  const bad = [];
  const dw = lines.find((l) => l.kind === 'cycle' && l.rack === 'deadwood'), nw = lines.find((l) => l.kind === 'cycle' && l.rack === 'new');
  if (!dw || !nw) return ['no pinsetter cycle reported'];
  if (dw.worst_px > 4 || dw.moved || dw.left || dw.still !== dw.stood) bad.push(`deadwood cycle: ${JSON.stringify(dw)}`);
  if (nw.spotted !== 10 || nw.standing_after !== 10) bad.push(`fresh rack: ${JSON.stringify(nw)}`);
  return bad;
}

let ok = true;
const a = run('elfbowl_simcheck'), b = run('elfbowl_simcheck');
const pa = pinAction(a), ps = pinsetter(a);
const ha = a.find((l) => l.kind === 'hash'), hb = b.find((l) => l.kind === 'hash');
if (pa.length) ok = false, console.error('FAIL pin action:\n  ' + pa.join('\n  '));
else console.log(`ok   pin action: ${a.filter((l) => l.kind === 'aim').map((l) => `${l.label} ${l.down}`).join(', ')}`);
if (ps.length) ok = false, console.error('FAIL pinsetter:\n  ' + ps.join('\n  '));
else console.log('ok   pinsetter: standing elves stay put, the deadwood goes, a fresh rack stands on its spots');
if (!ha || ha.hash !== hb.hash) ok = false, console.error(`FAIL determinism: ${ha && ha.hash} vs ${hb && hb.hash}`);
else console.log(`ok   determinism: hash ${ha.hash} twice`);
const control = pinAction(run('elfbowl_simcheck_nopins'));
if (!control.length) ok = false, console.error('FAIL control: elves that pass through each other met the pin-action rule');
else console.log(`ok   control fails as it must (elves that pass through each other: ${control.length} problems)`);
process.exit(ok ? 0 : 1);
