/* Twinkle Tree (codename ornaments): shared declarations of the game's parts. The rules are rules.h. */
#ifndef ORNAMENTS_GAME_H
#define ORNAMENTS_GAME_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/profile.h"
#include "cartwheel/input.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/scene.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "rules.h"

#define MAX_PLAYERS 4
#define TICK (1.0f / 60.0f)

/* the seats: names and colours (shared with the other games of the repository), and each seat's elf's looks */
typedef struct { const char *name; uint32_t color, tunic, hat; } seat_def;
extern const seat_def SEATS[ORN_SEATS];

enum { PH_ATTRACT, PH_NIGHT, PH_NIGHT_RESULTS, PH_FINAL };

typedef struct {
  int ph;
  int players, trees;       /* people, and trees (the rest computer kids) */
  int night;
  orn_night N;
  int set_cpu, set_level, set_hints; /* settings: computer kids on/off, their level, hints */
  int stars[ORN_SEATS];     /* stars won over the nights */
  /* the game so far, for the awards: the longest chain, the biggest pop, every pop, the quickest tree lit (ticks, 0 none) */
  int best_chain[ORN_SEATS], best_pop[ORN_SEATS], pops[ORN_SEATS], fastest[ORN_SEATS];
  int award[ORN_SEATS];     /* the award each tree gets at the end (hud.c's AWARD) */
  int ph_t;                 /* ticks in this phase */
  int ticks;
  bool human[ORN_SEATS];
} game_state;
extern game_state GS;

/* the attract night behind the title: computer kids on two trees */
extern orn_night g_attract;

/* scene.c: the room, the trees, the ornaments, the lights, the glitter */
void scene_init(void);
int scene_init_parts(void);    /* scene_init in parts, in order, one a frame under the loading screen */
void scene_init_part(int part);
void scene_layout(int trees);           /* places the trees, the elves and the camera for this many trees */
void scene_night(const orn_night *n);   /* a new night: every tree bare, its lights out */
void scene_tick(const orn_night *n);    /* a fixed tick: the events of each tree's drops, played out in time */
void scene_draw(const orn_night *n, float alpha, float dt); /* every frame */
cw_node scene_camera(void);
cw_node scene_level(void);
/* where on screen a point of tree i's grid is (canvas px): branch r, column c (r -1: the hook rail over column c) */
cw_vec2 scene_screen_of(int tree, int r, int c);
/* tree i's rectangle on screen (canvas px) */
cw_rect scene_tree_rect(int tree);
/* the grounding check: hooks farther than 2 cm from a bough, props off the floor */
extern int32_t g_hooks_off, g_props_floating, g_props_placed;
/* the glitter bursts so far, and the stages lit right now (a gate reads them) */
extern int32_t g_bursts, g_stage_lit[ORN_SEATS];
void scene_warm(bool on);               /* every hidden thing shown (the warm-up's draws) */
void scene_cam_override(bool on, const float *v); /* the art shots' free camera */

/* elves.c: each tree's elf at its foot, holding the next ornament */
void elves_init(cw_node parent);
void elves_layout(int trees, const float *tree_x);
void elves_sync(const orn_night *n, float dt);
void elves_cheer(int tree, int how);    /* 1 a pop, 2 a chain, 3 the tree lit, -1 a bonk */
void elves_party(bool on);
void elves_warm(int trees);             /* every face part shown for the warm-up's draws */
void elves_toss(int tree);              /* the next ornament tossed up to the hook */
cw_node elves_node(int tree);
/* where elf i holds the next ornament (world) */
t3_vec3 elves_hands(int tree);
void elves_set_raise(float m);
float elves_sole_y(int tree);
float elves_hop(int tree);

/* hud.c */
void hud_init(void);
bool hud_glyphs_step(double budget_ms); /* the HUD's glyphs, about budget_ms a call, until true (under the loading screen) */
bool init_step(int *done, int *total); /* the start's longer parts, one a frame under the loading screen (main.c) */
void hud_draw(void);
void hud_draw_page(int index, cw_vec2 canvas);
void hud_toast(int tree, const char *text, uint32_t color);
void hud_new_night(void);

/* audio.c */
enum { MUS_NONE = -1, MUS_TITLE, MUS_PLAY, MUS_RESULTS };
enum { SFX_MOVE, SFX_DROP, SFX_LAND, SFX_POP, SFX_CHAIN, SFX_LIGHT, SFX_LIT, SFX_SWAP, SFX_BONK, SFX_DUMP, SFX_COUNT, SFX_GO,
       SFX_UI_MOVE, SFX_UI_SELECT, SFX_UI_BACK, SFX_CHEER, SFX_N };
void audio_init(void);
void audio_music(int which);
void audio_sfx(int which, float vol, float pitch, int tree);

/* flash.c: the flash meters (a strobe check of every effect that changes the light) */
typedef struct {
  const char *name;
  float last;
  int dir, window[60], wi, flashes, peak, tick;
  bool strobe, env_read;
} flash_meter;
void flash_init(flash_meter *m, const char *name);
float flash_feed(flash_meter *m, float v);

/* warm.c / builds.c: everything built under the loading screen, and what is built after it */
bool warm_step(void *user);
void warm_finish(void);
bool warm_busy(void);
uint64_t warm_frame(void);
void builds_init(void);
void builds_frame(void);
int builds_total(void); /* the GPU builds so far (builds.c) */
void builds_loading(void);

/* test switches (cw_test_env) */
int env_int(const char *n, int def);

#endif
