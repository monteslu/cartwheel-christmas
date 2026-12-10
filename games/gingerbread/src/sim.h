/* gingerbread's simulation: the round on each cake board, pure and headless (tools/sim_test.c runs it without a
 * window). Each board is a Box2D world of its own (one step a tick, one thread: the same bits on every host); the
 * piece a baker steers is not in the world while it falls: it is a shape cast down the board each tick, and becomes a
 * dynamic body the moment the cast says it would touch the house or the board.
 *
 * Units: metres, seconds, radians, y up; the board's top is y = 0 and its middle x = 0 in its own world. */
#ifndef GINGERBREAD_SIM_H
#define GINGERBREAD_SIM_H

#include <stdbool.h>
#include <stdint.h>

#include "box2d/box2d.h"

#define SEATS 4          /* bakers: people first, then computer elves */
#define BOARDS 4
#define MAX_PIECES 96    /* pieces on one board (placed and still standing or falling off) */
#define ROUNDS 3
#define TICK (1.0f / 60.0f)
#define PROFILE_N 96     /* the house's top, sampled across the board (the computer elves' view of it) */

/* the pieces */
enum {
  PK_WALL,    /* a tall panel with a window */
  PK_SLAB,    /* a long floor or ceiling */
  PK_ROOF,    /* a pointed roof */
  PK_BRICK,   /* a square block */
  PK_GUMDROP, /* candy: a sugared dome (sits flat) */
  PK_MINT,    /* candy: a peppermint disc (rolls) */
  PK_CANE,    /* candy: a candy cane */
  PK_ICING,   /* a piping bag: catch it on the house for one more icing */
  PK_COUNT
};
#define PK_CANDY(k) ((k) == PK_GUMDROP || (k) == PK_MINT || (k) == PK_CANE)

/* each kind's outline in its own frame (render.c builds its meshes from the same numbers) */
typedef struct {
  const char *name;
  int shape;          /* 0 box, 1 polygon, 2 circle, 3 capsule */
  float hw, hh;       /* box half sizes; circle radius in hw; capsule half length in hh, radius in hw */
  int n;              /* polygon points */
  float pts[8][2];
  float radius;       /* rounded corners */
  float density, friction, restitution, rolling;
  float depth;        /* drawn depth (z), metres */
  int turns;          /* quarter turns that differ: 1 (a disc, a dome), 2 (a box), 4 */
} piece_def;
extern const piece_def PIECE[PK_COUNT];

enum { P_FREE, P_FALLING, P_LIVE, P_OFF };   /* a slot: free; steered; in the world; fallen off (crumbling) */
typedef struct {
  int kind, state, seat;     /* seat: who placed it */
  int variant;               /* the gumdrop's colour, the cane's hook side */
  b2BodyId body;
  float x, y, a;             /* now (the body's, or the steered piece's) */
  float px, py, pa;          /* the tick before (drawing between ticks) */
  float vx;                  /* a steered piece's sideways speed */
  int turn;                  /* a steered piece's quarter turns */
  float off_t;               /* fallen off: seconds since */
  float age;                 /* seconds since it landed */
  bool on_house, iced;
  uint32_t id;               /* unique this round (render keeps per-piece state by it) */
} sim_piece;

/* what happened this tick (bits), per seat and per board */
enum {
  EV_SPAWN = 1 << 0, EV_LAND = 1 << 1, EV_LOST = 1 << 2, EV_ICED = 1 << 3, EV_ICING_GOT = 1 << 4, EV_TURN = 1 << 5,
  EV_ROOF = 1 << 6, EV_CANDY = 1 << 7, EV_NO_ICING = 1 << 8, EV_SLIDE = 1 << 9, EV_MIXER_WARN = 1 << 10,
  EV_MIXER = 1 << 11, EV_TALL = 1 << 12, EV_BIG_LAND = 1 << 13, EV_ICING_MISS = 1 << 14,
};

typedef struct {
  float steer;    /* -1..1 */
  bool turn_l, turn_r, fast, ice;   /* the turns and the icing are presses (just pressed) */
} sim_input;

