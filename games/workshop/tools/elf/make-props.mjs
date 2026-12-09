#!/usr/bin/env node
// The workshop's props, sculpted from signed distance functions (sdf.mjs) like the elf: the Christmas tree (its boughs,
// trunk and stand, its ornaments, its lights in four colours and its star) and three wrapped presents (paper and
// ribbon), written as assets/models/tree.glb and assets/models/presents.glb. Modelled in the alley's px (8 px to the
// inch), standing on y = 0; the glbs are in render units (px / 90).
//
//   node games/elfbowl/tools/elf/make-props.mjs
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { sphere, ellipsoid, roundCone, roundBox, torusY, capsule, smin, smax, union, noise3, mesh, rebase, simplify, clamp } from './sdf.mjs';
import { Glb } from './glb.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '../../assets/models');
const S = 1 / 90, TAU = Math.PI * 2;
const n3 = noise3(11);
const rng = (() => { let s = 12345; return () => { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; return s / 4294967296; }; })();

// ── the tree ──────────────────────────────────────────────────────────
// six tiers of boughs, each a cone whose skirt droops into rounded branch tips, needle clumps in the noise
const TIERS = [];
for (let k = 0; k < 6; k++) {
  const bot = 90 + k * 82, top = bot + 175 - k * 8, R = 205 - k * 30;
  TIERS.push({ bot, top, R });
}
const tier = ({ bot, top, R }) => (p) => {
  const r = Math.hypot(p[0], p[2]), a = Math.atan2(p[2], p[0]);
  const t = clamp((p[1] - bot) / (top - bot), 0, 1);
  // the skirt's edge: branch tips that droop a little between them
  const tips = 0.5 + 0.5 * Math.cos(a * 11);
  const rad = R * (1 - t) * (0.9 + 0.1 * tips) + 4;
  const droop = (1 - tips) * 14 * (1 - t);
  const side = (r - rad) * 0.85;
  const under = bot + droop - p[1] + (r / R) * 26; // the skirt's underside rises toward the trunk
  const cap = p[1] - top;
  return Math.max(side, under, cap);
};
const boughs = (() => {
  const fs = TIERS.map(tier);
  return (p) => {
    let d = fs[0](p);
    for (let i = 1; i < fs.length; i++) d = smin(d, fs[i](p), 10);
    return d - 7 * (n3(p[0] * 0.09, p[1] * 0.09, p[2] * 0.09) - 0.5) - 3 * (n3(p[0] * 0.3, p[1] * 0.3, p[2] * 0.3) - 0.5);
  };
})();
const trunk = roundCone([0, 40, 0], [0, 200, 0], 22, 15);
const stand = (p) => smax(roundBox([0, 30, 0], [70, 30, 70], 10)(p), -roundBox([0, 66, 0], [58, 10, 58], 6)(p), 4);
const standBand = (p) => smax(roundBox([0, 30, 0], [71.5, 8, 71.5], 4)(p), -roundBox([0, 30, 0], [69, 12, 69], 2)(p), 1);
// points on the boughs' surface for ornaments and lights: along a spiral, pushed out to the surface
function surfacePoints(n, turns, y0, y1, out, jitter) {
  const pts = [];
  for (let i = 0; i < n; i++) {
    const t = (i + 0.5) / n, y = y0 + (y1 - y0) * t + (rng() - 0.5) * jitter;
    const a = t * turns * TAU + (rng() - 0.5) * jitter * 0.01;
    let r = 260;
    // march in until inside the boughs
    while (r > 0 && boughs([Math.cos(a) * r, y, Math.sin(a) * r]) > 0) r -= 1;
    pts.push([Math.cos(a) * (r + out), y, Math.sin(a) * (r + out)]);
  }
  return pts;
}
const ORN = surfacePoints(46, 9.3, 140, 560, 6, 30);
const ornColors = [[0.85, 0.08, 0.1], [0.95, 0.72, 0.2], [0.12, 0.35, 0.9], [0.92, 0.92, 0.95], [0.6, 0.15, 0.75]];
const ornaments = (p) => {
  let d = Infinity;
  ORN.forEach((c, i) => {
    const r = 11 - (c[1] / 600) * 3;
    d = Math.min(d, sphere(c, r)(p), capsule([c[0], c[1] + r, c[2]], [c[0], c[1] + r + 3, c[2]], 3)(p));
  });
  return d;
};
const ornCol = (p) => {
  let best = 0, bd = Infinity;
  ORN.forEach((c, i) => { const d = Math.hypot(p[0] - c[0], p[1] - c[1], p[2] - c[2]); if (d < bd) { bd = d; best = i; } });
  const c = ORN[best];
  if (p[1] > c[1] + 8) return [0.85, 0.75, 0.5]; // the cap
  return ornColors[best % ornColors.length];
};
const LIGHTS = surfacePoints(120, 7.2, 120, 600, 3, 14);
const lightsOf = (k) => (p) => {
  let d = Infinity;
  for (let i = k; i < LIGHTS.length; i += 4) d = Math.min(d, ellipsoid(LIGHTS[i], [3.2, 4.6, 3.2])(p));
  return d;
};
// the star on top: five points, rounded, standing in the tree's plane facing +z
const starTop = (p) => {
  const c = [0, 650, 0];
  const x = p[0] - c[0], y = p[1] - c[1], z = p[2] - c[2];
  const a = Math.atan2(x, y), r = Math.hypot(x, y);
  const k = (((a / TAU) * 5) % 1 + 1) % 1, spike = Math.abs(k - 0.5) * 2; // 1 at a point
  const rad = 22 + 26 * Math.pow(spike, 1.6);
  return smax(r - rad, Math.abs(z) - 5 * (1 - (r / 48) * 0.6), 2.5);
};

