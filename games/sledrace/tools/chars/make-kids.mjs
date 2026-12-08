#!/usr/bin/env node
// The six kids, sculpted from signed distance functions (the elf's sdf.mjs in games/elfbowl/tools/elf) and written as
// skinned glbs into assets/models/kids/. Nothing is downloaded and no texture is painted: every colour is a vertex
// colour, every material is matte but the eyes.
//
//   node games/sledrace/tools/chars/make-kids.mjs [name ...]
//   KIDS_EXPR=grin,bliss,... bakes one expression into the base shape (for previews; the game never loads that)
//
// Each kid is about four and a quarter heads tall: a big round head with a soft chin and chubby cheeks, big round eyes
// with an iris and a highlight, a button nose, a wide smile, rosy cheeks; a striped knit hat with a bobble, a knit
// scarf whose ends hang down the coat, a puffy quilted coat with a collar in the kid's seat colour, snow pants,
// mittens and snow boots with a fur cuff.
//
// Model frame: metres, the soles on y = 0, facing +Z, +X the kid's left. The skeleton is the one src/racers.c poses
// (Hips Spine Chest Neck Head, UpperArm LowerArm Hand and UpperLeg LowerLeg Foot each side), every joint unrotated in
// the bind pose with the arms and legs hanging along -Y. Two skinned meshes: Body (everything but the face's
// features) and Face (eyes, lids, brows, mouth: thin shells laid on the skin, the only mesh with morph targets:
// grin, bliss, fear, wince, blink, which the game drives by name).
import { mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Glb } from './gltf-writer.mjs';
import {
  add, sub, mul, dot, norm, cross, len, clamp, smooth, sphere, ellipsoid, capsule, roundCone, torusY, chain,
  smin, smax, noise3, gradient, trace, mesh, simplify,
} from '../../../elfbowl/tools/elf/sdf.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = process.env.SLED_MODELS_OUT || join(HERE, '..', '..', 'assets', 'models', 'kids');
mkdirSync(OUT, { recursive: true });
const PI = Math.PI, TAU = 2 * PI;
const lerp = (a, b, t) => a + (b - a) * t;
const lin = (h) => [(h >> 16) & 255, (h >> 8) & 255, h & 255].map((c) => Math.pow(c / 255, 2.2));
const mix = (a, b, t) => a.map((x, i) => lerp(x, b[i], t));
const fuzz = noise3(11);

// ── the skeleton (bind pose, world positions) ─────────────────────────
const J = {
  Hips: [0, 0.47, 0], Spine: [0, 0.55, 0], Chest: [0, 0.66, 0], Neck: [0, 0.8, 0], Head: [0, 0.855, 0],
  UpperArmL: [0.168, 0.765, 0], LowerArmL: [0.168, 0.615, 0], HandL: [0.168, 0.485, 0],
  UpperArmR: [-0.168, 0.765, 0], LowerArmR: [-0.168, 0.615, 0], HandR: [-0.168, 0.485, 0],
  UpperLegL: [0.075, 0.43, 0], LowerLegL: [0.075, 0.25, 0], FootL: [0.075, 0.085, 0],
  UpperLegR: [-0.075, 0.43, 0], LowerLegR: [-0.075, 0.25, 0], FootR: [-0.075, 0.085, 0],
};
const BONES = Object.keys(J);
const PARENT = { Hips: null, Spine: 'Hips', Chest: 'Spine', Neck: 'Chest', Head: 'Neck', UpperArmL: 'Chest', LowerArmL: 'UpperArmL', HandL: 'LowerArmL',
  UpperArmR: 'Chest', LowerArmR: 'UpperArmR', HandR: 'LowerArmR', UpperLegL: 'Hips', LowerLegL: 'UpperLegL', FootL: 'LowerLegL',
  UpperLegR: 'Hips', LowerLegR: 'UpperLegR', FootR: 'LowerLegR' };
const BI = Object.fromEntries(BONES.map((n, i) => [n, i]));
// each bone's reach for skinning: segments (a vertex takes the bones whose segments are nearest it)
const SEG = {
  Hips: [[J.Hips, J.Spine], [J.UpperLegR, J.UpperLegL]], Spine: [[J.Spine, J.Chest]], Chest: [[J.Chest, J.Neck]], Neck: [[J.Neck, J.Head]],
  Head: [[J.Head, add(J.Head, [0, 0.3, 0])]],
};
for (const [s, sx] of [['L', 1], ['R', -1]]) {
  SEG['UpperArm' + s] = [[J['UpperArm' + s], J['LowerArm' + s]]]; SEG['LowerArm' + s] = [[J['LowerArm' + s], J['Hand' + s]]];
  SEG['Hand' + s] = [[J['Hand' + s], add(J['Hand' + s], [0, -0.08, 0.01])]];
  SEG['UpperLeg' + s] = [[J['UpperLeg' + s], J['LowerLeg' + s]]]; SEG['LowerLeg' + s] = [[J['LowerLeg' + s], J['Foot' + s]]];
  SEG['Foot' + s] = [[J['Foot' + s], [sx * 0.075, 0.04, 0.12]]];
  SEG['Shoulder' + s] = [[[0, 0.765, 0], J['UpperArm' + s]]]; // the chest as a sleeve's top sees it
}
const segDist = (p, [a, b]) => { const pa = sub(p, a), ba = sub(b, a), h = clamp(dot(pa, ba) / dot(ba, ba)); return len(sub(pa, mul(ba, h))); };
/** skin weights: the nearest bones of `bones` ([name] or [name, segment key]), blended over `B` metres */
function weigh(pos, bones, B) {
  const joints = [], weights = [];
  for (let i = 0; i < pos.length; i += 3) {
    const p = [pos[i], pos[i + 1], pos[i + 2]];
    const ds = bones.map((b) => { const [name, key] = Array.isArray(b) ? b : [b, b]; return [name, Math.min(...SEG[key].map((s) => segDist(p, s)))]; });
    const d0 = Math.min(...ds.map((d) => d[1]));
    const acc = new Map();
    for (const [name, d] of ds) acc.set(name, (acc.get(name) ?? 0) + Math.exp(-(((d - d0) / B) ** 2)));
    const top = [...acc].sort((a, b) => b[1] - a[1]).slice(0, 4), sum = top.reduce((s, x) => s + x[1], 0);
    for (let k = 0; k < 4; k++) { joints.push(top[k] ? BI[top[k][0]] : 0); weights.push(top[k] ? top[k][1] / sum : 0); }
  }
  return { joints, weights };
}

/** the head's skin by height: the whole face moves with the Head bone (as the features laid on it do), the neck
 *  shares Neck and the chest below it */
