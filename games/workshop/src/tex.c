/* elfbowl's painted surfaces (tex.h), games-for-dad bowling's with the workshop's Christmas ones added. Everything here is
 * procedural: value noise and a few shapes. */
#include "tex.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/profile.h"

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

/* one board's wood at (across 0..1 within the board, along in px), its own seed: streaky grain along the run */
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


/* fine streaks along v (the brushing runs along the gutter): the tint (grey, near 1), or with rough the roughness in
 * green (three.js reads green) */
uint8_t *bw_tex_brushed(bool rough_map) {
  uint8_t *px = malloc((size_t)BW_BRUSHED_TEX * BW_BRUSHED_TEX * 4);
  for (int y = 0; y < BW_BRUSHED_TEX; y++)
    for (int x = 0; x < BW_BRUSHED_TEX; x++) {
      float u = (float)x / BW_BRUSHED_TEX, v = (float)y / BW_BRUSHED_TEX;
      /* streaks: fine noise across, stretched a long way along; the texture repeats along v, so its ends must meet */
      float s = 0.6f * vnoise3(u * 180.0f, cosf(v * 6.2831853f) * 2.0f, sinf(v * 6.2831853f) * 2.0f) +
                0.4f * vnoise3(u * 61.0f, cosf(v * 6.2831853f) * 1.2f + 9.0f, sinf(v * 6.2831853f) * 1.2f);
      /* the joint between two sections of gutter, once a repeat (about three feet): a dark seam across the channel with
       * a duller edge either side, so the run reads as fitted metal and its long highlights break at each joint */
      float dv = fminf(v, 1 - v) * BW_BRUSHED_TEX; /* texels from the joint */
      float seam = dv < 1.0f ? 1 : dv < 3 ? 0.4f : 0;
      float tint = (0.90f + 0.10f * s) * (1 - 0.6f * seam);
      float rough = 0.40f + 0.14f * s + 0.35f * seam;
      if (rough_map) put(&px[(y * BW_BRUSHED_TEX + x) * 4], 1, rough, 1);
      else put(&px[(y * BW_BRUSHED_TEX + x) * 4], tint, tint, tint);
    }
  return px;
}

/* ── the workshop's Christmas surfaces ─────────────────────────────────── */

/* a six-armed snowflake's coverage at (x, y) about its centre, size s */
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

