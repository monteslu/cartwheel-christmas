// The game's props as glb models (assets/models/props/): the four sleds, the snowman, the presents, the candy-cane
// gate posts. Textures are painted here in code (tools/chars/texlib.mjs) and embedded. Run:
//   node games/sledrace/tools/make-props.mjs [name ...]
// Sleds: the origin is where the sled meets the snow, +Z its front; a material named "paint" takes each racer's colour
// in the game. Everything stands on y = 0.
import { mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Glb } from './chars/gltf-writer.mjs';
import { Tex, writeSet, fbm, hash2, clamp, lerp } from './chars/texlib.mjs';
import { Mesh, V } from './geo.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'models', 'props');
const TEX = join(HERE, 'out', 'props');
mkdirSync(OUT, { recursive: true });
mkdirSync(TEX, { recursive: true });
const only = process.argv.slice(2);
const want = (n) => !only.length || only.includes(n);
const TAU = Math.PI * 2;
const srgb = (h) => [((h >> 16) & 255) / 255, ((h >> 8) & 255) / 255, (h & 255) / 255];
const lin = (c) => c.map((x) => Math.pow(x, 2.2));

// ── textures ──────────────────────────────────────────────────────────
function bake(name, size, px, nstr = 2) {
  const t = new Tex(size);
  t.each((u, v, i) => {
    const o = { c: [1, 1, 1], h: 0, r: 0.8, m: 0, ao: 1, a: 1 };
    px(u, v, o);
    t.a[0][i] = o.c[0]; t.a[1][i] = o.c[1]; t.a[2][i] = o.c[2]; t.height[i] = o.h; t.rough[i] = o.r; t.metal[i] = o.m; t.ao[i] = o.ao;
  });
  writeSet(TEX, name, t, nstr);
  return name;
}
const mix = (a, b, k) => [lerp(a[0], b[0], k), lerp(a[1], b[1], k), lerp(a[2], b[2], k)];
const textures = {
  // varnished ash planks: long grain along u, a few knots, a warm honey colour
  wood: () => bake('wood', 512, (u, v, o) => {
    const g = fbm(u * 1, v * 8, 4, 4, 3), ring = Math.sin((v * 40 + g * 6) * Math.PI) * 0.5 + 0.5, fine = fbm(u * 2, v * 64, 8, 3, 9);
    o.c = mix(srgb(0xc8924e), srgb(0x9a6232), ring * 0.45 + fine * 0.3);
    o.h = ring * 0.3 + fine * 0.2; o.r = 0.45 + fine * 0.15;
  }),
  // a pale painted timber for cabins and arches (wider boards)
  logs: () => bake('logs', 512, (u, v, o) => {
    const band = (v * 6) % 1, edge = Math.min(band, 1 - band), g = fbm(u * 4, v * 24, 4, 4, 5);
    o.c = mix(srgb(0x8a5a32), srgb(0x5e3a1e), g * 0.6 + (edge < 0.08 ? 0.5 : 0));
    o.h = Math.min(1, edge * 6) * 0.8 + g * 0.2; o.ao = 0.6 + 0.4 * Math.min(1, edge * 8); o.r = 0.85;
  }, 3),
  // smooth plastic with fine scuffs (the saucer, a tube's handles)
  plastic: () => bake('plastic', 256, (u, v, o) => {
    const s = fbm(u, v, 16, 3, 2);
    o.c = mix([1, 1, 1], [0.92, 0.92, 0.92], s); o.h = s * 0.05; o.r = 0.32 + s * 0.12;
  }, 1),
  // inflated vinyl: a soft sheen, a seam line along u
  vinyl: () => bake('vinyl', 256, (u, v, o) => {
    const seam = Math.abs(((u * 4) % 1) - 0.5) < 0.012 ? 1 : 0, s = fbm(u, v, 8, 3, 4);
    o.c = mix([1, 1, 1], [0.8, 0.8, 0.8], seam * 0.5 + s * 0.08); o.h = -seam * 0.4 + s * 0.05; o.r = 0.4;
  }, 2),
  // painted steel (runners): a few chips
  steel: () => bake('steel', 256, (u, v, o) => {
    const chip = fbm(u, v, 24, 3, 7) > 0.72 ? 1 : 0;
    o.c = chip ? [0.55, 0.56, 0.58] : [1, 1, 1]; o.m = chip ? 1 : 0.15; o.r = chip ? 0.35 : 0.38; o.h = chip ? -0.3 : 0;
  }, 1),
  // packed snow for snowmen: lumpy, with sparkle in the roughness
  snowball: () => bake('snowball', 512, (u, v, o) => {
    const n = fbm(u, v, 12, 5, 21), sp = hash2(Math.floor(u * 512), Math.floor(v * 512), 3) > 0.985 ? 1 : 0;
    o.c = mix([0.97, 0.98, 1], [0.84, 0.88, 0.96], n * 0.7); o.h = n; o.r = sp ? 0.25 : 0.82;
  }, 4),
  // coal: dark, rough, glinting
  coal: () => bake('coal', 128, (u, v, o) => { const n = fbm(u, v, 8, 4, 5); o.c = [0.04 + n * 0.04, 0.04 + n * 0.04, 0.05 + n * 0.04]; o.h = n; o.r = 0.5 + n * 0.3; }, 4),
  carrot: () => bake('carrot', 256, (u, v, o) => {
    const ring = Math.abs(Math.sin(v * 70)) < 0.12 ? 1 : 0, n = fbm(u, v, 8, 3, 6);
    o.c = mix(srgb(0xf07a1a), srgb(0xc85a10), ring * 0.6 + n * 0.3); o.h = -ring * 0.5 + n * 0.2; o.r = 0.6;
  }, 3),
  // knit wool: rows of V stitches (scarves, hats)
  knit: () => bake('knit', 256, (u, v, o) => {
    const cu = (u * 24) % 1, cv = (v * 16) % 1, vv = Math.abs(cu - 0.5) * 2, st = Math.abs(cv - vv * 0.5 - 0.25);
    const h = 1 - clamp(st * 3); o.c = mix([1, 1, 1], [0.78, 0.78, 0.78], 1 - h); o.h = h; o.r = 1; o.ao = 0.75 + 0.25 * h;
  }, 3),
  felt: () => bake('felt', 256, (u, v, o) => { const n = fbm(u, v, 32, 4, 8); o.c = mix([1, 1, 1], [0.85, 0.85, 0.85], n); o.h = n * 0.3; o.r = 1; }, 1),
  bark: () => bake('bark', 256, (u, v, o) => { const n = fbm(u * 6, v, 6, 4, 9); o.c = mix(srgb(0x5a3a22), srgb(0x3a2414), n); o.h = n; o.r = 0.95; }, 4),
  rope: () => bake('rope', 256, (u, v, o) => { const tw = (u * 3 + v * 12) % 1, h = Math.sin(tw * Math.PI); o.c = mix(srgb(0xe8d8b0), srgb(0xa89060), 1 - h); o.h = h; o.r = 1; o.ao = 0.6 + 0.4 * h; }, 3),
  // wrapping paper: three patterns, white where the game's colour shows through (tinted per present)
  paper_dots: () => bake('paper_dots', 256, (u, v, o) => {
    const cu = (u * 8) % 1 - 0.5, cv = (v * 8 + (Math.floor(u * 8) % 2) * 0.5) % 1 - 0.5, d = Math.hypot(cu, cv) < 0.16;
    o.c = d ? [1, 1, 1] : [0.55, 0.55, 0.55]; o.r = 0.55; o.h = d ? 0.1 : 0;
  }, 1),
  paper_stripes: () => bake('paper_stripes', 256, (u, v, o) => { const s = ((u + v) * 6) % 1 < 0.3; o.c = s ? [0.62, 0.62, 0.62] : [1, 1, 1]; o.r = 0.55; }, 1),
  paper_stars: () => bake('paper_stars', 256, (u, v, o) => {
    const cu = (u * 6) % 1 - 0.5, cv = (v * 6) % 1 - 0.5, a = Math.atan2(cv, cu), r = Math.hypot(cu, cv), star = r < 0.22 * (0.55 + 0.45 * Math.cos(a * 5));
    o.c = star ? [0.65, 0.62, 0.5] : [1, 1, 1]; o.r = 0.5; o.m = star ? 0.4 : 0; o.h = star ? 0.15 : 0;
  }, 1),
  // satin ribbon: a sheen across it
  ribbon: () => bake('ribbon', 128, (u, v, o) => { const s = 0.85 + 0.15 * Math.cos(v * TAU); o.c = [s, s, s]; o.r = 0.3; }, 1),
  checker: () => bake('checker', 256, (u, v, o) => { const c = (Math.floor(u * 16) + Math.floor(v * 2)) % 2; o.c = c ? [0.06, 0.06, 0.08] : [0.97, 0.97, 0.97]; o.r = 0.8; }, 1),
  // fir needles: dark blue-green sprays with lighter tips, streaked down the bough
  needles: () => bake('needles', 256, (u, v, o) => {
    const n = fbm(u * 2, v * 8, 16, 4, 31), streak = fbm(u * 12, v * 2, 24, 3, 7);
    o.c = mix(srgb(0x37482a), srgb(0x5d7040), n * 0.6 + streak * 0.4); o.h = n * 0.7 + streak * 0.3; o.r = 0.95; o.ao = 0.7 + 0.3 * n;
  }, 3),
  // candy stripes: diagonal (a spiral round a post), red over white
  candy: () => bake('candy', 256, (u, v, o) => {
    const t = (u + v * 3) % 1, red = t < 0.33, thin = Math.abs(t - 0.5) < 0.04;
    o.c = red ? srgb(0xe0202c) : thin ? srgb(0x2fa84a) : [0.98, 0.96, 0.94]; o.r = 0.28; o.h = red ? 0.05 : 0;
  }, 1),
  // baked gingerbread: warm brown, a crumb of darker freckles, a soft bump
  ginger: () => bake('ginger', 256, (u, v, o) => {
    const n = fbm(u, v, 16, 4, 41), fr = hash2(Math.floor(u * 96), Math.floor(v * 96), 5) > 0.93 ? 1 : 0;
    o.c = mix(srgb(0xb4692c), srgb(0x8a4a1e), n * 0.6 + fr * 0.35); o.h = n * 0.6 - fr * 0.3; o.r = 0.8;
  }, 3),
  // royal icing: bright white, a little lumpy
  icing: () => bake('icing', 128, (u, v, o) => { const n = fbm(u, v, 8, 3, 13); o.c = [0.99, 0.98, 0.96]; o.h = n * 0.4; o.r = 0.55; }, 2),
  // paper of a lantern: ribs round it, a warm glow through it
  paper: () => bake('paper', 128, (u, v, o) => { const rib = Math.abs(Math.sin(v * Math.PI * 7)); o.c = mix([1, 1, 1], [0.8, 0.8, 0.8], Math.pow(1 - rib, 6)); o.h = rib * 0.3; o.r = 0.7; }, 1),
};
for (const k of Object.keys(textures)) textures[k]();

