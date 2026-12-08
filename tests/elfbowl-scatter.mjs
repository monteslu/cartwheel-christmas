#!/usr/bin/env node
// elfbowl's scatter, played through romdev: a big hit throws the elves about, in the game as it ships. A Hard computer
// bowler plays a whole game (a fixed seed, so the same balls every run). Every ball that knocks 8+ from a full rack must
// lift an elf's middle at least its own height off the deck (elves.peak_lift), pop 6+ times (elves.pops) and, on a
// strike, rumble the pad once (fx.scatter_rumbles). The first strike (else the first big hit) is played again from its
// throw with a look every 4 frames across the crash: 3+ elves up off the deck at once (elves.airborne) and 2+ hats
// knocked off (elves.hats_off). --shots keeps those frames in out/elfbowl-scatter/<gpu>/.
//
// Control: ELFBOWL_OLD_PIN_ACTION=1 (the pin action the game first shipped: elves that tip over where they stood)
// must fail. On GL and WebGPU.
//
//   node tests/elfbowl-scatter.mjs [--gpu gl|webgpu|gl,webgpu] [--shots]
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, ROOT } from './lib/romdev.mjs';

const SEED = 3, LOOK_EVERY = 4, LOOK_FRAMES = 200;
const ENV = 'ELFBOWL_SEATS=c2 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=10';
const FIELDS = ['elves.peak_lift', 'elves.airborne', 'elves.hats_off', 'elves.pops', 'fx.scatter_rumbles', 'game.strikes', 'game.balls', 'ball.z'];

// one whole game: for every ball, the frame it was thrown at, how many it knocked from a full rack, how high an elf
// rose, the pops and the big-scatter rumbles
async function playGame(gpu, extra) {
  const h = await openCart('elfbowl', { gpu, seed: SEED, tag: 'scatter', load: { firstCommand: `env ${ENV} ${extra}` } });
  const seq = (fields, stopWhen) => call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 4000 }], fields, stopWhen }, h.session, { timeoutMs: 1800000 });
  try {
    let frame = 0, throws = 0, balls = 0;
    const out = [];
    for (let ball = 0; ball < 24; ball++) {
      const t = await seq(['game.throws', 'game.standing', 'elves.pops', 'fx.scatter_rumbles', 'game.done'], { field: 'game.throws', atLeast: throws + 1 });
      if (!t.stopped) break;
      frame += t.framesRun, throws = t.fields['game.throws'];
      const start = frame;
      const w = await seq(['game.balls', 'game.standing', 'elves.pops', 'fx.scatter_rumbles', 'elves.peak_lift', 'game.done'], { field: 'game.balls', atLeast: balls + 1 });
      frame += w.framesRun, balls = w.fields['game.balls'];
      out.push({ ball, start, full: t.fields['game.standing'] === 10, knocked: t.fields['game.standing'] - w.fields['game.standing'],
        lift: w.fields['elves.peak_lift'], pops: w.fields['elves.pops'] - t.fields['elves.pops'], rumbles: w.fields['fx.scatter_rumbles'] - t.fields['fx.scatter_rumbles'] });
      if (w.fields['game.done']) break;
    }
    return out;
  } finally { await h.close(); }
}

// a ball again from its throw: to the rack, then a look every LOOK_EVERY frames across the crash
async function watch(gpu, extra, start, dir) {
  const h = await openCart('elfbowl', { gpu, seed: SEED, tag: 'scatter', load: { firstCommand: `env ${ENV} ${extra}` } });
  try {
    await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: start }] }, h.session, { timeoutMs: 1800000 });
    await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 900 }], fields: ['ball.z'], stopWhen: { field: 'ball.z', atLeast: 3400 } }, h.session, { timeoutMs: 1800000 });
    const looks = [];
    for (let f = 0; f <= LOOK_FRAMES; f += LOOK_EVERY) looks.push({ frame: f, fields: FIELDS, ...(dir ? { shot: join(dir, `f${String(f).padStart(3, '0')}.png`) } : {}) });
    const r = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: LOOK_FRAMES }], looks }, h.session, { timeoutMs: 1800000 });
    return r.lookResults.map((l) => ({ frame: l.frame, ...l.fields }));
  } finally { await h.close(); }
}

const shots = process.argv.includes('--shots');
let failed = 0;
for (const gpu of gpusArg()) {
  const dir = join(ROOT, 'out/elfbowl-scatter', gpu);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  for (const [name, extra, mustPass] of [['scatter', '', true], ['control', 'ELFBOWL_OLD_PIN_ACTION=1', false]]) {
    const balls = await playGame(gpu, extra);
    // the big hits: eight or more from a full rack
    const big = balls.filter((b) => b.full && b.knocked >= 8);
    const bad = [];
    if (!big.length) bad.push(`no ball knocked 8+ from a full rack in ${balls.length} balls`);
    for (const b of big) {
      const why = [];
      if (b.lift < 120) why.push(`highest elf rose ${b.lift} px (< 120, its own height)`);
      if (b.pops < 6) why.push(`${b.pops} pops (< 6)`);
      if (b.knocked === 10 && b.rumbles !== 1) why.push(`${b.rumbles} big-scatter rumbles (want 1)`);
      if (why.length) bad.push(`ball ${b.ball + 1} (${b.knocked} down): ${why.join(', ')}`);
    }
    // the first big hit, watched: elves in the air at once and hats knocked off
    const first = big.find((b) => b.knocked === 10) || big[0];
    let watched = '';
    if (first) {
      const sub = shots ? join(dir, name) : null;
      if (sub) mkdirSync(sub, { recursive: true });
      const rows = await watch(gpu, extra, first.start, sub);
      const air = Math.max(...rows.map((r) => r['elves.airborne'])), hats = Math.max(...rows.map((r) => r['elves.hats_off']));
      if (air < 3) bad.push(`ball ${first.ball + 1} watched: ${air} elves up at once (< 3)`);
      if (hats < 2) bad.push(`ball ${first.ball + 1} watched: ${hats} hats knocked off (< 2)`);
      watched = `; ball ${first.ball + 1} watched: ${air} up at once, ${hats} hats off`;
    }
    const text = `${big.length} big hits (${big.map((b) => `${b.knocked} down, rose ${b.lift} px, ${b.pops} pops`).join('; ')})${watched}`;
    if (mustPass && bad.length) failed++, console.log(`FAIL elfbowl-scatter [${gpu}]: ${text}: ${bad.join('; ')}`);
    else if (mustPass) console.log(`ok   elfbowl-scatter [${gpu}]: ${text}`);
    else if (!bad.length) failed++, console.log(`FAIL elfbowl-scatter [${gpu}] control met the rule: ${text}`);
    else console.log(`ok   elfbowl-scatter [${gpu}] control fails as it must: ${bad.join('; ')}`);
  }
}
process.exit(failed ? 1 : 0);
