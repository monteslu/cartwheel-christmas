#!/usr/bin/env node
// elfbowl's throws on the pad, through romdev: the helper's bumpers, and a grown-up's full throw.
//
//   bumpers  one bowler with the helper on aims as far left as the line goes and rolls, every ball of a short game.
//            The candy-cane rails must be up, the ball must bounce off them (bumper_hits) and never reach a gutter, and
//            elves must fall. Control: the same bowler with the helper off (no bumpers; the throw button then locks a
//            medium ball and stops the curve meter) must put balls in the gutter.
//   full     the helper off: a step to the right with the right shoulder (-x: the camera is behind the bowler), the line
//            turned, the throw button held about a second (the power meter fills) and let go. The ball must leave from
//            the new stance with the power the meter showed and knock elves down.
//   power    the helper off, straight from the middle: one ball let go after a few frames of holding (weak), one held
//            until the meter is in its sweet band (strong). The strong ball must leave 40%+ faster, with the power the
//            meter showed at the release and the sweet band cheered. Control: ELFBOWL_POWER_FIXED=1 (every ball at 0.7,
//            whatever the meter showed) must fail.
//   nudge    the same strong ball twice: once with right held while it rolls, once untouched. The nudged ball must
//            reach the rack 60+ px off the other's line, on the right (-x), with spin wound; the untouched one rolls on
//            its line. Control: ELFBOWL_NUDGE_OFF=1 (the spin wound and shown but never reaching the ball) must fail.
//   hurry    Red (a person, the helper on) against a computer bowler for a short game. Red waits a few seconds on
//            every ball: the star elf must hop along the back row (two or more of its elves, nothing else) while Red
//            aims; and Red pressing throw on the computer's balls must play them out fast. Control: the same game
//            without those presses: no ball is hurried, and the computer's balls take far longer.
// On GL and on WebGPU. --part runs some of them (all by default): the gates file runs each part as a gate of its own
// (tests/elfbowl-throws-<part>.mjs), so no one gate holds a slow lane for long.
//
//   node tests/elfbowl-throws.mjs [--gpu gl|webgpu|gl,webgpu] [--part bumpers,full,power,nudge,hurry]
import { call, openCart, gpusArg } from './lib/romdev.mjs';

const ALL = ['bumpers', 'full', 'power', 'nudge', 'hurry'];
const pi = process.argv.indexOf('--part');
const PARTS = pi >= 0 ? process.argv[pi + 1].split(',') : ALL;
for (const p of PARTS) if (!ALL.includes(p)) { console.log(`FAIL elfbowl-throws: no part "${p}" (parts: ${ALL.join(', ')})`); process.exit(1); }
const want = (p) => PARTS.includes(p);

const FIELDS = ['game.state', 'game.up', 'game.ff_balls', 'elves.star', 'game.standing', 'game.throws', 'game.done', 'game.gutters', 'game.bumper_hits', 'game.bumpers_up', 'game.totals', 'game.balls',
  'shot.power_x100', 'shot.spin_x100', 'shot.fill_x100', 'shot.charging', 'shot.sweet', 'ball.launch_speed', 'ball.x_at_pins', 'ball.z', 'shot.power_set', 'shot.stance', 'bumpers.rise', 'game.helper', 'game.frame'];

