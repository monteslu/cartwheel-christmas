/* gingerbread's painted surfaces, made at start up (no image files): RGBA8, row 0 first; each returns malloc'd pixels the
 * caller frees once the texture holds them. The noise, the wood, the snowflake and the view out of the window are
 * elfbowl's (src/tex.c, same author, MIT); the kitchen's and the candy's are this game's own. */
#include "tex.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/profile.h"

/* ── made ahead ────────────────────────────────────────────────────────── */
/* The surfaces the start uses, made one a frame under the loading screen before it (gt_prepare_step, in the order the
 * start asks for them): each is a few hundred milliseconds of noise, and the start asked for twelve in two frames. A
 * call takes the one made ahead for it (the same pixels: every surface is a pure function of nothing), or makes it. */
enum { K_COUNTER, K_CABINET, K_TILES, K_WALLPAPER, K_VIEW, K_GINGER, K_FROSTING, K_SHINGLES, K_MINT, K_CANE, K_BAG, K_PANEL };
static const uint8_t PREPARE[] = { K_COUNTER, K_COUNTER, K_CABINET, K_TILES, K_WALLPAPER, K_VIEW, K_GINGER, K_FROSTING,
                                   K_GINGER, K_SHINGLES, K_MINT, K_CANE, K_BAG, K_PANEL };
enum { N_PREPARE = sizeof PREPARE };
static struct { uint8_t kind; uint8_t *a, *n; } made[N_PREPARE];
static int n_made;
static bool making;
static bool take(int kind, uint8_t **a, uint8_t **n) {
  if (making) return false;
  for (int i = 0; i < n_made; i++)
    if (made[i].kind == kind && made[i].a) {
      *a = made[i].a;
      if (n) *n = made[i].n;
      made[i].a = made[i].n = NULL;
      return true;
    }
  return false;
}

/* ── noise ─────────────────────────────────────────────────────────────── */