function weighByHeight(pos) {
  const joints = [], weights = [];
  for (let i = 0; i < pos.length; i += 3) {
    const y = pos[i + 1], h = smooth(0.835, 0.87, y), n = (1 - h) * smooth(0.77, 0.81, y), c = 1 - h - n;
    joints.push(BI.Head, BI.Neck, BI.Chest, 0); weights.push(h, n, c, 0);
  }
  return { joints, weights };
}

// ── the kids ──────────────────────────────────────────────────────────
// coat: the seat colour (each reads from behind by it); hat, scarf and mittens in friendly colours against it
export const KIDS = [
  { name: 'pip', skin: 0xf0c4a0, hair: 0x7a4220, iris: 0x6a4a22, style: 'fringe', coat: 0xe33b2e, pants: 0x24305e, boot: 0x5a3a26,
    hat: { main: 0x2f9e4f, stripe: 0xf5c21b, bobble: 0xf5c21b }, scarf: { main: 0xf5c21b, stripe: 0x2f9e4f }, mitten: 0x2f9e4f, freckles: true },
  { name: 'juno', skin: 0x6a4028, hair: 0x1a120c, iris: 0x3a2212, style: 'pigtails', tie: 0xf59a2a, coat: 0x2b6fe8, pants: 0x2a2a44, boot: 0x4a2f22,
    hat: { main: 0xe8508a, stripe: 0xf59a2a, bobble: 0xf59a2a }, scarf: { main: 0xf59a2a, stripe: 0xe8508a }, mitten: 0xe8508a },
  { name: 'theo', skin: 0x8a5838, hair: 0x15100c, iris: 0x3a2212, style: 'short', coat: 0x2fb350, pants: 0x3a3a48, boot: 0x2a2a30,
    hat: { main: 0xe33b2e, stripe: 0xf5c21b, bobble: 0xf5c21b, flaps: true }, scarf: { main: 0x2b6fe8, stripe: 0xf5c21b }, mitten: 0xe33b2e },
  { name: 'mira', skin: 0xe8b890, hair: 0xb0602a, iris: 0x4a8050, style: 'long', coat: 0xf5c21b, pants: 0x5a3a8a, boot: 0x6a3a2a,
    hat: { main: 0x2b6fe8, stripe: 0xe33b2e, bobble: 0xe33b2e }, scarf: { main: 0xe33b2e, stripe: 0x2b6fe8 }, mitten: 0x2b6fe8, freckles: true },
  { name: 'rosa', skin: 0xc98e60, hair: 0x2a1810, iris: 0x4a2a14, style: 'ponytail', tie: 0xf07aa0, coat: 0x8a4ad0, pants: 0x2a2a3c, boot: 0x3a2630,
    hat: { main: 0x1fb5a8, stripe: 0xf07aa0, bobble: 0xf07aa0 }, scarf: { main: 0xf07aa0, stripe: 0x1fb5a8 }, mitten: 0x1fb5a8 },
  { name: 'kit', skin: 0xf2d0b0, hair: 0xe0b45a, iris: 0x3a6aa8, style: 'messy', coat: 0xf08c1e, pants: 0x24506a, boot: 0x3a2a20,
    hat: { main: 0x2a5ad8, stripe: 0x5ad0f0, bobble: 0xe33b2e }, scarf: { main: 0x2fb350, stripe: 0xf5c21b }, mitten: 0x2a5ad8 },
];

// ── the head ──────────────────────────────────────────────────────────
const HC = [0, 0.985, 0];
const RF = 0.125; // the face chart: chart metres to angles about HC
const cranium = ellipsoid(add(HC, [0, 0.012, -0.006]), [0.134, 0.13, 0.128]);
const face = (() => {
  const jaw = ellipsoid(add(HC, [0, -0.05, 0.018]), [0.112, 0.082, 0.104]);
  const cheekL = sphere(add(HC, [0.058, -0.052, 0.062]), 0.052), cheekR = sphere(add(HC, [-0.058, -0.052, 0.062]), 0.052);
  return (p) => smin(smin(cranium(p), jaw(p), 0.045), Math.min(cheekL(p), cheekR(p)), 0.03);
})();
const neck = capsule([0, 0.775, -0.004], [0, 0.9, -0.012], 0.047);
const earOf = (sx) => ellipsoid(add(HC, [sx * 0.13, -0.014, -0.008]), [0.022, 0.032, 0.017]);
const ears = (p) => Math.min(earOf(1)(p), earOf(-1)(p));
/** the chart: (X, Y) metres across the face from HC's front to a point on `f`'s surface, with its normal */
function chartOn(f) {
  const cache = new Map();
  return (X, Y) => {
    const key = X.toFixed(6) + ',' + Y.toFixed(6);
    if (cache.has(key)) return cache.get(key);
    const a = X / RF, b = Y / RF, dir = [Math.sin(a) * Math.cos(b), Math.sin(b), Math.cos(a) * Math.cos(b)];
    const s = trace(f, add(HC, mul(dir, 0.4)), mul(dir, -1), 1);
    const r = { p: s, n: gradient(f, s, 0.0008) };
    cache.set(key, r);
    return r;
  };
}
const chartFace = chartOn(face);
// the features' places on the chart
const EYE = { x: 0.048, y: -0.006, a: 0.0255, b: 0.0305 };
const NOSE = { y: -0.036 };
const MOUTH_Y = -0.067;
const BROW_Y = 0.052;
const nosePt = (() => { const c = chartFace(0, NOSE.y); return add(c.p, mul(c.n, 0.004)); })();
const nose = sphere(nosePt, 0.0165);
const skinHead = (p) => smin(smin(smin(face(p), nose(p), 0.008), ears(p), 0.008), neck(p), 0.03);
const chart = chartOn((p) => smin(face(p), nose(p), 0.008));

