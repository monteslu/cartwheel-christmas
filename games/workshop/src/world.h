/* workshop: the 3D side. world.c builds the workshop (the room, each night's stations, the toys, the sleigh) and moves
 * everything from the simulation each frame; elves.c animates the elves; fx.c is the particles, sounds and rumble. */
#ifndef WORKSHOP_WORLD_H
#define WORKSHOP_WORLD_H

#include <stdbool.h>

#include "cartwheel/audio.h"
#include "cartwheel/math.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "game.h"

/* ── world.c ── */
void world_init(cw_node level);
enum { WORLD_INIT_PARTS = 9 + NIGHTS };
void world_init_part(cw_node level, int part); /* world_init in WORLD_INIT_PARTS parts, in order, one a frame */
/* a night begins (its stations shown, the toys and the sleigh's load cleared) */
void world_reset(const sim *s);
void world_update(const sim *s, const sim *prev, float alpha, float dt);
void world_events(const sim *s);
/* the cue: each person's next place (a cell, -1 none) the arrow floats over; set by main.c every tick */
void world_set_cue(int seat, int cell, bool human);
/* a point in the world on the screen (canvas units); false when behind the camera */
bool world_point_on_screen(t3_vec3 p, cw_vec2 canvas, cw_vec2 *out);
/* the top of an elf's head on the screen */
bool world_elf_head(int i, cw_vec2 canvas, cw_vec2 *out);
/* the sleigh's lift-off at the end of a night: 0 parked .. 1 gone (main.c drives it through ST_END) */
void world_sleigh_away(float k);
cw_node world_level(void);
cw_node world_camera(void);
/* every night's stations, kept for the warm-up (all three drawn once under the loading screen) */
void world_show_all_nights(bool on);
void world_warm(bool on);
/* the grounding gate: every placed prop's base against what it stands on (m); props looked at */
float world_ground_worst(int *n, const char **what);
void world_set_lift(float m);       /* the control: every prop lifted */
extern int32_t g_world_stats[8];    /* debug: toys drawn, presents in the sleigh, belts, booths, -, -, -, - */

/* ── elves.c ── */
void elves_init(cw_node parent);
void elves_sync(const sim *s, const sim *prev, float alpha, float dt);
void elves_cheer(int i);
void elves_party(bool on);
cw_node elves_node(int i);
void elves_warm(bool on); /* hammers in hand (the warm-up) */

/* ── fx.c ── */
void fx_init(cw_node root);
void fx_sounds_init(void);
void fx_events(const sim *s, bool quiet);
void fx_update(const sim *s, float dt);
void fx_music(int which); /* 0 none, 1 title, 2 play, 3 the end */
cw_sound fx_menu_sound(int which); /* 0 move, 1 select, 2 back */
void fx_burst(int kind, t3_vec3 at); /* FX_* */
enum { FX_DUST, FX_SPARKS, FX_MIST, FX_CONFETTI, FX_SMOKE, FX_SPARKLE, FX_POOF, FX_KINDS };
void fx_mist_color(int color);
void fx_warm(bool on);
extern int32_t g_fx_rumbles;

#endif
