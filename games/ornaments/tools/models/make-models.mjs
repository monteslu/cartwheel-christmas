#!/usr/bin/env node
// Twinkle Tree's models, sculpted from signed distance functions (sdf.mjs, from the elfbowl game) and meshed with
// smooth normals and vertex colours:
//
//   assets/models/tree.glb       the big tree: three tiers of drooping boughs round a trunk, a tip, a red stand with a
//                                gold band (Boughs, Trunk, Stand, StandBand, Tip), and its gold star (Star)
//   assets/models/ornaments.glb  the six ornaments, each a body and its gold cap and loop (Body1..Body6, Cap1..Cap6):
//                                1 red ball, 2 gold bell, 3 blue drop, 4 green pine cone, 5 purple star, 6 snowflake
//   src/tree_layout.h            where everything hangs, measured on the sculpted boughs: each hook's ornament centre
//                                and the point on the bough its thread hangs from, the bulbs of the light string (each
//                                with the stage that lights it), the star, and each ornament's hanging point
//
// The tree is modelled in cm round its trunk, standing on y = 0, its front toward +z; written in metres.
//   node games/ornaments/tools/models/make-models.mjs [tree] [ornaments]
import { writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { gradient } from './sdf.mjs';
import { sphere, ellipsoid, roundCone, roundBox, torusY, capsule, smin, smax, noise3, mesh, rebase, simplify, clamp, smooth } from './sdf.mjs';
import { Glb } from './glb.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = join(HERE, '../..');
const OUT = join(ROOT, 'assets/models');
const S = 0.01, TAU = Math.PI * 2;
const only = process.argv.slice(2);
const want = (n) => !only.length || only.includes(n);
const n3 = noise3(23), n3b = noise3(5);

// ── the grid the rules play on (src/rules.h): 7 columns, 7 branches, branch 0 at the top ──
const COLS = 7, ROWS = 7, DX = 26, DY = 31, Y6 = 92;
const ROW_LO = [2, 2, 1, 1, 0, 0, 0];
const valid = (r, c) => c >= ROW_LO[r] && c <= COLS - 1 - ROW_LO[r];
const colX = (c) => (c - 3) * DX;
const rowY = (r) => Y6 + (ROWS - 1 - r) * DY;
const HANG = 19; // a hook's thread starts this far over the ornament's middle: at its branch's rim

// ── the tree ──────────────────────────────────────────────────────────
// a tier of boughs for every branch of the grid, and a wide one under them all: each tier a skirt that rises from its
// rim (where its row of ornaments hangs, and its string of lights) and narrows as it climbs in under the tier above,
// its rim drooping into rounded branch tips. Seen from the front the tree steps in at every branch, a storybook fir.
const RIM_UP = HANG;
const TIERS = [{ rim: 62, R: 124, row: 7, lobes: 17 }];
for (let r = ROWS - 1; r >= 0; r--) {
  const half = (3 - ROW_LO[r]) * DX;
  const R = half + 32 + (r === 6 ? 6 : r === 5 ? 3 : r === 3 ? 5 : r === 1 ? 3 : 0);
  TIERS.push({ rim: rowY(r) + RIM_UP, R, row: r, lobes: 9 + (3 - ROW_LO[r]) * 2 });
}
const tier = ({ rim, R, lobes }, i) => (p) => {
  const r = Math.hypot(p[0], p[2]), a = Math.atan2(p[2], p[0]);
  const H = 44 + R * 0.12;
  const t = clamp((p[1] - rim) / H, 0, 1);
  const tips = 0.5 + 0.5 * Math.cos(a * lobes + i * 1.7 + 0.5 * Math.sin(a * 3 + i));
  const rad = R * (1 - 0.52 * Math.pow(t, 0.85)) * (0.9 + 0.1 * tips);
  const droop = (1 - tips) * 8;
  const side = (r - rad) * 0.85;
  const under = rim + droop - p[1] + (r / R) * 8 - 16 * (1 - r / R); // the underside rises toward the trunk
  const cap = p[1] - (rim + H) - (r / R) * 6;
  return smax(smax(side, under, 4), cap, 8);
};
const tipCone = roundCone([0, rowY(0) + RIM_UP + 18, 0], [0, 354, 0], 26, 2.5);
const boughs = (() => {
  const fs = TIERS.map(tier);
  return (p) => {
    let d = fs[0](p);
    for (let i = 1; i < fs.length; i++) d = smin(d, fs[i](p), 3);
    d = smin(d, tipCone(p), 6);
    // needle clumps: a gentle noise and fine streaks along each bough (outward and down)
    const r = Math.hypot(p[0], p[2]), a = Math.atan2(p[2], p[0]);
    const streak = Math.sin(a * 90 + r * 0.35 + n3b(p[0] * 0.06, p[1] * 0.06, p[2] * 0.06) * 6);
    return d - 3.2 * (n3(p[0] * 0.09, p[1] * 0.09, p[2] * 0.09) - 0.5) - 1.6 * (n3(p[0] * 0.32, p[1] * 0.32, p[2] * 0.32) - 0.5) - 0.7 * streak;
  };
})();
// the needles: a fresh green at the tips of each skirt, falling to a deep blue-green underneath and toward the trunk
const needleCol = (p) => {
  const n = n3(p[0] * 0.05, p[1] * 0.05, p[2] * 0.05), f = n3b(p[0] * 0.4, p[1] * 0.4, p[2] * 0.4);
  const r = Math.hypot(p[0], p[2]);
  let tip = 0, under = 0;
  for (const T of TIERS) {
    const dy = p[1] - T.rim;
    if (dy > -14 && dy < 60) {
      tip = Math.max(tip, clamp(1 - (T.R - r) / 30, 0, 1) * clamp(1 - Math.abs(dy - 6) / 40, 0, 1));
      if (dy < 4 && r < T.R + 4) under = Math.max(under, clamp((4 - dy) / 14, 0, 1) * clamp(r / T.R, 0, 1));
    }
  }
  const k = (0.62 + 0.38 * tip) * (1 - 0.5 * under);
  return [(0.5 + 0.22 * n + 0.1 * f) * k + 0.06 * tip, (0.62 + 0.3 * n + 0.12 * f) * k + 0.05 * tip, (0.56 + 0.16 * n + 0.08 * f) * k];
};
const trunk = roundCone([0, 10, 0], [0, 230, 0], 13, 6);
const stand = (p) => smax(roundBox([0, 22, 0], [46, 22, 46], 8)(p), -roundBox([0, 46, 0], [38, 6, 38], 4)(p), 3);
const standBand = (p) => smax(roundBox([0, 24, 0], [47.5, 6, 47.5], 3)(p), -roundBox([0, 24, 0], [45, 9, 45], 2)(p), 1);
const starTop = (p) => {
  const c = [0, 368, 4];
  const x = p[0] - c[0], y = p[1] - c[1], z = p[2] - c[2];
  const a = Math.atan2(x, y), r = Math.hypot(x, y);
  const k = (((a / TAU) * 5) % 1 + 1) % 1, spike = Math.abs(k - 0.5) * 2;
  const rad = 9 + 15 * Math.pow(spike, 1.6);
  return smax(r - rad, Math.abs(z) - 5.5 * (1 - (r / 24) * 0.7), 2);
};

// the needle tufts (cm): points over every tier's surface, each a fan of thin needles
function needleTufts() {
  const rnd = (() => { let q = 99; return () => { q = (Math.imul(q, 1664525) + 1013904223) >>> 0; return q / 4294967296; }; })();
  const pos = [], nrm = [], col = [], idx = [];
  const needle = (base, dir, len, w, tint) => {
    // a three-sided tapered needle: three base corners round the axis and its tip
    const up = Math.abs(dir[1]) < 0.9 ? [0, 1, 0] : [1, 0, 0];
    let ax = [dir[1] * up[2] - dir[2] * up[1], dir[2] * up[0] - dir[0] * up[2], dir[0] * up[1] - dir[1] * up[0]];
    const al = Math.hypot(...ax); ax = ax.map((v) => v / al);
    const bx = [dir[1] * ax[2] - dir[2] * ax[1], dir[2] * ax[0] - dir[0] * ax[2], dir[0] * ax[1] - dir[1] * ax[0]];
    const v0 = pos.length / 3;
    for (let k = 0; k < 3; k++) {
      const a = (k / 3) * TAU, c = Math.cos(a), sn = Math.sin(a);
      const o = [ax[0] * c + bx[0] * sn, ax[1] * c + bx[1] * sn, ax[2] * c + bx[2] * sn];
      pos.push(base[0] + o[0] * w, base[1] + o[1] * w, base[2] + o[2] * w);
      nrm.push(o[0] * 0.8 + dir[0] * 0.2, o[1] * 0.8 + dir[1] * 0.2 + 0.25, o[2] * 0.8 + dir[2] * 0.2);
      col.push(0.32 * tint, 0.5 * tint, 0.36 * tint);
    }
    pos.push(base[0] + dir[0] * len, base[1] + dir[1] * len, base[2] + dir[2] * len);
    nrm.push(dir[0] * 0.5, dir[1] * 0.5 + 0.6, dir[2] * 0.5);
    col.push(0.5 * tint + 0.04, 0.88 * tint + 0.06, 0.42 * tint);
    for (let k = 0; k < 3; k++) idx.push(v0 + k, v0 + ((k + 1) % 3), v0 + 3);
  };
  for (const T of TIERS) {
    const H = 44 + T.R * 0.12;
    for (let y = T.rim - 4; y < T.rim + H * 0.8; y += 5.5) {
      const n = Math.round((TAU * T.R) / 5.5);
      for (let i = 0; i < n; i++) {
        const a = (i + rnd()) / n * TAU, dx = Math.cos(a), dz = Math.sin(a), yy = y + rnd() * 4;
        let rr = 190;
        while (rr > 0 && boughs([dx * rr, yy, dz * rr]) > 0) rr -= 0.5;
        if (rr <= 6) continue;
        const p = [dx * rr, yy, dz * rr];
        const nn = gradient(boughs, p, 0.5);
        if (nn[1] < -0.6) continue; // under a skirt: unseen
        const tint = 0.55 + 0.45 * rnd() * (0.6 + 0.4 * clamp((rr - T.R * 0.55) / (T.R * 0.45), 0, 1));
        const nk = 5 + Math.floor(rnd() * 3);
        for (let k = 0; k < nk; k++) {
          // out along the surface's normal and the bough's run (outward and a little down), spread in a fan
          let d = [nn[0] * 0.55 + dx * 0.5 + (rnd() - 0.5) * 0.7, nn[1] * 0.35 - 0.3 + (rnd() - 0.5) * 0.5, nn[2] * 0.55 + dz * 0.5 + (rnd() - 0.5) * 0.7];
          const l = Math.hypot(...d); d = d.map((v) => v / l);
          needle([p[0] - nn[0] * 1.2, p[1] - nn[1] * 1.2, p[2] - nn[2] * 1.2], d, 5 + rnd() * 4, 0.32, tint);
        }
      }
    }
  }
  return { pos, nrm, col, idx };
}

// where the boughs' surface is in front of (x, y): marched in from the front
function front(x, y) {
  let z = 200;
  while (z > -50 && boughs([x, y, z]) > 0) z -= 0.25;
  return z;
}

// ── the ornaments (cm, centred on the body, its hanging point at the cap's loop) ──
const RED = [0.62, 0.03, 0.04], GOLD = [0.95, 0.68, 0.18], BLUE = [0.05, 0.22, 0.78], GREEN = [0.06, 0.42, 0.14], PURPLE = [0.42, 0.08, 0.62], SILVER = [0.86, 0.9, 0.98];
const mix = (a, b, k) => [a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k];
const lathe = (prof) => (p) => { // prof(y) -> radius (0 outside); a solid of revolution, its distance estimated
  const r = Math.hypot(p[0], p[2]), R = prof(p[1]);
  return R <= 0 ? Math.max(0.5, r) + Math.abs(p[1]) * 0.1 : (r - R) * 0.8;
};
const ORN = [];
// 1 red ball: a gold glitter band round its middle, little white snowflake dots above and below
ORN[1] = {
  body: sphere([0, 0, 0], 10.5), top: 10.5, box: 12,
  col: (p) => {
    const lat = Math.asin(clamp(p[1] / 10.5, -1, 1)), lon = Math.atan2(p[2], p[0]);
    if (Math.abs(p[1]) < 1.5) return mix(GOLD, [1, 0.9, 0.6], n3(p[0] * 2, p[1] * 2, p[2] * 2));
    if (Math.abs(Math.abs(p[1]) - 2.6) < 0.45) return GOLD;
    const row = Math.round(lat / 0.45), lo = lon + (row % 2) * 0.3;
    const dl = (lo / (TAU / 10)) - Math.round(lo / (TAU / 10));
    const dd = Math.hypot(dl * 3.2, (lat - row * 0.45) * 5.5);
    if (row !== 0 && Math.abs(row) < 4 && dd < 0.5) return [0.95, 0.94, 0.9];
    return RED;
  },
};
// 2 gold bell: a flared mouth with a lip, a clapper, a red band round the shoulder
{
  const prof = (y) => {
    if (y < -11.5 || y > 9) return 0;
    const t = (y + 11.5) / 20.5; // 0 at the mouth
    const lip = Math.exp(-Math.pow((y + 10.6) / 1.1, 2)) * 1.4;
    return 4.2 + 7.6 * Math.pow(1 - t, 1.6) + lip + (t > 0.85 ? -(t - 0.85) * 18 : 0);
  };
  const shell = lathe(prof);
  const hollow = (p) => -(lathe((y) => (y < -12 || y > 3 ? 0 : prof(y) - 1.6))(p));
  const clapper = sphere([0, -11.8, 0], 2.6);
  ORN[2] = {
    body: (p) => Math.min(smax(shell(p), hollow(p), 0.4), clapper(p)), top: 9.5, box: 14,
    col: (p) => (p[1] > 2.5 && p[1] < 4.6 ? [0.7, 0.03, 0.05] : p[1] < -10 && Math.hypot(p[0], p[2]) < 3.2 ? [0.85, 0.6, 0.2] : GOLD),
  };
}
// 3 blue drop: a teardrop with a long point, silver stripes winding round it
{
  const prof = (y) => {
    if (y < -16 || y > 9.5) return 0;
    if (y > 0) return Math.sqrt(Math.max(0, 1 - (y / 9.5) ** 2)) * 8.8;
    const t = -y / 16;
    return 8.8 * Math.pow(1 - t, 1.25) * (1 - 0.25 * t * t) + 0.4;
  };
  ORN[3] = {
    body: lathe(prof), top: 9.5, box: 18,
    col: (p) => {
      const a = Math.atan2(p[2], p[0]), s = Math.sin(a * 3 + p[1] * 0.42);
      return s > 0.82 ? SILVER : s > 0.7 ? mix(BLUE, SILVER, 0.5) : BLUE;
    },
  };
}
// 4 green pine cone: overlapping scales in a spiral, frosted white at their tips
{
  const core = ellipsoid([0, -1, 0], [7.4, 12, 7.4]);
  const scales = (p) => {
    const a = Math.atan2(p[2], p[0]), y = p[1];
    const u = a / TAU * 13 + y * 0.32, v = a / TAU * 8 - y * 0.42;
    const cell = Math.min(Math.abs(u - Math.round(u)), Math.abs(v - Math.round(v)));
    return cell;
  };
  ORN[4] = {
    body: (p) => {
      const taper = clamp((-p[1] + 2) / 12, 0, 1);
      return core(p) - 1.4 * smooth(0, 0.35, scales(p)) * (1 - 0.5 * taper) + 1.3 * taper;
    },
    top: 11, box: 15,
    col: (p) => (smooth(0.25, 0.42, scales(p)) > 0.5 && p[1] < 6 ? mix(GREEN, [0.92, 0.95, 0.94], 0.75) : GREEN),
  };
}
// 5 purple star: a puffy five-pointed star facing the room, a gold rim round its points
{
  const star = (p) => {
    const a = Math.atan2(p[0], p[1]), r = Math.hypot(p[0], p[1]);
    const k = (((a / TAU) * 5) % 1 + 1) % 1, spike = Math.abs(k - 0.5) * 2;
    const rad = 5.6 + 7.6 * Math.pow(spike, 1.7);
    return { r, rad };
  };
  ORN[5] = {
    body: (p) => {
      const { r, rad } = star(p);
      return smax(r - rad, Math.abs(p[2]) - 4.2 * (1 - clamp(r / 13.5, 0, 1) * 0.75), 1.4);
    },
    top: 12.4, box: 15,
    col: (p) => { const { r, rad } = star(p); return rad - r < 1.1 ? GOLD : PURPLE; },
  };
}
// 6 the snowflake: six arms with side branches round a round gem, frosted silver
{
  const arm = (p) => {
    const a = Math.atan2(p[1], p[0]), r = Math.hypot(p[0], p[1]);
    const k = ((a / (TAU / 6)) % 1 + 1) % 1, aa = (k - 0.5) * (TAU / 6);
    const x = r * Math.cos(aa), y = Math.abs(r * Math.sin(aa)); // along the arm, across it
    let d = Math.max(x - 12.5, y - 1.3);
    for (const b of [6, 9.4]) { // side branches leaning out
      const bx = x - b, by = y;
      const along = bx * 0.5 + by * 0.866, across = Math.abs(-bx * 0.866 + by * 0.5);
      d = Math.min(d, Math.max(Math.max(-along, along - (b === 6 ? 3.6 : 2.4)), across - 1.0));
    }
    return Math.max(d, Math.abs(p[2]) - 1.6);
  };
  ORN[6] = {
    body: (p) => smin(arm(p), ellipsoid([0, 0, 0], [3.6, 3.6, 2.6])(p), 1.2), top: 12.5, box: 14,
    col: (p) => (Math.hypot(p[0], p[1]) < 3.2 ? [0.7, 0.85, 1] : SILVER),
  };
}

async function part(glb, parent, name, f, lo, hi, h, mat, color, err) {
  const m = rebase(await simplify(mesh(f, lo, hi, h, color), err), [0, 0, 0], S);
  console.log(`  ${name}: ${m.idx.length / 3} triangles`);
  return glb.node({ name, mesh: glb.mesh(name, m, mat) }, parent);
}

const header = [];
async function main() {
  const t0 = Date.now();
  if (want('tree')) {
    const g = new Glb();
    const root = g.node({ name: 'Tree' });
    const needles = g.material('needles', [0.08, 0.35, 0.14], 0.85), wood = g.material('wood', [0.35, 0.2, 0.1], 0.9);
    const gold = g.material('gold', [1, 0.78, 0.3], 0.3, 1), red = g.material('stand', [0.7, 0.05, 0.06], 0.5);
    console.log('tree:');
    await part(g, root, 'Boughs', boughs, [-160, 30, -160], [160, 362, 160], 2.2, needles, needleCol, 0.9);
    await part(g, root, 'Trunk', trunk, [-20, 0, -20], [20, 240, 20], 1.5, wood, null, 0.3);
    await part(g, root, 'Stand', stand, [-56, -2, -56], [56, 50, 56], 1.5, red, null, 0.3);
    await part(g, root, 'StandBand', standBand, [-56, 14, -56], [56, 34, 56], 1.0, gold, null, 0.2);
    {
      // the needles: tufts of thin tapered needles all over the boughs, fanning out and down from the surface, dark at
      // their bases and fresh green at their tips, so the tree reads as a fir close up (one mesh, vertex coloured)
      const m = needleTufts();
      console.log(`  Needles: ${m.idx.length / 3} triangles`);
      g.node({ name: 'Needles', mesh: g.mesh('Needles', rebase(m, [0, 0, 0], S), needles) }, root);
    }
    await part(g, root, 'Star', starTop, [-28, 340, -6], [28, 396, 14], 0.6, gold, null, 0.15);
    g.write(join(OUT, 'tree.glb'));
    // where things hang, on the boughs as sculpted: each ornament in front of the boughs behind it, its thread from
    // the underside of its branch's rim
    const slots = [], hooks = [];
    for (let r = 0; r < ROWS; r++)
      for (let c = 0; c < COLS; c++) {
        if (!valid(r, c)) { slots.push([0, 0, 0]); hooks.push([0, 0, 0]); continue; }
        const x = colX(c), y = rowY(r);
        const zb = Math.max(front(x, y - 10), front(x, y), front(x, y + 8), front(x - 9, y), front(x + 9, y));
        if (zb < -40) throw new Error(`no boughs behind the ornament at branch ${r} column ${c}`);
        slots.push([x, y, zb + 12]);
        // the thread's top: the underside of the rim over it, or the highest bough under the rim at this column
        let hy = y + HANG - 3, hz = front(x, hy);
        while (hz < -40 && hy > y + 4) hy -= 1, hz = front(x, hy);
        if (hz < -40) throw new Error(`no bough over the hook at branch ${r} column ${c}`);
        hooks.push([x, hy, hz - 0.5]);
      }
    // the lights: a string along every tier's rim, a bulb every 15 cm of it, sagging a little between its hooks
    const bulbs = [];
    TIERS.forEach((T, ti) => {
      const n = Math.round((TAU * T.R) / 15);
      for (let i = 0; i < n; i++) {
        const a = (i / n) * TAU + ti * 0.37, dx = Math.cos(a), dz = Math.sin(a);
        const sag = 2.5 * Math.abs(Math.sin((i / n) * TAU * (n / 4)));
        const y = T.rim + 1 - sag;
        let rr = 190;
        while (rr > 0 && boughs([dx * rr, y + 3, dz * rr]) > 0) rr -= 0.25;
        if (rr <= 4) continue;
        bulbs.push([dx * (rr + 0.8), y, dz * (rr + 0.8), T.row === 7 ? 7 : T.row + 1, ti]);
      }
    });
    // the gold bead garlands a lit branch earns: swags along its tier over the lights, the front of the tree only; in the
    // order they appear (the top branch first, each swag from left to right)
    const beads = [];
    TIERS.forEach((T) => {
      const stage = T.row === 7 ? 7 : T.row + 1;
      const arc = 2.4, a0 = Math.PI / 2 - arc / 2; // round the front, from the left
      const swag = 34 / T.R, nsw = Math.max(2, Math.round(arc / swag)), per = Math.round((swag * T.R) / 2.8);
      for (let w = 0; w < nsw; w++)
        for (let i = 0; i < per; i++) {
          const u = i / per, a = Math.PI - (a0 + (w + u) * (arc / nsw)); // (+x on the right seen from the front)
          const dx = Math.cos(a), dz = Math.sin(a), y = T.rim + 11 - 7 * Math.sin(Math.PI * u);
          let rr = 190;
          while (rr > 0 && boughs([dx * rr, y, dz * rr]) > 0) rr -= 0.25;
          beads.push([dx * (rr + 1.4), y, dz * (rr + 1.4), stage, (w + u) / nsw]);
        }
    });
    beads.sort((p, q) => p[3] - q[3] || p[4] - q[4]);
    // red velvet bows on both sides of every tier, at its rim
    const bows = [];
    TIERS.forEach((T) => {
      for (const side of [-1, 1]) {
        const a = side * 1.12, y = T.rim + 4;
        let rr = 190;
        const dx = Math.sin(a), dz = Math.cos(a);
        while (rr > 0 && boughs([dx * rr, y, dz * rr]) > 0) rr -= 0.25;
        bows.push([dx * (rr + 2), y, dz * (rr + 2), a]);
      }
    });
    const f = (v) => (v * S).toFixed(4) + 'f';
    header.push(`/* Where everything on the tree hangs, measured on the sculpted boughs by tools/models/make-models.mjs (do not edit:`);
    header.push(` * run it again). Metres, round the trunk, the tree standing on y = 0, its front toward +z. */`);
    header.push(`#ifndef ORNAMENTS_TREE_LAYOUT_H\n#define ORNAMENTS_TREE_LAYOUT_H\n`);
    header.push(`#define TL_DX ${f(DX)}\n#define TL_DY ${f(DY)}\n#define TL_HANG ${f(HANG)}`);
    header.push(`/* each hook's ornament centre (branch r, column c: [r * 7 + c]; zero off the tree) */`);
    header.push(`static const float TL_SLOT[49][3] = {\n${slots.map((s) => `  { ${s.map(f).join(', ')} },`).join('\n')}\n};`);
    header.push(`/* the point on the bough each hook's thread hangs from */`);
    header.push(`static const float TL_HOOK[49][3] = {\n${hooks.map((s) => `  { ${s.map(f).join(', ')} },`).join('\n')}\n};`);
    header.push(`/* the light strings: x, y, z, the stage that lights it (1 the top branch .. 7 the bottom; the star is stage 0), and its tier (a string a tier) */`);
    header.push(`#define TL_BULBS ${bulbs.length}\nstatic const float TL_BULB[TL_BULBS][5] = {\n${bulbs.map((b) => `  { ${b.slice(0, 3).map(f).join(', ')}, ${b[3]}, ${b[4]} },`).join('\n')}\n};`);
    header.push(`/* the gold beads a lit branch earns: x, y, z, its stage, how far along its tier's swags (0..1); by stage */\n#define TL_BEADS ${beads.length}\nstatic const float TL_BEAD[TL_BEADS][5] = {\n${beads.map((b) => `  { ${b.slice(0, 3).map(f).join(', ')}, ${b[3]}, ${b[4].toFixed(3)}f },`).join('\n')}\n};`);
    header.push(`/* the red bows: x, y, z and the way each faces (radians about y from +z) */\n#define TL_BOWS ${bows.length}\nstatic const float TL_BOW[TL_BOWS][4] = {\n${bows.map((b) => `  { ${b.slice(0, 3).map(f).join(', ')}, ${b[3].toFixed(3)}f },`).join('\n')}\n};`);
    header.push(`#define TL_STAR_X 0.0f\n#define TL_STAR_Y ${f(368)}\n#define TL_STAR_Z ${f(4)}`);
    header.push(`#define TL_TOP ${f(396)}\n#define TL_WIDTH ${f(2 * TIERS[0].R)}`);
    header.push(`/* how far in front of the boughs a falling ornament passes */\n#define TL_FRONT_Z ${f(Math.max(...slots.map((s) => s[2])) + 12)}`);
  }
  if (want('ornaments')) {
    const g = new Glb();
    const root = g.node({ name: 'Ornaments' });
    const body = g.material('glass', [1, 1, 1], 0.15), gold = g.material('gold', [1, 0.78, 0.3], 0.25, 1);
    console.log('ornaments:');
    const tops = [0];
    for (let k = 1; k <= 6; k++) {
      const o = ORN[k], b = o.box;
      const n = g.node({ name: `Ornament${k}` }, root);
      await part(g, n, `Body${k}`, o.body, [-b, -b - 6, -b], [b, b + 2, b], k >= 5 ? 0.3 : k === 4 ? 0.5 : 0.4, body, o.col, k === 4 ? 0.1 : 0.05);
      const top = o.top;
      const capf = (p) => Math.min(roundCone([0, top - 1.4, 0], [0, top + 2.4, 0], 2.8, 2.5)(p),
        // the loop: a ring standing in the xy plane over the cap
        (() => { const q = [p[0], p[1] - (top + 4.0), p[2]]; return Math.hypot(Math.hypot(q[0], q[1]) - 1.5, q[2]) - 0.45; })());
      await part(g, n, `Cap${k}`, capf, [-4, top - 3, -4], [4, top + 7, 4], 0.25, gold, null, 0.03);
      tops.push(top + 5.5);
    }
    {
      // the bow: two velvet loops, a knot and two tails with notched ends, facing +z, about 16 cm across
      const red = g.material('velvet', [0.7, 0.04, 0.06], 0.7);
      const loop = (sx) => (p) => {
        const q = [p[0] - sx * 4.2, p[1] - 0.8, p[2]];
        const a = sx * 0.35, ca = Math.cos(a), sa = Math.sin(a);
        const x = ca * q[0] + sa * q[1], y = -sa * q[0] + ca * q[1];
        return Math.hypot(Math.hypot(x / 1.55, y) - 2.6, q[2] * 1.2) - 1.15;
      };
      const tail = (sx) => (p) => {
        const d = roundCone([0, -0.5, 0.6], [sx * 3.8, -9, 1.4], 1.1, 1.5)(p);
        return Math.max(d, Math.abs(p[2] - 0.9 - (p[1] + 9) * -0.02) - 0.55);
      };
      const bow = (p) => Math.min(loop(-1)(p), loop(1)(p), ellipsoid([0, 0.4, 0.6], [1.9, 1.8, 1.5])(p), tail(-1)(p), tail(1)(p));
      const n = g.node({ name: 'Bow' }, root);
      await part(g, n, 'BowMesh', bow, [-12, -12, -4], [12, 7, 5], 0.25, red, null, 0.04);
    }
    g.write(join(OUT, 'ornaments.glb'));
    header.push(`/* each ornament's hanging point (the top of its loop) over its middle, by kind (1..6) */`);
    header.push(`static const float TL_KIND_TOP[7] = { ${tops.map((t) => (t * S).toFixed(4) + 'f').join(', ')} };`);
  }
  if (header.length && want('tree') && want('ornaments')) {
    header.push(`\n#endif`);
    writeFileSync(join(ROOT, 'src/tree_layout.h'), header.join('\n') + '\n');
    console.log('wrote src/tree_layout.h');
  }
  console.log(`models: ${((Date.now() - t0) / 1000).toFixed(1)} s`);
}
main();