// ── piece helpers ─────────────────────────────────────────────────────
/** a piece of several sub-shapes: its distance and, for colour, the sub-shape nearest a point */
function parts(list, k = 0) {
  const f = (p) => { let d = list[0][0](p); for (let i = 1; i < list.length; i++) d = smin(d, list[i][0](p), k); return d; };
  const col = (p) => { let best = 0, bd = Infinity; for (let i = 0; i < list.length; i++) { const d = list[i][0](p); if (d < bd) { bd = d; best = i; } } const c = list[best][1]; return typeof c === 'function' ? c(p) : c; };
  return { f, col };
}
/** an ellipsoid in a local frame (u, v, n), radii along each */
const frameEllipsoid = (c, u, v, n, r) => (p) => { const d = sub(p, c); return ellipsoid([0, 0, 0], r)([dot(d, u), dot(d, v), dot(d, n)]); };
/** a flat strip along a polyline: half width hw across, half thickness ht along `depth`, rounded by r */
function ribbon(pts, hw, ht, r, depth = [0, 0, 1]) {
  const segs = [];
  for (let i = 0; i + 1 < pts.length; i++) {
    const a = pts[i], b = pts[i + 1], t = norm(sub(b, a)), L = len(sub(b, a));
    const n = norm(sub(depth, mul(t, dot(depth, t)))), w = cross(t, n);
    segs.push({ a, t, n, w, L });
  }
  return (p) => {
    let best = Infinity;
    for (const s of segs) {
      const d = sub(p, s.a), along = dot(d, s.t), x = Math.abs(dot(d, s.w)) - hw + r, y = Math.abs(dot(d, s.n)) - ht + r, z = Math.abs(along - s.L / 2) - s.L / 2;
      const q = Math.hypot(Math.max(x, 0), Math.max(y, 0), Math.max(z, 0)) + Math.min(Math.max(x, y, z), 0) - r;
      best = Math.min(best, q);
    }
    return best;
  };
}
/** where along a polyline (0..1) a point is nearest */
function alongOf(pts) {
  const L = []; let tot = 0;
  for (let i = 0; i + 1 < pts.length; i++) { L.push(tot); tot += len(sub(pts[i + 1], pts[i])); }
  return (p) => {
    let bd = Infinity, bt = 0;
    for (let i = 0; i + 1 < pts.length; i++) {
      const a = pts[i], ba = sub(pts[i + 1], a), h = clamp(dot(sub(p, a), ba) / dot(ba, ba)), d = len(sub(sub(p, a), mul(ba, h)));
      if (d < bd) { bd = d; bt = (L[i] + h * len(ba)) / tot; }
    }
    return bt;
  };
}

// ── the body (the same for every kid but its colours) ────────────────
const coatShape = (p) => {
  const base = coatBase(p);
  // quilted channels round the body, seams every 7 cm (pulled in at each seam, puffed out between)
  const q = (((p[1] - 0.428) / 0.07) % 1 + 1) % 1, seam = Math.pow(1 - Math.sin(PI * q), 3) * smooth(0.79, 0.74, p[1]);
  return smax(base + 0.008 * seam, 0.405 - p[1], 0.02);
};
const coatBase = (p) => smin(ellipsoid([0, 0.605, 0.002], [0.158, 0.218, 0.13])(p), capsule([-0.118, 0.757, -0.006], [0.118, 0.757, -0.006], 0.074)(p), 0.05) - 0.012;
const collar = (p) => {
  const q = [p[0] / 1.12, p[1], p[2] / 0.98];
  return torusY([0, 0.792, -0.004], 0.078, 0.026)(q) * 0.98;
};
function sleeve(sx) {
  const S = add(J[sx > 0 ? 'UpperArmL' : 'UpperArmR'], [0, 0.012, 0]), W = J[sx > 0 ? 'HandL' : 'HandR'];
  const core = roundCone(S, add(W, [0, 0.02, 0]), 0.058, 0.047);
  return (p) => {
    const t = (S[1] - p[1]) / (S[1] - W[1]), q = ((t / 0.25) % 1 + 1) % 1, seam = Math.pow(1 - Math.sin(PI * q), 3) * smooth(0.05, 0.2, t) * smooth(0.98, 0.85, t);
    return core(p) + 0.006 * seam;
  };
}
function mitten(sx) {
  const W = J[sx > 0 ? 'HandL' : 'HandR'];
  const cuff = (p) => torusY(add(W, [0, 0.014, 0]), 0.04, 0.014)(p) - 0.0012 * Math.cos(Math.atan2(p[0] - W[0], p[2] - W[2]) * 24);
  const palm = ellipsoid(add(W, [0, -0.045, 0.004]), [0.036, 0.048, 0.032]);
  const thumb = capsule(add(W, [-sx * 0.02, -0.022, 0.018]), add(W, [-sx * 0.034, -0.05, 0.03]), 0.0135);
  return { cuff, hand: (p) => smin(palm(p), thumb(p), 0.012) };
}
const pantsShape = (() => {
  const pelvis = ellipsoid([0, 0.447, -0.004], [0.128, 0.078, 0.106]);
  const leg = (sx) => chain([[sx * 0.075, 0.435, 0], [sx * 0.075, 0.25, 0.004], [sx * 0.075, 0.12, 0]], [0.068, 0.057, 0.052]);
  const L = leg(1), R = leg(-1);
  return (p) => smin(pelvis(p), Math.min(L(p), R(p)), 0.035);
})();
function boot(sx) {
  const x = sx * 0.075;
  const shaft = roundCone([x, 0.07, -0.006], [x, 0.168, 0], 0.056, 0.058);
  const foot = roundCone([x, 0.05, -0.034], [x, 0.048, 0.09], 0.05, 0.046);
  const body = (p) => smax(smin(shaft(p), foot(p), 0.025), -p[1], 0.004);
  const fur = (p) => torusY([x, 0.172, 0], 0.057, 0.017)(p) - 0.004 * fuzz(p[0] * 160, p[1] * 160, p[2] * 160);
  return { body, fur };
}