uint8_t *bw_tex_ornament(float cr, float cg, float cb, int seed) {
  const int W = BW_BALL_TEX_W, H = BW_BALL_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  for (int row = 0; row < H; row++) {
    float lat = (0.5f - ((float)row + 0.5f) / (float)H) * 3.14159265f;
    for (int col = 0; col < W; col++) {
      float lon = ((float)col + 0.5f) / (float)W * 6.2831853f;
      float p[3] = { cosf(lat) * cosf(lon), sinf(lat), cosf(lat) * sinf(lon) };
      /* the glass's own colour, deeper toward the bands, with a satin swirl of glitter */
      float n = fbm3(p[0] * 2.5f + (float)seed, p[1] * 2.5f, p[2] * 2.5f, 4);
      float shade = 0.82f + 0.3f * n;
      float r = cr * shade, g = cg * shade, b = cb * shade;
      if (rnd3(col, row, seed) > 0.993f) r = lerp(r, 1, 0.6f), g = lerp(g, 1, 0.6f), b = lerp(b, 1, 0.6f);
      /* two gold bands either side of the equator, beaded edges */
      float alat = fabsf(lat);
      float band = clamp01(1 - fabsf(alat - 0.30f) * 22);
      float bead = clamp01(1 - fabsf(alat - 0.20f) * 40) * (0.5f + 0.5f * sinf(lon * 48)) + clamp01(1 - fabsf(alat - 0.40f) * 40) * (0.5f + 0.5f * sinf(lon * 48));
      float gold = fmaxf(band, bead > 0.6f ? 1 : 0);
      r = lerp(r, 0.95f, gold), g = lerp(g, 0.72f, gold), b = lerp(b, 0.25f, gold);
      /* white snowflakes round the equator, six of them */
      for (int k = 0; k < 6; k++) {
        float fl = (float)k / 6 * 6.2831853f + 0.3f;
        float dx = fmodf(lon - fl + 9.4247780f, 6.2831853f) - 3.14159265f;
        float c = snowflake(dx * cosf(lat), lat, 0.17f);
        r = lerp(r, 1, c * 0.95f), g = lerp(g, 1, c * 0.95f), b = lerp(b, 1, c * 0.95f);
      }
      /* small stars near the poles */
      for (int k = 0; k < 8; k++) {
        float fl = (float)k / 8 * 6.2831853f + 0.1f * (float)(k & 1);
        float dx = (fmodf(lon - fl + 9.4247780f, 6.2831853f) - 3.14159265f) * cosf(lat);
        for (int s = -1; s <= 1; s += 2) {
          float dy = lat - (float)s * 0.62f;
          float d = sqrtf(dx * dx + dy * dy);
          float c = clamp01(1 - d * 22);
          r = lerp(r, 1, c), g = lerp(g, 0.92f, c), b = lerp(b, 0.7f, c);
        }
      }
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
  return px;
}

uint8_t *bw_tex_candy(void) {
  const int N = BW_CANDY_TEX;
  uint8_t *px = malloc((size_t)N * N * 4);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      /* diagonal stripes: a wide red, a white, a thin red, a white; a little sugar sparkle */
      float s = fmodf(u + v + 4, 1.0f);
      float red = s < 0.42f ? 1 : (s > 0.58f && s < 0.66f) ? 1 : 0;
      float edge = fminf(fabsf(s - 0.42f), fminf(fabsf(s - 0.58f), fminf(fabsf(s - 0.66f), fabsf(s))));
      red = lerp(red, 0.5f, clamp01(1 - edge * 120) * 0.5f);
      float n = 0.94f + 0.06f * fbm3(u * 30, v * 30, 3, 2);
      float r = lerp(0.97f, 0.80f, red) * n, g = lerp(0.95f, 0.04f, red) * n, b = lerp(0.93f, 0.08f, red) * n;
      put(&px[((size_t)y * N + x) * 4], r, g, b);
    }
  return px;
}

static void floor_rows(uint8_t *px, int r0, int r1) {
  /* the workshop's floor: wide oak planks, staggered ends, a warm honey finish; tiles in both directions */
  const int N = BW_FLOOR_TEX;
  const int PLANKS = 8;
  for (int y = r0; y < r1; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N * PLANKS;
      int plank = (int)u;
      float across = u - (float)plank;
      float v = (float)y / N + rnd3(plank, 1, 9) * 0.9f;
      int seg = (int)floorf(v);
      float along = v - (float)seg;
      float r, g, b;
      wood(across, along * 1400 + (float)seg * 311, plank * 7 + seg, 0, &r, &g, &b);
      float tone = 0.80f + 0.28f * rnd3(plank, seg, 4);
      r *= tone * 0.78f, g *= tone * 0.58f, b *= tone * 0.40f;
      float gap = fminf(across, 1 - across) * N / PLANKS, end = fminf(along, 1 - along) * N;
      float k = clamp01(gap / 1.5f) * clamp01(end / 1.5f);
      r *= 0.45f + 0.55f * k, g *= 0.45f + 0.55f * k, b *= 0.45f + 0.55f * k;
      put(&px[((size_t)y * N + x) * 4], r, g, b);
    }
}

uint8_t *bw_tex_rug(void) {
  /* the crowd's rug: a deep red field, a green border with a gold line, white snowflakes; tiles once (u, v 0..1) */
  const int N = BW_RUG_TEX;
  uint8_t *px = malloc((size_t)N * N * 4);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float fib = fbm3(u * 90, v * 90, 5, 2);
      float r = 0.56f, g = 0.06f, b = 0.08f;
      float e = fminf(fminf(u, 1 - u), fminf(v, 1 - v));
      if (e < 0.09f) r = 0.06f, g = 0.36f, b = 0.14f;
      if (fabsf(e - 0.105f) < 0.008f) r = 0.92f, g = 0.72f, b = 0.25f;
      if (e > 0.13f) {
        float gx = fmodf(u * 4, 1) - 0.5f, gy = fmodf(v * 4, 1) - 0.5f;
        float c = snowflake(gx, gy, 0.32f);
        r = lerp(r, 0.96f, c * 0.85f), g = lerp(g, 0.94f, c * 0.85f), b = lerp(b, 0.9f, c * 0.85f);
      }
      float k = 0.85f + 0.3f * fib;
      put(&px[((size_t)y * N + x) * 4], r * k, g * k, b * k);
    }
  return px;
}

