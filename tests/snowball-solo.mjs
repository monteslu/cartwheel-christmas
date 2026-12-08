// Snowpal Scramble (snowball): a child alone gets a snowball fight, on romdev (GL and WebGPU).
//
// The way a person alone starts a game, from a first run: the title, Play, Join with pad 1, Start, ready, the count,
// then ten seconds of the round with pad 1 idle. Read on the way (debug fields): the join screen's seats
// (shell.join_kind: 2 + level is a computer snowman), the round's seats (game.players, player.cpu), the snowmen
// drawn (world.stats[0]) and the snowballs flying (world.stats[1]) at looks through the round, and the hits.
// Pass: the join screen shows the other three seats filled with Easy computer snowmen; the round has at least three
// snowmen, all drawn; snowballs in the air at a quarter or more of the looks (every 20 frames); the computer snowmen
// score hits.
// CONTROL that must fail: 0.6.0's empty yard (SNOWBALL_ALONE=1: no default seats, no fill): one snowman.
//
//   node tests/snowball-solo.mjs [--gpu gl|webgpu|both] [--shots <dir>]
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
const MIN_SNOWMEN = 3;
if (!existsSync(CART)) { console.error(`FAIL no cart ${CART} (scripts/build.sh snowball)`); process.exit(1); }
if (SHOTS) mkdirSync(SHOTS, { recursive: true });

const FIELDS = ['game.state', 'game.players', 'player.cpu', 'world.stats', 'player.hits'];
const idle = (frames) => ({ input: { ports: [{}] }, frames });
const press = (b) => ({ input: { ports: [{ [b]: true }] }, frames: 4 });

async function run(gpu, control) {
  const session = `sb-solo-${gpu}-${control ? 'control' : 'run'}-${process.pid}`;
  const env = `env SNOWBALL_SEED=5${control ? ' SNOWBALL_ALONE=1' : ''}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: CART, gpuPower: 'low-power', wgpu: gpu === 'webgpu', firstCommand: env }, session);
  if ((loaded.gpu || gpu) !== gpu) throw new Error(`asked for ${gpu}, ran on ${loaded.gpu}`);
  try {
    const shot = (name) => (SHOTS ? { shot: join(SHOTS, `solo-${gpu}${control ? '-control' : ''}-${name}.png`) } : {});
    /* title (300) Play (south) -> join; south joins pad 1; Start plays; the ready card: south; the count; the round */
    const steps = [idle(300), press('south'), idle(90), press('south'), idle(60), press('start'), idle(120), press('south'), idle(240 + 600)];
    const looks = [{ frame: 450, fields: ['shell.join_kind'], ...shot('join') }];
    for (let f = 880; f <= 1420; f += 20) looks.push({ frame: f, fields: FIELDS, ...(f === 1060 ? shot('round') : {}) });
    const r = await call('input', { op: 'sequence', steps, looks }, session, { timeoutMs: 900000 });
    return r.lookResults.map((l) => ({ frame: l.frame, ...l.fields }));
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}

function judge(looks) {
  const join = looks[0]['shell.join_kind'].slice(0, 4), round = looks.slice(1);
  const last = round[round.length - 1];
  const players = last['game.players'], cpus = last['player.cpu'].slice(0, players).filter((c) => c >= 0).length;
  const drawn = Math.min(...round.map((l) => l['world.stats'][0]));
  const flying = round.filter((l) => l['world.stats'][1] > 0).length;
  const cpuHits = last['player.hits'].slice(1, players).reduce((a, b) => a + Math.max(0, b), 0);
  const inPlay = round.every((l) => l['game.state'] === 21);
  return { join, players, cpus, drawn, flying, looks: round.length, cpuHits, inPlay };
}

let failed = 0;
for (const gpu of GPUS) {
  const a = judge(await run(gpu, false));
  const joinOk = a.join[0] === 0 && a.join.slice(1).every((k) => k === 2);
  const ok = joinOk && a.inPlay && a.players >= MIN_SNOWMEN && a.drawn >= MIN_SNOWMEN && a.flying >= a.looks / 4 && a.cpuHits >= 1;
  console.log(`${ok ? 'ok  ' : 'FAIL'} solo ${gpu}: join seats ${a.join.join(',')} (0 empty, 2 an Easy computer), round of ${a.players} snowmen (${a.cpus} computers), at least ${a.drawn} drawn at every look, snowballs flying at ${a.flying} of ${a.looks} looks, ${a.cpuHits} hits by the computers`);
  if (!ok) failed++;
  const c = judge(await run(gpu, true));
  const caught = !(c.players >= MIN_SNOWMEN && c.drawn >= MIN_SNOWMEN);
  console.log(`${caught ? 'CONTROL' : 'FAIL control'} solo ${gpu} with 0.6.0's empty yard: join seats ${c.join.join(',')}, round of ${c.players} snowmen, ${c.drawn} drawn${caught ? ' (caught)' : ' (not caught: the check cannot fail)'}`);
  if (!caught) failed++;
}
process.exit(failed ? 1 : 0);
