#!/usr/bin/env node
// elfbowl's grounding gate: nothing floats. With the rack standing and the ball waiting, the view reports every placed
// prop's gap to what it stands on (the elves on the deck, the ball on the approach, the ball return and its ornaments,
// ground.worst_x1000: the largest gap in thousandths of a px); it must be under half a px. The low camera
// (ELFBOWL_GROUND_CAM=1: behind the rack, along the deck) films the elves' boots on the boards for a person to look at.
//
// Control: ELFBOWL_GROUND_RAISE=1 (our props drawn 5 cm up) must fail. On GL and on WebGPU.
//
//   node tests/elfbowl-ground.mjs [--gpu gl|webgpu|gl,webgpu]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg, ROOT } from './lib/romdev.mjs';

const OUT = join(ROOT, 'out/elfbowl-ground');
mkdirSync(OUT, { recursive: true });
async function look(gpu, extra, tag) {
  const h = await openCart('elfbowl', { gpu, seed: 1, tag, load: { firstCommand: `env ELFBOWL_SEATS=p ELFBOWL_SKIP_SETUP=1 ${extra}` } });
  try {
    const r = await call('frame', { op: 'step', frames: 400, looks: [{ frame: 400, shot: join(OUT, `${gpu}-${tag}.png`), fields: ['ground.worst_x1000', 'ground.n', 'ground.what'] }] }, h.session);
    return r.lookResults[0].fields;
  } finally { await h.close(); }
}
let failed = 0;
for (const gpu of gpusArg()) {
  const a = await look(gpu, 'ELFBOWL_GATE=1', 'ok');
  if (Math.abs(a['ground.worst_x1000']) > 500 || !(a["ground.n"] >= 11)) { failed++; console.log(`FAIL elfbowl-ground [${gpu}]: worst gap ${a['ground.worst_x1000'] / 1000} px (${a['ground.what']}) over ${a['ground.n']} props`); }
  else console.log(`ok   elfbowl-ground [${gpu}]: ${a['ground.n']} props, the worst gap ${a['ground.worst_x1000'] / 1000} px`);
  await look(gpu, 'ELFBOWL_GROUND_CAM=1', 'lowcam');
  const c = await look(gpu, 'ELFBOWL_GROUND_RAISE=1', 'raised');
  if (Math.abs(c['ground.worst_x1000']) > 500) console.log(`ok   elfbowl-ground control [${gpu}]: props raised 5 cm read ${c['ground.worst_x1000'] / 1000} px off, as they must`);
  else { failed++; console.log(`FAIL elfbowl-ground control [${gpu}]: raised props read ${c['ground.worst_x1000'] / 1000} px: the gate cannot see a float`); }
}
console.log(`frames: ${OUT}`);
process.exit(failed ? 1 : 0);
