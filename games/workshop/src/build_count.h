/* workshop: what the GPU is asked to build and when (builds.c, from sledrace's src/builds.c), and the warm-up that
 * builds and draws everything the game can show under the loading screen (warm.c, after sledrace's src/warm.c). */
#ifndef WORKSHOP_BUILD_COUNT_H
#define WORKSHOP_BUILD_COUNT_H

#include <stdbool.h>
#include <stdint.h>

bool warm_step(void *user);
void warm_finish(void);
bool warm_busy(void);
uint64_t warm_frame(void); /* the frame warm_finish ran in */

void builds_init(void);
void builds_frame(void);
void builds_loading(void);
int builds_total(void); /* the GPU builds so far */

#endif