// ── materials ────────────────────────────────────────────────────────
function mats(glb) {
  const m = (name, set, o) => glb.pbr(name, TEX, set, { metal: 0, ...o });
  return {
    wood: m('wood', 'wood', { rough: 1, normal: 0.6 }),
    paint: m('paint', 'steel', { tint: [1, 1, 1], rough: 1, metal: 1 }),
    plastic: m('paint', 'plastic', { rough: 1 }),
    vinyl: m('paint', 'vinyl', { rough: 1 }),
    tubeBase: m('base', 'vinyl', { tint: lin(srgb(0x30343c)), rough: 1 }),
    handle: m('handle', 'plastic', { tint: lin(srgb(0x22262e)), rough: 1 }),
    rope: m('rope', 'rope', { rough: 1 }),
    steel: m('steel', 'steel', { tint: lin(srgb(0x8a9098)), rough: 1, metal: 1 }),
    snow: m('snow', 'snowball', { rough: 1, normal: 0.8 }),
    coal: m('coal', 'coal', { rough: 1 }),
    carrot: m('carrot', 'carrot', { rough: 1 }),
    stick: m('stick', 'bark', { rough: 1 }),
    cushion: m('cushion', 'knit', { tint: lin(srgb(0xf4efe4)), rough: 1, normal: 0.5 }),
  };
}

const glbOf = () => new Glb();
function write(name, parts, glb) {
  const prims = parts.map(([mesh, mat]) => [mesh.geo(), mat]);
  const node = glb.node({ name, mesh: glb.mesh(name, prims) });
  glb.sceneNodes.push(node);
  glb.write(join(OUT, name + '.glb'));
  let tris = 0;
  for (const [mesh] of parts) tris += mesh.idx.length / 3;
  console.log(name, 'tris', tris);
}

// ── the sleds ────────────────────────────────────────────────────────
// a slat: a thin rounded box swept along a curve in y-z (the toboggan's curl)
function curledSlat(mesh, x, w, len, curl, th = 0.018) {
  const path = [];
  const N = 40;
  for (let i = 0; i <= N; i++) {
    const t = i / N, s = t * (len + Math.PI * curl * 0.9);
    let y, z;
    if (s <= len) { y = th; z = -len / 2 + s; } else { const a = (s - len) / curl; y = th + curl - Math.cos(a) * curl; z = len / 2 + Math.sin(a) * curl; }
    path.push([x, y, z]);
  }
  // a flat ribbon of width w and thickness th along the path: a grid round its cross-section
  const T = path.map((p, i) => V.norm(V.sub(path[Math.min(N, i + 1)], path[Math.max(0, i - 1)])));
  mesh.grid((u, v) => {
    const i = Math.round(v * N), t = T[i], up = V.norm(V.cross(t, [1, 0, 0])), a = u * TAU;
    const sx = Math.sign(Math.cos(a)) * Math.pow(Math.abs(Math.cos(a)), 0.2) * w / 2, sy = Math.sign(Math.sin(a)) * Math.pow(Math.abs(Math.sin(a)), 0.2) * th;
    return V.add(path[i], V.add([sx, 0, 0], V.mul(up, -sy)));
  }, 16, N, { us: 1, vs: 4, wrapU: true });
}

function toboggan() {
  const glb = glbOf(), M = mats(glb);
  const wood = new Mesh(), pad = new Mesh(), rope = new Mesh();
  const W = 0.5, L = 1.45;
  for (let k = 0; k < 5; k++) curledSlat(wood, -W / 2 + (k + 0.5) * W / 5, W / 5 - 0.008, L, 0.2);
  // cross battens under the deck
  for (const z of [-0.55, -0.1, 0.35]) { const f = wood.nv; wood.rbox([0, 0.0, 0], [W / 2 + 0.01, 0.012, 0.03]); wood.xform(f, { t: [0, 0.004, z] }); }
  // the side rails (round poles along the deck edges)
  for (const sx of [-1, 1]) wood.sweep([[sx * (W / 2 + 0.01), 0.07, -L / 2], [sx * (W / 2 + 0.01), 0.07, L / 2 - 0.05]], 0.016, { seg: 8 });
  // a padded cushion in the racer's colour, quilted (the paint)
  { const f = pad.nv; pad.rbox([0, 0, 0], [W / 2 - 0.04, 0.035, 0.42], 0.03, { us: 2, vs: 4 }); pad.xform(f, { t: [0, 0.07, -0.18] }); }
  // the rope from the curl back along each rail
  const rp = [];
  for (let i = 0; i <= 24; i++) { const t = i / 24; rp.push([Math.sin(t * Math.PI) * 0.0 + lerp(-W / 2, W / 2, t), 0.36 - Math.sin(t * Math.PI) * 0.06 + 0.0, L / 2 + 0.16 - Math.sin(t * Math.PI) * 0.12]); }
  rope.sweep(rp, 0.011, { seg: 8, vs: 6 });
  for (const sx of [-1, 1]) rope.sweep([[sx * W / 2, 0.36, L / 2 + 0.16], [sx * (W / 2 + 0.02), 0.2, L / 2 - 0.1], [sx * (W / 2 + 0.02), 0.08, L / 2 - 0.4], [sx * (W / 2 + 0.02), 0.08, -L / 2 + 0.1]], 0.01, { seg: 6, vs: 6 });
  write('sled_toboggan', [[wood, M.wood], [pad, glb.pbr('paint', TEX, 'knit', { rough: 1, normal: 0.6 })], [rope, M.rope]], glb);
}

function runner() {
  const glb = glbOf(), M = mats(glb);
  const wood = new Mesh(), steel = new Mesh(), rope = new Mesh();
  const W = 0.44, L = 1.05, H = 0.17;
  // the deck: four slats, a cross bar steering at the front
  for (let k = 0; k < 4; k++) { const f = wood.nv; wood.rbox([0, 0, 0], [W / 8 - 0.006, 0.012, L / 2], 0.01, { us: 1, vs: 3 }); wood.xform(f, { t: [-W / 2 + (k + 0.5) * W / 4, H, -0.05] }); }
  { const f = wood.nv; wood.rbox([0, 0, 0], [W / 2 + 0.05, 0.016, 0.035], 0.01); wood.xform(f, { t: [0, H + 0.03, L / 2 - 0.05] }); }
  // the runners: flat steel bars that curl up and back at the front, in the racer's colour
  for (const sx of [-1, 1]) {
    const p = [];
    const N = 36;
    for (let i = 0; i <= N; i++) {
      const t = i / N;
      if (t < 0.75) p.push([sx * W / 2 * 0.9, 0.012, -L / 2 - 0.05 + t / 0.75 * (L + 0.05)]);
      else { const a = (t - 0.75) / 0.25 * Math.PI * 1.1; p.push([sx * W / 2 * 0.9, 0.012 + 0.1 - Math.cos(a) * 0.1, L / 2 + Math.sin(a) * 0.1]); }
    }
    steel.sweep(p, 0.012, { seg: 8, vs: 4 });
    // the knees: posts from the runner up to the deck
    for (const z of [-0.38, 0.05, 0.38]) steel.sweep([[sx * W / 2 * 0.9, 0.02, z], [sx * W / 2 * 0.85, H - 0.01, z - 0.02]], 0.011, { seg: 6 });
  }
  const rp = [];
  for (let i = 0; i <= 20; i++) { const t = i / 20; rp.push([lerp(-W / 2 - 0.03, W / 2 + 0.03, t), H + 0.05 + Math.sin(t * Math.PI) * 0.05, L / 2 - 0.03 + Math.sin(t * Math.PI) * 0.2]); }
  rope.sweep(rp, 0.01, { seg: 6, vs: 6 });
  write('sled_runner', [[wood, M.wood], [steel, M.paint], [rope, M.rope]], glb);
}

