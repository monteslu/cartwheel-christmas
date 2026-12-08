#!/usr/bin/env node
// Poses a generated kid on each sled as src/racers.c does (its SEAT table and the pose()/stand() rotations, read from
// the C source so the two cannot drift), skins the kid on the CPU and counts the kid's vertices inside the sled (an
// upward ray from each vertex crossing the sled's surface an odd number of times), by body part. Also writes the
// posed kid with its sled as a plain glb for tools/elf/preview.mjs to draw.
//
//   node games/sledrace/tools/chars/pose-check.mjs <kid> [--out <dir>] [--state sit|tuck|grab|cheer|stand] [--sled 0-3]
// Exit 1 when any sled's count passes --max (default 0). --control drops every seat 8 cm (the boots into the sleds): that
// run must exit 1, or the check could not see a kid through a sled.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Glb } from './gltf-writer.mjs';

const HERE = dirname(fileURLToPath(import.meta.url)), GAME = join(HERE, '..', '..');
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const kid = argv[0], outDir = opt('--out', null), state = opt('--state', 'sit'), MAX = +opt('--max', 0);
const kidsDir = opt('--kids', join(GAME, 'assets', 'models', 'kids'));
const SLEDS = ['toboggan', 'runner', 'saucer', 'tube'];
const only = opt('--sled', null);

// ── the C source's numbers ──
const src = readFileSync(join(GAME, 'src', 'racers.c'), 'utf8');
const seatBlock = src.match(/static const seat_def SEAT\[SLEDS\] = \{([\s\S]*?)\n\};/)[1];
const FIELDS = src.match(/typedef struct \{ float ([^;]*); \} seat_def;/)[1].split(',').map((s) => s.trim());
const SEAT = [...seatBlock.matchAll(/\{([^}]*)\}/g)].map((m) => Object.fromEntries(m[1].split(',').map((x, i) => [FIELDS[i], parseFloat(x)])));
if (SEAT.length !== 4) throw new Error('pose-check: could not read SEAT from racers.c');
if (argv.includes('--control')) for (const S of SEAT) S.seat -= 0.08;

// ── glb reading ──
function readGlb(path) {
  const b = readFileSync(path), jl = b.readUInt32LE(12), j = JSON.parse(b.slice(20, 20 + jl).toString()), bin = b.slice(20 + jl + 8);
  const CT = { 5126: Float32Array, 5125: Uint32Array, 5123: Uint16Array, 5121: Uint8Array }, NC = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 };
  const rd = (i) => { const a = j.accessors[i], v = j.bufferViews[a.bufferView], T = CT[a.componentType]; return new T(bin.buffer.slice(bin.byteOffset + v.byteOffset + (a.byteOffset ?? 0), bin.byteOffset + v.byteOffset + (a.byteOffset ?? 0) + a.count * NC[a.type] * T.BYTES_PER_ELEMENT)); };
  return { j, rd };
}
// ── quaternions (x, y, z, w) ──
const qmul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
const qrot = (q, v) => { const r = qmul(qmul(q, [v[0], v[1], v[2], 0]), [-q[0], -q[1], -q[2], q[3]]); return [r[0], r[1], r[2]]; };
const qeuler = (x, y, z) => { // racers.c qeuler (XYZ)
  const sx = Math.sin(x / 2), cx = Math.cos(x / 2), sy = Math.sin(y / 2), cy = Math.cos(y / 2), sz = Math.sin(z / 2), cz = Math.cos(z / 2);
  return [sx * cy * cz + cx * sy * sz, cx * sy * cz - sx * cy * sz, cx * cy * sz + sx * sy * cz, cx * cy * cz - sx * sy * sz];
};

