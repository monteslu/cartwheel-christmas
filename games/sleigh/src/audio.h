/* sleigh: the songs and the effects, synthesised at start (src/audio.c). */
#ifndef SLEIGH_AUDIO_H
#define SLEIGH_AUDIO_H
#include "sim.h"

/* the songs and the effects, made a piece at a time (after cw_shell_init: the mixer): about budget_ms of work a
 * call, true once all are made; done and total (either may be NULL) count the pieces, for the loading bar */
bool audio_init_step(double budget_ms, int *done, int *total);
void audio_event(const sl_event *e);   /* the sound of a rules event */
void audio_music(int which);           /* -1 none, 0 the slow carol (title, map), 1 the quick one (a street) */
void audio_bells(float level);         /* the sleigh bells under the flying sleighs, 0..1 */
void audio_menu(int which);            /* 0 move, 1 select, 2 back */
#endif
