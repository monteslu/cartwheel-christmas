#!/usr/bin/env node
// elfbowl's throws on the pad, through romdev: the helper's bumpers, and a grown-up's full throw.
//
//   bumpers  one bowler with the helper on aims as far left as the line goes and rolls, every ball of a short game.
//            The candy-cane rails must be up, the ball must bounce off them (bumper_hits) and never reach a gutter, and
//            elves must fall. Control: the same bowler with the helper off (no bumpers; the throw button then locks a
//            medium ball and stops the curve meter) must put balls in the gutter.
//   full     the helper off: a step to the right with the right shoulder (-x: the camera is behind the bowler),
//            the ball drawn back (down) for power, the line turned, the curve meter stopped off its straight middle.
//            The ball must leave from the new stance with the power drawn and a curve, and knock elves down.
//            Control: the helper on, where the meter never shows and the ball always rolls straight, must fail the curve.
//   strong   the strongest curve from the middle: the helper off, no step, the line straight, full power, the meter
//            stopped at its very end. The ball must stay on the boards and reach the elves (a grown-up's big curve is
//            playable). Control: ELFBOWL_CURVE_FULL=1 (the meter's end as the whole hook, as the game first shipped)
//            must take it past the elves (into the gutter, or along the edge of the deck taking a corner elf at most).
//   hurry    Red (a person, the helper on) against a computer bowler for a short game. Red waits a few seconds on
//            every ball: the star elf must hop along the back row (two or more of its elves, nothing else) while Red
//            aims; and Red pressing throw on the computer's balls must play them out fast. Control: the same game
//            without those presses: no ball is hurried, and the computer's balls take far longer.
// On GL and on WebGPU.
//
//   node tests/elfbowl-throws.mjs [--gpu gl|webgpu|gl,webgpu]
import { call, openCart, gpusArg } from './lib/romdev.mjs';

const FIELDS = ['game.state', 'game.up', 'game.ff_balls', 'elves.star', 'game.standing', 'game.throws', 'game.done', 'game.gutters', 'game.bumper_hits', 'game.bumpers_up', 'game.totals', 'game.balls',
  'shot.power_x100', 'shot.spin_x100', 'shot.meter_x100', 'shot.power_set', 'shot.stance', 'bumpers.rise', 'game.helper', 'game.frame'];

// every ball: on the turn card press on, then hold left a second (the line hard left) and press throw; with the helper
// off a second press stops the meter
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
// one full throw: step right, draw back, turn a little left, lock, then stop the meter well off its middle
const FULL = `(() => {
  let phase = 0;
  return (f, h, t) => {
    const st = f['game.state'];
    if (f['game.throws'] >= 1) return { stop: true, result: 'thrown' };
    if (st === 2) return { ports: [{ south: true }], hold: 3 };
    if (st !== 3) return { ports: [{}], hold: 6 };
    switch (phase++) {
      case 0: return { ports: [{ r: true }], hold: 20 };
      case 1: return { ports: [{ down: true }], hold: 50 };
      case 2: return { ports: [{ left: true }], hold: 3 };
      case 3: return { ports: [{ south: true }], hold: 3 };
      default:
        if (f['shot.power_set'] && Math.abs(f['shot.meter_x100']) > 50 && Math.abs(f['shot.meter_x100']) < 70) return { ports: [{ south: true }], hold: 3 };
        phase = 4; return { ports: [{}], hold: 1 };
    }
  };
})()`;