static uint32_t hash3(int x, int y, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float rnd3(int x, int y, int z) { return (float)(hash3(x, y, z) & 0xffffff) / 16777215.0f; }
static float sm(float t) { return t * t * (3 - 2 * t); }
static float lerp(float a, float b, float t) { return a + (b - a) * t; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static float vnoise3(float x, float y, float z) {
  int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
  float fx = sm(x - (float)ix), fy = sm(y - (float)iy), fz = sm(z - (float)iz);
  float a = lerp(lerp(rnd3(ix, iy, iz), rnd3(ix + 1, iy, iz), fx), lerp(rnd3(ix, iy + 1, iz), rnd3(ix + 1, iy + 1, iz), fx), fy);
  float b = lerp(lerp(rnd3(ix, iy, iz + 1), rnd3(ix + 1, iy, iz + 1), fx), lerp(rnd3(ix, iy + 1, iz + 1), rnd3(ix + 1, iy + 1, iz + 1), fx), fy);
  return lerp(a, b, fz);
}
static float fbm3(float x, float y, float z, int oct) {
  float s = 0, a = 0.5f, n = 0;
  for (int i = 0; i < oct; i++) s += a * vnoise3(x, y, z), n += a, x *= 2.03f, y *= 2.03f, z *= 2.03f, a *= 0.5f;
  return s / n;
}

static void put(uint8_t *p, float r, float g, float b) {
  p[0] = (uint8_t)lroundf(clamp01(r) * 255), p[1] = (uint8_t)lroundf(clamp01(g) * 255), p[2] = (uint8_t)lroundf(clamp01(b) * 255), p[3] = 255;
}

/* ── wood ──────────────────────────────────────────────────────────────── */

static float snowflake(float x, float y, float s) {
  float r = sqrtf(x * x + y * y) / s;
  if (r > 1.05f) return 0;
  float a = atan2f(y, x);
  float k = fmodf(a + 6.2831853f, 1.0471976f) - 0.5235988f; /* angle to the nearest arm */
  float arm = fabsf(sinf(k) * r);
  float c = clamp01(1 - arm * s / 1.1f) * clamp01((1 - r) * 8);
  /* the arms' side branches, a third and two thirds out */
  for (int b = 1; b <= 2; b++) {
    float br = (float)b / 3.0f, bk = fabsf(k) - 0.45f * (r - br) * 3;
    if (r > br && r < br + 0.28f) c = fmaxf(c, clamp01(1 - fabsf(bk * r) * s / 1.0f) * 0.9f);
  }
  return clamp01(c + clamp01(1 - r * 6));
}

/* the big window's view out of the workshop: a deep blue evening over snowy hills, a big moon, pines, the village's
 * lit windows, a sleigh's trail of stars, snow falling; u across, v up. Rows y0 to y1 (each row stands alone: the
 * view is made a few rows a frame under the loading screen, gt_prepare_step) */
static void view_rows(uint8_t *px, int y0, int y1) {
  const int W = GT_VIEW_W, H = GT_VIEW_H;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = 1 - (float)y / H, asp = (float)W / H;
      float r = lerp(0.16f, 0.04f, v), g = lerp(0.24f, 0.07f, v), b = lerp(0.52f, 0.26f, v);
      if (rnd3(x, y, 61) > 0.996f && v > 0.45f) r = g = b = 0.9f;
      /* the moon and its glow */
      float md = sqrtf((u - 0.76f) * (u - 0.76f) * asp * asp + (v - 0.74f) * (v - 0.74f));
      if (md < 0.085f) { float c = 0.95f + 0.05f * fbm3(u * 30, v * 30, 1, 2); r = 0.99f * c, g = 0.96f * c, b = 0.84f * c; }
      else if (md < 0.32f) { float gl = (0.32f - md) / 0.235f; gl *= gl * 0.3f; r += gl, g += gl, b += gl * 0.8f; }
      /* far hills, then near ones */
      float far = 0.36f + 0.05f * sinf(u * 7 + 0.4f) + 0.03f * sinf(u * 17);
      float near = 0.2f + 0.06f * sinf(u * 4 + 2.1f);
      if (v < far) { r = 0.62f, g = 0.68f, b = 0.86f; }
      /* pines on the far ridge */
      for (int k = 0; k < 14; k++) {
        float tx = rnd3(k, 7, 2), th = 0.08f + 0.06f * rnd3(k, 8, 2);
        float base = 0.36f + 0.05f * sinf(tx * 7 + 0.4f) + 0.03f * sinf(tx * 17) - 0.01f;
        float kk = (base + th - v) / th;
        if (kk > 0 && kk < 1 && fabsf(u - tx) * asp < 0.035f * kk * (0.75f + 0.25f * fabsf(sinf(kk * 16)))) r = 0.07f, g = 0.2f + 0.06f * kk, b = 0.16f;
      }
      /* the village: little houses with warm windows along the far ridge */
      for (int k = 0; k < 6; k++) {
        float hx = 0.08f + (float)k * 0.15f + 0.03f * rnd3(k, 9, 2), base = 0.36f + 0.05f * sinf(hx * 7 + 0.4f) + 0.03f * sinf(hx * 17);
        float dx = (u - hx) * asp, dy = v - base;
        if (fabsf(dx) < 0.03f && dy > -0.01f && dy < 0.035f) r = 0.42f, g = 0.2f, b = 0.16f;
        if (fabsf(dx) < 0.034f - (dy - 0.035f) && dy >= 0.035f && dy < 0.065f) r = 0.9f, g = 0.92f, b = 0.98f;
        if (fabsf(dx) < 0.009f && fabsf(dy - 0.015f) < 0.009f) r = 1.0f, g = 0.78f, b = 0.3f;
      }
      if (v < near) { float s = 0.8f + 0.2f * v / near; r = 0.86f * s, g = 0.9f * s, b = 1.0f * s; }
      /* a trail of little gold stars across the sky */
      for (int k = 0; k < 16; k++) {
        float t = (float)k / 15, sx = 0.08f + 0.5f * t, sy = 0.62f + 0.18f * sinf(t * 2.6f);
        float d = sqrtf((u - sx) * (u - sx) * asp * asp + (v - sy) * (v - sy));
        float sz = 0.004f + 0.006f * t;
        if (d < sz) r = 1, g = 0.85f, b = 0.4f;
      }
      /* falling snow */
      for (int k = 0; k < 70; k++) {
        float fx = rnd3(k, 4, 19), fy = 0.08f + rnd3(k, 5, 19) * 0.9f, sz = 0.004f + 0.007f * rnd3(k, 6, 19);
        float c = snowflake((u - fx) * asp, v - fy, sz * 2.2f);
        r = lerp(r, 0.97f, c), g = lerp(g, 0.98f, c), b = lerp(b, 1, c);
      }
      put(&px[((size_t)y * W + x) * 4], r, g, b);
    }
}
uint8_t *gt_view(void) {
  uint8_t *made_px;
  if (take(K_VIEW, &made_px, NULL)) return made_px;
  uint8_t *px = malloc((size_t)GT_VIEW_W * GT_VIEW_H * 4);
  view_rows(px, 0, GT_VIEW_H);
  return px;
}
static void wood(float across, float along, int seed, int pine, float *r, float *g, float *b) {
  float base_r = pine ? 0.800f : 0.830f, base_g = pine ? 0.540f : 0.600f, base_b = pine ? 0.300f : 0.380f;
  float tone = (rnd3(seed, 7, pine) - 0.5f) * 0.10f;
  /* the grain: fine lines along the board that wander a little */
  float w = fbm3(across * 3.0f + (float)seed * 1.7f, along * 0.004f, (float)seed, 3);
  float lines = sinf((across * (pine ? 9.0f : 14.0f) + w * 6.0f) * 6.2831853f);
  float grain = pine ? 0.10f * (lines > 0.55f ? 1.0f : 0.0f) + 0.05f * lines : 0.035f * lines;
  float blotch = (fbm3(across * 2 + (float)seed, along * 0.0015f, 3.3f, 3) - 0.5f) * 0.10f;
  float k = 1 + tone + blotch - grain;
  *r = base_r * k, *g = base_g * (k - grain * 0.3f), *b = base_b * (k - grain * 0.6f);
}


/* ── helpers ───────────────────────────────────────────────────────────── */

static uint8_t *img(int w, int h) {
  uint8_t *p = malloc((size_t)w * h * 4);
  if (!p) abort();
  return p;
}
static float tri01(float x) { x -= floorf(x); return x < 0.5f ? x * 2 : 2 - x * 2; }
static float smooth(float a, float b, float x) { return sm(clamp01((x - a) / (b - a))); }
/* a tangent-space normal map from a height field (w x h, wraps), strength k */
static uint8_t *normals(const float *hf, int w, int h, float k) {
  uint8_t *p = img(w, h);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float dx = hf[y * w + (x + 1) % w] - hf[y * w + (x + w - 1) % w];
      float dy = hf[((y + 1) % h) * w + x] - hf[((y + h - 1) % h) * w + x];
      float nx = -dx * k, ny = dy * k, nz = 1, l = sqrtf(nx * nx + ny * ny + nz * nz);
      uint8_t *o = &p[((size_t)y * w + x) * 4];
      o[0] = (uint8_t)lroundf((nx / l * 0.5f + 0.5f) * 255), o[1] = (uint8_t)lroundf((ny / l * 0.5f + 0.5f) * 255);
      o[2] = (uint8_t)lroundf((nz / l * 0.5f + 0.5f) * 255), o[3] = 255;
    }
  return p;
}
/* tileable fbm: noise on a torus of period n */
static float tnoise(float u, float v, float n, float z) {
  float a = u * 6.2831853f, b = v * 6.2831853f, r = n / 6.2831853f;
  return fbm3(cosf(a) * r + z, sinf(a) * r + cosf(b) * r, sinf(b) * r - z, 4);
}

