#!/usr/bin/env node
// The elf: the game's pin, sculpted here from signed distance functions (sdf.mjs) and meshed with smooth normals, written
// as assets/models/elf.glb. Nothing is downloaded.
//
//   node games/elfbowl/tools/elf/make-elf.mjs [--out <file>]
//
// Modelled in the alley's px (bowl.h: a pin is BW_PIN_H = 120 px tall, 19 px round its belly), standing on y = 0, facing
// +z. Its outline follows the physics hulls (src/sim.c builds the hulls from ELF_PROFILE in src/bowl.h): boots and
// striped stockings at the pin's base, a felt tunic flaring to a pointed hem at the pin's belly, a belt, a pointed
// collar, a round head with pointed ears, a rosy nose and chubby cheeks, curls under a felt hat whose floppy tip ends
// in a jingle bell. The glb is in render units (px / 90) about the pin's centre (60 px up), as the physics body is.
//
// Named nodes the game drives (src/elves.c):
//   Tunic Belt Buckle Button Collar Skin Hair Brim Hat Star                the body (Star: the star elf's hat badge)
//   HairTop                                                                  curls shown when the hat has flown off
//   LegL / LegR (pivots at the hips) > StockingL BootL ...                  the legs kick when an elf is tossed
//   HatTip (pivot) > HatTipMesh Bell                                         the hat's tip swings on a spring
//   ArmL / ArmR (pivots at the shoulders) > SleeveL CuffL MittenL ...        the arms wave and flail
//   Brows (pivot at the head's centre) > BrowsMesh                           raised when surprised
//   EyesOpen EyesShine EyesWide EyesWideShine EyesHappy EyesShut EyesDizzy   one set shown at a time
//   MouthSmile MouthOpen MouthO                                              one shown at a time
// Every mesh carries vertex colours (the stockings' stripes, the cheeks' blush, the mouth's tongue); the game gives
// each part its material (felt, fur, leather, skin, gold) and each elf its colours.
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  add, sub, mul, dot, norm, cross, len, clamp, smooth, sphere, ellipsoid, capsule, roundCone, torusY, roundBox, chain,
  smin, smax, union, turnedX, noise3, gradient, trace, mesh, rebase, simplify,
} from './sdf.mjs';
import { Glb } from './glb.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = process.argv.includes('--out') ? process.argv[process.argv.indexOf('--out') + 1] : join(HERE, '../../assets/models/elf.glb');
const S = 1 / 90, ORIGIN = [0, 60, 0]; // px to render units, about the pin's centre
const H_BODY = 0.5, H_FACE = 0.2;
const fuzz = noise3(7);
const TAU = Math.PI * 2;
const tri = (x) => Math.abs((((x % 1) + 1) % 1) * 2 - 1); // 1 at whole numbers, 0 half way

// ── the body ──────────────────────────────────────────────────────────
// boots with curled toes, side by side on the pin's base
function boot(sx) {
  const shaft = roundCone([sx * 4.6, 3.5, -0.6], [sx * 4.4, 11.4, 0], 3.9, 3.8);
  const foot = roundCone([sx * 4.8, 3.2, -2.2], [sx * 5.3, 3.0, 7.4], 3.6, 2.9);
  const curl = chain([[sx * 5.3, 3.0, 7.4], [sx * 5.6, 4.8, 10.8], [sx * 5.6, 8.0, 12.0], [sx * 5.4, 9.6, 10.4]], [2.9, 2.1, 1.4, 1.0]);
  const cuff = torusY([sx * 4.4, 11.6, 0], 3.9, 1.35);
  return (p) => smax(smin(smin(smin(shaft(p), foot(p), 1.6), curl(p), 0.9), cuff(p), 0.4), -p[1], 0.3);
}
const bootL = boot(-1), bootR = boot(1);
const leg = (sx) => capsule([sx * 4.2, 9, 0], [sx * 3.7, 28, 0], 3.3);
const HIP = (sx) => [sx * 3.8, 27, 0]; // each leg turns about its hip, up inside the tunic
const legCol = (p) => (Math.floor((p[1] + 0.5) / 2.8) % 2 ? [1, 1, 1] : [0.86, 0.06, 0.1]);