function saucer() {
  const glb = glbOf(), M = mats(glb);
  const dish = new Mesh(), hnd = new Mesh();
  const R = 0.43;
  // a shallow dish with a rolled rim: the profile from the middle out, its top surface, then the underside back in
  const prof = [[0.0, 0.03], [0.15, 0.035], [0.3, 0.05], [0.38, 0.075], [0.42, 0.1], [0.435, 0.12], [0.43, 0.135], [0.415, 0.13], [0.4, 0.11], [0.36, 0.08], [0.25, 0.058], [0.1, 0.048], [0.0, 0.046]];
  dish.lathe(prof.slice().reverse(), 48, { us: 3, vs: 1 });
  for (const sx of [-1, 1]) {
    const p = [];
    for (let i = 0; i <= 12; i++) { const a = (i / 12 - 0.5) * 0.55; p.push([sx * Math.cos(a) * (R + 0.02), 0.12 + Math.sin((i / 12) * Math.PI) * 0.05, Math.sin(a) * (R + 0.02)]); }
    hnd.sweep(p, 0.014, { seg: 8 });
  }
  write('sled_saucer', [[dish, M.plastic], [hnd, M.handle]], glb);
}

function tube() {
  const glb = glbOf(), M = mats(glb);
  const ring = new Mesh(), base = new Mesh(), hnd = new Mesh();
  const R = 0.39, r = 0.17;
  // the inflated ring: a torus a little squashed, fuller on top
  ring.grid((u, v) => {
    const a = u * TAU, b = v * TAU, rr = r * (1 + 0.04 * Math.sin(b));
    return [Math.sin(a) * (R + Math.cos(b) * rr), r * 0.95 + Math.sin(b) * rr * 0.9, Math.cos(a) * (R + Math.cos(b) * rr)];
  }, 48, 20, { us: 4, vs: 1, wrapU: true });
  // the bottom: a canvas sheet across the middle
  base.lathe([[0.0, 0.05], [R * 0.7, 0.06], [R + 0.02, 0.1]], 32, { us: 2 });
  for (const sx of [-1, 1]) {
    const p = [];
    for (let i = 0; i <= 10; i++) { const a = (i / 10 - 0.5) * 0.5; p.push([sx * Math.cos(a) * R, r * 2 + 0.02 + Math.sin((i / 10) * Math.PI) * 0.06, Math.sin(a) * R]); }
    hnd.sweep(p, 0.016, { seg: 8 });
  }
  write('sled_tube', [[ring, M.vinyl], [base, M.tubeBase], [hnd, M.handle]], glb);
}

// ── the snowman: three lumpy balls rolled from the snow, coal, a carrot, a knit scarf and hat, stick arms ──
function snowman() {
  const glb = glbOf(), M = mats(glb);
  const snow = new Mesh(), coal = new Mesh(), carrot = new Mesh(), knit = new Mesh(), stick = new Mesh();
  const lump = (s) => (d) => (fbm(d[0] * 0.5 + 0.5 + s, d[2] * 0.5 + 0.5, 3, 3, s * 7) - 0.5) * 0.12 + (d[1] < -0.85 ? (d[1] + 0.85) * 0.6 : 0);
  const balls = [[0, 0.42, 0, 0.5], [0, 1.06, 0, 0.36], [0, 1.55, 0, 0.25]];
  balls.forEach(([x, y, z, r], k) => snow.ellipsoid([x, y, z], [r, r * 0.94, r], { seg: 32, rings: 20, disp: lump(k + 1) }));
  const head = balls[2];
  for (const sx of [-1, 1]) coal.ellipsoid([sx * 0.085, head[1] + 0.06, head[3] * 0.92], [0.03, 0.032, 0.022], { seg: 8, rings: 6 });
  for (let k = 0; k < 5; k++) { const a = (k - 2) * 0.32; coal.ellipsoid([Math.sin(a) * 0.15, head[1] - 0.09 - Math.cos(a) * 0.04 + 0.04, Math.cos(a) * head[3] * 0.82], [0.016, 0.016, 0.014], { seg: 6, rings: 4 }); }
  for (let k = 0; k < 3; k++) { const y = 1.2 - k * 0.15; coal.ellipsoid([0, y, Math.sqrt(Math.max(0, 0.36 ** 2 - (y - 1.06) ** 2)) * 0.97], [0.03, 0.03, 0.02], { seg: 8, rings: 6 }); }
  carrot.lathe([[0.035, 0], [0.032, 0.05], [0.025, 0.12], [0.012, 0.2], [0.002, 0.24]], 12, { vs: 1 });
  carrot.xform(0, { rx: Math.PI / 2 + 0.12, t: [0, head[1] - 0.01, head[3] * 0.9] });
  // the scarf: a ring round the neck and a tail down the front
  knit.grid((u, v) => { const a = u * TAU, rr = 0.25 + 0.04 * Math.cos(v * TAU); return [Math.sin(a) * rr, 1.32 + Math.sin(v * TAU) * 0.045, Math.cos(a) * rr]; }, 32, 8, { us: 4, vs: 1, wrapU: true });
  { const f = knit.nv; knit.rbox([0, 0, 0], [0.06, 0.18, 0.018], 0.01, { vs: 2 }); knit.xform(f, { rx: 0.25, rz: 0.12, t: [0.12, 1.16, 0.3] }); }
  // a knit hat with a bobble
  knit.lathe([[0.23, 0], [0.24, 0.05], [0.23, 0.12], [0.18, 0.2], [0.1, 0.25], [0.0, 0.27]], 24, { us: 3, at: [0, head[1] + 0.12, 0] });
  knit.ellipsoid([0, head[1] + 0.43, 0], [0.065, 0.065, 0.065], { seg: 12, rings: 8 });
  // stick arms, forked
  for (const sx of [-1, 1]) {
    const a = [sx * 0.3, 1.14, 0], b = [sx * 0.62, 1.38, 0.05], c = [sx * 0.8, 1.48, 0.05];
    stick.sweep([a, V.lerp(a, b, 0.5), b, c], (t) => 0.02 * (1 - t * 0.6), { seg: 6 });
    stick.sweep([b, [sx * 0.75, 1.32, 0.12]], 0.01, { seg: 5 });
  }
  const knitM = glb.pbr('scarf', TEX, 'knit', { tint: lin(srgb(0xe33b2e)), rough: 1, normal: 0.7 });
  write('snowman', [[snow, M.snow], [coal, M.coal], [carrot, M.carrot], [knit, knitM], [stick, M.stick]], glb);
}

// ── presents: a box, its ribbon across both ways, a bow of two loops and two tails ──
function present(name, pat, size) {
  const glb = glbOf();
  const box = new Mesh(), rib = new Mesh();
  const [hx, hy, hz] = size;
  box.rbox([0, hy, 0], [hx, hy, hz], 0.01, { us: 2, vs: 2 });
  const t = 0.004;
  rib.box([0, hy, 0], [hx + t, hy + t, 0.035]);
  rib.box([0, hy, 0], [0.035, hy + t, hz + t]);
  for (const sx of [-1, 1]) {
    const p = [];
    for (let i = 0; i <= 16; i++) { const a = i / 16 * TAU; p.push([sx * (0.06 + 0.055 * (1 - Math.cos(a))), 2 * hy + 0.04 + Math.sin(a) * 0.05, 0]); }
    rib.sweep(p, (v) => 0.012, { seg: 8, caps: false });
    rib.sweep([[0, 2 * hy + 0.02, 0], [sx * 0.05, 2 * hy + 0.01, 0.06], [sx * 0.08, 2 * hy - 0.02, 0.1]], 0.012, { seg: 6 });
  }
  rib.ellipsoid([0, 2 * hy + 0.035, 0], [0.03, 0.025, 0.03], { seg: 10, rings: 6 });
  const paper = glb.pbr('paint', TEX, pat, { rough: 1, normal: 0.3 }), ribbon = glb.pbr('ribbon', TEX, 'ribbon', { tint: lin(srgb(0xf2c84a)), rough: 1, metal: 0.3 });
  write(name, [[box, paper], [rib, ribbon]], glb);
}

