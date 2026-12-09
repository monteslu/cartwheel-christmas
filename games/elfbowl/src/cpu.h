/* elfbowl's computer bowlers: they aim, throw and steer through the same shot (shot.h) a person does, step by step and
 * in view, so a child watching sees the arrow swing, the power meter fill and the ball steered.
 *
 *   Easy     aims near the middle with a wide error, lets go of the meter loosely, never steers (and plays with the
 *            bumpers up)
 *   Normal   the pocket on a full rack and the middle of what stands for a spare, a fair error; lets go near its
 *            power and, once the ball is on its way, steers out some of its miss
 *   Hard     the same with a small error, a strong ball let go in the sweet band, and a quick, firm steer
 * Their luck is seeded (cpu_seed), so a match replays the same. */
#ifndef ELFBOWL_CPU_H
#define ELFBOWL_CPU_H

#include <stdbool.h>

#include "shot.h"
#include "sim.h"

typedef struct cpu_plan {
  float aim, power, stance;   /* the line, the power to let go at (0..1) and where to stand (px across) */
  float tx;                   /* where it wants the ball at the rack (px across), before its error */
  float t;                    /* seconds into the ball */
  int step;                   /* 0 step to the stance, 1 aim, 2 a breath, 3 hold the meter, 4 thrown */
  float wait;
  int level;
} cpu_plan;

void cpu_seed(unsigned seed);
/* a new ball for a bowler of this level (0 Easy .. 2 Hard): where it will aim, how hard */
void cpu_plan_ball(cpu_plan *p, int level, const bw_sim *s, float stance_now, bool helper);
/* one tick of aiming: moves *stance and the shot's line toward the plan; returns whether the throw button is held this
 * tick (it lets go when the meter shows its power) */
bool cpu_tick(cpu_plan *p, bw_shot *shot, float *stance, float dt);
/* one tick of the roll: how the bowler pushes the stick (-1..1, + winds spin toward the bowler's right) to steer a ball
 * at x, z moving vx, vz with `curve` wound on; t is seconds since the release */
float cpu_steer(const cpu_plan *p, float t, float x, float z, float vx, float vz, float curve);

#endif