// ── the garland over the masking panel: three swags of fir rope with a red bow at each hanging point ──
const SWAG = [];
for (let i = 0; i <= 90; i++) { const x = -300 + (600 * i) / 90, k = ((x + 300) / 200) % 1; SWAG.push([x, -46 * Math.sin(Math.PI * k), 0]); }
const garlandRope = (p) => {
  let d = Infinity;
  for (let i = 0; i + 1 < SWAG.length; i += 1) d = Math.min(d, capsule(SWAG[i], SWAG[i + 1], 11)(p));
  return d - 6 * (n3(p[0] * 0.12, p[1] * 0.12, p[2] * 0.12) - 0.5) - 3 * (n3(p[0] * 0.35, p[1] * 0.35, p[2] * 0.35) - 0.5);
};
const garlandBows = (p) => {
  let d = Infinity;
  for (const x of [-300, -100, 100, 300]) {
    const c = [x, 4, 10];
    d = Math.min(d, ellipsoid([x - 9, 8, 10], [10, 7, 4])(p), ellipsoid([x + 9, 8, 10], [10, 7, 4])(p), sphere(c, 5)(p),
      roundCone(c, [x - 7, -26, 12], 3.2, 2.2)(p), roundCone(c, [x + 8, -24, 12], 3.2, 2.2)(p));
  }
  return d;
};

// ── a wreath for the windows: a ring of fir in the xy plane, red berries, a bow at its foot ──
const wreathRing = (p) => {
  const q = Math.hypot(Math.hypot(p[0], p[1]) - 48, p[2] * 1.3) - 15;
  return q - 6 * (n3(p[0] * 0.13 + 40, p[1] * 0.13, p[2] * 0.13) - 0.5) - 3 * (n3(p[0] * 0.4, p[1] * 0.4 + 9, p[2] * 0.4) - 0.5);
};
const BERRIES = [];
for (let k = 0; k < 14; k++) { const a = (k / 14) * TAU + 0.2 * Math.sin(k * 3.1); BERRIES.push([Math.cos(a) * (48 + 9 * Math.sin(k * 1.7)), Math.sin(a) * (48 + 9 * Math.sin(k * 1.7)), 12]); }
const wreathBerries = (p) => { let d = Infinity; for (const c of BERRIES) d = Math.min(d, sphere(c, 4.2)(p)); return d; };
const wreathBow = (p) => Math.min(ellipsoid([-13, -52, 14], [13, 8, 5])(p), ellipsoid([13, -52, 14], [13, 8, 5])(p), sphere([0, -52, 15], 6)(p),
  roundCone([0, -52, 15], [-9, -84, 16], 3.5, 2.4)(p), roundCone([0, -52, 15], [10, -82, 16], 3.5, 2.4)(p));

