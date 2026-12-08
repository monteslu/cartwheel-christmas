// Starlight Sleigh's text is readable (romdev, GL and WebGPU): every text the game draws (the title's name and line,
// the how-to and credits pages, the town map's street card and prompt, the play HUD: score, streak, street name,
// prompts, "The street is lit!", the results with each medal's name) holds 4.5:1 against what it sits on, 3:1 from
// 42 px at 1080 lines, measured on real frames.
//
// The cart runs with the test switch SLEIGH_CONTRAST_AUDIT=1: each frame the debug field sl.contrast lists every text
// drawn (its box, colour, outline, size, the line that drew it; src/main.c). A pad-driven player goes through the title,
// both title pages, joining, the map, a whole street (friendly, so the results carry a medal) and the results, and at
// each screen the gate takes the frame and, without stepping, that frame's list. The ground of a text is the commonest
// colour in its box once its letters and outline are left out; a text with an outline of its own (at least 8% of its
// size, mostly opaque) is read against the outline over that ground (the measurement of cartwheel-boardgames
// tests/lib/contrast.mjs). A text whose colour shows nowhere in its box is not drawn this frame and is not judged.
// The gate fails on any text under the bar, and on a run where too few texts could be judged.
//
// Controls that must fail: a self-test on a drawn frame (dark words on a yellow pill), and the cart with
// SLEIGH_CONTRAST_CONTROL=1, which draws dark outlined words on a yellow pill over the title.
// The menus the engine's shell draws (the title's items, joining, pause, settings) are the engine's, outside the
// game's audit: their frames are kept in out/sleigh-contrast/ to look at.
//
//   node tests/sleigh-contrast.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { mkdirSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { call, cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

export const TEXT_CONTRAST = 4.5, TEXT_CONTRAST_LARGE = 3.0, TEXT_LARGE_PX = 42, OUTLINE_MIN = 0.08;
const lin = (v) => (v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4);
const luminance = ([r, g, b]) => 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b);
const over = ([r, g, b, a = 1], [R, G, B]) => [r * a + R * (1 - a), g * a + G * (1 - a), b * a + B * (1 - a), 1];
function ratio(fg, bg) {
  const a = luminance(over(fg, bg)), b = luminance(bg);
  return a > b ? (a + 0.05) / (b + 0.05) : (b + 0.05) / (a + 0.05);
}
const hex = (c) => '#' + c.slice(0, 3).map((v) => Math.round(Math.min(1, Math.max(0, v)) * 255).toString(16).padStart(2, '0')).join('');
const dist255 = (p, c) => Math.hypot(p[0] - c[0] * 255, p[1] - c[1] * 255, p[2] - c[2] * 255);

function measureText(img, e) {
  const W = img.w, H = img.h, d = img.rgba;
  const x0 = Math.max(0, Math.floor(e.box[0] * W)), x1 = Math.min(W, Math.ceil(e.box[2] * W));
  const y0 = Math.max(0, Math.floor(e.box[1] * H)), y1 = Math.min(H, Math.ceil(e.box[3] * H));
  const row = { text: e.t, at: e.at, px: e.px, fill: hex(e.c), need: e.px >= TEXT_LARGE_PX ? TEXT_CONTRAST_LARGE : TEXT_CONTRAST };
  if (x1 - x0 < 3 || y1 - y0 < 3) return { ...row, skip: 'off screen' };
  if (e.c[3] < 0.3) return { ...row, skip: 'fading' };
  const oA = e.c[3] < 0.9 && e.c[3] > 0 ? Math.min(1, e.o[3] / e.c[3]) : e.o[3];
  const outlined = oA >= 0.6 && e.ow >= OUTLINE_MIN;
  const area = (x1 - x0) * (y1 - y0);
  let bins, n;
  for (const strict of [true, false]) {
    bins = new Map(), n = 0;
    for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
      const i = (y * W + x) * 4, p = [d[i], d[i + 1], d[i + 2]];
      if (strict && dist255(p, e.c) < 60) continue;
      if (strict && e.o[3] > 0 && dist255(p, e.o) < 40) continue;
      const k = ((p[0] >> 4) << 8) | ((p[1] >> 4) << 4) | (p[2] >> 4);
      let b = bins.get(k);
      if (!b) bins.set(k, (b = [0, 0, 0, 0]));
      b[0] += p[0], b[1] += p[1], b[2] += p[2], b[3]++, n++;
    }
    if (n >= area * 0.3) break;
  }
  if (!n) return { ...row, skip: 'no ground' };
  let best = null;
  for (const b of bins.values()) if (!best || b[3] > best[3]) best = b;
  const bg = [best[0] / best[3] / 255, best[1] / best[3] / 255, best[2] / best[3] / 255, 1];
  const ground = outlined ? over([e.o[0], e.o[1], e.o[2], oA], bg) : bg;
  const ink = over(e.c, ground);
  let lit = 0;
  for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
    const i = (y * W + x) * 4;
    if (dist255([d[i], d[i + 1], d[i + 2]], ink) < 40) lit++;
  }
  if (lit < Math.max(4, area * 0.004)) return { ...row, skip: 'hidden', ground: hex(ground) };
  const r = ratio(e.c[3] < 0.9 ? [e.c[0], e.c[1], e.c[2], 1] : e.c, ground);
  return { ...row, ground: hex(ground), back: hex(bg), outlined, ratio: r, ok: r >= row.need };
}

