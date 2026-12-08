// sledrace's grounding: every prop on every hill stands on the snow. world.c places each one by the snow's height under
// its footprint (its base at the lowest point under it, sunk a little) and counts any whose base is above the snow
// under its middle (props.floating), over every prop it placed (props.placed). Read on romdev for each hill; the
// control lifts every prop half a metre (SLED_LIFT=1) and must count them floating.
//
//   node tests/sledrace-grounding.mjs [--gpu gl|webgpu]
import { gpusArg, openCart } from './lib/romdev.mjs';

let failed = 0;
const gpu = gpusArg(process.argv)[0];
for (const lift of [0, 1])
  for (const hill of [0, 1, 2]) {
    const h = await openCart('sledrace_auto', { gpu, tag: `ground-${hill}-${lift}`, load: { firstCommand: `env SLED_PLAYERS=1 SLED_HILL=${hill} SLED_LIFT=${lift}` } });
    try {
      await h.step(240);
      const st = await h.state();
      const placed = st['props.placed'], floating = st['props.floating'];
      const ok = lift ? floating > 50 : placed > 200 && floating === 0;
      console.log(`${ok ? 'ok  ' : 'FAIL'} sledrace grounding hill ${hill}${lift ? ' (control: lifted)' : ''}: ${placed} props, ${floating} floating`);
      if (!ok) failed++;
    } finally { await h.close(); }
  }
process.exit(failed ? 1 : 0);