// the tunic: an A-line of felt, flaring to eight points at the pin's belly, hollow underneath where the legs go in
const tunicOuter = roundCone([0, 21, 0], [0, 57, 0], 17.8, 10.4);
const hemY = (p) => 19.6 + 5.6 * tri((Math.atan2(p[0], p[2]) / TAU) * 8 + 0.5);
const tunic = (p) => {
  const o = tunicOuter(p);
  const hollow = Math.max(o + 1.5, p[1] - 29);
  return smax(smax(o, hemY(p) - p[1], 0.7), -hollow, 0.5);
};
const tunicR = (y) => 17.8 + (10.4 - 17.8) * clamp((y - 21) / 36);
const belt = (p) => smax(tunicOuter(p) - 0.9, Math.abs(p[1] - 36) - 2.4, 0.5);
const buckleZ = tunicR(36) + 1.3;
const buckle = (p) => smax(roundBox([0, 36, buckleZ], [3.6, 3.1, 0.75], 0.5)(p), -roundBox([0, 36, buckleZ], [2.1, 1.6, 2], 0.3)(p), 0.2);
const button = sphere([0, 46.5, tunicR(46.5) + 0.2], 1.7);
// the pointed collar round the neck: six points falling over the shoulders
const collarOuter = roundCone([0, 55.0, 0], [0, 62.5, 0], 12.6, 8.0);
const collar = (p) => smax(smax(collarOuter(p), 50.5 + 4.6 * tri((Math.atan2(p[0], p[2]) / TAU) * 6 + 0.5) - p[1], 0.6), p[1] - 64.0, 0.6);

// ── the head ──────────────────────────────────────────────────────────
const HC = [0, 79, 0.5];
const ear = (sx) => {
  const base = [sx * 11.8, 80, -0.6], tip = [sx * 23.0, 91.5, -5.0];
  const blade = chain([base, [sx * 17.4, 85.0, -2.5], tip], [4.0, 2.6, 0.55]);
  const n = norm([sx * -0.42, 0.05, 0.9]); // the ear's face: forward and out
  const slab = (p) => Math.abs(dot(sub(p, base), n)) - 1.7;
  const hollow = chain([add(base, mul(n, 1.6)), add([sx * 17.0, 85.0, -2.5], mul(n, 1.5)), add(tip, mul(n, 1.4))], [2.3, 1.5, 0.2]);
  return (p) => smax(smax(blade(p), slab(p), 0.8), -hollow(p), 0.5);
};
const earL = ear(-1), earR = ear(1);
const headCore = union([
  ellipsoid(HC, [14.3, 13.6, 13.3]),
  ellipsoid([0, 73.4, 3.2], [11.4, 8.2, 10.4]),
  sphere([-6.7, 74.6, 8.0], 5.4),
  sphere([6.7, 74.6, 8.0], 5.4),
], 2.6);
const nose = union([sphere([0, 76.9, 14.2], 3.0), ellipsoid([0, 78.4, 13.0], [2.0, 2.8, 2.0])], 1.0);
const skin = (p) => smin(smin(smin(headCore(p), nose(p), 1.1), Math.min(earL(p), earR(p)), 1.2), capsule([0, 57, 0], [0, 70, -0.5], 5.6)(p), 2.0);
const blush = (p) => {
  const c = Math.max(
    Math.exp(-((p[0] + 7.4) ** 2 + (p[1] - 74.2) ** 2 + (p[2] - 10.5) ** 2) / 9),
    Math.exp(-((p[0] - 7.4) ** 2 + (p[1] - 74.2) ** 2 + (p[2] - 10.5) ** 2) / 9),
    Math.exp(-((p[0]) ** 2 + (p[1] - 77.3) ** 2 + (p[2] - 15.5) ** 2) / 6) * 0.9,
    smooth(17, 22, Math.abs(p[0])) * 0.55,
  );
  return [1, 1 - 0.36 * c, 1 - 0.34 * c];
};

// curls peeking out under the hat's brim, all round but the face
const hair = (() => {
  const balls = [];
  for (let k = 0; k <= 18; k++) {
    const th = (62 + (236 * k) / 18) * (Math.PI / 180);
    const back = Math.max(0, -Math.cos(th));
    const y = 86.4 - 2.6 * back + (k % 2) * 0.9;
    balls.push(sphere([Math.sin(th) * 12.9, y, Math.cos(th) * 12.5 - 0.6], 2.5 - (k % 2) * 0.35));
    if (back > 0.5) balls.push(sphere([Math.sin(th) * 12.2, y - 3.2, Math.cos(th) * 11.8 - 0.6], 2.2));
  }
  for (const sx of [-1, 1]) balls.push(ellipsoid([sx * 12.0, 84.6, 4.2], [1.6, 2.9, 1.8]));
  const f = union(balls, 1.3);
  return (p) => f(p) - 0.5 * fuzz(p[0] * 0.9, p[1] * 0.9, p[2] * 0.9);
})();

