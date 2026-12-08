/* sleigh: the rules (sim.h). Plain C, no engine calls, no libm calls whose results could differ between hosts
 * (only sqrtf, which IEEE fixes): the same inputs give the same street on every host. */
#include "sim.h"

#include <math.h>
#include <string.h>

const sl_house_dims SL_DIMS[HK_COUNT] = {
  /* half_w peak  chim_dx chim_y chim_dz door_dx door_z yard  eave_y eave_z */
  { 3.45f, 5.65f, 1.5f, 6.54f, -0.57f, 0.0f, 4.40f, 4.3f, 3.25f, 2.85f },   /* cottage */
  { 3.95f, 8.25f, -1.8f, 9.14f, -0.62f, 0.0f, 4.65f, 4.7f, 5.65f, 3.10f },  /* two storeys */
  { 3.25f, 6.75f, 0.9f, 7.64f, -0.57f, 0.0f, 4.40f, 4.0f, 2.95f, 2.85f },   /* steep roof */
  { 3.95f, 7.05f, 2.0f, 7.94f, -0.57f, -2.0f, 4.40f, 4.6f, 4.85f, 2.85f },  /* shop */
  { 3.75f, 6.65f, 1.9f, 7.54f, -0.61f, 0.0f, 4.60f, 4.5f, 3.45f, 3.05f },   /* dormer */
  { 2.75f, 8.55f, 1.3f, 9.44f, -0.60f, 1.35f, 3.80f, 3.5f, 8.50f, 2.75f },  /* townhouse (a flat roof) */
  { 4.40f, 6.20f, 2.4f, 6.74f, -0.60f, 0.0f, 4.40f, 5.1f, 3.60f, 3.40f },   /* barn */
};

const char *const SL_STREET_NAME[SL_STREETS] = { "Maple Lane", "Pine Hill", "Harbor Row", "Town Square", "Frosty Farm" };
const char *const SL_MEDAL[6] = { "Chimney Champ", "Stocking Star", "Super Streak", "Star Catcher", "Busy Elf", "Doorstep Hero" };

#define CHIMNEY_HALF 0.42f  /* the flue's catch, half width */
#define STOCKING_HALF 0.42f
#define PRESENT_HOLD 32     /* ticks between drops while the button is held */
#define DROP_COOLDOWN 16
#define SLIDE_DOWN 16        /* ticks down a roof */
#define SLIDE_HOP 14         /* ticks from the eave to the doorstep */
#define GOLD_GRACE 20         /* ticks a press may come after the marker leaves its gold target */
#define SL_MOP_ZONE 10.0f    /* with people flying, a helper takes only houses this close to leaving its reach */

