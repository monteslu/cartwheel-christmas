/* snowball: the rules (game.h). Plain floats on the fixed tick, the engine's deterministic trigonometry, one seeded
 * random stream: the same inputs give the same round on every host. */
#include <math.h>
#include <string.h>

#include "cartwheel/math.h"
#include "game.h"

#define PI_F 3.14159265f
#define DT (1.0f / TICK_HZ)
#define WALK 4.4f
#define WALK_BOOTS 6.4f
#define SLIDE_SPEED 9.5f
#define SLIDE_TICKS 20
#define SLIDE_CD 72
#define RELOAD 54
#define RELOAD_CANNON 7
#define CHARGE_BIG 36
#define CHARGE_AUTO 90
#define FLOP_TICKS 120
#define SHIELD_TICKS 90
#define SLOW_TICKS 24
#define FORT_REGROW 480
#define FORT_STEP 60
#define AIM_RANGE 12.5f
#define BUILD_TICKS 22 /* walking into a broken wall packs a layer back on this often */
/* the throw: a short wind-up (the arm goes back, then the ball leaves the mitten), a lob that peaks well over the
 * snowmen's hats and comes down on the snowman it was thrown at, chest high, or on the snow past it */
#define BALL_G 18.0f
#define HAND_Y 1.55f
#define CHEST_Y 0.95f
#define OVER_Y 2.15f   /* a ball higher than this flies over a snowman's hat */
#define WALL_Y 1.35f   /* and this over a snow wall: a lob clears the thrower's own wall; a snowman close behind a wall is
                        * covered, as the ball comes down to it */


static const float SPAWN[MAXP][2] = { { -5.6f, -2.8f }, { 5.6f, -2.8f }, { -5.6f, 2.8f }, { 5.6f, 2.8f } };
/* the walls: four round the quadrants, one each at the top and foot of the middle, one each side */
static const float FORTS[MAXF][4] = {
  { -3.7f, -1.95f, -2.5f, -2.6f }, { 2.5f, -2.6f, 3.7f, -1.95f }, { -3.7f, 1.95f, -2.5f, 2.6f }, { 2.5f, 2.6f, 3.7f, 1.95f },
  { -0.8f, -3.0f, 0.8f, -3.0f },   { -0.8f, 3.0f, 0.8f, 3.0f },   { -5.0f, -0.7f, -5.0f, 0.7f }, { 5.0f, -0.7f, 5.0f, 0.7f },
};
/* two little decorated firs either side of the pond */
static const float TREES[MAXT][3] = { { -2.95f, 0.0f, 0.42f }, { 2.95f, 0.0f, 0.42f } };

uint32_t sim_rand(sim *s) {
  uint32_t x = s->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return s->rng = x ? x : 0x9e3779b9u;
}
float sim_randf(sim *s) { return (float)(sim_rand(s) >> 8) / 16777216.0f; }
static int rand_range(sim *s, int lo, int hi) { return lo + (int)(sim_rand(s) % (uint32_t)(hi - lo + 1)); }

static void ev(sim *s, int kind, int a, int b, float x, float z) {
  if (s->ev_n < MAXEV) s->ev[s->ev_n++] = (sb_event){ kind, a, b, x, z, 0 };
}

bool sim_on_ice(float x, float z) {
  float u = x / POND_RX, v = z / POND_RZ;
  return u * u + v * v < 1.0f;
}

float sim_fort_dist(const fort *f, float x, float z) {
  float dx = f->x1 - f->x0, dz = f->z1 - f->z0, l2 = dx * dx + dz * dz;
  float t = l2 > 0 ? ((x - f->x0) * dx + (z - f->z0) * dz) / l2 : 0;
  t = cw_clampf(t, 0, 1);
  float px = f->x0 + dx * t - x, pz = f->z0 + dz * t - z;
  return sqrtf(px * px + pz * pz);
}
bool sim_fort_solid(const fort *f) { return f->hp > 0; }
bool sim_tree_near(const sim *s, float x, float z, float room) {
  for (int k = 0; k < s->ntrees; k++) {
    float dx = x - s->t[k].x, dz = z - s->t[k].z, r = s->t[k].r + room;
    if (dx * dx + dz * dz < r * r) return true;
  }
  return false;
}
int sim_charge_ticks_big(void) { return CHARGE_BIG; }

const char *sim_award_name(int a) {
  static const char *const N[AWARD_KINDS] = { "Top Thrower", "Star Catcher", "Super Slider", "Gift Grabber", "Flop Champ", "Never Gave Up", "Fort Master" };
  return a >= 0 && a < AWARD_KINDS ? N[a] : "";
}
const char *sim_gift_name(int g) {
  static const char *const N[GIFT_KINDS] = { "Triple toss", "Giant snowball", "Zoom boots", "Snow shield", "Snow cannon" };
  return g >= 0 && g < GIFT_KINDS ? N[g] : "";
}

int sim_place(const sim *s, int who) {
  int place = 1;
  for (int i = 0; i < s->players; i++)
    if (s->p[i].on && s->p[i].stars > s->p[who].stars) place++;
  return place;
}

