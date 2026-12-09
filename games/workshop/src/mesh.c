/* the mesh builder (mesh.h), from snowball (games/snowball/src/mesh.c), with spheres, bevelled cylinders and world-space UVs added. */
#include "mesh.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"

void mb_init(mb *m) { memset(m, 0, sizeof *m); m->r = m->g = m->b = 1; }
void mb_free(mb *m) { free(m->pos), free(m->nrm), free(m->col), free(m->uv), free(m->idx); memset(m, 0, sizeof *m); }
void mb_color(mb *m, float r, float g, float b) { m->r = r, m->g = g, m->b = b; }

int mb_vertex(mb *m, float x, float y, float z, float nx, float ny, float nz, float u, float v) {
  if (m->nv == m->cap_v) {
    m->cap_v = m->cap_v ? m->cap_v * 2 : 1024;
    m->pos = realloc(m->pos, sizeof(float) * 3 * (size_t)m->cap_v);
    m->nrm = realloc(m->nrm, sizeof(float) * 3 * (size_t)m->cap_v);
    m->col = realloc(m->col, sizeof(float) * 3 * (size_t)m->cap_v);
    m->uv = realloc(m->uv, sizeof(float) * 2 * (size_t)m->cap_v);
    if (!m->pos || !m->nrm || !m->col || !m->uv) CW_FATAL("workshop: out of memory building a mesh");
  }
  float l = sqrtf(nx * nx + ny * ny + nz * nz);
  if (l < 1e-8f) l = 1, ny = 1;
  int i = m->nv++;
  m->pos[i * 3] = x, m->pos[i * 3 + 1] = y, m->pos[i * 3 + 2] = z;
  m->nrm[i * 3] = nx / l, m->nrm[i * 3 + 1] = ny / l, m->nrm[i * 3 + 2] = nz / l;
  m->col[i * 3] = m->r, m->col[i * 3 + 1] = m->g, m->col[i * 3 + 2] = m->b;
  m->uv[i * 2] = u, m->uv[i * 2 + 1] = v;
  return i;
}

void mb_tri(mb *m, int a, int b, int c) {
  if (m->ni + 3 > m->cap_i) {
    m->cap_i = m->cap_i ? m->cap_i * 2 : 4096;
    m->idx = realloc(m->idx, sizeof(uint32_t) * (size_t)m->cap_i);
    if (!m->idx) CW_FATAL("workshop: out of memory building a mesh");
  }
  m->idx[m->ni++] = (uint32_t)a, m->idx[m->ni++] = (uint32_t)b, m->idx[m->ni++] = (uint32_t)c;
}

static void rot(float *v, float rx, float ry, float rz) {
  float x = v[0], y = v[1], z = v[2], c, s;
  c = cosf(rx), s = sinf(rx);
  float y1 = y * c - z * s, z1 = y * s + z * c;
  y = y1, z = z1;
  c = cosf(ry), s = sinf(ry);
  float x1 = x * c + z * s;
  z1 = -x * s + z * c;
  x = x1, z = z1;
  c = cosf(rz), s = sinf(rz);
  x1 = x * c - y * s, y1 = x * s + y * c;
  v[0] = x1, v[1] = y1, v[2] = z;
}

void mb_xform(mb *m, int first, float sx, float sy, float sz, float rx, float ry, float rz, float tx, float ty, float tz) {
  for (int i = first; i < m->nv; i++) {
    float *p = &m->pos[i * 3], *n = &m->nrm[i * 3];
    p[0] *= sx, p[1] *= sy, p[2] *= sz;
    n[0] /= sx, n[1] /= sy, n[2] /= sz; /* the inverse transpose of a scale */
    rot(p, rx, ry, rz), rot(n, rx, ry, rz);
    p[0] += tx, p[1] += ty, p[2] += tz;
    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l > 1e-8f) n[0] /= l, n[1] /= l, n[2] /= l;
  }
}

