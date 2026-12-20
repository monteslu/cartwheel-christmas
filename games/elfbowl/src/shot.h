/* bowling's throw: what the player sets (the line, the power) and steers (the spin), and the hook. Pure, so the tests
 * can drive it without a window.
 *
 *   1. THE LINE turns smoothly on the stick or the d-pad (bw_shot_pad).
 *   2. THE POWER METER: hold the throw button and it fills, from its floor to full and back down again, over and over;
 *      let go and the ball goes with the power it shows (bw_shot_charge_*). A tap throws the floor's ball.
 *   3. THE NUDGE: while the ball rolls, left and right wind its side spin that way, within a budget (bw_shot_nudge); the
 *      spin bends its path (bw_nudge_acc).
 * On a touch screen the pull is the original's gesture instead: drag back from wherever the finger lands, the drag
 * resolved onto the lane's own axes as they appear on screen (they are not perpendicular there), the ball leaving
 * opposite it, its length the power; letting go throws. */
#ifndef ELFBOWL_SHOT_H
#define ELFBOWL_SHOT_H

#include <stdbool.h>

typedef struct bw_shot {
  float aim;          /* radians off straight down the lane; + toward +x */
  float aim_vel;      /* how fast the line is turning (the pad), rad/s */
  /* the power meter */
  bool charging;      /* the throw button is held: the meter runs */
  float charge_t;     /* seconds it has been held */
  float floor;        /* the meter's floor (BW_POWER_FLOOR, or _HELPER) */
  float fill;         /* what the meter shows now, 0..1 */
  bool power_set;     /* let go: the power is in */
  float power;        /* 0..1 */
  bool sweet;         /* let go inside the sweet band */
  /* the release's curve (the original's hook): 0 in play, the simulation check's hooked balls set it */
  bool spin_set;
  float spin;
  /* the nudge, while the ball rolls */
  float curve;        /* the side spin wound on now, -1..1; + bends toward the bowler's right (-x) */
  float nudge_used;   /* how much of BW_NUDGE_BUDGET it has taken */
  /* the finger's pull */
  float pull;         /* 0..BW_MAX_PULL */
  bool dragging;
} bw_shot;

void bw_shot_reset(bw_shot *s);

/* The pad's line, for one tick: steer -1..1 (the stick's push, or the d-pad's full one; + toward +x) turns it,
 * smoothly. Not once the meter runs. */
void bw_shot_pad(bw_shot *s, float steer, float dt);

/* what the power meter shows t seconds after the button went down, from its floor */
float bw_power_fill(float t, float floor);
/* the throw button went down: the meter starts at its floor */
void bw_shot_charge_begin(bw_shot *s, float floor);
/* the button is still held */
void bw_shot_charge_tick(bw_shot *s, float dt);
/* the button came up: the power is what the meter shows. True when it did (the meter was running). */
bool bw_shot_charge_release(bw_shot *s);
/* the sweet band */
bool bw_power_sweet(float power);

/* The touch pull. A drag is a screen vector (dx, dy in 1920x1080 pixels from where the finger landed); zx, zy is the
 * unit screen direction of down-the-lane (+z) at the ball, ax, ay that of across-the-lane (+x). Solves the 2x2 basis
 * (the axes are skewed on screen), so a straight-back drag aims straight. The meter shows the pull's power from floor. */
void bw_shot_drag(bw_shot *s, float span, float dx, float dy, float zx, float zy, float ax, float ay, float floor);
/* the finger came up: locks the power when it pulled back at all (a release with no pull is not a shot) */
bool bw_shot_release(bw_shot *s);

/* full power's speed, px/s: BW_MAX_SPEED (the ball-speed check's control sets the original's 1500: ELFBOWL_BALL_SPEED) */
extern float bw_max_speed;
/* the launch velocity (px/s, along x and z); false when too slow to leave the hand */
bool bw_shot_launch(const bw_shot *s, float *vx, float *vz);

/* THE NUDGE for one tick while the ball rolls: dir -1..1 (+ winds spin toward the bowler's right, -x). The curve moves
 * at BW_NUDGE_RATE a second times the push, stays within -1..1 and stops when the ball's BW_NUDGE_BUDGET is spent.
 * Returns how much it moved. */
float bw_shot_nudge(bw_shot *s, float dir, float dt);
/* the sideways push (px/s^2 along +x) the spin `curve` gives a ball rolling down the lane at vz px/s */
float bw_nudge_acc(float curve, float vz);
/* where a ball at x, z (px), moving vx, vz, with `curve` wound on, crosses the line z_end: the nudge's bend, nothing
 * else (the HUD's hint and the computer bowlers' eye) */
float bw_nudge_predict(float x, float z, float vx, float vz, float curve, float z_end);

/* THE HOOK, the original's, for one step while the ball rolls: f is how far down the run the ball is (0 at the foul
 * line, 1 at the head pin), throw_spin the curve it was thrown with (-1..1). Returns false outside the bite. Inside it,
 * *spin is the side roll to hold the ball at (rad/s about +z, the line of the lane: the original sets the ball's whole
 * angular velocity to it every step, which also takes away its forward roll, so the ball skids) and *acc the sideways
 * push in px/s^2 along +x. The roll's grip and the push pull against each other; what wins depends on the speed. At
 * full power the push wins and the port keeps that hook exactly; a slower ball that cannot afford the skid rolls instead
 * (bw_hook_afford, bowl.h). */
bool bw_hook(float throw_spin, float f, float *spin, float *acc);
/* how much of the skid to the head pin a ball at z (px), moving at vz (px/s) down the lane, can afford: the share of
 * the distance left that it could skid against the lane's friction (>= 1: all of it). bowl.h says what the hook does
 * with it. */
float bw_hook_afford(float vz, float z);
/* the control the hook check must fail: the hook as a sideways push alone, at 0.20 of the weight, no roll */
float bw_hook_force_only(float throw_spin, float f);

#endif