void sim_init(sim *s, int players, uint32_t seed) {
  memset(s, 0, sizeof *s);
  s->rng = seed * 2654435761u + 12345u;
  if (!s->rng) s->rng = 1;
  s->players = players < 1 ? 1 : players > MAXP ? MAXP : players;
  for (int i = 0; i < s->players; i++) {
    snowman *p = &s->p[i];
    p->on = true;
    p->x = SPAWN[i][0], p->z = SPAWN[i][1];
    p->face = cw_atan2(-p->z, -p->x);
    p->ammo = MAX_AMMO;
    p->target = p->last_hit_by = -1;
    p->gift = -1;
    p->aim_help = true;
    p->wobble = 999;
    p->throw_anim = 999;
    p->shield = SHIELD_TICKS; /* everyone starts with a sparkle */
  }
  s->nforts = MAXF;
  for (int i = 0; i < MAXF; i++)
    s->f[i] = (fort){ FORTS[i][0], FORTS[i][1], FORTS[i][2], FORTS[i][3], 0.36f, 4, 4, 0, 17 + i * 31 };
  s->ntrees = MAXT;
  for (int i = 0; i < MAXT; i++) s->t[i] = (tree){ TREES[i][0], TREES[i][1], TREES[i][2] };
  s->state = ST_COUNT;
  s->state_ticks = 0;
  s->clock = ROUND_TICKS;
  s->next_star = 150;
  s->next_gift = 420;
  s->leader = -1;
  s->winner = -1;
}

/* ── aim ── */

static float wrap_pi(float a) {
  while (a > PI_F) a -= 2 * PI_F;
  while (a < -PI_F) a += 2 * PI_F;
  return a;
}

/* the snowman auto-aim picks along direction `dir` (within the cone), -1 none */
static int pick_target(const sim *s, int me, float dir, float cone) {
  const snowman *p = &s->p[me];
  int best = -1;
  float best_score = 1e9f;
  for (int i = 0; i < s->players; i++) {
    const snowman *q = &s->p[i];
    if (i == me || !q->on || q->flop) continue;
    float dx = q->x - p->x, dz = q->z - p->z, d = sqrtf(dx * dx + dz * dz);
    if (d > AIM_RANGE || d < 0.01f) continue;
    float off = fabsf(wrap_pi(cw_atan2(dz, dx) - dir));
    if (off > cone) continue;
    float score = d + off * 6.0f; /* a near one straight ahead first */
    if (score < best_score) best_score = score, best = i;
  }
  return best;
}

static float aim_dir(const sim *s, int me, const sb_input *in, int *target) {
  const snowman *p = &s->p[me];
  float stick = sqrtf(in->ax * in->ax + in->az * in->az);
  float dir = stick > 0.5f ? cw_atan2(in->az, in->ax) : p->face;
  if (stick > 0.5f && p->exact_aim) { *target = -1; return dir; }
  float cone = stick > 0.5f ? 0.22f : p->aim_help ? 0.96f : 0.38f; /* 12, 55, 22 degrees */
  int t = pick_target(s, me, dir, cone);
  /* nobody ahead and no stick: turn to the nearest snowman standing, wherever it is (a throw is for a snowman, never
   * for the fir or the wall that happens to be in front) */
  if (t < 0 && stick <= 0.5f && !s->old_throw) {
    float best = 1e9f;
    for (int i = 0; i < s->players; i++) {
      const snowman *q = &s->p[i];
      if (i == me || !q->on || q->flop) continue;
      float d2 = (q->x - p->x) * (q->x - p->x) + (q->z - p->z) * (q->z - p->z);
      if (d2 < best) best = d2, t = i;
    }
  }
  *target = t;
  if (t < 0) return dir;
  const snowman *q = &s->p[t];
  float dx = q->x - p->x, dz = q->z - p->z, d = sqrtf(dx * dx + dz * dz);
  float lead = d / 15.0f * (p->aim_help || stick > 0.5f ? 1.0f : 0.5f); /* where it will be */
  if (q->slide) lead *= 0.3f;
  return cw_atan2(dz + q->vz * lead, dx + q->vx * lead);
}