// every ball: on the turn card press on, then hold left a second (the line hard left) and tap throw (the meter's floor)
const BUMPERS = `(() => {
  let phase = 0, wait = 0, lastThrows = -1;
  return (f, h, t) => {
    if (f['game.done']) return { stop: true, result: 'done' };
    const st = f['game.state'];
    if (st === 2) return { ports: [{ south: true }], hold: 3 };
    if (st !== 3) { phase = 0; return { ports: [{}], hold: 6 }; }
    if (phase === 0) { phase = 1; return { ports: [{ left: true }], hold: 60 }; }
    if (phase === 1) { phase = 2; return { ports: [{ south: true }], hold: 3 }; }
    if (phase === 2) { phase = 3; return { ports: [{}], hold: 30 }; }
    phase = 3; return { ports: [{ south: true }], hold: 3 };
  };
})()`;
// one throw on the pad: step (r = right shoulder frames), turn (left frames), then hold throw until the meter shows
// `fill` (or for `hold` frames) and let go; it stops on the release
const throwBot = ({ step = 0, left = 0, fill = 0, hold = 0 }) => `(() => {
  let phase = 0, held = 0, fills = [];
  return (f, h, t) => {
    const st = f['game.state'];
    if (f['game.throws'] >= 1) return { stop: true, result: { thrown: true, fills } };
    if (st === 2) return { ports: [{ south: true }], hold: 3 };
    if (st !== 3) return { ports: [{}], hold: 6 };
    if (phase === 0) { phase = 1; if (${step}) return { ports: [{ r: true }], hold: ${step} }; }
    if (phase === 1) { phase = 2; if (${left}) return { ports: [{ left: true }], hold: ${left} }; }
    if (phase === 2) { phase = 3; return { ports: [{}], hold: 12 }; }
    /* holding: a look every frame, so the release lands where the meter is */
    if (f['shot.charging']) { fills.push(f['shot.fill_x100']); held++; }
    const done = ${fill} ? f['shot.fill_x100'] >= ${fill} : held >= ${hold};
    if (f['shot.charging'] && done) return { ports: [{}], hold: 1 };
    return { ports: [{ south: true }], hold: 1 };
  };
})()`;
const FULL = throwBot({ step: 20, left: 3, hold: 60 });
const WEAK = throwBot({ hold: 4 });
const STRONG = throwBot({ fill: 84 });
// Red against a computer bowler: Red waits about three seconds on each ball (the star elf hops), then rolls; on the
// computer's balls Red presses throw now and then (hurry) or does nothing (the control). The computer's balls are timed.
const hurryBot = (hurry) => `(() => {
  let wait = 0, cpuFrames = 0, cpuBalls = 0, lastThrows = 0, stars = {};
  return (f, h, t) => {
    if (f['game.done']) return { stop: true, result: { cpuFrames, cpuBalls, stars: Object.keys(stars).map(Number) } };
    const st = f['game.state'], up = f['game.up'];
    if (up === 1 && st >= 2 && st <= 4) cpuFrames += 4;
    if (up === 1 && f['game.throws'] > lastThrows) cpuBalls++;
    lastThrows = f['game.throws'];
    if (up === 1) return { ports: [{ south: ${hurry} && t.frame % 24 < 4 }], hold: 4 };
    if (st === 2) { wait = 0; return { ports: [{ south: true }], hold: 4 }; }
    if (st === 3) {
      stars[f['elves.star']] = 1;
      if ((wait += 4) < 190) return { ports: [{}], hold: 4 };
      // a press and a let-go (held on, the power meter would only go on filling)
      return { ports: [t.frame % 8 < 4 ? { south: true } : {}], hold: 4 };
    }
    return { ports: [{}], hold: 4 };
  };
})()`;

async function run(gpu, helper, script, maxFrames, tag, seats = 'p', extra = '', roll = null) {
  const h = await openCart('elfbowl', { gpu, seed: 1, tag, load: { firstCommand: `env ELFBOWL_SEATS=${seats} ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5 ELFBOWL_HELPER=${helper}${extra}` } });
  try {
    const r = await call('input', { op: 'policy', script, fields: FIELDS, every: script.includes('fills') ? 1 : 2, maxFrames }, h.session, { timeoutMs: 1800000 });
    let f = r.fields;
    if (r.result && r.result.thrown) {
      // the release: what the meter showed and the ball left with; then the roll (with `roll` held) to the rack's front
      const at = { stance: f['shot.stance'], power: f['shot.power_x100'], sweet: f['shot.sweet'], speed: f['ball.launch_speed'], fills: r.result.fills };
      const s1 = await call('input', { op: 'sequence', steps: [{ input: { ports: [roll || {}] }, frames: 400 }], fields: FIELDS, stopWhen: { field: 'ball.z', atLeast: 3700 } }, h.session);
      at.x_at_pins = s1.fields['ball.x_at_pins'], at.curve = s1.fields['shot.spin_x100'];
      const s = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 600 }], fields: FIELDS, stopWhen: { field: 'game.balls', atLeast: 1 } }, h.session);
      f = { ...s.fields, at };
    }
    return { result: r.result, frames: r.framesRun, f };
  } finally { await h.close(); }
}

