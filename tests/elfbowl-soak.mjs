#!/usr/bin/env node
// elfbowl's soak: two computer bowlers (Hard and Easy) play short games back to back in elfbowl_auto
// through romdev for SOAK_FRAMES frames, in ranges. It must finish a whole game and keep going well into the next: every game's
// totals in range (0..150 for five frames), the balls and turns counting up, the elves reacting (voices, cheers), the
// wasm memory not growing between the first finished game and the end, and no error in the cart's log.
//
// Control: ELFBOWL_SOAK_BREAK=1 (computer bowlers who never let go of the ball) must fail it: no game finishes.
// On GL and on WebGPU.
//
//   node tests/elfbowl-soak.mjs [--gpu gl|webgpu|gl,webgpu] [--frames N] [--no-control | --control-only]
//   (on a slow GPU lane run the soak and its control in separate GPU-lock holds)
import { call, openCart, gpusArg } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const FRAMES = argv.includes('--frames') ? +argv[argv.indexOf('--frames') + 1] : 36000;
const FIELDS = ['game.games', 'game.balls', 'game.turns', 'game.totals', 'game.state', 'game.frame', 'game.strikes', 'game.spares', 'elves.voices', 'elves.cheers', 'game.gutters', 'game.stars'];

async function soak(gpu, control) {
  const h = await openCart('elfbowl_auto', { gpu, seed: 7, tag: control ? 'soak-ctl' : 'soak', load: { firstCommand: `env ELFBOWL_SEATS=c2,c0${control ? ' ELFBOWL_SOAK_BREAK=1' : ''}` } });
  const bad = [];
  try {
    let mem0 = null, seen = 0, done = 0, last = null, balls0 = 0;
    const total = control ? 6000 : FRAMES;
    for (let run = 0; run < total;) {
      const k = Math.min(3000, total - run);
      // a range, its look at the end
      const r = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: k }], fields: FIELDS }, h.session, { timeoutMs: 1800000 });
      run += k;
      const f = r.fields;
      last = f;
      for (const t of f['game.totals']) if (t < 0 || t > 150) bad.push(`a total of ${t} at frame ${run}`);
      if (f['game.games'] > seen) {
        seen = f['game.games'];
        const info = await call('wasm', { op: 'info' }, h.session);
        const bytes = info.memory ? info.memory.bytes : 0;
        if (mem0 === null) mem0 = bytes, balls0 = f['game.balls'];
        done = seen;
      }
      if (control && run >= 6000) break;
    }
    const info = await call('wasm', { op: 'info' }, h.session);
    const ev = await call('wasm', { op: 'events' }, h.session);
    const errs = (ev.log || []).filter((l) => /\[(error|fatal)\]/.test(l.text) && !/bindings line/.test(l.text));
    if (errs.length) bad.push(`errors in the log: ${errs.slice(0, 3).map((e) => e.text).join(' / ')}`);
    const grew = mem0 !== null && info.memory ? info.memory.bytes - mem0 : 0;
    return { bad, games: done, last, grew, after: last ? last['game.balls'] - balls0 : 0 };
  } finally { await h.close(); }
}

let failed = 0;
for (const gpu of gpusArg()) {
  if (!process.argv.includes('--control-only')) {
  const s = await soak(gpu, false);
  const f = s.last;
  if (!(s.games >= 1) || !(s.after >= 8)) s.bad.push(`${s.games} games finished, ${s.after} balls after the first (${f['game.balls']} balls, state ${f['game.state']})`);
  if (!(f['elves.voices'] > 10)) s.bad.push(`${f['elves.voices']} elf voices`);
  if (!(f['elves.cheers'] >= 1)) s.bad.push('the crowd never cheered');
  if (s.grew > 8 << 20) s.bad.push(`wasm memory grew ${(s.grew / 1048576).toFixed(1)} MB after the first game`);
  if (s.bad.length) { failed++; console.log(`FAIL elfbowl-soak [${gpu}]: ${s.bad.join('; ')}`); }
  else console.log(`ok   elfbowl-soak [${gpu}]: ${FRAMES} frames, ${s.games} whole game(s) of two computer bowlers and ${s.after} balls into the next, ${f['game.balls']} balls, ${f['game.strikes']} strikes, ${f['game.spares']} spares, ${f['elves.voices']} elf voices, ${f['elves.cheers']} cheers, memory +${(s.grew / 1048576).toFixed(1)} MB`);
  }
  if (process.argv.includes('--no-control')) continue;
  const c = await soak(gpu, true);
  if (c.games >= 1) { failed++; console.log(`FAIL elfbowl-soak control [${gpu}]: bowlers who never throw finished ${c.games} games`); }
  else console.log(`ok   elfbowl-soak control [${gpu}]: bowlers who never throw finish nothing (${c.last['game.balls']} balls), as they must`);
}
process.exit(failed ? 1 : 0);
