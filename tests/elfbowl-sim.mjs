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
//   pace        a full-power straight ball meets the rack at 1500+ px/s, within 2 s of leaving the hand. Control:
//               ELFBOWL_BALL_SPEED=1500 (the original's full power, which crawled in at about 830) must fail.
//   aim         the line on the pad (bw_shot_pad over a full push each way and a light push of the stick, a frame at a time):
//               never more than 0.2 degrees a frame, its pace never changing more than 0.03 a frame (it eases in and
//               out, no steps), the whole lane covered (+-5.5 degrees), a light push turning it slower than a full one.
//               Control: ELFBOWL_AIM_STEPPED=1 (the line jumping a degree at a time) must fail.
//   nudge       elfbowl_simcheck nudge rolls straight balls at three powers with the stick held right, left and not at
//               all for the whole roll (shot.c winds the spin, the sim bends the ball). Held either way the ball reaches
//               the rack 70+ px off the un-nudged line, on the side pressed (right on the pad is -x), and still on the
//               boards (the budget keeps it bowling: no gutter, an elf down); un-nudged it runs straight. Control:
//               ELFBOWL_NUDGE_OFF=1 (the spin wound but never reaching the ball) must fail.
//   determinism two runs give the same world hash, and the same scatter ball for ball.
//   scatter     elfbowl_simcheck scatter throws 23 balls at a fresh rack (solid balls around both pockets, full-power hooks,
//               slow balls). On every strike the elves are thrown about: one flies at least an elf's height clear of
//               the deck (its lowest point), one spins at 20+ rad/s, 8+ leave their spots by more than a pin spacing,
//               5+ reach the pit and 3+ get two pin widths of air; at least two of the solid balls strike. A slow ball
//               still topples two or more and never throws an elf its own height. Control:
//               elfbowl_simcheck_oldpins (the pin action the game first shipped: elves that tip over where they stood)
//               must fail it.
//
//   node tests/elfbowl-sim.mjs [--bin <dir with elfbowl_simcheck>]
import { execFileSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..');
const i = process.argv.indexOf('--bin');
const BIN = i > 0 ? process.argv[i + 1] : join(ROOT, 'build/native/games/elfbowl');
const run = (name, ...args) => {
  const p = join(BIN, name);
  const env = typeof args[args.length - 1] === 'object' ? args.pop() : {};
  if (!existsSync(p)) throw new Error(`${p}: build it (TARGETS=native scripts/build.sh ${name})`);
  return execFileSync(p, args, { env: { ...process.env, ...env }, encoding: 'utf8', maxBuffer: 1 << 26 }).trim().split('\n').filter((l) => l.startsWith('{')).map((l) => JSON.parse(l));
};
const PIN_H = 120, PIN_R = 19; // bowl.h

function scatter(lines) {
  const bad = [];
  const balls = lines.filter((l) => l.kind === 'scatter');
  if (balls.length !== 23) return [`${balls.length} scatter balls, expected 23`];
  const solid = balls.filter((l) => !l.label.startsWith('light')), slow = balls.filter((l) => l.label.startsWith('light'));
  const strikes = solid.filter((l) => l.down === 10);
  if (strikes.length < 2) bad.push(`${strikes.length} strikes in ${solid.length} solid balls, expected 2+`);
  for (const s of strikes) {
    const why = [];
    if (s.peak_px < PIN_H) why.push(`highest elf ${s.peak_px} px clear of the deck (< ${PIN_H})`);
    if (s.peak_w < 20) why.push(`fastest spin ${s.peak_w} rad/s (< 20)`);
    if (s.moved < 8) why.push(`${s.moved} elves left their spots (< 8)`);
    if (s.pit < 5) why.push(`${s.pit} reached the pit (< 5)`);
    if (s.flew < 3) why.push(`${s.flew} got ${2 * PIN_R} px of air (< 3)`);
    if (why.length) bad.push(`strike ${s.label}: ${why.join(', ')}`);
  }
  for (const s of slow) {
    if (s.down < 2) bad.push(`slow ball ${s.label}: ${s.down} down, a slow ball must still topple 2+`);
    if (s.peak_px >= PIN_H) bad.push(`slow ball ${s.label}: an elf ${s.peak_px} px clear, a slow ball never throws one its own height`);
  }
  return bad;
}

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
function pace(lines) {
  const s = lines.find((l) => l.kind === 'speed');
  if (!s) return ['no pace reported'];
  const bad = [];
  if (s.at_pins < 1500) bad.push(`a full ball meets the rack at ${s.at_pins} px/s (< 1500)`);
  if (s.seconds > 2) bad.push(`a full ball takes ${s.seconds} s to the rack (> 2)`);
  return bad;
}
{
  const p = run('elfbowl_simcheck', 'speed'), pb = pace(p), pc = pace(run('elfbowl_simcheck', 'speed', { ELFBOWL_BALL_SPEED: '1500' }));
  const s = p.find((l) => l.kind === 'speed');
  if (pb.length) ok = false, console.error('FAIL pace: ' + pb.join('; '));
  else console.log(`ok   pace: a full ball leaves at ${s.launch} px/s and meets the rack at ${s.at_pins} px/s after ${s.seconds} s`);
  if (!pc.length) ok = false, console.error('FAIL pace control: the original 1500 px/s ball met the rule');
  else console.log(`ok   pace control fails as it must (${pc.join('; ')})`);
}
function aim(lines) {
  const a = lines.find((l) => l.kind === 'aim');
  if (!a) return ['no aim reported'];
  const bad = [];
  if (a.step > 0.2) bad.push(`the line jumped ${a.step} degrees in a frame`);
  if (a.jerk > 0.03) bad.push(`its pace changed ${a.jerk} degrees a frame at once`);
  if (a.lo > -5.5 || a.hi < 5.5) bad.push(`it covered ${a.lo}..${a.hi} degrees`);
  if (!(a.stick > 0.002 && a.stick < a.pad * 0.6)) bad.push(`a light push turned it ${a.stick} a frame against ${a.pad}`);
  return bad;
}
{
  const l = run('elfbowl_simcheck', 'aim'), ab = aim(l), ac = aim(run('elfbowl_simcheck', 'aim', { ELFBOWL_AIM_STEPPED: '1' }));
  const a = l.find((x) => x.kind === 'aim');
  if (ab.length) ok = false, console.error('FAIL aim: ' + ab.join('; '));
  else console.log(`ok   aim: at most ${a.step} degrees a frame, pace changing at most ${a.jerk}, ${a.lo}..${a.hi} degrees, a light push ${a.stick} against ${a.pad}`);
  if (!ac.length) ok = false, console.error('FAIL aim control: the stepped line met the rule');
  else console.log(`ok   aim control fails as it must (${ac.join('; ')})`);
}
function nudge(lines) {
  const n = lines.filter((l) => l.kind === 'nudge'), bad = [];
  if (n.length !== 9) return [`${n.length} nudge rolls, expected 9`];
  for (const p of [...new Set(n.map((l) => l.power))]) {
    const at = (d) => n.find((l) => l.power === p && l.dir === d);
    const z = at(0), r = at(1), l = at(-1);
    if (Math.abs(z.x_at_pins) > 10) bad.push(`power ${p}: the un-nudged ball reached the rack ${z.x_at_pins} px off the middle`);
    for (const [s, d] of [[r, -1], [l, 1]]) {
      const off = s.x_at_pins - z.x_at_pins;
      if (!(off * d >= 70)) bad.push(`power ${p}, held ${s.dir > 0 ? 'right' : 'left'}: ${off.toFixed(0)} px off the straight line (want 70+ toward ${d < 0 ? '-x' : '+x'})`);
      if (s.gutter || !s.crossed || s.down < 1) bad.push(`power ${p}, held ${s.dir > 0 ? 'right' : 'left'}: gutter ${s.gutter}, ${s.down} down: a full nudge must stay bowling`);
    }
  }
  return bad;
}
{
  const l = run('elfbowl_simcheck', 'nudge'), nb = nudge(l), nc = nudge(run('elfbowl_simcheck', 'nudge', { ELFBOWL_NUDGE_OFF: '1' }));
  if (nb.length) ok = false, console.error('FAIL nudge:\n  ' + nb.join('\n  '));
  else console.log(`ok   nudge: held right / left from the release the ball reaches the rack at ${l.filter((x) => x.kind === 'nudge').map((x) => x.x_at_pins.toFixed(0)).join(' / ')} px (powers 0.45, 0.7, 1; left, none, right), never in a gutter`);
  if (!nc.length) ok = false, console.error('FAIL nudge control: a spin that never reached the ball met the rule');
  else console.log(`ok   nudge control fails as it must (${nc.length} problems, e.g. ${nc[0]})`);
}
const sa = run('elfbowl_simcheck', 'scatter'), sb = run('elfbowl_simcheck', 'scatter'), sc = scatter(sa);
if (sc.length) ok = false, console.error('FAIL scatter:\n  ' + sc.join('\n  '));
else {
  const st = sa.filter((l) => l.kind === 'scatter' && !l.label.startsWith('light') && l.down === 10);
  const lo = (k) => Math.min(...st.map((l) => l[k]));
  console.log(`ok   scatter: ${st.length} strikes, each with an elf ${lo('peak_px')}+ px clear, spin ${lo('peak_w')}+ rad/s, ${lo('moved')}+ off their spots, ${lo('pit')}+ in the pit, ${lo('flew')}+ airborne; slow balls tip ${sa.filter((l) => l.kind === 'scatter' && l.label.startsWith('light')).map((l) => l.down).join('/')}`);
}
if (JSON.stringify(sa) !== JSON.stringify(sb)) ok = false, console.error('FAIL determinism: two scatter runs differ');
else console.log('ok   determinism: the same scatter twice, ball for ball');
const oc = scatter(run('elfbowl_simcheck_oldpins', 'scatter'));
if (!oc.length) ok = false, console.error('FAIL control: the old pin action met the scatter rule');
else console.log(`ok   control fails as it must (the old pin action: ${oc.length} problems, ${oc.join('; ')})`);
const control = pinAction(run('elfbowl_simcheck_nopins'));
if (!control.length) ok = false, console.error('FAIL control: elves that pass through each other met the pin-action rule');
else console.log(`ok   control fails as it must (elves that pass through each other: ${control.length} problems)`);
process.exit(ok ? 0 : 1);
