// Snowpal Scramble (snowball): the camera keeps every snowman big enough to read, on romdev (GL and WebGPU).
//
// The worst spread: four people each push their snowman into a corner of the yard and keep pushing (the snowmen stay
// near each other, so they are held back before the corners; the camera goes no wider than its widest view). At a
// schedule of looks the cart reports each snowman's height on the screen (view.size: feet to hat, pixels of a
// 1080-line frame) and whether it is out of the frame (view.out: its chip at the screen's edge is up).
// Pass: every snowman is in the frame and at least MIN_SIZE tall at every look.
// The ready card: its how-to panel (ready.panel) covers no snowman (view.box) and not the pond (view.pond).
// CONTROLS that must fail: the same push with the old widest view (SNOWBALL_CAM_FAR=17) and the snowmen let go to the
// corners (SNOWBALL_NO_LEASH=1) leaves a snowman under MIN_SIZE; the old how-to panel's place (the middle of the
// screen, 660 x 380 at 30% down) covers the pond or a snowman.
//
//   node tests/snowball-framing.mjs [--gpu gl|webgpu|both] [--shots <dir>]
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { existsSync, mkdirSync } from 'node:fs';
import { call } from './lib/romdev.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const CART = join(ROOT, 'build/cart-wgpu/carts/snowball.wasc');
const GPUS = opt('--gpu', 'both') === 'both' ? ['gl', 'webgpu'] : [opt('--gpu', 'gl')];
const SHOTS = opt('--shots', '');
const MIN_SIZE = 190;
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART} (scripts/build.sh snowball)`); process.exit(1); }
if (SHOTS) mkdirSync(SHOTS, { recursive: true });

const FIELDS = ['game.state', 'view.size', 'view.out', 'view.box', 'view.pond', 'ready.panel', 'player.pos'];
const CORNERS = [{ up: true, left: true }, { up: true, right: true }, { down: true, left: true }, { down: true, right: true }];
const all = (o) => [o, o, o, o];

async function run(gpu, control) {
  const session = `sb-framing-${gpu}-${control ? 'control' : 'run'}-${process.pid}`;
  const env = `env SNOWBALL_SEATS=p,p,p,p SNOWBALL_ROUND=60 SNOWBALL_SEED=4${control ? ' SNOWBALL_CAM_FAR=17 SNOWBALL_NO_LEASH=1' : ''}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: env }, session);
  if ((loaded.gpu || gpu) !== gpu) throw new Error(`asked for ${gpu}, ran on ${loaded.gpu}`);
  try {
    await call('frame', { op: 'step', frames: 60 }, session);
    const shot = (name) => (SHOTS ? { shot: join(SHOTS, `framing-${gpu}${control ? '-control' : ''}-${name}.png`) } : {});
    const looks = [{ frame: 12, fields: FIELDS, ...shot('ready') }];
    for (const f of [520, 580, 640, 700]) looks.push({ frame: f, fields: FIELDS, ...(f === 700 ? shot('spread') : {}) });
    const r = await call('input', { op: 'sequence', steps: [
      { input: { ports: all({}) }, frames: 14 },
      { input: { ports: all({ south: true }) }, frames: 4 }, { input: { ports: all({}) }, frames: 4 },
      { input: { ports: all({ south: true }) }, frames: 4 }, { input: { ports: all({}) }, frames: 200 },
      { input: { ports: CORNERS }, frames: 480 } ], looks }, session, { timeoutMs: 900000 });
    return r.lookResults.map((l) => ({ frame: l.frame, ...l.fields }));
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

const overlaps = (a, b) => a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
let failed = 0;
for (const gpu of GPUS) {
  const looks = await run(gpu, false);
  const ready = looks[0], spread = looks.slice(1);
  /* the ready card: its panel against each snowman's box, and the old panel's place against the same boxes (control) */
  const p = ready['ready.panel'], panel = [p[0], p[1], p[0] + p[2], p[1] + p[3]];
  const old = [960 - 330, 1080 * 0.3, 960 + 330, 1080 * 0.3 + 380];
  const boxes = [0, 1, 2, 3].map((i) => ready['view.box'].slice(i * 4, i * 4 + 4)).filter((b) => b[0] >= 0);
  const pond = ready['view.pond'];
  boxes.push(pond); /* the pond is kept clear too */
  const covered = boxes.filter((b) => overlaps(panel, b)).length, oldCovered = boxes.filter((b) => overlaps(old, b)).length;
  const okReady = ready['game.state'] >= 10 && ready['game.state'] < 20 && p[2] > 0 && boxes.length === 5 && pond[2] > pond[0] && covered === 0;
  console.log(`${okReady ? 'ok  ' : 'FAIL'} framing ${gpu} ready card: panel ${p.join(',')} covers ${covered} of the ${boxes.length - 1} snowmen and the pond`);
  if (!okReady) failed++;
  const oldCaught = oldCovered > 0;
  console.log(`${oldCaught ? 'CONTROL' : 'FAIL control'} framing ${gpu} ready card: the old panel's place covers ${oldCovered} of the snowmen and the pond${oldCaught ? ' (caught)' : ' (not caught: the check cannot fail)'}`);
  if (!oldCaught) failed++;
  const minSize = Math.min(...spread.flatMap((l) => l['view.size']));
  const outs = spread.reduce((n, l) => n + l['view.out'].reduce((a, b) => a + b, 0), 0);
  const last = spread[spread.length - 1];
  const ok = spread.every((l) => l['game.state'] >= 20) && minSize >= MIN_SIZE && outs === 0;
  console.log(`${ok ? 'ok  ' : 'FAIL'} framing ${gpu} at the widest spread: smallest snowman ${minSize} px (at least ${MIN_SIZE}), ${outs} out of the frame; sizes ${last['view.size'].join(',')}, positions (cm) ${last['player.pos'].join(',')}`);
  if (!ok) failed++;
  const c = (await run(gpu, true)).slice(1);
  const cMin = Math.min(...c.flatMap((l) => l['view.size']));
  const caught = cMin < MIN_SIZE;
  console.log(`${caught ? 'CONTROL' : 'FAIL control'} framing ${gpu} with the old widest view and no hold: smallest snowman ${cMin} px${caught ? ' (caught)' : ' (not caught: the check cannot fail)'}`);
  if (!caught) failed++;
}
process.exit(failed ? 1 : 0);
