/* sledrace: shared declarations of the game's parts (the simulation is sim.h). */
#ifndef SLEDRACE_GAME_H
#define SLEDRACE_GAME_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/anim.h"
#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/ik.h"
#include "cartwheel/input.h"
#include "cartwheel/particles.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/profile.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/resource.h"
#include "cartwheel/scene.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "sim.h"

#define MAX_PLAYERS 4

/* the kids (sim_racer.kid indexes these) */
typedef struct {
  const char *name, *model;
  uint32_t color;   /* their coat: the seat colours first */
  int sled;         /* the sled they bring */
} kid_def;
extern const kid_def KIDS[RACERS];

/* game.c / main.c */
typedef enum { PH_PICK, PH_LINEUP, PH_RACE, PH_RESULTS, PH_ATTRACT } phase;
typedef struct {
  phase ph;
  int players;               /* people (seats 0..players-1 race as racers 0..players-1) */
  int hill;
  bool cup;                  /* the Holiday Cup: all three hills */
  int cup_round, cup_points[RACERS];
  sim_hill hill_data;
  sim_race race;
  int racer_kid[RACERS], racer_sled[RACERS];
  bool ready[MAX_PLAYERS];
  int lineup_t, results_t, finish_t[RACERS];
  int pick;                  /* the hill card chosen on the pick screen (HILLS = the cup) */
  int award[RACERS][2];      /* each racer's awards (AW_*), -1 none */
  int ticks;
  uint32_t seed;
  /* settings */
  int set_help, set_cpu, set_music;
} game_state;
extern game_state GS;

enum { AW_FIRST, AW_SECOND, AW_THIRD, AW_TRICKS, AW_AIR, AW_PRESENTS, AW_SMOOTH, AW_START, AW_SPEED, AW_GATES, AW_TRIER, AW_COUNT };
extern const char *const AWARD_NAME[AW_COUNT];

/* world.c: the hill as drawn */
enum { WORLD_INIT_PARTS = 4, WORLD_BUILD_PARTS = 10 };
void world_init_part(int part);                         /* part 0 to WORLD_INIT_PARTS - 1, in order */
void world_build_part(const sim_hill *h, int part);     /* part 0 to WORLD_BUILD_PARTS - 1, in order: a hill */
void world_tick(const sim_race *R, int frame_views);
cw_node world_level(void);
void world_present_taken(int racer, int present);
void world_reset_presents(void);
void world_snowman_down(int k);
/* the sky and light of each hill */
void world_light(int hill);
void world_lod(int views);
void world_lod_shadows(int views);
cw_node world_hill_keep(void);
cw_node world_hill(void);
extern int32_t g_props_placed, g_props_floating;
float world_ground(float x, float z);

/* racers.c: kids on sleds */
enum { RACERS_INIT_PARTS = RACERS + SLEDS + 1 };
void racers_init_part(int part); /* part 0 to RACERS_INIT_PARTS - 1, in order */
void racers_spawn(const sim_race *R);
void racers_draw(const sim_race *R, float alpha, float dt);
void racers_cheer(int i, float k);
void racers_podium(bool on);
t3_vec3 racer_pos(int i);
t3_vec3 racer_pos_at(int i, float alpha); /* as drawn between two ticks */
float racer_heading(int i);

/* view.c: cameras */
void view_init(void);
void view_setup(int views);
void view_tick(const sim_race *R, int views, float dt);
void view_attract(const sim_hill *h, float t);
void view_lineup(const sim_race *R, int views);
void view_results(const sim_race *R, float t);
cw_node view_camera(int i);
bool view_project(int view, t3_vec3 p, cw_vec2 *out);

/* fx.c: snow spray, trails, confetti, falling snow */
void fx_init(void);
void fx_build(const sim_hill *h);
void fx_tick(const sim_race *R, float dt);
void fx_burst(int kind, t3_vec3 at, uint32_t color);
void fx_warm(bool on);
enum { FXB_POOF, FXB_POWDER, FXB_SPARKLE, FXB_GATE, FXB_CONFETTI };
extern float g_speedlines[MAX_PLAYERS];

/* hud.c */
void hud_draw(void);
void hud_init_fonts(void);                                    /* the HUD: these three in order (hud.c) */
bool hud_glyphs_step(double budget_ms, int *done, int *total); /* until true, about budget_ms a call */
void hud_init_rest(void);
void hud_toast(int racer, const char *text, uint32_t color);
void hud_draw_page(int index, cw_vec2 canvas);

/* audio.c */
void audio_init(void);
void audio_events(const sim_race *R);
void audio_music(int which);
void audio_ui(int which);
enum { MUS_NONE, MUS_TITLE, MUS_RACE, MUS_RESULTS };
enum { UI_MOVE, UI_SELECT, UI_BACK, UI_COUNT, UI_GO, UI_CHEER };

/* warm.c: everything drawn once under the loading screen */
bool warm_step(void *user);
void warm_finish(void);
bool warm_busy(void);
uint64_t warm_frame(void); /* the frame warm_finish ran in */
/* main.c: for the warm-up */
enum { HILL_PARTS = 1 + WORLD_BUILD_PARTS + 1 }; /* a hill's build, a part a frame (main.c) */
void game_build_hill_part(int hill, int part);
void game_attract_setup(void);

/* builds.c: what the GPU is asked to build, and when */
void builds_init(void);
void builds_frame(void);
void builds_loading(void);

/* the flash meter of each effect that changes the light on screen (flash.c) */
typedef struct {
  const char *name;
  float last, dir_v;
  int dir;
  int32_t flashes, peak, strobe;
  int window[60];
  int wi, tick;
} flash_meter;
void flash_init(flash_meter *m, const char *name);
float flash_feed(flash_meter *m, float v);

#endif
