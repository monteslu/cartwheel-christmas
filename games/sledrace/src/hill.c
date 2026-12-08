/* The three hills, built from their tables: a centreline through control points (Catmull-Rom, resampled every metre),
 * the fall along it from a grade profile, the lane's width, the racing line, and what stands on the course (ramps,
 * presents, candy-cane gates, snowmen). Everything else (the land, the trees, the cabins) is placed by the game from
 * sim_ground_height, so it stands on the same snow the sleds slide on. */
#include <math.h>
#include <string.h>

#include "sim.h"

typedef struct {
  const char *name;
  int npts;
  float pts[16][2];          /* control points, x z: the first is the top of the start pad */
  int ngrade;
  float grade[12][2];        /* (share of the course, drop per metre) */
  float w;                   /* the lane's half width */
  int nramps;
  float ramps[RAMP_MAX][5];  /* (share of the course at the lip, kicker length, height, d0, d1) */
  float present_every;       /* metres between rows of presents */
  int snowmen;
  int gates;
} hill_def;

static const hill_def HILL[HILLS] = {
  { /* Cocoa Bend: wide and gentle, bright morning */
    .name = "Cocoa Bend", .npts = 12,
    .pts = { { 0, -20 }, { 0, 60 }, { 26, 170 }, { -18, 290 }, { -58, 390 }, { -16, 510 }, { 46, 610 }, { 40, 730 }, { -18, 840 },
             { -30, 950 }, { -4, 1060 }, { 0, 1180 } },
    .ngrade = 7, .grade = { { 0, 0.12f }, { 0.15f, 0.2f }, { 0.35f, 0.15f }, { 0.5f, 0.22f }, { 0.7f, 0.14f }, { 0.85f, 0.19f }, { 1, 0.12f } },
    .w = 7.2f, .nramps = 2, .ramps = { { 0.30f, 8, 0.9f, -7.2f, 7.2f }, { 0.72f, 9, 1.2f, -7.2f, 7.2f } },
    .present_every = 64, .snowmen = 10, .gates = 8 },
  { /* Pinewood Run: through the firs, tighter, golden afternoon */
    .name = "Pinewood Run", .npts = 14,
    .pts = { { 0, -20 }, { 0, 50 }, { 40, 140 }, { 70, 240 }, { 20, 330 }, { -50, 400 }, { -70, 500 }, { -20, 590 }, { 50, 660 },
             { 60, 780 }, { 0, 880 }, { -40, 990 }, { -10, 1110 }, { -6, 1230 } },
    .ngrade = 8, .grade = { { 0, 0.14f }, { 0.12f, 0.22f }, { 0.3f, 0.16f }, { 0.45f, 0.24f }, { 0.6f, 0.17f }, { 0.75f, 0.26f }, { 0.9f, 0.18f }, { 1, 0.13f } },
    .w = 6.4f, .nramps = 3, .ramps = { { 0.22f, 8, 0.9f, -6.4f, 0.4f }, { 0.22f, 10, 1.6f, 1.3f, 6.4f }, { 0.64f, 10, 1.4f, -6.4f, 6.4f } },
    .present_every = 60, .snowmen = 12, .gates = 9 },
  { /* Lantern Ridge: the longest, sunset, string lights and the giant jump */
    .name = "Lantern Ridge", .npts = 15,
    .pts = { { 0, -20 }, { 0, 50 }, { -30, 150 }, { -80, 240 }, { -60, 350 }, { 10, 420 }, { 70, 500 }, { 60, 610 }, { 0, 700 },
             { -40, 800 }, { -20, 900 }, { 40, 990 }, { 50, 1100 }, { 10, 1200 }, { 6, 1320 } },
    .ngrade = 9, .grade = { { 0, 0.13f }, { 0.1f, 0.2f }, { 0.25f, 0.17f }, { 0.4f, 0.24f }, { 0.52f, 0.15f }, { 0.65f, 0.22f }, { 0.78f, 0.16f }, { 0.9f, 0.25f }, { 1, 0.13f } },
    .w = 6.8f, .nramps = 4, .ramps = { { 0.18f, 8, 1.0f, -6.8f, 6.8f }, { 0.42f, 10, 1.5f, -6.8f, -0.4f }, { 0.42f, 8, 0.9f, 0.4f, 6.8f }, { 0.80f, 12, 2.0f, -6.8f, 6.8f } },
    .present_every = 66, .snowmen = 12, .gates = 10 },
};