static void launch(sim *s, int me, float dir, int target, int kind) {
  snowman *p = &s->p[me];
  for (int i = 0; i < MAXB; i++) {
    ball *b = &s->b[i];
    if (b->live) continue;
    float c = cw_cos(dir), sn = cw_sin(dir);
    float speed = kind == 2 ? 7.0f : kind == 1 ? 12.5f : 15.0f;
    *b = (ball){ .live = true, .owner = me, .target = target, .big = kind == 1, .giant = kind == 2,
                 .homing = p->aim_help && kind != 2, .x = p->x + c * 0.6f, .z = p->z + sn * 0.6f,
                 .vx = c * speed, .vz = sn * speed, .y = kind == 2 ? 0.8f : s->old_throw ? 1.25f : HAND_Y };
    b->r = kind == 2 ? 0.8f : kind == 1 ? 0.34f : 0.2f;
    if (p->aim_help) b->r += 0.12f;
    b->life = kind == 2 ? 210 : kind == 1 ? 56 : 48;
    if (kind == 2) { b->vy = 0; return; }
    if (s->old_throw) { /* 0.6.0: an arc that comes down to the snow at the end of a fixed flight */
      float t = (float)b->life * DT;
      b->vy = (0.15f - b->y + 0.5f * 9.0f * t * t) / t;
      return;
    }
    /* a lob: chest high at the snowman it was thrown at (where it will be), else down on the snow at full reach; then
     * on down to the snow if it missed */
    float t = (float)b->life * DT, want = 0.12f;
    if (target >= 0) {
      const snowman *q = &s->p[target];
      float dx = q->x - b->x, dz = q->z - b->z, d = sqrtf(dx * dx + dz * dz);
      float tt = d / speed;
      if (tt < t) t = cw_clampf(tt, 0.16f, t), want = CHEST_Y;
    }
    b->vy = (want - b->y + 0.5f * BALL_G * t * t) / t;
    float down = (b->vy + sqrtf(b->vy * b->vy + 2 * BALL_G * (b->y - 0.1f))) / BALL_G; /* seconds to the snow */
    b->life = (int)(down * TICK_HZ) + 2;
    return;
  }
}

static void do_throw(sim *s, int me, const sb_input *in, bool big);
/* a throw begins: the snowman turns to its aim and winds up; the ball goes WINDUP ticks later (do_throw) */
static void begin_throw(sim *s, int me, const sb_input *in, bool big) {
  snowman *p = &s->p[me];
  if (s->old_throw || p->gift == GIFT_CANNON || p->gift == GIFT_GIANT) { do_throw(s, me, in, big); return; }
  if (p->ammo <= 0 || p->windup) return;
  int target;
  p->face = aim_dir(s, me, in, &target);
  p->windup = big ? WINDUP_BIG : WINDUP_TAP;
  p->wind_big = big, p->wind_ax = in->ax, p->wind_az = in->az;
}

static void do_throw(sim *s, int me, const sb_input *in, bool big) {
  snowman *p = &s->p[me];
  bool cannon = p->gift == GIFT_CANNON;
  if (p->ammo <= 0 && !cannon) return;
  int target;
  float dir = aim_dir(s, me, in, &target);
  p->face = dir;
  int kind = big ? 1 : 0;
  if (p->gift == GIFT_GIANT) kind = 2, p->gift = -1, p->gift_ticks = 0;
  launch(s, me, dir, target, kind);
  if (p->gift == GIFT_TRIPLE && kind != 2) {
    launch(s, me, dir - 0.26f, target, kind);
    launch(s, me, dir + 0.26f, target, kind);
  }
  if (!cannon) {
    p->ammo--;
    if (p->reload <= 0) p->reload = RELOAD;
  }
  p->throws++;
  p->throw_anim = 0;
  ev(s, EV_THROW, me, kind, p->x, p->z);
}

/* ── hits ── */

static void score(sim *s, int who, int pts) { s->p[who].stars += pts; }

static void hit(sim *s, ball *b, int victim) {
  snowman *q = &s->p[victim];
  if (q->ice_shield) {
    q->ice_shield = false;
    q->gift = -1, q->gift_ticks = 0;
    ev(s, EV_SHIELD, victim, b->owner, q->x, q->z);
    return;
  }
  int dmg = b->giant ? FLOP_HITS : b->big ? 2 : 1;
  int pts = (b->big || b->giant ? 2 : 1) + (victim == s->leader ? 1 : 0);
  score(s, b->owner, pts);
  s->p[b->owner].hits++;
  q->last_hit_by = b->owner;
  q->wobble = 0;
  float l = sqrtf(b->vx * b->vx + b->vz * b->vz);
  if (l > 0.01f) {
    bool heavy = b->big || b->giant;
    float push = s->old_throw ? (heavy ? 5.0f : 1.6f) : heavy ? 7.0f : 1.6f;
    q->vx += b->vx / l * push, q->vz += b->vz / l * push;
    q->hdx = b->vx / l, q->hdz = b->vz / l;
    if (heavy && !s->old_throw) q->knock = KNOCK_TICKS, q->windup = 0, q->charge = 0;
  }
  ev(s, EV_HIT, victim, b->owner, q->x, q->z);
  if (s->ev_n) s->ev[s->ev_n - 1].c = pts;
  q->hits_taken += dmg;
  if (q->hits_taken >= FLOP_HITS) {
    q->hits_taken = FLOP_HITS;
    q->flop = FLOP_TICKS;
    q->charge = 0;
    q->windup = 0, q->knock = 0;
    q->slide = 0;
    q->flopped++;
    s->p[b->owner].flops_given++;
    score(s, b->owner, 1);
    ev(s, EV_FLOP, victim, b->owner, q->x, q->z);
    if (s->ev_n) s->ev[s->ev_n - 1].c = 1;
  } else q->slow = SLOW_TICKS;
}

static void splat(sim *s, const ball *b, int on_wall) {
  ev(s, EV_SPLAT, on_wall, b->owner, b->x, b->z);
  if (s->ev_n) s->ev[s->ev_n - 1].c = (int)(cw_clampf(b->y, 0, 4) * 100);
}