// ── the pose racers.c gives (eased values settled) ──
function poseOf(S, st) {
  const R = {}, c = st === 'cheer' ? 1 : 0, t = st === 'tuck' ? 1 : 0, g = st === 'grab' ? 1 : 0, ln = 0;
  if (st === 'stand') {
    R.Spine = [-0.08, 0, 0]; R.Head = [-0.15, 0, 0];
    R.UpperArmL = [-0.3, 0, 2.6]; R.UpperArmR = [-0.3, 0, -2.6]; R.LowerArmL = [-0.35, 0, 0]; R.LowerArmR = [-0.35, 0, 0];
    R.UpperLegL = [0, 0, 0.06]; R.UpperLegR = [0, 0, -0.06];
    return { R, hips: null };
  }
  R.Spine = [S.back + 0.45 * t + 0.25 * g - 0.25 * c, 0, -ln * 0.32];
  R.Chest = [0.1 + 0.2 * t - 0.15 * c, 0, 0]; R.Neck = [-0.1 - 0.3 * t, 0, 0]; R.Head = [-0.15 - 0.35 * t + 0.1 * g - 0.25 * c, 0, 0];
  const thigh = S.thigh - 0.25 * g, knee = S.knee + 0.6 * g;
  R.UpperLegL = [thigh, 0, 0.1 + 0.15 * c]; R.UpperLegR = [thigh, 0, -0.1 - 0.15 * c];
  R.LowerLegL = [knee, 0, 0]; R.LowerLegR = [knee, 0, 0]; R.FootL = [0.35, 0, 0]; R.FootR = [0.35, 0, 0];
  const rg = g * S.reach, rt = t * S.reach;
  const hold = 1.4 * (0.65 * t + 0.6 * g) * (1 - S.reach);
  const fwd = (S.arm_fwd - 0.6 * rt) * (1 - rg) * (1 - c) - 0.35 * rg - 0.4 * c, out = (S.arm_out + hold) * (1 - rg) * (1 - c) + Math.max(S.arm_out, 0.35) * rg + 2.55 * c, elbow = S.elbow * (1 - c) - 0.25 * c;
  R.UpperArmL = [fwd, 0, out]; R.UpperArmR = [fwd, 0, -out]; R.LowerArmL = [elbow - 0.3 * rt, 0, 0]; R.LowerArmR = [elbow - 0.3 * rt, 0, 0];
  return { R, hips: S.seat + 0.02 + 0.09, z: S.z };
}

// ── skin the kid ──
const K = readGlb(join(kidsDir, kid + '.glb'));
const skin = K.j.skins[0], joints = skin.joints, names = joints.map((n) => K.j.nodes[n].name);
const ibm = K.rd(skin.inverseBindMatrices);
const parentOf = new Map();
K.j.nodes.forEach((n, i) => (n.children || []).forEach((c) => parentOf.set(c, i)));
function posed(st, S) {
  const P = poseOf(S, st), world = new Map();
  const W = (ni) => {
    if (world.has(ni)) return world.get(ni);
    const n = K.j.nodes[ni], nm = n.name, e = P.R[nm] ?? [0, 0, 0];
    let t = n.translation ?? [0, 0, 0];
    if (nm === 'Hips' && P.hips != null) t = [t[0], P.hips, t[2] + P.z];
    const q = qeuler(...e), p = parentOf.get(ni);
    const r = p == null ? { q, t } : (() => { const pw = W(p), rt = qrot(pw.q, t); return { q: qmul(pw.q, q), t: [pw.t[0] + rt[0], pw.t[1] + rt[1], pw.t[2] + rt[2]] }; })();
    world.set(ni, r);
    return r;
  };
  const bind = joints.map((_, i) => [-ibm[i * 16 + 12], -ibm[i * 16 + 13], -ibm[i * 16 + 14]]);
  const out = [];
  for (const node of K.j.nodes) {
    if (node.mesh == null) continue;
    for (const pr of K.j.meshes[node.mesh].primitives) {
      const pos = K.rd(pr.attributes.POSITION), nrm = K.rd(pr.attributes.NORMAL), jt = K.rd(pr.attributes.JOINTS_0), wt = K.rd(pr.attributes.WEIGHTS_0), idx = K.rd(pr.indices);
      const col = pr.attributes.COLOR_0 != null ? K.rd(pr.attributes.COLOR_0) : null;
      const n = pos.length / 3, P2 = new Float32Array(n * 3), N2 = new Float32Array(n * 3), dom = new Array(n);
      for (let v = 0; v < n; v++) {
        let acc = [0, 0, 0], an = [0, 0, 0], bw = 0;
        for (let k = 0; k < 4; k++) {
          const w = wt[v * 4 + k]; if (!w) continue;
          const ji = jt[v * 4 + k], B = W(joints[ji]), b = bind[ji];
          const r = qrot(B.q, [pos[v * 3] - b[0], pos[v * 3 + 1] - b[1], pos[v * 3 + 2] - b[2]]), rn = qrot(B.q, [nrm[v * 3], nrm[v * 3 + 1], nrm[v * 3 + 2]]);
          for (let c = 0; c < 3; c++) { acc[c] += w * (r[c] + B.t[c]); an[c] += w * rn[c]; }
          if (w > bw) { bw = w; dom[v] = names[ji]; }
        }
        P2.set(acc, v * 3); N2.set(an, v * 3);
      }
      out.push({ pos: P2, nrm: N2, col, idx, dom, material: pr.material });
    }
  }
  return out;
}

