// Snowpal Scramble (snowball): every word on the screen reads, on romdev (GL and WebGPU).
//
// The rule (tests/lib/contrast.mjs, from cartwheel-boardgames): 4.5:1 against what the text sits on, 3:1 for large
// text (42 px and up at 1080 lines); an outlined text is read against its outline.
// The HUD notes every text it draws (hud.c's audit, the debug field hud.contrast: box, colour, outline, size, words),
// and the check finds each text's ground in the very frame (a screenshot and the read with no step between). The
// shell draws the title's list and subtitle, the hint line at the foot (title, pages, join) and the join screen's seat cards: their words are read from
// the frame in the boxes the game publishes (menu.box, menu.seat_box): the box's commonest colour against the colour
// that stands out most from it.
// Frames: the title's How to play and Credits pages, the join screen (a pad joined, three computer seats), and a solo
// round on the cart's own switches (one person, three Easy snowmen, a 30 second round): the ready card, the 3-2-1 and
// Go!, play with its tags, chips, clock and popups, the snow storm's banner, Time! and the awards.
// Pass: no text under the rule, and at least 40 texts judged (a check that sees nothing fails).
// CONTROL that must fail: SNOWBALL_LOW_CONTRAST=1 (every HUD word pale cream, no outline).
//
//   node tests/snowball-contrast.mjs [--gpu gl|webgpu|both] [--shots <dir>]
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { call } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';
import { measureFrame, ratio, hex, TEXT_CONTRAST } from './lib/contrast.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const CART = join(ROOT, 'build/cart-wgpu/carts/snowball.wasc');
const GPUS = opt('--gpu', 'both') === 'both' ? ['gl', 'webgpu'] : [opt('--gpu', 'gl')];
const SHOTS = resolve(opt('--shots', join(ROOT, 'out/gate/snowball-contrast')));
const MIN_JUDGED = 40;
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART} (scripts/build.sh snowball)`); process.exit(1); }
mkdirSync(SHOTS, { recursive: true });

const idle = (frames, p = {}) => ({ input: { ports: [p] }, frames });
const press = (b, frames = 4) => ({ input: { ports: [{ [b]: true }] }, frames });

function decode(v) {
  let s = v;
  if (Array.isArray(v)) s = Buffer.from(v).toString('utf8');
  else if (v && typeof v === 'object' && typeof v.hex === 'string') s = Buffer.from(v.hex, 'hex').toString('utf8');
  else if (v && typeof v === 'object') s = v.text ?? v.string ?? '';
  s = String(s ?? '');
  if (/^[0-9a-f]+$/i.test(s) && s.length % 2 === 0) s = Buffer.from(s, 'hex').toString('utf8');
  const z = s.indexOf('\0');
  s = z >= 0 ? s.slice(0, z) : s;
  return s ? JSON.parse(s) : { texts: [] };
}

/* a shell-drawn card: its commonest colour (the card) against the colour standing out most from it (its words) */
function measureCard(img, box) {
  const { w, h, rgba } = img, k = h / 1080;
  const x0 = Math.max(0, Math.round(box[0] * k)), y0 = Math.max(0, Math.round(box[1] * k)), x1 = Math.min(w, Math.round(box[2] * k)), y1 = Math.min(h, Math.round(box[3] * k));
  if (x1 - x0 < 8 || y1 - y0 < 8) return null;
  const bins = new Map();
  let n = 0;
  for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
    const i = (y * w + x) * 4, key = (rgba[i] >> 3) << 10 | (rgba[i + 1] >> 3) << 5 | (rgba[i + 2] >> 3);
    const b = bins.get(key) || [0, 0, 0, 0];
    b[0] += rgba[i], b[1] += rgba[i + 1], b[2] += rgba[i + 2], b[3]++;
    bins.set(key, b), n++;
  }
  const cols = [...bins.values()].map((b) => [b[0] / b[3] / 255, b[1] / b[3] / 255, b[2] / b[3] / 255, b[3] / n]).sort((a, b) => b[3] - a[3]);
  const ground = cols[0];
  let best = null;
  for (const c of cols.slice(1)) if (c[3] >= 0.01) { const r = ratio([c[0], c[1], c[2], 1], ground); if (!best || r > best.r) best = { r, c }; }
  return best && { ratio: best.r, ground: hex(ground), fill: hex(best.c), ok: best.r >= TEXT_CONTRAST };
}

async function run(gpu, control) {
  const tag = `${gpu}${control ? '-control' : ''}`;
  const rows = [], cards = [];
  const looks = (name, frames) => frames.map((f, i) => ({ frame: f, shot: join(SHOTS, `${tag}-${name}-${i}.png`), fields: ['hud.contrast', 'menu.seat_box', 'menu.box', 'game.state'] }));
  const take = async (session, steps, lk) => {
    const r = await call('input', { op: 'sequence', steps, looks: lk }, session, { timeoutMs: 900000 });
    for (const l of r.lookResults || []) {
      const shot = l.shots && l.shots[0] && l.shots[0].path;
      if (!shot || !l.fields) continue;
      const img = readPng(shot), audit = decode(l.fields['hud.contrast']);
      for (const row of measureFrame(img, audit)) rows.push({ ...row, shot });
      const sb = l.fields['menu.seat_box'] || [], mb = l.fields['menu.box'] || [];
      for (let s = 0; s < 4; s++) {
        const m = sb[s * 4 + 2] > 0 ? measureCard(img, sb.slice(s * 4, s * 4 + 4)) : null;
        if (m) cards.push({ ...m, seat: s, shot });
      }
      for (let b = 0; b < 3; b++) {
        const m = mb[b * 4 + 2] > 0 ? measureCard(img, mb.slice(b * 4, b * 4 + 4)) : null;
        if (m) cards.push({ ...m, seat: ['title list', 'hint line', 'subtitle'][b], shot });
      }
    }
  };
  /* the menus: the title's pages, then the join screen */
  {
    const session = `sb-contrast-menu-${tag}-${process.pid}`;
    const loaded = await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: `env SNOWBALL_SEED=5${control ? ' SNOWBALL_LOW_CONTRAST=1' : ''}` }, session);
    if ((loaded.gpu || gpu) !== gpu) throw new Error(`asked for ${gpu}, ran on ${loaded.gpu}`);
    try {
      /* title (Play, How to play, Credits, Settings, Quit): down to How to play, open, back, down to Credits, open, back, up
       * to Play, open (join), join pad 1 */
      const steps = [idle(300), press('down'), idle(20), press('south'), idle(60), press('east'), idle(30), press('down'), idle(20), press('south'), idle(60),
        press('east'), idle(30), press('up'), idle(10), press('up'), idle(20), press('south'), idle(60), press('south'), idle(60)];
      await take(session, steps, [looks('title', [290])[0], looks('howto', [380])[0], looks('credits', [500])[0], looks('join', [700])[0]]);
    } finally { await call('host', { op: 'shutdown' }, session).catch(() => {}); }
  }
  /* a solo round */
  {
    const session = `sb-contrast-round-${tag}-${process.pid}`;
    await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu',
      firstCommand: `env SNOWBALL_SEATS=p,c0,c0,c0 SNOWBALL_ROUND=30 SNOWBALL_SEED=5${control ? ' SNOWBALL_LOW_CONTRAST=1' : ''}` }, session);
    try {
      await call('frame', { op: 'step', frames: 30 }, session);
      const steps = [idle(90), press('south', 3), idle(60)];
      for (let k = 0; k < 30; k++) steps.push(idle(40, { right: k % 4 < 2, left: k % 4 >= 2 }), press('south', 3), idle(17));
      steps.push(idle(900));
      const frames = [60, 160, 250, 330, 600, 900, 1100, 1300, 1500, 1700, 1900, 2050, 2150, 2200, 2400, 2600, 2800];
      await take(session, steps, looks('round', frames));
    } finally { await call('host', { op: 'shutdown' }, session).catch(() => {}); }
  }
  return { rows, cards };
}

function judge(gpu, control, { rows, cards }) {
  const judged = rows.filter((r) => !r.skip), bad = judged.filter((r) => !r.ok), badCards = cards.filter((c) => !c.ok);
  const worst = new Map();
  for (const r of bad) { const k = `${r.text}|${r.fill}`; if (!worst.has(k) || worst.get(k).ratio > r.ratio) worst.set(k, r); }
  const min = judged.reduce((m, r) => Math.min(m, r.ratio), Infinity), minCard = cards.reduce((m, c) => Math.min(m, c.ratio), Infinity);
  writeFileSync(join(SHOTS, `${gpu}${control ? '-control' : ''}.json`), JSON.stringify({ judged, cards }, null, 1));
  const ok = bad.length === 0 && badCards.length === 0 && judged.length >= MIN_JUDGED && cards.length >= 10;
  const lines = [...worst.values()].slice(0, 8).map((r) => `  "${r.text}" ${r.px.toFixed(0)} px ${r.fill} on ${r.ground}: ${r.ratio.toFixed(2)}:1 (needs ${r.need}) ${r.shot}`);
  return { ok, msg: `${judged.length} texts judged (${rows.length - judged.length} skipped), lowest ${min.toFixed(2)}:1, ${bad.length} under the rule; ${cards.length} menu boxes (title list and subtitle, hint lines, seat cards), lowest ${minCard.toFixed(2)}:1${lines.length ? '\n' + lines.join('\n') : ''}` };
}

let failed = 0;
for (const gpu of GPUS) {
  const a = judge(gpu, false, await run(gpu, false));
  console.log(`${a.ok ? 'ok  ' : 'FAIL'} contrast ${gpu}: ${a.msg}`);
  if (!a.ok) failed++;
  const c = judge(gpu, true, await run(gpu, true));
  console.log(`${!c.ok ? 'CONTROL' : 'FAIL control'} contrast ${gpu} with every HUD word pale cream: ${c.msg.split('\n')[0]}${!c.ok ? ' (caught)' : ' (not caught: the check cannot fail)'}`);
  if (c.ok) failed++;
}
process.exit(failed ? 1 : 0);
