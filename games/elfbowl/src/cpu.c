/* elfbowl's computer bowlers (cpu.h) */
#include "cpu.h"

#include <math.h>

#include "bowl.h"

static unsigned R = 0x5eed1u;
void cpu_seed(unsigned seed) { R = seed ? seed : 1; }
static float rnd(void) {
  R = R * 1664525u + 1013904223u;
  return (float)(R >> 8) / 16777216.0f;
}
/* a bell-ish error: the sum of three */
static float err(void) { return (rnd() + rnd() + rnd() - 1.5f) / 1.5f; }

void cpu_plan_ball(cpu_plan *p, int level, const bw_sim *s, float stance_now) {
  (void)stance_now;
  float tx = 0, tz = 0;
  int standing = 0;
  for (int i = 0; i < 10; i++) {
    const bw_pin *pin = &s->pins[i];
    if (pin->parked || pin->down) continue;
    float x, z;
    bw_pin_spot(i, &x, &z);
    tx += x, tz += z, standing++;
  }
  bool full = standing == 10 || standing == 0;
  if (full) tx = level == 0 ? 0 : 22, tz = BW_PIN_ROW_Z; /* the pocket: between the head elf and the one behind on the right */
  else tx /= (float)standing, tz /= (float)standing;
  static const float ERR[3] = { 80, 40, 15 };
  tx += err() * ERR[level < 0 ? 0 : level > 2 ? 2 : level];
  /* a Normal or Hard bowler sometimes steps across for a corner spare */
  p->stance = 0;
  if (!full && level >= 1 && fabsf(tx) > 90) p->stance = tx > 0 ? -60 : 60;
  float bz = BW_FOUL_Z + BW_BALL_R;
  p->aim = atan2f(tx - p->stance, tz - bz);
  static const float POW[3][2] = { { 0.62f, 0.15f }, { 0.8f, 0.12f }, { 0.88f, 0.12f } };
  int l = level < 0 ? 0 : level > 2 ? 2 : level;
  p->power = POW[l][0] + POW[l][1] * rnd();
  p->t = 0, p->step = 0, p->wait = 0.1f + 0.15f * rnd();
}

bool cpu_tick(cpu_plan *p, bw_shot *shot, float *stance, float dt, bool helper) {
  p->t += dt;
  switch (p->step) {
  case 0: /* a moment to look, then step across to the stance */
    if (p->t < p->wait) return false;
    if (fabsf(*stance - p->stance) > 2) {
      *stance += (p->stance > *stance ? 1 : -1) * fminf(fabsf(p->stance - *stance), 420 * dt);
      return false;
    }
    p->step = 1;
    return false;
  case 1: { /* swing the line round to the aim at twice the pad's rate (a computer bowler knows its line) */
    float rate = 2 * BW_MAX_AIM_DEG * 3.14159265f / 180.0f;
    float d = p->aim - shot->aim;
    if (fabsf(d) > rate * dt) {
      shot->aim += (d > 0 ? 1 : -1) * rate * dt;
      return false;
    }
    shot->aim = p->aim, p->step = 2, p->t = 0;
    return false;
  }
  case 2: /* draw the ball back, as down on a pad does, at twice its rate */
    if (shot->pull < p->power * BW_MAX_PULL) {
      shot->pull = fminf(p->power * BW_MAX_PULL, shot->pull + 2 * dt * BW_MAX_PULL);
      return false;
    }
    p->step = 3, p->t = 0;
    return false;
  case 3: /* lock it in */
    if (p->t < 0.12f) return false;
    bw_shot_pad_lock(shot);
    p->step = 4, p->t = 0;
    if (helper) return p->step = 5, true; /* the easy throw: straight, no meter */
    return false;
  case 4: /* the curve meter: stop it in its straight middle */
    if (p->t > 0.1f && fabsf(shot->spin_pos) < BW_SPIN_DEAD - 0.03f) {
      p->step = 5;
      return true;
    }
    return false;
  default: return false;
  }
}