static void step_balls(sim *s) {
  for (int i = 0; i < MAXB; i++) {
    ball *b = &s->b[i];
    if (!b->live) continue;
    b->age++;
    /* big aim help: a gentle turn toward the marked snowman (at most 70 degrees a second, only when it is ahead) */
    if (b->homing && b->target >= 0 && !s->p[b->target].flop) {
      const snowman *q = &s->p[b->target];
      float want = cw_atan2(q->z - b->z, q->x - b->x), have = cw_atan2(b->vz, b->vx);
      float d = wrap_pi(want - have);
      if (fabsf(d) < 1.05f) {
        float turn = cw_clampf(d, -0.0204f, 0.0204f), c = cw_cos(turn), sn = cw_sin(turn);
        float vx = b->vx * c - b->vz * sn, vz = b->vx * sn + b->vz * c;
        b->vx = vx, b->vz = vz;
      }
    }
    b->x += b->vx * DT, b->z += b->vz * DT;
    if (!b->giant) b->vy -= (s->old_throw ? 9.0f : BALL_G) * DT, b->y += b->vy * DT;
    /* dodges: a ball passing close by a sliding snowman */
    for (int k = 0; k < s->players; k++) {
      snowman *q = &s->p[k];
      if (k == b->owner || !q->on || !q->slide) continue;
      float dx = q->x - b->x, dz = q->z - b->z;
      if (dx * dx + dz * dz < (BODY_R + b->r + 0.5f) * (BODY_R + b->r + 0.5f) && !b->dodged) {
        b->dodged = true;
        q->dodges++;
        ev(s, EV_DODGE, k, b->owner, q->x, q->z);
      }
    }
    int age = b->age;
    bool gone = false;
    /* snowmen */
    for (int k = 0; k < s->players && !gone; k++) {
      snowman *q = &s->p[k];
      if (k == b->owner || !q->on || q->flop || q->slide || q->shield || (b->hitmask >> k & 1)) continue;
      if (!b->giant && !s->old_throw && b->y > OVER_Y) continue; /* over its hat */
      float dx = q->x - b->x, dz = q->z - b->z, rr = BODY_R * 0.9f + b->r;
      if (dx * dx + dz * dz < rr * rr) {
        hit(s, b, k);
        if (!b->giant) gone = true;
        else b->hitmask |= (uint8_t)(1u << k); /* a giant ball rolls on through: it hits each snowman once */
      }
    }
    /* walls */
    for (int k = 0; k < s->nforts && !gone; k++) {
      fort *f = &s->f[k];
      if (!sim_fort_solid(f)) continue;
      if (!b->giant && !s->old_throw && b->y > WALL_Y) continue;
      if (sim_fort_dist(f, b->x, b->z) < f->r + (b->giant ? b->r : b->r * 0.6f)) {
        if (b->giant) f->hp = 0;
        else f->hp--, gone = true;
        f->regrow = FORT_REGROW;
        s->p[b->owner].fort_hits++;
        ev(s, EV_FORT, k, f->hp, b->x, b->z);
        if (gone) splat(s, b, 1);
      }
    }
    /* the firs: a ball splats on the boughs (a giant one too) */
    if (!gone && b->y < 2.4f && sim_tree_near(s, b->x, b->z, b->r * 0.6f)) {
      gone = true;
      splat(s, b, 1);
    }
    if (!gone && (age >= b->life || (!b->giant && !s->old_throw && b->y <= 0.1f && b->vy < 0) || fabsf(b->x) > HX + 1.5f || fabsf(b->z) > HZ + 1.5f)) {
      gone = true;
      splat(s, b, 0);
    }
    if (gone) b->live = false;
  }
}

/* ── snowmen ── */

static void push_out_of_forts(sim *s, snowman *p) {
  for (int k = 0; k < s->nforts; k++) {
    const fort *f = &s->f[k];
    if (!sim_fort_solid(f)) continue;
    float dx = f->x1 - f->x0, dz = f->z1 - f->z0, l2 = dx * dx + dz * dz;
    float t = cw_clampf(((p->x - f->x0) * dx + (p->z - f->z0) * dz) / l2, 0, 1);
    float cx = f->x0 + dx * t, cz = f->z0 + dz * t, ox = p->x - cx, oz = p->z - cz, d = sqrtf(ox * ox + oz * oz);
    float need = f->r + BODY_R * 0.8f;
    if (d < need) {
      if (d < 0.001f) ox = -dz, oz = dx, d = sqrtf(l2);
      p->x = cx + ox / d * need, p->z = cz + oz / d * need;
      float vn = (p->vx * ox + p->vz * oz) / d;
      if (vn < 0) p->vx -= vn * ox / d, p->vz -= vn * oz / d;
    }
  }
}

