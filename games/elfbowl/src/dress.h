/* elfbowl's Christmas dressing round the lane, built at start up and animated every frame. Render only.
 *
 *   the floor      honey oak planks all round, a red rug with snowflakes under the crowd
 *   the tree       beside the deck on the far side, ornaments, lights in four colours and a star; presents at its foot
 *                  and along the far side (tools/elf/make-props.mjs sculpts them)
 *   the lights     a fir garland with red bows across the masking panel, bulbs hanging from it and standing along both
 *                  cappings, each colour swelling and fading slowly (never a flash)
 *   the bumpers    candy-cane rails with a crook at the bowler's end, rising out of the gutters for a bowler who wants
 *                  them (sim.c's bumpers are what the ball meets) */
#ifndef ELFBOWL_DRESS_H
#define ELFBOWL_DRESS_H

#include <stdbool.h>

#include "cartwheel/scene.h"

void dress_build(cw_node parent);
void dress_sync(float dt, bool bumpers_up);
/* how far up the rails are (0..1) */
float dress_bumper_rise(void);
/* the grounding gate's control lifts the props */
void dress_set_raise(float px);

#endif
