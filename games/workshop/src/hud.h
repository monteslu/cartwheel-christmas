/* workshop: the match state main.c keeps and the HUD draws (hud.c): the ready card, the night's HUD (the order
 * board, the stars, the sleigh clock, each person's button bubble, progress rings over the stations), the results,
 * the title's backdrop, How to play and Credits. */
#ifndef WORKSHOP_HUD_H
#define WORKSHOP_HUD_H

#include "cartwheel/input.h"
#include "cartwheel/render2d.h"
#include "cartwheel/shell.h"
#include "game.h"

enum { M_TITLE, M_READY, M_PLAY, M_RESULTS };

typedef struct game_view {
  sim S, P;               /* the night now and a tick ago (the view interpolates) */
  cpu_mem mem[MAXP];
  int32_t cpu[MAXP];      /* each seat's computer level, -1 a person */
  bool human[MAXP], ready[MAXP];
  int32_t players;
  int mode, mode_ticks;
  bool attract, started_by_test;
  uint32_t seed;
  float alpha_acc;
  int night_pick;         /* the ready card's night */
  int idle[MAXP];          /* ticks since a person last touched their pad */
  int cue[MAXP], cue_act[MAXP]; /* each person's next place (the arrow) and what they do there */
  int best_stars[NIGHTS];
  /* debug fields */
  int32_t state_dbg, clock_dbg, nights_done, score_dbg, stars_dbg, filled_dbg, night_dbg, delivered_dbg[MAXP], pos_dbg[MAXP * 2], hold_dbg[MAXP];
  int32_t road[6], road_first[6]; /* drops, hammer hits, built, painted, wrapped, delivered: counts and the tick of the first */
  uint32_t tick_hash;
} game_view;
extern game_view G;

void hud_init(void);
bool hud_warmup(double budget_ms); /* the fonts' glyphs, about budget_ms a call, until true (under the loading screen) */
void hud_debug_fields(void);
cw_font hud_font_ui(void);
void hud_reset(void);
void hud_events(const sim *s);
void hud_prompt_pad(void);
bool hud_hidden(void);
void hud_audit_begin(cw_vec2 cs);
void hud_audit_end(void);
void hud_draw_ready(cw_vec2 cs);
void hud_draw_play(cw_vec2 cs);
void hud_draw_results(cw_vec2 cs);
void hud_draw_menu_backdrop(cw_shell_screen screen, cw_vec2 cs);
void hud_draw_how_to(cw_vec2 cs);
void hud_draw_credits(cw_vec2 cs);
/* the flash meters of every effect that changes the light (tests/workshop-flash.mjs) */
float hud_flash(int meter, float v);
enum { FL_COUNT, FL_BANNER, FL_CARDS, FL_WARN, FL_BELT, FL_N };

#endif