static void push_out_of_trees(sim *s, snowman *p) {
  for (int k = 0; k < s->ntrees; k++) {
    const tree *t = &s->t[k];
    float ox = p->x - t->x, oz = p->z - t->z, d = sqrtf(ox * ox + oz * oz), need = t->r + BODY_R * 0.8f;
    if (d >= need) continue;
    if (d < 0.001f) ox = 0, oz = 1, d = 1;
    p->x = t->x + ox / d * need, p->z = t->z + oz / d * need;
    float vn = (p->vx * ox + p->vz * oz) / d;
    if (vn < 0) p->vx -= vn * ox / d, p->vz -= vn * oz / d;
  }
}

/* the snowmen stay near each other, so the camera can keep them all big on the screen: a step that takes a snowman
 * farther than SPAN_X / SPAN_Z from the farthest other snowman is eased, its outward part fading to a stop over
 * SPAN_SOFT metres (walking back in, or along, is never held) */
#define SPAN_X 10.5f
#define SPAN_Z 5.6f
#define SPAN_SOFT 0.6f
static float leash_axis(float was, float now, float lo, float hi, float span) {
  float sn = fmaxf(now - lo, hi - now), so = fmaxf(was - lo, hi - was);
  if (sn <= span || sn <= so) return now;
  return was + (now - was) * cw_clampf(1 - (sn - span) / SPAN_SOFT, 0, 1);
}
static void leash(const sim *s, int i, float ox, float oz, snowman *p) {
  if (s->no_leash) return;
  float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
  for (int k = 0; k < s->players; k++) {
    if (k == i || !s->p[k].on) continue;
    x0 = fminf(x0, s->p[k].x), x1 = fmaxf(x1, s->p[k].x), z0 = fminf(z0, s->p[k].z), z1 = fmaxf(z1, s->p[k].z);
  }
  if (x0 > x1) return;
  float nx = leash_axis(ox, p->x, x0, x1, SPAN_X), nz = leash_axis(oz, p->z, z0, z1, SPAN_Z);
  if (nx != p->x) p->vx = (nx - ox) / DT, p->x = nx; /* held back: it slows (the walk eases too) */
  if (nz != p->z) p->vz = (nz - oz) / DT, p->z = nz;
}

