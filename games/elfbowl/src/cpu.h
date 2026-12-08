/* elfbowl's computer bowlers: they aim and throw through the same shot (shot.h) a person does, step by step and in
 * view, so a child watching sees the arrow swing, the ball drawn back and the curve meter stopped.
 *
 *   Easy     aims near the middle with a wide error, a medium ball, no curve (and plays with the bumpers up)
 *   Normal   the pocket on a full rack and the middle of what stands for a spare, a fair error, a firm ball
 *   Hard     the same with a small error and a strong ball
 * Their luck is seeded (cpu_seed), so a match replays the same. */
#ifndef ELFBOWL_CPU_H
#define ELFBOWL_CPU_H

#include <stdbool.h>

#include "shot.h"
#include "sim.h"

typedef struct cpu_plan {
  float aim, power, stance;   /* the line, the pull (0..1) and where to stand (px across) */
  float t;                    /* seconds into the ball */
  int step;                   /* 0 step to the stance, 1 aim, 2 draw back, 3 lock, 4 wait for the meter, 5 thrown */
  float wait;
} cpu_plan;

void cpu_seed(unsigned seed);
/* a new ball for a bowler of this level (0 Easy .. 2 Hard): where it will aim */
void cpu_plan_ball(cpu_plan *p, int level, const bw_sim *s, float stance_now);
/* one tick: moves *stance and the shot toward the plan; true on the tick the ball should go (the meter stopped) */
bool cpu_tick(cpu_plan *p, bw_shot *shot, float *stance, float dt, bool helper);

#endif