let failed = 0;
const check = (name, bad, okText) => {
  if (bad.length) { failed++; console.log(`FAIL ${name}: ${bad.join('; ')}`); } else console.log(`ok   ${name}: ${okText}`);
};
for (const gpu of gpusArg()) {
  if (want('bumpers')) {
    const b = await run(gpu, 1, BUMPERS, 26000, 'bumpers');
    const bf = b.f;
    check(`elfbowl-throws bumpers [${gpu}]`, [
      ...(b.result !== 'done' ? [`the game did not finish (state ${bf['game.state']}, frame ${bf['game.frame']})`] : []),
      ...(bf['game.gutters'] !== 0 ? [`${bf['game.gutters']} gutter balls`] : []),
      ...(!(bf['game.bumper_hits'] >= 3) ? [`${bf['game.bumper_hits']} bounces off the rails`] : []),
      ...(!(bf['game.totals'][0] > 0) ? ['no elf fell'] : []),
    ], `hard-left balls all game: ${bf['game.bumper_hits']} bounces off the rails, no gutters, score ${bf['game.totals'][0]}`);
    const bc = await run(gpu, 0, BUMPERS, 26000, 'bumpers-ctl');
    if (bc.f['game.gutters'] > 0) console.log(`ok   elfbowl-throws bumpers control [${gpu}]: no bumpers, the same balls: ${bc.f['game.gutters']} gutters, as they must`);
    else { failed++; console.log(`FAIL elfbowl-throws bumpers control [${gpu}]: no gutter without bumpers: the check cannot see them`); }
  }

  if (want('full')) {
    const fl = await run(gpu, 0, FULL, 3000, 'full');
    const at = fl.f.at || {};
    check(`elfbowl-throws full [${gpu}]`, [
      ...(!(fl.result && fl.result.thrown) ? ['no throw'] : []),
      ...(!(at.stance < -20) ? [`stance ${at.stance} px: the right shoulder did not step to the right (-x, seen from behind)`] : []),
      ...(!(at.power >= 75) ? [`power ${at.power} after a second's hold`] : []),
      ...(!(fl.f['game.balls'] >= 1 && fl.f['game.standing'] < 10) ? [`${10 - fl.f['game.standing']} elves down`] : []),
    ], `stepped to ${at.stance && at.stance.toFixed(0)} px, held a second: power ${at.power}, ${10 - fl.f['game.standing']} elves down`);
  }

  // power from the release
  const power = async (extra, tag) => {
    const w = await run(gpu, 0, WEAK, 3000, `weak${tag}`, 'p', extra), s = await run(gpu, 0, STRONG, 3000, `strong${tag}`, 'p', extra);
    const wa = w.f.at || {}, sa = s.f.at || {}, bad = [];
    if (!(w.result && w.result.thrown && s.result && s.result.thrown)) bad.push('no throw');
    if (!(sa.speed >= wa.speed * 1.4)) bad.push(`the strong release left at ${sa.speed} px/s, the weak at ${wa.speed}`);
    const shown = (a) => (a.fills || []).at(-1);
    for (const [n, a] of [['weak', wa], ['strong', sa]]) if (!(Math.abs(a.power - shown(a)) <= 4)) bad.push(`the ${n} ball left with power ${a.power}, the meter showed ${shown(a)}`);
    if (!sa.sweet) bad.push('the strong ball, let go in the sweet band, was not cheered');
    if (!((sa.fills || []).length >= 20 && sa.fills.every((v, k) => !k || v >= sa.fills[k - 1]))) bad.push(`the meter did not climb while held: ${JSON.stringify(sa.fills)}`);
    return { bad, wa, sa };
  };
  if (want('power')) {
    const pw = await power('', '');
    check(`elfbowl-throws power [${gpu}]`, pw.bad, `let go after 4 frames: power ${pw.wa.power}, ${pw.wa.speed} px/s; held ${(pw.sa.fills || []).length} frames to the sweet band: power ${pw.sa.power}, ${pw.sa.speed} px/s, cheered`);
    const pc = await power(' ELFBOWL_POWER_FIXED=1', '-ctl');
    if (pc.bad.length) console.log(`ok   elfbowl-throws power control [${gpu}]: a release that ignores the meter fails as it must (${pc.bad[0]})`);
    else { failed++; console.log(`FAIL elfbowl-throws power control [${gpu}]: a fixed-power release passed: the check cannot see the meter`); }
  }

  // the nudge
  const nudge = async (extra, tag) => {
    const n = await run(gpu, 0, STRONG, 3000, `nudge${tag}`, 'p', extra, { right: true }), z = await run(gpu, 0, STRONG, 3000, `straight${tag}`, 'p', extra);
    const na = n.f.at || {}, za = z.f.at || {}, bad = [];
    const off = na.x_at_pins - za.x_at_pins;
    if (!(off <= -60)) bad.push(`the nudged ball reached the rack at ${na.x_at_pins} px, the straight one at ${za.x_at_pins}: ${off.toFixed(0)} px apart (want 60+ to the right, -x)`);
    if (!(na.curve >= 60)) bad.push(`spin wound ${na.curve}`);
    if (!(Math.abs(za.x_at_pins) < 25)) bad.push(`the untouched straight ball reached the rack at ${za.x_at_pins} px`);
    return { bad, na, za, off, nb: n.f, zb: z.f };
  };
  if (want('nudge')) {
    const nu = await nudge('', '');
    check(`elfbowl-throws nudge [${gpu}]`, nu.bad, `right held while it rolled: spin ${nu.na.curve}, at the rack ${(nu.na.x_at_pins || 0).toFixed(0)} px against ${(nu.za.x_at_pins || 0).toFixed(0)} untouched (${(nu.off || 0).toFixed(0)} px), ${10 - nu.nb['game.standing']} and ${10 - nu.zb['game.standing']} elves down`);
    const nc = await nudge(' ELFBOWL_NUDGE_OFF=1', '-ctl');
    if (nc.bad.length) console.log(`ok   elfbowl-throws nudge control [${gpu}]: a spin that never reaches the ball fails as it must (${nc.bad[0]})`);
    else { failed++; console.log(`FAIL elfbowl-throws nudge control [${gpu}]: the un-steered ball passed: the check cannot see the nudge`); }
  }

  if (want('hurry')) {
    const hu = await run(gpu, 1, hurryBot(true), 40000, 'hurry', 'p,c1');
    const hc = await run(gpu, 1, hurryBot(false), 40000, 'hurry-ctl', 'p,c1');
    const per = (r) => r.result && r.result.cpuBalls ? r.result.cpuFrames / r.result.cpuBalls : NaN;
    /* -1: no star (the whole back row already down on a second ball) */
    const hs = ((hu.result && hu.result.stars) || []).filter((s) => s >= 0);
    check(`elfbowl-throws hurry [${gpu}]`, [
      ...(!hu.result || !hu.result.cpuBalls ? [`the game did not finish (state ${hu.f['game.state']})`] : []),
      ...(!(hu.f['game.ff_balls'] >= 3) ? [`${hu.f['game.ff_balls']} computer balls hurried`] : []),
      ...(!(per(hu) < 0.6 * per(hc)) ? [`${per(hu).toFixed(0)} frames a hurried computer ball against ${per(hc).toFixed(0)} unhurried`] : []),
      ...(!(hs.length >= 2 && hs.every((s) => s >= 6 && s <= 9)) ? [`the star elf was on ${JSON.stringify(hs)} while Red aimed: it must hop along the back row (6-9)`] : []),
    ], `the computer's balls take ${per(hu).toFixed(0)} frames hurried, ${per(hc).toFixed(0)} not (${hu.f['game.ff_balls']} hurried); the star elf hopped over ${JSON.stringify(hs)} while Red aimed`);
    if (hc.f['game.ff_balls'] === 0) console.log(`ok   elfbowl-throws hurry control [${gpu}]: without the presses no ball is hurried (${per(hc).toFixed(0)} frames a computer ball), as it must`);
    else { failed++; console.log(`FAIL elfbowl-throws hurry control [${gpu}]: ${hc.f['game.ff_balls']} balls hurried with no press`); }
  }
}
process.exit(failed ? 1 : 0);