// ── the presents ──────────────────────────────────────────────────────
const PRESENTS = [
  { h: [40, 32, 34], tilt: 0 }, { h: [28, 46, 28], tilt: 0 }, { h: [52, 22, 40], tilt: 0 },
];
function present({ h }) {
  const c = [0, h[1], 0];
  const box = roundBox(c, h, 3);
  const ribbon = (p) => {
    const strapX = smax(roundBox(c, [h[0] + 1.2, h[1] + 1.2, 6], 1)(p), -roundBox(c, [h[0] - 1, h[1] - 1, 9], 0.5)(p), 0.3);
    const strapZ = smax(roundBox(c, [6, h[1] + 1.2, h[2] + 1.2], 1)(p), -roundBox(c, [9, h[1] - 1, h[2] - 1], 0.5)(p), 0.3);
    const top = [0, 2 * h[1] + 2, 0];
    const loops = Math.min(
      torusLoop(top, -1)(p), torusLoop(top, 1)(p),
      ellipsoid([top[0], top[1] + 2, top[2]], [5, 4.5, 5])(p),
      roundCone([top[0], top[1], top[2] + 3], [top[0] + 9, top[1] - 7, top[2] + 14], 3, 2.2)(p),
      roundCone([top[0], top[1], top[2] + 3], [top[0] - 8, top[1] - 7, top[2] + 15], 3, 2.2)(p),
    );
    return Math.min(strapX, strapZ, loops);
  };
  return { box, ribbon, lo: [-h[0] - 20, -1, -h[2] - 20], hi: [h[0] + 20, 2 * h[1] + 26, h[2] + 24] };
}
// a bow's loop: a flattened ring leaning out to one side
function torusLoop(top, sx) {
  return (p) => {
    const q = [p[0] - top[0] - sx * 9, p[1] - top[1] - 8, p[2] - top[2]];
    const a = sx * 0.6, ca = Math.cos(a), sa = Math.sin(a);
    const x = ca * q[0] + sa * q[1], y = -sa * q[0] + ca * q[1];
    const ring = Math.hypot(Math.hypot(x / 1.3, y) - 7.5, q[2] * 1.6) - 2.6;
    return ring;
  };
}

