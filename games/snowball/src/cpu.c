/* snowball: the computer snowmen. One brain at every level; a level changes how often it thinks, how well it aims
 * and how much it dodges, never its speed or its snowballs (design: no hidden boosts). It drives its seat through
 * the same input a pad gives (main.c sets it with cw_input_set_actions). */
#include <math.h>
#include <string.h>

#include "cartwheel/math.h"
#include "game.h"

#define PI_F 3.14159265f

bool cpu_test_gang_up; /* test (snowball_test, the gang-up control): every computer snowman goes after the people */

static uint32_t rnd(cpu_mem *m) {
  uint32_t x = m->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return m->rng = x ? x : 0x2545f491u;
}
static float rndf(cpu_mem *m) { return (float)(rnd(m) >> 8) / 16777216.0f; }

void cpu_reset(cpu_mem *m, int me, uint32_t seed) {
  memset(m, 0, sizeof *m);
  m->rng = seed * 747796405u + (uint32_t)me * 2891336453u + 1u;
  m->target = m->last_target = -1;
  m->next_think = 10 + me * 7;
}

static bool blocked(const sim *s, float x0, float z0, float x1, float z1) {
  float dx = x1 - x0, dz = z1 - z0, l = sqrtf(dx * dx + dz * dz);
  int n = (int)(l / 0.35f) + 1;
  for (int i = 1; i < n; i++) {
    float t = (float)i / (float)n, x = x0 + dx * t, z = z0 + dz * t;
    for (int k = 0; k < s->nforts; k++)
      if (sim_fort_solid(&s->f[k]) && sim_fort_dist(&s->f[k], x, z) < s->f[k].r + 0.15f) return true;
    if (sim_tree_near(s, x, z, 0.15f)) return true;
  }
  return false;
}

/* a ball coming at me in the next half second, its velocity in (vx, vz) */
static bool incoming(const sim *s, int me, float *vx, float *vz) {
  const snowman *p = &s->p[me];
  for (int i = 0; i < MAXB; i++) {
    const ball *b = &s->b[i];
    if (!b->live || b->owner == me) continue;
    float rx = p->x - b->x, rz = p->z - b->z, v2 = b->vx * b->vx + b->vz * b->vz;
    if (v2 < 1) continue;
    float t = (rx * b->vx + rz * b->vz) / v2; /* seconds to the closest point */
    if (t < 0 || t > 0.5f) continue;
    float cx = b->x + b->vx * t - p->x, cz = b->z + b->vz * t - p->z;
    if (cx * cx + cz * cz < (BODY_R + b->r + 0.3f) * (BODY_R + b->r + 0.3f)) { *vx = b->vx, *vz = b->vz; return true; }
  }
  return false;
}

/* steer round a wall in the way: walk to the wall's nearer end, past it */
static void steer(const sim *s, float x, float z, float *gx, float *gz) {
  if (!blocked(s, x, z, *gx, *gz)) return;
  float best = 1e9f, bx = *gx, bz = *gz;
  for (int k = 0; k < s->nforts; k++) {
    const fort *f = &s->f[k];
    if (!sim_fort_solid(f)) continue;
    float mx = (f->x0 + f->x1) * 0.5f, mz = (f->z0 + f->z1) * 0.5f;
    if ((mx - x) * (mx - x) + (mz - z) * (mz - z) > 16) continue;
    for (int e = 0; e < 2; e++) {
      float ex = e ? f->x1 : f->x0, ez = e ? f->z1 : f->z0, ox = ex - mx, oz = ez - mz, ol = sqrtf(ox * ox + oz * oz);
      float wx = ex + ox / ol * 1.0f, wz = ez + oz / ol * 1.0f;
      if (blocked(s, x, z, wx, wz)) continue;
      float d = sqrtf((wx - x) * (wx - x) + (wz - z) * (wz - z)) + sqrtf((wx - *gx) * (wx - *gx) + (wz - *gz) * (wz - *gz));
      if (d < best) best = d, bx = wx, bz = wz;
    }
  }
  /* a fir in the way: round it on the nearer side */
  for (int k = 0; k < s->ntrees; k++) {
    const tree *t = &s->t[k];
    float dx = *gx - x, dz = *gz - z, l = sqrtf(dx * dx + dz * dz);
    if (l < 0.01f || (t->x - x) * (t->x - x) + (t->z - z) * (t->z - z) > 16) continue;
    for (int e = -1; e <= 1; e += 2) {
      float wx = t->x - dz / l * (float)e * (t->r + 1.0f), wz = t->z + dx / l * (float)e * (t->r + 1.0f);
      if (blocked(s, x, z, wx, wz)) continue;
      float d = sqrtf((wx - x) * (wx - x) + (wz - z) * (wz - z)) + sqrtf((wx - *gx) * (wx - *gx) + (wz - *gz) * (wz - *gz));
      if (d < best) best = d, bx = wx, bz = wz;
    }
  }
  *gx = bx, *gz = bz;
}