// self-test: dark words on a yellow pill (no outline) fail; the same words in a dark outline over white pass
function selftest() {
  const W = 240, H = 48, rgba = new Uint8Array(W * H * 4);
  const paint = (ink) => {
    for (let i = 0; i < W * H; i++) rgba.set([255, 214, 51, 255], i * 4);
    for (let x = 12; x < 228; x += 9) for (let y = 12; y < 36; y++)
      for (let k = 0; k < 3; k++) rgba.set([...ink.map((v) => Math.round(v * 255)), 255], (y * W + x + k) * 4);
    return { w: W, h: H, rgba };
  };
  const rec = (c, o, ow) => ({ box: [0, 0, 1, 1], px: 32, c: [...c, 1], o, ow, t: 'Super Streak', at: 'selftest' });
  const dark = [0.55, 0.45, 0.1], navy = [0.05, 0.05, 0.2];
  const a = measureText(paint(dark), rec(dark, [0, 0, 0, 0], 0)), b = measureText(paint(navy), rec(navy, [0, 0, 0, 0], 0));
  const okA = a.ok === false, okB = b.ok === true;
  console.log(`${okA ? 'CONTROL' : 'FAIL'} self-test: dark-gold words on a yellow pill measure ${a.ratio?.toFixed(2)}:1${okA ? ': caught' : ': NOT caught'}`);
  console.log(`${okB ? 'ok  ' : 'FAIL'} self-test: navy words on the pill measure ${b.ratio?.toFixed(2)}:1`);
  return okA && okB;
}
if (!selftest()) process.exit(1);

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sleigh-contrast', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = join(ROOT, 'out/sleigh-contrast');

// a player from the pad: the title (a look), How to play (a look), Credits (a look), Play, joining (a look), the map (a
// look), a whole street (looks: its name, the first deliveries' pops, the HUD mid-street, the street lit), the results
// (a look). Each look returns a shot and the frame's audit.
const PLAYER = `(() => {
  let step = 'title', wait = 10, pulse = 0, looks = [], seen = {}, lastLand = 0, popLooks = 0, doneLooks = 0;
  const tap = (b) => { pulse++; return pulse % 2 ? { [b]: true } : {}; };
  return (f, h, t) => {
    const sc = f['shell.screen'], audit = f['sl.contrast'];
    const look = (name) => { looks.push({ name, frame: t.frame, audit }); return true; };
    let p = {}, shot = false, stop = false;
    if (wait > 0) { wait--; return { ports: [{}], hold: 4, result: { looks } }; }
    if (step === 'title' && sc === 1) {
      shot = look('title'); step = 'howto'; wait = 2;
    } else if (step === 'howto' && sc === 1) {
      p = f['shell.item'] < 1 ? tap('down') : f['shell.item'] > 1 ? tap('up') : tap('south');
    } else if (step === 'howto' && sc === 6) {
      shot = look('how to play'); step = 'back1'; wait = 2;
    } else if (step === 'back1') {
      if (sc === 6) p = tap('east'); else { step = 'credits'; wait = 4; }
    } else if (step === 'credits' && sc === 1) {
      p = f['shell.item'] < 2 ? tap('down') : f['shell.item'] > 2 ? tap('up') : tap('south');
    } else if (step === 'credits' && sc === 6) {
      shot = look('credits'); step = 'back2'; wait = 2;
    } else if (step === 'back2') {
      if (sc === 6) p = tap('east'); else { step = 'play'; wait = 4; }
    } else if (step === 'play' && sc === 1) {
      p = f['shell.item'] > 0 ? tap('up') : tap('south');
    } else if (sc === 2) {
      if (f['shell.players'] < 1) p = tap('south'); else if (!seen.join) { seen.join = 1; shot = look('join'); wait = 2; } else p = tap('start');
    } else if (sc === 3 && f['sl.state'] === 0) {
      step = 'map';
      if (!seen.map) { seen.map = 1; wait = 20; } else if (!seen.mapshot) { seen.mapshot = 1; shot = look('map'); wait = 2; }
      else p = f['sl.pick'] > 0 ? tap('left') : tap('south');
    } else if (sc === 3 && f['sl.state'] === 1) {
      step = 'street';
      const tk = f['sl.ticks'];
      if (!seen.name && tk > 60) { seen.name = 1; shot = look('street name'); }
      if (f['fx.landings'] > lastLand) { lastLand = f['fx.landings']; if (popLooks < 3) popLooks++, wait = 2, seen['pop' + popLooks] = 1, shot = look('delivery ' + popLooks); }
      if (!seen.mid && tk > 1500) { seen.mid = 1; shot = look('mid street'); }
      if (f['sl.done'] && ++doneLooks === 15 && !seen.lit) { seen.lit = 1; shot = look('street lit'); }
      const dx = f['cue.dx'][0], on = f['cue.on'][0], sy = f['cue.sy'][0];
      if (dx > 0.6) p.right = true; else if (dx < -0.6) p.left = true;
      if (sy > 14.5) p.down = true; else if (sy < 12) p.up = true;
      if (on) p.south = (t.look % 2) === 0;
    } else if (sc === 3 && f['sl.state'] === 2) {
      if (!seen.res) { seen.res = 1; wait = 30; } else { shot = look('results'); stop = true; }
    }
    return { ports: [p], hold: 4, shot, stop, result: { looks } };
  };
})()`;
const FIELDS = ['shell.screen', 'shell.item', 'shell.players', 'sl.state', 'sl.pick', 'sl.ticks', 'sl.done', 'sl.contrast', 'cue.dx', 'cue.on', 'cue.sy', 'fx.landings'];

