/* sledrace simulation: the hills (a course built from a table) and the race on them. Pure game state, no drawing:
 * the game (main.c) and the headless rules test (tools/sim_test.c) run the same code. Deterministic: only the fixed
 * tick, the inputs and cw_rng; trig through the engine's deterministic cw_sin / cw_atan2.
 *
 * Track space: s metres along the course's centreline from the start line (negative on the start pad), d metres to
 * the right of it (looking downhill). The course is a groomed lane |d| <= w between soft berms that rise to stop a sled
 * from leaving it; the land beyond is a heightfield made from the same function (sim_ground_height). */
#ifndef SLEDRACE_SIM_H
#define SLEDRACE_SIM_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/core.h"
#include "cartwheel/math.h"

#define RACERS 6
#define HILLS 3
#define TRACK_MAX 2400      /* samples, 1 m apart */
#define PRE_S 14.0f          /* the start pad runs this far above the start line */
#define RUNOUT 70.0f         /* the flat past the finish line */
#define RAMP_MAX 6
#define PRESENT_MAX 96
#define GATE_MAX 16
#define SNOWMAN_MAX 24
#define BERM 3.0f            /* the berm's width past the lane's edge: low enough that what stands on its crest reads from a sled */
#define TICK (1.0f / 60.0f)

enum { SLED_TOBOGGAN, SLED_RUNNER, SLED_SAUCER, SLED_TUBE, SLEDS };
enum { TRICK_NONE, TRICK_SPIN, TRICK_FLIP, TRICK_GRAB };
enum { CPU_GENTLE, CPU_NORMAL, CPU_SPEEDY };

typedef struct {
  float s, len, h;   /* the lip at s; the kicker rises over len metres to h */
  float d0, d1;      /* across the lane */
} sim_ramp;
typedef struct { float s, d; } sim_spot;

/* one hill: the course and what stands on it, built by sim_build_hill */
typedef struct {
  int id, n;                 /* n samples, sample i at s = i - PRE_S */
  float len;                 /* the finish line's s */
  float x[TRACK_MAX], y[TRACK_MAX], z[TRACK_MAX];
  float tx[TRACK_MAX], tz[TRACK_MAX]; /* the unit tangent (downhill) */
  float k[TRACK_MAX];        /* curvature, + turning left */
  float w[TRACK_MAX];        /* the lane's half width */
  float line[TRACK_MAX];     /* the racing line's d */
  sim_ramp ramp[RAMP_MAX];
  int ramps;
  sim_spot present[PRESENT_MAX];
  int presents;
  sim_spot gate[GATE_MAX];   /* the middle of a candy-cane gate; posts at d +- GATE_HALF */
  int gates;
  sim_spot snowman[SNOWMAN_MAX];
  int snowmen;
  float minx, maxx, minz, maxz;
} sim_hill;
#define GATE_HALF 2.2f
#define PODIUM_S 44.0f  /* the podium stands this far past the finish line */

typedef struct {
  float steer;        /* -1 left .. 1 right */
  bool tuck;          /* held */
  bool spin, flip, grab; /* pressed this tick */
} sim_input;

typedef struct {
  /* state */
  float s, d, y, v, vd, vy;
  bool air;
  float air_t, air_peak;     /* seconds in the air; highest over the ground this jump */
  int trick;                 /* the trick in the air now */
  int last_trick;            /* the last one finished */
  float trick_t;             /* its progress 0..1 */
  int tricks_air;            /* tricks finished this jump */
  float spin, flip;          /* the sled's turn about up and about its side, radians (drawn) */
  float grab;                /* 0..1 the grab pose */
  float boost_t, wobble_t, bump_t, tuck_k, start_boost_t;
  float yaw;                 /* the sled's heading off the tangent (drawn) */
  float lean;                /* the rider's lean into a turn, -1..1 (drawn) */
  float idle_t;              /* seconds the person's stick has been let go */
  int sled, kid;
  bool human;
  int cpu_level;
  bool finished;
  int place;                 /* 1.. once finished; the live place while racing */
  float finish_time;
  uint8_t got[PRESENT_MAX];  /* presents this racer took */
  uint8_t gate_got[GATE_MAX];
  /* stats for the awards */
  int presents, tricks, gates_hit, snowmen_hit, wobbles, trick_score;
  float best_air, top_speed, clean_t;
  bool good_start;
  /* events this tick, for sounds and effects (cleared each tick) */
  uint32_t ev;
  /* the computer's own */
  float ai_noise, ai_target, ai_react;
  int ai_trick_plan;
} sim_racer;

enum {
  EV_PRESENT = 1, EV_GATE = 2, EV_SNOWMAN = 4, EV_LAUNCH = 8, EV_LAND = 16, EV_TRICK_DONE = 32, EV_WOBBLE = 64,
  EV_FINISH = 128, EV_BERM = 256, EV_BUMP = 512, EV_GO = 1024, EV_GOOD_START = 2048, EV_TRICK_START = 4096,
};

enum { RACE_LINEUP, RACE_COUNT, RACE_GO, RACE_DONE };

typedef struct {
  sim_hill *hill;
  sim_racer r[RACERS];
  int state;
  int ticks;                 /* since the countdown started */
  float time;                /* race clock, seconds since go */
  int finished;
  int humans;
  bool help[RACERS];         /* steering help for a person's racer */
  int cpu_level;             /* the computer kids' level */
  bool snowman_down[SNOWMAN_MAX];
  cw_rng rng;
  uint32_t hash;
  /* test switches */
  bool no_catchup, no_help;
} sim_race;

#define COUNT_TICKS 210      /* 3.5 s: the countdown before go */

/* hills */
void sim_build_hill(sim_hill *h, int id);
const char *sim_hill_name(int id);
/* track space -> world; i is the sample under s */
void sim_world(const sim_hill *h, float s, float d, float *x, float *z);
/* the snow's height at (s, d) on the course, the berms and the ramps */
float sim_surface(const sim_hill *h, float s, float d);
/* the land's height at a world point (the nearest course sample's cross-section, then the land beyond) */
float sim_ground_height(const sim_hill *h, float x, float z);
/* the nearest course place to a world point */
void sim_nearest(const sim_hill *h, float x, float z, float *s, float *d);
int sim_sample(const sim_hill *h, float s);
float sim_lerp_at(const sim_hill *h, const float *a, float s);
float sim_width(const sim_hill *h, float s);
float sim_grade(const sim_hill *h, float s);

/* race */
void sim_race_init(sim_race *R, sim_hill *h, int humans, const int *sleds, const int *kids, int cpu_level, uint64_t seed);
void sim_race_go(sim_race *R);   /* the countdown starts */
void sim_race_tick(sim_race *R, const sim_input *in /* RACERS: people's from the pads, ignored for computer racers */);
void sim_cpu_input(sim_race *R, int i, sim_input *out, int quality);
int sim_place_of(const sim_race *R, int i);
float sim_progress(const sim_race *R, int i); /* s, or the course length plus the time after finishing */
const char *sim_sled_name(int sled);
float sim_tailwind(const sim_race *R, int i);

#endif