t3_geometry *mb_geometry(const mb *m, bool smooth) {
  if (!m->nv || !m->ni) CW_FATAL("workshop: an empty mesh");
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, m->pos, m->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, m->uv, m->nv, 2));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, m->col, m->nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, m->idx, m->ni, 1));
  if (smooth) t3_geometry_compute_vertex_normals(g);
  else t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, m->nrm, m->nv, 3));
  t3_geometry_compute_bounding_sphere(g);
  return g;
}

/* ── noise ── */
static float hash3(int x, int y, int z, int seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u + (uint32_t)seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return (float)(h & 0xffffff) / 8388608.0f - 1.0f;
}
static float fade(float t) { return t * t * (3 - 2 * t); }
float mb_noise3(float x, float y, float z, int seed) {
  int xi = (int)floorf(x), yi = (int)floorf(y), zi = (int)floorf(z);
  float fx = fade(x - (float)xi), fy = fade(y - (float)yi), fz = fade(z - (float)zi);
  float c[8];
  for (int k = 0; k < 8; k++) c[k] = hash3(xi + (k & 1), yi + (k >> 1 & 1), zi + (k >> 2 & 1), seed);
  float x0 = c[0] + (c[1] - c[0]) * fx, x1 = c[2] + (c[3] - c[2]) * fx, x2 = c[4] + (c[5] - c[4]) * fx, x3 = c[6] + (c[7] - c[6]) * fx;
  float y0 = x0 + (x1 - x0) * fy, y1 = x2 + (x3 - x2) * fy;
  return y0 + (y1 - y0) * fz;
}

/* ── lumpy snow ── */
static float lump_r(const float d[3], float r, float lump, float freq, int seed) {
  float n = mb_noise3(d[0] * freq, d[1] * freq, d[2] * freq, seed) * 0.7f + mb_noise3(d[0] * freq * 2.3f, d[1] * freq * 2.3f, d[2] * freq * 2.3f, seed + 7) * 0.3f;
  return r * (1 + lump * n);
}
static void unit(float *v) { float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); v[0] /= l, v[1] /= l, v[2] /= l; }

int mb_lumpy(mb *m, float r, float lump, float freq, int seed, int seg, float shade, const float shade_col[3]) {
  int first = m->nv, rings = seg / 2;
  float base[3] = { m->r, m->g, m->b };
  for (int j = 0; j <= rings; j++) {
    float th = (float)j / (float)rings * 3.14159265f;
    for (int i = 0; i <= seg; i++) {
      float ph = (float)i / (float)seg * 6.2831853f;
      float d[3] = { sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph) };
      float R = lump_r(d, r, lump, freq, seed);
      /* the normal from the surface's slope: two nearby points on it */
      float t1[3] = { -sinf(ph), 0, cosf(ph) };
      if (j == 0 || j == rings) t1[0] = 1, t1[1] = 0, t1[2] = 0;
      float t2[3] = { d[1] * t1[2] - d[2] * t1[1], d[2] * t1[0] - d[0] * t1[2], d[0] * t1[1] - d[1] * t1[0] };
      const float e = 0.02f;
      float a[3] = { d[0] + t1[0] * e, d[1] + t1[1] * e, d[2] + t1[2] * e }, b[3] = { d[0] + t2[0] * e, d[1] + t2[1] * e, d[2] + t2[2] * e };
      unit(a), unit(b);
      float Ra = lump_r(a, r, lump, freq, seed), Rb = lump_r(b, r, lump, freq, seed);
      float p[3] = { d[0] * R, d[1] * R, d[2] * R }, pa[3] = { a[0] * Ra - p[0], a[1] * Ra - p[1], a[2] * Ra - p[2] },
            pb[3] = { b[0] * Rb - p[0], b[1] * Rb - p[1], b[2] * Rb - p[2] };
      float n[3] = { pa[1] * pb[2] - pa[2] * pb[1], pa[2] * pb[0] - pa[0] * pb[2], pa[0] * pb[1] - pa[1] * pb[0] };
      if (n[0] * d[0] + n[1] * d[1] + n[2] * d[2] < 0) n[0] = -n[0], n[1] = -n[1], n[2] = -n[2];
      /* hollows a little bluer: how far below the mean radius this point sits */
      float hollow = (r - R) / (r * lump + 1e-6f);
      float k = hollow > 0 ? hollow * shade : 0;
      if (k > 1) k = 1;
      m->r = base[0] + (shade_col[0] - base[0]) * k, m->g = base[1] + (shade_col[1] - base[1]) * k, m->b = base[2] + (shade_col[2] - base[2]) * k;
      mb_vertex(m, p[0], p[1], p[2], n[0], n[1], n[2], (float)i / (float)seg, (float)j / (float)rings);
    }
  }
  m->r = base[0], m->g = base[1], m->b = base[2];
  for (int j = 0; j < rings; j++)
    for (int i = 0; i < seg; i++) {
      int a = first + j * (seg + 1) + i, b = a + seg + 1;
      mb_tri(m, a, a + 1, b);
      mb_tri(m, a + 1, b + 1, b);
    }
  return first;
}

