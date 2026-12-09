// Lantern Choir's grounding: every model on the street of each carol (the houses, the row behind, pines, lamps,
// fences, bushes, the snowman, the bench, the big tree and its presents) stands on the snow: its lowest point no more
// than 6 cm over the ground it stands on (src/world.c world_grounding, the debug request `grounding`). Read on romdev
// for every carol's street. The control lifts every model 25 cm (CAROLS_LIFT=1) and must count them floating.
//
//   node tests/carols-grounding.mjs [--gpu gl|webgpu]
import { gpusArg, openCart } from './lib/romdev.mjs';

let failed = 0;
const gpu = gpusArg(process.argv)[0];
for (const lift of [0, 1])
  for (const song of lift ? [0] : [0, 1, 2, 3]) {
    const h = await openCart('carols_auto', { gpu, tag: `ground-${song}-${lift}`, load: { firstCommand: `env CAROLS_SONG=${song} CAROLS_LIFT=${lift}` } });
    try {
      await h.step(200);
      const r = await h.command('grounding');
      const ok = lift ? r.floating > 40 : r.placed >= 45 && r.floating === 0;
      console.log(`${ok ? 'ok  ' : 'FAIL'} carols grounding carol ${song}${lift ? ' (control: lifted)' : ''}: ${r.placed} models, ${r.floating} floating, worst ${r.worst} m`);
      if (!ok) failed++;
    } finally { await h.close(); }
  }
process.exit(failed ? 1 : 0);
