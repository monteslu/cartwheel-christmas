/* carols (Lantern Choir): the parts of the game (the rules are sim.h). */
#ifndef CAROLS_GAME_H
#define CAROLS_GAME_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/anim.h"
#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/profile.h"
#include "cartwheel/ik.h"
#include "cartwheel/input.h"
#include "cartwheel/morph.h"
#include "cartwheel/particles.h"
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
#include "sim.h"

#define NP CN_PARTS
#define TICK (1.0f / 60.0f)
#define PI 3.14159265f

/* the carolers: seat i sings part i */
typedef struct { const char *name, *model; uint32_t color; } caroler_def;
extern const caroler_def CAROLER[NP];
extern const char *const PART_NAME[NP];

typedef enum { PH_ATTRACT, PH_PICK, PH_SING, PH_RESULTS } phase;
typedef struct {
  phase ph;
  int pick;                 /* the carol card chosen */
  int song;                 /* the carol sung */
  cn_game game;             /* the carol being sung (or the title's) */
  bool attract;             /* the game is the title's: computer carolers, quiet */
  int who[NP];              /* each part: -1 a person, else a computer at that level */
  float ms;                 /* the song time drawn (the audio clock), ms */
  float judge_ms;           /* the song time judged (less the sound delay) */
  int results_t, sing_t, ticks;
  int award[NP];
  /* settings */
  int set_notes, set_bells, set_cpu, set_delay;
} game_state;
extern game_state GS;
enum { AW_TIMING, AW_STREAK, AW_BELLS, AW_HOLDS, AW_TOGETHER, AW_BRIGHT, AW_COUNT };
extern const char *const AWARD_NAME[AW_COUNT];
int delay_ms(void);
int song_order(int i);       /* the carols in the order the pick shows them */

/* world.c: the street, its houses, the sky, the camera */
void world_init_part(int part); /* the world's start, a part a frame under the loading screen: world_init_parts() parts */
int world_init_parts(void);
void world_build(int song);
void world_tick(const cn_game *g, float ms, float dt);
void world_view(float t);    /* the camera for this frame (title, pick, sing, results) */
cw_node world_level(void);
cw_node world_camera(void);
float world_house_x(int h);
t3_vec3 world_door(int h);   /* before the doorway, at waist height */
t3_vec3 world_roof(int h);   /* over the ridge */
float world_choir_x(const cn_game *g, float ms, int *walking);
void world_burst(const char *sys, t3_vec3 at);
void world_house_cheer(int h);
int world_grounding(float *worst, int *placed);
void world_set_lift(float lift);
bool world_project(t3_vec3 p, cw_vec2 *out, float *depth);
cw_node world_hidden_keep(void);
void world_warm(bool on);    /* everything shown (the doors open, the family out), for the warm-up */

/* choir.c: the four carolers */
void choir_init(void);
void choir_tick(const cn_game *g, float ms, float dt);
void choir_hit(int p, int great, bool together);
void choir_miss(int p);
void choir_cheer(bool on);
t3_vec3 choir_lantern(int p);  /* the lantern's glass, in the world */
t3_vec3 choir_head(int p);
float choir_glow(int p);       /* the lantern's light now (0..1+) */

/* hud.c */
void hud_init(void);
bool hud_glyphs_step(double budget_ms); /* the HUD's glyphs, about budget_ms a call, until true (under the loading screen) */
bool init_step(int *done, int *total); /* the start's longer parts, one a frame under the loading screen (main.c) */
void hud_draw(void);
void hud_draw_page(int index, cw_vec2 canvas);
void hud_word(int p, int kind);       /* a word over a lantern: 0 Great, 1 Good, 2 Together */
void hud_house(int h, int stars);     /* a house's stars rise */
extern float g_cue_y[NP], g_cue_ring_y[NP], g_cue_hold[NP];
extern int32_t g_cue_kind[NP];

/* music.c: the carol's five stems on the audio clock */
void music_init(void);
void music_play(int song, int lead_ms, float volume);
void music_stop(float fade_s);
void music_pause(bool paused);
void music_tick(float dt);
double music_ms(void);
bool music_playing(void);
void music_part(int p, float level);  /* a part's voice: 1 sung, lower when missed */
void music_set_volume(float v, float seconds);

/* audio.c: the sounds */
void audio_init(void);
void audio_ui(int which);
void audio_event(const cn_event *e);
enum { UI_MOVE, UI_SELECT, UI_BACK };

/* warm.c, builds.c */
bool warm_step(void *user);
void warm_finish(void);
bool warm_busy(void);
uint64_t warm_frame(void);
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
#endif
