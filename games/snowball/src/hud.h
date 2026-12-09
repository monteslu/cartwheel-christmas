/* snowball: the match state main.c keeps and the HUD draws (hud.c): the ready card, the round's HUD, the awards,
 * the title's backdrop, How to play and Credits. */
#ifndef SNOWBALL_HUD_H
#define SNOWBALL_HUD_H

#include "cartwheel/input.h"
#include "cartwheel/render2d.h"
#include "cartwheel/shell.h"
#include "game.h"

typedef struct game_view {
  sim S, P;               /* the round now and a tick ago (the view interpolates) */
  cpu_mem mem[MAXP];
  int32_t cpu[MAXP];      /* each seat's computer level, -1 a person */
  bool human[MAXP], ready[MAXP];
  int32_t players;
  int mode, mode_ticks, awards_ticks;
  bool attract, started_by_test;
  uint32_t seed;
  float alpha_acc;
  cw_action a_throw, a_slide, a_help;
  /* debug fields */
  int32_t state_dbg, clock_dbg, rounds, stars_dbg[MAXP], hits_dbg[MAXP], pos_dbg[MAXP * 2], award_dbg[MAXP];
  uint32_t tick_hash;
} game_view;
extern game_view G;

void hud_init(void);
enum { HUD_WARM_GLYPHS = 3 * 95 }; /* the glyphs hud_warmup_step bakes: three fonts of printable ASCII */
bool hud_warmup_step(double budget_ms, int *done, int *total); /* about budget_ms of them a call: true once all are baked */
void hud_debug_fields(void);
cw_font hud_font_ui(void);
void hud_reset(void);
void hud_events(const sim *s);
void hud_prompt_pad(void);
bool hud_hidden(void);
void hud_cover_hook(void);
void hud_audit_begin(cw_vec2 cs); /* the contrast audit (hud.contrast): around each 2D pass that draws HUD text */
void hud_audit_end(void);
void hud_draw_ready(cw_vec2 cs);
void hud_draw_play(cw_vec2 cs);
void hud_draw_awards(cw_vec2 cs);
void hud_draw_menu_backdrop(cw_shell_screen screen, cw_vec2 cs);
void hud_draw_how_to(cw_vec2 cs);
void hud_draw_credits(cw_vec2 cs);

/* fx.c: the events' particles and rumble without sounds (the attract round behind the title) */
void fx_events_quiet(const sim *s);

#endif
