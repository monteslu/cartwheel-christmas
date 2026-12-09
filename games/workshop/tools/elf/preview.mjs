#!/usr/bin/env node
// A contact sheet of a generated model, drawn on the CPU (no GPU, no window): a z-buffered rasteriser with a key light,
// a fill and a rim, each part in its glb material's colour times its vertex colours. For looking at a model while it is
// being made; the game's own look is checked through romdev.
//
//   node games/elfbowl/tools/elf/preview.mjs <model.glb> <out.png> [--hide Name,Name] [--size 640] [--views front,left,...]
import { readFileSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';

const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const [src, out] = argv;
const SIZE = +opt('--size', 640);
const HIDE = new Set((opt('--hide', '') || '').split(',').filter(Boolean));
const VIEWS = opt('--views', 'front,threequarter,side,back,top,face').split(',');

const buf = readFileSync(src);
const jl = buf.readUInt32LE(12), json = JSON.parse(buf.slice(20, 20 + jl).toString('utf8'));
const bin = buf.slice(20 + jl + 8);
const CT = { 5126: Float32Array, 5125: Uint32Array, 5123: Uint16Array };
const NC = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 };
const read = (i) => {
  const a = json.accessors[i], v = json.bufferViews[a.bufferView], T = CT[a.componentType];
  return new T(bin.buffer.slice(bin.byteOffset + v.byteOffset, bin.byteOffset + v.byteOffset + a.count * NC[a.type] * T.BYTES_PER_ELEMENT));
};
// flatten the tree: translations and rotations
const qrot = (q, v) => {
  const [x, y, z, w] = q, ix = w * v[0] + y * v[2] - z * v[1], iy = w * v[1] + z * v[0] - x * v[2], iz = w * v[2] + x * v[1] - y * v[0], iw = -x * v[0] - y * v[1] - z * v[2];
  return [ix * w + iw * -x + iy * -z - iz * -y, iy * w + iw * -y + iz * -x - ix * -z, iz * w + iw * -z + ix * -y - iy * -x];
};
const tris = [];
function walk(ni, T0, R0, hidden) {
  const n = json.nodes[ni];
  const hide = hidden || HIDE.has(n.name);
  const t = n.translation || [0, 0, 0], r = n.rotation || [0, 0, 0, 1];
  const rt = qrot(R0, t), T = [T0[0] + rt[0], T0[1] + rt[1], T0[2] + rt[2]];
  const R = [R0[3] * r[0] + R0[0] * r[3] + R0[1] * r[2] - R0[2] * r[1], R0[3] * r[1] - R0[0] * r[2] + R0[1] * r[3] + R0[2] * r[0], R0[3] * r[2] + R0[0] * r[1] - R0[1] * r[0] + R0[2] * r[3], R0[3] * r[3] - R0[0] * r[0] - R0[1] * r[1] - R0[2] * r[2]];
  if (n.mesh !== undefined && !hide) {
    for (const p of json.meshes[n.mesh].primitives) {
      const P = read(p.attributes.POSITION), N = read(p.attributes.NORMAL), C = p.attributes.COLOR_0 !== undefined ? read(p.attributes.COLOR_0) : null, I = read(p.indices);
      const m = json.materials[p.material].pbrMetallicRoughness, base = m.baseColorFactor, rough = m.roughnessFactor ?? 1, metal = m.metallicFactor ?? 0;
      const vx = (i) => { const v = qrot(R, [P[i * 3], P[i * 3 + 1], P[i * 3 + 2]]); return [v[0] + T[0], v[1] + T[1], v[2] + T[2]]; };
      for (let k = 0; k < I.length; k += 3) {
        const v = [I[k], I[k + 1], I[k + 2]];
        tris.push({
          p: v.map(vx), n: v.map((i) => qrot(R, [N[i * 3], N[i * 3 + 1], N[i * 3 + 2]])),
          c: v.map((i) => (C ? [C[i * 3] * base[0], C[i * 3 + 1] * base[1], C[i * 3 + 2] * base[2]] : base.slice(0, 3))), rough, metal,
        });
      }
    }
  }
  for (const c of n.children || []) walk(c, T, R, hide);
}
for (const r of json.scenes[0].nodes) walk(r, [0, 0, 0], [0, 0, 0, 1], false);
let lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
for (const t of tris) for (const p of t.p) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], p[k]); hi[k] = Math.max(hi[k], p[k]); }
const ctr = lo.map((l, k) => (l + hi[k]) / 2), ext = Math.max(...hi.map((h, k) => h - lo[k]));