uint8_t *bw_tex_night(void) {
  /* the masking panel: a winter night over snowy hills, a big moon, stars and falling snow, a candy-stripe foot */
  const int W = BW_PANEL_TEX_W, H = BW_PANEL_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = (float)y / H;
      float r = lerp(0.03f, 0.10f, v), g = lerp(0.05f, 0.18f, v), b = lerp(0.20f, 0.42f, v);
      if (rnd3(x, y, 77) > 0.9975f) r = g = b = 0.9f;
      float md = sqrtf((u - 0.8f) * (u - 0.8f) * 16 + (v - 0.3f) * (v - 0.3f));
      if (md < 0.17f) r = 0.98f, g = 0.95f, b = 0.82f;
      else if (md < 0.4f) { float gl = (0.4f - md) / 0.23f * 0.35f; r += gl, g += gl, b += gl * 0.8f; }
      float hill = 0.68f + 0.07f * sinf(u * 9 + 1) + 0.04f * sinf(u * 23);
      if (v > hill) { float s = 0.82f + 0.12f * (v - hill); r = s * 0.9f, g = s * 0.95f, b = s; }
      /* little houses' lit windows on the hills */
      for (int k = 0; k < 7; k++) {
        float hx = 0.07f + (float)k * 0.13f, hy = 0.68f + 0.07f * sinf(hx * 9 + 1) + 0.04f * sinf(hx * 23) - 0.03f;
        if (fabsf(u - hx) < 0.006f && fabsf(v - hy) < 0.02f) r = 1.0f, g = 0.8f, b = 0.35f;
      }
      for (int k = 0; k < 40; k++) {
        float fx = rnd3(k, 1, 3), fy = rnd3(k, 2, 3) * 0.75f, sz = 0.008f + 0.012f * rnd3(k, 3, 3);
        float c = snowflake((u - fx) * 4, v - fy, sz * 2.4f);
        r = lerp(r, 0.95f, c * 0.8f), g = lerp(g, 0.97f, c * 0.8f), b = lerp(b, 1, c * 0.8f);
      }
      if (v > 0.9f) {
        float s = fmodf(u * 30 + v * 3, 1);
        bool red = s < 0.5f;
        r = red ? 0.85f : 0.95f, g = red ? 0.06f : 0.93f, b = red ? 0.1f : 0.9f;
      }
      put(&px[((size_t)y * W + x) * 4], r, g, b);
    }
  return px;
}

