/* carols: the rules (sim.h). */
#include "sim.h"

#include <math.h>
#include <string.h>

#define MAX_TOG 8

static uint32_t rnd(cn_game *g) {
  uint32_t x = g->rng ? g->rng : 0x9e3779b9u;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return g->rng = x;
}
static float frand(cn_game *g) { return (float)(rnd(g) & 0xffffff) / 16777216.0f; }
static float gauss(cn_game *g) {
  float a = frand(g) + frand(g) + frand(g) + frand(g) - 2.0f; /* about a normal of sd 0.58 */
  return a * 1.73f;
}

const cn_note *cn_note_of(const cn_game *g, int p, int k) { return &g->song->part[p][g->s[p].idx[k]]; }
int cn_note_kind(const cn_game *g, const cn_note *n) { return g->bells && n->kind == CN_BELL ? CN_BELL : CN_STAR; }

static void ev(cn_game *g, int kind, int singer, int house, int value) {
  if (g->nev < CN_MAX_EVENTS) g->ev[g->nev++] = (cn_event){ (uint8_t)kind, (uint8_t)singer, (uint8_t)house, (uint8_t)value, g->t };
}
static bool counts(const cn_game *g, int p) { return g->people == 0 || !g->s[p].cpu; }
static float note_worth(const cn_note *n) { return 1.0f + ((n->flags & CN_HOLD) ? 0.5f : 0.0f); }

void cn_start_simple(cn_game *g, int song_i, bool few, bool bells, int people, int cpu_level, uint32_t seed) {
  int who[CN_PARTS];
  for (int p = 0; p < CN_PARTS; p++) who[p] = p < people ? -1 : cpu_level;
  cn_start(g, song_i, few, bells, who, seed);
}

void cn_start(cn_game *g, int song_i, bool few, bool bells, const int who[CN_PARTS], uint32_t seed) {
  memset(g, 0, sizeof *g);
  if (song_i < 0 || song_i >= CN_SONGS) song_i = 0;
  g->song_i = song_i, g->song = &CN_SONG[song_i], g->few = few, g->bells = bells && g->song->bells;
  for (int p = 0; p < CN_PARTS; p++) g->people += who[p] < 0;
  for (int p = 0; p < CN_PARTS; p++) g->s[p].cpu = who[p] >= 0;
  g->rng = seed * 2654435761u + 1u;
  g->t = -100000;
  static const float SIGMA[3] = { 55, 38, 16 }, DROP[3] = { 0.07f, 0.03f, 0.0f };
  for (int p = 0; p < CN_PARTS; p++) {
    cn_singer *s = &g->s[p];
    s->level = who[p] < 0 ? 0 : who[p] > 2 ? 2 : who[p];
    s->holding = -1;
    s->last_hit_t = s->last_miss_t = -100000;
    for (int k = 0; k < g->song->count[p] && s->n < CN_MAX_NOTES; k++) {
      const cn_note *n = &g->song->part[p][k];
      if (few && !(n->flags & CN_FEW)) continue;
      int i = s->n++;
      s->idx[i] = k;
      if (n->flags & CN_TOGETHER && g->tog_n[p][n->house] < MAX_TOG) g->tog[p][n->house][g->tog_n[p][n->house]++] = (int16_t)i;
      if (counts(g, p)) g->warm_max[n->house] += note_worth(n);
      if (s->cpu) {
        float e = gauss(g) * SIGMA[s->level];
        if (e > CN_GOOD_MS - 20) e = CN_GOOD_MS - 20;
        if (e < -(CN_GOOD_MS - 20)) e = -(CN_GOOD_MS - 20);
        s->cpu_press_t[i] = n->t + (int)e;
        s->cpu_drop[i] = !(n->flags & CN_TOGETHER) && frand(g) < DROP[s->level];
      }
    }
  }
  for (int h = 0; h < CN_HOUSES; h++) {
    g->together_n[h] = g->tog_n[0][h];
    for (int p = 1; p < CN_PARTS; p++)
      if (g->tog_n[p][h] < g->together_n[h]) g->together_n[h] = g->tog_n[p][h];
  }
}

