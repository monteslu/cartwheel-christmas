// Lantern Choir played whole on romdev, GL and WebGPU, through the pads: a bot in each person's seat (romdev's input
// policy, one look a frame) that sees only what the screen shows: each lane's next note (its height, cue.y, and kind:
// a star, a bell, or a hold under way, cue.kind) and the ring round the lantern (cue.ring_y), the heights the HUD draws
// them at. It presses the button the note shows as the note reaches the ring and holds a long note to its tail's end.
//
//   full-1p      one person, three computer carolers: the carol is sung to its end and the results come up, every
//                house lit with three stars and its door open, the person's notes nearly all sung;
//   full-4p      four people: the same with every lane played through the pads;
//   bells-more   three people on Deck the Halls on the "More" charts, the handbells rung with their own button: three
//                stars a house;
//   newcomer     one person who reacts late and unevenly (40 to 160 ms after the note reaches the ring), now and
//                then misses a note and presses only the sing button: finishes carol one with at least a star at
//                every house (a first-timer gets the reward from on-screen cues alone);
//   controls     the same bot 260 ms late (must fail: notes missed, stars lost), and a person who never presses (must
//                fail: no stars, no door).
//
//   node tests/carols-play.mjs [--gpu gl|webgpu|gl,webgpu] [--only full-1p,newcomer,...]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { call, gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'carols-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const only = (() => { const i = process.argv.indexOf('--only'); return i > 0 ? process.argv[i + 1].split(',') : null; })();

// the bot: lag (ms after the note reaches the ring), spread (ms of uneven reaction), miss (share of notes let go),
// bellsToo (presses the bell button on bell notes)
const BOT = (cfg) => `(() => {
  const C = ${JSON.stringify(cfg)};
  let s = 7;
  const rnd = () => ((s = (s * 1103515245 + 12345) % 2147483648) / 2147483648);
  const st = [0, 1, 2, 3].map(() => ({ wait: -1, btn: 0, hold: false, lastY: -1 }));
  return (f, hist, t) => {
    const ports = [];
    for (let p = 0; p < C.people; p++) {
      const S = st[p], y = f['cue.y'][p], ring = f['cue.ring_y'][p], kind = f['cue.kind'][p], hold = f['cue.hold'][p];
      const port = {};
      if (S.hold) {
        /* a long note: held until its tail's end comes down to the ring */
        if (kind === 3 && hold < ring - 4) port[S.btn] = true; else S.hold = false;
      }
      if (S.wait > 0) { S.wait--; if (S.wait === 0) { port[S.btn] = true; S.hold = S.isHold; } }
      else if (S.wait <= 0 && (kind === 1 || kind === 2) && y >= ring - 8 && y !== S.lastY && !S.hold) {
        S.lastY = y;
        if (!(C.miss > 0 && rnd() < C.miss)) {
          const lag = C.lag + C.spread * rnd();
          S.btn = kind === 2 && C.bellsToo ? 'west' : 'south';
          S.isHold = f['cue.hold'][p] > 0;
          S.wait = Math.max(1, Math.round(lag / 16.67));
          if (S.wait === 0) { port[S.btn] = true; S.hold = S.isHold; }
        }
      }
      ports.push(port);
    }
    return { ports, stop: f['cn.phase'] === 3 };
  };
})()`;

async function play(gpu, name, people, cfg, env = 'CAROLS_SONG=0') {
  const h = await openCart('carols_auto', { gpu, seed: null, tag: `play-${name}-${gpu}`, load: { firstCommand: `env ${env} CAROLS_PEOPLE=${people} CAROLS_CPU=1 CAROLS_LOOPS=1` } });
  try {
    await h.step(30);
    const r = await call('input', { op: 'policy', every: 1, maxFrames: 9000, script: BOT({ people, ...cfg }),
      fields: ['cue.y', 'cue.ring_y', 'cue.kind', 'cue.hold', 'cn.phase'] }, h.session, { timeoutMs: 1800000 });
    await h.step(60);
    const s = await h.state();
    return { phase: s['cn.phase'], done: s['cn.carols_done'], stars: s['cn.stars'], door: s['cn.door'], great: s['cn.great'], good: s['cn.good'], miss: s['cn.miss'],
             cpu: s['cn.cpu'], people: s['cn.people'], frames: r.framesRun, stopped: r.stopped && r.stopped.reason };
  } finally { await h.close(); }
}
const fmt = (r) => `stars ${JSON.stringify(r.stars)} doors ${JSON.stringify(r.door)} great ${JSON.stringify(r.great)} good ${JSON.stringify(r.good)} missed ${JSON.stringify(r.miss)} (${r.frames} frames, results ${r.phase === 3})`;
const sum = (a, n) => a.slice(0, n).reduce((x, y) => x + y, 0);

const CASES = [
  { name: 'full-1p', people: 1, cfg: { lag: 0, spread: 0, miss: 0, bellsToo: true },
    check: (r) => r.phase === 3 && r.done === 1 && r.people === 1 && r.stars.every((x) => x === 3) && r.door.every(Boolean) && sum(r.miss, 1) <= 2 },
  { name: 'full-4p', people: 4, cfg: { lag: 0, spread: 0, miss: 0, bellsToo: true },
    check: (r) => r.phase === 3 && r.done === 1 && r.people === 4 && r.stars.every((x) => x === 3) && r.door.every(Boolean) && sum(r.miss, 4) <= 6 },
  { name: 'bells-more', people: 3, env: 'CAROLS_SONG=1 CAROLS_FEW=0', cfg: { lag: 0, spread: 0, miss: 0, bellsToo: true },
    check: (r) => r.phase === 3 && r.done === 1 && r.stars.every((x) => x === 3) && sum(r.miss, 3) <= 6 },
  { name: 'newcomer', people: 1, cfg: { lag: 40, spread: 120, miss: 0.08, bellsToo: false },
    check: (r) => r.phase === 3 && r.done === 1 && r.stars.every((x) => x >= 1) },
  { name: 'control-late', people: 1, control: true, cfg: { lag: 260, spread: 0, miss: 0, bellsToo: true },
    check: (r) => r.phase === 3 && r.stars.every((x) => x === 3) && sum(r.miss, 1) <= 2 },
  { name: 'control-idle', people: 1, control: true, cfg: { lag: 0, spread: 0, miss: 1, bellsToo: true },
    check: (r) => r.phase === 3 && r.stars.every((x) => x >= 1) },
];
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  for (const c of CASES) {
    if (only && !only.includes(c.name)) continue;
    const r = await play(gpu, c.name, c.people, c.cfg, c.env);
    const pass = c.check(r);
    const ok = c.control ? !pass : pass;
    console.log(`${ok ? 'ok  ' : 'FAIL'} carols play ${gpu} ${c.name}: ${fmt(r)}${c.control ? (pass ? ' CONTROL DID NOT FAIL' : ' (fails, as it must)') : ''}`);
    if (!ok) failed++;
  }
}
process.exit(failed ? 1 : 0);
