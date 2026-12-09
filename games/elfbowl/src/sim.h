/* bowling's simulation: the alley in Box3D, the ball and the ten pins, the hook, the count, and the pinsetter's cycle.
 * No drawing here (view.c reads the bodies), so the pin-action check (tools/simcheck.c) runs it without a window.
 *
 * Units: the physics world is in simulated metres, the original's px divided by BW_PPM (bowl.h). The functions here
 * take and give px, as the original's code did, so its numbers read the same. */
#ifndef ELFBOWL_SIM_H
#define ELFBOWL_SIM_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/physics3d.h"
#include "rules.h"

/* the pinsetter's cycle after a ball, in seconds: the sweep drops, the table lifts what stands, the rake carries the
 * deadwood back into the pit, the table sets the pins down again (or a fresh rack), the sweep rises */
#define BW_CYCLE_PACE 1.6f /* the cycle below is timed at 2.4 s; it runs this much faster, so a ball follows the last sooner */
#define BW_CYCLE_S (2.4f / BW_CYCLE_PACE)

/* bw_sim.hook_control: the hook checks' controls. PUSH_ONLY (ELFBOWL_HOOK=force020) is the hook the port first shipped
 * with, a sideways push alone at 0.20 of the weight; ORIGINAL_LOW (ELFBOWL_HOOK_ORIGINAL_LOW=1) is the original's hook
 * at every power, whose slower curves run into the far gutter. */
enum { BW_HOOK_PLAY = 0, BW_HOOK_PUSH_ONLY = 1, BW_HOOK_ORIGINAL_LOW = 2 };

typedef struct bw_pin {
  cw_body3d body;
  float x, z;            /* its spot, px */
  bool down;             /* counted down (sticky until the rack is reset) */
  bool parked;           /* out of play: swept away and hidden */
  bool lifted;           /* held by the table during a cycle */
  float lift_x, lift_z;  /* where the table holds it */
  uint16_t touching;     /* what it touched last step (bits 0..9 elves, BW_TOUCH_BALL, BW_TOUCH_WALL): a pop is on a new touch */
  float pop_cool;        /* seconds before it can pop again */
} bw_pin;

/* THE POP (sim.c): a hard new touch (the ball, another elf flying in, a kickback) tosses an elf up and tumbles it end over
 * end, on top of the bump itself: a cartoon pin, livelier than maple. One entry per pop this step, for the view (a
 * sparkle, a whee) and the pad (a big scatter rumbles). */
enum { BW_TOUCH_BALL = 10, BW_TOUCH_WALL = 11 };
enum { BW_POP_BALL = 0, BW_POP_ELF = 1, BW_POP_WALL = 2 };
#define BW_POP_EVENTS 16
typedef struct bw_pop { float x, y, z, power; int pin, what; } bw_pop;

typedef struct bw_sim {
  cw_world3d world;
  cw_body3d ball;
  cw_body3d rake;
  cw_body3d bumpers;       /* the two rails over the gutters (kinematic) */
  bool bumpers_up;
  float prev_vx;
  bw_pin pins[10];
  /* the shot in flight */
  float throw_spin;
  float hook_scale;      /* the hook's push for this ball's speed (bowl.h BW_HOOK_REF_SPEED) */
  bool old_pins;         /* the scatter check's control (bw_sim_build), never in play */
  int hook_control;      /* the hook checks' controls, never in play: BW_HOOK_PUSH_ONLY, BW_HOOK_ORIGINAL_LOW */
  bool hook_rolling;     /* the ball could not afford the skid any more and rolls (bowl.h) */
  float nudge;           /* the side spin the bowler has wound on (shot.h's curve), -1..1: bw_sim_set_nudge */
  bool crossed;          /* the ball has reached the rack's front this ball (x_at_pins is where) */
  float x_at_pins;       /* px across, where the ball reached the head pin's row less a pin spacing */
  bool rolling;
  float settle_t;
  bool hit_rack, in_gutter;
  int prev_standing;
  /* events of the last step, for sound and effects */
  bool ev_hit_rack, ev_gutter, ev_bumper;
  float ev_hit_speed;     /* px/s */
  int ev_pins_fell;       /* pins that went down this step */
  int ev_npop;            /* pops this step (BW_POP_EVENTS at most) */
  bw_pop ev_pop[BW_POP_EVENTS];
  int pops;               /* pops this ball */
  t3_vec3 pre_v[11];      /* the elves' and the ball's velocities before the step (the pop: how fast a touch closed) */
  /* the pinsetter's cycle */
  bool cycling;
  float cycle_t;
  bw_rack cycle_kind;
  float sweep_y;          /* the sweep bar's height above the deck, px (drawn) */
  float table_y;          /* the setting table's height above the deck, px (drawn) */
  float rake_z;           /* the rake's z, px (drawn) */
  uint32_t steps;
} bw_sim;

/* old_pins: the scatter check's control, the pin action the game first shipped (bowl.h's BW_OLD_*, no pop) */
void bw_sim_build(bw_sim *s, bool old_pins);
void bw_sim_destroy(bw_sim *s);

/* a new ball at the foul line, still */
void bw_sim_place_ball(bw_sim *s);
/* the same, x px across the approach (the bowler's stance: + toward +x) */
void bw_sim_place_ball_at(bw_sim *s, float x);
/* raises (or parks) the bumpers: rails over both gutters that keep the ball on the lane */
void bw_sim_set_bumpers(bw_sim *s, bool up);
/* throws it: velocity in px/s, and the curve it was thrown with (-1..1) for the hook */
void bw_sim_throw(bw_sim *s, float vx, float vz, float throw_spin);

/* the spin the bowler steers while the ball rolls (shot.h bw_shot_nudge): bends the ball until it reaches the rack */
void bw_sim_set_nudge(bw_sim *s, float curve);

/* One fixed step (1/60 s): the hook, the world, the events, the settle clock. Returns true when the ball has come to
 * rest with the pins still (the original's endOfBall moment). */
bool bw_sim_step(bw_sim *s, float dt);

/* how many pins are down now (marks them; a moved pin counts) */
int bw_sim_count_down(bw_sim *s);
/* pins standing up right now (the instant reading the sounds use) */
int bw_sim_standing(const bw_sim *s);

/* starts the pinsetter's cycle for what the rules said: clear the deadwood, or a new rack. The game goes on at once
 * (the next ball can be aimed); a throw during the cycle finishes it first (bw_sim_finish_cycle). */
void bw_sim_begin_cycle(bw_sim *s, bw_rack kind);
void bw_sim_finish_cycle(bw_sim *s);
/* everything set up for a new game at once (no cycle) */
void bw_sim_reset_rack(bw_sim *s);

/* the ball, px */
void bw_sim_ball_pos(const bw_sim *s, float *x, float *y, float *z);
float bw_sim_ball_speed(const bw_sim *s);
/* a body's transform in render units (simulated metres) */
cw_xform3 bw_sim_pin_xform(const bw_sim *s, int i);

#endif