/* ── gingerbread ───────────────────────────────────────────────────────── */

void gt_ginger(uint8_t **albedo, uint8_t **normal) {
  if (take(K_GINGER, albedo, normal)) return;
  const int N = GT_GINGER;
  float *hf = malloc(sizeof(float) * N * N);
  uint8_t *a = img(N, N);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float big = tnoise(u, v, 3, 0.3f), mid = tnoise(u, v, 9, 1.7f), fine = tnoise(u, v, 40, 5.1f);
      /* the crumb: soft rises and little pits where the dough rose; spice specks */
      float pits = smooth(0.62f, 0.7f, tnoise(u, v, 26, 9.3f));
      float h = big * 0.5f + mid * 0.35f + fine * 0.15f - pits * 0.35f;
      float speck = rnd3(x, y, 3) > 0.985f ? 1.0f : 0.0f;
      float k = 0.82f + 0.32f * (big - 0.5f) + 0.12f * (mid - 0.5f);
      float r = 0.64f * k, g = 0.36f * k, b = 0.15f * k;
      /* a golden bloom where the top browned most, darker in the pits */
      float bloom = smooth(0.55f, 0.75f, big);
      r += bloom * 0.07f, g += bloom * 0.04f;
      r *= 1 - pits * 0.3f, g *= 1 - pits * 0.34f, b *= 1 - pits * 0.36f;
      if (speck) r *= 0.55f, g *= 0.5f, b *= 0.48f, h -= 0.1f;
      hf[y * N + x] = h;
      put(&a[((size_t)y * N + x) * 4], r, g, b);
    }
  *albedo = a;
  *normal = normals(hf, N, N, 7.0f);
  free(hf);
}