// ── the hat, the hair and the scarf (per kid) ─────────────────────────
// the hat's edge: low on the forehead, lower at the back, over the tops of the ears
const hatCut = (p) => HC[1] + 0.02 + 0.4 * p[2];
const hatVol = (p) => smin(ellipsoid(add(HC, [0, 0.014, -0.006]), [0.148, 0.144, 0.142])(p), ellipsoid(add(HC, [0, 0.088, -0.016]), [0.122, 0.095, 0.116])(p), 0.04);
function hatOf(k) {
  const H = k.hat, main = lin(H.main), stripe = lin(H.stripe);
  const above = (p) => p[1] - hatCut(p);
  const shell = (p) => {
    const a = above(p), band = smooth(0.038, 0.03, a), rib = 0.0016 * Math.cos(Math.atan2(p[0] - HC[0], p[2] - HC[2]) * 44) * band;
    return smax(hatVol(p) - 0.008 * band - rib, -a, 0.005);
  };
  const shellCol = (p) => {
    const a = above(p);
    if (a < 0.036) return main; // the folded cuff
    const s = Math.floor((a - 0.036) / 0.024);
    return s % 2 === 0 && s < 4 ? stripe : main;
  };
  const top = add(HC, [0, 0.19, -0.022]);
  const bobble = (p) => sphere(top, 0.043)(p) - 0.007 * fuzz(p[0] * 120, p[1] * 120, p[2] * 120);
  const list = [[shell, shellCol], [bobble, lin(H.bobble)]];
  if (H.flaps) for (const sx of [1, -1]) {
    const c = add(HC, [sx * 0.136, -0.035, -0.012]);
    list.push([(p) => smax(ellipsoid(c, [0.026, 0.065, 0.055])(p), -(p[0] * sx - 0.1), 0.01), main]);
    const t0 = add(HC, [sx * 0.142, -0.095, -0.01]), t1 = add(HC, [sx * 0.148, -0.14, 0.0]);
    list.push([chain([t0, t1], [0.009, 0.007]), stripe]);
    list.push([(p) => sphere(add(t1, [0, -0.012, 0]), 0.016)(p) - 0.003 * fuzz(p[0] * 150, p[1] * 150, p[2] * 150), lin(H.bobble)]);
  }
  return parts(list, 0.004);
}
function hairOf(k) {
  const col = lin(k.hair);
  const pieces = [];
  // the hair at the back and the sides below the hat (its line rises toward the face and stays off it)
  const line = (p) => lerp(HC[1] - 0.075, HC[1] + 0.025, smooth(-0.05, 0.03, p[2]));
  const back = k.style === 'short' ? 0.005 : 0.008;
  pieces.push((p) => smax(smax(face(p) - back, line(p) - p[1], 0.012), p[2] - 0.045, 0.012));
  // locks under the hat's front edge, across the forehead
  const fr = k.style === 'messy' ? { n: 7, w: 0.14, r: [0.021, 0.03, 0.012] } : k.style === 'short' ? { n: 5, w: 0.1, r: [0.017, 0.016, 0.008] } : { n: 6, w: 0.13, r: [0.02, 0.02, 0.01] };
  for (let i = 0; i < fr.n; i++) {
    const X = (i / (fr.n - 1) - 0.5) * fr.w, Y = 0.071 - Math.abs(X) * 0.12 + (k.style === 'messy' ? (i % 2) * 0.008 : 0);
    const c = chart(X, Y), n = c.n, u = norm(cross([0, 1, 0], n)), v = norm(cross(n, u));
    const tilt = X * 4 * (k.style === 'messy' ? 1.6 : 1); // the locks fan out from the middle
    const uu = norm(add(mul(u, Math.cos(tilt)), mul(v, Math.sin(tilt)))), vv = cross(n, uu);
    pieces.push(frameEllipsoid(add(c.p, mul(n, 0.004)), uu, vv, n, fr.r));
  }
  // sideburn tufts in front of the ears
  for (const sx of [1, -1]) { const c = chart(sx * 0.112, 0.03), u = norm(cross([0, 1, 0], c.n)), v = cross(c.n, u); pieces.push(frameEllipsoid(add(c.p, mul(c.n, -0.002)), u, v, c.n, [0.01, 0.022, 0.007])); }
  const extra = [];
  if (k.style === 'pigtails') for (const sx of [1, -1]) {
    const a = add(HC, [sx * 0.112, -0.035, -0.055]), b = add(HC, [sx * 0.165, -0.1, -0.045]), c = add(HC, [sx * 0.182, -0.15, -0.035]);
    const lumps = [];
    for (let i = 0; i <= 5; i++) { const t = i / 5, q = t < 0.5 ? mix(a, b, t * 2) : mix(b, c, (t - 0.5) * 2); lumps.push(sphere(q, 0.026 - 0.008 * t)); }
    pieces.push((p) => { let d = lumps[0](p); for (const f of lumps.slice(1)) d = smin(d, f(p), 0.008); return d; });
    extra.push([(p) => torusY(add(c, [0, 0.008, 0]), 0.016, 0.008)(p), lin(k.tie)]);
    pieces.push(sphere(add(c, [0, -0.02, 0]), 0.022));
  }
  if (k.style === 'ponytail') {
    const a = add(HC, [0, -0.035, -0.128]), b = add(HC, [0, -0.085, -0.17]), c = add(HC, [0, -0.17, -0.165]), d = add(HC, [0, -0.215, -0.15]);
    pieces.push(chain([a, b, c, d], [0.03, 0.034, 0.026, 0.012]));
    extra.push([(p) => sphere(add(a, [0, 0, -0.012]), 0.026)(p) - 0.003 * fuzz(p[0] * 150, p[1] * 150, p[2] * 150), lin(k.tie)]);
  }
  if (k.style === 'long') {
    const sheet = (p) => smax(ellipsoid(add(HC, [0, -0.11, -0.085]), [0.13, 0.135, 0.06])(p), p[2] - (HC[2] - 0.02), 0.02);
    pieces.push(sheet);
    for (const sx of [1, -1]) pieces.push(chain([add(HC, [sx * 0.118, -0.02, -0.02]), add(HC, [sx * 0.13, -0.12, -0.03]), add(HC, [sx * 0.12, -0.2, -0.045])], [0.024, 0.026, 0.014]));
  }
  const f = (p) => { let d = pieces[0](p); for (let i = 1; i < pieces.length; i++) d = smin(d, pieces[i](p), 0.006); return d - 0.0015 * fuzz(p[0] * 120, p[1] * 40, p[2] * 120); };
  // a little variation along the strands: lighter toward the ends
  const hcol = (p) => mix(col, col.map((c) => Math.min(1, c * 1.5 + 0.01)), 0.3 * fuzz(p[0] * 90, p[1] * 300, p[2] * 90));
  return parts([[f, hcol], ...extra], 0.003);
}
// the coat's surface seen from the front (scarf ends lie on it)
function onCoat(x, y, out) {
  const s = trace(coatShape, [x, y, 0.4], [0, 0, -1], 1);
  return [x, y, s[2] + out];
}
function scarfOf(k) {
  const main = lin(k.scarf.main), stripe = lin(k.scarf.stripe);
  const wrap1 = (p) => { const q = [p[0] / 1.08, p[1], p[2]]; return torusY([0, 0.808, 0.004], 0.07, 0.025)(q); };
  const wrap2 = (p) => { const q = [p[0] / 1.06, p[1], p[2]]; return torusY([0, 0.834, 0.0], 0.062, 0.022)(q); };
  const knit = (p) => 0.0014 * Math.cos(Math.atan2(p[0], p[2]) * 36);
  const wrap = (p) => smin(wrap1(p), wrap2(p), 0.01) - knit(p);
  const wrapCol = (p) => (Math.abs(p[1] - 0.82) < 0.006 ? stripe : main);
  // two ends from a knot at the front, hanging down the coat
  const knot = [0.035, 0.79, 0.1];
  const endA = [[0.035, 0.8, 0], [0.04, 0.74, 0], [0.046, 0.68, 0], [0.05, 0.62, 0], [0.052, 0.575, 0]].map(([x, y], i) => (i === 0 ? knot : onCoat(x, y, 0.013)));
  const endB = [[0.045, 0.8, 0], [0.072, 0.75, 0], [0.088, 0.7, 0], [0.098, 0.655, 0]].map(([x, y], i) => (i === 0 ? add(knot, [0.012, 0, 0]) : onCoat(x, y, 0.012)));
  const tails = [endA, endB].map((pts) => {
    const r = ribbon(pts, 0.024, 0.008, 0.006), at = alongOf(pts), last = pts[pts.length - 1];
    const fringe = [-0.016, -0.005, 0.006, 0.017].map((dx) => capsule(add(last, [dx, -0.004, 0]), add(last, [dx * 1.15, -0.03, 0.002]), 0.0042));
    const f = (p) => { let d = r(p) - 0.001 * Math.cos(dot(sub(p, last), [1, 0, 0]) * 600); for (const g of fringe) d = smin(d, g(p), 0.003); return d; };
    const c = (p) => { const t = at(p); return (t > 0.6 && t < 0.7) || (t > 0.78 && t < 0.86) ? stripe : main; };
    return [f, c];
  });
  const knotF = ellipsoid(knot, [0.03, 0.026, 0.022]);
  const neckPart = parts([[wrap, wrapCol], [knotF, main]], 0.008);
  return { neck: neckPart, tails: parts(tails, 0.002) };
}