static void wall_rows(uint8_t *px, int r0, int r1) {
  /* one bay of the workshop's wall (u along it, v up it, 0 at the floor): panelled wainscot, a cap rail, green striped
   * wallpaper with little gold stars, a crown moulding */
  const int N = BW_WALL_TEX;
  for (int y = r0; y < r1; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = 1 - (float)y / N; /* row 0 is the top */
      float r, g, b;
      if (v < 0.32f) {
        /* the wainscot: boards with a raised panel in each */
        int board = (int)(u * 6);
        float across = u * 6 - (float)board;
        wood(across, v * 900, 50 + board, 0, &r, &g, &b);
        r *= 0.62f, g *= 0.46f, b *= 0.34f;
        float px_ = fminf(across, 1 - across), py = fminf(v - 0.04f, 0.28f - v);
        if (px_ > 0.12f && py > 0.03f) r *= 1.12f, g *= 1.12f, b *= 1.12f;
        else if (px_ > 0.09f && py > 0.015f) r *= 0.7f, g *= 0.7f, b *= 0.7f;
        if (across < 0.012f || across > 0.988f) r *= 0.5f, g *= 0.5f, b *= 0.5f;
      } else if (v < 0.35f) {
        /* the cap rail */
        float k = 0.8f + 0.4f * sinf((v - 0.32f) / 0.03f * 3.14159f);
        r = 0.55f * k, g = 0.32f * k, b = 0.18f * k;
      } else if (v > 0.95f) {
        float k = 0.85f + 0.3f * sinf((v - 0.95f) / 0.05f * 6.28f);
        r = 0.92f * k, g = 0.88f * k, b = 0.8f * k;
      } else {
        float s = fmodf(u * 16, 1);
        bool cream = s < 0.08f;
        r = cream ? 0.86f : 0.07f, g = cream ? 0.82f : 0.32f, b = cream ? 0.66f : 0.17f;
        float n = 0.92f + 0.12f * fbm3(u * 40, v * 40, 8, 2);
        r *= n, g *= n, b *= n;
        /* a little gold star in the middle of each stripe, staggered */
        float cx = (floorf(u * 16) + 0.54f) / 16, row = floorf(v * 10 + (fmodf(floorf(u * 16), 2) * 0.5f));
        float cy = (row + 0.5f - fmodf(floorf(u * 16), 2) * 0.5f) / 10;
        float dx = (u - cx) * 16, dy = (v - cy) * 10, d = sqrtf(dx * dx + dy * dy);
        float a = atan2f(dy, dx), arm = 0.16f + 0.1f * cosf(a * 5);
        if (d < arm && !cream) r = 0.92f, g = 0.72f, b = 0.28f;
      }
      put(&px[((size_t)y * N + x) * 4], r, g, b);
    }
}

static void window_rows(uint8_t *px, int r0, int r1) {
  /* a window's view: a snowy night, a pine on a hill, falling snow; the glazing bars drawn in */
  const int W = BW_WINDOW_TEX_W, H = BW_WINDOW_TEX_H;
  for (int y = r0; y < r1; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = 1 - (float)y / H;
      float r = lerp(0.10f, 0.03f, v), g = lerp(0.18f, 0.06f, v), b = lerp(0.42f, 0.22f, v);
      if (rnd3(x, y, 91) > 0.997f && v > 0.4f) r = g = b = 0.85f;
      float hill = 0.22f + 0.06f * sinf(u * 5 + 1.3f);
      if (v < hill) { float s = 0.75f + 0.25f * v / hill; r = 0.75f * s, g = 0.8f * s, b = 0.92f * s; }
      /* a pine on the hill */
      float px_ = u - 0.68f, top = 0.62f, base = hill + 0.02f;
      if (v > base && v < top) {
        float k = (top - v) / (top - base), w = 0.12f * k * (0.8f + 0.2f * fabsf(sinf(k * 18)));
        if (fabsf(px_) < w) r = 0.03f, g = 0.12f + 0.05f * k, b = 0.08f;
      }
      for (int k = 0; k < 30; k++) {
        float fx = rnd3(k, 4, 9), fy = 0.15f + rnd3(k, 5, 9) * 0.8f, sz = 0.006f + 0.008f * rnd3(k, 6, 9);
        float c = snowflake((u - fx) * (float)W / H, v - fy, sz * 2);
        r = lerp(r, 0.95f, c), g = lerp(g, 0.97f, c), b = lerp(b, 1, c);
      }
      /* the glazing bars: a cross, painted white */
      if (fabsf(u - 0.5f) < 0.018f || fabsf(v - 0.55f) < 0.014f) r = 0.9f, g = 0.88f, b = 0.82f;
      put(&px[((size_t)y * W + x) * 4], r, g, b);
    }
}