/* the roof's slopes: rows of scalloped shingles, gingerbread with a piped white edge, now and then a pastel candy
 * wafer (u along the slope's length, v up it; tiles in u) */
void gt_shingles(uint8_t **albedo, uint8_t **normal) {
  if (take(K_SHINGLES, albedo, normal)) return;
  const int N = GT_SHINGLE;
  float *hf = malloc(sizeof(float) * N * N);
  uint8_t *a = img(N, N);
  const int ROWS = 6, COLS = 8;
  static const float WAFER[4][3] = { { 0.98f, 0.66f, 0.74f }, { 0.62f, 0.9f, 0.76f }, { 0.99f, 0.9f, 0.55f }, { 0.78f, 0.7f, 0.95f } };
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = 1 - (float)y / N;
      float rv = v * ROWS;
      int row = (int)rv;
      float off = (row % 2) * 0.5f, ru = u * COLS + off;
      int col = (int)floorf(ru);
      float fu = ru - (float)col - 0.5f, fv = rv - (float)row; /* fv 0 at the scallop's foot */
      /* a scallop: a half disc hanging down from the row above, its round edge at the foot */
      float d = sqrtf(fu * fu * 1.0f + (fv - 0.9f) * (fv - 0.9f) * 0.45f);
      float in = smooth(0.52f, 0.47f, d);
      float edge = smooth(0.55f, 0.5f, d) * smooth(0.42f, 0.47f, d);
      float crumb = tnoise(u, v, 20, 2.2f);
      int wafer = (int)(rnd3(col, row, 4) * 9);
      float r, g, b;
      if (wafer < 4) {
        r = WAFER[wafer][0], g = WAFER[wafer][1], b = WAFER[wafer][2];
        float k = 0.88f + 0.12f * crumb;
        r *= k, g *= k, b *= k;
      } else {
        float k = 0.75f + 0.35f * crumb;
        r = 0.6f * k, g = 0.33f * k, b = 0.14f * k;
      }
      float shade = 0.65f + 0.35f * fv; /* the overlap's shadow under the row above */
      r *= shade, g *= shade, b *= shade;
      r = lerp(r, 0.97f, edge), g = lerp(g, 0.96f, edge), b = lerp(b, 0.93f, edge);
      hf[y * N + x] = in * (0.3f + 0.7f * fv) + edge * 0.6f + crumb * 0.08f;
      put(&a[((size_t)y * N + x) * 4], r, g, b);
    }
  *albedo = a;
  *normal = normals(hf, N, N, 5.0f);
  free(hf);
}

/* a storey's back wall (seen between two walls under a slab): gingerbread with a piped door (u < 0.5) or a lit window
 * (u >= 0.5) panel; v up. The window's glass is a warm candy glow. */
