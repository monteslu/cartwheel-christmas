/* elfbowl's painted surfaces (tex.h), games-for-dad bowling's with the workshop's Christmas ones added. Everything here is
 * procedural: value noise and a few shapes. */
#include "tex.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bowl.h"
#include "cartwheel/core.h"
#include "cartwheel/profile.h"

/* the pin's profile (a real pin, 15 in tall and 4.766 in across the belly, divided through) */
const float bw_pin_profile[BW_PIN_PROFILE_N][2] = {
  { 0.000f, 0.426f }, { 0.050f, 0.590f }, { 0.150f, 0.820f }, { 0.225f, 0.948f }, { 0.300f, 1.000f }, { 0.392f, 0.978f },
  { 0.483f, 0.870f }, { 0.575f, 0.640f }, { 0.640f, 0.480f }, { 0.690f, 0.392f }, { 0.740f, 0.400f }, { 0.800f, 0.470f },
  { 0.860f, 0.525f }, { 0.920f, 0.535f }, { 0.966f, 0.440f }, { 1.000f, 0.000f },
};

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

static void inlay(float *r, float *g, float *b, float a) {
  /* dark ebony-red inlay over the wood, a: 0..1 */
  *r = lerp(*r, 0.20f, a), *g = lerp(*g, 0.07f, a), *b = lerp(*b, 0.05f, a);
}

/* signed distance to a triangle pointing toward +along (the arrows), in px */
static float tri_mask(float x, float z, float cx, float tip_z, float len, float half_w) {
  if (z > tip_z || z < tip_z - len) return 0;
  float k = (tip_z - z) / len; /* 0 at the tip, 1 at the base */
  float hw = half_w * k;
  float d = hw - fabsf(x - cx);
  return clamp01(d / 1.2f + 0.5f) * clamp01((tip_z - z) / 1.2f) * clamp01((z - (tip_z - len)) / 1.2f);
}