typedef struct {
  b2WorldId world;
  b2BodyId plate, counter;
  float half_w;
  sim_piece p[MAX_PIECES];
  int n;                       /* slots used (a high water mark) */
  float profile[PROFILE_N];    /* the house's top at PROFILE_N columns from -half_w - 0.6 to half_w + 0.6 */
  bool profile_candy[PROFILE_N]; /* that top is a candy (nothing square stands on candy) */
  float height;                /* the highest point of the house (pieces connected to the board) */
  float top;                   /* the highest point of anything on the board (for the spawn) */
  int candy, walls_up, roofs, lost, placed, iced_times;
  bool roof_on_top;
  float lean;                  /* how far the house's top leans from its base, metres */
  float plate_x, plate_v, jiggle_t;
  uint32_t events;
  int stars[3];                /* height, candy, style (sim_judge) */
} sim_board;

typedef struct {
  int board;                   /* the board this seat builds on (-1: none) */
  bool human;
  int next_index;              /* where it is in the round's piece order */
  int piece;                   /* the slot it is steering (-1: none) */
  int next_kind, kind_after;   /* what comes next, and after that (the preview) */
  float wait;                  /* seconds before its next piece */
  float lane_x;                /* where its pieces come down (Together: each seat its own part of the wide board) */
  int icing;
  int left;                    /* pieces still to come this round (the tray of pieces) */
  float help_x;                /* the builder's help: the good spot a person's piece eases onto when let go near it (99 none) */
  int help_turn;               /* and its quarter turns */
  int placed, lost, candy_placed, roofs_placed;
  uint32_t events;
  /* the computer elf's plan */
  float aim_x;
  int aim_turn;
  float think;
  int level;
  uint32_t rng;
} sim_seat;

enum { MODE_CONTEST, MODE_TOGETHER };
enum { R_COUNT, R_PLAY, R_SETTLE, R_DONE };
enum { CPU_GENTLE, CPU_NORMAL, CPU_CLEVER };

typedef struct {
  int mode, round, players;    /* players: people (seats 0..players-1) */
  int boards, seats;
  sim_board b[BOARDS];
  sim_seat s[SEATS];
  int state;
  float time, time_left, round_len, count_t, settle_t;
  float fall_speed;
  uint32_t seed;
  int shared_index;            /* Together: the next piece of the one order */
  /* the stand mixer (round 3): it warns, then shakes the boards */
  float mixer_t, mixer_next;
  int mixer_on;                /* 0 still, 1 warning, 2 shaking */
  uint32_t hash, ticks;
  bool stay;                   /* the art's stage: an empty tray never ends the round */
  bool hold_idle;              /* the idle-seat check's control: a person's piece waits in the air until they touch the pad */
} sim_game;

/* a round: mode, round 0..2, people, the computer elves' level, the seed. cpu_fill false (Contest): only the people's
 * boards. Destroys any world of the round before. */
void sim_round_init(sim_game *g, int mode, int round, int players, int cpu_level, bool cpu_fill, uint32_t seed);
void sim_round_free(sim_game *g);
/* one tick: inputs for the people's seats (the computer elves think for themselves) */
void sim_tick(sim_game *g, const sim_input in[SEATS]);
/* a computer elf's input (also the autopilot's for a person's seat, and the newcomer bot's reference) */
void sim_cpu_input(sim_game *g, int seat, sim_input *in);
/* the judges' stars for board b: height, candy, style (0..3 each), from the settled house */
void sim_judge(sim_game *g, int b);
/* the targets of this round (height in metres for 1, 2, 3 stars; candies for 1, 2, 3 stars) */
void sim_targets(const sim_game *g, float height[3], int candy[3]);
/* the kind of piece number i of a round's order */
int sim_order(uint32_t seed, int round, int i);
/* where a steered piece would land if dropped straight down now (y; or -9 off the board) */
float sim_drop_y(const sim_game *g, int seat);
/* a piece's outline in world coordinates (n points; circles and capsules as polygons) */
int sim_outline(int kind, float x, float y, float a, float out[16][2]);
/* the profile column of x on board b, and its x */
int sim_col(const sim_board *b, float x);
float sim_col_x(const sim_board *b, int c);

/* the best spot for a seat's steered piece (x on its board, quarter turns), as a Clever elf would aim; false: none */
bool sim_best_spot(sim_game *g, int s, float *x, int *turn);
/* where a seat's steered piece would come to rest at x turned (its centre's y, or -9) */
float sim_land_at(const sim_game *g, int s, float x, int turn);
/* the rules test (tools/sim_test.c) only */
int sim_test_place(sim_game *g, int b, int kind, float x, float y, float a);
int sim_test_ice(sim_game *g, int b);
/* structural pieces of board b's house tilted more than 10 degrees off square (of: how many there are) */
int sim_crooked(const sim_game *g, int b, int *of);

#endif
