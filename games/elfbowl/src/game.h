/* elfbowl's game state, shared by the tick (main.c) and the HUD (hud.c). */
#ifndef ELFBOWL_GAME_H
#define ELFBOWL_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/input.h"
#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "cpu.h"
#include "rules.h"
#include "shot.h"
#include "sim.h"

/* the screens of a match: the setup card, a bowler's turn card, aiming, the ball rolling, the results */
enum { ST_SETUP = 1, ST_TURN = 2, ST_AIM = 3, ST_ROLL = 4, ST_DONE = 5 };
enum { SEAT_PAD, SEAT_HOT, SEAT_CPU };
/* the setup card's rows: one a seat, then the game's length, then Bowl! */
#define SETUP_ROWS(players) ((players) + 2)

typedef struct seat_info {
  int kind, level;            /* SEAT_*, and a CPU's 0..2 */
  bool helper;                /* bumpers up and the easy roll */
  int stars, strikes, spares, gutters, pins;
  float stance;               /* where the bowler stands, px across the approach */
} seat_info;

#define NFX 160
typedef struct fx { float x, y, vx, vy, life, age, size, spin, rot; int kind; cw_color c; } fx; /* kind 0 snowflake, 1 confetti, 2 star, 3 the results' falling confetti */

typedef struct game {
  bw_sim sim;
  bw_match match;
  bw_shot shot;
  cpu_plan cpu;
  int state, players, nframes;
  seat_info seat[BW_MAX_PLAYERS];
  float state_t;
  float card_t;               /* the turn card's clock: it waits for a banner to finish */
  bool turn_card;              /* ST_TURN shows the bowler's card (a new turn), or only waits (a second ball) */
  int setup_cursor;
  bool in_match, built, sim_built;
  cw_node camera;
  cw_font font;
  cw_action left, right, thr, step_l, step_r;
  float roll_t;               /* seconds since the ball left the hand */
  float power_shown;          /* the power meter stays up this long after the release, showing the power let go at */
  uint32_t ticks;
  /* the pointer */
  bool ptr_down, ptr_was_down, dragging;
  float ptr_x, ptr_y, drag_x0, drag_y0;
  /* the lane's axes on screen at the ball (for the drag) */
  float bx, by, zx, zy, ax, ay;
  bool rolling_sound;
  /* the banner */
  char msg[24];
  cw_color msg_c;
  float msg_t, msg_len;
  fx fx[NFX];
  int nfx;
  /* the rack's star elf and whether it was down before this ball; the star hops along the back row every STAR_HOP s
   * until the ball is rolled (star_seq: where it is in that walk) */
  int star, star_seq;
  float star_t;
  bool star_was_down;
  /* a person pressed during a computer bowler's ball: it plays out faster */
  bool ff;
  int last_knocked;
  bool scatter_rumbled;       /* this ball's big-scatter rumble has played */
  int last_turn_seat;
  /* the result screen's awards, one a player */
  int award[BW_MAX_PLAYERS];
  int winner_mask;
} game;

extern game G;

/* the seat colours (ornaments, names) and names */
cw_color seat_color(int seat);
const char *seat_name(int seat);
bool fx_off(const char *part); /* a celebration part left out by ELFBOWL_FX_OFF (main.c) */
cw_color seat_ink(int seat);

/* hud.c */
extern char hud_prompt_text[240];
void hud_init(cw_font font);
void hud_draw(void);
void hud_page(cw_vec2 canvas);       /* the title's How to play page */
void hud_tick(float dt);             /* particles */
void hud_burst(int kind);            /* 2 a strike, 1 a spare, 3 a star elf */
void hud_puff(float x, float y, float z, float power); /* a puff of snow and sparkles where an elf was popped (world px) */
/* the setup card's row under a tap (canvas px), -1 none */
int hud_setup_row_at(float x, float y);
/* the 1920 x 1080 screen spot of a world point (px) */
cw_vec2 to_screen(float x, float y, float z);

#endif