async function main() {
  const t0 = Date.now();
  const part = async (glb, parent, name, f, lo, hi, h, mat, color = null, err = 0.6) => {
    const m = rebase(await simplify(mesh(f, lo, hi, h, color), err), [0, 0, 0], S);
    console.log(`  ${name}: ${m.idx.length / 3} triangles`);
    return glb.node({ name, mesh: glb.mesh(name, m, mat) }, parent);
  };
  {
    const g = new Glb();
    const root = g.node({ name: 'Tree' });
    const needles = g.material('needles', [0.08, 0.35, 0.14], 0.85), wood = g.material('wood', [0.35, 0.2, 0.1], 0.9);
    const gold = g.material('gold', [1, 0.78, 0.3], 0.3, 1), red = g.material('pot', [0.7, 0.05, 0.06], 0.5), orn = g.material('ornaments', [1, 1, 1], 0.2);
    const bulb = g.material('bulb', [1, 1, 1], 0.4);
    console.log('tree:');
    await part(g, root, 'Boughs', boughs, [-240, 70, -240], [240, 620, 240], 3.2, needles, (p) => {
      const n = n3(p[0] * 0.05, p[1] * 0.05, p[2] * 0.05);
      const tipk = clamp((Math.hypot(p[0], p[2]) - 60) / 140, 0, 1);
      return [0.7 + 0.4 * n + 0.25 * tipk, 0.75 + 0.35 * n + 0.3 * tipk, 0.7 + 0.3 * n];
    }, 1.2);
    await part(g, root, 'Trunk', trunk, [-30, 30, -30], [30, 210, 30], 2, wood);
    await part(g, root, 'Stand', stand, [-80, -2, -80], [80, 66, 80], 2, red);
    await part(g, root, 'StandBand', standBand, [-80, 18, -80], [80, 42, 80], 1.2, gold);
    await part(g, root, 'Ornaments', ornaments, [-250, 110, -250], [250, 600, 250], 1.2, orn, ornCol, 0.3);
    for (const [k, nm] of ['LightsRed', 'LightsGold', 'LightsGreen', 'LightsBlue'].entries()) await part(g, root, nm, lightsOf(k), [-250, 100, -250], [250, 620, 250], 1.0, bulb, null, 0.25);
    await part(g, root, 'Star', starTop, [-55, 595, -8], [55, 705, 8], 1.0, gold, null, 0.25);
    g.write(join(OUT, 'tree.glb'));
  }
  {
    const g = new Glb();
    const root = g.node({ name: 'Garland' });
    const needles = g.material('needles', [0.08, 0.35, 0.14], 0.85), bow = g.material('bow', [0.8, 0.05, 0.07], 0.5);
    console.log('garland:');
    await part(g, root, 'Rope', garlandRope, [-320, -70, -24], [320, 24, 24], 1.6, needles, (p) => { const n = n3(p[0] * 0.08, p[1] * 0.08, p[2] * 0.08); return [0.7 + 0.5 * n, 0.75 + 0.45 * n, 0.7 + 0.3 * n]; }, 0.6);
    await part(g, root, 'Bows', garlandBows, [-320, -34, -2], [320, 20, 22], 0.8, bow, null, 0.2);
    g.write(join(OUT, 'garland.glb'));
  }
  {
    const g = new Glb();
    const root = g.node({ name: 'Wreath' });
    const needles = g.material('needles', [0.08, 0.35, 0.14], 0.85), red = g.material('red', [0.8, 0.05, 0.07], 0.35);
    console.log('wreath:');
    await part(g, root, 'Ring', wreathRing, [-75, -75, -24], [75, 75, 24], 1.4, needles, (p) => { const n = n3(p[0] * 0.08, p[1] * 0.08, p[2] * 0.08); return [0.7 + 0.5 * n, 0.75 + 0.45 * n, 0.7 + 0.3 * n]; }, 0.5);
    await part(g, root, 'Berries', wreathBerries, [-70, -70, 4], [70, 70, 20], 0.6, red, null, 0.15);
    await part(g, root, 'Bow', wreathBow, [-32, -92, 4], [32, -38, 24], 0.6, red, null, 0.15);
    g.write(join(OUT, 'wreath.glb'));
  }
  {
    const g = new Glb();
    const root = g.node({ name: 'Presents' });
    const paper = g.material('paper', [0.8, 0.1, 0.1], 0.45), ribbon = g.material('ribbon', [1, 0.8, 0.3], 0.35);
    console.log('presents:');
    for (const [i, pr] of PRESENTS.entries()) {
      const p = present(pr);
      const n = g.node({ name: `Present${i}` }, root);
      await part(g, n, `Paper${i}`, p.box, p.lo, p.hi, 0.9, paper, null, 0.15);
      await part(g, n, `Ribbon${i}`, p.ribbon, p.lo, p.hi, 0.6, ribbon, null, 0.12);
    }
    g.write(join(OUT, 'presents.glb'));
  }
  console.log(`props: ${((Date.now() - t0) / 1000).toFixed(1)} s`);
}
main();