// ── the skin's colour: rosy cheeks, a rosy nose tip, freckles for some ──
function skinColOf(k) {
  const base = lin(k.skin), dark = 1 - (((k.skin >> 16) & 255) + ((k.skin >> 8) & 255) + (k.skin & 255)) / 765;
  const blushC = [0.92, 0.32, 0.36].map((c, i) => lerp(c, base[i], 0.25)), cheeks = [1, -1].map((sx) => chart(sx * 0.064, -0.047).p), noseTip = add(nosePt, [0, 0, 0.016]);
  const fr = k.freckles ? Array.from({ length: 18 }, (_, i) => { const sx = i % 2 ? 1 : -1, X = sx * (0.04 + 0.04 * fuzz(i * 3.1, 1, 0)), Y = -0.03 - 0.03 * fuzz(i * 1.7, 5, 0); return chart(X, Y).p; }) : [];
  const amt = lerp(0.75, 0.45, dark);
  return (p) => {
    let b = 0;
    for (const c of cheeks) { const d2 = (p[0] - c[0]) ** 2 + ((p[1] - c[1]) * 1.25) ** 2 + (p[2] - c[2]) ** 2; b = Math.max(b, Math.exp(-d2 / 0.022 ** 2)); }
    b = Math.max(b, 0.45 * Math.exp(-(len(sub(p, noseTip)) ** 2) / 0.012 ** 2));
    let c = mix(base, blushC, amt * b);
    for (const f of fr) if (len(sub(p, f)) < 0.0024) c = c.map((x) => x * 0.8);
    return c;
  };
}