static void step_player(sim *s, int i, const sb_input *in) {
  snowman *p = &s->p[i];
  if (!p->on) return;
  if (p->wobble < 999) p->wobble++;
  if (p->throw_anim < 999) p->throw_anim++;
  if (p->build_anim < 999) p->build_anim++;
  if (p->shield > 0) p->shield--;
  if (p->slow > 0) p->slow--;
  if (p->knock > 0) p->knock--;
  if (p->slide_cd > 0) p->slide_cd--;
  if (p->gift >= 0 && p->gift_ticks > 0 && --p->gift_ticks == 0) p->gift = -1, p->ice_shield = false;
  if (p->flop > 0) {
    p->vx *= 0.8f, p->vz *= 0.8f;
    p->x += p->vx * DT, p->z += p->vz * DT;
    if (--p->flop == 0) {
      p->hits_taken = 0;
      p->shield = SHIELD_TICKS;
      p->ammo = MAX_AMMO;
      ev(s, EV_REBUILD, i, 0, p->x, p->z);
    }
    return;
  }
  /* reload: one snowball every RELOAD ticks while not full */
  int reload = p->gift == GIFT_CANNON ? RELOAD_CANNON : RELOAD;
  if (p->ammo < MAX_AMMO) {
    if (p->reload <= 0 || p->reload > reload) p->reload = reload;
    if (--p->reload <= 0) p->ammo++, p->reload = p->ammo < MAX_AMMO ? reload : 0;
  }
  float mx = in->mx, mz = in->mz, ml = sqrtf(mx * mx + mz * mz);
  if (ml > 1) mx /= ml, mz /= ml, ml = 1;
  bool ice = sim_on_ice(p->x, p->z);
  if (p->slide > 0) {
    p->slide--;
    p->vx = p->sdx * SLIDE_SPEED, p->vz = p->sdz * SLIDE_SPEED;
  } else {
    if (in->slide && p->slide_cd <= 0) {
      float dx = mx, dz = mz;
      if (ml < 0.2f) dx = cw_cos(p->face), dz = cw_sin(p->face);
      float l = sqrtf(dx * dx + dz * dz);
      p->sdx = dx / l, p->sdz = dz / l;
      p->slide = SLIDE_TICKS, p->slide_cd = SLIDE_CD;
      p->charge = 0;
      ev(s, EV_SLIDE, i, 0, p->x, p->z);
    }
    float speed = (p->gift == GIFT_BOOTS ? WALK_BOOTS : WALK) * (p->slow ? 0.45f : 1.0f) * (p->charge > 0 ? 0.7f : 1.0f);
    float k = ice ? 0.035f : p->knock ? 0.05f : 0.28f;
    p->vx += (mx * speed - p->vx) * k, p->vz += (mz * speed - p->vz) * k;
    if (ml > 0.2f) p->face = cw_atan2(mz, mx);
  }
  float ox = p->x, oz = p->z;
  p->x += p->vx * DT, p->z += p->vz * DT;
  p->x = cw_clampf(p->x, -HX + BODY_R, HX - BODY_R);
  p->z = cw_clampf(p->z, -HZ + BODY_R, HZ - BODY_R);
  if (!p->knock) leash(s, i, ox, oz, p); /* a knock-back slides the snowman on even past the others' reach */
  push_out_of_forts(s, p);
  push_out_of_trees(s, p);
  /* building: walking into a broken wall packs it back up, a layer at a time */
  {
    int wall = -1;
    if (ml > 0.3f && p->slide == 0 && p->charge == 0)
      for (int k = 0; k < s->nforts; k++) {
        const fort *f = &s->f[k];
        if (f->hp >= f->hp_max) continue;
        float dx = f->x1 - f->x0, dz = f->z1 - f->z0, l2 = dx * dx + dz * dz;
        float t = cw_clampf(((p->x - f->x0) * dx + (p->z - f->z0) * dz) / l2, 0, 1);
        float cx = f->x0 + dx * t - p->x, cz = f->z0 + dz * t - p->z, d = sqrtf(cx * cx + cz * cz);
        if (d < f->r + BODY_R * 0.8f + 0.12f && (cx * mx + cz * mz) > 0.2f * d) { wall = k; break; }
      }
    if (wall < 0) p->build = 0;
    else if (++p->build >= BUILD_TICKS) {
      fort *f = &s->f[wall];
      p->build = 0;
      p->build_anim = 0;
      p->built++;
      f->hp++;
      f->regrow = FORT_REGROW;
      ev(s, EV_BUILD, i, wall, (f->x0 + f->x1) * 0.5f, (f->z0 + f->z1) * 0.5f);
      push_out_of_forts(s, p);
    }
  }
  float moved = sqrtf((p->x - ox) * (p->x - ox) + (p->z - oz) * (p->z - oz));
  p->stride += (int)(moved * 100.0f);
  if (p->stride >= 55 && !ice && p->slide == 0) p->stride -= 55, ev(s, EV_STEP, i, 0, p->x, p->z);
  if (p->stride >= 55) p->stride -= 55;

  /* throwing: tap for a snowball, hold for a big one (let go to throw; it goes by itself at the top) */
  if (s->state != ST_PLAY) { p->charge = 0, p->windup = 0, p->was_held = in->throw_held; }
  else {
    int t;
    float dir = aim_dir(s, i, in, &t);
    (void)dir;
    p->target = (p->ammo > 0 || p->gift == GIFT_CANNON) ? t : -1;
    bool can = p->ammo > 0 || p->gift == GIFT_CANNON;
    if (p->gift == GIFT_CANNON) { /* rapid fire while held */
      if (in->throw_held && p->throw_anim >= 8) do_throw(s, i, in, false);
      p->charge = 0;
    } else if (p->windup > 0) { /* winding up: the ball goes at the end */
      if (--p->windup == 0) {
        sb_input w = *in;
        w.ax = p->wind_ax, w.az = p->wind_az;
        do_throw(s, i, &w, p->wind_big);
      }
      p->charge = 0;
    } else if (in->throw_held && can && p->slide == 0 && !p->knock) {
      if (!p->was_held || p->charge > 0) p->charge++;
      if (p->charge >= CHARGE_AUTO) begin_throw(s, i, in, true), p->charge = 0;
    } else if (!in->throw_held && p->charge > 0) {
      begin_throw(s, i, in, p->charge >= CHARGE_BIG);
      p->charge = 0;
    } else p->charge = 0;
    p->was_held = in->throw_held;
  }
}

static void separate(sim *s) {
  for (int i = 0; i < s->players; i++)
    for (int j = i + 1; j < s->players; j++) {
      snowman *a = &s->p[i], *b = &s->p[j];
      if (!a->on || !b->on) continue;
      float dx = b->x - a->x, dz = b->z - a->z, d2 = dx * dx + dz * dz, need = BODY_R * 1.7f;
      if (d2 < need * need && d2 > 1e-6f) {
        float d = sqrtf(d2), push = (need - d) * 0.5f;
        a->x -= dx / d * push, a->z -= dz / d * push;
        b->x += dx / d * push, b->z += dz / d * push;
      }
    }
}

/* ── stars and gifts ── */

static bool spot_clear(const sim *s, float x, float z, float room) {
  if (fabsf(x) > HX - 1.0f || fabsf(z) > HZ - 1.0f) return false;
  for (int k = 0; k < s->nforts; k++)
    if (sim_fort_dist(&s->f[k], x, z) < s->f[k].r + room) return false;
  if (sim_tree_near(s, x, z, room)) return false;
  for (int k = 0; k < MAXS; k++)
    if (s->s[k].live && (s->s[k].x - x) * (s->s[k].x - x) + (s->s[k].z - z) * (s->s[k].z - z) < 4) return false;
  for (int k = 0; k < MAXG; k++)
    if (s->g[k].live && (s->g[k].x - x) * (s->g[k].x - x) + (s->g[k].z - z) * (s->g[k].z - z) < 4) return false;
  return true;
}