// the strongest curve, from the middle, straight: full power, then stop the meter at its very end
const STRONG = `(() => {
  let phase = 0;
  return (f, h, t) => {
    const st = f['game.state'];
    if (f['game.throws'] >= 1) return { stop: true, result: 'thrown' };
    if (st === 2) return { ports: [{ south: true }], hold: 3 };
    if (st !== 3) return { ports: [{}], hold: 6 };
    switch (phase++) {
      case 0: return { ports: [{ down: true }], hold: 70 };
      case 1: return { ports: [{ south: true }], hold: 3 };
      default:
        if (f['shot.power_set'] && Math.abs(f['shot.meter_x100']) > 92) return { ports: [{ south: true }], hold: 3 };
        phase = 2; return { ports: [{}], hold: 1 };
    }
  };
})()`;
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
      return { ports: [{ south: true }], hold: 4 };
    }
    return { ports: [{}], hold: 4 };
  };
})()`;

async function run(gpu, helper, script, maxFrames, tag, seats = 'p', extra = '') {
  const h = await openCart('elfbowl', { gpu, seed: 1, tag, load: { firstCommand: `env ELFBOWL_SEATS=${seats} ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5 ELFBOWL_HELPER=${helper}${extra}` } });
  try {
    const r = await call('input', { op: 'policy', script, fields: FIELDS, every: 2, maxFrames }, h.session, { timeoutMs: 1800000 });
    // the full throw: watch it roll and settle, then read
    let f = r.fields;
    if (r.result === 'thrown') {
      const at = { stance: f['shot.stance'], power: f['shot.power_x100'], spin: f['shot.spin_x100'] };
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

  const fl = await run(gpu, 0, FULL, 3000, 'full');
  const at = fl.f.at || {};
  check(`elfbowl-throws full [${gpu}]`, [
    ...(fl.result !== 'thrown' ? ['no throw'] : []),
    ...(!(at.stance < -20) ? [`stance ${at.stance} px: the right shoulder did not step to the right (-x, seen from behind)`] : []),
    ...(!(at.power >= 75) ? [`power ${at.power}`] : []),
    ...(!(Math.abs(at.spin) >= 12) ? [`curve ${at.spin}`] : []),
    ...(!(fl.f['game.balls'] >= 1 && fl.f['game.standing'] < 10) ? [`${10 - fl.f['game.standing']} elves down`] : []),
  ], `stepped to ${at.stance && at.stance.toFixed(0)} px, power ${at.power}, curve ${at.spin}, ${10 - fl.f['game.standing']} elves down`);
  const fc = await run(gpu, 1, FULL, 3000, 'full-ctl');
  if (fc.f.at && Math.abs(fc.f.at.spin) >= 12) { failed++; console.log(`FAIL elfbowl-throws full control [${gpu}]: the helper's roll curved`); }
  else console.log(`ok   elfbowl-throws full control [${gpu}]: with the helper the same presses roll straight (curve ${fc.f.at ? fc.f.at.spin : '-'}), as they must`);

  const sg = await run(gpu, 0, STRONG, 3000, 'strong');
  const sat = sg.f.at || {};
  check(`elfbowl-throws strong [${gpu}]`, [
    ...(sg.result !== 'thrown' ? ['no throw'] : []),
    ...(!(Math.abs(sat.spin) >= 45) ? [`curve ${sat.spin}: the meter was not stopped at its end`] : []),
    ...(!(sat.power >= 95) ? [`power ${sat.power}`] : []),
    ...(sg.f['game.gutters'] !== 0 ? ['the ball went into the gutter'] : []),
    ...(!(sg.f['game.balls'] >= 1 && sg.f['game.standing'] < 10) ? ['no elf fell'] : []),
  ], `the strongest curve from the middle (curve ${sat.spin}, power ${sat.power}) stays on the boards: ${10 - sg.f['game.standing']} elves down`);
  const sc = await run(gpu, 0, STRONG, 3000, 'strong-ctl', 'p', ' ELFBOWL_CURVE_FULL=1');
  if (sc.f['game.gutters'] > 0 || sc.f['game.standing'] >= 8) console.log(`ok   elfbowl-throws strong control [${gpu}]: the whole hook at the meter's end takes the same ball past the elves (${sc.f['game.gutters']} gutters, ${10 - sc.f['game.standing']} elves down), as it must`);
  else { failed++; console.log(`FAIL elfbowl-throws strong control [${gpu}]: the full hook still took ${10 - sc.f['game.standing']} elves: the check cannot see the curve`); }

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
process.exit(failed ? 1 : 0);