// ── the sled as triangles, binned on a 2 cm grid in x-z for the upward rays ──
function sledTris(name) {
  const S = readGlb(join(GAME, 'assets', 'models', 'props', 'sled_' + name + '.glb'));
  const tris = [];
  const walk = (ni) => {
    const n = S.j.nodes[ni];
    if (n.mesh != null) for (const pr of S.j.meshes[n.mesh].primitives) {
      const p = S.rd(pr.attributes.POSITION), I = S.rd(pr.indices), t = n.translation ?? [0, 0, 0];
      for (let k = 0; k < I.length; k += 3) tris.push([0, 1, 2].map((m) => [p[I[k + m] * 3] + t[0], p[I[k + m] * 3 + 1] + t[1], p[I[k + m] * 3 + 2] + t[2]]));
    }
    for (const c of n.children || []) walk(c);
  };
  for (const r of S.j.scenes[0].nodes) walk(r);
  const G = 0.02, bins = new Map(), key = (x, z) => Math.floor(x / G) + ',' + Math.floor(z / G);
  for (const t of tris) {
    const x0 = Math.min(t[0][0], t[1][0], t[2][0]), x1 = Math.max(t[0][0], t[1][0], t[2][0]), z0 = Math.min(t[0][2], t[1][2], t[2][2]), z1 = Math.max(t[0][2], t[1][2], t[2][2]);
    for (let x = Math.floor(x0 / G); x <= Math.floor(x1 / G); x++) for (let z = Math.floor(z0 / G); z <= Math.floor(z1 / G); z++) { const k = x + ',' + z; if (!bins.has(k)) bins.set(k, []); bins.get(k).push(t); }
  }
  const inside = (p) => {
    const list = bins.get(key(p[0], p[2])) || [];
    let n = 0;
    for (const [a, b, c] of list) { // does the ray (p, +y) cross the triangle? (barycentric in x-z)
      const d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
      if (Math.abs(d) < 1e-12) continue;
      const l1 = ((b[2] - c[2]) * (p[0] - c[0]) + (c[0] - b[0]) * (p[2] - c[2])) / d, l2 = ((c[2] - a[2]) * (p[0] - c[0]) + (a[0] - c[0]) * (p[2] - c[2])) / d, l3 = 1 - l1 - l2;
      if (l1 < 0 || l2 < 0 || l3 < 0) continue;
      if (l1 * a[1] + l2 * b[1] + l3 * c[1] > p[1]) n++;
    }
    return n % 2 === 1;
  };
  return { tris, inside, glb: S };
}

let worst = 0;
for (let s = 0; s < 4; s++) {
  if (only != null && +only !== s) continue;
  const parts = posed(state, SEAT[s]), sled = sledTris(SLEDS[s]), hits = {};
  let total = 0, minY = Infinity;
  for (const p of parts) for (let v = 0; v < p.pos.length / 3; v++) {
    const q = [p.pos[v * 3], p.pos[v * 3 + 1], p.pos[v * 3 + 2]];
    minY = Math.min(minY, q[1]);
    if (state !== 'stand' && sled.inside(q)) { hits[p.dom[v]] = (hits[p.dom[v]] ?? 0) + 1; total++; if (process.env.POSE_VERBOSE) console.log('  in', p.dom[v], q.map((x) => x.toFixed(3)).join(',')); }
  }
  worst = Math.max(worst, total);
  console.log(`${kid} ${state} on the ${SLEDS[s]}: ${total} vertices inside the sled ${JSON.stringify(hits)}; lowest point y ${minY.toFixed(3)}`);
  if (outDir) {
    mkdirSync(outDir, { recursive: true });
    const g = new Glb(), mat = g.material('kid', 0.8), sm = g.material('sled', 0.6);
    const prims = parts.map((p) => [{ pos: [...p.pos], nrm: [...p.nrm], col: p.col ? [...p.col].flatMap((x, i) => (i % 3 === 2 ? [x, 1] : [x])) : null, idx: [...p.idx] }, mat]);
    if (state !== 'stand') {
      const pos = [], nrm = [], idx = [];
      for (const t of sled.tris) {
        const e1 = t[1].map((x, i) => x - t[0][i]), e2 = t[2].map((x, i) => x - t[0][i]), n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]], l = Math.hypot(...n) || 1;
        for (const p of t) { idx.push(pos.length / 3); pos.push(...p); nrm.push(n[0] / l, n[1] / l, n[2] / l); }
      }
      g.materials[sm].pbrMetallicRoughness.baseColorFactor = [0.55, 0.4, 0.25, 1];
      prims.push([{ pos, nrm, idx, col: null }, sm]);
    }
    g.sceneNodes.push(g.node({ name: 'posed', mesh: g.mesh('posed', prims) }));
    g.write(join(outDir, `${kid}-${state}-${SLEDS[s]}.glb`));
  }
  if (state === 'stand') break;
}
process.exit(worst > MAX ? 1 : 0);
