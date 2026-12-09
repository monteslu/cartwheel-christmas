// Elf Toyworks' grounding: every prop stands on what holds it. world.c measures each placed prop of the night shown
// (counters, benches, wrap tables, shelves, belts, the rail and its booths, chute boxes, the dock, the sleigh, the tree,
// the presents, the reindeer) and every toy lying on a counter, bench or wrap table: the lowest point of its meshes
// against the floor or the station's top (world.stats[4] looked at, [5] floating more than 1.5 cm, [6] the worst gap in
// mm). Read on romdev for each night with a computer team at work; the control lifts every prop 30 cm (WS_LIFT=1) and
// must count them floating.
//
//   node tests/workshop-grounding.mjs [--gpu gl|webgpu]
import { gpusArg, openCart } from './lib/romdev.mjs';

let failed = 0;
const gpu = gpusArg(process.argv)[0];
for (const lift of [0, 1])
  for (const night of [1, 2, 3]) {
    const h = await openCart('workshop_auto', { gpu, tag: `ground-${night}-${lift}`, load: { firstCommand: `env WS_SEATS=c2,c2,c1,c1 WS_NIGHT=${night} WS_SEED=2 WS_LIFT=${lift}` } });
    try {
      let worst = 0, looked = 0, floating = 0;
      for (let k = 0; k < 6; k++) {
        await h.step(400);
        const st = await h.state();
        const w = st['world.stats'];
        looked = Math.max(looked, w[4]), floating = Math.max(floating, w[5]), worst = Math.max(worst, w[6]);
      }
      const ok = lift ? floating > 20 : looked > 30 && floating === 0;
      console.log(`${ok ? 'ok  ' : 'FAIL'} workshop grounding night ${night}${lift ? ' (control: lifted)' : ''}: ${looked} props looked at, ${floating} floating, worst gap ${worst} mm`);
      if (!ok) failed++;
    } finally { await h.close(); }
  }
process.exit(failed ? 1 : 0);