static void judge(cn_game *g, int p, int k, int32_t at, int button) {
  cn_singer *s = &g->s[p];
  const cn_note *n = cn_note_of(g, p, k);
  int dt = at - n->t, adt = dt < 0 ? -dt : dt;
  int want = cn_note_kind(g, n) == CN_BELL ? CN_RING : CN_SING;
  int r = adt <= CN_GREAT_MS ? R_GREAT : R_GOOD;
  if (!(button & want)) r = R_GOOD; /* the other button: the note sounds, a Good at best */
  s->res[k] = (uint8_t)r;
  s->err[k] = (int16_t)dt;
  s->abs_err_sum += (float)adt, s->err_n++;
  if (r == R_GREAT) s->great++, s->score += 100;
  else s->good++, s->score += 60;
  if (n->kind == CN_BELL && g->bells) s->bells_rung++;
  s->streak++;
  if (s->streak > s->best_streak) s->best_streak = s->streak;
  s->last_hit_t = at;
  if (counts(g, p)) g->warm_got[n->house] += r == R_GREAT ? 1.0f : 0.6f; /* (a Good lights less: the second star wants Greats) */
  if (n->flags & CN_HOLD) s->holding = k, s->hold_got[k] = 0;
  ev(g, r == R_GREAT ? EV_GREAT : EV_GOOD, p, n->house, (uint8_t)k);
}

static void end_hold(cn_game *g, int p, float got) {
  cn_singer *s = &g->s[p];
  int k = s->holding;
  if (k < 0) return;
  const cn_note *n = cn_note_of(g, p, k);
  s->hold_got[k] = got;
  s->score += (int)(50 * got);
  if (counts(g, p)) g->warm_got[n->house] += 0.5f * got;
  if (got >= 0.999f) s->holds++;
  ev(g, got >= 0.999f ? EV_HOLD_DONE : EV_HOLD_DROP, p, n->house, (uint8_t)(got * 100));
  s->holding = -1;
}

static void sing(cn_game *g, int p, int32_t t, int pressed, int held) {
  cn_singer *s = &g->s[p];
  /* a hold: held to its end, or let go */
  if (s->holding >= 0) {
    const cn_note *n = cn_note_of(g, p, s->holding);
    float got = n->len > 0 ? (float)(t - n->t) / (float)n->len : 1;
    if (got >= 1) end_hold(g, p, 1);
    else if (!held) end_hold(g, p, got < 0 ? 0 : got);
  }
  if (s->cpu) {
    for (int k = s->next; k < s->n; k++) {
      if (s->res[k] != R_PENDING) continue;
      const cn_note *n = cn_note_of(g, p, k);
      if (n->t - CN_GOOD_MS > t) break;
      if (s->cpu_drop[k] || s->cpu_press_t[k] > t) continue;
      int want = cn_note_kind(g, n) == CN_BELL ? CN_RING : CN_SING;
      if (s->holding >= 0) end_hold(g, p, 1);
      judge(g, p, k, s->cpu_press_t[k], want);
    }
  } else if (pressed) {
    /* the earliest note still open inside the window */
    for (int k = s->next; k < s->n; k++) {
      if (s->res[k] != R_PENDING) continue;
      const cn_note *n = cn_note_of(g, p, k);
      if (n->t - CN_GOOD_MS > t) break;
      if (t - n->t > CN_GOOD_MS) continue;
      if (s->holding >= 0) end_hold(g, p, 1);
      judge(g, p, k, t, pressed);
      pressed = 0;
      break;
    }
    if (pressed) ev(g, EV_STRAY, p, (uint8_t)g->house_now, 0);
  }
  /* the notes that went by */
  for (int k = s->next; k < s->n; k++) {
    const cn_note *n = cn_note_of(g, p, k);
    if (t - n->t <= CN_GOOD_MS) break;
    if (s->res[k] == R_PENDING) {
      s->res[k] = R_MISS;
      s->miss++, s->streak = 0, s->last_miss_t = t;
      ev(g, EV_MISS, p, n->house, (uint8_t)k);
    }
  }
  while (s->next < s->n && s->res[s->next] != R_PENDING) s->next++;
}