void gt_panel(uint8_t **albedo, uint8_t **normal) {
  if (take(K_PANEL, albedo, normal)) return;
  const int W = GT_PANEL_W, H = GT_PANEL_H;
  float *hf = malloc(sizeof(float) * W * H);
  uint8_t *a = img(W, H);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = 1 - (float)y / H;
      float lu = fmodf(u * 2, 1); /* each half its own panel */
      bool door = u < 0.5f;
      float crumb = tnoise(u, v, 18, 4.4f), big = tnoise(u, v, 4, 1.1f);
      float k = 0.8f + 0.3f * (big - 0.5f) + 0.1f * crumb;
      float r = 0.62f * k, g = 0.34f * k, b = 0.14f * k, h = big * 0.4f + crumb * 0.1f, line = 0;
      if (door) {
        /* an arched door: a candy-red door with a gold knob, a piped outline, a wreath dot over it */
        float dx = (lu - 0.5f) / 0.2f, dy = v / 0.62f;
        float arch = dy < 0.8f ? fabsf(dx) : sqrtf(dx * dx + (dy - 0.8f) * (dy - 0.8f) / 0.04f);
        if (arch < 1 && v > 0.02f) {
          float plank = 0.9f + 0.1f * (fabsf(fmodf(lu * 14, 1) - 0.5f) < 0.06f ? -1.0f : 0.0f);
          r = 0.62f * plank, g = 0.1f * plank, b = 0.1f * plank, h = 0.2f;
          if (hypotf((lu - 0.62f) * 2.2f, v - 0.3f) < 0.025f) r = 0.98f, g = 0.8f, b = 0.3f, h = 0.6f;
        }
        line = smooth(0.06f, 0.0f, fabsf(arch - 1.02f)) * (v > 0.02f ? 1.0f : 0.0f);
        float wr = hypotf((lu - 0.5f) * 2.2f, v - 0.78f);
        if (fabsf(wr - 0.07f) < 0.025f) r = 0.12f, g = 0.45f, b = 0.18f, h = 0.6f;
        if (wr < 0.03f && v < 0.78f) r = 0.85f, g = 0.1f, b = 0.12f;
      } else {
        /* a window with four candy-glass panes glowing warm, piped frame and sill */
        float wx = fabsf(lu - 0.5f), wy = fabsf(v - 0.55f);
        if (wx < 0.24f && wy < 0.22f) {
          float glow = 0.85f + 0.15f * (1 - wy / 0.22f);
          r = 1.0f * glow, g = 0.78f * glow, b = 0.32f * glow, h = 0.0f;
          if (wx < 0.02f || wy < 0.02f) r = 0.97f, g = 0.95f, b = 0.9f, h = 0.7f;
        }
        line = smooth(0.03f, 0.0f, fabsf(fmaxf(wx / 0.24f, wy / 0.22f) - 1.04f) * 0.24f);
        if (wx < 0.3f && v > 0.28f && v < 0.33f) line = fmaxf(line, 0.9f);
      }
      /* a piped scallop along the panel's top */
      float sc = fabsf(fmodf(u * 12, 1) - 0.5f);
      if (v > 0.93f - 0.04f * (1 - sc * 2)) line = fmaxf(line, smooth(0.97f, 0.93f, v));
      r = lerp(r, 0.97f, line), g = lerp(g, 0.96f, line), b = lerp(b, 0.92f, line), h += line * 0.8f;
      hf[y * W + x] = h;
      put(&a[((size_t)y * W + x) * 4], r, g, b);
    }
  *albedo = a;
  *normal = normals(hf, W, H, 4.0f);
  free(hf);
}

/* ── candy ─────────────────────────────────────────────────────────────── */

