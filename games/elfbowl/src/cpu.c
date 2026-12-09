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
static int lvl(int level) { return level < 0 ? 0 : level > 2 ? 2 : level; }

void cpu_plan_ball(cpu_plan *p, int level, const bw_sim *s, float stance_now, bool helper) {
  (void)stance_now;
  int l = lvl(level);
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
  if (full) tx = l == 0 ? 0 : 22, tz = BW_PIN_ROW_Z; /* the pocket: between the head elf and the one behind on the right */
  else tx /= (float)standing, tz /= (float)standing;
  p->tx = tx, p->level = l;
  static const float ERR[3] = { 80, 40, 15 };
  float aim_x = tx + err() * ERR[l];
  /* a Normal or Hard bowler sometimes steps across for a corner spare */
  p->stance = 0;
  if (!full && l >= 1 && fabsf(aim_x) > 90) p->stance = aim_x > 0 ? -60 : 60;
  float bz = BW_FOUL_Z + BW_BALL_R;
  p->aim = atan2f(aim_x - p->stance, tz - bz);
  /* the power it means to let go at, and how close to it its hand is */
  static const float POW[3][2] = { { 0.66f, 0.14f }, { 0.78f, 0.10f }, { 0.82f, 0.08f } };
  static const float SLOP[3] = { 0.10f, 0.05f, 0.02f };
  float floor = helper ? BW_POWER_FLOOR_HELPER : BW_POWER_FLOOR;
  p->power = POW[l][0] + POW[l][1] * rnd() + err() * SLOP[l];
  p->power = fminf(0.99f, fmaxf(floor + 0.02f, p->power));
  p->t = 0, p->step = 0, p->wait = 0.1f + 0.15f * rnd();
}

bool cpu_tick(cpu_plan *p, bw_shot *shot, float *stance, float dt) {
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
  case 2: /* a breath, then press */
    if (p->t < 0.15f) return false;
    p->step = 3;
    return true;
  case 3: /* hold while the meter climbs; let go once it shows the power (on its first way up) */
    if (shot->charging && shot->charge_t < BW_POWER_RISE && shot->fill < p->power) return true;
    p->step = 4;
    return false;
  default: return false;
  }
}

float cpu_steer(const cpu_plan *p, float t, float x, float z, float vx, float vz, float curve) {
  /* Easy never steers; Normal reacts after half a second and takes out half its miss, Hard after a quarter and most */
  static const float REACT[3] = { 99, 0.5f, 0.25f }, TAKE[3] = { 0, 0.5f, 0.85f };
  int l = lvl(p->level);
  if (t < REACT[l] || vz < 100) return 0;
  float end = BW_PIN_ROW_Z - BW_PIN_SPACING;
  if (z > end - 200) return 0;
  /* where the ball goes with the spin it has, and what spin would take it TAKE of the way to the target */
  float miss = bw_nudge_predict(x, z, vx, vz, curve, end) - p->tx;
  float d = end - z;
  float want = curve + TAKE[l] * miss / (0.5f * BW_NUDGE_K * d * d);
  float push = (want - curve) * 3;
  if (fabsf(push) < 0.15f) return 0;
  return push > 1 ? 1 : push < -1 ? -1 : push;
}
