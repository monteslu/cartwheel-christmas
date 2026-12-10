#!/usr/bin/env node
// elfbowl never shows the engine's red "draw state(s) have no program" banner. The release cart loads as a player's host
// loads it (no seed, the real clock), on every graphics preset (Very Low .. Ultra, set with the engine's `quality`
// command as the graphics menu would) and on GL and WebGPU. A bot plays it through the menus as a person would: Play on
// the title, the first seat stepped to a Hard computer bowler on the join screen and Start, the setup card switched
// to a full game of 10 frames and Bowl!; the computer bowls the whole game (with a strike in it) to the results.
// Through the whole run a look every LOOK frames reads the engine's count of draws with no program (cw.three.missing)
// and photographs the top band of the screen, where the banner draws its red band; at the end the states the engine
// kept (cw.three.missing_states) must be none. Any red band, any missing draw or no strike fails.
//
// Control: elfbowl_noprog (the same game built with the elves' felt left out of its program table: CMakeLists.txt,
// ELFBOWL_CONTROL_PROGRAMS; tests/elfbowl-programs-control.sh builds it) must report the state (the band shows on the
// frames that draw it, which a look may or may not land on). The band detector is checked first on a drawn band.
//
//   node tests/elfbowl-programs.mjs [--gpu gl|webgpu|gl,webgpu] [--presets verylow,low,...] [--no-control | --control-only]
//   (a whole game is several minutes a run: the GPU lock's 15-minute hold fits one or two, so run it a preset at a time)
import { mkdirSync, rmSync, readdirSync, existsSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, cartPath, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const PRESETS = opt('--presets', 'verylow,low,medium,high,ultra').split(',');
const LOOK = 90, MAX_FRAMES = 26000, BAND = 0.75; // the share of the top band in the banner's red that counts as the banner (its words cover some)
const FIELDS = ['shell.screen_now', 'shell.join_kind', 'game.state', 'game.done', 'game.cursor', 'game.nframes', 'game.strikes', 'game.balls', 'game.players', 'hud.prompt'];

// the bot: South on the title (Play, which seats this pad); on the join screen Up until the first seat is a Hard
// computer (join_kind 4), then Start; on the setup card Up to the length row, Right to 10 frames, Down to Bowl! and
// South; in the match South whenever the game's prompt asks for a throw (the person's easy roll; the computer bowls
// its own); at the results a beat to see them, then stop
const BOT = `(() => {
  let last = -99, doneAt = -1;
  return (f, h, t) => {
    const scr = f['shell.screen_now'], st = f['game.state'];
    if (st === 5 && f['game.done']) { if (doneAt < 0) doneAt = t.frame; if (t.frame - doneAt > 150) return { stop: true, result: 'done' }; return { ports: [{}], hold: 6 }; }
    if (t.frame - last < 16) return { ports: [{}], hold: 2 };
    last = t.frame;
    if (scr === 1) return { ports: [{ south: true }], hold: 3 };
    if (scr === 2) { const k = (f['shell.join_kind'] || [])[0]; return { ports: [k === 4 ? { start: true } : { up: true }], hold: 3 }; }
    if (scr !== 3) return { ports: [{}], hold: 4 };
    if (st === 1) {
      const c = f['game.cursor'], n = f['game.nframes'], len = f['game.players'], bowl = len + 1;
      if (n !== 10) return { ports: [c === len ? { right: true } : { up: true }], hold: 3 };
      return { ports: [c === bowl ? { south: true } : { down: true }], hold: 3 };
    }
    // the person who pressed Play holds a seat too: their ball is the easy roll, thrown when the prompt asks for it
    if (/\\{(throw|ui_accept)\\}/.test(String(f['hud.prompt'] || ''))) return { ports: [{ south: true }], hold: 3 };
    return { ports: [{}], hold: 6 };
  };
})()`;

// the banner's band: the top 44/540 of the screen, a dark red (0.55, 0.04, 0.04) right across it
function redBand(file) {
  return bandShare(typeof file === 'string' ? readPng(file) : file);
}
function bandShare(img) {
  let red = 0, n = 0;
  for (let y = Math.floor(img.h * 0.15); y < Math.floor(img.h * 0.85); y += 3) for (let x = 0; x < img.w; x += 8) {
    const i = (y * img.w + x) * 4, r = img.rgba[i], g = img.rgba[i + 1], b = img.rgba[i + 2];
    n++;
    if (r > 95 && r < 190 && g < 50 && b < 50) red++;
  }
  return red / n;
}

async function run(app, gpu, preset, dir) {
  const h = await openCart(app, { gpu, seed: null, tag: `prog-${preset}` });
  try {
    await call('wasm', { op: 'command', text: `quality ${preset}` }, h.session);
    // the title as it first shows (the loading screen, then the alley behind the menu): the engine's fields come with
    // the first 3D frame
    // (a player's load spreads the warm-up over the loading screen's frames: a slower GPU takes more of them)
    let waited = 0, names = '';
    while (waited < 1800) {
      await call('frame', { op: 'step', frames: 120 }, h.session);
      waited += 120;
      names = JSON.stringify(await call('wasm', { op: 'debugState' }, h.session));
      if (names.includes('cw.three.missing')) break;
    }
    if (!names.includes('cw.three.missing')) throw new Error(`${app}: no cw.three.missing debug field after ${waited} frames`);
    const looks = [];
    for (let f = LOOK; f <= MAX_FRAMES; f += LOOK) looks.push({ frame: f, fields: ['cw.three.missing'], shot: { path: join(dir, `${app}-${gpu}-${preset}-${String(f).padStart(5, '0')}.png`), crop: { x: 0, y: 0, w: 1920, h: 88 } } });
    const r = await call('input', { op: 'policy', script: BOT, fields: FIELDS, every: 4, maxFrames: MAX_FRAMES, looks }, h.session, { timeoutMs: 3600000 });
    const st = await call('wasm', { op: 'read', name: 'cw.three.missing_states' }, h.session);
    const states = String((st && (st.value ?? st.decoded ?? st.text)) || '').split('\n').map((s) => s.trim()).filter(Boolean);
    let worstBand = 0, bandAt = -1, missingAt = -1, maxMissing = 0;
    for (const l of r.lookResults || []) {
      const m = (l.fields || {})['cw.three.missing'] || 0;
      if (m > maxMissing) maxMissing = m;
      if (m > 0 && missingAt < 0) missingAt = l.frame;
      for (const s of l.shots || []) {
        const b = redBand(s.path);
        if (b > worstBand) worstBand = b;
        if (b > BAND && bandAt < 0) bandAt = l.frame;
      }
    }
    return { result: r.result, frames: r.framesRun, f: r.fields || {}, states, worstBand, bandAt, missingAt, maxMissing, looks: (r.lookResults || []).length };
  } finally { await h.close(); }
}

// the detector on a drawn picture: the banner's red over a wooden scene with white words on it, and the scene alone
{
  const w = 480, h = 22, rgba = new Uint8Array(w * h * 4);
  const paint = (band) => {
    for (let i = 0; i < w * h; i++) {
      const word = band && (i % w) % 9 < 2 && ((i / w) | 0) % 7 < 4;
      const c = word ? [250, 250, 250] : band ? [139, 14, 12] : [150, 92, 48];
      rgba.set([...c, 255], i * 4);
    }
    return { w, h, rgba };
  };
  const on = bandShare(paint(true)), off = bandShare(paint(false));
  if (!(on > BAND && off < 0.2)) { console.log(`FAIL elfbowl-programs: the band detector reads a drawn banner ${on.toFixed(2)} and a bare scene ${off.toFixed(2)}`); process.exit(1); }
}
let failed = 0;
const dir = join(ROOT, 'out/elfbowl-programs');
for (const gpu of gpusArg(argv)) {
  for (const preset of argv.includes('--control-only') ? [] : PRESETS) {
    rmSync(dir, { recursive: true, force: true });
    mkdirSync(dir, { recursive: true });
    const a = await run('elfbowl', gpu, preset, dir);
    const bad = [];
    if (a.result !== 'done') bad.push(`the game did not reach the results (screen ${a.f['shell.screen_now']}, state ${a.f['game.state']}, ball ${a.f['game.balls']})`);
    if (!(a.f['game.strikes'] >= 1)) bad.push(`no strike in the game (${a.f['game.balls']} balls)`);
    if (a.looks < 20) bad.push(`only ${a.looks} looks`);
    if (a.bandAt >= 0) bad.push(`the red banner at frame ${a.bandAt}`);
    if (a.missingAt >= 0) bad.push(`${a.maxMissing} draw state(s) with no program from frame ${a.missingAt}`);
    if (a.states.length) bad.push(`missing states: ${a.states.join(' | ')}`);
    const text = `${a.frames} frames, ${a.looks} looks, ${a.f['game.balls']} balls, ${a.f['game.strikes']} strike(s), reddest top band ${(a.worstBand * 100).toFixed(1)}%`;
    if (bad.length) failed++, console.log(`FAIL elfbowl-programs [${gpu} ${preset}]: ${text}: ${bad.join('; ')}`);
    else console.log(`ok   elfbowl-programs [${gpu} ${preset}]: ${text}, no banner, no missing state`);
  }
  if (!argv.includes('--no-control')) {
    if (!existsSync(cartPath('elfbowl_noprog'))) { failed++; console.log(`FAIL elfbowl-programs control: ${cartPath('elfbowl_noprog')} not built (tests/elfbowl-programs-control.sh)`); continue; }
    rmSync(dir, { recursive: true, force: true });
    mkdirSync(dir, { recursive: true });
    const c = await run('elfbowl_noprog', gpu, 'high', dir);
    if (c.bandAt >= 0 || c.states.length) console.log(`ok   elfbowl-programs [${gpu}] control fails as it must: ${c.bandAt >= 0 ? `the red banner from frame ${c.bandAt}` : 'the banner not caught in a look (it shows on frames the state is drawn)'}, missing ${c.states.join(' | ')}`);
    else failed++, console.log(`FAIL elfbowl-programs [${gpu}] control: banner at ${c.bandAt}, reddest ${(c.worstBand * 100).toFixed(1)}%, states [${c.states.join(' | ')}]`);
  }
}
rmSync(dir, { recursive: true, force: true });
process.exit(failed ? 1 : 0);