uint8_t *bw_tex_curtain(void) {
  /* red velvet stage curtain behind the deck: deep folds, a gold fringe along its foot */
  const int N = BW_CURTAIN_TEX;
  uint8_t *px = malloc((size_t)N * N * 4);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = 1 - (float)y / N;
      float fold = 0.5f + 0.5f * cosf(u * 6.2831853f * 3 + 0.6f * sinf(u * 6.2831853f * 7));
      float k = 0.35f + 0.65f * powf(fold, 0.7f);
      float r = 0.62f * k, g = 0.03f * k, b = 0.07f * k;
      if (v < 0.07f) { float f = 0.75f + 0.25f * sinf(u * 6.2831853f * 60); r = 0.95f * f, g = 0.72f * f, b = 0.28f * f; }
      put(&px[((size_t)y * N + x) * 4], r, g, b);
    }
  return px;
}

uint8_t *bw_tex_ceiling(void) {
  /* the ceiling: tongue-and-groove boards painted a warm cream, a soft grain showing through; tiles both ways */
  const int N = BW_CEIL_TEX;
  uint8_t *px = malloc((size_t)N * N * 4);
  const int BOARDS = 6;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N * BOARDS;
      int board = (int)u;
      float across = u - (float)board, v = (float)y / N;
      float grain = fbm3(across * 3 + (float)board * 7, v * 40, 3, 3);
      float k = 0.93f + 0.07f * grain + 0.03f * rnd3(board, 0, 12);
      float r = 0.97f * k, g = 0.90f * k, b = 0.76f * k;
      float e = fminf(across, 1 - across) * N / BOARDS;
      float gr = clamp01(e / 2.5f);
      r *= 0.62f + 0.38f * gr, g *= 0.58f + 0.42f * gr, b *= 0.52f + 0.48f * gr;
      put(&px[((size_t)y * N + x) * 4], r, g, b);
    }
  return px;
}

static void view_rows(uint8_t *px, int r0, int r1) {
  /* the big window's view out of the workshop: a deep blue evening over snowy hills, a big moon, pines, the village's
   * lit windows, a sleigh's trail of stars, snow falling; u across, v up */
  const int W = BW_VIEW_TEX_W, H = BW_VIEW_TEX_H;
  for (int y = r0; y < r1; y++)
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

/* ── workshop ──────────────────────────────────────────────────────────── */

/* furniture wood: long grain along v with soft rings, light (the material's colour tints it); tiles both ways */
uint8_t *ws_tex_grain(void) {
  const int N = WS_GRAIN_TEX;
  uint8_t *px = malloc((size_t)N * N * 4);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float w = fbm3(u * 6, v * 1.5f, 1, 3);
      float ring = 0.5f + 0.5f * sinf((u * 22 + w * 3.5f) * 6.2831853f);
      float fleck = fbm3(u * 80, v * 9, 5, 2);
      float k = 0.80f + 0.12f * ring + 0.08f * fleck;
      put(&px[((size_t)y * N + x) * 4], k, k * 0.97f, k * 0.93f);
    }
  return px;
}

/* the belt: dark rubber with ribs across it and yellow chevrons pointing along +v (u across the belt) */
uint8_t *ws_tex_belt(void) {
  const int W = WS_BELT_TEX_W, H = WS_BELT_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = (float)y / H;
      float n = 0.9f + 0.1f * fbm3(u * 20, v * 40, 2, 2);
      float rib = 0.5f + 0.5f * cosf(v * 6.2831853f * 16);
      float r = (0.10f + 0.03f * rib) * n, g = (0.105f + 0.03f * rib) * n, b = (0.11f + 0.03f * rib) * n;
      /* two chevrons a repeat, pointing toward +v: a band at v = c - 0.32 |u - 0.5| */
      for (int c = 0; c < 2; c++) {
        float cv = 0.25f + 0.5f * (float)c;
        float d = v - (cv + 0.32f * fabsf(u - 0.5f));
        float a = clamp01(1 - fabsf(d) / 0.05f) * clamp01((0.36f - fabsf(u - 0.5f)) * 40);
        a = clamp01(a * 3);
        r = lerp(r, 0.95f * n, a), g = lerp(g, 0.72f * n, a), b = lerp(b, 0.08f * n, a);
      }
      put(&px[((size_t)y * W + x) * 4], r, g, b);
    }
  return px;
}

