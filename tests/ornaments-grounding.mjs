// Twinkle Tree's grounding: every ornament's hook within 3 cm of the boughs as modelled (scene.c measures the hooks of
// the layout, tree_layout.h, against the tree model's own vertices: orn.hooks_off), and every tree stand on the floor,
// every present on its tree's skirt, every elf on its soles (props.floating of props.placed), with two trees and with
// four. Read on romdev; the control lifts them all (ORN_LIFT=1: the hooks 12 cm off the boughs, the trees, presents and
// elves 10 cm up) and must count them floating.
//
//   node tests/ornaments-grounding.mjs [--gpu gl|webgpu]
import { gpusArg, openCart } from './lib/romdev.mjs';

let failed = 0;
const gpu = gpusArg(process.argv)[0];
for (const lift of [0, 1])
  for (const players of [1, 4]) {
    const h = await openCart('ornaments_auto', { gpu, tag: `ground-${players}-${lift}`, load: { firstCommand: `env ORN_PLAYERS=${players} ORN_LIFT=${lift}` } });
    try {
      await h.step(400);
      const st = await h.state();
      const placed = st['props.placed'], floating = st['props.floating'], hooks = st['orn.hooks_off'], trees = st['orn.trees'];
      const ok = lift ? floating >= placed && hooks >= 30 : placed === trees * 7 && floating === 0 && hooks === 0;
      console.log(`${ok ? 'ok  ' : 'FAIL'} ornaments grounding ${trees} trees${lift ? ' (control: lifted, must fail)' : ''}: ${placed} props, ${floating} floating; ${hooks} of 37 hooks off the boughs`);
      if (!ok) failed++;
    } finally { await h.close(); }
  }
process.exit(failed ? 1 : 0);
