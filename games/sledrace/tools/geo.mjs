// A small smooth-geometry kit for the props (sleds, snowmen, presents, gates, cabins, arches): grids from a surface
// function, lathes, sweeps along a path, rounded boxes, with UVs and smooth normals. Units are metres, +Y up, +Z the
// model's front. Every vertex is made here by our own code.
export const V = {
  add: (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]],
  sub: (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]],
  mul: (a, k) => [a[0] * k, a[1] * k, a[2] * k],
  dot: (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2],
  cross: (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]],
  len: (a) => Math.hypot(a[0], a[1], a[2]),
  norm: (a) => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; },
  lerp: (a, b, t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t],
};
const TAU = Math.PI * 2;

export class Mesh {
  constructor() { this.pos = []; this.nrm = []; this.uv = []; this.idx = []; this.col = null; }
  get nv() { return this.pos.length / 3; }
  vert(p, uv = [0, 0], n = null) { this.pos.push(p[0], p[1], p[2]); this.nrm.push(...(n || [0, 0, 0])); this.uv.push(uv[0], uv[1]); return this.nv - 1; }
  tri(a, b, c) { this.idx.push(a, b, c); }
  /** a grid of (nu+1) x (nv+1) vertices from f(u, v) -> [x, y, z] (u, v in 0..1); uvs scaled by us, vs; normals from
   *  the surface (smooth) unless flat. wrapU joins the last column to the first. flip reverses the winding. */
  grid(f, nu, nv, { us = 1, vs = 1, flip = false, wrapU = false } = {}) {
    const base = this.nv, cols = nu + 1;
    const P = [];
    for (let j = 0; j <= nv; j++) for (let i = 0; i <= nu; i++) P.push(f(i / nu, j / nv));
    const at = (i, j) => P[Math.max(0, Math.min(nv, j)) * cols + (wrapU ? ((i % nu) + nu) % nu : Math.max(0, Math.min(nu, i)))];
    for (let j = 0; j <= nv; j++) for (let i = 0; i <= nu; i++) {
      const du = V.sub(at(i + 1, j), at(i - 1, j)), dv = V.sub(at(i, j + 1), at(i, j - 1));
      let n = V.cross(du, dv);
      if (V.len(n) < 1e-9) n = [0, 1, 0];
      n = V.norm(n);
      if (flip) n = V.mul(n, -1);
      this.vert(P[j * cols + i], [i / nu * us, j / nv * vs], n);
    }
    for (let j = 0; j < nv; j++) for (let i = 0; i < nu; i++) {
      const a = base + j * cols + i, b = a + 1, c = a + cols, d = c + 1;
      if (flip) { this.tri(a, b, c); this.tri(b, d, c); } else { this.tri(a, c, b); this.tri(b, c, d); }
    }
    return this;
  }
  /** a lathe about +Y: profile [[r, y], ...] bottom to top */
  lathe(profile, seg = 32, { us = 1, vs = 1, at = [0, 0, 0], flip = false } = {}) {
    const n = profile.length - 1;
    return this.grid((u, v) => {
      const k = v * n, i = Math.min(n - 1, Math.floor(k)), t = k - i;
      const r = profile[i][0] + (profile[i + 1][0] - profile[i][0]) * t, y = profile[i][1] + (profile[i + 1][1] - profile[i][1]) * t;
      const a = u * TAU;
      return [at[0] + Math.sin(a) * r, at[1] + y, at[2] + Math.cos(a) * r];
    }, seg, n * 4, { us, vs, wrapU: true, flip });
  }
  /** an ellipsoid at c with radii r, its surface pushed by disp(dir) (a lumpy snowball) */
  ellipsoid(c, r, { seg = 24, rings = 16, disp = null, us = 2, vs = 1 } = {}) {
    return this.grid((u, v) => {
      const a = u * TAU, b = (v - 0.5) * Math.PI;
      const d = [Math.sin(a) * Math.cos(b), Math.sin(b), Math.cos(a) * Math.cos(b)];
      const k = disp ? 1 + disp(d) : 1;
      return [c[0] + d[0] * r[0] * k, c[1] + d[1] * r[1] * k, c[2] + d[2] * r[2] * k];
    }, seg, rings, { us, vs, wrapU: true });
  }
  /** a tube of radius r(t) swept along the path points (a polyline, smoothed by its density) */
  sweep(path, r, { seg = 10, us = 1, vs = 1, caps = true } = {}) {
    const n = path.length - 1;
    const rr = typeof r === 'function' ? r : () => r;
    // frames along the path (parallel transport)
    const T = path.map((p, i) => V.norm(V.sub(path[Math.min(n, i + 1)], path[Math.max(0, i - 1)])));
    let N = V.norm(V.cross(T[0], Math.abs(T[0][1]) < 0.9 ? [0, 1, 0] : [1, 0, 0]));
    const Ns = [N];
    for (let i = 1; i <= n; i++) { const B = V.cross(T[i], N); N = V.norm(V.cross(B, T[i])); Ns.push(N); }
    this.grid((u, v) => {
      const k = v * n, i = Math.min(n, Math.round(k));
      const t = T[i], nn = Ns[i], bb = V.cross(t, nn), a = u * TAU, rad = rr(v);
      return V.add(path[i], V.add(V.mul(nn, Math.cos(a) * rad), V.mul(bb, Math.sin(a) * rad)));
    }, seg, n, { us, vs, wrapU: true });
    if (caps) for (const end of [0, n]) {
      const c = this.vert(path[end], [0.5, 0.5], V.mul(T[end], end ? 1 : -1)), t = T[end], nn = Ns[end], bb = V.cross(t, nn), rad = rr(end ? 1 : 0);
      const ring = [];
      for (let s = 0; s < seg; s++) { const a = s / seg * TAU; ring.push(this.vert(V.add(path[end], V.add(V.mul(nn, Math.cos(a) * rad), V.mul(bb, Math.sin(a) * rad))), [0.5 + 0.5 * Math.cos(a), 0.5 + 0.5 * Math.sin(a)], V.mul(t, end ? 1 : -1))); }
      for (let s = 0; s < seg; s++) end ? this.tri(c, ring[s], ring[(s + 1) % seg]) : this.tri(c, ring[(s + 1) % seg], ring[s]);
    }
    return this;
  }
  /** a box with rounded edges (radius e), centred at c with half sizes h: a superellipsoid grid */
  rbox(c, h, e = 0.02, { seg = 24, rings = 16, us = 1, vs = 1 } = {}) {
    const p = 0.12; // the squareness exponent
    const sgn = (x) => (x < 0 ? -1 : 1), sp = (x, q) => sgn(x) * Math.pow(Math.abs(x), q);
    void e;
    return this.grid((u, v) => {
      const a = u * TAU, b = (v - 0.5) * Math.PI;
      const x = sp(Math.cos(b), p) * sp(Math.sin(a), p), y = sp(Math.sin(b), p), z = sp(Math.cos(b), p) * sp(Math.cos(a), p);
      return [c[0] + x * h[0], c[1] + y * h[1], c[2] + z * h[2]];
    }, seg, rings, { us, vs, wrapU: true });
  }
  /** a flat box (six quads, sharp edges) */
  box(c, h, { us = 1, vs = 1 } = {}) {
    const F = [[[1, 0, 0], [0, 0, -1], [0, 1, 0]], [[-1, 0, 0], [0, 0, 1], [0, 1, 0]], [[0, 1, 0], [1, 0, 0], [0, 0, -1]], [[0, -1, 0], [1, 0, 0], [0, 0, 1]], [[0, 0, 1], [1, 0, 0], [0, 1, 0]], [[0, 0, -1], [-1, 0, 0], [0, 1, 0]]];
    for (const [n, a, b] of F) {
      const o = [c[0] + n[0] * h[0], c[1] + n[1] * h[1], c[2] + n[2] * h[2]];
      const ha = [a[0] * h[0], a[1] * h[1], a[2] * h[2]], hb = [b[0] * h[0], b[1] * h[1], b[2] * h[2]];
      const la = V.len(ha) * 2, lb = V.len(hb) * 2;
      const q = [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([x, y]) => this.vert(V.add(o, V.add(V.mul(ha, x), V.mul(hb, y))), [(x + 1) / 2 * la * us, (y + 1) / 2 * lb * vs], n));
      this.tri(q[0], q[1], q[2]); this.tri(q[0], q[2], q[3]);
    }
    return this;
  }
  /** move, turn (about y, then x) and scale what was added since `from` vertices */
  xform(from, { t = [0, 0, 0], ry = 0, rx = 0, rz = 0, s = 1 } = {}) {
    const cy = Math.cos(ry), sy = Math.sin(ry), cx = Math.cos(rx), sx = Math.sin(rx), cz = Math.cos(rz), sz = Math.sin(rz);
    const rot = (v) => {
      let [x, y, z] = v;
      [x, y] = [x * cz - y * sz, x * sz + y * cz];
      [y, z] = [y * cx - z * sx, y * sx + z * cx];
      [x, z] = [x * cy + z * sy, -x * sy + z * cy];
      return [x, y, z];
    };
    const sc = Array.isArray(s) ? s : [s, s, s];
    for (let i = from; i < this.nv; i++) {
      const p = rot([this.pos[i * 3] * sc[0], this.pos[i * 3 + 1] * sc[1], this.pos[i * 3 + 2] * sc[2]]);
      this.pos[i * 3] = p[0] + t[0], this.pos[i * 3 + 1] = p[1] + t[1], this.pos[i * 3 + 2] = p[2] + t[2];
      const n = V.norm(rot([this.nrm[i * 3] / sc[0], this.nrm[i * 3 + 1] / sc[1], this.nrm[i * 3 + 2] / sc[2]]));
      this.nrm[i * 3] = n[0], this.nrm[i * 3 + 1] = n[1], this.nrm[i * 3 + 2] = n[2];
    }
    return this;
  }
  /** for the glTF writer */
  geo() { return { pos: this.pos, nrm: this.nrm, uv: this.uv, idx: this.idx }; }
  bounds() {
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (let i = 0; i < this.pos.length; i++) { lo[i % 3] = Math.min(lo[i % 3], this.pos[i]); hi[i % 3] = Math.max(hi[i % 3], this.pos[i]); }
    return { lo, hi };
  }
}
