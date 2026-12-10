/* train (Tinsel Tracks): shared declarations of the game's parts (the rules are sim.h). */
#ifndef TRAIN_GAME_H
#define TRAIN_GAME_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/profile.h"
#include "cartwheel/input.h"
#include "cartwheel/particles.h"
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
#include "sim.h"

#define MAX_PLAYERS SEATS

/* the four kids (seat i is kid i) */
typedef struct { const char *name, *model; uint32_t color; } kid_def;
extern const kid_def KIDS[SEATS];

typedef enum { PH_MAP, PH_PLAY, PH_END, PH_ATTRACT } phase;
typedef struct {
  phase ph;
  int players;
  int level;
  sim_game game;
  int end_t, play_t;
  int pick;            /* the stop chosen on the map */
  int award[SEATS];    /* each kid's award (AW_*) */
  int set_cpu;         /* settings: computer kids 0 gentle, 1 busy, 2 off */
  uint32_t seed;
} game_state;
extern game_state GS;
enum { AW_BUILDER, AW_BRIDGE, AW_TUNNEL, AW_SWITCH, AW_CRATE, AW_HELPER, AW_COUNT };
extern const char *const AWARD_NAME[AW_COUNT];

/* the save: stars won at each stop, the furthest stop reached */
typedef struct { int32_t stars[LEVELS], reached, rounds, tuned; } save_data;

/* world.c: the land, the river, the mountains, the firs and houses, the stations, the sky and the light */
void world_init(void);
int world_init_parts(void);   /* world_init in parts, in order, one a frame under the loading screen */
void world_init_part(int part);
void world_build(const sim_level *L, int level);
void world_tick(const sim_game *G, float dt);
cw_node world_level(void);
float world_ground(float x, float z); /* the snow's height at a point (metres, y up) */
void world_light(int level);
cw_node world_keep(void);
cw_node world_board(void);
extern int32_t g_props_placed, g_props_floating;
void world_station_lit(int c, int r, float k);
/* track.c: the pieces laid (sleepers, rails, ballast), the cursors' ghost pieces, the switch stands */
void track_init(void);
void track_build(const sim_game *G);
void track_tick(const sim_game *G, float dt);
void track_drop(int c, int r);
void track_warm(bool on);
/* train3d.c: the engine, tender, wagons and caboose on the track */
void train3d_init(void);
void train3d_reset(const sim_game *G);
void train3d_draw(const sim_game *G, float alpha, float dt);
t3_vec3 train3d_engine_pos(void);
t3_vec3 train3d_chimney(void);
float train3d_engine_yaw(void); /* the engine's turn about y: its front (+z) is (sin, 0, cos) */
void train3d_couple(int wagon, int kind, int c, int r);
/* kids.c: the four kids who lay the track */
void kids_init(void);
void kids_reset(const sim_game *G);
void kids_draw(const sim_game *G, float dt);
void kids_cheer(bool on);
t3_vec3 kid_pos(int i);
bool kid_settled(int i); /* the kid stands where it runs to (an award pill waits for it) */
void kids_place(int i);
/* view.c */
void view_init(void);
void view_tick(const sim_game *G, float dt);
void view_attract(const sim_game *G, float t);
void view_end(const sim_game *G, float t);
cw_node view_camera(void);
bool view_project(t3_vec3 p, cw_vec2 *out);
void view_snap(const sim_game *G);
/* fx.c */
void fx_init(void);
void fx_tick(const sim_game *G, float dt);
void fx_burst(int kind, t3_vec3 at, uint32_t color);
void fx_warm(bool on);
void fx_level(int level);
enum { FXB_PUFF, FXB_SPARKLE, FXB_CONFETTI, FXB_STARS, FXB_COUNT };
/* hud.c */
void hud_init(void);
cw_font hud_font(void); /* the word font (the menus use it too) */
bool hud_glyphs_step(double budget_ms); /* the HUD's glyphs, about budget_ms a call, until true (under the loading screen) */
bool init_step(int *done, int *total); /* the start's longer parts, one a frame under the loading screen (main.c) */
void hud_draw(void);
void hud_toast(int seat, const char *text, uint32_t color);
void hud_draw_page(int index, cw_vec2 canvas);
void hud_draw_title(cw_vec2 canvas, float t); /* the game's name over the title screen */
/* audio.c */
void audio_init(void);
void audio_events(const sim_game *G);
void audio_music(int which);
void audio_ui(int which);
void audio_quiet(void);
enum { MUS_NONE, MUS_TITLE, MUS_PLAY, MUS_END };
enum { UI_MOVE, UI_SELECT, UI_BACK, UI_COUNT, UI_GO, UI_STAR, UI_CHEER, UI_SAD };
/* warm.c / builds.c */
bool warm_step(void *user);
void warm_finish(void);
bool warm_busy(void);
uint64_t warm_frame(void);
void builds_init(void);
void builds_frame(void);
int builds_total(void); /* the GPU builds so far (builds.c) */
void builds_loading(void);
/* main.c, for the warm-up */
void game_build_level(int level);
/* flash.c */
typedef struct {
  const char *name;
  float last;
  int dir;
  int32_t flashes, peak, strobe;
  int window[60];
  int wi, tick;
} flash_meter;
void flash_init(flash_meter *m, const char *name);
float flash_feed(flash_meter *m, float v);

/* the cue as drawn (hud and the newcomer gate read it): 1 while the glowing tile is shown */
extern int32_t g_cue_shown;
/* the colours */
static inline cw_color hexc(uint32_t h, float a) { return (cw_color){ ((h >> 16) & 255) / 255.0f, ((h >> 8) & 255) / 255.0f, (h & 255) / 255.0f, a }; }
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float easef(float cur, float want, float k) { return cur + (want - cur) * k; }
/* the board's tile centre in the world */
static inline t3_vec3 tile_pos(int c, int r) { return (t3_vec3){ ((float)c + 0.5f) * TILE, 0, ((float)r + 0.5f) * TILE }; }
#define TRACK_Y 0.32f /* the rail tops over the snow (the ballast and sleepers under them) */

#endif