static void step_stars(sim *s) {
  int live = 0;
  for (int k = 0; k < MAXS; k++) {
    star *st = &s->s[k];
    if (!st->live) continue;
    live++;
    st->age++;
    if (st->y > 0) {
      st->y -= 6.0f * DT;
      if (st->y <= 0) st->y = 0, ev(s, EV_STAR_LAND, k, 0, st->x, st->z);
    }
    if (st->age > 900) { st->live = false; continue; }
    if (st->y > 1.0f) continue;
    for (int i = 0; i < s->players; i++) {
      snowman *p = &s->p[i];
      if (!p->on || p->flop) continue;
      float dx = p->x - st->x, dz = p->z - st->z;
      if (dx * dx + dz * dz < 0.95f * 0.95f) {
        score(s, i, st->worth);
        p->stars_caught++;
        st->live = false;
        ev(s, EV_STAR_PICK, i, st->worth, st->x, st->z);
        break;
      }
    }
  }
  if (s->state != ST_PLAY) return;
  if (--s->next_star > 0) return;
  s->next_star = s->storm ? rand_range(s, 150, 240) : rand_range(s, 330, 510);
  if (live >= (s->storm ? 5 : 3)) return;
  for (int tries = 0; tries < 12; tries++) {
    float x = (sim_randf(s) * 2 - 1) * (HX - 1.5f), z = (sim_randf(s) * 2 - 1) * (HZ - 1.4f);
    if (!spot_clear(s, x, z, 0.8f)) continue;
    for (int k = 0; k < MAXS; k++)
      if (!s->s[k].live) { s->s[k] = (star){ true, x, z, 7.0f, 0, s->storm ? 2 : 1 }; break; }
    return;
  }
}

static int trailing_player(sim *s) {
  int low = 1 << 30, n = 0, pick[MAXP];
  for (int i = 0; i < s->players; i++)
    if (s->p[i].on && s->p[i].stars < low) low = s->p[i].stars;
  for (int i = 0; i < s->players; i++)
    if (s->p[i].on && s->p[i].stars == low) pick[n++] = i;
  return n ? pick[sim_rand(s) % (uint32_t)n] : 0;
}

static void step_gifts(sim *s) {
  int live = 0;
  for (int k = 0; k < MAXG; k++) {
    gift *g = &s->g[k];
    if (!g->live) continue;
    live++;
    if (++g->age > 900) { g->live = false; continue; }
    if (g->age < 20) continue; /* still popping up */
    for (int i = 0; i < s->players; i++) {
      snowman *p = &s->p[i];
      if (!p->on || p->flop) continue;
      float dx = p->x - g->x, dz = p->z - g->z;
      if (dx * dx + dz * dz < 0.95f * 0.95f) {
        int kind = g->kind;
        if (i == s->leader && kind == GIFT_GIANT) kind = GIFT_BOOTS + (int)(sim_rand(s) % 3u); /* the leader never gets the strongest */
        p->gift = kind;
        p->ice_shield = kind == GIFT_SHIELD;
        p->gift_ticks = kind == GIFT_TRIPLE || kind == GIFT_BOOTS ? 600 : kind == GIFT_CANNON ? 360 : 900;
        p->gifts_opened++;
        g->live = false;
        ev(s, EV_GIFT_OPEN, i, kind, g->x, g->z);
        break;
      }
    }
  }
  if (s->state != ST_PLAY) return;
  if (--s->next_gift > 0) return;
  s->next_gift = rand_range(s, 480, 720);
  if (live >= 2) return;
  int near = trailing_player(s);
  const snowman *p = &s->p[near];
  for (int tries = 0; tries < 16; tries++) {
    float a = sim_randf(s) * 2 * PI_F, d = 2.5f + sim_randf(s) * 1.8f;
    float x = cw_clampf(p->x + cw_cos(a) * d, -HX + 1.2f, HX - 1.2f), z = cw_clampf(p->z + cw_sin(a) * d, -HZ + 1.2f, HZ - 1.2f);
    if (!spot_clear(s, x, z, 0.9f)) continue;
    for (int k = 0; k < MAXG; k++)
      if (!s->g[k].live) {
        s->g[k] = (gift){ true, x, z, (int)(sim_rand(s) % GIFT_KINDS), 0, near };
        ev(s, EV_GIFT_POP, k, s->g[k].kind, x, z);
        break;
      }
    return;
  }
}

static void step_forts(sim *s) {
  for (int k = 0; k < s->nforts; k++) {
    fort *f = &s->f[k];
    if (f->hp >= f->hp_max) continue;
    if (--f->regrow > 0) continue;
    f->hp++;
    f->regrow = FORT_STEP;
    ev(s, EV_FORT_GROW, k, f->hp, (f->x0 + f->x1) * 0.5f, (f->z0 + f->z1) * 0.5f);
  }
}

/* ── the end ── */