// ── the candy-cane post of a gate: a striped cane 2.6 m tall, hooked at the top ──
function candycane() {
  const glb = glbOf();
  const cane = new Mesh();
  // a straight shaft 3 m tall (0.4 of it in the snow), then a hook curling over toward +x and down
  const p = [], R = 0.34, top = 2.65;
  for (let i = 0; i <= 40; i++) p.push([0, -0.4 + i / 40 * (top + 0.4), 0]);
  for (let i = 1; i <= 28; i++) { const a = i / 28 * Math.PI * 1.15; p.push([R - Math.cos(a) * R, top + Math.sin(a) * R, 0]); }
  cane.sweep(p, 0.11, { seg: 18, us: 1, vs: 14 });
  write('candycane', [[cane, glb.pbr('candy', TEX, 'candy', { rough: 1, normal: 0.2 })]], glb);
}


// ── the start gate: two log posts, a striped banner board between them, a wreath on each post ──
function wreath(mesh, c, r, ry = 0) {
  const f = mesh.nv;
  mesh.grid((u, v) => { const a = u * TAU, b = v * TAU, rr = r * 0.28 * (1 + 0.25 * Math.sin(a * 14) * Math.sin(b * 3)); return [Math.cos(a) * (r + Math.cos(b) * rr), Math.sin(a) * (r + Math.cos(b) * rr), Math.sin(b) * rr]; }, 40, 10, { us: 6, vs: 1, wrapU: true });
  mesh.xform(f, { ry, t: c });
}
function archStart() {
  const glb = glbOf();
  const logs = new Mesh(), board = new Mesh(), green = new Mesh(), red = new Mesh(), gold = new Mesh();
  const W = 22, H = 6.6;
  for (const sx of [-1, 1]) { logs.lathe([[0.26, -0.6], [0.25, H], [0.22, H + 0.25], [0.0, H + 0.3]], 16, { us: 1, vs: 3, at: [sx * W / 2, 0, 0] }); }
  { const f = board.nv; board.rbox([0, 0, 0], [W / 2 - 0.1, 0.55, 0.08], 0.03, { us: 6, vs: 1 }); board.xform(f, { t: [0, H - 0.7, 0] }); }
  for (const sx of [-1, 1]) wreath(green, [sx * W / 2, H - 1.9, 0.3], 0.5);
  for (const sx of [-1, 1]) for (let k = 0; k < 3; k++) red.ellipsoid([sx * (W / 2 - 0.25 + k * 0.25) * 1, H - 2.4 - k * 0.0, 0.45], [0.08, 0.08, 0.08], { seg: 10, rings: 6 });
  // a garland swag under the board with gold bells
  const sw = [];
  for (let i = 0; i <= 60; i++) { const t = i / 60; sw.push([(t - 0.5) * (W - 0.6), H - 1.35 - Math.sin(t * Math.PI * 4) ** 2 * 0.45, 0.15]); }
  green.sweep(sw, 0.13, { seg: 8, us: 1, vs: 30 });
  for (let k = 1; k < 8; k += 2) { const x = (k / 8 - 0.5) * (W - 0.6); gold.lathe([[0.0, -0.18], [0.12, -0.16], [0.13, -0.06], [0.09, 0.05], [0.04, 0.12], [0.0, 0.13]], 14, { at: [x, H - 1.95, 0.18] }); }
  const pine = glb.pbr("pine", TEX, "knit", { tint: lin(srgb(0x1f6a34)), rough: 1, normal: 1 });
  write("arch_start", [[logs, glb.pbr("logs", TEX, "logs", { rough: 1 })], [board, glb.pbr("banner", TEX, "candy", { rough: 1 })], [green, pine],
    [red, glb.pbr("berry", TEX, "plastic", { tint: lin(srgb(0xd01828)), rough: 1 })], [gold, glb.pbr("gold", TEX, "steel", { tint: lin(srgb(0xe8b84a)), rough: 0.6, metal: 1 })]], glb);
}

// ── the finish arch: candy-cane posts, a chequered banner, garland and bells ──
function archFinish() {
  const glb = glbOf();
  const posts = new Mesh(), board = new Mesh(), green = new Mesh(), gold = new Mesh();
  const W = 26, H = 7;
  for (const sx of [-1, 1]) posts.sweep([[sx * W / 2, -0.6, 0], [sx * W / 2, H + 0.2, 0]], 0.32, { seg: 16, vs: 12 });
  { const f = board.nv; board.box([0, 0, 0], [W / 2 - 0.2, 0.7, 0.06], { us: 1, vs: 1 }); board.xform(f, { t: [0, H - 0.8, 0] }); }
  const sw = [];
  for (let i = 0; i <= 80; i++) { const t = i / 80; sw.push([(t - 0.5) * (W - 0.8), H - 1.6 - Math.sin(t * Math.PI * 5) ** 2 * 0.5, 0.12]); }
  green.sweep(sw, 0.15, { seg: 8, vs: 40 });
  for (const sx of [-1, 1]) wreath(green, [sx * W / 2, H - 2.6, 0.45], 0.6);
  for (let k = 1; k < 10; k += 2) { const x = (k / 10 - 0.5) * (W - 0.8); gold.lathe([[0.0, -0.22], [0.15, -0.2], [0.16, -0.07], [0.11, 0.06], [0.05, 0.15], [0.0, 0.16]], 14, { at: [x, H - 2.2, 0.18] }); }
  const pine = glb.pbr("pine", TEX, "knit", { tint: lin(srgb(0x1f6a34)), rough: 1, normal: 1 });
  write("arch_finish", [[posts, glb.pbr("candy", TEX, "candy", { rough: 1 })], [board, glb.pbr("checker", TEX, "checker", { rough: 1 })], [green, pine],
    [gold, glb.pbr("gold", TEX, "steel", { tint: lin(srgb(0xe8b84a)), rough: 0.6, metal: 1 })]], glb);
}

// ── a log cabin with a deep snowy roof, glowing windows, a chimney and a string of coloured lights ──
function cabin() {
  const glb = glbOf();
  const logs = new Mesh(), roof = new Mesh(), stone = new Mesh(), win = new Mesh(), frame = new Mesh(), bulbs = [new Mesh(), new Mesh(), new Mesh(), new Mesh()], door = new Mesh(), green = new Mesh();
  const W = 7, D = 5.5, H = 3.0;
  // walls of stacked round logs, their ends crossing at the corners
  for (let k = 0; k < 11; k++) {
    const y = 0.15 + k * 0.27;
    for (const [ax, len, off] of [[0, W + 0.6, D / 2], [0, W + 0.6, -D / 2], [1, D + 0.6, W / 2], [1, D + 0.6, -W / 2]]) {
      const shift = (k % 2) * 0.0, f = logs.nv;
      logs.sweep([[-len / 2, 0, 0], [len / 2, 0, 0]], 0.15, { seg: 10, vs: 1, us: 1 });
      logs.xform(f, { ry: ax ? Math.PI / 2 : 0, t: ax ? [off, y + (ax ? 0.135 : 0) + shift, 0] : [0, y, off] });
    }
  }
  // the gables: logs stepping in to the ridge
  for (let k = 0; k < 7; k++) {
    const y = 0.15 + 11 * 0.27 + k * 0.27, len = D * (1 - k / 7);
    for (const sx of [-1, 1]) { const f = logs.nv; logs.sweep([[0, 0, -len / 2], [0, 0, len / 2]], 0.15, { seg: 10 }); logs.xform(f, { t: [sx * W / 2, y, 0] }); }
  }
  const ridge = 0.15 + 18 * 0.27 + 0.2, eave = H + 0.1;
  // the roof: two thick slabs of snow over the planks, rounded at the edges, hanging over the eaves
  for (const sz of [-1, 1]) {
    const f = roof.nv;
    const slope = Math.atan2(ridge - eave, D / 2 + 0.6), len = Math.hypot(ridge - eave, D / 2 + 0.6);
    roof.rbox([0, 0, 0], [W / 2 + 0.9, 0.28, len / 2 + 0.15], 0.1, { seg: 28, rings: 16, us: 4, vs: 2 });
    roof.xform(f, { rx: sz * slope, t: [0, (ridge + eave) / 2 + 0.15, sz * (D / 2 + 0.6) / 2] });
  }
  // the chimney: stone with a cap of snow
  stone.rbox([W / 2 - 1.4, ridge + 0.2, -0.9], [0.45, 1.3, 0.45], 0.05, { us: 2, vs: 3 });
  roof.ellipsoid([W / 2 - 1.4, ridge + 1.55, -0.9], [0.55, 0.16, 0.55], { seg: 16, rings: 8 });
  // windows: warm glass behind frames with a cross; the door between them
  for (const x of [-2.2, 2.2]) {
    win.box([x, 1.6, D / 2 + 0.12], [0.6, 0.55, 0.02]);
    frame.box([x, 1.6, D / 2 + 0.16], [0.68, 0.05, 0.04]); frame.box([x, 1.6, D / 2 + 0.16], [0.05, 0.6, 0.04]);
    frame.box([x, 2.18, D / 2 + 0.16], [0.7, 0.05, 0.05]); frame.box([x, 1.02, D / 2 + 0.16], [0.7, 0.07, 0.08]);
    roof.rbox([x, 1.12, D / 2 + 0.26], [0.72, 0.07, 0.1], 0.03);
  }
  door.rbox([0, 1.05, D / 2 + 0.12], [0.55, 1.05, 0.06], 0.02, { vs: 2 });
  wreath(green, [0, 1.75, D / 2 + 0.22], 0.28);
  // the string of lights along the front eave, sagging between hooks
  const cols = [0xff3040, 0x30c050, 0xffc020, 0x3080ff];
  for (let k = 0; k < 28; k++) { const t = k / 27, x = (t - 0.5) * (W + 1.4), y = eave - 0.05 - Math.sin((t * 7 % 1) * Math.PI) * 0.18; bulbs[k % 4].ellipsoid([x, y, D / 2 + 0.95], [0.05, 0.08, 0.05], { seg: 8, rings: 6 }); }
  const em = (c, k) => glb.pbr("bulb", TEX, "plastic", { tint: lin(srgb(c)), rough: 0.4, emissive: lin(srgb(c)).map((x) => x * k) });
  write("cabin", [[logs, glb.pbr("logs", TEX, "logs", { rough: 1 })], [roof, glb.pbr("snow", TEX, "snowball", { rough: 1 })], [stone, glb.pbr("stone", TEX, "felt", { tint: lin(srgb(0x8a8680)), rough: 1, normal: 2 })],
    [win, glb.pbr("window", TEX, "plastic", { tint: lin(srgb(0xffc870)), rough: 0.3, emissive: lin(srgb(0xffb050)).map((x) => x * 3) })], [frame, glb.pbr("trim", TEX, "wood", { tint: lin(srgb(0xf0e8d8)), rough: 1 })],
    [door, glb.pbr("door", TEX, "wood", { tint: lin(srgb(0xb02a28)), rough: 1 })], [green, glb.pbr("pine", TEX, "knit", { tint: lin(srgb(0x1f6a34)), rough: 1 })],
    ...bulbs.map((b, k) => [b, em(cols[k], 6)])], glb);
}