/* ── lathe ── */
int mb_lathe(mb *m, const float *rh, int n, int seg) {
  int first = m->nv;
  for (int j = 0; j < n; j++) {
    /* the profile's tangent: from the neighbours */
    int a = j > 0 ? j - 1 : j, b = j < n - 1 ? j + 1 : j;
    float dr = rh[b * 2] - rh[a * 2], dh = rh[b * 2 + 1] - rh[a * 2 + 1];
    for (int i = 0; i <= seg; i++) {
      float ph = (float)i / (float)seg * 6.2831853f, c = cosf(ph), s = sinf(ph);
      float r = rh[j * 2];
      mb_vertex(m, r * c, rh[j * 2 + 1], r * s, dh * c, -dr, dh * s, (float)i / (float)seg, (float)j / (float)(n - 1));
    }
  }
  for (int j = 0; j < n - 1; j++)
    for (int i = 0; i < seg; i++) {
      int a = first + j * (seg + 1) + i, b = a + seg + 1;
      mb_tri(m, a, b, a + 1);
      mb_tri(m, a + 1, b, b + 1);
    }
  return first;
}

/* ── tube ── */
int mb_tube(mb *m, const float *pts, const float *radius, int n, int seg, bool caps) {
  int first = m->nv;
  float prev_nx = 0, prev_ny = 0, prev_nz = 0;
  for (int j = 0; j < n; j++) {
    int a = j > 0 ? j - 1 : j, b = j < n - 1 ? j + 1 : j;
    float t[3] = { pts[b * 3] - pts[a * 3], pts[b * 3 + 1] - pts[a * 3 + 1], pts[b * 3 + 2] - pts[a * 3 + 2] };
    unit(t);
    float nn[3];
    if (j == 0) { /* any normal to the first tangent */
      float up[3] = { 0, 1, 0 };
      if (fabsf(t[1]) > 0.9f) up[0] = 1, up[1] = 0;
      nn[0] = up[1] * t[2] - up[2] * t[1], nn[1] = up[2] * t[0] - up[0] * t[2], nn[2] = up[0] * t[1] - up[1] * t[0];
    } else { /* carried along: the last normal with its part along the tangent taken out */
      float d = prev_nx * t[0] + prev_ny * t[1] + prev_nz * t[2];
      nn[0] = prev_nx - d * t[0], nn[1] = prev_ny - d * t[1], nn[2] = prev_nz - d * t[2];
    }
    unit(nn);
    prev_nx = nn[0], prev_ny = nn[1], prev_nz = nn[2];
    float bn[3] = { t[1] * nn[2] - t[2] * nn[1], t[2] * nn[0] - t[0] * nn[2], t[0] * nn[1] - t[1] * nn[0] };
    for (int i = 0; i <= seg; i++) {
      float ph = (float)i / (float)seg * 6.2831853f, c = cosf(ph), s = sinf(ph);
      float d[3] = { nn[0] * c + bn[0] * s, nn[1] * c + bn[1] * s, nn[2] * c + bn[2] * s };
      float r = radius[j];
      mb_vertex(m, pts[j * 3] + d[0] * r, pts[j * 3 + 1] + d[1] * r, pts[j * 3 + 2] + d[2] * r, d[0], d[1], d[2], (float)i / (float)seg, (float)j / (float)(n - 1));
    }
  }
  for (int j = 0; j < n - 1; j++)
    for (int i = 0; i < seg; i++) {
      int a = first + j * (seg + 1) + i, b = a + seg + 1;
      mb_tri(m, a, a + 1, b);
      mb_tri(m, a + 1, b + 1, b);
    }
  if (caps)
    for (int e = 0; e < 2; e++) {
      int j = e ? n - 1 : 0, ring = first + j * (seg + 1);
      int a = e ? n - 2 : 1;
      float t[3] = { pts[j * 3] - pts[a * 3], pts[j * 3 + 1] - pts[a * 3 + 1], pts[j * 3 + 2] - pts[a * 3 + 2] };
      unit(t);
      int c = mb_vertex(m, pts[j * 3] + t[0] * radius[j] * 0.4f, pts[j * 3 + 1] + t[1] * radius[j] * 0.4f, pts[j * 3 + 2] + t[2] * radius[j] * 0.4f, t[0], t[1], t[2], 0.5f, 0.5f);
      for (int i = 0; i < seg; i++) {
        if (e) mb_tri(m, ring + i, ring + i + 1, c);
        else mb_tri(m, ring + i + 1, ring + i, c);
      }
    }
  return first;
}