// ── the face's features: thin grids laid on the skin, the expressions as morph targets ──
const EXPRS = ['grin', 'bliss', 'fear', 'wince', 'blink'];
// each expression's settings; the rest are the base's
const FACE_BASE = {
  eyeK: 1, pupil: 0.44, lidU: (xn, b) => 0.84 * b * Math.sqrt(Math.max(0, 1 - xn * xn)), lidL: (xn, b) => -b * Math.sqrt(Math.max(0, 1 - xn * xn)), lash: 0.0034,
  brow: { y: 0, arch: 0.005, inner: 0 },
  mouth: { w: 0.027, up: 0.008, depth: 0.005, teeth: 0, tongue: 0, y: 0 },
};
const FACE_EXPR = {
  grin: { lidU: (xn, b) => 0.76 * b * Math.sqrt(Math.max(0, 1 - xn * xn)), lidL: (xn, b) => -0.72 * b * Math.sqrt(Math.max(0, 1 - xn * xn)),
    brow: { y: 0.003, arch: 0.006, inner: 0 }, mouth: { w: 0.041, up: 0.012, depth: 0.03, teeth: 0.22, tongue: 0.36, y: 0.003 } },
  bliss: { lidU: (xn, b) => -0.3 * b + 0.75 * b * (1 - xn * xn), lidL: (xn, b) => -0.3 * b + 0.75 * b * (1 - xn * xn) + 0.0015,
    brow: { y: 0.007, arch: 0.008, inner: 0.002 }, mouth: { w: 0.043, up: 0.014, depth: 0.035, teeth: 0.2, tongue: 0.42, y: 0.004 } },
  fear: { eyeK: 1.17, pupil: 0.3, lidU: (xn, b) => 1.06 * b * Math.sqrt(Math.max(0, 1 - xn * xn)), brow: { y: 0.013, arch: 0.007, inner: 0.007 },
    mouth: { w: 0.016, o: true, depth: 0.034, teeth: 0.12, tongue: 0.3, y: -0.004 } },
  wince: { lidU: (xn, b) => -0.08 * b - 0.1 * b * (1 - xn * xn), lidL: (xn, b) => -0.08 * b - 0.1 * b * (1 - xn * xn) + 0.0015, lash: 0.0068,
    brow: { y: -0.004, arch: 0.0, inner: -0.011 }, mouth: { w: 0.034, up: -0.005, depth: 0.015, teeth: 0.85, tongue: 0, y: 0.001 } },
  blink: { lidU: (xn, b) => -0.12 * b - 0.18 * b * (1 - xn * xn), lidL: (xn, b) => -0.12 * b - 0.18 * b * (1 - xn * xn) + 0.0015 },
};
const exprOf = (name) => {
  const e = FACE_EXPR[name] ?? {};
  return { ...FACE_BASE, ...e, brow: { ...FACE_BASE.brow, ...e.brow }, mouth: e.mouth ? { ...FACE_BASE.mouth, ...e.mouth } : FACE_BASE.mouth };
};
/** a grid of (cols+1) x (rows+1) vertices; at(i, j, E) gives [X, Y, out] on the chart for expression E (null the base) */
function featureGrid(cols, rows, at, color, wrapCols = false) {
  const shapes = [null, ...EXPRS].map((n) => {
    const E = exprOf(n), pos = [], nrm = [];
    for (let j = 0; j <= rows; j++) for (let i = 0; i <= cols; i++) {
      const [X, Y, out] = at(i, j, E), c = chart(X, Y);
      pos.push(...add(c.p, mul(c.n, out))); nrm.push(...c.n);
    }
    return { pos, nrm };
  });
  const col = [];
  for (let j = 0; j <= rows; j++) for (let i = 0; i <= cols; i++) col.push(...color(i, j));
  const idx = [], W = cols + 1;
  for (let j = 0; j < rows; j++) for (let i = 0; i < (wrapCols ? cols : cols); i++) {
    const a = j * W + i, b = a + 1, c = a + W + 1, d = a + W;
    idx.push(a, b, c, a, c, d);
  }
  // wind toward the outside (the skin's normal) whichever way the grid runs, judged on the shape where the triangle is
  // largest (a band can be closed flat in the base and open in an expression)
  for (let t = 0; t < idx.length; t += 3) {
    const [A, B, C] = [idx[t] * 3, idx[t + 1] * 3, idx[t + 2] * 3];
    let best = 0;
    for (const { pos: P, nrm: N } of shapes) {
      const fn = cross(sub(P.slice(B, B + 3), P.slice(A, A + 3)), sub(P.slice(C, C + 3), P.slice(A, A + 3)));
      const d = dot(fn, add(add(N.slice(A, A + 3), N.slice(B, B + 3)), N.slice(C, C + 3)));
      if (Math.abs(d) > Math.abs(best)) best = d;
    }
    if (best < 0) { const x = idx[t + 1]; idx[t + 1] = idx[t + 2]; idx[t + 2] = x; }
  }
  return { shapes, col, idx };
}
function concatGrids(gs) {
  const out = { shapes: gs[0].shapes.map(() => ({ pos: [], nrm: [] })), col: [], idx: [] };
  for (const g of gs) {
    const base = out.col.length / 3;
    g.shapes.forEach((s, k) => { out.shapes[k].pos.push(...s.pos); out.shapes[k].nrm.push(...s.nrm); });
    out.col.push(...g.col); out.idx.push(...g.idx.map((i) => i + base));
  }
  return out;
}
// how far above the skin a point of an eye sits: the eye's dome, the lids over it
const eyeR = (X, Y, sx, E) => Math.hypot((X - sx * EYE.x) / (EYE.a * E.eyeK), (Y - EYE.y) / (EYE.b * E.eyeK));
const dome = (r, E) => 0.0012 + 0.0036 * E.eyeK * Math.max(0, 1 - r * r);
function faceGrids(k) {
  const skin = skinColOf(k), white = lin(0xf6f4f0), iris = lin(k.iris), irisLight = iris.map((c) => Math.min(1, c * 2.0 + 0.02)), pupil = [0.006, 0.005, 0.006];
  const lashC = [0.012, 0.009, 0.008], browC = lin(k.hair).map((c) => c * 0.7), mouthC = lin(0x5a1218), teethC = lin(0xfaf6ee), tongueC = lin(0xe0606a);
  const grids = { lids: [], eyes: [], marks: [] };
  for (const sx of [1, -1]) {
    const ex = sx * EYE.x;
    // the white: a dome over the eye's oval
    const RINGS = [0, 0.35, 0.65, 0.88, 1];
    grids.eyes.push(featureGrid(24, RINGS.length - 1, (i, j, E) => {
      const a = (i / 24) * TAU, r = RINGS[j];
      const X = ex + Math.cos(a) * r * EYE.a * E.eyeK, Y = EYE.y + Math.sin(a) * r * EYE.b * E.eyeK;
      return [X, Y, dome(r, E)];
    }, (i, j) => mix(white, white.map((c) => c * 0.78), smooth(0.2, 1, Math.sin((i / 24) * TAU)) * RINGS[j] * 0.8)));
    // the iris and pupil, looking a little in and down; a dark ring at its edge
    const IR = 0.0185, ic = [ex - sx * 0.0018, EYE.y - 0.002];
    const IRINGS = [0, 1, 1, 1.6, 2, 2, 2.25]; // in units of the pupil's radius then fractions out to the edge (resolved per expression)
    grids.eyes.push(featureGrid(24, 6, (i, j, E) => {
      const a = (i / 24) * TAU, pr = E.pupil;
      const R = [0, pr * 0.85, pr, lerp(pr, 0.9, 0.5), 0.86, 0.86, 1][j] * IR;
      const X = ic[0] + Math.cos(a) * R, Y = ic[1] + Math.sin(a) * R;
      return [X, Y, dome(eyeR(X, Y, sx, E), E) + 0.0007];
    }, (i, j) => [pupil, pupil, pupil, irisLight, iris, iris.map((c) => c * 0.35), iris.map((c) => c * 0.3)][j]));
    // two highlights, the same side on both eyes (the sun's side)
    for (const [hx, hy, hr] of [[0.0055, 0.0068, 0.0052], [-0.0055, -0.0062, 0.0024]]) {
      grids.eyes.push(featureGrid(12, 1, (i, j, E) => {
        const a = (i / 12) * TAU, R = j * hr, X = ic[0] + hx + Math.cos(a) * R, Y = ic[1] + hy + Math.sin(a) * R;
        return [X, Y, dome(eyeR(X, Y, sx, E), E) + 0.0014];
      }, () => [1, 1, 1]));
    }
    // the lids: from the oval's outer edge to each lid's line, the upper one finished by a dark lash line
    const OUTK = 1.14, NC = 16;
    const lidOut = (X, Y, E, lower) => { const r = eyeR(X, Y, sx, E); return dome(Math.min(r, 1), E) + 0.0007 + 0.0016 * (1 - smooth(0.92, OUTK, r)) - (lower ? 0.0003 : 0); };
    const col = (i, E) => { const xn = (i / NC) * 2 - 1, x = xn * EYE.a * E.eyeK * OUTK; return { xn: x / (EYE.a * E.eyeK), x, top: EYE.b * E.eyeK * OUTK * Math.sqrt(Math.max(0, 1 - xn * xn)) }; };
    const upperEdge = (i, E) => { const c = col(i, E); return clamp(E.lidU(c.xn, EYE.b * E.eyeK), -c.top, c.top); };
    const lowerEdge = (i, E) => { const c = col(i, E); return clamp(E.lidL(c.xn, EYE.b * E.eyeK), -c.top, c.top); };
    const LR = 5;
    grids.lids.push(featureGrid(NC, LR, (i, j, E) => { // upper lid skin: top of the oval down to the lash line
      const c = col(i, E), e = Math.min(c.top, upperEdge(i, E) + E.lash), Y = EYE.y + lerp(c.top, e, j / LR), X = ex + sx * c.x;
      return [X, Y, lidOut(X, Y, E, false)];
    }, () => skin(chart(ex, EYE.y + EYE.b).p)));
    grids.marks.push(featureGrid(NC, 1, (i, j, E) => { // the lash line
      const c = col(i, E), e = upperEdge(i, E), Y = EYE.y + (j ? e : Math.min(c.top, e + E.lash)), X = ex + sx * c.x;
      return [X, Y, lidOut(X, Y, E, false) + 0.0002];
    }, () => lashC));
    grids.lids.push(featureGrid(NC, LR, (i, j, E) => { // lower lid: bottom of the oval up to its line
      const c = col(i, E), e = Math.max(-c.top, lowerEdge(i, E)), Y = EYE.y + lerp(-c.top, e, j / LR), X = ex + sx * c.x;
      return [X, Y, lidOut(X, Y, E, true)];
    }, () => skin(chart(ex, EYE.y - EYE.b).p)));
    // the brow: a short arc above the eye, thicker at its inner end
    const BN = 10;
    grids.marks.push(featureGrid(BN, 1, (i, j, E) => {
      const t = i / BN, xl = lerp(-0.017, 0.02, t), xn = (t - 0.4) / 0.6, B = E.brow;
      const yc = EYE.y + BROW_Y - 0.006 + B.y + B.arch * (1 - xn * xn) + B.inner * (1 - t) - 0.004 * t;
      const th = lerp(0.0062, 0.0032, t);
      const Y = yc + (j ? -th / 2 : th / 2), X = ex + sx * xl;
      return [X, Y, 0.004];
    }, () => browC));
  }
  // the mouth: teeth along the top, dark inside, the tongue at the bottom; corners closed
  const MN = 18, my = (E) => MOUTH_Y + E.mouth.y;
  const lipU = (xn, E) => { const M = E.mouth; return M.o ? my(E) + 0.45 * M.depth * Math.sqrt(Math.max(0, 1 - xn * xn)) : my(E) + M.up * xn * xn; };
  const depth = (xn, E) => { const M = E.mouth; return M.o ? M.depth * Math.sqrt(Math.max(0, 1 - xn * xn)) : M.depth * Math.pow(Math.max(0, 1 - xn * xn), 0.75); };
  const mouthRow = (band) => (i, j, E) => {
    const xn = (i / MN) * 2 - 1, X = xn * E.mouth.w, U = lipU(xn, E), D = depth(xn, E), T = D * E.mouth.teeth, G = D * E.mouth.tongue * Math.max(0, 1 - xn * xn);
    const rows = band === 0 ? [U, U - T] : band === 1 ? [U - T, U - D + G] : [U - D + G, U - D];
    return [X, rows[j], 0.0012 + (band === 1 ? 0 : 0.0002)];
  };
  grids.marks.push(featureGrid(MN, 1, mouthRow(1), () => mouthC));
  grids.marks.push(featureGrid(MN, 1, mouthRow(0), () => teethC));
  grids.marks.push(featureGrid(MN, 1, mouthRow(2), () => tongueC));
  return Object.fromEntries(Object.entries(grids).map(([n, g]) => [n, concatGrids(g)]));
}