// ── a lantern post: dark iron, a warm glass lamp, a red bow ──
function lantern() {
  const glb = glbOf();
  const iron = new Mesh(), glass = new Mesh(), bow = new Mesh();
  iron.lathe([[0.16, -0.4], [0.16, 0.05], [0.1, 0.12], [0.05, 0.2], [0.045, 2.3], [0.07, 2.35], [0.0, 2.36]], 12, { vs: 3 });
  iron.sweep([[0, 2.3, 0], [0.15, 2.45, 0], [0.4, 2.45, 0], [0.45, 2.38, 0]], 0.025, { seg: 6 });
  iron.lathe([[0.0, 2.02], [0.16, 2.06], [0.17, 2.1], [0.02, 2.3], [0.0, 2.32]].map(([r, y]) => [r, y - 0.05 + 0.0]), 8, { at: [0.45, 0, 0] });
  glass.lathe([[0.0, 1.62], [0.11, 1.64], [0.13, 1.8], [0.11, 1.98], [0.0, 2.0]], 8, { at: [0.45, 0.0, 0] });
  iron.lathe([[0.0, 1.55], [0.15, 1.57], [0.13, 1.64], [0.0, 1.65]], 8, { at: [0.45, 0, 0] });
  for (const sx of [-1, 1]) bow.ellipsoid([sx * 0.08, 1.45, 0.07], [0.08, 0.05, 0.03], { seg: 10, rings: 6 });
  write("lantern", [[iron, glb.pbr("iron", TEX, "steel", { tint: lin(srgb(0x2a2a30)), rough: 0.6, metal: 1 })], [glass, glb.pbr("lamp", TEX, "plastic", { tint: lin(srgb(0xffd890)), rough: 0.2, emissive: lin(srgb(0xffb050)).map((x) => x * 8) })],
    [bow, glb.pbr("bow", TEX, "ribbon", { tint: lin(srgb(0xd01828)), rough: 1 })]], glb);
}

// ── a split-rail fence section, 4 m ──
function fence() {
  const glb = glbOf();
  const wood = new Mesh(), cap = new Mesh();
  for (const x of [-2, 2]) { wood.lathe([[0.08, -0.4], [0.08, 1.2], [0.0, 1.22]], 8, { at: [x, 0, 0], vs: 2 }); cap.ellipsoid([x, 1.24, 0], [0.1, 0.05, 0.1], { seg: 10, rings: 6 }); }
  for (const y of [0.45, 0.95]) { const f = wood.nv; wood.sweep([[-2.15, 0, 0], [2.15, 0, 0]], 0.06, { seg: 8, vs: 4 }); wood.xform(f, { t: [0, y, 0] }); cap.rbox([0, y + 0.06, 0], [2.0, 0.025, 0.05], 0.02); }
  write("fence", [[wood, glb.pbr("logs", TEX, "logs", { rough: 1 })], [cap, glb.pbr("snow", TEX, "snowball", { rough: 1 })]], glb);
}

// ── ornaments and lights for the big tree at the finish (sized for fir.glb scaled by 1.6) ──
function treeDress() {
  const glb = glbOf();
  const star = new Mesh(), balls = [new Mesh(), new Mesh(), new Mesh()], lights = [new Mesh(), new Mesh()];
  const top = 26.5, base = 3, rBase = 6.2;
  const rAt = (y) => Math.max(0.3, rBase * (1 - (y - base) / (top - base)) * 0.95);
  const r = L_rng(7);
  for (let k = 0; k < 90; k++) { const y = base + r() * (top - base - 2), a = r() * TAU, rr = rAt(y) * (0.82 + r() * 0.15); balls[k % 3].ellipsoid([Math.sin(a) * rr, y, Math.cos(a) * rr], [0.22, 0.22, 0.22], { seg: 12, rings: 8 }); }
  for (let k = 0; k < 240; k++) { const t = k / 240, y = base + t * (top - base - 1.5), a = t * TAU * 9, rr = rAt(y) * 0.92; lights[k % 2].ellipsoid([Math.sin(a) * rr, y, Math.cos(a) * rr], [0.07, 0.1, 0.07], { seg: 6, rings: 4 }); }
  // a five-point star on top
  const pts = [];
  for (let k = 0; k < 10; k++) { const a = k / 10 * TAU, rr = k % 2 ? 0.45 : 1.1; pts.push([Math.sin(a) * rr, Math.cos(a) * rr]); }
  for (let k = 0; k < 10; k++) {
    const a = pts[k], b = pts[(k + 1) % 10];
    for (const sz of [-1, 1]) { const c = star.vert([0, top + 1.1, sz * 0.22], [0.5, 0.5], [0, 0, sz]), p = star.vert([a[0], top + 1.1 + a[1], 0], [0, 0], [0, 0, sz]), q = star.vert([b[0], top + 1.1 + b[1], 0], [1, 0], [0, 0, sz]); sz > 0 ? star.tri(c, p, q) : star.tri(c, q, p); }
  }
  const ball = (c) => glb.pbr("ornament", TEX, "plastic", { tint: lin(srgb(c)), rough: 0.25, metal: 0.6 });
  const em = (c, k) => glb.pbr("bulb", TEX, "plastic", { tint: lin(srgb(c)), rough: 0.4, emissive: lin(srgb(c)).map((x) => x * k) });
  write("tree_dress", [[star, glb.pbr("star", TEX, "steel", { tint: lin(srgb(0xffd040)), rough: 0.3, metal: 1, emissive: lin(srgb(0xffc030)).map((x) => x * 4) })],
    [balls[0], ball(0xd81830)], [balls[1], ball(0xe8b030)], [balls[2], ball(0x2860d8)], [lights[0], em(0xfff0c0, 7)], [lights[1], em(0xff6040, 6)]], glb);
}
// ── the podium: three blocks of packed snow, gold, silver and bronze bands round their tops ──
function podium() {
  const glb = glbOf();
  const snow = new Mesh(), blocks = [new Mesh(), new Mesh(), new Mesh()], carpet = new Mesh(), stars = new Mesh();
  const B = [[0, 1.2], [-2.2, 0.85], [2.2, 0.55]];
  // three painted wooden blocks (gold, silver, bronze), a cap of snow on each, a star on the front of each
  B.forEach(([x, h], k) => {
    blocks[k].rbox([x, h / 2 - 0.25, 0], [1.05, h / 2 + 0.25, 0.85], 0.06, { seg: 28, rings: 16, us: 2, vs: 1 });
    snow.rbox([x, h + 0.02, 0], [1.08, 0.06, 0.88], 0.05, { seg: 24, rings: 12 });
    const pts = [];
    for (let i = 0; i < 10; i++) { const a = i / 10 * TAU, rr = i % 2 ? 0.12 : 0.28; pts.push([x + Math.sin(a) * rr, h * 0.5 + Math.cos(a) * rr]); }
    for (let i = 0; i < 10; i++) { const c = stars.vert([x, h * 0.5, 0.87], [0.5, 0.5], [0, 0, 1]), p = stars.vert([pts[i][0], pts[i][1], 0.87], [0, 0], [0, 0, 1]), q = stars.vert([pts[(i + 1) % 10][0], pts[(i + 1) % 10][1], 0.87], [1, 0], [0, 0, 1]); stars.tri(c, q, p); }
  });
  // a red carpet in front, a hand above the snow
  carpet.rbox([0, 0.06, 2.2], [3.6, 0.05, 1.3], 0.02, { seg: 20, rings: 8, us: 4, vs: 2 });
  const metal = (c, n) => glb.pbr(n, TEX, null, { tint: lin(srgb(c)), rough: 0.45, metal: 0.1 }); /* glossy paint: reads gold, silver, bronze against the snow */
  write("podium", [[blocks[0], metal(0xd08800, "gold")], [blocks[1], metal(0x6f82a6, "silver")], [blocks[2], metal(0x9a3c10, "bronze")], [snow, glb.pbr("snow", TEX, "snowball", { rough: 1 })],
    [carpet, glb.pbr("carpet", TEX, "felt", { tint: lin(srgb(0xc81828)), rough: 1 })], [stars, glb.pbr("star", TEX, "plastic", { tint: [1, 1, 1], rough: 0.4 })]], glb);
}

