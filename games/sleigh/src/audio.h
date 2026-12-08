/* sleigh: the songs and the effects, synthesised at start (src/audio.c). */
#ifndef SLEIGH_AUDIO_H
#define SLEIGH_AUDIO_H
#include "sim.h"

void audio_init(void);                 /* after cw_shell_init (the mixer) */
void audio_event(const sl_event *e);   /* the sound of a rules event */
void audio_music(int which);           /* -1 none, 0 the slow carol (title, map), 1 the quick one (a street) */
void audio_bells(float level);         /* the sleigh bells under the flying sleighs, 0..1 */
void audio_menu(int which);            /* 0 move, 1 select, 2 back */
#endif