static uint32_t rnd(sl_world *w) {
  uint32_t x = w->rng;
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  return w->rng = x ? x : 0x9e3779b9u;
}
static float rndf(sl_world *w) { return (float)(rnd(w) >> 8) / 16777216.0f; }
static float rndr(sl_world *w, float a, float b) { return a + (b - a) * rndf(w); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static void event(sl_world *w, int kind, int player, int index, float x, float y, float z) {
  if (w->nevents >= SL_MAX_EVENTS) return;
  sl_event *e = &w->events[w->nevents++];
  e->kind = kind, e->player = player, e->index = index, e->x = x, e->y = y, e->z = z, e->arrived = 0;
  e->streak = player >= 0 ? (w->friendly ? w->sleighs[player].streak : w->team_streak) : 0;
}

/* ── the street ──────────────────────────────────────────────────────── */

typedef struct street_def {
  int houses;
  float speed;
  int kinds[6], nkinds;
  int stockings, tall, big_tree, geese, clouds, wind, stars;
} street_def;

static const street_def STREETS[SL_STREETS] = {
  { 12, 4.2f, { HK_COTTAGE, HK_DORMER, HK_TWOSTORY, HK_AFRAME }, 4, 1, 0, 0, 0, 0, 0, 3 },
  { 16, 4.5f, { HK_COTTAGE, HK_AFRAME, HK_DORMER, HK_TWOSTORY }, 4, 4, 3, 0, 0, 0, 0, 4 },
  { 18, 4.7f, { HK_COTTAGE, HK_TWOSTORY, HK_SHOP, HK_DORMER }, 4, 5, 2, 0, 0, 0, 3, 4 },
  { 20, 4.9f, { HK_TOWN, HK_SHOP, HK_TWOSTORY, HK_TOWN, HK_DORMER }, 5, 5, 1, 1, 4, 0, 1, 5 },
  { 20, 4.9f, { HK_BARN, HK_COTTAGE, HK_DORMER, HK_AFRAME, HK_BARN }, 5, 5, 3, 0, 2, 4, 2, 5 },
};

static void add_tree(sl_world *w, float x, float z, float scale, int kind) {
  if (w->ntrees >= SL_MAX_TREES) return;
  sl_tree *t = &w->trees[w->ntrees++];
  t->x = x, t->z = z, t->scale = scale, t->kind = kind, t->lit = 0;
  /* the apex of the top tier, as the models are built (pine_tiers in models.py) */
  float h = kind == TREE_BIG ? 11.0f : kind == TREE_TALL ? 9.0f : 4.5f, tiers = kind == TREE_PINE ? 5.0f : 7.0f, f = (tiers - 1) / tiers;
  t->top_y = (0.6f + h * f * 0.88f + h * 0.36f * (1 - f * 0.35f)) * scale;
}

void sl_start(sl_world *w, int street, int players, uint32_t seed, int friendly, int help) {
  memset(w, 0, sizeof *w);
  street = street < 0 ? 0 : street >= SL_STREETS ? SL_STREETS - 1 : street;
  const street_def *d = &STREETS[street];
  w->street = street, w->seed = (int)seed, w->players = players, w->friendly = friendly, w->help = help;
  w->rng = seed * 2654435761u + (uint32_t)street * 97u + 1u;
  w->speed = d->speed;
  float x = 20.0f; /* the first house enters from the right after a moment of flying */
  int big_at = d->big_tree ? d->houses / 2 : -1, prev = -1, tall_left = d->tall, stock_left = d->stockings;
  for (int i = 0; i < d->houses && i < SL_MAX_HOUSES; i++) {
    int kind;
    do kind = d->kinds[rnd(w) % (uint32_t)d->nkinds]; while (kind == prev && d->nkinds > 1);
    prev = kind;
    const sl_house_dims *m = &SL_DIMS[kind];
    x += m->half_w;
    sl_house *h = &w->houses[w->nhouses++];
    h->kind = kind, h->palette = (int)(rnd(w) % 8u), h->x = x, h->by = -1;
    x += m->half_w;
    /* the gap after it: a stocking line, a tree, a lamp */
    if (i == d->houses - 1) break;
    if (i == big_at) {
      add_tree(w, x + 8.0f, 0.5f, 1.0f, TREE_BIG);
      x += 16.0f;
      continue;
    }
    float gap = rndr(w, 4.6f, 6.8f);
    int left = d->houses - 1 - i;
    bool stock = stock_left > 0 && gap > 5.0f && (int)(rnd(w) % (uint32_t)left) < stock_left * 2;
    if (stock && w->nstockings + 3 <= SL_MAX_STOCKINGS) {
      stock_left--;
      int n = gap > 6.0f ? 3 : 2;
      for (int k = 0; k < n; k++) {
        sl_stocking *s = &w->stockings[w->nstockings++];
        s->x = x + gap * (k + 1) / (n + 1);
        s->y = 4.35f - 0.18f * (k == 1 && n == 3);
        s->by = -1;
      }
    } else if (tall_left > 0 && (rnd(w) % 3u) == 0) {
      tall_left--;
      add_tree(w, x + gap * 0.5f, 0.0f, 1.35f, TREE_TALL);
    } else {
      add_tree(w, x + gap * 0.5f, rndr(w, -1.0f, 0.8f), rndr(w, 0.85f, 1.15f), TREE_PINE);
    }
    if (w->nlamps < SL_MAX_LAMPS && (i % 2) == 0) w->lamps[w->nlamps++] = x + gap * 0.5f;
    x += gap;
  }
  /* a tall tree left over goes in front of the last stretch */
  w->end_x = x + 24.0f;
  /* the background rows: two lines of houses behind, each with its own spacing */
  for (int row = 0; row < 2; row++) {
    float bx = -30.0f + rndr(w, 0, 6);
    float z = row ? -44.0f : -24.0f;
    while (bx < w->end_x + 40.0f && w->nbg < SL_MAX_BG) {
      int kind = d->kinds[rnd(w) % (uint32_t)d->nkinds];
      sl_bg *b = &w->bg[w->nbg++];
      b->kind = kind, b->palette = (int)(rnd(w) % 8u), b->scale = row ? 1.1f : 1.0f;
      b->x = bx + SL_DIMS[kind].half_w * b->scale, b->z = z + rndr(w, -1.5f, 1.5f);
      bx += 2 * SL_DIMS[kind].half_w * b->scale + rndr(w, 2.0f, 6.0f);
    }
  }
  /* the air: geese, clouds, wind, shooting stars, spread over the street */
  float span = w->end_x - 40.0f;
  for (int i = 0; i < d->geese; i++) {
    float gx = 50.0f + span * (i + 0.5f) / d->geese, gy = rndr(w, 11.5f, 16.0f);
    int n = 3 + (int)(rnd(w) % 3u);
    for (int k = 0; k < n && w->ngeese < SL_MAX_GEESE; k++) {
      sl_goose *g = &w->geese[w->ngeese++];
      g->x = gx + 1.3f * k, g->y = gy + 0.6f * (float)((k + 1) / 2) * ((k & 1) ? 1 : -1) * 0.8f, g->vx = -3.2f;
      g->flap = (float)k * 0.7f;
    }
  }
  for (int i = 0; i < d->clouds && w->nclouds < SL_MAX_CLOUDS; i++) {
    sl_cloud *c = &w->clouds[w->nclouds++];
    c->x = 50.0f + span * (i + 0.5f) / d->clouds, c->y = rndr(w, 15.8f, 17.0f), c->w = 3.4f, c->h = 1.2f;
  }
  for (int i = 0; i < d->wind && w->nwind < SL_MAX_WIND; i++) {
    sl_wind *g = &w->wind[w->nwind++];
    g->x0 = 40.0f + span * (i + 0.2f) / d->wind;
    g->x1 = g->x0 + rndr(w, 14.0f, 20.0f);
    g->force = (rnd(w) & 1) ? 3.2f : -3.2f;
  }
  for (int i = 0; i < d->stars && w->nstars < SL_MAX_STARS; i++) {
    sl_star *s = &w->stars[w->nstars++];
    s->x = 45.0f + span * (i + 0.5f) / d->stars + rndr(w, -3, 3), s->y = rndr(w, 12.0f, 16.5f);
  }
  for (int p = 0; p < players && p < SL_MAXP; p++) {
    sl_sleigh *s = &w->sleighs[p];
    s->active = 1;
    /* two columns and two rows, so no sleigh starts on another (the sleighs are big) */
    s->sx = players == 1 ? -6.0f : -12.0f + 10.0f * (float)(p % 2) + 2.5f * (float)(p / 2);
    s->sy = players == 1 ? 12.5f : p / 2 ? SL_Y_MIN : SL_Y_MAX;
    s->target = -1;
    s->gold_target = -1, s->gold_age = 1000;
  }
}

float sl_wind_at(const sl_world *w, float x) {
  for (int i = 0; i < w->nwind; i++) {
    const sl_wind *g = &w->wind[i];
    if (x > g->x0 && x < g->x1) {
      float e = fminf(x - g->x0, g->x1 - x); /* eases in and out over 3 m */
      return g->force * clampf(e / 3.0f, 0, 1);
    }
  }
  return 0;
}

/* ── a falling present ───────────────────────────────────────────────── */

/* the time to fall from y to ty (moving vy now), or -1 if it never gets there */
static float fall_time(float y, float vy, float ty) {
  float dy = y - ty;
  if (dy < 0) return -1;
  float disc = vy * vy + 2 * SL_GRAVITY * dy;
  return (vy + sqrtf(disc)) / SL_GRAVITY;
}

/* the aim helper: a present curves gently toward the nearest open chimney or stocking it would nearly reach */
static void help_steer(const sl_world *w, sl_present *pr) {
  /* a computer helper gets the small help only, so the children's sleighs are the ones that make it look easy */
  int help = w->sleighs[pr->owner].cpu && w->help > 1 ? 1 : w->help;
  float radius = pr->glow ? 4.5f : help == 2 ? 2.6f : help == 1 ? 1.0f : 0.0f;
  if (radius <= 0) return;
  float best = radius, best_t = 0, wind = sl_wind_at(w, pr->x);
  /* dropped over a gold marker with the big help on: it goes where the marker showed, whatever the wind does */
  if (pr->lock && help == 2) {
    bool stock = pr->stocking >= 0;
    float tx = stock ? w->stockings[pr->stocking].x : w->houses[pr->house].x + SL_DIMS[w->houses[pr->house].kind].chim_dx;
    float ty = stock ? w->stockings[pr->stocking].y : SL_DIMS[w->houses[pr->house].kind].chim_y;
    float t = fall_time(pr->y, pr->vy, ty);
    if (t > 0.02f) {
      float px = pr->x + pr->vx * t + 0.5f * wind * t * t;
      pr->vx += (tx - px) / fmaxf(t, 0.15f) * 0.3f;
      return;
    }
  }
  for (int i = 0; i < w->nhouses; i++) {
    const sl_house *h = &w->houses[i];
    const sl_house_dims *m = &SL_DIMS[h->kind];
    float cx = h->x + m->chim_dx;
    if (fabsf(cx - pr->x) > 12) continue;
    float t = fall_time(pr->y, pr->vy, m->chim_y);
    if (t <= 0.02f) continue;
    float px = pr->x + pr->vx * t + 0.5f * wind * t * t, e = cx - px;
    /* a chimney that already has a present still takes one, but an empty one pulls first */
    float ae = fabsf(e) * (h->chimney_hits ? 1.6f : 1.0f);
    if (ae < best) best = ae, best_t = t, pr->house = i, pr->stocking = -1;
  }
  for (int i = 0; i < w->nstockings; i++) {
    const sl_stocking *s = &w->stockings[i];
    if (s->filled || fabsf(s->x - pr->x) > 12) continue;
    float t = fall_time(pr->y, pr->vy, s->y);
    if (t <= 0.02f) continue;
    float px = pr->x + pr->vx * t + 0.5f * wind * t * t, e = s->x - px;
    if (fabsf(e) * 1.2f < best) best = fabsf(e) * 1.2f, best_t = t, pr->stocking = i, pr->house = -1;
  }
  if (best_t <= 0) return;
  float tx = pr->stocking >= 0 ? w->stockings[pr->stocking].x : w->houses[pr->house].x + SL_DIMS[w->houses[pr->house].kind].chim_dx;
  float t = best_t, px = pr->x + pr->vx * t + 0.5f * wind * t * t;
  float k = pr->glow ? 0.25f : 0.14f;
  pr->vx += (tx - px) / fmaxf(t, 0.15f) * k;
}

/* one tick of a present. ghost: a prediction (changes nothing else in the world). Returns its state after the tick. */
static int step_present(sl_world *w, sl_present *pr, bool ghost) {
  if (pr->state == PS_SLIDE) {
    /* down the front slope toward the camera (speeding up, SLIDE_DOWN ticks), then a hop off the eave onto the doorstep
     * (SLIDE_HOP ticks): one unbroken path a child can follow. pr->vx holds where it touched the roof. */
    const sl_house *h = &w->houses[pr->house];
    const sl_house_dims *m = &SL_DIMS[h->kind];
    pr->age++;
    float x0 = pr->vx, door = h->x + m->door_dx + (pr->owner - 1.5f) * 0.35f;
    float xa = x0 + (door - x0) * 0.35f; /* where it leaves the eave */
    if (pr->age <= SLIDE_DOWN) {
      float t = (float)pr->age / SLIDE_DOWN, s = t * t;
      pr->x = x0 + (xa - x0) * s, pr->y = m->peak_y + (m->eave_y - m->peak_y) * s, pr->z = m->eave_z * s;
    } else {
      float u = (float)(pr->age - SLIDE_DOWN) / SLIDE_HOP;
      if (u > 1) u = 1;
      pr->x = xa + (door - xa) * u, pr->z = m->eave_z + (m->door_z - 0.6f - m->eave_z) * u;
      pr->y = m->eave_y + (SL_GROUND - m->eave_y) * u * u + 1.2f * u * (1 - u);
    }
    if (pr->age >= SLIDE_DOWN + SLIDE_HOP) {
      pr->state = PS_DOOR;
      pr->y = SL_GROUND, pr->z = m->door_z - 0.6f, pr->x = door;
    }
    return pr->state;
  }
  if (pr->state != PS_FALL) return pr->state;
  help_steer(w, pr);
  float px = pr->x, py = pr->y;
  pr->vy -= SL_GRAVITY * SL_DT;
  pr->vx += sl_wind_at(w, pr->x) * SL_DT;
  pr->x += pr->vx * SL_DT;
  pr->y += pr->vy * SL_DT;
  pr->age++;
  /* stockings, caught in the air */
  for (int i = 0; i < w->nstockings; i++) {
    sl_stocking *s = &w->stockings[i];
    if (s->filled || py < s->y || pr->y >= s->y) continue;
    float cx = px + (pr->x - px) * (py - s->y) / (py - pr->y);
    if (fabsf(cx - s->x) < STOCKING_HALF) {
      pr->state = PS_STOCKING, pr->stocking = i, pr->x = s->x, pr->y = s->y;
      return pr->state;
    }
  }
  for (int i = 0; i < w->nhouses; i++) {
    const sl_house *h = &w->houses[i];
    const sl_house_dims *m = &SL_DIMS[h->kind];
    if (fabsf(pr->x - h->x) > m->half_w + 2) continue;
    float cx = h->x + m->chim_dx;
    if (py >= m->chim_y && pr->y < m->chim_y) {
      float at = px + (pr->x - px) * (py - m->chim_y) / (py - pr->y);
      if (fabsf(at - cx) < CHIMNEY_HALF) {
        pr->state = PS_CHIMNEY, pr->house = i, pr->x = cx, pr->y = m->chim_y, pr->z = m->chim_dz;
        return pr->state;
      }
    }
    if (pr->y < m->peak_y && py >= m->peak_y && fabsf(pr->x - h->x) < m->half_w) {
      pr->state = PS_SLIDE, pr->house = i, pr->y = m->peak_y, pr->z = 0, pr->age = 0, pr->vx = pr->x;
      return pr->state;
    }
  }
  if (pr->y <= SL_GROUND) {
    pr->y = SL_GROUND;
    for (int i = 0; i < w->nhouses; i++) {
      const sl_house *h = &w->houses[i];
      if (fabsf(pr->x - h->x) < SL_DIMS[h->kind].yard) {
        pr->state = PS_DOOR, pr->house = i, pr->z = SL_DIMS[h->kind].door_z - 0.6f;
        return pr->state;
      }
    }
    pr->state = PS_POOF, pr->z = 2.5f;
  }
  (void)ghost;
  return pr->state;
}

static void drop_origin(const sl_world *w, int p, float *x, float *y, float *vx, float *vy) {
  const sl_sleigh *s = &w->sleighs[p];
  *x = w->scroll + s->sx + SL_DROP_DX;
  *y = s->sy + SL_DROP_DY;
  *vx = w->speed + s->vx;
  *vy = s->vy * 0.5f - 0.5f;
}

void sl_predict(sl_world *w, int p) {
  sl_sleigh *s = &w->sleighs[p];
  sl_present g = { .state = PS_FALL, .owner = p, .house = -1, .stocking = -1, .glow = s->power > 0 };
  drop_origin(w, p, &g.x, &g.y, &g.vx, &g.vy);
  int n = 0;
  s->narc = 0;
  while (g.state == PS_FALL && n++ < 240) {
    if (n % 5 == 1 && s->narc < 12) s->arc[s->narc][0] = g.x, s->arc[s->narc][1] = g.y, s->narc++;
    step_present(w, &g, true);
  }
  s->mark_kind = g.state == PS_SLIDE ? PS_DOOR : g.state;
  s->mark_x = g.x, s->mark_y = g.y;
  s->mark_z = g.state == PS_CHIMNEY ? g.z : g.state == PS_STOCKING ? 0.3f : g.state == PS_SLIDE ? 0.0f : 2.5f;
  if (g.state == PS_DOOR) s->mark_z = g.z;
  s->mark_target = g.state == PS_STOCKING ? g.stocking : g.house;
  /* the gold target it last showed, and how long ago */
  if (g.state == PS_CHIMNEY || (g.state == PS_STOCKING && !w->stockings[g.stocking].filled)) s->gold_kind = g.state, s->gold_target = s->mark_target, s->gold_age = 0;
  else if (s->gold_age < 1000) s->gold_age++;
}

/* ── scoring ────────────────────────────────────────────────────────── */

static void credit(sl_world *w, int p, int stars, bool success) {
  sl_sleigh *s = &w->sleighs[p];
  if (success) {
    s->streak++;
    w->team_streak++;
    if (s->streak > s->best_streak) s->best_streak = s->streak;
    if (w->team_streak > w->team_best) w->team_best = w->team_streak;
    int streak = w->friendly ? s->streak : w->team_streak;
    stars += streak >= 10 ? 2 : streak >= 4 ? 1 : 0;
  } else {
    s->streak = 0;
    w->team_streak = 0;
  }
  s->score += stars;
  w->team_score += stars;
}

static void light_house(sl_world *w, int i, int p) {
  sl_house *h = &w->houses[i];
  if (h->delivered) return;
  h->delivered = w->ticks + 1, h->by = p;
  w->lit++;
  event(w, EV_HOUSE_LIT, p, i, h->x, SL_DIMS[h->kind].peak_y, 0);
}

static void resolve(sl_world *w, sl_present *pr, int before) {
  int p = pr->owner;
  sl_sleigh *s = &w->sleighs[p];
  if (pr->state == before) return;
  switch (pr->state) {
  case PS_CHIMNEY: {
    sl_house *h = &w->houses[pr->house];
    if (!h->chimney_hits) w->chimney_houses++;
    h->chimney_hits++;
    s->chimneys++;
    credit(w, p, 3, true);
    event(w, EV_CHIMNEY, p, pr->house, pr->x, pr->y, pr->z);
    light_house(w, pr->house, p);
    break;
  }
  case PS_STOCKING:
    w->stockings[pr->stocking].filled = 1, w->stockings[pr->stocking].by = p;
    s->stockings++;
    credit(w, p, 2, true);
    event(w, EV_STOCKING, p, pr->stocking, pr->x, pr->y, 0.3f);
    break;
  case PS_SLIDE: /* on a roof: it counts now, a doorstep present, and the house lights while it slides down */
    w->houses[pr->house].doorstep_hits++;
    s->doorsteps++;
    credit(w, p, 1, true);
    event(w, EV_ROOF, p, pr->house, pr->x, pr->y, 0.6f);
    light_house(w, pr->house, p);
    break;
  case PS_DOOR:
    if (before == PS_SLIDE) { /* down from the roof: counted when it touched it; here it arrives */
      int n0 = w->nevents;
      event(w, EV_DOOR, p, pr->house, pr->x, pr->y, pr->z);
      if (w->nevents > n0) w->events[n0].arrived = 1;
      break;
    }
    w->houses[pr->house].doorstep_hits++;
    s->doorsteps++;
    credit(w, p, 1, true);
    event(w, EV_DOOR, p, pr->house, pr->x, pr->y, pr->z);
    light_house(w, pr->house, p);
    break;
  case PS_POOF:
    credit(w, p, 0, false);
    event(w, EV_POOF, p, -1, pr->x, pr->y, pr->z);
    break;
  default: break;
  }
}

/* ── the sleighs ─────────────────────────────────────────────────────── */

static bool overlap(float ax0, float ax1, float ay0, float ay1, float bx0, float bx1, float by0, float by1) {
  return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
}

static void move_sleigh(sl_world *w, int p, const sl_input *in) {
  sl_sleigh *s = &w->sleighs[p];
  float mx = clampf(in->mx, -1, 1), my = clampf(in->my, -1, 1);
  if (s->wobble > 0) { s->wobble--; mx *= 0.3f, my *= 0.3f; }
  float top = s->frost > 0 ? 0.5f : 1.0f;
  if (s->frost > 0) s->frost--;
  float wx = mx * 7.5f * top + sl_wind_at(w, w->scroll + s->sx) * 0.25f, wy = my * 6.5f * top;
  s->vx += (wx - s->vx) * 0.16f;
  s->vy += (wy - s->vy) * 0.16f;
  s->sx += s->vx * SL_DT;
  s->sy += s->vy * SL_DT;
  if (s->sx < SL_X_MIN) s->sx = SL_X_MIN, s->vx = fmaxf(s->vx, 0);
  if (s->sx > SL_X_MAX) s->sx = SL_X_MAX, s->vx = fminf(s->vx, 0);
  if (s->sy < SL_Y_MIN) s->sy = SL_Y_MIN, s->vy = fmaxf(s->vy, 0);
  if (s->sy > SL_Y_MAX) s->sy = SL_Y_MAX, s->vy = fminf(s->vy, 0);
  /* the sleigh and its reindeer, for bumps and pickups */
  float x = w->scroll + s->sx, x0 = x + SL_BOX_X0, x1 = x + SL_BOX_X1, y0 = s->sy + SL_BOX_Y0, y1 = s->sy + SL_BOX_Y1;
  for (int i = 0; i < w->ntrees; i++) {
    sl_tree *t = &w->trees[i];
    if (t->kind == TREE_BIG && !t->lit) {
      float sx = t->x, sy = t->top_y + 0.7f;
      if (overlap(x0, x1, y0, y1, sx - 1.3f, sx + 1.3f, sy - 1.2f, sy + 1.2f)) {
        t->lit = 1;
        s->score += 5, w->team_score += 5;
        event(w, EV_TREE_STAR, p, i, sx, sy, 0.5f);
      }
    }
    if (t->kind == TREE_PINE) continue;
    float r = t->kind == TREE_BIG ? 1.8f : 1.1f;
    if (s->wobble <= 0 && overlap(x0, x1, y0, y1, t->x - r, t->x + r, 0, t->top_y - 0.6f)) {
      s->wobble = 40, s->vy = 7.0f;
      event(w, EV_BUMP_TREE, p, i, t->x, t->top_y, t->z);
    }
  }
  for (int i = 0; i < w->ngeese; i++) {
    sl_goose *g = &w->geese[i];
    if (!g->active || s->wobble > 0) continue;
    if (overlap(x0, x1, y0, y1, g->x - 0.8f, g->x + 0.9f, g->y - 0.3f, g->y + 0.5f)) {
      s->wobble = 45, s->vy = g->y > s->sy + 1 ? -5.0f : 5.0f;
      event(w, EV_BUMP_GOOSE, p, i, g->x, g->y, 0);
    }
  }
  for (int i = 0; i < w->nclouds; i++) {
    sl_cloud *c = &w->clouds[i];
    if (overlap(x0, x1, y0, y1, c->x - c->w, c->x + c->w, c->y - c->h, c->y + c->h)) {
      if (s->frost <= 0) event(w, EV_CLOUD, p, i, x, s->sy + 1, 0);
      s->frost = 90;
    }
  }
  for (int i = 0; i < w->nstars; i++) {
    sl_star *st = &w->stars[i];
    if (!st->taken && overlap(x0, x1, y0, y1, st->x - 0.8f, st->x + 0.8f, st->y - 0.8f, st->y + 0.8f)) {
      st->taken = 1;
      s->stars++;
      s->power = 5;
      s->score += 2, w->team_score += 2;
      event(w, EV_STAR, p, i, st->x, st->y, 0);
    }
  }
  /* drops: a press drops at once (after a short cooldown); holding keeps dropping, slower */
  if (s->cooldown > 0) s->cooldown--;
  bool press = in->drop && !s->hold;
  if (in->drop) s->hold++; else s->hold = 0;
  bool repeat = in->drop && s->hold > 1 && (s->hold % PRESENT_HOLD) == 0;
  if (!w->done && (press || repeat) && s->cooldown <= 0 && s->wobble <= 20) {
    for (int k = 0; k < SL_MAX_PRESENTS; k++) {
      sl_present *pr = &w->presents[k];
      if (pr->state != PS_FREE) continue;
      memset(pr, 0, sizeof *pr);
      pr->state = PS_FALL, pr->owner = p, pr->house = -1, pr->stocking = -1, pr->glow = s->power > 0;
      /* over a gold marker, or just after it went off (a child's press comes a moment late): the present keeps to what
       * the marker showed (help_steer, with the big help) */
      if (s->gold_age <= GOLD_GRACE && s->gold_target >= 0 && !sl_gold_lock_off) {
        pr->lock = 1;
        if (s->gold_kind == PS_CHIMNEY) pr->house = s->gold_target;
        else pr->stocking = s->gold_target;
      }
      drop_origin(w, p, &pr->x, &pr->y, &pr->vx, &pr->vy);
      if (s->power > 0) s->power--;
      s->cooldown = DROP_COOLDOWN;
      s->dropped++;
      event(w, EV_DROP, p, k, pr->x, pr->y, 0);
      break;
    }
  }
}

/* Sleighs never crash into each other and never cover one another on screen: where two whole drawn sleighs (reindeer
 * and all, SL_DRAW_*) come closer than SL_APART_*, both ease apart, up and down when they are side by side, back and
 * forth when one is above the other, and whatever is left after the easing is pushed apart at once. The band is tall
 * enough for one sleigh over another and wide enough for two side by side, so four always fit. */
int sl_apart_soft_only; /* the rules test's control: the old soft easing alone */
int sl_gold_lock_off;   /* the rules test's control: presses over a gold marker steered by the plain help alone */
static int push_apart(sl_world *w, float k, bool sideways) {
  int moved = 0;
  const float W_ = SL_DRAW_X1 - SL_DRAW_X0 + SL_APART_X, H_ = SL_DRAW_Y1 - SL_DRAW_Y0 + SL_APART_Y;
  for (int p = 0; p < w->players; p++)
    for (int q = p + 1; q < w->players; q++) {
      sl_sleigh *a = &w->sleighs[p], *b = &w->sleighs[q];
      if (!a->active || !b->active) continue;
      float ox = W_ - fabsf(a->sx - b->sx), oy = H_ - fabsf(a->sy - b->sy);
      if (ox <= 5e-4f || oy <= 5e-4f) continue; /* (a hair of rounding is no overlap) */
      bool a_up = a->sy > b->sy || (a->sy == b->sy && p < q), a_ahead = a->sx > b->sx || (a->sx == b->sx && p < q);
      sl_sleigh *hi = a_up ? a : b, *lo = a_up ? b : a, *fr = a_ahead ? a : b, *bk = a_ahead ? b : a;
      /* how far each way can go before the band's edge holds it */
      float room_y = (SL_Y_MAX - hi->sy) + (lo->sy - SL_Y_MIN), room_x = (SL_X_MAX - fr->sx) + (bk->sx - SL_X_MIN);
      bool can_y = room_y >= oy - 1e-4f, can_x = room_x >= ox - 1e-4f;
      /* the shorter way apart for the sleigh's shape (it is twice as long as it is tall), of the ways there is room for;
       * a crowd the first passes could not settle (three stacked where two rows fit) spreads sideways */
      bool vertical = can_y && (!can_x || (!sideways && oy / H_ <= ox / W_));
      if (!can_y && !can_x) vertical = room_y / oy > room_x / ox;
      float d = fminf((vertical ? oy : ox) * k + 1e-3f, vertical ? room_y : room_x);
      moved++;
      if (vertical) {
        float up = fminf(d * 0.5f, SL_Y_MAX - hi->sy), down = fminf(d - up, lo->sy - SL_Y_MIN);
        up = fminf(d - down, SL_Y_MAX - hi->sy);
        hi->sy += up, lo->sy -= down;
        if (k >= 1) hi->vy = fmaxf(hi->vy, 0), lo->vy = fminf(lo->vy, 0);
      } else {
        float ahead = fminf(d * 0.5f, SL_X_MAX - fr->sx), back = fminf(d - ahead, bk->sx - SL_X_MIN);
        ahead = fminf(d - back, SL_X_MAX - fr->sx);
        fr->sx += ahead, bk->sx -= back;
        if (k >= 1) fr->vx = fmaxf(fr->vx, 0), bk->vx = fminf(bk->vx, 0);
      }
    }
  return moved;
}
static void keep_apart(sl_world *w) {
  push_apart(w, 0.14f, false);
  if (sl_apart_soft_only) return;
  for (int pass = 0; pass < 32; pass++)
    if (!push_apart(w, 1.0f, pass >= 16)) break;
}

void sl_tick(sl_world *w, const sl_input *in) {
  w->nevents = 0;
  if (!w->done) w->scroll += w->speed * SL_DT;
  for (int p = 0; p < w->players; p++) move_sleigh(w, p, &in[p]);
  keep_apart(w);
  for (int i = 0; i < w->ngeese; i++) {
    sl_goose *g = &w->geese[i];
    if (!g->active && g->x - w->scroll < 30) g->active = 1;
    if (g->active) g->x += g->vx * SL_DT;
    if (g->active && g->x - w->scroll < -32) g->active = 0, g->x = -1e4f;
  }
  for (int k = 0; k < SL_MAX_PRESENTS; k++) {
    sl_present *pr = &w->presents[k];
    if (pr->state == PS_FREE) continue;
    int before = pr->state;
    if (before == PS_FALL || before == PS_SLIDE) {
      step_present(w, pr, false);
      resolve(w, pr, before);
      if (pr->state == PS_SLIDE && before == PS_FALL) continue; /* its age counts the slide */
      if (before != pr->state) pr->age = 0;
    } else if (++pr->age > 90) {
      pr->state = PS_FREE; /* it has been shown landing; the slot is free again */
    }
  }
  for (int p = 0; p < w->players; p++) sl_predict(w, p);
  if (!w->done && w->scroll >= w->end_x) {
    w->done = 1, w->done_tick = w->ticks;
    event(w, EV_STREET_DONE, -1, w->lit, w->scroll, 0, 0);
  }
  /* the hash: every sleigh, present and tally, folded (GL and WebGPU must agree) */
  uint32_t h = w->hash ? w->hash : 2166136261u;
  for (int p = 0; p < w->players; p++) {
    const sl_sleigh *s = &w->sleighs[p];
    int32_t q[4] = { (int32_t)(s->sx * 1000), (int32_t)(s->sy * 1000), s->score, s->dropped };
    for (int j = 0; j < 4; j++) h = (h ^ (uint32_t)q[j]) * 16777619u;
  }
  h = (h ^ (uint32_t)w->team_score) * 16777619u;
  h = (h ^ (uint32_t)w->lit) * 16777619u;
  w->hash = h;
  w->ticks++;
}

/* ── computer helpers ───────────────────────────────────────────────── */

/* Is a person (not a computer helper) flying another sleigh than p? */
static bool people_besides(const sl_world *w, int p) {
  for (int q = 0; q < w->players; q++)
    if (q != p && w->sleighs[q].active && !w->sleighs[q].cpu) return true;
  return false;
}

sl_input sl_cpu(sl_world *w, int p) {
  sl_sleigh *s = &w->sleighs[p];
  sl_input in = { 0, 0, 0 };
  int lv = s->cpu_level; /* 0 easy, 1 normal, 2 hard */
  float wx = w->scroll + s->sx;
  /* With people flying, a helper leaves the houses to them: it waits at the back of the sky and only takes a house
   * that has gone past them with nothing in it (SL_MOP_ZONE metres from the last spot its present can still reach).
   * Helpers alone (or with nobody else) take the next chimney ahead. */
  bool mop = people_besides(w, p);
  if (--s->think <= 0) {
    s->think = 12;
    int best = -1;
    float lead = s->mark_x - wx, best_d = 1e9f;
    for (int i = 0; i < w->nhouses; i++) {
      const sl_house *h = &w->houses[i];
      float cx = h->x + SL_DIMS[h->kind].chim_dx, d = cx - (w->scroll + SL_X_MIN + 2 + lead);
      if (d < 0 || d > 34) continue;
      if (mop && (h->delivered || d > SL_MOP_ZONE)) continue;
      /* another helper's target, or one a person is lined up on or flying toward, is left to them */
      bool taken = false;
      for (int q = 0; q < w->players; q++) {
        const sl_sleigh *o = &w->sleighs[q];
        if (q == p) continue;
        if (o->cpu && o->target == i) taken = true;
        if (!o->cpu && !mop && ((o->mark_target == i && o->mark_kind != PS_STOCKING) || fabsf(o->mark_x - cx) < 7.0f)) taken = true;
      }
      if (mop && taken) continue;
      float cost = d + (h->chimney_hits ? 12.0f : 0) + (h->delivered ? 6.0f : 0) + (taken ? 20.0f : 0);
      if (cost < best_d) best_d = cost, best = i;
    }
    if (best != s->target) {
      s->target = best;
      s->aim_err = (rndf(w) - 0.5f) * (lv == 0 ? 2.4f : lv == 1 ? 1.0f : 0.3f);
      s->react = lv == 0 ? 22 : lv == 1 ? 11 : 4;
    }
  }
  /* each helper keeps its own height, so a team of them spreads over the sky instead of piling up */
  float want_y = ((p + p / 2) % 2) ? SL_Y_MIN + 0.02f : SL_Y_MAX - 0.02f; /* two rows: four big sleighs fit the band */
  if (mop) {
    /* beside people: the edge of the band away from the nearest person, so they fly past it freely */
    float best = 1e9f, py = SL_Y_MIN;
    for (int q = 0; q < w->players; q++) {
      const sl_sleigh *o = &w->sleighs[q];
      if (q == p || o->cpu || !o->active) continue;
      if (fabsf(o->sx - s->sx) < best) best = fabsf(o->sx - s->sx), py = o->sy;
    }
    want_y = py > (SL_Y_MIN + SL_Y_MAX) * 0.5f ? SL_Y_MIN + 0.02f : SL_Y_MAX - 0.02f;
  }
  /* keep away from geese, clouds and the tall trees ahead */
  float bx0 = wx + SL_BOX_X0, bx1 = wx + SL_BOX_X1;
  for (int i = 0; i < w->ngeese; i++) {
    const sl_goose *g = &w->geese[i];
    if (!g->active || g->x < bx0 - 1 || g->x > bx1 + 8) continue;
    float lo = s->sy + SL_BOX_Y0 - 0.8f, hi = s->sy + SL_BOX_Y1 + 0.8f;
    if (g->y > lo && g->y < hi) want_y = g->y > s->sy + (SL_BOX_Y0 + SL_BOX_Y1) * 0.5f ? g->y - 0.3f - SL_BOX_Y1 - 1.0f : g->y + 0.5f - SL_BOX_Y0 + 1.0f;
  }
  for (int i = 0; i < w->nclouds; i++) {
    const sl_cloud *c = &w->clouds[i];
    if (c->x + c->w > bx0 - 2 && c->x - c->w < bx1 + 10 && lv > 0) want_y = fminf(want_y, c->y - c->h - SL_BOX_Y1 - 0.4f);
  }
  for (int i = 0; i < w->ntrees; i++) {
    const sl_tree *t = &w->trees[i];
    if (t->kind != TREE_PINE && t->x > bx0 - 3 && t->x < bx1 + 8)
      want_y = fmaxf(want_y, t->top_y + (t->kind == TREE_BIG && !t->lit && p == 0 ? -1.0f : 0.6f + 0.8f * (float)(p % 4)));
  }
  want_y = clampf(want_y, SL_Y_MIN + 0.02f, SL_Y_MAX - 0.02f);
  in.my = clampf((want_y - s->sy) * 0.6f, -1, 1);
  if (s->target >= 0) {
    const sl_house *h = &w->houses[s->target];
    float cx = h->x + SL_DIMS[h->kind].chim_dx + s->aim_err;
    float e = cx - s->mark_x;
    in.mx = clampf(e * 0.5f, -1, 1);
    bool lined = s->mark_kind == PS_CHIMNEY && s->mark_target == s->target;
    bool close = fabsf(e) < (lv == 0 ? 1.4f : 0.6f);
    if ((lined || close) && s->react-- <= 0) {
      in.drop = 1;
      s->target = -1, s->think = 30;
    }
  } else if (mop) {
    /* waiting at the back of the sky, out of the people's way */
    in.mx = clampf((SL_X_MIN + 1.5f - s->sx) * 0.3f, -1, 1);
  } else {
    in.mx = clampf((-4.0f - s->sx) * 0.3f, -1, 1);
    /* nothing to aim at: a present for a roof below now and then */
    if (s->mark_kind == PS_DOOR && (w->ticks % 50) == p * 7) in.drop = 1;
  }
  /* never steer into another sleigh: hold back and slip to the other row instead (keep_apart does the rest) */
  for (int q = 0; q < w->players; q++) {
    const sl_sleigh *o = &w->sleighs[q];
    if (q == p || !o->active) continue;
    float dx = o->sx - s->sx, dy = o->sy - s->sy;
    if (fabsf(dy) > SL_DRAW_Y1 - SL_DRAW_Y0 + SL_APART_Y || fabsf(dx) > SL_DRAW_X1 - SL_DRAW_X0 + SL_APART_X + 1.0f) continue;
    if (dx * in.mx > 0) in.mx = 0;
    in.my = (dy > 0 || (dy == 0 && p > q)) ? -1.0f : 1.0f;
  }
  return in;
}

int sl_stars(const sl_world *w) {
  if (!w->done) return 0;
  int stars = 1;
  if (w->lit * 4 >= w->nhouses * 3) stars = 2;
  if (w->lit >= w->nhouses && w->chimney_houses * 2 >= w->nhouses) stars = 3;
  return stars;
}

void sl_medals(const sl_world *w, int out[SL_MAXP]) {
  int n = w->players, used[6] = { 0 };
  for (int p = 0; p < n; p++) out[p] = -1;
  /* each player's rank in each tally; a player takes the medal they rank best in, ties to the earlier medal */
  for (int round = 0; round < n; round++) {
    int bp = -1, bm = -1, best = 1 << 30;
    for (int p = 0; p < n; p++) {
      if (out[p] >= 0) continue;
      const sl_sleigh *s = &w->sleighs[p];
      int v[6] = { s->chimneys, s->stockings, s->best_streak, s->stars, s->dropped, s->doorsteps };
      for (int m = 0; m < 6; m++) {
        if (used[m] && n <= 6) continue;
        int rank = 0;
        for (int q = 0; q < n; q++) {
          const sl_sleigh *o = &w->sleighs[q];
          int ov[6] = { o->chimneys, o->stockings, o->best_streak, o->stars, o->dropped, o->doorsteps };
          if (q != p && ov[m] > v[m]) rank++;
        }
        int key = rank * 64 - v[m] * (m == 4 ? 0 : 1) + m; /* busy elf last: everyone drops */
        if (key < best) best = key, bp = p, bm = m;
      }
    }
    if (bp < 0) break;
    out[bp] = bm, used[bm] = 1;
  }
}
