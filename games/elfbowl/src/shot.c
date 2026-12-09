/* bowling's throw, ported from the original Lua game's love.update aim stage, throw() and its hook. */
#include "shot.h"

#include <math.h>
#include <string.h>

#include "bowl.h"

#define MAX_AIM (BW_MAX_AIM_DEG * 3.14159265f / 180.0f)

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void bw_shot_reset(bw_shot *s) {
  /* the marker keeps its place and direction between balls (it is a meter, not a setting): only the choices reset */
  float pos = s->spin_pos, dir = s->spin_dir;
  memset(s, 0, sizeof *s);
  s->spin_pos = pos, s->spin_dir = dir == 0 ? 1 : dir;
}

float bw_spin_value(float p) {
  float a = fabsf(p);
  if (a < BW_SPIN_DEAD) return 0;
  return (a - BW_SPIN_DEAD) / (1 - BW_SPIN_DEAD) * (p < 0 ? -1.0f : 1.0f);
}

void bw_shot_tick_meter(bw_shot *s, float dt) {
  if (!s->power_set || s->spin_set) return;
  s->spin_pos += s->spin_dir * (dt / BW_SPIN_SWEEP) * 2;
  if (s->spin_pos >= 1) s->spin_pos = 1, s->spin_dir = -1;
  else if (s->spin_pos <= -1) s->spin_pos = -1, s->spin_dir = 1;
}

void bw_shot_pad(bw_shot *s, float steer, bool down, bool up, float dt) {
  if (s->power_set) return;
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
  /* down draws the ball back, up eases it off: a second from empty to full */
  if (down) s->pull = fminf(BW_MAX_PULL, s->pull + dt * BW_MAX_PULL);
  if (up) s->pull = fmaxf(0, s->pull - dt * BW_MAX_PULL);
}

bool bw_shot_pad_lock(bw_shot *s) {
  if (s->power_set) return false;
  s->power_set = true;
  s->power = s->pull > 0 ? s->pull / BW_MAX_PULL : 0.5f;
  s->pull = s->power * BW_MAX_PULL;
  s->dragging = false;
  return true;
}

void bw_shot_drag(bw_shot *s, float dx, float dy, float zx, float zy, float ax, float ay) {
  if (s->power_set) return;
  float det = zx * ay - zy * ax;
  float along_z = 0, along_x = 0;
  if (fabsf(det) > 1e-6f) {
    along_z = (dx * ay - dy * ax) / det;   /* + toward the pins */
    along_x = (-dx * zy + dy * zx) / det;  /* + across the lane */
  }
  float back = -along_z;
  if (back > 6) {
    s->pull = fminf(BW_MAX_PULL, back);
    /* the ball leaves opposite the pull: back-and-left rolls forward-and-right */
    s->aim = clampf(atan2f(-along_x, back) * BW_AIM_DRAG_GAIN, -MAX_AIM, MAX_AIM);
  } else {
    s->pull = 0;
  }
}

bool bw_shot_release(bw_shot *s) {
  s->dragging = false;
  if (s->power_set || s->pull <= 0) return false;
  s->power_set = true;
  s->power = s->pull / BW_MAX_PULL;
  return true;
}

void bw_shot_stop_meter(bw_shot *s) {
  if (!s->power_set || s->spin_set) return;
  s->spin_set = true;
  s->spin = bw_spin_value(s->spin_pos) * BW_CURVE_MAX;
}

float bw_max_speed = BW_MAX_SPEED;

bool bw_shot_launch(const bw_shot *s, float *vx, float *vz) {
  float frac = s->power_set ? s->power : s->pull / BW_MAX_PULL;
  float sp = frac * bw_max_speed;
  if (sp < BW_MIN_SPEED) return false;
  *vx = sinf(s->aim) * sp;
  *vz = cosf(s->aim) * sp;
  return true;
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
