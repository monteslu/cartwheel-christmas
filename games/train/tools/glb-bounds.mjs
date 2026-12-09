// The bounds of each .glb named (its meshes' POSITION min and max, in the file's own units, before node transforms):
// a quick check of a model's size and where it stands.   node games/train/tools/glb-bounds.mjs a.glb ...
import { readFileSync } from 'node:fs';
for (const f of process.argv.slice(2)) {
  const b = readFileSync(f), n = b.readUInt32LE(12), j = JSON.parse(b.subarray(20, 20 + n).toString());
  const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  for (const m of j.meshes || []) for (const p of m.primitives) { const a = j.accessors[p.attributes.POSITION]; for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], a.min[k]); hi[k] = Math.max(hi[k], a.max[k]); } }
  console.log(f.split('/').pop(), 'nodes', (j.nodes || []).length, 'min', lo.map((v) => v.toFixed(2)).join(','), 'max', hi.map((v) => v.toFixed(2)).join(','), 'materials', (j.materials || []).map((m) => m.name).join(' '));
}
