// Tinsel Tracks' grounding: every prop on every stop stands on the snow, and so do the kids. world.c places each prop by
// the snow's height under its footprint and counts any whose base is above the snow under its middle (props.floating),
// over every prop it placed (props.placed); kids.floating counts kids above the snow as they run about. Read on romdev
// for each stop, once early in the round and once well into it; the control lifts every prop half a metre
// (TRAIN_LIFT=1) and must count them floating.
//
//   node tests/train-grounding.mjs [--gpu gl|webgpu]
import { gpusArg, openCart } from './lib/romdev.mjs';

let failed = 0;
const gpu = gpusArg(process.argv)[0];
for (const lift of [0, 1])
  for (const level of lift ? [0, 5] : [0, 1, 2, 3, 4, 5]) {
    const h = await openCart('train_auto', { gpu, tag: `ground-${level}-${lift}`, load: { firstCommand: `env TRAIN_PLAYERS=4 TRAIN_LEVEL=${level} TRAIN_LIFT=${lift}` } });
    try {
      let worstKids = 0, placed = 0, floating = 0;
      for (const n of [240, 1200, 1200]) {
        await h.step(n);
        const st = await h.state();
        placed = st['props.placed'], floating = st['props.floating'];
        worstKids = Math.max(worstKids, st['kids.floating']);
      }
      const ok = lift ? floating > 10 : placed > 300 && floating === 0 && worstKids === 0;
      console.log(`${ok ? 'ok  ' : 'FAIL'} train grounding stop ${level}${lift ? ' (control: lifted)' : ''}: ${placed} props, ${floating} floating, kids floating ${worstKids}`);
      if (!ok) failed++;
    } finally { await h.close(); }
  }
process.exit(failed ? 1 : 0);