// the curls on top of the head, under the hat: shown only when a tossed elf's hat has flown off
const hairTop = (() => {
  const balls = [];
  for (let ring = 0; ring < 4; ring++) {
    const el = (28 + ring * 17) * (Math.PI / 180), n = [11, 9, 6, 1][ring];
    for (let k = 0; k < n; k++) {
      const az = (k / n) * TAU + ring * 0.4;
      balls.push(sphere([HC[0] + Math.cos(el) * Math.sin(az) * 13.6, HC[1] + 2 + Math.sin(el) * 13.0, HC[2] - 0.8 + Math.cos(el) * Math.cos(az) * 13.2], 3.1 - ring * 0.25));
    }
  }
  balls.push(chain([[0, 94.5, 0.5], [1.2, 98.5, 2.0], [3.6, 99.6, 3.6]], [2.4, 1.6, 0.8])); // a curl standing up
  const f = union(balls, 1.4);
  return (p) => smax(f(p) - 0.5 * fuzz(p[0] * 0.9, p[1] * 0.9, p[2] * 0.9), 82.5 - p[1], 0.8);
})();

// the hat: a fur brim, a felt cone and a floppy tip with a jingle bell
const BRIM_C = [0, 89.2, -0.8];
const brim = (p) => {
  const q = turnedX((pp) => torusY([0, 0, 0], 13.4, 2.9)(pp), -0.1)(sub(p, BRIM_C));
  return q - 0.5 * fuzz(p[0] * 1.5, p[1] * 1.5, p[2] * 1.5);
};
const HAT = [[0, 89.6, -0.9], [0, 96.0, -1.5], [0, 102.0, -2.3], [0.3, 106.8, -3.2]];
const HAT_R = [13.0, 11.2, 8.4, 6.0];
const hat = chain(HAT, HAT_R);
const TIP0 = [0.3, 106.4, -3.2];
const TIP = [TIP0, [1.5, 110.6, -4.4], [3.0, 114.0, -6.0], [4.6, 116.0, -7.4], [5.8, 115.6, -8.2]];
const TIP_R = [6.1, 4.4, 3.0, 2.0, 1.4];
const hatTip = chain(TIP, TIP_R);
const BELL_C = [6.9, 112.6, -8.6];
const bell = (p) => {
  const body = sphere(BELL_C, 2.9)(p);
  const slit = roundBox(add(BELL_C, [0, -1.6, 0]), [3.4, 0.35, 0.9], 0.2)(p);
  const loop = capsule(add(BELL_C, [-0.3, 2.6, 0.3]), add(BELL_C, [-0.9, 3.7, 0.4]), 0.55)(p);
  return Math.min(smax(body, -slit, 0.2), loop);
};
// the star elf's badge on the hat's front: a rounded five-pointed star
const star = (() => {
  const c = [0, 96.6, 11.5], n = norm([0, 0.28, 1]), u = [1, 0, 0], v = norm(cross(n, u));
  return (p) => {
    const d = sub(p, c), x = dot(d, u), y = dot(d, v), z = dot(d, n);
    // iq's 5-pointed star in 2D
    const r = 4.3, rf = 0.5, k1 = [0.809016994375, -0.587785252292], k2 = [-k1[0], k1[1]];
    let px = Math.abs(x), py = y;
    let t = 2 * Math.max(k1[0] * px + k1[1] * py, 0); px -= t * k1[0]; py -= t * k1[1];
    t = 2 * Math.max(k2[0] * px + k2[1] * py, 0); px -= t * k2[0]; py -= t * k2[1];
    px = Math.abs(px); py -= r;
    const ba = [rf * -k1[1] - 0, rf * k1[0] - 1], hh = clamp((px * ba[0] + py * ba[1]) / (ba[0] * ba[0] + ba[1] * ba[1]), 0, r);
    const ex = px - ba[0] * hh, ey = py - ba[1] * hh;
    const d2 = Math.hypot(ex, ey) * Math.sign(py * ba[0] - px * ba[1]);
    return smax(d2 - 0.3, Math.abs(z) - 0.8, 0.5);
  };
})();