// ── a dress for a small fir by the course (fir.glb at scale 1, drawn at about a third): glass balls, a spiral of
// coloured bulbs, a gold star. Light: the game instances it on every dressed fir ──
function firDress() {
  const glb = glbOf();
  const star = new Mesh(), balls = [new Mesh(), new Mesh(), new Mesh(), new Mesh()], lights = [new Mesh(), new Mesh(), new Mesh(), new Mesh()];
  const top = 17.2, base = 2.2, rBase = 4.3;
  const rAt = (y) => Math.max(0.25, rBase * (1 - (y - base) / (top - base)));
  const r = L_rng(11);
  for (let k = 0; k < 34; k++) { const y = base + 0.8 + r() * (top - base - 3.2), a = r() * TAU, rr = rAt(y) * (0.9 + r() * 0.1); balls[k % 4].ellipsoid([Math.sin(a) * rr, y - 0.3, Math.cos(a) * rr], [0.42, 0.42, 0.42], { seg: 10, rings: 6 }); }
  for (let k = 0; k < 110; k++) { const t = k / 110, y = base + 0.5 + t * (top - base - 1.5), a = t * TAU * 6, rr = rAt(y) * 0.98; lights[k % 4].ellipsoid([Math.sin(a) * rr, y, Math.cos(a) * rr], [0.17, 0.24, 0.17], { seg: 5, rings: 3 }); }
  const pts = [];
  for (let k = 0; k < 10; k++) { const a = k / 10 * TAU, rr = k % 2 ? 0.55 : 1.4; pts.push([Math.sin(a) * rr, Math.cos(a) * rr]); }
  for (let k = 0; k < 10; k++) {
    const a = pts[k], b = pts[(k + 1) % 10];
    for (const sz of [-1, 1]) { const c = star.vert([0, top + 1.3, sz * 0.3], [0.5, 0.5], [0, 0, sz]), p = star.vert([a[0], top + 1.3 + a[1], 0], [0, 0], [0, 0, sz]), q = star.vert([b[0], top + 1.3 + b[1], 0], [1, 0], [0, 0, sz]); sz > 0 ? star.tri(c, p, q) : star.tri(c, q, p); }
  }
  const ball = (c) => glb.pbr('ornament', TEX, 'plastic', { tint: lin(srgb(c)), rough: 0.2, metal: 0.5 });
  const em = (c, k) => glb.pbr('bulb', TEX, null, { tint: lin(srgb(c)), rough: 0.4, metal: 0, emissive: lin(srgb(c)).map((x) => x * k) });
  write('fir_dress', [[star, glb.pbr('star', TEX, null, { tint: lin(srgb(0xffd040)), rough: 0.3, metal: 0.6, emissive: lin(srgb(0xffc030)).map((x) => x * 5) })],
    [balls[0], ball(0xe0182e)], [balls[1], ball(0xf2b62a)], [balls[2], ball(0x2a6ae8)], [balls[3], ball(0xd02aa8)],
    [lights[0], em(0xff3a3a, 9)], [lights[1], em(0x3ae070, 9)], [lights[2], em(0xffd040, 9)], [lights[3], em(0x40a0ff, 9)]], glb);
}

// ── an arch of lights over the course: candy-striped posts 20 m apart (the game stretches it across the lane), a
// garland arc hung with coloured bulbs, a gold star in the middle, red bows on the posts ──
function archLights() {
  const glb = glbOf();
  const posts = new Mesh(), green = new Mesh(), bulbs = [new Mesh(), new Mesh(), new Mesh(), new Mesh()], gold = new Mesh(), bow = new Mesh();
  const HW = 10, H = 5.6, RISE = 1.4;
  for (const sx of [-1, 1]) posts.sweep([[sx * HW, -0.5, 0], [sx * HW, H + 0.1, 0]], 0.2, { seg: 14, vs: 10 });
  const arc = (t) => { const x = (t - 0.5) * 2 * HW; return [x, H + RISE * (1 - (x / HW) ** 2), 0]; };
  const P = [];
  for (let i = 0; i <= 80; i++) P.push(arc(i / 80));
  green.sweep(P, 0.2, { seg: 8, vs: 40 });
  for (let i = 1; i < 44; i++) { const p = arc(i / 44); bulbs[i % 4].ellipsoid([p[0], p[1] - 0.3, 0.05], [0.1, 0.15, 0.1], { seg: 6, rings: 4 }); }
  // the star
  const top = arc(0.5), pts = [];
  for (let k = 0; k < 10; k++) { const a = k / 10 * TAU, rr = k % 2 ? 0.28 : 0.7; pts.push([Math.sin(a) * rr, Math.cos(a) * rr]); }
  for (let k = 0; k < 10; k++) {
    const a = pts[k], b = pts[(k + 1) % 10];
    for (const sz of [-1, 1]) { const c = gold.vert([0, top[1] + 0.75, sz * 0.18], [0.5, 0.5], [0, 0, sz]), p = gold.vert([a[0], top[1] + 0.75 + a[1], 0], [0, 0], [0, 0, sz]), q = gold.vert([b[0], top[1] + 0.75 + b[1], 0], [1, 0], [0, 0, sz]); sz > 0 ? gold.tri(c, p, q) : gold.tri(c, q, p); }
  }
  for (const sx of [-1, 1]) for (const sz of [-1, 1]) { bow.ellipsoid([sx * HW + sz * 0.28, H - 0.5, 0.2], [0.28, 0.18, 0.08], { seg: 10, rings: 6 }); }
  for (const sx of [-1, 1]) bow.sweep([[sx * HW, H - 0.55, 0.22], [sx * HW + 0.12, H - 1.2, 0.24]], 0.05, { seg: 5 });
  const em = (c, k) => glb.pbr('bulb', TEX, null, { tint: lin(srgb(c)), rough: 0.4, metal: 0, emissive: lin(srgb(c)).map((x) => x * k) });
  write('arch_lights', [[posts, glb.pbr('candy', TEX, 'candy', { rough: 1 })], [green, glb.pbr('pine', TEX, 'knit', { tint: lin(srgb(0x1f7a3a)), rough: 1, normal: 1 })],
    [bulbs[0], em(0xff3040, 10)], [bulbs[1], em(0x30e060, 10)], [bulbs[2], em(0xffc830, 10)], [bulbs[3], em(0x40a0ff, 10)],
    [gold, glb.pbr('star', TEX, null, { tint: lin(srgb(0xffd040)), rough: 0.3, metal: 0.6, emissive: lin(srgb(0xffc030)).map((x) => x * 6) })],
    [bow, glb.pbr('bow', TEX, 'ribbon', { tint: lin(srgb(0xd8182a)), rough: 1 })]], glb);
}

