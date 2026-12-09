// gingerbread's grounding: every prop in the kitchen (the cake boards and the mixer on the counter, the jars and tins on
// the shelves, the plate, the cookies, the bowl, the rolling pin, the presents and the tree) is placed with its foot on
// what it stands on, and world.c notes each one's gap (props.placed, props.floating). Read on romdev; the control lifts
// every prop 20 cm (GB_LIFT=1) and must count them floating. The pieces stand by physics (the wobble gate).
//
//   node tests/gingerbread-grounding.mjs [--gpu gl|webgpu]
import { gpusArg, openCart } from './lib/romdev.mjs';

let failed = 0;
const gpu = gpusArg(process.argv)[0];
for (const lift of [0, 1]) {
  const h = await openCart('gingerbread_auto', { gpu, tag: `ground-${lift}`, load: { firstCommand: `env GB_PLAYERS=1 GB_MODE=0 GB_LIFT=${lift}` } });
  try {
    await h.step(240);
    const st = await h.state();
    const placed = st['props.placed'], floating = st['props.floating'];
    const ok = lift ? floating >= placed && placed > 20 : placed > 20 && floating === 0;
    console.log(`${ok ? 'ok  ' : 'FAIL'} gingerbread grounding${lift ? ' (control: lifted)' : ''}: ${placed} props, ${floating} floating`);
    if (!ok) failed++;
  } finally { await h.close(); }
}
process.exit(failed ? 1 : 0);
