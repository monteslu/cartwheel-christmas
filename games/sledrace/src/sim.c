/* The race: six sleds on a hill, one tick at a time. Gravity pulls each sled down the fall line of the snow under it
 * (the course's grade, the dish across the lane, the berms, the ramps: all from sim_surface), steering sets how fast it
 * slides across, drag and the carve hold its speed back. Kind to kids by design:
 *   - nobody crashes out: a snowman is a poof of snow and a short slowdown, a landing mid-trick is a wobble;
 *   - a tailwind for whoever is behind the leader (never a brake on a person in front), presents worth more further
 *     back, computer kids that ease off once far ahead of every person;
 *   - steering help: a person's stick let go, the sled follows the racing line toward presents and gates.
 * Depth for grown-ups: the inside line is shorter, carving costs speed, a tuck is faster but steers wider, drafting,
 * a push start on the green light, trick chains for a landing boost. */
#include <math.h>
#include <string.h>

#include "sim.h"

#define G 9.8f

static float clampf_(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float absf(float x) { return x < 0 ? -x : x; }

/* the sleds (small differences: any sled can win) */
typedef struct {
  const char *name;
  float drag, turn, carve, air, spin_t, flip_t;
} sled_stats;
static const sled_stats SLED[SLEDS] = {
  { "Toboggan", 0.0072f, 6.6f, 1.00f, 1.00f, 0.60f, 0.78f },
  { "Runner sled", 0.0076f, 7.8f, 0.80f, 1.00f, 0.60f, 0.78f },
  { "Saucer", 0.0077f, 7.4f, 0.90f, 1.02f, 0.46f, 0.80f },
  { "Snow tube", 0.0076f, 6.9f, 0.95f, 1.12f, 0.58f, 0.76f },
};
const char *sim_sled_name(int sled) { return SLED[sled < 0 || sled >= SLEDS ? 0 : sled].name; }
#define GRAB_T 0.5f

void sim_race_init(sim_race *R, sim_hill *h, int humans, const int *sleds, const int *kids, int cpu_level, uint64_t seed) {
  memset(R, 0, sizeof *R);
  R->hill = h;
  R->humans = humans;
  R->cpu_level = cpu_level;
  R->state = RACE_LINEUP;
  cw_rng_seed(&R->rng, seed);
  for (int i = 0; i < RACERS; i++) {
    sim_racer *r = &R->r[i];
    r->human = i < humans;
    r->sled = sleds ? sleds[i] : i % SLEDS;
    r->kid = kids ? kids[i] : i;
    r->cpu_level = cpu_level;
    /* the grid: two rows of three on the pad, people in front */
    int row = i / 3, col = i % 3;
    r->s = -3.0f - 4.5f * (float)row;
    r->d = (float)(col - 1) * 4.2f + (row ? 2.1f : 0);
    r->y = sim_surface(h, r->s, r->d);
    r->ai_noise = cw_rng_range(&R->rng, -1, 1);
    r->ai_react = 0;
    R->help[i] = true;
  }
}

void sim_race_go(sim_race *R) {
  R->state = RACE_COUNT;
  R->ticks = 0;
}

float sim_progress(const sim_race *R, int i) {
  const sim_racer *r = &R->r[i];
  return r->finished ? R->hill->len + 1000.0f - r->finish_time : r->s;
}

int sim_place_of(const sim_race *R, int i) {
  if (R->r[i].finished) return R->r[i].place;
  int p = 1;
  float me = sim_progress(R, i);
  for (int j = 0; j < RACERS; j++)
    if (j != i && (sim_progress(R, j) > me || (sim_progress(R, j) == me && j < i))) p++;
  return p;
}

/* the tailwind for a racer behind the leader: 0..1 */
float sim_tailwind(const sim_race *R, int i) {
  if (R->no_catchup) return 0;
  float lead = -1e9f;
  for (int j = 0; j < RACERS; j++)
    if (!R->r[j].finished && R->r[j].s > lead) lead = R->r[j].s;
  for (int j = 0; j < RACERS; j++)
    if (R->r[j].finished) lead = R->hill->len;
  return clampf_((lead - R->r[i].s - 12.0f) / 70.0f, 0, 1);
}

/* seconds this racer has left in the air, roughly: rising vy, then falling to a ground that drops ahead */
static float air_left(const sim_race *R, const sim_racer *r) {
  float above = r->y - sim_surface(R->hill, r->s, r->d), fall = sim_grade(R->hill, r->s) * r->v;
  float vy = r->vy + fall; /* the ground falls away at this speed, as if the sled rose */
  float disc = vy * vy + 2 * G * (above > 0 ? above : 0);
  return (vy + sqrtf(disc)) / G;
}

/* ── the computer's steering (computer kids, and a person's racer with the stick let go) ── */
void sim_cpu_input(sim_race *R, int i, sim_input *out, int quality) {
  const sim_hill *h = R->hill;
  sim_racer *r = &R->r[i];
  memset(out, 0, sizeof *out);
  float look = 8 + r->v * 0.5f, s_at = r->s + look;
  float target = sim_lerp_at(h, h->line, s_at);
  float w = sim_width(h, r->s);
  /* a present or a gate ahead in reach: go for it */
  float best = 1e9f;
  for (int p = 0; p < h->presents; p++) {
    float ds = h->present[p].s - r->s;
    if (r->got[p] || ds < 5 || ds > 40) continue;
    float reach = ds * (quality == CPU_GENTLE ? 0.22f : quality == CPU_NORMAL ? 0.32f : 0.42f);
    float off = absf(h->present[p].d - r->d);
    if (off < reach && off + ds * 0.1f < best) best = off + ds * 0.1f, target = h->present[p].d;
  }
  for (int g = 0; g < h->gates; g++) {
    float ds = h->gate[g].s - r->s;
    if (r->gate_got[g] || ds < 4 || ds > 50) continue;
    if (absf(h->gate[g].d - r->d) < ds * 0.4f) { target = h->gate[g].d; break; }
  }
  /* a snowman in the way: round it */
  for (int k = 0; k < h->snowmen; k++) {
    float ds = h->snowman[k].s - r->s;
    if (R->snowman_down[k] || ds < 2 || ds > 26) continue;
    float sd = h->snowman[k].d;
    if (absf(target - sd) < 2.0f) target = sd + (target >= sd ? 2.4f : -2.4f);
  }
  /* the gentle ones wander */
  if (quality == CPU_GENTLE) target += r->ai_noise * 2.4f;
  target = clampf_(target, -w + 0.8f, w - 0.8f);
  r->ai_target = target;
  float steer = (target - r->d) * 0.32f - r->vd * 0.24f;
  /* lead the curve: steer toward the inside before the turn pushes out */
  steer -= sim_lerp_at(h, h->k, r->s + 6) * r->v * r->v * 0.022f;
  out->steer = clampf_(steer, -1, 1);
  out->tuck = absf(out->steer) < (quality == CPU_GENTLE ? 0.15f : 0.4f);
  /* tricks in the air: the planned number if there is time */
  if (r->air && r->trick == TRICK_NONE) {
    float left = air_left(R, r), need = SLED[r->sled].flip_t + 0.12f;
    int want = r->ai_trick_plan;
    if (r->tricks_air < want && left > need) {
      int pick = (r->tricks_air + i) % 3;
      if (pick == 0) out->spin = true;
      else if (pick == 1 && left > SLED[r->sled].flip_t + 0.15f) out->flip = true;
      else out->grab = true;
    }
  }
}

static uint32_t fold(uint32_t h, float v) {
  int32_t q = (int32_t)(v * 1000.0f);
  const uint8_t *b = (const uint8_t *)&q;
  for (int k = 0; k < 4; k++) h = (h ^ b[k]) * 16777619u;
  return h;
}

static void start_trick(sim_racer *r, int t) {
  r->trick = t;
  r->trick_t = 0;
  r->ev |= EV_TRICK_START;
}

static void racer_tick(sim_race *R, int i, sim_input in) {
  sim_hill *h = R->hill;
  sim_racer *r = &R->r[i];
  const sled_stats *sl = &SLED[r->sled];
  const float dt = TICK;
  float prev_s = r->s;
  bool go = R->state == RACE_GO || R->state == RACE_DONE;

  if (!go) { /* on the pad: still, the person can shuffle */
    r->y = sim_surface(h, r->s, r->d);
    return;
  }
  if (r->finished) { /* the runout: ease to a stop in a row by finishing place */
    in.steer = clampf_(((float)(r->place) - 3.5f) * 2.6f - r->d, -1, 1) * 0.6f;
    in.tuck = false, in.spin = in.flip = in.grab = false;
  }
  /* ── forces ── */
  float w = sim_width(h, r->s);
  float ys0 = sim_surface(h, r->s - 0.25f, r->d), ys1 = sim_surface(h, r->s + 0.25f, r->d);
  float yd0 = sim_surface(h, r->s, r->d - 0.15f), yd1 = sim_surface(h, r->s, r->d + 0.15f);
  float gs = (ys1 - ys0) / 0.5f, gd = (yd1 - yd0) / 0.3f;
  float tuck_want = in.tuck && !r->air ? 1.0f : 0.0f;
  r->tuck_k += (tuck_want - r->tuck_k) * 0.15f;
  float steer = in.steer * (r->wobble_t > 0 ? 0.35f : 1.0f);
  float drag = sl->drag * (1 - 0.3f * r->tuck_k);
  /* the tailwind; the computer kids' level, and their easing off once far ahead of every person */
  drag *= 1 - 0.12f * sim_tailwind(R, i);
  if (!r->human) {
    drag *= R->cpu_level == CPU_GENTLE ? 1.12f : R->cpu_level == CPU_NORMAL ? 1.05f : 0.99f;
    float best_h = -1e9f;
    for (int j = 0; j < RACERS; j++)
      if (R->r[j].human) best_h = fmaxf(best_h, sim_progress(R, j));
    if (R->humans > 0 && !R->no_catchup) drag *= 1 + 0.3f * clampf_((r->s - best_h - 35) / 45, 0, 1);
  }
  /* drafting: tucked in close behind another sled */
  for (int j = 0; j < RACERS; j++) {
    if (j == i || R->r[j].finished || r->air) continue;
    float ds = R->r[j].s - r->s;
    if (ds > 1.5f && ds < 8 && absf(R->r[j].d - r->d) < 1.6f) { drag *= 0.9f; break; }
  }
  if (r->boost_t > 0) drag *= 0.75f;
  if (r->start_boost_t > 0) drag *= 0.6f;
  if (!r->air) {
    float along = -G * gs / sqrtf(1 + gs * gs);
    float a = along - drag * r->v * r->v - 0.02f * G;
    a -= sl->carve * 0.35f * steer * steer * clampf_((r->v - 6) / 8, 0, 1); /* carving scrubs speed */
    if (r->boost_t > 0) a += 2.5f;
    if (r->start_boost_t > 0) a += 6.0f;
    if (r->finished) a -= 2.5f + r->v * 0.15f;
    r->v += a * dt;
    /* lateral: the steering, the fall across the snow (the dish, the berm), the turn's push outward */
    float turn = sl->turn * (1 - 0.3f * r->tuck_k) * (0.55f + 0.45f * clampf_(r->v / 14.0f, 0, 1));
    r->vd += (steer * turn - r->vd) * 5.0f * dt;
    r->vd += -G * gd / sqrtf(1 + gd * gd) * 0.85f * dt;
    float k = sim_lerp_at(h, h->k, r->s);
    r->vd += k * r->v * r->v * 0.30f * dt;
    if (absf(r->d) > w) { /* up the berm: it turns you back and costs a little */
      float e = absf(r->d) - w;
      r->vd -= (r->d > 0 ? 1.0f : -1.0f) * e * 10.0f * dt;
      r->v *= 1 - 0.05f * dt * clampf_(e / 2, 0, 1);
      if (e > 0.5f && !(r->ev & EV_BERM) && r->bump_t <= 0) r->ev |= EV_BERM, r->bump_t = 0.6f;
    }
  } else {
    r->v -= drag * r->v * r->v * 0.5f * dt;
    r->vd *= 1 - 0.3f * dt;
    r->vd += steer * 1.2f * dt; /* a little air steering */
  }
  float vmin = r->finished ? 0 : 4.0f; /* a push off the pad, and a hill always pulls */
  if (r->v < vmin) r->v += (vmin - r->v) * 0.1f; /* a hill always pulls: nobody stops */
  if (r->v < 0) r->v = 0;
  if (r->v > 30) r->v = 30;
  /* ── move ── */
  float k = sim_lerp_at(h, h->k, r->s);
  float den = 1 + k * r->d;
  den = den < 0.6f ? 0.6f : den;
  r->s += r->v * dt / den;
  r->d += r->vd * dt;
  float wn = sim_width(h, r->s), lim = wn + BERM - 0.6f;
  if (r->d > lim) r->d = lim, r->vd = r->vd > 0 ? -r->vd * 0.3f : r->vd;
  if (r->d < -lim) r->d = -lim, r->vd = r->vd < 0 ? -r->vd * 0.3f : r->vd;
  if (r->s > (float)(h->n - 3) - PRE_S) r->s = (float)(h->n - 3) - PRE_S, r->v = 0;
  /* ── up and down: follow the snow, or fly ── */
  float ground = sim_surface(h, r->s, r->d);
  if (!r->air) {
    float vy_ground = (ground - r->y) / dt;
    if (vy_ground < r->vy - G * dt - 1.5f && r->v > 5) { /* the snow drops away faster than a fall: airborne */
      r->air = true;
      r->air_t = 0, r->air_peak = 0, r->tricks_air = 0;
      r->vy *= sl->air;
      r->y += r->vy * dt;
      r->vy -= G * dt;
      r->ev |= EV_LAUNCH;
      if (!r->human) {
        int lv = r->cpu_level;
        float roll = cw_rng_float(&R->rng);
        r->ai_trick_plan = lv == CPU_GENTLE ? (roll < 0.5f ? 1 : 0) : lv == CPU_NORMAL ? (roll < 0.3f ? 2 : 1) : (roll < 0.6f ? 3 : 2);
      }
    } else {
      r->y = ground;
      r->vy = vy_ground;
    }
  } else {
    r->air_t += dt;
    r->vy -= G * 0.92f * dt; /* a touch floaty */
    r->y += r->vy * dt;
    float above = r->y - ground;
    if (above > r->air_peak) r->air_peak = above;
    /* tricks: one at a time, a press while one runs is kept for after it */
    int want = in.spin ? TRICK_SPIN : in.flip ? TRICK_FLIP : in.grab ? TRICK_GRAB : TRICK_NONE;
    if (want && r->trick == TRICK_NONE && above > 0.5f) start_trick(r, want);
    if (r->trick) {
      float dur = r->trick == TRICK_SPIN ? sl->spin_t : r->trick == TRICK_FLIP ? sl->flip_t : GRAB_T;
      r->trick_t += dt / dur;
      if (r->trick_t >= 1) {
        r->tricks_air++;
        r->tricks++;
        r->trick_score += (r->trick == TRICK_FLIP ? 150 : 100) * r->tricks_air;
        r->last_trick = r->trick;
        r->trick = TRICK_NONE, r->trick_t = 0;
        r->ev |= EV_TRICK_DONE;
      }
    }
    if (r->y <= ground) { /* down */
      r->y = ground;
      r->air = false;
      r->vy = (sim_surface(h, r->s + r->v * dt, r->d) - ground) / dt; /* on with the snow, not bouncing off it */
      if (r->air_t > r->best_air) r->best_air = r->air_t;
      r->ev |= EV_LAND;
      if (r->trick && r->trick_t < 0.75f) { /* landed mid-trick: a wobble, never a crash */
        r->wobble_t = 0.8f;
        r->v *= 0.86f;
        r->wobbles++;
        r->ev |= EV_WOBBLE;
      } else if (r->trick) { /* nearly round: it counts */
        r->tricks_air++, r->tricks++, r->trick_score += 100 * r->tricks_air;
        r->last_trick = r->trick;
        r->ev |= EV_TRICK_DONE;
      }
      if (r->tricks_air > 0 && r->wobble_t <= 0) {
        r->boost_t = fminf(2.2f, r->boost_t + 0.5f * (float)r->tricks_air);
        r->v += 0.8f * (float)r->tricks_air;
      }
      r->trick = TRICK_NONE, r->trick_t = 0;
    }
  }
  /* the drawn turns of a trick (a spin and a flip go once round; a grab tucks the sled up) */
  r->spin = r->trick == TRICK_SPIN ? 6.2831853f * (r->trick_t * r->trick_t * (3 - 2 * r->trick_t)) : 0;
  r->flip = r->trick == TRICK_FLIP ? -6.2831853f * (r->trick_t * r->trick_t * (3 - 2 * r->trick_t)) : 0;
  float gw = r->trick == TRICK_GRAB ? (r->trick_t < 0.3f ? r->trick_t / 0.3f : r->trick_t > 0.75f ? (1 - r->trick_t) / 0.25f : 1) : 0;
  r->grab = gw;
  if (r->wobble_t > 0) r->spin = 0.5f * cw_sin(r->wobble_t * 18.0f) * r->wobble_t;
  /* the sled's heading and the rider's lean */
  float yaw_want = cw_atan2(r->vd, r->v > 1 ? r->v : 1);
  r->yaw += (yaw_want - r->yaw) * 0.2f;
  r->lean += (clampf_(steer * clampf_(r->v / 10, 0, 1), -1, 1) - r->lean) * 0.12f;
  /* timers */
  r->boost_t = fmaxf(0, r->boost_t - dt);
  r->start_boost_t = fmaxf(0, r->start_boost_t - dt);
  r->wobble_t = fmaxf(0, r->wobble_t - dt);
  r->bump_t = fmaxf(0, r->bump_t - dt);
  if (r->v > r->top_speed && !r->finished) r->top_speed = r->v;
  if (absf(in.steer) < 0.5f && !r->air) r->clean_t += dt;
  /* ── what it meets ── */
  if (!r->finished) {
    float place_k = (float)(sim_place_of(R, i) - 1) / (RACERS - 1);
    float above = r->y - ground;
    for (int p = 0; p < h->presents; p++) {
      if (r->got[p] || prev_s > h->present[p].s || r->s < h->present[p].s) continue;
      if (absf(r->d - h->present[p].d) < 1.35f && above < 1.6f) {
        r->got[p] = 1;
        r->presents++;
        r->boost_t = fmaxf(r->boost_t, 0.35f + 0.65f * place_k);
        r->ev |= EV_PRESENT;
      }
    }
    for (int g = 0; g < h->gates; g++) {
      if (r->gate_got[g] || prev_s > h->gate[g].s || r->s < h->gate[g].s) continue;
      float off = absf(r->d - h->gate[g].d);
      if (off < GATE_HALF - 0.3f) {
        r->gate_got[g] = 1;
        r->gates_hit++;
        r->boost_t = fmaxf(r->boost_t, 1.1f);
        r->ev |= EV_GATE;
      } else if (off < GATE_HALF + 0.45f && above < 2.5f) { /* a post: bounced off it */
        r->gate_got[g] = 1;
        r->vd = (r->d > h->gate[g].d ? 1.0f : -1.0f) * (off < GATE_HALF ? -3.0f : 3.0f);
        r->v *= 0.94f;
        r->ev |= EV_BUMP;
      }
    }
    for (int k2 = 0; k2 < h->snowmen; k2++) {
      if (R->snowman_down[k2] || prev_s > h->snowman[k2].s || r->s < h->snowman[k2].s) continue;
      if (absf(r->d - h->snowman[k2].d) < 1.0f && above < 1.4f) {
        R->snowman_down[k2] = true;
        r->snowmen_hit++;
        r->v *= 0.82f;
        r->ev |= EV_SNOWMAN;
      }
    }
    if (r->s >= h->len) { /* over the line */
      float over = (r->s - h->len) / fmaxf(r->v, 1);
      r->finished = true;
      r->finish_time = R->time - over;
      r->place = ++R->finished;
      r->ev |= EV_FINISH;
    }
  }
}

void sim_race_tick(sim_race *R, const sim_input *in) {
  for (int i = 0; i < RACERS; i++) R->r[i].ev = 0;
  if (R->state == RACE_LINEUP) return;
  R->ticks++;
  if (R->state == RACE_COUNT && R->ticks >= COUNT_TICKS) {
    R->state = RACE_GO;
    for (int i = 0; i < RACERS; i++) R->r[i].ev |= EV_GO;
  }
  if (R->state == RACE_GO || R->state == RACE_DONE) R->time += TICK;
  int go_tick = R->ticks - COUNT_TICKS; /* 0 on the green light */
  for (int i = 0; i < RACERS; i++) {
    sim_racer *r = &R->r[i];
    sim_input x;
    if (r->human) {
      x = in[i];
      r->idle_t = fabsf(x.steer) < 0.12f ? r->idle_t + TICK : 0;
      if (R->help[i] && !R->no_help && r->idle_t > 0.25f && !r->finished) { /* steering help: the stick let go */
        sim_input a;
        sim_cpu_input(R, i, &a, CPU_GENTLE);
        x.steer = a.steer * 0.85f; /* it steers; the tuck and the tricks stay the person's */
      }
    } else {
      sim_cpu_input(R, i, &x, R->cpu_level);
      if (!r->finished) { /* the gentle ones drift; every computer kid reacts a moment late at the light */
        if (cw_rng_int(&R->rng, 0, 59) == 0) r->ai_noise = cw_rng_range(&R->rng, -1, 1);
      }
      int react = R->cpu_level == CPU_GENTLE ? 14 : R->cpu_level == CPU_NORMAL ? 8 : 3;
      x.tuck = x.tuck || (go_tick >= react && go_tick < react + 2);
    }
    /* the push start: the tuck pressed as the light goes green (from a fifth of a second early to a third late) */
    if (go_tick >= -12 && go_tick <= 20 && x.tuck && !r->good_start && r->start_boost_t <= 0 && go_tick >= 0) {
      bool early_hold = r->human && r->tuck_k > 0.95f && go_tick > 2; /* held through the countdown does not count */
      if (!early_hold) {
        r->good_start = true;
        r->start_boost_t = 1.2f;
        r->ev |= EV_GOOD_START;
      }
    }
    if (R->state == RACE_COUNT) r->tuck_k += ((x.tuck ? 1.0f : 0.0f) - r->tuck_k) * 0.15f;
    racer_tick(R, i, x);
  }
  /* sled against sled: pushed apart across the lane */
  for (int i = 0; i < RACERS; i++)
    for (int j = i + 1; j < RACERS; j++) {
      sim_racer *a = &R->r[i], *b = &R->r[j];
      if (a->air || b->air || a->finished != b->finished) continue;
      float ds = a->s - b->s, dd = a->d - b->d;
      if (absf(ds) < 1.7f && absf(dd) < 1.3f) {
        float push = (1.3f - absf(dd)) * 0.5f * (dd >= 0 ? 1.0f : -1.0f);
        a->d += push, b->d -= push;
        a->vd += push * 4, b->vd -= push * 4;
        if (ds > 0) b->v *= 0.985f; else a->v *= 0.985f;
        if (a->bump_t <= 0 && b->bump_t <= 0) a->ev |= EV_BUMP, b->ev |= EV_BUMP, a->bump_t = b->bump_t = 0.5f;
      }
    }
  /* places, and the race is done when every person is over the line (or everyone is) */
  int hum_left = 0, all_left = 0;
  for (int i = 0; i < RACERS; i++) {
    sim_racer *r = &R->r[i];
    if (!r->finished) {
      r->place = sim_place_of(R, i);
      all_left++;
      if (r->human) hum_left++;
    }
  }
  if (R->state == RACE_GO && ((R->humans > 0 && hum_left == 0) || all_left == 0)) R->state = RACE_DONE;
  for (int i = 0; i < RACERS; i++) {
    R->hash = fold(R->hash, R->r[i].s);
    R->hash = fold(R->hash, R->r[i].d);
    R->hash = fold(R->hash, R->r[i].y);
    R->hash = fold(R->hash, R->r[i].v);
  }
}