/* wrapping paper: white with a pale pattern of stars and dots (the material's colour is the paper's) */
uint8_t *ws_tex_paper(void) {
  const int N = WS_PAPER_TEX;
  uint8_t *px = malloc((size_t)N * N * 4);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N * 4, v = (float)y / N * 4;
      int cu = (int)u, cv = (int)v;
      float fu = u - (float)cu - 0.5f, fv = v - (float)cv - 0.5f;
      float k = 1;
      if ((cu + cv) % 2 == 0) {
        /* a five-pointed star */
        float a = atan2f(fv, fu), r = sqrtf(fu * fu + fv * fv);
        float lobe = 0.16f + 0.1f * cosf(a * 5);
        if (r < lobe) k = 1.55f;
      } else {
        float r = sqrtf(fu * fu + fv * fv);
        if (r < 0.08f) k = 1.45f;
      }
      float n = 0.97f + 0.03f * fbm3(u * 8, v * 8, 4, 2);
      float c = 0.62f * k * n;
      put(&px[((size_t)y * N + x) * 4], c > 1 ? 1 : c, c > 1 ? 1 : c, c > 1 ? 1 : c);
    }
  return px;
}

static float flake(float x, float y, float s);
/* a big rug for the work floor, W x H texels (its aspect), a single snow crystal medallion, a border and a gold line,
 * a woven grain: field, border (linear 0..1 sRGB-ish values as bw_tex_rug's) */
uint8_t *ws_tex_rug(int W, int H, const float field[3], const float border[3]) {
  uint8_t *px = malloc((size_t)W * H * 4);
  float asp = (float)W / (float)H;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = (float)y / H;
      float fib = fbm3(u * 90 * asp, v * 90, 5, 2);
      float r = field[0], g = field[1], b = field[2];
      float e = fminf(fminf(u * asp, (1 - u) * asp), fminf(v, 1 - v)); /* distance to the edge, in rug heights */
      if (e < 0.07f) r = border[0], g = border[1], b = border[2];
      if (fabsf(e - 0.082f) < 0.006f || fabsf(e - 0.035f) < 0.004f) r = 0.92f, g = 0.72f, b = 0.25f;
      float iv = (v - 0.11f) / 0.78f, iu = (u * asp - 0.11f) / (asp - 0.22f); /* the field inside the border */
      if (e > 0.1f && iv > 0 && iv < 1 && iu > 0 && iu < 1) {
        float dx = (iu - 0.5f) * (asp - 0.22f), dy = (iv - 0.5f) * 0.78f;
        float rad = sqrtf(dx * dx + dy * dy);
        float gold = clamp01(1 - fabsf(rad - 0.336f) / 0.006f);
        gold += clamp01(1 - fabsf(rad - 0.351f) / 0.003f);
        r = lerp(r, 0.92f, gold), g = lerp(g, 0.67f, gold), b = lerp(b, 0.21f, gold);
        float c = 0.46f * flake(dx, dy, 0.303f);
        /* A pair of tapering gold flourishes either side of the central embroidery. */
        float t = (fabsf(dx) - 0.37f) / fmaxf(0.01f, asp * 0.5f - 0.51f);
        if (t > 0 && t < 1) {
          float arch = sinf(t * 3.141593f);
          float line = clamp01(1 - fabsf(fabsf(dy) - 0.065f * arch) / 0.009f);
          c += 0.68f * line * arch;
        }
        r = lerp(r, 0.97f, c * 0.85f), g = lerp(g, 0.92f, c * 0.85f), b = lerp(b, 0.82f, c * 0.85f);
      }
      float k = 0.86f + 0.28f * fib;
      put(&px[((size_t)y * W + x) * 4], r * k, g * k, b * k);
    }
  return px;
}
/* a crisp six-armed snowflake of radius s about (x, y): 1 on its arms, side branches and hub, 0 off them */
static float flake(float x, float y, float s) {
  float r = sqrtf(x * x + y * y) / s;
  if (r > 1.0f) return 0;
  float a = atan2f(y, x);
  float k = fmodf(a + 6.2831853f + 0.5235988f, 1.0471976f) - 0.5235988f; /* angle to the nearest arm */
  float arm = fabsf(sinf(k)) * r;                                        /* distance off the arm, in radii */
  float c = clamp01(1 - arm / 0.07f) * clamp01((1 - r) * 12);
  for (int b = 1; b <= 2; b++) { /* side branches, slanting out, at a third and two thirds */
    float br = 0.33f * (float)b + 0.05f;
    float along = r * cosf(k) - br, off = fabsf(r * sinf(k));
    if (along > 0 && along < 0.3f) c = fmaxf(c, clamp01(1 - fabsf(off - along * 0.9f) / 0.06f));
  }
  return clamp01(c + clamp01((0.14f - r) / 0.04f));
}

