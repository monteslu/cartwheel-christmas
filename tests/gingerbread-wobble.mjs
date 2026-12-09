// gingerbread's core moment through romdev, as a frame burst (stills cannot prove a house wobbles): the game's stage
// command (src/main.c) puts pieces straight onto one board and the physics runs from there.
//   roof     a crooked roof dropped on a little house (a metre over, turned) must slide off and crumble (gb.board_lost
//            rises); its control, the same roof dropped straight, must stay on (nothing lost).
//   tower    three walls end on end in round three: the mixer shakes the board. Iced, the tower must stand; its control,
//            the same tower unglued, must fall.
// Frames every 20 ticks of each burst are written to out/gingerbread-wobble/ to look at. GL and WebGPU.
//
//   node tests/gingerbread-wobble.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'gingerbread-wobble', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = join(ROOT, 'out/gingerbread-wobble');
mkdirSync(OUT, { recursive: true });
const CASES = [
  { tag: 'roof-crooked', cmd: 'stage roof 1.0 0.3', frames: 420, ok: (l) => l >= 1, what: 'a crooked roof slides off' },
  { tag: 'roof-straight', cmd: 'stage roof 0 0', frames: 420, ok: (l) => l === 0, what: 'control: a straight roof stays on', control: true },
  { tag: 'tower-iced', cmd: 'stage tower 1', frames: 720, ok: (l) => l === 0, what: 'an iced tower stands through the mixer' },
  { tag: 'tower-bare', cmd: 'stage tower 0', frames: 720, ok: (l) => l >= 1, what: 'control: the same tower unglued falls', control: true },
];
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  for (const c of CASES) {
    const h = await openCart('gingerbread_auto', { gpu, tag: `wobble-${gpu}-${c.tag}`, load: { firstCommand: 'env GB_PLAYERS=1 GB_MODE=0' } });
    try {
      await h.step(400); // the title, the mode, the round card: into play
      await h.command(c.cmd);
      const looks = [];
      for (let f = 20; f < c.frames; f += 20) looks.push({ frame: f, shot: join(OUT, `${gpu}-${c.tag}-${String(f).padStart(4, '0')}.png`) });
      await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: c.frames }], looks }, h.session, { timeoutMs: 1800000 });
      const lost = (await h.read('gb.board_lost'))[0];
      const ok = c.ok(lost);
      console.log(`${ok ? 'ok  ' : 'FAIL'} gingerbread wobble ${gpu} ${c.what}: ${lost} piece(s) lost`);
      if (!ok) failed++;
    } finally { await h.close(); }
  }
}
process.exit(failed ? 1 : 0);