/* a peppermint's face: a red and white pinwheel, u v across the disc */
uint8_t *gt_mint(void) {
  uint8_t *made_px;
  if (take(K_MINT, &made_px, NULL)) return made_px;
  const int N = GT_MINT;
  uint8_t *a = img(N, N);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N - 0.5f, v = (float)y / N - 0.5f, r = sqrtf(u * u + v * v) * 2, ang = atan2f(v, u);
      float sw = tri01((ang / 6.2831853f) * 8 + r * 0.9f);
      float red = smooth(0.55f, 0.45f, sw) * smooth(0.12f, 0.2f, r);
      float rr = lerp(0.98f, 0.86f, red), gg = lerp(0.97f, 0.06f, red), bb = lerp(0.96f, 0.1f, red);
      if (r > 0.94f) rr = gg = bb = 0.95f;
      put(&a[((size_t)y * N + x) * 4], rr, gg, bb);
    }
  return a;
}
/* a candy cane's stripes: u round it, v along it (a red band, a thin green one, wound round) */
uint8_t *gt_cane(void) {
  uint8_t *made_px;
  if (take(K_CANE, &made_px, NULL)) return made_px;
  const int W = GT_CANE_W, H = GT_CANE_H;
  uint8_t *a = img(W, H);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = (float)y / H;
      float s = fmodf(v * 9 + u + 10, 1);
      float r = 0.97f, g = 0.96f, b = 0.95f;
      if (s < 0.34f) r = 0.85f, g = 0.06f, b = 0.1f;
      else if (s > 0.5f && s < 0.58f) r = 0.12f, g = 0.6f, b = 0.25f;
      put(&a[((size_t)y * W + x) * 4], r, g, b);
    }
  return a;
}
/* a piping bag's cloth: cream with red and green ticking stripes */
uint8_t *gt_bag(void) {
  uint8_t *made_px;
  if (take(K_BAG, &made_px, NULL)) return made_px;
  const int N = GT_BAG;
  uint8_t *a = img(N, N);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float s = fmodf(u * 10, 1), weave = 0.94f + 0.06f * (((x / 2) + (y / 2)) % 2);
      float r = 0.96f, g = 0.93f, b = 0.86f;
      if (s < 0.12f) r = 0.8f, g = 0.12f, b = 0.14f;
      else if (s > 0.5f && s < 0.56f) r = 0.15f, g = 0.5f, b = 0.25f;
      (void)v;
      put(&a[((size_t)y * N + x) * 4], r * weave, g * weave, b * weave);
    }
  return a;
}

/* ── the kitchen ───────────────────────────────────────────────────────── */

/* the butcher-block counter top: strips of maple and walnut along x, end grain at the front (v 0..0.8 top, 0.8..1 the
 * front edge) */
void gt_counter(uint8_t **albedo, uint8_t **normal) {
  if (take(K_COUNTER, albedo, normal)) return;
  const int N = GT_COUNTER;
  float *hf = malloc(sizeof(float) * N * N);
  uint8_t *a = img(N, N);
  const int STRIPS = 10;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float sv = v * STRIPS;
      int strip = (int)sv;
      float across = sv - (float)strip;
      float r, g, b;
      wood(across, u * 2400 + (float)strip * 300, 20 + strip, 0, &r, &g, &b);
      if (strip % 3 == 1) r *= 0.62f, g *= 0.5f, b *= 0.42f; /* walnut */
      else r *= 0.98f, g *= 0.92f, b *= 0.85f;
      float seam = smooth(0.03f, 0.0f, fminf(across, 1 - across));
      r *= 1 - seam * 0.35f, g *= 1 - seam * 0.35f, b *= 1 - seam * 0.35f;
      /* the knife marks and wear of a much-loved block */
      float wear = tnoise(u, v, 6, 3.3f);
      r *= 0.92f + 0.12f * wear, g *= 0.92f + 0.12f * wear, b *= 0.92f + 0.1f * wear;
      hf[y * N + x] = -seam * 0.5f + fbm3(u * 200, v * 8, 1, 2) * 0.1f;
      put(&a[((size_t)y * N + x) * 4], r, g, b);
    }
  *albedo = a;
  *normal = normals(hf, N, N, 3.0f);
  free(hf);
}

/* the backsplash: cream glazed subway tiles (2:1, a half offset) with soft grout; a row of painted holly tiles (v in
 * 0.5..0.625) */