const norm = (a) => { const l = Math.hypot(...a) || 1; return a.map((x) => x / l); };
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const VIEW_DIR = { front: [0, 0, 1], back: [0, 0, -1], side: [1, 0, 0], left: [-1, 0, 0], threequarter: norm([0.75, 0.25, 1]), top: norm([0, 1, 0.15]), face: [0, 0, 1], low: norm([0.6, -0.3, 1]) };
function render(view) {
  const d = VIEW_DIR[view], zoom = view === 'face' ? 2.6 : 1;
  const fc = view === 'face' ? [ctr[0], lo[1] + (hi[1] - lo[1]) * 0.66, ctr[2]] : ctr;
  const up0 = Math.abs(d[1]) > 0.9 ? [0, 0, -1] : [0, 1, 0];
  const r = norm([up0[1] * d[2] - up0[2] * d[1], up0[2] * d[0] - up0[0] * d[2], up0[0] * d[1] - up0[1] * d[0]]);
  const u = [d[1] * r[2] - d[2] * r[1], d[2] * r[0] - d[0] * r[2], d[0] * r[1] - d[1] * r[0]];
  const W = SIZE, img = new Float32Array(W * W * 3), zb = new Float32Array(W * W).fill(-Infinity);
  for (let i = 0; i < W * W; i++) { const g = 0.16 + 0.12 * (1 - Math.floor(i / W) / W); img[i * 3] = g * 0.8; img[i * 3 + 1] = g * 0.85; img[i * 3 + 2] = g; }
  const sc = (W * 0.9 * zoom) / ext;
  const proj = (p) => { const q = [p[0] - fc[0], p[1] - fc[1], p[2] - fc[2]]; return [W / 2 + dot(q, r) * sc, W / 2 - dot(q, u) * sc, dot(q, d)]; };
  const key = norm([0.5, 0.8, 0.6]), fill = norm([-0.7, 0.2, 0.4]), rim = norm([0, 0.4, -1]);
  for (const t of tris) {
    const s = t.p.map(proj);
    const ar = (s[1][0] - s[0][0]) * (s[2][1] - s[0][1]) - (s[2][0] - s[0][0]) * (s[1][1] - s[0][1]);
    if (ar >= 0) continue; // back facing (counter-clockwise in screen with y down is negative area)
    const x0 = Math.max(0, Math.floor(Math.min(s[0][0], s[1][0], s[2][0]))), x1 = Math.min(W - 1, Math.ceil(Math.max(s[0][0], s[1][0], s[2][0])));
    const y0 = Math.max(0, Math.floor(Math.min(s[0][1], s[1][1], s[2][1]))), y1 = Math.min(W - 1, Math.ceil(Math.max(s[0][1], s[1][1], s[2][1])));
    for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
      const px = x + 0.5, py = y + 0.5;
      const w0 = ((s[1][0] - px) * (s[2][1] - py) - (s[2][0] - px) * (s[1][1] - py)) / ar;
      const w1 = ((s[2][0] - px) * (s[0][1] - py) - (s[0][0] - px) * (s[2][1] - py)) / ar;
      const w2 = 1 - w0 - w1;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      const z = w0 * s[0][2] + w1 * s[1][2] + w2 * s[2][2];
      if (z <= zb[y * W + x]) continue;
      zb[y * W + x] = z;
      const n = norm([0, 1, 2].map((k) => w0 * t.n[0][k] + w1 * t.n[1][k] + w2 * t.n[2][k]));
      const c = [0, 1, 2].map((k) => w0 * t.c[0][k] + w1 * t.c[1][k] + w2 * t.c[2][k]);
      const h = norm([key[0] + d[0], key[1] + d[1], key[2] + d[2]]);
      const spec = Math.pow(Math.max(0, dot(n, h)), 4 + (1 - t.rough) * 80) * (1 - t.rough) * (t.metal ? 1.2 : 0.5);
      const lit = 0.25 + 0.75 * Math.max(0, dot(n, key)) + 0.25 * Math.max(0, dot(n, fill)) + 0.35 * Math.pow(1 - Math.max(0, dot(n, d)), 3) * Math.max(0, dot(n, rim) + 0.5);
      for (let k = 0; k < 3; k++) img[(y * W + x) * 3 + k] = c[k] * lit + spec * (t.metal ? c[k] : 1);
    }
  }
  return img;
}
const cols = Math.min(3, VIEWS.length), rows = Math.ceil(VIEWS.length / cols);
const OW = SIZE * cols, OH = SIZE * rows, rgb = Buffer.alloc(OH * (OW * 3 + 1));
VIEWS.forEach((v, i) => {
  const img = render(v), ox = (i % cols) * SIZE, oy = Math.floor(i / cols) * SIZE;
  for (let y = 0; y < SIZE; y++) for (let x = 0; x < SIZE; x++) for (let k = 0; k < 3; k++) {
    const l = Math.max(0, img[(y * SIZE + x) * 3 + k]), s = l <= 0.0031308 ? l * 12.92 : 1.055 * Math.pow(l, 1 / 2.4) - 0.055;
    rgb[(oy + y) * (OW * 3 + 1) + 1 + (ox + x) * 3 + k] = Math.min(255, Math.round(s * 255));
  }
});
const crc = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xedb88320 & -(c & 1)); } return ~c >>> 0; };
const chunk = (type, data) => { const l = Buffer.alloc(4); l.writeUInt32BE(data.length); const td = Buffer.concat([Buffer.from(type), data]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(OW, 0); ihdr.writeUInt32BE(OH, 4); ihdr[8] = 8; ihdr[9] = 2;
writeFileSync(out, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', deflateSync(rgb)), chunk('IEND', Buffer.alloc(0))]));
console.log(`preview: ${out} (${tris.length} triangles drawn)`);