sb_input cpu_think(const sim *s, int me, int level, cpu_mem *m, const bool human[MAXP]) {
  const snowman *p = &s->p[me];
  sb_input in = m->held;
  /* the throw button: held for hold_ticks, then let go (a throw goes on the release) */
  if (m->hold_ticks > 0) m->hold_ticks--, in.throw_held = true;
  else in.throw_held = false;
  in.slide = false;
  if (p->flop || s->state == ST_END) { memset(&in, 0, sizeof in); m->held = in; return in; }

  /* a CPU far ahead of every person plays a level easier until the gap closes */
  int best_human = -1;
  for (int i = 0; i < s->players; i++)
    if (human[i] && s->p[i].stars > best_human) best_human = s->p[i].stars;
  m->easier = best_human >= 0 && p->stars - best_human > 6;
  int lv = level - (m->easier ? 1 : 0);
  if (lv < 0) lv = 0;

  if (--m->next_think > 0) { in.slide = false; m->held.slide = false; return in; }
  static const int THINK[3] = { 40, 30, 18 };
  m->next_think = THINK[lv] + (int)(rnd(m) % 8u);

  /* a ball coming: slide out of its way, some of the time */
  static const float DODGE[3] = { 0.0f, 0.3f, 0.7f };
  float bvx, bvz;
  if (p->slide_cd == 0 && incoming(s, me, &bvx, &bvz) && rndf(m) < DODGE[lv]) {
    float l = sqrtf(bvx * bvx + bvz * bvz), sx = -bvz / l, sz = bvx / l;
    if (rnd(m) & 1) sx = -sx, sz = -sz;
    in.mx = sx, in.mz = sz, in.slide = true, in.ax = in.az = 0;
    m->held = in;
    m->held.slide = false;
    return in;
  }

  /* targets: the nearest, spread out (not the same one twice in a row while another is close), the leader a little
   * sooner; Easy turns to the other computers and the leader before a person */
  int tgt = -1;
  float tscore = 1e9f;
  for (int i = 0; i < s->players; i++) {
    const snowman *q = &s->p[i];
    if (i == me || !q->on || q->flop) continue;
    float d = sqrtf((q->x - p->x) * (q->x - p->x) + (q->z - p->z) * (q->z - p->z));
    float sc = d;
    if (cpu_test_gang_up && human[i]) sc -= 20;
    {
      if (i == m->last_target) sc += 7;
      if (i == s->leader) sc -= lv == 0 ? 4 : 2;
      if (lv == 0 && human[i]) sc += 4;
    }
    if (q->shield) sc += 10;
    if (sc < tscore) tscore = sc, tgt = i;
  }
  m->target = tgt;

  /* goals: a star or a gift nearby, else the target */
  float gx = p->x, gz = p->z, goal = 0;
  for (int k = 0; k < MAXS; k++) {
    const star *st = &s->s[k];
    if (!st->live || st->y > 3.5f) continue;
    float d = sqrtf((st->x - p->x) * (st->x - p->x) + (st->z - p->z) * (st->z - p->z));
    float v = (lv == 0 ? 8.0f : 6.0f) + (float)st->worth * 2 - d * 0.6f;
    if (v > goal) goal = v, gx = st->x, gz = st->z;
  }
  for (int k = 0; k < MAXG; k++) {
    const gift *g = &s->g[k];
    if (!g->live || g->age < 20) continue;
    float d = sqrtf((g->x - p->x) * (g->x - p->x) + (g->z - p->z) * (g->z - p->z));
    float v = 7.0f - d * 0.6f;
    if (v > goal) goal = v, gx = g->x, gz = g->z;
  }
  bool collecting = goal > 0;
  float tx = 0, tz = 0, td = 0;
  if (tgt >= 0) {
    const snowman *q = &s->p[tgt];
    tx = q->x, tz = q->z;
    td = sqrtf((tx - p->x) * (tx - p->x) + (tz - p->z) * (tz - p->z));
    if (!collecting) {
      /* keep a throwing distance, step to the side now and then */
      float want = lv == 0 ? 6.5f : 5.5f;
      float ux = (tx - p->x) / (td + 0.001f), uz = (tz - p->z) / (td + 0.001f);
      float side = (rnd(m) & 1) ? 1.0f : -1.0f;
      float k = td > want + 1 ? 1.0f : td < want - 1.5f ? -1.0f : 0.0f;
      gx = p->x + ux * k * 3 + -uz * side * 2.0f, gz = p->z + uz * k * 3 + ux * side * 2.0f;
      if (lv == 0 && (rnd(m) % 3u) == 0) gx = p->x + (rndf(m) * 2 - 1) * 3, gz = p->z + (rndf(m) * 2 - 1) * 3; /* wander */
    }
  }
  gx = cw_clampf(gx, -HX + 1, HX - 1), gz = cw_clampf(gz, -HZ + 1, HZ - 1);
  steer(s, p->x, p->z, &gx, &gz);
  float mx = gx - p->x, mz = gz - p->z, ml = sqrtf(mx * mx + mz * mz);
  if (ml > 0.3f) in.mx = mx / ml, in.mz = mz / ml;
  else in.mx = in.mz = 0;
  if (lv == 0) in.mx *= 0.8f, in.mz *= 0.8f;

  /* throw: in reach, nothing in the way, with an aim error by level */
  if (m->hold_ticks == 0) in.ax = in.az = 0;
  static const float ERR[3] = { 0.5f, 0.2f, 0.07f };
  static const float WANT[3] = { 0.55f, 0.5f, 0.65f };
  bool cannon = p->gift == GIFT_CANNON;
  if (s->state == ST_PLAY && tgt >= 0 && (p->ammo > 0 || cannon) && td < (lv == 0 ? 9.0f : 9.5f) && !blocked(s, p->x, p->z, tx, tz) &&
      (lv > 0 || p->ammo >= MAX_AMMO - 1 || td < 5) && rndf(m) < WANT[lv] && m->hold_ticks == 0) {
    const snowman *q = &s->p[tgt];
    float lead = td / 15.0f;
    float a = cw_atan2(q->z + q->vz * lead - p->z, q->x + q->vx * lead - p->x) + (rndf(m) * 2 - 1) * ERR[lv];
    in.ax = cw_cos(a), in.az = cw_sin(a);
    m->hold_ticks = cannon ? 30 : (lv == 2 && rndf(m) < 0.35f) || (lv == 1 && rndf(m) < 0.15f) ? sim_charge_ticks_big() + 4 : 2;
    m->last_target = tgt;
    in.throw_held = true;
  }
  m->held = in;
  m->held.slide = false;
  return in;
}