void gt_tiles(uint8_t **albedo, uint8_t **normal) {
  if (take(K_TILES, albedo, normal)) return;
  const int N = GT_TILES;
  float *hf = malloc(sizeof(float) * N * N);
  uint8_t *a = img(N, N);
  const int ROWS = 8, COLS = 4;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      int row = (int)(v * ROWS);
      float fu = u * COLS + (row % 2) * 0.5f;
      int col = (int)floorf(fu);
      float tu = fu - (float)col, tv = v * ROWS - (float)row;
      float e = fminf(fminf(tu, 1 - tu) * 2.0f, fminf(tv, 1 - tv)) * (float)N / ROWS;
      float grout = smooth(2.2f, 1.0f, e), bevel = smooth(1.0f, 6.0f, e);
      float tone = 0.94f + 0.06f * rnd3(col, row, 5);
      float r = 0.96f * tone, g = 0.92f * tone, b = 0.82f * tone;
      if (row == 4) {
        /* holly: two leaves and three berries painted in the middle of the tile */
        float cx = tu - 0.5f, cy = tv - 0.5f;
        for (int l = -1; l <= 1; l += 2) {
          float lx = (cx - 0.13f * (float)l) * 2.2f, ly = (cy + 0.05f) * 3.2f;
          float rot = 0.5f * (float)l, qx = lx * cosf(rot) - ly * sinf(rot), qy = lx * sinf(rot) + ly * cosf(rot);
          float leaf = qx * qx * 4 + qy * qy;
          float wave = 0.04f * sinf(qx * 24);
          if (leaf < 0.2f + wave) r = 0.12f, g = 0.42f, b = 0.18f;
        }
        for (int k = 0; k < 3; k++) {
          float bx = cx + 0.04f * (float)(k - 1), by = cy - 0.03f - 0.03f * (float)(k % 2);
          if (bx * bx * 4 + by * by * 16 < 0.0035f) r = 0.8f, g = 0.06f, b = 0.08f;
        }
      }
      r = lerp(r, 0.7f, grout), g = lerp(g, 0.66f, grout), b = lerp(b, 0.6f, grout);
      hf[y * N + x] = bevel * 0.8f + 0.04f * fbm3(u * 60, v * 60, 2, 2);
      put(&a[((size_t)y * N + x) * 4], r, g, b);
    }
  *albedo = a;
  *normal = normals(hf, N, N, 3.0f);
  free(hf);
}


uint8_t *gt_wallpaper(void) {
  uint8_t *made_px;
  if (take(K_WALLPAPER, &made_px, NULL)) return made_px;
  /* deep pine green paper with pairs of cream pinstripes and a little gold star between them, softly mottled */
  const int N = GT_WALLPAPER;
  uint8_t *a = img(N, N);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float n = 0.9f + 0.12f * tnoise(u, v, 24, 2.0f);
      float r = 0.13f * n, g = 0.3f * n, b = 0.24f * n;
      float s = fmodf(u * 6, 1);
      float pin = smooth(0.012f, 0.004f, fabsf(s - 0.03f)) + smooth(0.012f, 0.004f, fabsf(s - 0.09f));
      r = lerp(r, 0.9f, pin * 0.8f), g = lerp(g, 0.84f, pin * 0.8f), b = lerp(b, 0.7f, pin * 0.8f);
      float su = s - 0.56f, sv = fmodf(v * 6 + (fmodf(floorf(u * 6), 2) * 0.5f), 1) - 0.5f;
      float sd = sqrtf(su * su + sv * sv * 0.36f) * 6.0f, sa = atan2f(sv, su), arm = 0.32f + 0.17f * cosf(sa * 5);
      float st = smooth(arm, arm - 0.05f, sd);
      r = lerp(r, 0.86f, st * 0.85f), g = lerp(g, 0.68f, st * 0.85f), b = lerp(b, 0.3f, st * 0.85f);
      put(&a[((size_t)y * N + x) * 4], r, g, b);
    }
  return a;
}