const char *sim_hill_name(int id) { return HILL[id < 0 || id >= HILLS ? 0 : id].name; }

static float clampf_(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float sstep(float a, float b, float x) {
  float t = clampf_((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}

/* a hash and value noise for the land (deterministic: integer arithmetic and plain float ops) */
static float hash2(int x, int y, int s) {
  uint32_t h = (uint32_t)x * 0x27d4eb2du ^ (uint32_t)y * 0x165667b1u ^ (uint32_t)s * 0x9e3779b1u;
  h = (h ^ (h >> 15)) * 0x85ebca6bu;
  h = (h ^ (h >> 13)) * 0xc2b2ae35u;
  h ^= h >> 16;
  return (float)(h >> 8) / 16777216.0f;
}
static float vnoise(float x, float y, int s) {
  float fx = floorf(x), fy = floorf(y);
  int xi = (int)fx, yi = (int)fy;
  float u = x - fx, v = y - fy;
  u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
  float a = hash2(xi, yi, s), b = hash2(xi + 1, yi, s), c = hash2(xi, yi + 1, s), d = hash2(xi + 1, yi + 1, s);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
static float fbm(float x, float y, int s) { return vnoise(x, y, s) * 0.55f + vnoise(x * 2.1f, y * 2.1f, s + 7) * 0.3f + vnoise(x * 4.3f, y * 4.3f, s + 13) * 0.15f; }

int sim_sample(const sim_hill *h, float s) {
  int i = (int)floorf(s + PRE_S);
  return i < 0 ? 0 : i > h->n - 2 ? h->n - 2 : i;
}
float sim_lerp_at(const sim_hill *h, const float *a, float s) {
  int i = sim_sample(h, s);
  float t = clampf_(s + PRE_S - (float)i, 0, 1);
  return a[i] + (a[i + 1] - a[i]) * t;
}
float sim_width(const sim_hill *h, float s) { return sim_lerp_at(h, h->w, s); }
float sim_grade(const sim_hill *h, float s) {
  int i = sim_sample(h, s);
  return h->y[i] - h->y[i + 1];
}

void sim_world(const sim_hill *h, float s, float d, float *x, float *z) {
  int i = sim_sample(h, s);
  float t = clampf_(s + PRE_S - (float)i, 0, 1);
  float cx = h->x[i] + (h->x[i + 1] - h->x[i]) * t, cz = h->z[i] + (h->z[i + 1] - h->z[i]) * t;
  float tx = h->tx[i] + (h->tx[i + 1] - h->tx[i]) * t, tz = h->tz[i] + (h->tz[i + 1] - h->tz[i]) * t;
  float l = sqrtf(tx * tx + tz * tz);
  if (l > 1e-6f) tx /= l, tz /= l;
  *x = cx - tz * d;
  *z = cz + tx * d;
}

/* the cross-section: a shallow dish across the lane, then the berm */
static float section(float d, float w) {
  float ad = fabsf(d), y = 0.010f * (ad < w ? ad : w) * (ad < w ? ad : w);
  if (ad > w) {
    float e = ad - w;
    if (e > BERM) e = BERM;
    y += 0.02f * w * e + 0.12f * e * e;
  }
  return y;
}
static float berm_top(float w) { return 0.010f * w * w + 0.02f * w * BERM + 0.12f * BERM * BERM; }

static float ramp_height(const sim_hill *h, float s, float d) {
  float y = 0;
  for (int r = 0; r < h->ramps; r++) {
    const sim_ramp *rp = &h->ramp[r];
    if (s < rp->s - rp->len || s >= rp->s) continue;
    float u = (s - (rp->s - rp->len)) / rp->len;
    float side = sstep(rp->d0 - 1.2f, rp->d0, d) * (1 - sstep(rp->d1, rp->d1 + 1.2f, d));
    float k = rp->h * u * u * side;
    if (k > y) y = k;
  }
  return y;
}

float sim_surface(const sim_hill *h, float s, float d) {
  float c = sim_lerp_at(h, h->y, s), w = sim_width(h, s);
  return c + section(d, w) + ramp_height(h, s, d);
}

void sim_nearest(const sim_hill *h, float x, float z, float *s, float *d) {
  int best = 0;
  float bd = 1e30f;
  for (int i = 0; i < h->n; i += 6) {
    float dx = x - h->x[i], dz = z - h->z[i], q = dx * dx + dz * dz;
    if (q < bd) bd = q, best = i;
  }
  int lo = best - 8 < 0 ? 0 : best - 8, hi = best + 8 > h->n - 1 ? h->n - 1 : best + 8;
  for (int i = lo; i <= hi; i++) {
    float dx = x - h->x[i], dz = z - h->z[i], q = dx * dx + dz * dz;
    if (q < bd) bd = q, best = i;
  }
  /* project onto the segment toward the nearer neighbour */
  float dx = x - h->x[best], dz = z - h->z[best];
  float along = dx * h->tx[best] + dz * h->tz[best];
  float ss = (float)best - PRE_S + along;
  float lo_s = -PRE_S, hi_s = (float)(h->n - 1) - PRE_S;
  *s = ss < lo_s ? lo_s : ss > hi_s ? hi_s : ss;
  *d = -dx * h->tz[best] + dz * h->tx[best];
}

float sim_ground_height(const sim_hill *h, float x, float z) {
  float s, d;
  sim_nearest(h, x, z, &s, &d);
  float w = sim_width(h, s), ad = fabsf(d);
  if (ad <= w + BERM) return sim_surface(h, s, d);
  float c = sim_lerp_at(h, h->y, s), top = c + berm_top(w), e = ad - w - BERM;
  /* the land rises gently away from the course, rolling; past 60 m it climbs into the valley's sides */
  float roll = (fbm(x * 0.018f, z * 0.018f, 11 + h->id * 5) - 0.45f) * 9.0f;
  return top + 0.10f * e + 0.0025f * e * e + roll * sstep(0, 26, e) + sstep(40, 120, e) * 14.0f * fbm(x * 0.006f, z * 0.006f, 3 + h->id);
}

/* ── building a hill ─────────────────────────────────────────────── */

static void cr(const float *p0, const float *p1, const float *p2, const float *p3, float t, float *o) {
  float t2 = t * t, t3 = t2 * t;
  for (int k = 0; k < 2; k++)
    o[k] = 0.5f * ((2 * p1[k]) + (-p0[k] + p2[k]) * t + (2 * p0[k] - 5 * p1[k] + 4 * p2[k] - p3[k]) * t2 + (-p0[k] + 3 * p1[k] - 3 * p2[k] + p3[k]) * t3);
}

static float grade_at(const hill_def *def, float f) {
  if (f <= def->grade[0][0]) return def->grade[0][1];
  for (int i = 1; i < def->ngrade; i++)
    if (f <= def->grade[i][0]) {
      float u = (f - def->grade[i - 1][0]) / (def->grade[i][0] - def->grade[i - 1][0]);
      u = u * u * (3 - 2 * u);
      return def->grade[i - 1][1] + (def->grade[i][1] - def->grade[i - 1][1]) * u;
    }
  return def->grade[def->ngrade - 1][1];
}

void sim_build_hill(sim_hill *h, int id) {
  memset(h, 0, sizeof *h);
  h->id = id;
  const hill_def *def = &HILL[id];
  /* a dense polyline through the control points, the ends extended straight */
  enum { SUB = 64, DENSE = 16 * SUB + 2 };
  static float px[DENSE], pz[DENSE];
  int np = 0;
  float ext0[2] = { 2 * def->pts[0][0] - def->pts[1][0], 2 * def->pts[0][1] - def->pts[1][1] };
  int L = def->npts - 1;
  float extn[2] = { 2 * def->pts[L][0] - def->pts[L - 1][0], 2 * def->pts[L][1] - def->pts[L - 1][1] };
  for (int seg = 0; seg < L; seg++) {
    const float *p0 = seg == 0 ? ext0 : def->pts[seg - 1], *p1 = def->pts[seg], *p2 = def->pts[seg + 1], *p3 = seg + 2 > L ? extn : def->pts[seg + 2];
    for (int k = 0; k < SUB; k++) {
      float o[2];
      cr(p0, p1, p2, p3, (float)k / SUB, o);
      px[np] = o[0], pz[np] = o[1], np++;
    }
  }
  px[np] = def->pts[L][0], pz[np] = def->pts[L][1], np++;
  /* resample every metre */
  int n = 0, j = 0;
  float acc = 0, want = 0;
  h->x[n] = px[0], h->z[n] = pz[0], n++;
  want = 1;
  while (j < np - 1 && n < TRACK_MAX) {
    float sx = px[j + 1] - px[j], sz = pz[j + 1] - pz[j], sl = sqrtf(sx * sx + sz * sz);
    if (acc + sl >= want) {
      float t = (want - acc) / sl;
      h->x[n] = px[j] + sx * t, h->z[n] = pz[j] + sz * t, n++;
      want += 1;
    } else {
      acc += sl, j++;
    }
  }
  /* and the runout, straight on */
  float ex = h->x[n - 1] - h->x[n - 2], ez = h->z[n - 1] - h->z[n - 2], el = sqrtf(ex * ex + ez * ez);
  ex /= el, ez /= el;
  int course_end = n;
  for (int k = 1; k <= (int)RUNOUT + 20 && n < TRACK_MAX; k++) h->x[n] = h->x[course_end - 1] + ex * k, h->z[n] = h->z[course_end - 1] + ez * k, n++;
  h->n = n;
  h->len = (float)(course_end - 1) - PRE_S;
  /* tangents (smoothed over 3 m either way) and curvature (over 8 m) */
  for (int i = 0; i < n; i++) {
    int a = i - 3 < 0 ? 0 : i - 3, b = i + 3 > n - 1 ? n - 1 : i + 3;
    float tx = h->x[b] - h->x[a], tz = h->z[b] - h->z[a], l = sqrtf(tx * tx + tz * tz);
    h->tx[i] = tx / l, h->tz[i] = tz / l;
  }
  for (int i = 0; i < n; i++) {
    int a = i - 8 < 0 ? 0 : i - 8, b = i + 8 > n - 1 ? n - 1 : i + 8;
    float cross = h->tx[a] * h->tz[b] - h->tz[a] * h->tx[b];
    h->k[i] = b > a ? -cross / (float)(b - a) : 0;
  }
  /* the fall: the grade profile, flat on the pad, rolling a little, steeper just past each ramp (a landing slope),
   * climbing in the runout so the sleds come to a stop */
  for (int r = 0; r < def->nramps; r++) {
    h->ramp[r] = (sim_ramp){ .s = def->ramps[r][0] * h->len, .len = def->ramps[r][1], .h = def->ramps[r][2], .d0 = def->ramps[r][3], .d1 = def->ramps[r][4] };
  }
  h->ramps = def->nramps;
  h->y[0] = 0;
  for (int i = 1; i < n; i++) {
    float s = (float)i - PRE_S, g;
    if (s < 0) g = 0.02f;
    else if (s > h->len) g = 0.02f - 0.12f * sstep(h->len, h->len + 30, s);
    else {
      g = grade_at(def, s / h->len) * sstep(0, 25, s) + 0.02f * (1 - sstep(0, 25, s));
      g += 0.025f * cw_sin(s * 0.11f) * sstep(20, 60, s) * (1 - sstep(h->len - 60, h->len - 20, s));
      for (int r = 0; r < h->ramps; r++) {
        float u = s - h->ramp[r].s;
        if (u > -h->ramp[r].len - 4 && u < 0) g *= 0.7f; /* the run in is calmer */
        if (u >= 0 && u < 34) g += 0.07f * sstep(0, 4, u) * (1 - sstep(16, 34, u)) * (0.6f + 0.4f * h->ramp[r].h / 2.0f);
      }
    }
    h->y[i] = h->y[i - 1] - g;
  }
  /* width: the pad and the runout are wider */
  for (int i = 0; i < n; i++) {
    float s = (float)i - PRE_S;
    h->w[i] = def->w + 3.0f * (1 - sstep(-4, 30, s)) + 6.0f * sstep(h->len, h->len + 20, s);
  }
  /* the racing line: the inside of the turn ahead, smoothed */
  static float raw[TRACK_MAX];
  for (int i = 0; i < n; i++) {
    float ka = 0;
    int c = 0;
    for (int k = 10; k <= 40; k += 3) {
      int q = i + k > n - 1 ? n - 1 : i + k;
      ka += h->k[q], c++;
    }
    ka /= (float)c;
    float lim = 0.6f * h->w[i];
    raw[i] = clampf_(-ka * 650.0f, -lim, lim);
  }
  for (int i = 0; i < n; i++) {
    float a = 0;
    int c = 0;
    for (int k = -18; k <= 18; k++) {
      int q = i + k < 0 ? 0 : i + k > n - 1 ? n - 1 : i + k;
      a += raw[q], c++;
    }
    h->line[i] = a / (float)c;
  }
  /* bounds */
  h->minx = h->maxx = h->x[0], h->minz = h->maxz = h->z[0];
  for (int i = 0; i < n; i++) {
    if (h->x[i] < h->minx) h->minx = h->x[i];
    if (h->x[i] > h->maxx) h->maxx = h->x[i];
    if (h->z[i] < h->minz) h->minz = h->z[i];
    if (h->z[i] > h->maxz) h->maxz = h->z[i];
  }
  /* what stands on the course, from a seeded generator (the same every run) */
  cw_rng rng;
  cw_rng_seed(&rng, 0x5ed0 + (uint64_t)id * 977);
#define NEAR_RAMP(s_, before, after) ({ bool nr_ = false; for (int r_ = 0; r_ < h->ramps; r_++) { float u_ = (s_) - h->ramp[r_].s; if (u_ > -h->ramp[r_].len - (before) && u_ < (after)) nr_ = true; } nr_; })
  /* candy-cane gates: on the inside of the sharpest turns, spaced out */
  for (int g = 0; g < def->gates; g++) {
    float best = 0, bs = -1;
    for (float s = 60; s < h->len - 60; s += 2) {
      int i = sim_sample(h, s);
      float k = fabsf(h->k[i]);
      bool clear = !NEAR_RAMP(s, 20, 30);
      for (int q = 0; q < h->gates && clear; q++)
        if (fabsf(h->gate[q].s - s) < 70) clear = false;
      if (clear && k > best) best = k, bs = s;
    }
    if (bs < 0) break;
    int i = sim_sample(h, bs);
    float side = h->k[i] > 0 ? -1.0f : 1.0f; /* the inside */
    h->gate[h->gates++] = (sim_spot){ bs, side * (h->w[i] - GATE_HALF - 1.0f) };
  }
  /* presents: a few tempting lines of three, a gentle curve off the racing line (steer out for them, or keep the
   * line): spaced well apart so each one is a choice, never a carpet */
  for (float s = 60; s < h->len - 40 && h->presents + 3 <= PRESENT_MAX; s += def->present_every) {
    if (NEAR_RAMP(s, 10, 22)) { s += 16 - def->present_every; continue; }
    bool by_gate = false;
    for (int q = 0; q < h->gates; q++)
      if (fabsf(h->gate[q].s - s) < 18) by_gate = true;
    if (by_gate) { s += 20 - def->present_every; continue; }
    int i = sim_sample(h, s);
    float w = h->w[i], side = cw_rng_int(&rng, 0, 1) ? 1.0f : -1.0f;
    float c = h->line[i] + side * cw_rng_range(&rng, 1.5f, 3.5f);
    int pattern = cw_rng_int(&rng, 0, 1);
    for (int k = 0; k < 3; k++) {
      float ss = s + (float)k * 4.5f, d;
      if (pattern == 0) d = c + side * (float)k * 1.2f;   /* drifting out: a curve to follow */
      else d = c + side * 1.0f * cw_sin((float)k * 1.2f); /* an arc */
      d = clampf_(d, -w + 1.2f, w - 1.2f);
      h->present[h->presents++] = (sim_spot){ ss, d };
    }
  }
  /* snowmen: at the lane's edges, a few in the open on the straights (steer round them) */
  for (int k = 0; k < def->snowmen && h->snowmen < SNOWMAN_MAX; k++) {
    for (int tries = 0; tries < 40; tries++) {
      float s = cw_rng_range(&rng, 50, h->len - 40);
      int i = sim_sample(h, s);
      float w = h->w[i];
      float d = (k % 3 == 2) ? cw_rng_range(&rng, -w * 0.4f, w * 0.4f) : (cw_rng_int(&rng, 0, 1) ? 1.0f : -1.0f) * (w - cw_rng_range(&rng, 0.8f, 1.8f));
      bool ok = !NEAR_RAMP(s, 12, 28);
      for (int q = 0; q < h->presents && ok; q++)
        if (fabsf(h->present[q].s - s) < 6 && fabsf(h->present[q].d - d) < 3) ok = false;
      for (int q = 0; q < h->gates && ok; q++)
        if (fabsf(h->gate[q].s - s) < 20) ok = false;
      for (int q = 0; q < h->snowmen && ok; q++)
        if (fabsf(h->snowman[q].s - s) < 25) ok = false;
      if (k % 3 == 2 && fabsf(h->line[i] - d) < 1.2f) ok = false; /* never square on the line */
      if (!ok) continue;
      h->snowman[h->snowmen++] = (sim_spot){ s, d };
      break;
    }
  }
#undef NEAR_RAMP
}
