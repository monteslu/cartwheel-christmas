/* bowling's throw (shot.h): the line ported from the original Lua game's love.update aim stage, its throw() and its
 * hook; the power meter and the nudge are this game's. */
#include "shot.h"

#include <math.h>
#include <string.h>

#include "bowl.h"

#define MAX_AIM (BW_MAX_AIM_DEG * 3.14159265f / 180.0f)

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void bw_shot_reset(bw_shot *s) { memset(s, 0, sizeof *s); }

void bw_shot_pad(bw_shot *s, float steer, float dt) {
  if (s->power_set || s->charging) return;
  /* THE LINE turns smoothly: the stick (or the d-pad, as a full push) sets how fast it turns, from a crawl for a
   * fine adjustment to the whole range in BW_AIM_SWEEP s, and the turning eases in and out over BW_AIM_EASE s, so it never
   * steps or snaps. It stops at the ends of the range. */
  float want = clampf(steer, -1, 1);
  want = want * fabsf(want) * (2 * MAX_AIM / BW_AIM_SWEEP); /* a light push turns slowly */
  /* and it slows to a stop at the ends of the range instead of hitting them */
  float room = want > 0 ? MAX_AIM - s->aim : want < 0 ? s->aim + MAX_AIM : 1;
  float soft = clampf(room / (BW_AIM_EASE * 2 * MAX_AIM / BW_AIM_SWEEP * 2.0f), 0, 1);
  want *= soft * soft * (3 - 2 * soft);
  s->aim_vel += (want - s->aim_vel) * (1 - expf(-dt / BW_AIM_EASE));
  s->aim += s->aim_vel * dt;
  if (s->aim > MAX_AIM) s->aim = MAX_AIM, s->aim_vel = fminf(0, s->aim_vel);
  if (s->aim < -MAX_AIM) s->aim = -MAX_AIM, s->aim_vel = fmaxf(0, s->aim_vel);
}

float bw_power_fill(float t, float floor) {
  /* up from the floor to full in BW_POWER_RISE s, back down as fast, and again */
  float ph = fmodf(fmaxf(0, t) / BW_POWER_RISE, 2.0f);
  float u = ph < 1 ? ph : 2 - ph;
  return floor + (1 - floor) * u;
}

void bw_shot_charge_begin(bw_shot *s, float floor) {
  if (s->power_set || s->charging) return;
  s->charging = true, s->charge_t = 0, s->floor = floor, s->fill = floor;
  s->aim_vel = 0;
}

void bw_shot_charge_tick(bw_shot *s, float dt) {
  if (!s->charging) return;
  s->charge_t += dt;
  s->fill = bw_power_fill(s->charge_t, s->floor);
}

bool bw_power_sweet(float power) { return power >= BW_POWER_SWEET_LO && power <= BW_POWER_SWEET_HI; }

bool bw_shot_charge_release(bw_shot *s) {
  if (!s->charging || s->power_set) return false;
  s->charging = false, s->power_set = true;
#ifdef ELFBOWL_SHOT_BROKEN
  s->power = 0.7f; /* the throw check's control: the release ignores the meter */
#else
  s->power = s->fill;
#endif
  s->sweet = bw_power_sweet(s->power);
  return true;
}

void bw_shot_drag(bw_shot *s, float span, float dx, float dy, float zx, float zy, float ax, float ay, float floor) {
  if (s->power_set) return;
  s->dragging = true;
  float det = zx * ay - zy * ax;
  float along_z = 0, along_x = 0;
  if (fabsf(det) > 1e-6f) {
    along_z = (dx * ay - dy * ax) / det;   /* + toward the pins */
    along_x = (-dx * zy + dy * zx) / det;  /* + across the lane */
  }
  float back = -along_z;
  if (back > 6) {
    s->pull = fminf(BW_MAX_PULL, back * BW_MAX_PULL / span);
    /* the ball leaves opposite the pull: back-and-left rolls forward-and-right */
    s->aim = clampf(atan2f(-along_x, back) * BW_AIM_DRAG_GAIN, -MAX_AIM, MAX_AIM);
  } else {
    s->pull = 0;
  }
  s->floor = floor;
  s->fill = s->pull > 0 ? floor + (1 - floor) * s->pull / BW_MAX_PULL : 0;
}

bool bw_shot_release(bw_shot *s) {
  s->dragging = false;
  if (s->power_set || s->pull <= 0) return false;
  s->power_set = true;
  s->power = s->fill;
  s->sweet = bw_power_sweet(s->power);
  return true;
}

float bw_max_speed = BW_MAX_SPEED;

bool bw_shot_launch(const bw_shot *s, float *vx, float *vz) {
  float sp = (s->power_set ? s->power : s->fill) * bw_max_speed;
  if (sp < BW_MIN_SPEED) return false;
  *vx = sinf(s->aim) * sp;
  *vz = cosf(s->aim) * sp;
  return true;
}

float bw_shot_nudge(bw_shot *s, float dir, float dt) {
  dir = clampf(dir, -1, 1);
  float left = BW_NUDGE_BUDGET - s->nudge_used;
  if (dir == 0 || left <= 0) return 0;
  float want = dir * BW_NUDGE_RATE * dt;
  float to = clampf(s->curve + want, -1, 1);
  float d = to - s->curve;
  if (fabsf(d) > left) d = d > 0 ? left : -left;
  s->curve += d;
  s->nudge_used += fabsf(d);
  return d;
}

float bw_nudge_acc(float curve, float vz) {
  /* + curve bends toward the bowler's right, which is -x */
  return -curve * BW_NUDGE_K * vz * vz;
}

float bw_nudge_predict(float x, float z, float vx, float vz, float curve, float z_end) {
  if (vz < 1) return x;
  float d = fmaxf(0, z_end - z);
  /* x'' over z is -curve * K; the ball keeps its slope dx/dz = vx / vz */
  return x + vx / vz * d - 0.5f * curve * BW_NUDGE_K * d * d;
}
bool bw_hook(float throw_spin, float f, float *spin, float *acc) {
  if (throw_spin == 0 || f <= BW_HOOK_START || f >= 1.15f) return false;
  /* 0 at the start of the bite, 1 by the pins */
  float bite = fminf(1, (f - BW_HOOK_START) / (1 - BW_HOOK_START));
  /* the side roll, a third of it spent by the pins */
  float left = throw_spin * (1 - bite * BW_HOOK_TAPER);
  *spin = -left * BW_MAX_SPIN;
  /* a right curve (+) pushes toward the bowler's right, which is -x */
  *acc = -left * BW_HOOK_FORCE * BW_GRAVITY * BW_PPM * bite;
  return true;
}

float bw_hook_afford(float vz, float z) {
  float d = BW_PIN_ROW_Z - z;
  if (d <= 0) return 1;
  float braking = sqrtf(BW_BALL_FRICTION * BW_LANE_FRICTION) * BW_GRAVITY * BW_PPM; /* px/s^2 */
  return vz * vz / (2 * braking * d);
}

float bw_hook_force_only(float throw_spin, float f) {
  if (throw_spin == 0 || f <= BW_HOOK_START || f >= 1.15f) return 0;
  float bite = fminf(1, (f - BW_HOOK_START) / (1 - BW_HOOK_START));
  return -throw_spin * (1 - bite * BW_HOOK_TAPER) * 0.20f * BW_GRAVITY * BW_PPM * bite;
}