/* rows r0 to r1 of the lane (each pixel is a function of its place alone: any split of the rows makes the same texture) */
static void lane_rows(uint8_t *px, int r0, int r1) {
  const int W = BW_LANE_TEX_W, H = BW_LANE_TEX_H;
  const float run = BW_LANE_LEN - BW_FOUL_Z;            /* px of lane the texture covers */
  const float board = BW_LANE_W / 39.0f;
  const float ft = (BW_PIN_ROW_Z - BW_FOUL_Z) / 60.0f;  /* this lane's foot along the run (it is 60 ft to the head pin) */
  for (int row = r0; row < r1; row++) {
    float along = ((float)row + 0.5f) / (float)H * run; /* px past the foul line */
    for (int col = 0; col < W; col++) {
      float x = ((float)col + 0.5f) / (float)W * BW_LANE_W - BW_LANE_W * 0.5f;
      int bi = (int)((x + BW_LANE_W * 0.5f) / board);
      if (bi > 38) bi = 38;
      float across = (x + BW_LANE_W * 0.5f) / board - (float)bi;
      /* maple to 16 ft and from the deck on, pine between */
      int pine = along > 16.5f * ft && along < (BW_PIN_ROW_Z - BW_FOUL_Z) - 2.5f * ft;
      /* end joints: each board in lengths, staggered */
      float seg_len = pine ? 9 * ft : 5 * ft;
      float off = rnd3(bi, 3, pine) * seg_len;
      int seg = (int)floorf((along + off) / seg_len);
      float r, g, b;
      wood(across, along + (float)seg * 311.0f, bi * 131 + seg * 17, pine, &r, &g, &b);
      /* the seams between boards and the end joints */
      float seam = fminf(across, 1 - across) * board;   /* px to the nearest board edge */
      float dj = fabsf(fmodf(along + off, seg_len));
      dj = fminf(dj, seg_len - dj);
      float dark = 0.22f * clamp01(1.0f - seam / 0.55f) + 0.16f * clamp01(1.0f - dj / 0.7f);
      r *= 1 - dark, g *= 1 - dark * 1.05f, b *= 1 - dark * 1.1f;
      /* the dots at 7 ft: boards 3, 5, 8, 11, 14 from each side */
      static const int dots[] = { 3, 5, 8, 11, 14 };
      for (int i = 0; i < 5; i++)
        for (int s = 0; s < 2; s++) {
          float bx = s ? BW_LANE_W * 0.5f - ((float)dots[i] - 0.5f) * board : -BW_LANE_W * 0.5f + ((float)dots[i] - 0.5f) * board;
          float d = sqrtf((x - bx) * (x - bx) + (along - 7 * ft) * (along - 7 * ft) * 0.6f);
          inlay(&r, &g, &b, clamp01((4.2f - d) / 1.0f));
        }
      /* the seven arrows, boards 5 to 35 by fives, in a chevron (the middle one furthest down the lane) */
      for (int i = 0; i < 7; i++) {
        float bx = -BW_LANE_W * 0.5f + ((float)(5 + 5 * i) - 0.5f) * board;
        float tip = (12.5f + 1.0f * (float)(3 - abs(i - 3))) * ft + 28;
        inlay(&r, &g, &b, tri_mask(x, along, bx, tip, 64, board * 0.85f) * 0.92f);
      }
      /* the pin spots on the deck: a dark ring round each spot */
      for (int i = 0; i < 10; i++) {
        float sx, sz;
        bw_pin_spot(i, &sx, &sz);
        float d = sqrtf((x - sx) * (x - sx) + (along - (sz - BW_FOUL_Z)) * (along - (sz - BW_FOUL_Z)));
        inlay(&r, &g, &b, clamp01((BW_PIN_R * 0.55f - fabsf(d - BW_PIN_R * 0.42f)) / 1.0f) * 0.75f);
      }
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
}

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void approach_rows(uint8_t *px, int y0, int y1) {
  const int W = BW_APPROACH_TEX_W, H = BW_APPROACH_TEX_H;
  const float half = BW_LANE_W * 0.5f + 156.0f; /* the approach runs under the gutters and the capping */
  const float len = BW_FOUL_Z - (-880.0f);
  const float board = BW_LANE_W / 39.0f;
  const float ft = (BW_PIN_ROW_Z - BW_FOUL_Z) / 60.0f;
  for (int row = y0; row < y1; row++) {
    float back = (1 - ((float)row + 0.5f) / (float)H) * len; /* px behind the foul line */
    for (int col = 0; col < W; col++) {
      float x = ((float)col + 0.5f) / (float)W * half * 2 - half;
      float fb = (x + half) / board;
      int bi = (int)floorf(fb);
      float across = fb - (float)bi;
      float seg_len = 7 * ft, off = rnd3(bi, 9, 1) * seg_len;
      int seg = (int)floorf((back + off) / seg_len);
      float r, g, b;
      wood(across, back + (float)seg * 517.0f, bi * 71 + seg * 29 + 5000, 0, &r, &g, &b);
      r = r * 1.02f, g = g * 1.03f, b = b * 1.04f; /* the approach is a paler maple */
      float seam = fminf(across, 1 - across) * board;
      float dj = fabsf(fmodf(back + off, seg_len));
      dj = fminf(dj, seg_len - dj);
      float dark = 0.2f * clamp01(1.0f - seam / 0.55f) + 0.14f * clamp01(1.0f - dj / 0.7f);
      r *= 1 - dark, g *= 1 - dark * 1.05f, b *= 1 - dark * 1.1f;
      /* two rows of dots, at 12 and 15 ft behind the line (scaled to this approach) */
      static const int dots[] = { 3, 5, 8, 11, 14, 20 };
      for (int rr = 0; rr < 2; rr++) {
        float dz = rr ? 0.72f * len : 0.48f * len;
        for (int i = 0; i < 6; i++)
          for (int s = 0; s < 2; s++) {
            if (dots[i] == 20 && s) continue;
            float bx = s ? BW_LANE_W * 0.5f - ((float)dots[i] - 0.5f) * board : -BW_LANE_W * 0.5f + ((float)dots[i] - 0.5f) * board;
            float d = sqrtf((x - bx) * (x - bx) + (back - dz) * (back - dz));
            inlay(&r, &g, &b, clamp01((5.0f - d) / 1.0f));
          }
      }
      /* the foul line: a dark band across the whole approach, at its far end */
      if (back < 9.0f) inlay(&r, &g, &b, clamp01((9.0f - back) / 1.0f) * clamp01(back / 1.0f + 0.2f) * 0.95f);
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
}

/* ── the ball ──────────────────────────────────────────────────────────── */

uint8_t *bw_tex_ball(int style) {
  const int W = BW_BALL_TEX_W, H = BW_BALL_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  /* three colours: the shell, the swirl and the pearl veins */
  static const float C[5][3][3] = {
    { { 0.03f, 0.06f, 0.30f }, { 0.36f, 0.10f, 0.62f }, { 0.55f, 0.75f, 1.00f } }, /* cobalt, violet, ice */
    { { 0.30f, 0.02f, 0.03f }, { 0.04f, 0.03f, 0.03f }, { 0.95f, 0.45f, 0.20f } }, /* red, black, flame */
    { { 0.02f, 0.22f, 0.12f }, { 0.01f, 0.06f, 0.05f }, { 0.55f, 0.95f, 0.60f } }, /* green */
    { { 0.45f, 0.22f, 0.02f }, { 0.20f, 0.05f, 0.02f }, { 1.00f, 0.85f, 0.45f } }, /* amber */
    { { 0.02f, 0.25f, 0.30f }, { 0.12f, 0.04f, 0.20f }, { 0.65f, 0.95f, 1.00f } }, /* teal */
  };
  const float (*c)[3] = C[style % 5];
  /* the finger holes: a thumb and two fingers, round the equator at u = 0.25 */
  float hole[3][3];
  const float hs[3][2] = { { 0.25f, 0.5f + 0.10f }, { 0.25f - 0.030f, 0.5f - 0.035f }, { 0.25f + 0.030f, 0.5f - 0.035f } };
  for (int i = 0; i < 3; i++) {
    float lon = hs[i][0] * 6.2831853f, lat = (hs[i][1] - 0.5f) * 3.14159265f;
    hole[i][0] = cosf(lat) * cosf(lon), hole[i][1] = sinf(lat), hole[i][2] = cosf(lat) * sinf(lon);
  }
  const float hr[3] = { 0.150f, 0.118f, 0.118f }; /* angular radii */
  for (int row = 0; row < H; row++) {
    float lat = (0.5f - ((float)row + 0.5f) / (float)H) * 3.14159265f;
    for (int col = 0; col < W; col++) {
      float lon = ((float)col + 0.5f) / (float)W * 6.2831853f;
      float p[3] = { cosf(lat) * cosf(lon), sinf(lat), cosf(lat) * sinf(lon) };
      /* swirls: a domain warped noise on the sphere (no seam) */
      float s = 2.2f + (float)style * 3.1f;
      float wx = fbm3(p[0] * 1.6f + s, p[1] * 1.6f, p[2] * 1.6f, 4), wy = fbm3(p[0] * 1.6f, p[1] * 1.6f + s, p[2] * 1.6f - 2, 4);
      float n = fbm3(p[0] * 2.2f + wx * 3.2f, p[1] * 2.2f + wy * 3.2f, p[2] * 2.2f + s, 5);
      float band = 0.5f + 0.5f * sinf(n * 18.0f);
      float vein = powf(clamp01(1 - fabsf(sinf(n * 31.0f + wx * 4))), 18.0f);
      float r = lerp(c[0][0], c[1][0], band), g = lerp(c[0][1], c[1][1], band), b = lerp(c[0][2], c[1][2], band);
      r = lerp(r, c[2][0], vein * 0.55f), g = lerp(g, c[2][1], vein * 0.55f), b = lerp(b, c[2][2], vein * 0.55f);
      /* sparkle flecks in the shell */
      if (rnd3(col, row, style) > 0.9985f) r += 0.25f, g += 0.25f, b += 0.3f;
      for (int i = 0; i < 3; i++) {
        float d = acosf(fminf(1, p[0] * hole[i][0] + p[1] * hole[i][1] + p[2] * hole[i][2]));
        if (d < hr[i]) {
          float k = d / hr[i];
          float depth = k < 0.78f ? 0.04f : lerp(0.04f, 0.35f, (k - 0.78f) / 0.22f); /* a dark well, a lit bevel */
          r = 0.02f + depth * 0.6f, g = 0.02f + depth * 0.55f, b = 0.025f + depth * 0.6f;
        }
      }
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
  return px;
}

/* ── the pin ───────────────────────────────────────────────────────────── */

uint8_t *bw_tex_pin(bool control_low) {
  const int W = BW_PIN_TEX_W, H = BW_PIN_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  for (int row = 0; row < H; row++) {
    /* row 0 is the top of the picture, which the lathe's v puts at the crown (read the other way up, the stripes
     * land round the belly: the control) */
    float h = 1 - ((float)row + 0.5f) / (float)H;
    if (control_low) h = 1 - h;
    for (int col = 0; col < W; col++) {
      float r = 0.955f, g = 0.950f, b = 0.925f;
      /* a faint wear toward the base */
      float wear = clamp01((0.06f - h) / 0.06f) * 0.10f;
      r -= wear, g -= wear, b -= wear * 0.8f;
      float in = 0;
      for (int s = 0; s < 2; s++) {
        float a0 = s ? BW_PIN_STRIPE_B0 : BW_PIN_STRIPE_A0, a1 = s ? BW_PIN_STRIPE_B1 : BW_PIN_STRIPE_A1;
        float d = fminf(h - a0, a1 - h) * (float)H;
        in = fmaxf(in, clamp01(d + 0.5f));
      }
      r = lerp(r, 0.78f, in), g = lerp(g, 0.07f, in), b = lerp(b, 0.10f, in);
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
  return px;
}

/* ── the room ──────────────────────────────────────────────────────────── */

uint8_t *bw_tex_carpet(void) {
  const int N = BW_CARPET_TEX;
  uint8_t *px = malloc((size_t)N * N * 4);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float fib = fbm3(u * 64, v * 64, 1, 2);
      float r = 0.050f + fib * 0.03f, g = 0.040f + fib * 0.025f, b = 0.090f + fib * 0.04f;
      /* a scatter of small shapes: rings and sticks in muted colours, tiling (the grid wraps) */
      int cx = x / 32, cy = y / 32;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          int gx = (cx + dx + 8) % 8, gy = (cy + dy + 8) % 8;
          float ox = (float)((cx + dx) * 32) + 6 + rnd3(gx, gy, 1) * 20, oy = (float)((cy + dy) * 32) + 6 + rnd3(gx, gy, 2) * 20;
          float d = sqrtf(((float)x - ox) * ((float)x - ox) + ((float)y - oy) * ((float)y - oy));
          int kind = (int)(rnd3(gx, gy, 3) * 3);
          static const float pal[3][3] = { { 0.55f, 0.20f, 0.35f }, { 0.15f, 0.40f, 0.55f }, { 0.60f, 0.45f, 0.15f } };
          float a = kind == 0 ? clamp01(1.5f - fabsf(d - 4.5f)) : kind == 1 ? clamp01(3.2f - d) : 0;
          if (kind == 2) {
            float ang = rnd3(gx, gy, 4) * 3.14159f, ddx = (float)x - ox, ddy = (float)y - oy;
            float along = ddx * cosf(ang) + ddy * sinf(ang), acr = -ddx * sinf(ang) + ddy * cosf(ang);
            a = clamp01(1.2f - fabsf(acr)) * clamp01(6 - fabsf(along));
          }
          const float *pc = pal[(int)(rnd3(gx, gy, 5) * 3) % 3];
          r = lerp(r, pc[0] * 0.55f, a * 0.8f), g = lerp(g, pc[1] * 0.55f, a * 0.8f), b = lerp(b, pc[2] * 0.55f, a * 0.8f);
        }
      put(&px[((size_t)y * N + x) * 4], r, g, b);
    }
  return px;
}

uint8_t *bw_tex_panel(int style) {
  const int W = BW_PANEL_TEX_W, H = BW_PANEL_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  static const float C[3][2][3] = { { { 0.10f, 0.04f, 0.22f }, { 0.95f, 0.55f, 0.20f } },
                                    { { 0.02f, 0.10f, 0.22f }, { 0.35f, 0.80f, 1.00f } },
                                    { { 0.16f, 0.03f, 0.08f }, { 1.00f, 0.75f, 0.35f } } };
  const float (*c)[3] = C[style % 3];
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = (float)y / H;
      float r = c[0][0] * (0.6f + 0.6f * v), g = c[0][1] * (0.6f + 0.6f * v), b = c[0][2] * (0.6f + 0.6f * v);
      /* sweeping arcs, like a ball's line curving into the pocket */
      float a = 0;
      for (int k = 0; k < 4; k++) {
        float cx = 0.2f + 0.2f * (float)k + (float)style * 0.07f, cy = 1.6f + 0.1f * (float)k;
        float d = sqrtf((u - cx) * (u - cx) * 16 + (v - cy) * (v - cy));
        float ring = 1.25f - 0.08f * (float)k;
        a = fmaxf(a, clamp01(1 - fabsf(d - ring) * 70) * (0.4f + 0.15f * (float)k));
      }
      /* a band of stripes along the foot */
      if (v > 0.82f && v < 0.9f) a = fmaxf(a, 0.35f * (fmodf(u * 40, 1) < 0.5f));
      r = lerp(r, c[1][0], a), g = lerp(g, c[1][1], a), b = lerp(b, c[1][2], a);
      put(&px[((size_t)y * W + x) * 4], r, g, b);
    }
  return px;
}

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void kick_rows(uint8_t *px, int y0, int y1) {
  /* the kickbacks beside the deck, painted for Christmas: forest green boards running along the deck (v), a candy-stripe
   * band along the top with a gold line under it, little gold stars along the boards; u runs up the panel */
  const int W = BW_KICK_TEX_W, H = BW_KICK_TEX_H, BOARDS = 5;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = (float)y / H, r, g, b;
      float bu = u / 0.84f * BOARDS;
      int board = (int)bu;
      float across = bu - (float)board;
      wood(across, (float)y * 3.0f, 40 + board, 0, &r, &g, &b);
      float l = (r + g + b) / 3;
      r = 0.05f + 0.12f * l, g = 0.26f + 0.3f * l, b = 0.12f + 0.12f * l;
      float seam = clamp01(1 - fminf(across, 1 - across) * 50);
      r = lerp(r, 0.02f, seam), g = lerp(g, 0.08f, seam), b = lerp(b, 0.04f, seam);
      /* a gold star in the middle of every other board, every so often along it */
      float sv = fmodf(v * 9 + (board % 2) * 0.5f, 1) - 0.5f, su = (across - 0.5f) * 0.84f / BOARDS * 9 * ((float)H / W) * 0.25f;
      float d = sqrtf(su * su + sv * sv), an = atan2f(sv, su), arm = 0.12f + 0.07f * cosf(an * 5);
      if (board % 2 == 1 && d < arm) r = 0.95f, g = 0.74f, b = 0.28f;
      if (u > 0.84f) {
        /* the candy stripe */
        float s = fmodf((u - 0.84f) * 3 + v * 40, 1);
        bool red = s < 0.5f;
        r = red ? 0.82f : 0.96f, g = red ? 0.06f : 0.94f, b = red ? 0.1f : 0.9f;
      } else if (u > 0.81f) r = 0.95f, g = 0.74f, b = 0.28f;
      put(&px[((size_t)y * W + x) * 4], r, g, b);
    }
}

/* ── brushed metal ─────────────────────────────────────────────────────── */

/* fine streaks along v (the brushing runs along the gutter): the tint (grey, near 1), or with rough the roughness in
 * green (three.js reads green) */
/* rows y0 to y1 (a function of the place alone, as the lane) */
static void brushed_rows(uint8_t *px, int y0, int y1, bool rough_map) {
  for (int y = y0; y < y1; y++)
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

/* rows r0 to r1 of an ornament (a function of the place and the arguments alone, as the lane) */
static void ornament_rows(uint8_t *px, int r0, int r1, float cr, float cg, float cb, int seed) {
  const int W = BW_BALL_TEX_W, H = BW_BALL_TEX_H;
  for (int row = r0; row < r1; row++) {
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

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void floor_rows(uint8_t *px, int y0, int y1) {
  /* the workshop's floor: wide oak planks, staggered ends, a warm honey finish; tiles in both directions */
  const int N = BW_FLOOR_TEX;
  const int PLANKS = 8;
  for (int y = y0; y < y1; y++)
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

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void rug_rows(uint8_t *px, int y0, int y1) {
  /* the crowd's rug: a deep red field, a green border with a gold line, white snowflakes; tiles once (u, v 0..1) */
  const int N = BW_RUG_TEX;
  for (int y = y0; y < y1; y++)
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
}

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void night_rows(uint8_t *px, int y0, int y1) {
  /* the masking panel: a winter night over snowy hills, a big moon, stars and falling snow, a candy-stripe foot */
  const int W = BW_PANEL_TEX_W, H = BW_PANEL_TEX_H;
  for (int y = y0; y < y1; y++)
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
}

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void wall_rows(uint8_t *px, int y0, int y1) {
  /* one bay of the workshop's wall (u along it, v up it, 0 at the floor): panelled wainscot, a cap rail, green striped
   * wallpaper with little gold stars, a crown moulding */
  const int N = BW_WALL_TEX;
  for (int y = y0; y < y1; y++)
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

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void window_rows(uint8_t *px, int y0, int y1) {
  /* a window's view: a snowy night, a pine on a hill, falling snow; the glazing bars drawn in */
  const int W = BW_WINDOW_TEX_W, H = BW_WINDOW_TEX_H;
  for (int y = y0; y < y1; y++)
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

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void curtain_rows(uint8_t *px, int y0, int y1) {
  /* red velvet stage curtain behind the deck: deep folds, a gold fringe along its foot */
  const int N = BW_CURTAIN_TEX;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = 1 - (float)y / N;
      float fold = 0.5f + 0.5f * cosf(u * 6.2831853f * 3 + 0.6f * sinf(u * 6.2831853f * 7));
      float k = 0.35f + 0.65f * powf(fold, 0.7f);
      float r = 0.62f * k, g = 0.03f * k, b = 0.07f * k;
      if (v < 0.07f) { float f = 0.75f + 0.25f * sinf(u * 6.2831853f * 60); r = 0.95f * f, g = 0.72f * f, b = 0.28f * f; }
      put(&px[((size_t)y * N + x) * 4], r, g, b);
    }
}

/* rows y0 to y1 (a function of the place alone, as the lane) */
static void ceiling_rows(uint8_t *px, int y0, int y1) {
  /* the ceiling: tongue-and-groove boards painted a warm cream, a soft grain showing through; tiles both ways */
  const int N = BW_CEIL_TEX;
  const int BOARDS = 6;
  for (int y = y0; y < y1; y++)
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
}

/* rows y0 to y1 of the view (a function of the place alone, as the lane) */
static void view_rows(uint8_t *px, int y0, int y1) {
  /* the big window's view out of the workshop: a deep blue evening over snowy hills, a big moon, pines, the village's
   * lit windows, a sleigh's trail of stars, snow falling; u across, v up */
  const int W = BW_VIEW_TEX_W, H = BW_VIEW_TEX_H;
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

/* ── baked ahead ─────────────────────────────────────────────────────────────────────────────────────────────────
 * The textures that take longest are made under the loading screen before the alley is built (bw_tex_prebake_step,
 * a band of rows at a time, a few tens of milliseconds a frame), and kept until their bw_tex_ call takes them. Each is
 * a function of nothing but the pixel's place (and an ornament's arguments), so made ahead or made then, in one go or
 * in bands, it is the same to the bit. A texture asked for before it is baked is made whole, as before. */
const float BW_SEAT_ORNAMENT[4][3] = { { 0.80f, 0.05f, 0.06f }, { 0.06f, 0.22f, 0.85f }, { 0.05f, 0.55f, 0.14f }, { 0.95f, 0.65f, 0.04f } };
#define ORN_ROWS(k) \
  static void orn##k##_rows(uint8_t *px, int r0, int r1) { \
    ornament_rows(px, r0, r1, BW_SEAT_ORNAMENT[k][0], BW_SEAT_ORNAMENT[k][1], BW_SEAT_ORNAMENT[k][2], k); \
  }
ORN_ROWS(0)
ORN_ROWS(1)
ORN_ROWS(2)
ORN_ROWS(3)
static void brushed0_rows(uint8_t *px, int r0, int r1) { brushed_rows(px, r0, r1, false); }
static void brushed1_rows(uint8_t *px, int r0, int r1) { brushed_rows(px, r0, r1, true); }
enum { PB_APPROACH, PB_BRUSHED0, PB_BRUSHED1, PB_KICK, PB_CURTAIN, PB_LANE, PB_VIEW, PB_NIGHT, PB_WALL, PB_FLOOR, PB_WINDOW, PB_CEILING,
       PB_RUG, PB_ORN, PB_COUNT = PB_ORN + 4 };
static const struct { void (*rows)(uint8_t *px, int r0, int r1); int w, h; } PB_DEF[PB_COUNT] = {
  { approach_rows, BW_APPROACH_TEX_W, BW_APPROACH_TEX_H }, { brushed0_rows, BW_BRUSHED_TEX, BW_BRUSHED_TEX },
  { brushed1_rows, BW_BRUSHED_TEX, BW_BRUSHED_TEX }, { kick_rows, BW_KICK_TEX_W, BW_KICK_TEX_H }, { curtain_rows, BW_CURTAIN_TEX, BW_CURTAIN_TEX },
  { lane_rows, BW_LANE_TEX_W, BW_LANE_TEX_H }, { view_rows, BW_VIEW_TEX_W, BW_VIEW_TEX_H },
  { night_rows, BW_PANEL_TEX_W, BW_PANEL_TEX_H }, { wall_rows, BW_WALL_TEX, BW_WALL_TEX },
  { floor_rows, BW_FLOOR_TEX, BW_FLOOR_TEX }, { window_rows, BW_WINDOW_TEX_W, BW_WINDOW_TEX_H },
  { ceiling_rows, BW_CEIL_TEX, BW_CEIL_TEX }, { rug_rows, BW_RUG_TEX, BW_RUG_TEX },
  { orn0_rows, BW_BALL_TEX_W, BW_BALL_TEX_H }, { orn1_rows, BW_BALL_TEX_W, BW_BALL_TEX_H },
  { orn2_rows, BW_BALL_TEX_W, BW_BALL_TEX_H }, { orn3_rows, BW_BALL_TEX_W, BW_BALL_TEX_H },
};
static struct { uint8_t *px; int rows; bool taken; } PB[PB_COUNT];

static uint8_t *pixels(int w, int h) {
  uint8_t *px = malloc((size_t)w * h * 4);
  if (!px) CW_FATAL("elfbowl: out of memory making a texture");
  return px;
}
/* texture k: the one baked ahead (once), or made now */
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

bool bw_tex_prebake_step(double budget_ms, int *done, int *total) {
  CW_PROFILE_SCOPE("elfbowl.prebake");
  uint64_t t0 = cw_profile_now_ns();
  for (int k = 0; k < PB_COUNT; k++) {
    if (PB[k].taken) continue;
    if (!PB[k].px) PB[k].px = pixels(PB_DEF[k].w, PB_DEF[k].h);
    bool over = false;
    while (PB[k].rows < PB_DEF[k].h && !over) {
      PB_DEF[k].rows(PB[k].px, PB[k].rows, PB[k].rows + 1);
      PB[k].rows++;
      over = (double)(cw_profile_now_ns() - t0) / 1e6 >= budget_ms;
    }
    if (over) break;
  }
  /* the bar: the rows made of all of them */
  int d = 0, t = 0;
  for (int k = 0; k < PB_COUNT; k++) t += PB_DEF[k].h, d += PB[k].taken ? PB_DEF[k].h : PB[k].rows;
  if (done) *done = d;
  if (total) *total = t;
  return d == t;
}

uint8_t *bw_tex_approach(void) { return pb_get(PB_APPROACH); }
uint8_t *bw_tex_brushed(bool rough_map) { return pb_get(rough_map ? PB_BRUSHED1 : PB_BRUSHED0); }
uint8_t *bw_tex_kick(void) { return pb_get(PB_KICK); }
uint8_t *bw_tex_curtain(void) { return pb_get(PB_CURTAIN); }
uint8_t *bw_tex_lane(void) { return pb_get(PB_LANE); }
uint8_t *bw_tex_view(void) { return pb_get(PB_VIEW); }
uint8_t *bw_tex_night(void) { return pb_get(PB_NIGHT); }
uint8_t *bw_tex_wall(void) { return pb_get(PB_WALL); }
uint8_t *bw_tex_floor(void) { return pb_get(PB_FLOOR); }
uint8_t *bw_tex_window(void) { return pb_get(PB_WINDOW); }
uint8_t *bw_tex_ceiling(void) { return pb_get(PB_CEILING); }
uint8_t *bw_tex_rug(void) { return pb_get(PB_RUG); }
/* a seat's ornament (BW_SEAT_ORNAMENT[seed], seed 0 to 3) is baked ahead; any other is made now */
uint8_t *bw_tex_ornament(float cr, float cg, float cb, int seed) {
  if (seed >= 0 && seed < 4 && cr == BW_SEAT_ORNAMENT[seed][0] && cg == BW_SEAT_ORNAMENT[seed][1] && cb == BW_SEAT_ORNAMENT[seed][2])
    return pb_get(PB_ORN + seed);
  uint8_t *px = pixels(BW_BALL_TEX_W, BW_BALL_TEX_H);
  ornament_rows(px, 0, BW_BALL_TEX_H, cr, cg, cb, seed);
  return px;
}