// ── the arms (in each shoulder pivot's frame) ─────────────────────────
const SHOULDER = (sx) => [sx * 11.0, 56.0, 0.6];
function arm(sx) {
  const W = [sx * 4.0, -15.6, 1.6], dir = norm(W);
  const sleeve = roundCone([0, 0, 0], W, 4.1, 3.2);
  const cuff = (p) => smax(capsule(W, add(W, mul(dir, 1.2)), 3.9)(p), -capsule(sub(W, mul(dir, 1)), add(W, mul(dir, 3)), 2.4)(p), 0.3) - 0.35 * fuzz(p[0] * 1.6, p[1] * 1.6, p[2] * 1.6);
  const M = add(W, mul(dir, 4.0));
  const mitten = union([ellipsoid(M, [3.1, 4.1, 2.9]), ellipsoid(add(M, [sx * -1.6, 1.2, 2.0]), [1.3, 2.1, 1.3])], 0.9);
  return { sleeve, cuff, mitten };
}

// ── the face's features, laid on the head's surface ───────────────────
const R_FACE = 13.6;
/** the point on the skin at (yaw, pitch) degrees seen from the head's centre, `out` px off it, and its frame */
function facePt(yaw, pitch, out = 0) {
  const a = (yaw * Math.PI) / 180, b = (pitch * Math.PI) / 180;
  const dir = [Math.sin(a) * Math.cos(b), Math.sin(b), Math.cos(a) * Math.cos(b)];
  const s = trace(skin, add(HC, mul(dir, 40)), mul(dir, -1));
  const n = gradient(skin, s);
  return add(s, mul(n, out));
}
function frameAt(yaw, pitch) {
  const p = facePt(yaw, pitch, 0), n = gradient(skin, p);
  const u = norm(cross([0, 1, 0], n)), v = norm(cross(n, u));
  return { p, n, u, v };
}
/** a stroke: 2D points (u, v in px about the feature's centre at yaw, pitch) laid on the skin, `out` above it */
function stroke(yaw, pitch, pts, r, out) {
  return chain(pts.map(([u, v]) => facePt(yaw + ((u / R_FACE) * 180) / Math.PI, pitch + ((v / R_FACE) * 180) / Math.PI, out)), r);
}
/** an ellipsoid sitting in the skin's frame at (yaw, pitch): radii along u, v, n; centred `out` above the skin */
function onFace(yaw, pitch, du, dv, rad, out) {
  const f = frameAt(yaw + ((du / R_FACE) * 180) / Math.PI, pitch + ((dv / R_FACE) * 180) / Math.PI);
  const c = add(f.p, mul(f.n, out));
  return (p) => {
    const d = sub(p, c);
    return ellipsoid([0, 0, 0], rad)([dot(d, f.u), dot(d, f.v), dot(d, f.n)]);
  };
}
const EYE_YAW = 22, EYE_PITCH = 5;
const eyePair = (f) => (p) => Math.min(f(-1)(p), f(1)(p));
const memo = (g) => { const m = new Map(); return (s) => { if (!m.has(s)) m.set(s, g(s)); return m.get(s); }; };
const eyesOpen = eyePair(memo((s) => onFace(s * EYE_YAW, EYE_PITCH, 0, 0, [2.2, 3.1, 1.5], -0.35)));
const eyesShine = eyePair(memo((s) => (p) => Math.min(onFace(s * EYE_YAW, EYE_PITCH, -0.75, 1.15, [0.72, 0.8, 0.5], 0.95)(p), onFace(s * EYE_YAW, EYE_PITCH, 0.7, -1.1, [0.38, 0.38, 0.3], 0.95)(p))));
const eyesWide = eyePair(memo((s) => onFace(s * EYE_YAW, EYE_PITCH + 1, 0, 0, [2.8, 3.9, 1.7], -0.3)));
const eyesWideShine = eyePair(memo((s) => (p) => Math.min(onFace(s * EYE_YAW, EYE_PITCH + 1, -0.95, 1.5, [0.95, 1.05, 0.6], 1.15)(p), onFace(s * EYE_YAW, EYE_PITCH + 1, 0.9, -1.4, [0.48, 0.48, 0.35], 1.15)(p))));
const arcPts = (w, h, n = 9, up = true) => Array.from({ length: n }, (_, i) => { const t = i / (n - 1); return [(t - 0.5) * w, (up ? 1 : -1) * h * (1 - (2 * t - 1) ** 2) - (up ? h * 0.4 : -h * 0.4)]; });
const eyesHappy = eyePair(memo((s) => stroke(s * EYE_YAW, EYE_PITCH, arcPts(5.0, 2.0), 0.72, 0.15)));
const eyesShut = eyePair(memo((s) => stroke(s * EYE_YAW, EYE_PITCH, [[s * 2.1, 1.6], [s * -1.6, 0], [s * 2.1, -1.6]], 0.7, 0.15)));
const spiral = (s) => Array.from({ length: 22 }, (_, i) => { const t = i / 21, a = t * TAU * 1.75 * s, r = 0.35 + 2.35 * t; return [Math.cos(a) * r, Math.sin(a) * r]; });
const eyesDizzy = eyePair(memo((s) => stroke(s * EYE_YAW, EYE_PITCH, spiral(s), 0.5, 0.15)));
const brows = eyePair(memo((s) => stroke(s * EYE_YAW, EYE_PITCH + 17, arcPts(5.2, 1.0, 7).map(([u, v], i) => [u, v - (s * u > 0 ? 0.35 * Math.abs(u) / 2.6 : 0)]), [0.55, 0.7, 0.78, 0.8, 0.76, 0.64, 0.45], 0.25)));
const MOUTH_PITCH = -27;
const mouthSmile = (() => {
  const line = stroke(0, MOUTH_PITCH, arcPts(7.4, 2.0, 11, false), 0.78, 0.15);
  const dimples = (p) => Math.min(onFace(-3.9 * 180 / Math.PI / R_FACE, MOUTH_PITCH + 0.8 * 180 / Math.PI / R_FACE, 0, 0, [0.6, 0.6, 0.5], 0.1)(p),
    onFace(3.9 * 180 / Math.PI / R_FACE, MOUTH_PITCH + 0.8 * 180 / Math.PI / R_FACE, 0, 0, [0.6, 0.6, 0.5], 0.1)(p));
  return (p) => Math.min(line(p), dimples(p));
})();
const mouthFrame = frameAt(0, MOUTH_PITCH - 3);
const mouthLocal = (p) => { const d = sub(p, mouthFrame.p); return [dot(d, mouthFrame.u), dot(d, mouthFrame.v), dot(d, mouthFrame.n)]; };
const mouthOpen = (p) => {
  const [u, v, w] = mouthLocal(p);
  const cav = smax(ellipsoid([0, 0.2, 0.05], [4.0, 3.5, 0.95])([u, v, w]), v - 1.5, 0.5);
  return cav;
};
const mouthOpenCol = (p) => {
  const [u, v] = mouthLocal(p);
  if (v > 0.75 && Math.abs(u) < 3.2) return [1, 1, 1];                          // the top teeth
  if ((u / 2.4) ** 2 + ((v + 1.7) / 1.4) ** 2 < 1) return [0.95, 0.42, 0.5];    // the tongue
  return [0.42, 0.06, 0.09];                                                     // inside
};
const mouthO = (p) => onFace(0, MOUTH_PITCH - 2, 0, 0, [1.8, 2.3, 0.75], 0.05)(p);