// ── meshing and writing ───────────────────────────────────────────────
const toRGBA = (c) => { const o = []; for (let i = 0; i < c.length; i += 3) o.push(c[i], c[i + 1], c[i + 2], 1); return o; };
async function piece(sdf, col, lo, hi, h, err) {
  const m = await simplify(mesh(sdf, lo, hi, h, col), err);
  return m;
}
function shading(cls, k) {
  const ext = {};
  if (cls === 'cloth') { ext.KHR_materials_sheen = { sheenColorFactor: [0.06, 0.06, 0.06], sheenRoughnessFactor: 0.9 }; ext.KHR_materials_specular = { specularFactor: 0.05 }; }
  if (cls === 'fur') { ext.KHR_materials_sheen = { sheenColorFactor: [0.12, 0.12, 0.12], sheenRoughnessFactor: 0.6 }; ext.KHR_materials_specular = { specularFactor: 0.08 }; }
  if (cls === 'hair') { ext.KHR_materials_sheen = { sheenColorFactor: [0.1, 0.09, 0.08], sheenRoughnessFactor: 0.55 }; ext.KHR_materials_specular = { specularFactor: 0.12 }; }
  if (cls === 'rubber') ext.KHR_materials_specular = { specularFactor: 0.25 };
  if (cls === 'skin') {
    const dark = 1 - (((k.skin >> 16) & 255) + ((k.skin >> 8) & 255) + (k.skin & 255)) / 765;
    ext.KHR_materials_sheen = { sheenColorFactor: [0.03, 0.02, 0.018], sheenRoughnessFactor: 0.7 };
    ext.KHR_materials_specular = { specularFactor: 0.2 }; ext.KHR_materials_ior = { ior: 1.4 };
    return { ext, extras: { skin_shading: { scatter: [lerp(0.62, 0.55, dark), lerp(0.38, 0.32, dark), lerp(0.3, 0.24, dark)], wrap: 0.28, translucency: lerp(0.12, 0.08, dark) } } };
  }
  if (cls === 'eye') { ext.KHR_materials_clearcoat = { clearcoatFactor: 0.6, clearcoatRoughnessFactor: 0.12 }; ext.KHR_materials_specular = { specularFactor: 0.4 }; }
  return { ext };
}