// ── a lantern arch (Lantern Ridge): two dark posts, a rope sagging between them, round paper lanterns glowing pink,
// gold and peach, warm little bulbs along the rope ──
function archLanterns() {
  const glb = glbOf();
  const posts = new Mesh(), rope = new Mesh(), lans = [new Mesh(), new Mesh(), new Mesh()], caps = new Mesh(), bulbs = new Mesh();
  const HW = 10, H = 6.6, SAG = 0.9;
  for (const sx of [-1, 1]) { posts.lathe([[0.18, -0.5], [0.17, H], [0.22, H + 0.1], [0.0, H + 0.2]], 12, { at: [sx * HW, 0, 0], vs: 3 }); }
  const at = (t) => { const x = (t - 0.5) * 2 * HW; return [x, H - 0.1 - SAG * (1 - (x / HW) ** 2), 0]; };
  const P = [];
  for (let i = 0; i <= 60; i++) P.push(at(i / 60));
  rope.sweep(P, 0.035, { seg: 6, vs: 30 });
  for (let k = 0; k < 7; k++) {
    const p = at((k + 1) / 8), y = p[1] - 0.6 - (k % 2) * 0.25;
    rope.sweep([[p[0], p[1], 0], [p[0], y + 0.42, 0]], 0.015, { seg: 4 });
    lans[k % 3].lathe([[0.0, -0.4], [0.2, -0.36], [0.33, -0.22], [0.37, 0], [0.33, 0.22], [0.2, 0.36], [0.0, 0.4]], 14, { at: [p[0], y, 0] });
    caps.lathe([[0.0, 0.36], [0.14, 0.36], [0.13, 0.45], [0.0, 0.46]], 10, { at: [p[0], y, 0] });
    caps.lathe([[0.0, -0.46], [0.13, -0.45], [0.14, -0.36], [0.0, -0.36]], 10, { at: [p[0], y, 0] });
  }
  for (let i = 1; i < 40; i++) { const p = at(i / 40); bulbs.ellipsoid([p[0], p[1] - 0.12, 0], [0.07, 0.1, 0.07], { seg: 5, rings: 3 }); }
  const lan = (c, k) => glb.pbr('lantern', TEX, 'paper', { tint: lin(srgb(c)), rough: 0.7, metal: 0, emissive: lin(srgb(c)).map((x) => x * k) });
  write('arch_lanterns', [[posts, glb.pbr('logs', TEX, 'logs', { rough: 1 })], [rope, glb.pbr('rope', TEX, 'rope', { rough: 1 })],
    [lans[0], lan(0xff5a9a, 7)], [lans[1], lan(0xffc040, 7)], [lans[2], lan(0xff8a50, 7)], [caps, glb.pbr('iron', TEX, null, { tint: lin(srgb(0x2a2228)), rough: 0.6, metal: 0.5 })],
    [bulbs, glb.pbr('bulb', TEX, null, { tint: lin(srgb(0xfff0c0)), rough: 0.4, metal: 0, emissive: lin(srgb(0xffe0a0)).map((x) => x * 9) })]], glb);
}

// ── a gingerbread house: baked walls, a roof thick with icing and drips, gumdrops along the ridge and the eaves,
// peppermint windows glowing warm, a door between two candy canes ──
function gingerbread() {
  const glb = glbOf();
  const walls = new Mesh(), icing = new Mesh(), gum = [new Mesh(), new Mesh(), new Mesh(), new Mesh()], win = new Mesh(), mint = new Mesh(), door = new Mesh(), cane = new Mesh();
  const W = 5, D = 4, H = 2.4, RIDGE = 4.4;
  walls.rbox([0, H / 2, 0], [W / 2, H / 2, D / 2], 0.05, { us: 3, vs: 2 });
  // the gables: a prism of gingerbread
  for (const sx of [-1, 1]) {
    const x = sx * W / 2 * 0.999, a = walls.vert([x, H, -D / 2], [0, 0], [sx, 0, 0]), b = walls.vert([x, H, D / 2], [1, 0], [sx, 0, 0]), c = walls.vert([x, RIDGE, 0], [0.5, 1], [sx, 0, 0]);
    sx > 0 ? walls.tri(a, c, b) : walls.tri(a, b, c);
  }
  const slope = Math.atan2(RIDGE - H, D / 2), len = Math.hypot(RIDGE - H, D / 2);
  for (const sz of [-1, 1]) {
    const f = icing.nv;
    icing.rbox([0, 0, 0], [W / 2 + 0.45, 0.16, len / 2 + 0.3], 0.08, { seg: 24, rings: 12, us: 3, vs: 2 });
    icing.xform(f, { rx: sz * slope, t: [0, (RIDGE + H) / 2 + 0.12, sz * D / 4] });
    // drips along the eave
    for (let k = 0; k < 18; k++) { const x = (k / 17 - 0.5) * (W + 0.7), l = 0.15 + ((k * 7) % 5) * 0.05; icing.ellipsoid([x, H - 0.02 - l * 0.4, sz * (D / 2 + 0.45)], [0.11, l, 0.08], { seg: 8, rings: 6 }); }
    for (let k = 0; k < 9; k++) { const x = (k / 8 - 0.5) * (W + 0.4); gum[k % 4].ellipsoid([x, H + 0.2, sz * (D / 2 + 0.38)], [0.17, 0.15, 0.17], { seg: 10, rings: 6 }); }
  }
  for (let k = 0; k < 7; k++) { const x = (k / 6 - 0.5) * W; gum[(k + 1) % 4].ellipsoid([x, RIDGE + 0.32, 0], [0.22, 0.2, 0.22], { seg: 10, rings: 6 }); }
  // icing piped along the corners and round the walls
  for (const sx of [-1, 1]) for (const sz of [-1, 1]) icing.sweep([[sx * W / 2, 0.05, sz * D / 2], [sx * W / 2, H, sz * D / 2]], 0.07, { seg: 8, vs: 6 });
  for (const sz of [-1, 1]) { const P = []; for (let i = 0; i <= 40; i++) { const x = (i / 40 - 0.5) * W; P.push([x, 0.9 + 0.08 * Math.sin(i * 1.2), sz * (D / 2 + 0.03)]); } icing.sweep(P, 0.05, { seg: 6 }); }
  // the windows (front, either side of the door) with an icing frame, a peppermint above each
  for (const x of [-1.55, 1.55]) {
    win.rbox([x, 1.45, D / 2 + 0.02], [0.42, 0.42, 0.04], 0.03);
    icing.sweep([[x - 0.48, 1.0, D / 2 + 0.06], [x - 0.48, 1.9, D / 2 + 0.06], [x + 0.48, 1.9, D / 2 + 0.06], [x + 0.48, 1.0, D / 2 + 0.06], [x - 0.48, 1.0, D / 2 + 0.06]], 0.05, { seg: 6 });
    icing.sweep([[x, 1.05, D / 2 + 0.07], [x, 1.85, D / 2 + 0.07]], 0.03, { seg: 5 }); icing.sweep([[x - 0.42, 1.45, D / 2 + 0.07], [x + 0.42, 1.45, D / 2 + 0.07]], 0.03, { seg: 5 });
  }
  for (const x of [-1.55, 1.55, 0]) { const f = mint.nv; mint.lathe([[0.0, -0.05], [0.24, -0.04], [0.27, 0], [0.24, 0.04], [0.0, 0.05]], 24, { us: 3 }); mint.xform(f, { rx: Math.PI / 2, t: [x, x === 0 ? 3.25 : 2.2, D / 2 + 0.1] }); }
  door.rbox([0, 0.85, D / 2 + 0.03], [0.48, 0.85, 0.05], 0.03, { vs: 2 });
  icing.sweep([[-0.55, 0.02, D / 2 + 0.08], [-0.55, 1.75, D / 2 + 0.08], [0.55, 1.75, D / 2 + 0.08], [0.55, 0.02, D / 2 + 0.08]], 0.05, { seg: 6 });
  // candy canes either side of the door
  for (const sx of [-1, 1]) {
    const p = [], R = 0.18, top = 1.7;
    for (let i = 0; i <= 12; i++) p.push([sx * 0.85, -0.3 + i / 12 * (top + 0.3), D / 2 + 0.3]);
    for (let i = 1; i <= 14; i++) { const a = i / 14 * Math.PI * 1.15; p.push([sx * 0.85 - sx * (R - Math.cos(a) * R), top + Math.sin(a) * R, D / 2 + 0.3]); }
    cane.sweep(p, 0.06, { seg: 10, vs: 8 });
  }
  const gumM = (c) => glb.pbr('gumdrop', TEX, 'plastic', { tint: lin(srgb(c)), rough: 0.35, metal: 0 });
  write('gingerbread', [[walls, glb.pbr('ginger', TEX, 'ginger', { rough: 1 })], [icing, glb.pbr('icing', TEX, 'icing', { rough: 1 })],
    [gum[0], gumM(0xe8202c)], [gum[1], gumM(0x28b84a)], [gum[2], gumM(0xf5c21b)], [gum[3], gumM(0xd040c0)],
    [win, glb.pbr('window', TEX, null, { tint: lin(srgb(0xffc870)), rough: 0.3, metal: 0, emissive: lin(srgb(0xffb050)).map((x) => x * 4) })],
    [mint, glb.pbr('candy', TEX, 'candy', { rough: 1 })], [door, glb.pbr('door', TEX, 'wood', { tint: lin(srgb(0xc03028)), rough: 1 })], [cane, glb.pbr('candy', TEX, 'candy', { rough: 1 })]], glb);
}