/* ── made ahead ────────────────────────────────────────────────────────────────────────────────────────────────────
 * The room's slowest textures are made under the loading screen before the room is built (bw_tex_prebake_step, a row
 * at a time, about budget_ms a call), and kept until their bw_tex_ call takes them (elfbowl's src/tex.c). Each is a
 * function of nothing but the pixel's place, so made ahead or made then, in one go or in rows, it is the same to the
 * bit. A texture asked for before it is made is made whole, as before. */
enum { PB_FLOOR, PB_WALL, PB_VIEW, PB_WINDOW, PB_COUNT };
static const struct { void (*rows)(uint8_t *px, int r0, int r1); int w, h; } PB_DEF[PB_COUNT] = {
  { floor_rows, BW_FLOOR_TEX, BW_FLOOR_TEX }, { wall_rows, BW_WALL_TEX, BW_WALL_TEX },
  { view_rows, BW_VIEW_TEX_W, BW_VIEW_TEX_H }, { window_rows, BW_WINDOW_TEX_W, BW_WINDOW_TEX_H },
};
static struct { uint8_t *px; int rows; bool taken; } PB[PB_COUNT];

static uint8_t *pixels(int w, int h) {
  uint8_t *px = malloc((size_t)w * h * 4);
  if (!px) CW_FATAL("workshop: out of memory making a texture");
  return px;
}
/* texture k: the one made ahead (once), or made now */
static uint8_t *pb_get(int k) {
  if (!PB[k].taken && PB[k].px && PB[k].rows == PB_DEF[k].h) {
    uint8_t *px = PB[k].px;
    PB[k].px = NULL, PB[k].taken = true;
    return px;
  }
  uint8_t *px = pixels(PB_DEF[k].w, PB_DEF[k].h);
  PB_DEF[k].rows(px, 0, PB_DEF[k].h);
  return px;
}

bool bw_tex_prebake_step(double budget_ms) {
  uint64_t t0 = cw_profile_now_ns();
  for (int k = 0; k < PB_COUNT; k++) {
    if (PB[k].taken) continue;
    if (!PB[k].px) PB[k].px = pixels(PB_DEF[k].w, PB_DEF[k].h);
    while (PB[k].rows < PB_DEF[k].h) {
      PB_DEF[k].rows(PB[k].px, PB[k].rows, PB[k].rows + 1);
      PB[k].rows++;
      if ((double)(cw_profile_now_ns() - t0) / 1e6 >= budget_ms) return false;
    }
  }
  return true;
}

uint8_t *bw_tex_floor(void) { return pb_get(PB_FLOOR); }
uint8_t *bw_tex_wall(void) { return pb_get(PB_WALL); }
uint8_t *bw_tex_view(void) { return pb_get(PB_VIEW); }
uint8_t *bw_tex_window(void) { return pb_get(PB_WINDOW); }