/* ── rounded box ── */
int mb_rbox(mb *m, float hx, float hy, float hz, float round, int seg) {
  int first = m->nv;
  float mn = hx < hy ? (hx < hz ? hx : hz) : (hy < hz ? hy : hz), rad = mn * round;
  float h[3] = { hx, hy, hz };
  /* six faces: axis, sign */
  for (int f = 0; f < 6; f++) {
    int ax = f >> 1, u = (ax + 1) % 3, v = (ax + 2) % 3;
    float sg = (f & 1) ? -1.0f : 1.0f;
    int base = m->nv;
    for (int j = 0; j <= seg; j++)
      for (int i = 0; i <= seg; i++) {
        /* grid points packed toward the edges, where the rounding is */
        float s = (float)i / (float)seg * 2 - 1, t = (float)j / (float)seg * 2 - 1;
        s = s < 0 ? -sqrtf(-s) : sqrtf(s), t = t < 0 ? -sqrtf(-t) : sqrtf(t);
        float p[3];
        p[ax] = sg * h[ax], p[u] = s * h[u], p[v] = t * h[v];
        float in[3], n[3];
        for (int k = 0; k < 3; k++) {
          float lim = h[k] - rad;
          in[k] = p[k] > lim ? lim : p[k] < -lim ? -lim : p[k];
          n[k] = p[k] - in[k];
        }
        float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (l < 1e-6f) n[0] = n[1] = n[2] = 0, n[ax] = sg, l = 1;
        n[0] /= l, n[1] /= l, n[2] /= l;
        mb_vertex(m, in[0] + n[0] * rad, in[1] + n[1] * rad, in[2] + n[2] * rad, n[0], n[1], n[2], (s + 1) * 0.5f, (t + 1) * 0.5f);
      }
    for (int j = 0; j < seg; j++)
      for (int i = 0; i < seg; i++) {
        int a = base + j * (seg + 1) + i, b = a + seg + 1;
        if (sg > 0) mb_tri(m, a, a + 1, b), mb_tri(m, a + 1, b + 1, b);
        else mb_tri(m, a, b, a + 1), mb_tri(m, a + 1, b, b + 1);
      }
  }
  return first;
}

