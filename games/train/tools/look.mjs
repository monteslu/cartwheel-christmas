// Frames of the game to look at, through romdev (the _auto cart): each stop named, at the frames named, a whole frame
// each into out/train-look/<tag>-s<stop>-<frame>.png, and a sheet of them all (ImageMagick montage).
//   node games/train/tools/look.mjs [--gpu gl|webgpu] [--stops 0,1,2] [--frames 600,1500] [--players 4] [--tag x]
//        [--env "TRAIN_SEED=3 ..."] [--cmd "@frame request"]...
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { call, openCart, ROOT } from '../../../tests/lib/romdev.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'gl'), stops = opt('--stops', '0,1,2,3,4,5').split(',').map(Number);
const frames = opt('--frames', '1500').split(',').map(Number), players = opt('--players', '4'), tag = opt('--tag', 'look');
const extra = opt('--env', '');
const cmds = argv.flatMap((a, i) => (a === '--cmd' ? [argv[i + 1]] : [])).map((c) => { const m = /^@(\d+) (.*)$/.exec(c); return { frame: +m[1], text: m[2] }; });
const out = join(ROOT, 'out/train-look');
mkdirSync(out, { recursive: true });
const shots = [];
for (const s of stops) {
  const h = await openCart('train_auto', { gpu, tag: `look-${s}`, load: { firstCommand: `env TRAIN_PLAYERS=${players} TRAIN_LEVEL=${s} ${extra}` } });
  try {
    const looks = [];
    for (const f of frames) {
      const c = cmds.filter((x) => x.frame === f).map((x) => x.text);
      const p = join(out, `${tag}-s${s}-${f}.png`);
      looks.push({ frame: f, commands: [...c, { shot: p }] });
      shots.push(p);
    }
    await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: Math.max(...frames) + 2 }], looks }, h.session, { timeoutMs: 3600000 });
  } finally { await h.close(); }
}
spawnSync('montage', [...shots, '-tile', `${Math.min(3, shots.length)}x`, '-geometry', '960x540+3+3', '-background', '#101820', join(out, `${tag}-sheet.jpg`)]);
console.log(join(out, `${tag}-sheet.jpg`));