/* a cabinet door under the counter: cream painted wood, a raised panel, a little wear at the edges */
void gt_cabinet(uint8_t **albedo, uint8_t **normal) {
  if (take(K_CABINET, albedo, normal)) return;
  const int N = GT_CABINET;
  float *hf = malloc(sizeof(float) * N * N);
  uint8_t *a = img(N, N);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float e = fminf(fminf(u, 1 - u), fminf(v, 1 - v));
      float frame = smooth(0.13f, 0.16f, e), panel = smooth(0.17f, 0.2f, e);
      float h = 0.3f + 0.4f * (1 - frame) * 0 + (e < 0.02f ? -0.4f : 0) - frame * 0.25f + panel * 0.35f;
      float gr = fbm3(u * 3, v * 60, 4, 3);
      float k = 0.92f + 0.08f * gr;
      float r = 0.9f * k, g = 0.85f * k, b = 0.76f * k;
      float wear = smooth(0.01f, 0.0f, e) * 0.5f;
      r = lerp(r, 0.7f, wear), g = lerp(g, 0.62f, wear), b = lerp(b, 0.5f, wear);
      hf[y * N + x] = h;
      put(&a[((size_t)y * N + x) * 4], r, g, b);
    }
  *albedo = a;
  *normal = normals(hf, N, N, 10.0f);
  free(hf);
}

/* the frosting on a cake board: soft white swirls with sugar glints (rough map in g: sparkles smoother) */
void gt_frosting(uint8_t **albedo, uint8_t **normal) {
  if (take(K_FROSTING, albedo, normal)) return;
  const int N = GT_FROST;
  float *hf = malloc(sizeof(float) * N * N);
  uint8_t *a = img(N, N);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float s = tnoise(u, v, 5, 0.7f), t = tnoise(u + 0.3f, v, 12, 3.1f);
      float swirl = sinf((s * 7 + t * 2) * 6.2831853f) * 0.5f + 0.5f;
      float h = swirl * 0.5f + t * 0.3f;
      float k = 0.93f + 0.06f * swirl;
      hf[y * N + x] = h;
      put(&a[((size_t)y * N + x) * 4], 0.99f * k, 0.97f * k, 0.95f * k);
    }
  *albedo = a;
  *normal = normals(hf, N, N, 6.0f);
  free(hf);
}

/* the window's view: elfbowl's snowy evening (above) */
uint8_t *gt_window_view(void) { return gt_view(); }

/* the next surface the start will ask for, made now (under the loading screen): true once all are made */
bool gt_prepare_step(void) {
  if (n_made >= N_PREPARE) return true;
  int k = PREPARE[n_made];
  uint8_t *a = NULL, *n = NULL;
  if (k == K_VIEW) { /* (the biggest: a few rows a call, about 20 ms of them) */
    static uint8_t *px;
    static int row;
    if (!px) px = malloc((size_t)GT_VIEW_W * GT_VIEW_H * 4);
    uint64_t t0 = cw_profile_now_ns();
    while (row < GT_VIEW_H && (double)(cw_profile_now_ns() - t0) / 1e6 < 20) view_rows(px, row, row + 1), row++;
    if (row < GT_VIEW_H) return false;
    a = px;
  }
  making = true;
  switch (k) {
    case K_COUNTER: gt_counter(&a, &n); break;
    case K_CABINET: gt_cabinet(&a, &n); break;
    case K_TILES: gt_tiles(&a, &n); break;
    case K_WALLPAPER: a = gt_wallpaper(); break;
    case K_VIEW: break; /* (above) */
    case K_GINGER: gt_ginger(&a, &n); break;
    case K_FROSTING: gt_frosting(&a, &n); break;
    case K_SHINGLES: gt_shingles(&a, &n); break;
    case K_MINT: a = gt_mint(); break;
    case K_CANE: a = gt_cane(); break;
    case K_BAG: a = gt_bag(); break;
    case K_PANEL: gt_panel(&a, &n); break;
  }
  making = false;
  made[n_made].kind = (uint8_t)k, made[n_made].a = a, made[n_made].n = n;
  n_made++;
  return n_made >= N_PREPARE;
}