// ── a cheering kid for the crowd at the finish (light: the game instances many): a puffy coat ("paint", coloured
// per kid), a knit hat and mittens ("hat"), skin ("skin"), arms up, a round face with big eyes, rosy cheeks and an open
// smile, facing +z ──
function crowdKid() {
  const glb = glbOf();
  const coat = new Mesh(), hat = new Mesh(), skin = new Mesh(), dark = new Mesh(), white = new Mesh(), pink = new Mesh(), pants = new Mesh(), mouth = new Mesh();
  for (const sx of [-1, 1]) { dark.ellipsoid([sx * 0.09, 0.07, 0.03], [0.075, 0.07, 0.12], { seg: 10, rings: 6 }); pants.sweep([[sx * 0.09, 0.1, 0], [sx * 0.09, 0.45, 0]], 0.075, { seg: 8 }); }
  coat.lathe([[0.0, 0.38], [0.2, 0.4], [0.25, 0.5], [0.26, 0.62], [0.25, 0.74], [0.22, 0.84], [0.12, 0.9], [0.0, 0.91]], 16);
  // puffy channels
  for (const y of [0.52, 0.66, 0.79]) { const f = coat.nv; coat.lathe([[0.0, -0.02], [0.262 - Math.abs(y - 0.64) * 0.15, -0.015], [0.27 - Math.abs(y - 0.64) * 0.15, 0], [0.262 - Math.abs(y - 0.64) * 0.15, 0.015], [0.0, 0.02]], 16); coat.xform(f, { t: [0, y, 0] }); }
  for (const sx of [-1, 1]) {
    coat.sweep([[sx * 0.2, 0.8, 0], [sx * 0.33, 1.02, 0.02], [sx * 0.4, 1.25, 0.04]], (t) => 0.08 - t * 0.015, { seg: 8 });
    hat.ellipsoid([sx * 0.41, 1.32, 0.05], [0.07, 0.085, 0.06], { seg: 8, rings: 6 });
  }
  // the scarf
  hat.grid((u, v) => { const a = u * TAU, rr = 0.15 + 0.035 * Math.cos(v * TAU); return [Math.sin(a) * rr, 0.92 + Math.sin(v * TAU) * 0.035, Math.cos(a) * rr]; }, 16, 6, { wrapU: true });
  { const f = hat.nv; hat.rbox([0, 0, 0], [0.05, 0.13, 0.02], 0.01); hat.xform(f, { rz: 0.15, t: [0.07, 0.8, 0.2] }); }
  // the head: big and round
  skin.ellipsoid([0, 1.13, 0], [0.2, 0.2, 0.19], { seg: 18, rings: 12 });
  // the hat and its bobble
  hat.lathe([[0.205, 0], [0.21, 0.06], [0.19, 0.14], [0.13, 0.21], [0.0, 0.24]], 16, { at: [0, 1.17, -0.01] });
  white.ellipsoid([0, 1.43, -0.01], [0.06, 0.06, 0.06], { seg: 8, rings: 6 });
  white.lathe([[0.215, -0.04], [0.22, 0.0], [0.215, 0.05], [0.0, 0.05]].map(([r, y]) => [r, y]), 16, { at: [0, 1.19, -0.01] });
  // the face: big eyes with a shine, rosy cheeks, an open smile
  for (const sx of [-1, 1]) {
    dark.ellipsoid([sx * 0.068, 1.135, 0.168], [0.034, 0.045, 0.02], { seg: 8, rings: 6 });
    white.ellipsoid([sx * 0.068 + 0.012, 1.152, 0.184], [0.011, 0.011, 0.006], { seg: 5, rings: 3 });
    pink.ellipsoid([sx * 0.115, 1.075, 0.145], [0.045, 0.03, 0.02], { seg: 8, rings: 5 });
  }
  { const P = []; for (let i = 0; i <= 10; i++) { const a = Math.PI * (0.15 + 0.7 * i / 10); P.push([Math.cos(a) * 0.065, 1.06 - Math.sin(a) * 0.04, 0.183 - Math.abs(Math.cos(a)) * 0.012]); } mouth.sweep(P, 0.014, { seg: 6 }); }
  write('crowd_kid', [[coat, glb.pbr('paint', TEX, 'felt', { rough: 1 })], [hat, glb.pbr('hat', TEX, 'knit', { rough: 1, normal: 0.5 })], [skin, glb.pbr('skin', TEX, null, { rough: 0.7, metal: 0 })],
    [dark, glb.pbr('dark', TEX, null, { tint: [0.02, 0.018, 0.02], rough: 0.4, metal: 0 })], [white, glb.pbr('white', TEX, null, { tint: [0.95, 0.95, 0.95], rough: 0.8, metal: 0 })],
    [pink, glb.pbr('blush', TEX, null, { tint: lin(srgb(0xf07890)), rough: 0.8, metal: 0 })], [pants, glb.pbr('pants', TEX, 'felt', { tint: lin(srgb(0x283a6a)), rough: 1 })],
    [mouth, glb.pbr('mouth', TEX, null, { tint: lin(srgb(0x7a1820)), rough: 0.6, metal: 0 })]], glb);
}

// ── the winner's trophy: a gold cup with two handles on a dark wooden plinth ──
function trophy() {
  const glb = glbOf();
  const cup = new Mesh(), wood = new Mesh();
  wood.rbox([0, 0.12, 0], [0.22, 0.12, 0.22], 0.02);
  cup.lathe([[0.0, 0.24], [0.12, 0.25], [0.1, 0.29], [0.04, 0.34], [0.035, 0.46], [0.08, 0.5], [0.16, 0.56], [0.22, 0.7], [0.24, 0.84], [0.22, 0.86], [0.0, 0.8]], 28);
  for (const sx of [-1, 1]) cup.sweep([[sx * 0.2, 0.8, 0], [sx * 0.34, 0.8, 0], [sx * 0.34, 0.66, 0], [sx * 0.18, 0.6, 0]], 0.022, { seg: 8 });
  write('trophy', [[cup, glb.pbr('gold', TEX, null, { tint: lin(srgb(0xffc838)), rough: 0.38, metal: 1, emissive: lin(srgb(0xa06808)) })], [wood, glb.pbr('wood', TEX, 'wood', { tint: lin(srgb(0x5a3018)), rough: 1 })]], glb);
}

// ── bunting: a sagging line of triangle flags in red, green, gold and white, 12 m between its ends ──
function bunting() {
  const glb = glbOf();
  const line = new Mesh(), flags = [new Mesh(), new Mesh(), new Mesh(), new Mesh()];
  const L = 12, SAG = 0.8, at = (t) => [(t - 0.5) * L, -SAG * 4 * t * (1 - t), 0];
  const P = [];
  for (let i = 0; i <= 40; i++) P.push(at(i / 40));
  line.sweep(P, 0.02, { seg: 5 });
  for (let k = 0; k < 18; k++) {
    const a = at((k + 0.5) / 18), b = at((k + 1.3) / 18), m = flags[k % 4];
    const tip = [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2 - 0.55, 0];
    for (const sz of [-1, 1]) { const i0 = m.vert([a[0], a[1], sz * 0.005], [0, 0], [0, 0, sz]), i1 = m.vert([b[0], b[1], sz * 0.005], [1, 0], [0, 0, sz]), i2 = m.vert(tip.map((v, i) => (i === 2 ? sz * 0.005 : v)), [0.5, 1], [0, 0, sz]); sz > 0 ? m.tri(i0, i2, i1) : m.tri(i0, i1, i2); }
  }
  const fl = (c) => glb.pbr('flag', TEX, 'felt', { tint: lin(srgb(c)), rough: 1, doubleSided: true });
  write('bunting', [[line, glb.pbr('rope', TEX, 'rope', { rough: 1 })], [flags[0], fl(0xe0202c)], [flags[1], fl(0x22a84a)], [flags[2], fl(0xf5c21b)], [flags[3], fl(0xf6f2ea)]], glb);
}
function L_rng(seed) { let s = seed >>> 0; return () => { s = (s + 0x6d2b79f5) >>> 0; let t = Math.imul(s ^ (s >>> 15), 1 | s); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; }; }

if (want('sled_toboggan')) toboggan();
if (want('sled_runner')) runner();
if (want('sled_saucer')) saucer();
if (want('sled_tube')) tube();
if (want('snowman')) snowman();
if (want('present')) { present('present_a', 'paper_dots', [0.24, 0.2, 0.24]); present('present_b', 'paper_stripes', [0.3, 0.14, 0.22]); present('present_c', 'paper_stars', [0.18, 0.26, 0.18]); }
if (want('candycane')) candycane();
if (want('arch_start')) archStart();
if (want('arch_finish')) archFinish();
if (want('cabin')) cabin();
if (want('lantern')) lantern();
if (want('fence')) fence();
if (want('tree_dress')) treeDress();
if (want('podium')) podium();
if (want('fir_lo')) firLo();
if (want('ramp_flag')) rampFlag();
if (want('fir_dress')) firDress();
if (want('arch_lights')) archLights();
if (want('arch_lanterns')) archLanterns();
if (want('gingerbread')) gingerbread();
if (want('crowd_kid')) crowdKid();
if (want('trophy')) trophy();
if (want('bunting')) bunting();