async function build(k) {
  const t0 = Date.now();
  const glb = new Glb();
  const mat = (name, cls, rough) => { const s = shading(cls, k); return glb.pbr(name, null, null, { rough, ext: s.ext, extras: s.extras }); };
  const M = { skin: mat('skin', 'skin', 0.55), cloth: mat('cloth', 'cloth', 1), knit: mat('knit', 'cloth', 1), hair: mat('hair', 'hair', 0.62),
    rubber: mat('boot', 'rubber', 0.8), fur: mat('fur', 'fur', 1), eye: mat('eye', 'eye', 0.25), marks: mat('marks', 'cloth', 0.6) };
  const coat = lin(k.coat), coatDark = coat.map((c) => c * 0.55), pants = lin(k.pants), bootC = lin(k.boot), mittenC = lin(k.mitten);
  const body = []; // [mesh, material, bones, blend]
  const H = 0.0055, HF = 0.0035, E1 = 0.0024, E0 = 0.0009;
  const add1 = async (sdf, col, lo, hi, h, err, material, bones, B) => { const m = await piece(sdf, col, lo, hi, h, err); if (process.env.KIDS_VERBOSE) console.log("  piece", body.length, m.idx.length / 3); body.push([m, material, bones, B]); };
  // the coat: quilted, a zip down the front, a puffy collar
  const coatCol = (p) => (p[2] > 0 && Math.abs(p[0]) < 0.0045 && p[1] < 0.78 ? coatDark : p[2] > 0 && Math.abs(p[0]) < 0.0085 && p[1] < 0.78 ? coat.map((c) => c * 0.8) : coat);
  await add1(coatShape, coatCol, [-0.25, 0.38, -0.2], [0.25, 0.86, 0.2], H, E1, M.cloth, ['Hips', 'Spine', 'Chest'], 0.05);
  await add1(collar, () => coat, [-0.14, 0.74, -0.14], [0.14, 0.84, 0.14], 0.004, E0, M.cloth, ['Chest', 'Neck'], 0.03);
  for (const [s, sx] of [['L', 1], ['R', -1]]) {
    const x = sx * 0.168;
    await add1(sleeve(sx), () => coat, [x - 0.08, 0.45, -0.08], [x + 0.08, 0.85, 0.08], H, E1, M.cloth, [['Chest', 'Shoulder' + s], 'UpperArm' + s, 'LowerArm' + s], 0.03);
    const mt = mitten(sx);
    await add1(parts([[mt.cuff, mittenC.map((c) => c * 0.85)], [mt.hand, mittenC]], 0.006).f, parts([[mt.cuff, mittenC.map((c) => c * 0.85)], [mt.hand, mittenC]], 0.006).col,
      [x - 0.07, 0.39, -0.06], [x + 0.07, 0.53, 0.08], 0.0045, 0.0012, M.knit, ['LowerArm' + s, 'Hand' + s], 0.02);
    const b = boot(sx), bp = parts([[b.body, (p) => (p[1] < 0.017 ? lin(0x262220) : bootC)], [b.fur, lin(0xf0e6d2)]], 0.004);
    await add1(bp.f, bp.col, [sx * 0.075 - 0.09, -0.01, -0.1], [sx * 0.075 + 0.09, 0.2, 0.15], 0.005, 0.0014, M.rubber, ['LowerLeg' + s, 'Foot' + s], 0.025);
  }
  await add1(pantsShape, () => pants, [-0.2, 0.06, -0.14], [0.2, 0.53, 0.14], H, E1, M.cloth, ['Hips', 'UpperLegL', 'UpperLegR', 'LowerLegL', 'LowerLegR'], 0.03);
  // the head: skin, hair, hat, scarf
  const sc = skinColOf(k);
  await add1(skinHead, sc, [-0.17, 0.76, -0.16], [0.17, 1.14, 0.16], HF, 0.0006, M.skin, 'byHeight', 0);
  const hair = hairOf(k);
  await add1(hair.f, hair.col, [-0.22, 0.74, -0.24], [0.22, 1.13, 0.16], 0.0045, 0.0013, M.hair, ['Head'], 0.03);
  const hat = hatOf(k);
  await add1(hat.f, hat.col, [-0.2, 0.79, -0.18], [0.2, 1.25, 0.18], 0.0045, 0.0013, M.knit, ['Head'], 0.03);
  const scarf = scarfOf(k);
  await add1(scarf.neck.f, scarf.neck.col, [-0.13, 0.75, -0.12], [0.13, 0.88, 0.14], 0.005, 0.0016, M.knit, ['Chest', 'Neck'], 0.035);
  await add1(scarf.tails.f, scarf.tails.col, [-0.02, 0.5, 0.06], [0.16, 0.83, 0.2], 0.004, 0.0012, M.knit, ['Hips', 'Spine', 'Chest'], 0.05);

  // the face's features (skinned to the head, with the morph targets)
  const F = faceGrids(k);
  const bake = process.env.KIDS_EXPR ? process.env.KIDS_EXPR.split(',') : [];
  const facePrims = [];
  for (const [g, m] of [[F.lids, M.skin], [F.eyes, M.eye], [F.marks, M.marks]]) {
    const base = g.shapes[0].pos.slice();
    for (const e of bake) { const s = g.shapes[1 + EXPRS.indexOf(e)]; for (let i = 0; i < base.length; i++) base[i] += s.pos[i] - g.shapes[0].pos[i]; }
    const n = base.length / 3;
    facePrims.push([{ pos: base, nrm: g.shapes[0].nrm, col: toRGBA(g.col), idx: g.idx, joints: Array.from({ length: n * 4 }, (_, i) => (i % 4 ? 0 : BI.Head)), weights: Array.from({ length: n * 4 }, (_, i) => (i % 4 ? 0 : 1)),
      targets: EXPRS.map((e, t) => ({ pos: g.shapes[1 + t].pos.map((v, i) => v - g.shapes[0].pos[i]), nrm: new Array(base.length).fill(0) })) }, m]);
  }
  // the body: one mesh, a primitive per material
  const byMat = new Map();
  for (const [m, material, bones, B] of body) {
    const w = bones === 'byHeight' ? weighByHeight(m.pos) : weigh(m.pos, bones, B);
    const g = byMat.get(material) ?? { pos: [], nrm: [], col: [], idx: [], joints: [], weights: [] };
    const base = g.pos.length / 3;
    g.pos.push(...m.pos); g.nrm.push(...m.nrm); g.col.push(...toRGBA(m.col)); g.idx.push(...m.idx.map((i) => i + base)); g.joints.push(...w.joints); g.weights.push(...w.weights);
    byMat.set(material, g);
  }
  const bodyPrims = [...byMat].map(([m, g]) => [g, m]);
  const jointNodes = BONES.map((n) => glb.node({ name: n, translation: PARENT[n] ? sub(J[n], J[PARENT[n]]) : J[n] }));
  BONES.forEach((n, i) => { if (PARENT[n]) (glb.nodes[jointNodes[BI[PARENT[n]]]].children ||= []).push(jointNodes[i]); });
  const ibm = new Float32Array(BONES.length * 16);
  BONES.forEach((n, i) => ibm.set([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -J[n][0], -J[n][1], -J[n][2], 1], i * 16));
  glb.skins.push({ name: 'Armature', inverseBindMatrices: glb.acc(ibm, 'MAT4', 5126, 0), joints: jointNodes, skeleton: jointNodes[0] });
  const bodyNode = glb.node({ name: 'Body', mesh: glb.mesh(k.name + '_body', bodyPrims), skin: 0 });
  const faceNode = glb.node({ name: 'Face', mesh: glb.mesh(k.name + '_face', facePrims, null, EXPRS), skin: 0 });
  glb.sceneNodes.push(bodyNode, faceNode, jointNodes[0]);
  glb.write(join(OUT, k.name + '.glb'));
  const tb = bodyPrims.reduce((s, [g]) => s + g.idx.length / 3, 0), tf = facePrims.reduce((s, [g]) => s + g.idx.length / 3, 0);
  console.log(`${k.name}: body ${tb} + face ${tf} = ${tb + tf} triangles, targets ${EXPRS.join(',')} (${((Date.now() - t0) / 1000).toFixed(1)} s)`);
}

const only = process.argv.slice(2);
for (const k of KIDS) if (!only.length || only.includes(k.name)) await build(k);
