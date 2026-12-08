#!/usr/bin/env node
// elfbowl's throws on the pad, through romdev: the helper's bumpers, and a grown-up's full throw.
//
//   bumpers  one bowler with the helper on aims as far left as the line goes and rolls, every ball of a short game.
//            The candy-cane rails must be up, the ball must bounce off them (bumper_hits) and never reach a gutter, and
//            elves must fall. Control: the same bowler with the helper off (no bumpers; the throw button then locks a
//            medium ball and stops the curve meter) must put balls in the gutter.
//   full     the helper off: a step across with a shoulder, the ball drawn back (down) for power, the line turned, the
//            curve meter stopped off its straight middle. The ball must leave from the new stance with the power drawn
//            and a curve, and knock elves down. Control: the helper on, where the meter never shows and the ball always
//            rolls straight, must fail the curve.
// On GL and on WebGPU.
//
//   node tests/elfbowl-throws.mjs [--gpu gl|webgpu|gl,webgpu]
import { call, openCart, gpusArg } from './lib/romdev.mjs';

const FIELDS = ['game.state', 'game.throws', 'game.done', 'game.gutters', 'game.bumper_hits', 'game.bumpers_up', 'game.totals', 'game.balls',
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
        if (f['shot.power_set'] && Math.abs(f['shot.meter_x100']) > 28 && Math.abs(f['shot.meter_x100']) < 40) return { ports: [{ south: true }], hold: 3 };
        phase = 4; return { ports: [{}], hold: 1 };
    }
  };
})()`;

async function run(gpu, helper, script, maxFrames, tag) {
  const h = await openCart('elfbowl', { gpu, seed: 1, tag, load: { firstCommand: `env ELFBOWL_SEATS=p ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5 ELFBOWL_HELPER=${helper}` } });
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
    ...(!(at.stance > 20) ? [`stance ${at.stance} px: the shoulder did not step`] : []),
    ...(!(at.power >= 75) ? [`power ${at.power}`] : []),
    ...(!(Math.abs(at.spin) >= 12) ? [`curve ${at.spin}`] : []),
    ...(!(fl.f['game.totals'] && fl.f['game.totals'][0] > 0) ? [`${fl.f['game.totals']} pins`] : []),
  ], `stepped to ${at.stance && at.stance.toFixed(0)} px, power ${at.power}, curve ${at.spin}, ${fl.f['game.totals'][0]} elves down`);
  const fc = await run(gpu, 1, FULL, 3000, 'full-ctl');
  if (fc.f.at && Math.abs(fc.f.at.spin) >= 12) { failed++; console.log(`FAIL elfbowl-throws full control [${gpu}]: the helper's roll curved`); }
  else console.log(`ok   elfbowl-throws full control [${gpu}]: with the helper the same presses roll straight (curve ${fc.f.at ? fc.f.at.spin : '-'}), as they must`);
}
process.exit(failed ? 1 : 0);