static void give_awards(sim *s) {
  int stat[MAXP][AWARD_KINDS];
  for (int i = 0; i < s->players; i++) {
    const snowman *p = &s->p[i];
    stat[i][AWARD_THROWER] = p->hits;
    stat[i][AWARD_STARS] = p->stars_caught;
    stat[i][AWARD_DODGER] = p->dodges;
    stat[i][AWARD_GIFTS] = p->gifts_opened;
    stat[i][AWARD_FLOPPER] = p->flops_given;
    stat[i][AWARD_SPIRIT] = p->flopped;
    stat[i][AWARD_BUILDER] = p->fort_hits + p->built * 3;
    s->award[i] = -1;
  }
  bool used[AWARD_KINDS] = { 0 };
  for (int round = 0; round < s->players; round++) {
    int bi = -1, ba = -1;
    float best = 0;
    for (int a = 0; a < AWARD_KINDS; a++) {
      if (used[a] || a == AWARD_SPIRIT) continue;
      int mx = 0;
      for (int i = 0; i < s->players; i++) if (stat[i][a] > mx) mx = stat[i][a];
      if (!mx) continue;
      for (int i = 0; i < s->players; i++) {
        if (s->award[i] >= 0 || !stat[i][a]) continue;
        float v = (float)stat[i][a] / (float)mx + (stat[i][a] == mx ? 0.5f : 0);
        if (v > best) best = v, bi = i, ba = a;
      }
    }
    if (bi < 0) break;
    s->award[bi] = ba, used[ba] = true;
  }
  for (int i = 0; i < s->players; i++)
    if (s->award[i] < 0) s->award[i] = AWARD_SPIRIT;
  int top = -1, n = 0;
  for (int i = 0; i < s->players; i++) {
    if (s->p[i].stars > top) top = s->p[i].stars, n = 0;
    if (s->p[i].stars == top) n++;
  }
  s->winner = -1;
  if (n == 1)
    for (int i = 0; i < s->players; i++)
      if (s->p[i].stars == top) s->winner = i;
}

static void update_leader(sim *s) {
  int top = 0, who = -1, n = 0;
  for (int i = 0; i < s->players; i++) {
    if (s->p[i].stars > top) top = s->p[i].stars, who = i, n = 1;
    else if (s->p[i].stars == top && top > 0) n++;
  }
  int lead = n == 1 ? who : -1;
  if (lead != s->leader) {
    s->leader = lead;
    ev(s, EV_CROWN, lead, 0, lead >= 0 ? s->p[lead].x : 0, lead >= 0 ? s->p[lead].z : 0);
  }
}

static uint32_t mix32(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

void sim_step(sim *s, const sb_input in[MAXP]) {
  s->ev_n = 0;
  s->tick++;
  s->state_ticks++;
  if (s->state == ST_COUNT && s->hold) s->state_ticks = 0;
  else if (s->state == ST_COUNT) {
    if (s->state_ticks % TICK_HZ == 0 && s->state_ticks < COUNT_TICKS) ev(s, EV_TICK_DOWN, 0, (COUNT_TICKS - s->state_ticks) / TICK_HZ, 0, 0);
    if (s->state_ticks >= COUNT_TICKS) s->state = ST_PLAY, s->state_ticks = 0, ev(s, EV_GO, 0, 0, 0, 0);
  } else if (s->state == ST_PLAY) {
    s->clock--;
    if (s->clock == STORM_TICKS) s->storm = true, ev(s, EV_STORM, 0, 0, 0, 0);
    if (s->clock <= 5 * TICK_HZ && s->clock > 0 && s->clock % TICK_HZ == 0) ev(s, EV_TICK_DOWN, 0, s->clock / TICK_HZ, 0, 0);
    if (s->clock <= 0) {
      s->clock = 0;
      s->state = ST_END, s->state_ticks = 0;
      for (int i = 0; i < MAXB; i++) s->b[i].live = false;
      give_awards(s);
      ev(s, EV_TIME, s->winner, 0, 0, 0);
    }
  }
  static const sb_input none;
  for (int i = 0; i < s->players; i++) step_player(s, i, s->state == ST_END ? &none : &in[i]);
  separate(s);
  for (int i = 0; i < s->players; i++) push_out_of_forts(s, &s->p[i]), push_out_of_trees(s, &s->p[i]);
  step_balls(s);
  step_forts(s);
  for (int i = 0; i < s->players; i++) push_out_of_forts(s, &s->p[i]); /* a wall that grew back under a snowman */
  for (int i = 0; i < s->players; i++) {
    snowman *p = &s->p[i];
    p->x = cw_clampf(p->x, -HX + BODY_R, HX - BODY_R), p->z = cw_clampf(p->z, -HZ + BODY_R, HZ - BODY_R);
  }
  step_stars(s);
  step_gifts(s);
  if (s->state == ST_PLAY) update_leader(s);
  uint32_t h = 2166136261u;
  h = mix32(h, (uint32_t)s->tick);
  for (int i = 0; i < s->players; i++) {
    const snowman *p = &s->p[i];
    h = mix32(h, fbits(p->x)), h = mix32(h, fbits(p->z)), h = mix32(h, (uint32_t)p->stars), h = mix32(h, (uint32_t)p->ammo);
  }
  for (int i = 0; i < MAXB; i++)
    if (s->b[i].live) h = mix32(h, fbits(s->b[i].x)), h = mix32(h, fbits(s->b[i].z));
  h = mix32(h, s->rng);
  s->hash = h;
}
