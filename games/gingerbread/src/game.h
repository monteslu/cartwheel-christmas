/* gingerbread: shared declarations of the game's parts (the simulation is sim.h). */
#ifndef GINGERBREAD_GAME_H
#define GINGERBREAD_GAME_H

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
#include "cartwheel/resource.h"
#include "cartwheel/scene.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "sim.h"

#define MAX_PLAYERS 4
/* the counter's top is y = 0; a cake board's top (the simulation's y = 0) is BOARD_TOP over it */
#define BOARD_TOP 0.1f

/* the bakers (seat colours) */
typedef struct {
  const char *name;
  uint32_t color, hat, trim;
} baker_def;
extern const baker_def BAKERS[SEATS];

enum { PH_MODE, PH_INTRO, PH_PLAY, PH_JUDGE, PH_RESULTS, PH_ATTRACT };
typedef struct {
  int ph;
  int players;               /* people (seats 0..players-1) */
  int mode;                  /* MODE_CONTEST / MODE_TOGETHER */
  int round;
  sim_game g;
  int stars[SEATS];          /* over the game so far (Together: the team's in [0]) */
  int round_stars[SEATS][ROUNDS];
  int t;                     /* ticks in this phase */
  int judge_board, judge_t;  /* the board the judges are at, ticks there */
  int pick;                  /* the mode card chosen */
  int award[SEATS];
  uint32_t seed;
  int set_help, set_cpu, set_music;
} game_state;
extern game_state GS;

/* the world position of board b's middle (x), on the counter */
float board_x(const sim_game *g, int b);
/* a seat's board's world x */
float seat_board_x(const sim_game *g, int s);
/* where judge k (0..2) stands when board b is judged: in a row on the counter to the right of the house, so neither the
 * judges nor their cards ever hide it */
float judge_x(const sim_game *g, int b, int k);
float judge_gap(const sim_game *g);

/* world.c: the kitchen, the boards, the mixer */
void world_init(void);
void world_boards(const sim_game *g);
void world_tick(const sim_game *g, float dt);
cw_node world_level(void);
void world_lod_shadows(int on);
extern int32_t g_props_placed, g_props_floating;

/* pieces.c: the gingerbread pieces as drawn */
void pieces_init(void);
void pieces_draw(const sim_game *g, float alpha, float dt);
void pieces_clear(void);
void pieces_warm(bool on);

/* elves.c: the bakers beside the boards and the judges */
void elves_init(void);
void elves_place(const sim_game *g);
void elves_tick(const sim_game *g, float dt);
void elves_judges(int board, float t, const int stars[3]); /* board -1: away */
void elves_podium(bool on, const int place[SEATS]);
void elves_cheer(int seat, float k);
void elves_gasp(int seat);
t3_vec3 elves_head(int seat);

/* view.c: the camera */
void view_init(void);
void view_tick(const sim_game *g, float dt, bool snap);
void view_judge(const sim_game *g, int board, float t);
void view_results(float t);
void view_attract(float t);
cw_node view_camera(void);
bool view_project(t3_vec3 p, cw_vec2 *out);

/* fx.c: crumbs, sparkles, icing, confetti */
void fx_init(void);
void fx_burst(int kind, t3_vec3 at);
void fx_warm(bool on);
enum { FXB_CRUMBS, FXB_SPARKLE, FXB_ICING, FXB_STARS, FXB_CONFETTI, FXB_COUNT };

/* hud.c */
void hud_init(void);
bool hud_glyphs_step(double budget_ms); /* the HUD's glyphs, about budget_ms a call, until true (under the loading screen) */
bool init_step(int *done, int *total); /* the start's longer parts, one a frame under the loading screen (main.c) */
void hud_draw(void);
void hud_toast(int seat, const char *text, uint32_t color);
void hud_draw_page(int index, cw_vec2 canvas);
void hud_round_reset(void);

/* audio.c */
void audio_init(void);
void audio_events(const sim_game *g);
void audio_music(int which);
void audio_ui(int which);
void audio_play(int which, float vol, float pitch);
void audio_quiet(void);
enum { MUS_NONE, MUS_TITLE, MUS_PLAY, MUS_RESULTS };
enum { UI_MOVE, UI_SELECT, UI_BACK, UI_COUNT, UI_GO };
enum { SND_LAND, SND_THUD, SND_TURN, SND_CRUMBLE, SND_ICE, SND_GOT_ICING, SND_CANDY, SND_ROOF, SND_MIXER, SND_STAR, SND_CARD, SND_CHEER,
       SND_AWW, SND_SLIDE, SND_WHOOSH, SND_TICK, SND_FANFARE, SND_COUNT };

/* warm.c: everything drawn once under the loading screen */
bool warm_step(void *user);
void warm_finish(void);
bool warm_busy(void);
uint64_t warm_frame(void);
void game_attract_setup(void);
void game_warm_pieces(void);
bool game_warm_view(int i);

/* builds.c: what the GPU is asked to build, and when */
void builds_init(void);
void builds_frame(void);
int builds_total(void); /* the GPU builds so far (builds.c) */
void builds_loading(void);

/* flash.c: the flash meter of each effect that changes the light on screen */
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

/* the cues a person sees for their piece (hud.c draws them; the newcomer bot reads only these) */
extern float g_cue_x[SEATS];      /* the good spot's x on the board (the twinkle), or 99 when none is shown */
extern float g_cue_turn[SEATS];   /* 1: the ghost shows the piece would fit better turned */
extern int g_help;                /* the builder's help is on */

#endif
