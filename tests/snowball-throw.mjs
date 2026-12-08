// Snowpal Scramble (snowball): a throw a child can follow, on romdev (GL and WebGPU).
//
// Three people (pads 1 to 3) say ready and stand still in their corners. Pad 1 holds throw for a big ball (a
// knock-back), then taps throw (the third hit: that snowman flops and rebuilds); each throw goes to the snowman the aim
// picks, across the yard over the walls between. The cart follows pad 1's last throw tick by tick (throw.track,
// throw.path: the ball's place on the screen) and the last hit on anyone (hit.react); screenshots through both
// flights when --shots is given.
// Pass, the tap: it hits the snowman it was thrown at; the ball is in the frame every tick of its flight and never smaller than
// MIN_R px (radius, of 1080 lines); it rises at least MIN_PEAK cm over the mitten and its path on the screen bows at
// least MIN_BOW px off the straight line from mitten to snowman; a shadow under it the whole way. The hit rocks the
// snowman at least MIN_TILT mrad. The big ball knocks it back at least MIN_KNOCK cm and takes a chunk of its snow
// (its size at most 90%).
// CONTROL that must fail: 0.6.0's throw (SNOWBALL_OLD_THROW=1).
//
//   node tests/snowball-throw.mjs [--gpu gl|webgpu|both] [--shots <dir>]
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { existsSync, mkdirSync } from 'node:fs';
import { call } from './lib/romdev.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const CART = join(ROOT, 'build/cart-wgpu/carts/snowball.wasc');
const GPUS = opt('--gpu', 'both') === 'both' ? ['gl', 'webgpu'] : [opt('--gpu', 'gl')];
const SHOTS = opt('--shots', '') && resolve(opt('--shots', ''));
const MIN_R = 9, MIN_PEAK = 50, MIN_BOW = 25, MIN_TILT = 250, MIN_KNOCK = 80;
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART} (scripts/build.sh snowball)`); process.exit(1); }
if (SHOTS) mkdirSync(SHOTS, { recursive: true });

const FIELDS = ['game.state', 'throw.track', 'throw.path', 'hit.react', 'player.hits'];
const three = (p0) => [p0, {}, {}];

async function run(gpu, control) {
  const session = `sb-throw-${gpu}-${control ? 'control' : 'run'}-${process.pid}`;
  const env = `env SNOWBALL_SEATS=p,p,p SNOWBALL_ROUND=60 SNOWBALL_SEED=4${control ? ' SNOWBALL_OLD_THROW=1' : ''}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: env }, session);
  if ((loaded.gpu || gpu) !== gpu) throw new Error(`asked for ${gpu}, ran on ${loaded.gpu}`);
  try {
    await call('frame', { op: 'step', frames: 60 }, session);
    const tag = `${gpu}${control ? '-control' : ''}`;
    /* ready (every pad), the count, then the big ball (held 44 ticks) from 300 and the tap at 460 */
    const steps = [
      { input: { ports: three({}) }, frames: 14 },
      { input: { ports: [{ south: true }, { south: true }, { south: true }] }, frames: 4 }, { input: { ports: three({}) }, frames: 282 },
      { input: { ports: three({ south: true }) }, frames: 44 }, { input: { ports: three({}) }, frames: 116 },
      { input: { ports: three({ south: true }) }, frames: 3 }, { input: { ports: three({}) }, frames: 200 },
    ];
    const looks = [{ frame: 440, fields: FIELDS }, { frame: 560, fields: FIELDS }];
    if (SHOTS) {
      for (let f = 330; f <= 400; f += 5) looks.push({ frame: f, shot: join(SHOTS, `throw-${tag}-big-${f}.png`) });
      for (let f = 459; f <= 500; f += 3) looks.push({ frame: f, shot: join(SHOTS, `throw-${tag}-tap-${f}.png`) });
      for (let f = 520; f <= 660; f += 14) looks.push({ frame: f, shot: join(SHOTS, `throw-${tag}-flop-${f}.png`) });
      looks.sort((a, b) => a.frame - b.frame);
    }
    const r = await call('input', { op: 'sequence', steps, looks }, session, { timeoutMs: 900000 });
    const got = r.lookResults.filter((l) => l.fields && l.fields['throw.track']).map((l) => l.fields);
    return { big: got[0], tap: got[1] };
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

function measure(f) {
  const t = f['throw.track'], path = f['throw.path'], hit = f['hit.react'];
  const pts = [];
  for (let i = 0; i < Math.min(t[1], path.length / 2); i++) pts.push([path[i * 2], path[i * 2 + 1]]);
  let bow = 0;
  if (pts.length > 2) {
    const [a, b] = [pts[0], pts[pts.length - 1]], dx = b[0] - a[0], dy = b[1] - a[1], l = Math.hypot(dx, dy) || 1;
    for (const p of pts) bow = Math.max(bow, Math.abs((p[0] - a[0]) * dy - (p[1] - a[1]) * dx) / l);
  }
  return { state: t[0], ticks: t[1], onScreen: t[2], peak: t[3], minR: t[4], end: t[5], target: t[6], shadow: t[9], bow: Math.round(bow),
           victim: hit[0], tilt: hit[1], knock: hit[2], size: hit[3] };
}
const okTap = (m) => m.state === 2 && m.end === 2 && m.target >= 1 && m.ticks >= 10 && m.onScreen === m.ticks && m.minR >= MIN_R &&
  m.peak >= MIN_PEAK && m.bow >= MIN_BOW && m.shadow === 1 && m.victim === m.target && m.tilt >= MIN_TILT;
const okBig = (m) => m.end === 2 && m.victim === m.target && m.knock >= MIN_KNOCK && m.size <= 90;
const show = (m) => `${m.ticks} ticks, ${m.onScreen} in the frame, radius >= ${m.minR} px, peak +${m.peak} cm, bow ${m.bow} px, shadow ${m.shadow}, ended ${['on the snow', 'on a wall or fir', 'on a snowman'][m.end] ?? m.end} (target ${m.target}); hit on ${m.victim}: lean ${m.tilt} mrad, size ${m.size}%, slid ${m.knock} cm`;

let failed = 0;
for (const gpu of GPUS) {
  const a = await run(gpu, false);
  const tap = measure(a.tap), big = measure(a.big);
  const ok = okTap(tap) && okBig(big);
  console.log(`${ok ? 'ok  ' : 'FAIL'} throw ${gpu}: tap: ${show(tap)}\n     big ball: ${show(big)}`);
  if (!ok) failed++;
  const c = await run(gpu, true);
  const ct = measure(c.tap), cb = measure(c.big);
  const caught = !(okTap(ct) && okBig(cb));
  console.log(`${caught ? 'CONTROL' : 'FAIL control'} throw ${gpu} with 0.6.0's throw: tap: ${show(ct)}\n     big ball: ${show(cb)}${caught ? ' (caught)' : ' (not caught: the check cannot fail)'}`);
  if (!caught) failed++;
}
process.exit(failed ? 1 : 0);