async function run(gpu, control) {
  const tag = `${gpu}${control ? '-control' : ''}`, dir = join(OUT, tag);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  const session = `sleigh-contrast-${tag}-${process.pid}`;
  const env = `env SLEIGH_CONTRAST_AUDIT=1 SLEIGH_FRIENDLY=1 SLEIGH_SEED=3${control ? ' SLEIGH_CONTRAST_CONTROL=1' : ''}`;
  try {
    await call('loadMedia', { platform: 'wasmcart', path: cartPath('sleigh'), wgpu: gpu === 'webgpu', gpuPower: 'low-power', deterministicSeed: 5, firstCommand: env }, session);
    const r = await call('input', { op: 'policy', script: PLAYER,
      every: 4, maxFrames: control ? 200 : 9000, fields: FIELDS, seed: 3, shots: { dir, prefix: 'f' } }, session, { timeoutMs: 1800000 });
    const looks = (r.result && r.result.looks) || [];
    const files = readdirSync(dir).filter((n) => n.endsWith('.png'));
    const rows = [];
    for (const lk of looks) {
      const file = files.find((n) => n.includes(`-${String(lk.frame).padStart(6, '0')}-`));
      if (!file) { rows.push({ look: lk.name, error: `no frame for look at ${lk.frame}` }); continue; }
      let audit = [];
      try { audit = JSON.parse(String(lk.audit || '[]').split('\u0000')[0] || '[]'); } catch (e) { rows.push({ look: lk.name, error: `audit not JSON: ${e.message}` }); continue; }
      const img = readPng(join(dir, file));
      for (const e of audit) rows.push({ look: lk.name, file, ...measureText(img, e) });
    }
    writeFileSync(join(dir, 'findings.json'), JSON.stringify(rows, null, 1));
    return { rows, looks: looks.map((l) => l.name) };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

let failed = 0;
const ok = (good, line) => { if (!good) failed++; console.log(`${good ? 'ok  ' : 'FAIL'} ${line}`); };
for (const gpu of gpusArg(process.argv)) {
  const { rows, looks } = await run(gpu, false);
  const judged = rows.filter((r) => typeof r.ok === 'boolean'), bad = judged.filter((r) => !r.ok), errs = rows.filter((r) => r.error);
  const texts = new Set(judged.map((r) => r.text));
  console.log(`  ${gpu}: looks ${looks.join(', ')}`);
  for (const r of judged) console.log(`    ${r.ok ? 'ok  ' : 'LOW '} ${r.look.padEnd(12)} ${r.ratio.toFixed(2)}:1 (need ${r.need}) ${r.px.toFixed(0)} px ${r.fill} on ${r.ground}${r.outlined ? ' (outline)' : ''} "${r.text}" ${r.at}`);
  for (const r of errs) console.log(`    ERR  ${r.look}: ${r.error}`);
  ok(looks.includes('results') && looks.includes('title') && looks.includes('map') && texts.size >= 15 && !errs.length,
    `${gpu}: ${looks.length} screens, ${judged.length} texts judged (${texts.size} different)`);
  ok(!bad.length, `${gpu}: every text holds the bar${bad.length ? `; under it: ${bad.map((r) => `"${r.text}" ${r.ratio.toFixed(2)}:1 at ${r.at} (${r.look})`).join('; ')}` : ''}`);
  const c = await run(gpu, true);
  const cbad = c.rows.filter((r) => r.ok === false && r.text.startsWith('Super Streak'));
  ok(cbad.length > 0, `${gpu} control: dark words on a yellow pill are caught (${cbad.map((r) => `${r.ratio.toFixed(2)}:1`).join(', ') || 'NOT caught'})`);
}
process.exit(failed ? 1 : 0);