/* ── extrusion ── */
int mb_extrude(mb *m, const float *xy, int n, float depth, float bevel) {
  int first = m->nv;
  float cx = 0, cy = 0;
  for (int i = 0; i < n; i++) cx += xy[i * 2], cy += xy[i * 2 + 1];
  cx /= (float)n, cy /= (float)n;
  /* outward normals at each corner (the two edges' normals averaged) */
  float *on = malloc(sizeof(float) * 2 * (size_t)n);
  for (int i = 0; i < n; i++) {
    int a = (i + n - 1) % n, b = (i + 1) % n;
    float e1x = xy[i * 2] - xy[a * 2], e1y = xy[i * 2 + 1] - xy[a * 2 + 1], e2x = xy[b * 2] - xy[i * 2], e2y = xy[b * 2 + 1] - xy[i * 2 + 1];
    float n1x = e1y, n1y = -e1x, n2x = e2y, n2y = -e2x;
    float l1 = sqrtf(n1x * n1x + n1y * n1y), l2 = sqrtf(n2x * n2x + n2y * n2y);
    float nx = n1x / l1 + n2x / l2, ny = n1y / l1 + n2y / l2, l = sqrtf(nx * nx + ny * ny);
    on[i * 2] = nx / l, on[i * 2 + 1] = ny / l;
  }
  float hz = depth * 0.5f;
  /* four rings: front inset, front edge, back edge, back inset */
  const float rz[4] = { hz, hz - bevel, -hz + bevel, -hz };
  const float ins[4] = { bevel, 0, 0, bevel };
  const float nzs[4] = { 0.7f, 0.15f, -0.15f, -0.7f };
  int ring0 = m->nv;
  for (int k = 0; k < 4; k++)
    for (int i = 0; i < n; i++) {
      float x = xy[i * 2], y = xy[i * 2 + 1], dx = x - cx, dy = y - cy, l = sqrtf(dx * dx + dy * dy) + 1e-6f;
      x -= dx / l * ins[k], y -= dy / l * ins[k];
      mb_vertex(m, x, y, rz[k], on[i * 2], on[i * 2 + 1], nzs[k] * 1.4f, 0, 0);
    }
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < n; i++) {
      int a = ring0 + k * n + i, b = ring0 + k * n + (i + 1) % n, c = a + n, d = b + n;
      mb_tri(m, a, c, b), mb_tri(m, b, c, d);
    }
  /* the faces: fans from the centre */
  for (int k = 0; k < 2; k++) {
    float z = k ? -hz : hz, nz = k ? -1.0f : 1.0f;
    int c = mb_vertex(m, cx, cy, z, 0, 0, nz, 0.5f, 0.5f), fan = m->nv;
    int src = ring0 + (k ? 3 : 0) * n;
    for (int i = 0; i < n; i++) mb_vertex(m, m->pos[(src + i) * 3], m->pos[(src + i) * 3 + 1], z, 0, 0, nz, 0, 0);
    for (int i = 0; i < n; i++) {
      if (k) mb_tri(m, c, fan + (i + 1) % n, fan + i);
      else mb_tri(m, c, fan + i, fan + (i + 1) % n);
    }
  }
  free(on);
  return first;
}

/* ── workshop additions ── */
int mb_sphere(mb *m, float r, int seg) {
  static const float none[3] = { 0, 0, 0 };
  return mb_lumpy(m, r, 0, 1, 0, seg, 0, none);
}
int mb_cyl(mb *m, float r, float h, float bevel, int seg) {
  float b = bevel < r * 0.5f ? bevel : r * 0.5f;
  if (b > h * 0.45f) b = h * 0.45f;
  const float p[] = { 0, 0, r - b, 0, r - b * 0.3f, b * 0.3f, r, b, r, h - b, r - b * 0.3f, h - b * 0.3f, r - b, h, 0, h };
  return mb_lathe(m, p, 8, seg);
}
void mb_uv_world(mb *m, int first, float scale) {
  for (int i = first; i < m->nv; i++) {
    const float *p = &m->pos[i * 3], *n = &m->nrm[i * 3];
    float ax = fabsf(n[0]), ay = fabsf(n[1]), az = fabsf(n[2]);
    float u, v;
    if (ay >= ax && ay >= az) u = p[0], v = p[2];
    else if (ax >= az) u = p[2], v = p[1];
    else u = p[0], v = p[1];
    m->uv[i * 2] = u * scale, m->uv[i * 2 + 1] = v * scale;
  }
}
void mb_paint(mb *m, int first, float r, float g, float b) {
  for (int i = first; i < m->nv; i++) m->col[i * 3] = r, m->col[i * 3 + 1] = g, m->col[i * 3 + 2] = b;
}