// ── write it ──────────────────────────────────────────────────────────
const glb = new Glb();
const MAT = {
  felt: glb.material('felt', [0.1, 0.55, 0.2], 0.9),
  fur: glb.material('fur', [0.96, 0.95, 0.93], 1),
  leather: glb.material('leather', [0.25, 0.12, 0.06], 0.35),
  tights: glb.material('tights', [1, 1, 1], 0.85),
  skin: glb.material('skin', [0.98, 0.78, 0.66], 0.55),
  hair: glb.material('hair', [0.55, 0.25, 0.1], 0.7),
  gold: glb.material('gold', [1.0, 0.78, 0.3], 0.3, 1),
  eye: glb.material('eye', [0.03, 0.025, 0.03], 0.15),
  shine: glb.material('shine', [1, 1, 1], 0.3),
  mouth: glb.material('mouth', [1, 1, 1], 0.5),
};
const root = glb.node({ name: 'Elf' });
const T = (p) => p.map((x, i) => (x - ORIGIN[i]) * S); // a model point to the glb's frame (root)
let tris = 0;
async function part(name, f, lo, hi, h, mat, parent = root, pivot = ORIGIN, color = null) {
  const m = rebase(await simplify(mesh(f, lo, hi, h, color), h < 0.3 ? 0.012 : 0.03), pivot, S);
  tris += m.idx.length / 3;
  if (process.env.ELF_VERBOSE) console.log(name, m.idx.length / 3);
  return glb.node({ name, mesh: glb.mesh(name, m, mat) }, parent);
}
const t0 = Date.now();
for (const [sx, k] of [[-1, 'L'], [1, 'R']]) {
  const hip = HIP(sx);
  const n = glb.node({ name: 'Leg' + k, translation: T(hip) }, root);
  const lo = sx < 0 ? [-11, -1, -6] : [0, -1, -6], hi = sx < 0 ? [0, 15, 15] : [11, 15, 15];
  await part('Boot' + k, sx < 0 ? bootL : bootR, lo, hi, H_BODY, MAT.leather, n, hip);
  await part('Stocking' + k, leg(sx), sx < 0 ? [-9, 4, -5] : [0, 4, -5], sx < 0 ? [0, 33, 5] : [9, 33, 5], H_BODY, MAT.tights, n, hip, legCol);
}
await part('Tunic', tunic, [-20, 17, -20], [20, 60, 20], H_BODY, MAT.felt);
await part('Belt', belt, [-18, 32, -18], [18, 40, 18], H_BODY * 0.7, MAT.leather);
await part('Buckle', buckle, [-5, 31, buckleZ - 3], [5, 41, buckleZ + 3], 0.2, MAT.gold);
await part('Button', button, [-3, 43, 10], [3, 50, 17], 0.2, MAT.gold);
await part('Collar', collar, [-15, 48, -15], [15, 64, 15], H_BODY * 0.8, MAT.felt);
await part('Skin', skin, [-25, 54, -16], [25, 96, 20], 0.4, MAT.skin, root, ORIGIN, (p) => blush(p));
await part('Hair', hair, [-18, 79, -18], [18, 95, 16], 0.4, MAT.hair);
await part('HairTop', hairTop, [-18, 80, -18], [18, 102, 17], 0.4, MAT.hair);
await part('Brim', brim, [-19, 83, -20], [19, 96, 17], 0.4, MAT.fur);
await part('Hat', hat, [-15, 86, -16], [15, 110, 14], H_BODY, MAT.felt);
await part('Star', star, [-6, 90, 8], [6, 103, 15], 0.2, MAT.gold);
const tip = glb.node({ name: 'HatTip', translation: T(TIP0) }, root);
await part('HatTipMesh', hatTip, [-7, 99, -14], [12, 122, 4], 0.4, MAT.felt, tip, TIP0);
await part('Bell', bell, [2, 107, -13], [12, 118, -4], 0.2, MAT.gold, tip, TIP0);
for (const [sx, k] of [[-1, 'L'], [1, 'R']]) {
  const sh = SHOULDER(sx), a = arm(sx);
  const n = glb.node({ name: `Arm${k}`, translation: T(sh) }, root);
  const lo = [-9, -27, -6], hi = [9, 6, 9];
  await part(`Sleeve${k}`, a.sleeve, lo, hi, 0.45, MAT.felt, n, [0, 0, 0]);
  await part(`Cuff${k}`, a.cuff, lo, hi, 0.35, MAT.fur, n, [0, 0, 0]);
  await part(`Mitten${k}`, a.mitten, lo, hi, 0.4, MAT.felt, n, [0, 0, 0]);
}
const browsNode = glb.node({ name: 'Brows', translation: T(HC) }, root);
const FL = [-14, 66, 4], FH = [14, 92, 19]; // the face's box
await part('BrowsMesh', brows, FL, FH, H_FACE, MAT.hair, browsNode, HC);
await part('EyesOpen', eyesOpen, FL, FH, H_FACE, MAT.eye);
await part('EyesShine', eyesShine, FL, FH, 0.15, MAT.shine);
await part('EyesWide', eyesWide, FL, FH, H_FACE, MAT.eye);
await part('EyesWideShine', eyesWideShine, FL, FH, 0.15, MAT.shine);
await part('EyesHappy', eyesHappy, FL, FH, H_FACE, MAT.eye);
await part('EyesShut', eyesShut, FL, FH, H_FACE, MAT.eye);
await part('EyesDizzy', eyesDizzy, FL, FH, 0.16, MAT.eye);
await part('MouthSmile', mouthSmile, FL, FH, H_FACE, MAT.mouth, root, ORIGIN, () => [0.42, 0.08, 0.1]);
await part('MouthOpen', mouthOpen, FL, FH, H_FACE, MAT.mouth, root, ORIGIN, mouthOpenCol);
await part('MouthO', mouthO, FL, FH, H_FACE, MAT.mouth, root, ORIGIN, () => [0.42, 0.06, 0.09]);
glb.write(OUT);
console.log(`elf: ${OUT} (${tris} triangles, ${((Date.now() - t0) / 1000).toFixed(1)} s)`);
