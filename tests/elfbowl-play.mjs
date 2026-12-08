#!/usr/bin/env node
// elfbowl's newcomer gate: a first game played from the title to the results with nothing but what the screen says.
//
// The cart loads as a player gets it (no test switches). A bot that reads only what is on screen plays it through
// romdev, in one input policy run (looks every few frames inside romdev): on the title and the join screen it presses
// what the shell shows there (South plays and joins, Start goes), and in the game it presses only the buttons the
// game's own prompts name at that moment (hud.prompt: the prompt lines the HUD drew this frame), as a child who cannot
// read follows the glyphs. It must finish a short game (5 frames): every frame bowled, the bumpers keeping the ball out
// of the gutters, some elves knocked down, the results on screen. Then it plays again from the results' own prompt and
// checks the second game started.
//
// Control: the same cart with ELFBOWL_NO_PROMPTS=1 (the HUD draws no prompts) must leave the bot stuck: no game
// finishes. On GL and on WebGPU.
//
//   node tests/elfbowl-play.mjs [--gpu gl|webgpu|gl,webgpu] [--shots <dir>]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const shotsDir = argv.includes('--shots') ? argv[argv.indexOf('--shots') + 1] : join(ROOT, 'out/elfbowl-play');
mkdirSync(shotsDir, { recursive: true });

const FIELDS = ['shell.screen_now', 'game.state', 'game.playing', 'hud.prompt', 'game.throws', 'game.done', 'game.frame', 'game.games',
  'game.totals', 'game.gutters', 'game.bumper_hits', 'game.helper', 'game.nframes', 'game.players'];
// the bot: what the screen shows, and nothing else (actions it may press: the ones a prompt names; South on the shell's
// title and join screens, where the shell draws South to play and join; Start on the join screen once joined)
const BOT = `(() => {
  let joined = false, lastPress = -99;
  const BTN = { throw: 'south', ui_accept: 'south', ui_back: 'east', pull_back: 'down' };
  return (f, h, t) => {
    const scr = f['shell.screen_now'], st = f['game.state'];
    if (st === 5 && f['game.done']) return { stop: true, result: 'done' };
    if (t.frame - lastPress < 14) return { ports: [{}], hold: 2 };
    lastPress = t.frame;
    if (scr === 1) return { ports: [{ south: true }], hold: 3 };                 // the title: Play
    if (scr === 2) { if (!joined) { joined = true; return { ports: [{ south: true }], hold: 3 }; } return { ports: [{ start: true }], hold: 3 }; }
    if (scr !== 3) return { ports: [{}], hold: 4 };
    const p = String(f['hud.prompt'] || '');
    const m = /\\{(throw|ui_accept)\\}/.exec(p);
    if (m) return { ports: [{ [BTN[m[1]]]: true }], hold: 3 };
    return { ports: [{}], hold: 4 };
  };
})()`;

async function play(gpu, control) {
  const env = control ? 'env ELFBOWL_NO_PROMPTS=1' : 'env ELFBOWL_GATE=1';
  const h = await openCart('elfbowl', { gpu, seed: 1, tag: `play-${control ? 'ctl' : 'ok'}`, load: { firstCommand: env } });
  try {
    const r = await call('input', { op: 'policy', script: BOT, fields: FIELDS, every: 4, maxFrames: control ? 5000 : 30000,
      looks: [{ frame: 1500, shot: join(shotsDir, `${gpu}${control ? '-control' : ''}-mid.png`) }] }, h.session, { timeoutMs: 1800000 });
    const f = r.fields || {};
    const out = { gpu, control, frames: r.framesRun, stopped: r.stopped && r.stopped.reason, result: r.result, f };
    if (!control && r.result === 'done') {
      await call('frame', { op: 'step', frames: 100, looks: [{ frame: 100, shot: join(shotsDir, `${gpu}-results.png`) }] }, h.session);
      // play again from the results' own prompt
      const again = await call('input', { op: 'policy', script: BOT.replace("if (st === 5 && f['game.done']) return { stop: true, result: 'done' };", "if (st === 3) return { stop: true, result: 'again' };"),
        fields: FIELDS, every: 4, maxFrames: 900 }, h.session);
      out.again = again.result, out.f2 = again.fields;
    }
    return out;
  } finally { await h.close(); }
}

let failed = 0;
for (const gpu of gpusArg()) {
  const a = await play(gpu, false);
  const f = a.f, tot = f['game.totals'] || [];
  const bad = [];
  if (a.result !== 'done') bad.push(`the game did not finish (stopped: ${a.stopped}, state ${f['game.state']}, frame ${f['game.frame']}, prompt "${f['hud.prompt']}")`);
  if (f['game.nframes'] !== 5) bad.push(`a ${f['game.nframes']}-frame game, the newcomer's default is 5`);
  if (f['game.players'] !== 1) bad.push(`${f['game.players']} players`);
  if (!(f['game.throws'] >= 5)) bad.push(`${f['game.throws']} balls`);
  if (f['game.gutters'] !== 0) bad.push(`${f['game.gutters']} gutter balls with the bumpers up`);
  if (!(tot[0] > 0)) bad.push(`a score of ${tot[0]}`);
  if (a.again !== 'again') bad.push('play again did not start a new game from the results');
  if (bad.length) { failed++; console.log(`FAIL elfbowl-play [${gpu}]: ${bad.join('; ')}`); }
  else console.log(`ok   elfbowl-play [${gpu}]: a first game from the title to the results on the prompts alone in ${a.frames} frames: ${f['game.throws']} balls, score ${tot[0]}, ${f['game.bumper_hits']} bumper bounces, no gutters; play again works`);
  const c = await play(gpu, true);
  if (c.result === 'done') { failed++; console.log(`FAIL elfbowl-play control [${gpu}]: with no prompts drawn the bot still finished a game: the gate cannot see the prompts`); }
  else console.log(`ok   elfbowl-play control [${gpu}]: with no prompts the bot is stuck (state ${c.f['game.state']}, ${c.f['game.throws']} balls in ${c.frames} frames), as it must be`);
}
process.exit(failed ? 1 : 0);