void cn_tick(cn_game *g, int32_t t, const int pressed[CN_PARTS], const int held[CN_PARTS]) {
  g->nev = 0;
  if (!g->song) return;
  if (t < g->t) t = g->t; /* the clock never runs back */
  g->t = t;
  for (int p = 0; p < CN_PARTS; p++) {
    cn_singer *s = &g->s[p];
    s->buttons_held = s->cpu ? (s->holding >= 0 ? CN_SING : 0) : held[p];
    sing(g, p, t, s->cpu ? 0 : pressed[p], s->cpu ? (s->holding >= 0) : held[p] != 0);
  }
  /* the Together chords: settled once every caroler's note of it is judged */
  for (int h = 0; h < CN_HOUSES; h++) {
    for (int gi = 0; gi < g->together_n[h]; gi++) {
      if (g->tog_done[h][gi]) continue;
      bool all_judged = true, all_hit = true;
      for (int p = 0; p < CN_PARTS; p++) {
        int r = g->s[p].res[g->tog[p][h][gi]];
        if (r == R_PENDING) all_judged = false;
        if (r == R_MISS) all_hit = false;
      }
      if (!all_judged) continue;
      g->tog_done[h][gi] = all_hit ? 2 : 1;
      if (all_hit) {
        g->together_all[h]++;
        for (int p = 0; p < CN_PARTS; p++) g->s[p].together++, g->s[p].score += 100;
        ev(g, EV_TOGETHER, 0, (uint8_t)h, (uint8_t)gi);
        if (gi == g->together_n[h] - 1 && !g->door[h]) {
          g->door[h] = 1;
          ev(g, EV_DOOR, 0, (uint8_t)h, 0);
        }
      }
    }
  }
  /* each house's warmth and stars */
  for (int h = 0; h < CN_HOUSES; h++) {
    g->warmth[h] = g->warm_max[h] > 0 ? g->warm_got[h] / g->warm_max[h] : 0;
    int want = (g->warmth[h] >= 0.5f) + (g->warmth[h] >= 0.8f) + g->door[h];
    while (g->stars[h] < want) ev(g, EV_STAR, 0, (uint8_t)h, (uint8_t)++g->stars[h]);
  }
  /* the house is done once its last note has gone by (a hold included) */
  int h = g->house_now;
  if (h < CN_HOUSES && t >= g->song->house[h][1] + CN_GOOD_MS + 40) {
    bool holding = false;
    for (int p = 0; p < CN_PARTS; p++) holding = holding || g->s[p].holding >= 0;
    if (!holding || t >= g->song->house[h][1] + 1500) {
      for (int p = 0; p < CN_PARTS; p++)
        if (g->s[p].holding >= 0) end_hold(g, p, 1);
      g->done[h] = 1;
      ev(g, EV_HOUSE_DONE, 0, (uint8_t)h, (uint8_t)g->stars[h]);
      g->house_now++;
    }
  }
  if (t >= g->song->total_ms && g->house_now >= CN_HOUSES) g->finished = true;
}

int cn_total_stars(const cn_game *g) {
  int n = 0;
  for (int h = 0; h < CN_HOUSES; h++) n += g->stars[h];
  return n;
}

uint32_t cn_hash(const cn_game *g) {
  uint32_t h = 2166136261u;
  for (int p = 0; p < CN_PARTS; p++) {
    const cn_singer *s = &g->s[p];
    for (int k = 0; k < s->n; k++) h = (h ^ (uint32_t)(s->res[k] * 31 + (uint16_t)s->err[k])) * 16777619u;
    h = (h ^ (uint32_t)s->score) * 16777619u;
  }
  for (int i = 0; i < CN_HOUSES; i++) h = (h ^ (uint32_t)(g->stars[i] * 7 + g->door[i])) * 16777619u;
  return h;
}
