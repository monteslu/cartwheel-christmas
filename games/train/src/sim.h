/* train (Tinsel Tracks): the rules, pure and headless (tools/sim_test.c tests them; nothing here draws).
 *
 * The board is a grid of TILE-metre tiles, ROWS rows by w columns, column 0 at the west (left on screen), row 0 at the
 * north (far from the camera). A tile holds at most one piece of track. A piece is a set of "pairs": a pair joins two
 * of the tile's sides (E, S, W, N) with a straight or a quarter bend. A plain piece has one pair, a switch two that
 * share a side (entering from that side, the switch's state picks the way). The train runs on its own along what is
 * joined, slows to a stop where the track ends, couples the toy wagon waiting at a station it passes through, and wins
 * when it pulls into the goal station. Everyone builds from one shared supply of pieces. */
#ifndef TRAIN_SIM_H
#define TRAIN_SIM_H

#include <stdbool.h>
#include <stdint.h>

#define TILE 4.0f
#define ROWS 7
#define MAXW 32
#define SEATS 4
#define LEVELS 6
#define MAX_WAGONS 6
#define VIEW_COLS 10 /* columns the camera shows; the cursors stay inside them */
#define TICK (1.0f / 60.0f)

enum { SIDE_E, SIDE_S, SIDE_W, SIDE_N };
/* the six pairs: two straights, four bends (named by the sides they join) */
enum { P_EW, P_NS, P_EN, P_NW, P_WS, P_SE, PAIRS };
extern const int8_t PAIR_SIDES[PAIRS][2];
extern const int8_t SIDE_DC[4], SIDE_DR[4];

enum {
  T_SNOW,    /* build anything */
  T_TREE,    /* blocked: a fir */
  T_HOUSE,   /* blocked: a cottage */
  T_ROCK,    /* blocked: rocks or a snowman */
  T_RIVER,   /* across (east-west) only: a bridge */
  T_MOUNT,   /* through (east-west) only: a tunnel */
  T_STATION, /* east-west only: a platform, maybe a wagon waiting */
  T_GOAL,    /* the level's station: its track is laid */
  T_BUNDLE,  /* snow with a crate of track on it: building here gives BUNDLE_PIECES */
  T_KINDS
};
#define BUNDLE_PIECES 3
#define STATION_PIECES 2

enum { W_PRESENTS, W_TEDDY, W_HORSE, W_TREE, W_CANDY, W_KINDS };

typedef struct {
  uint8_t terrain;
  uint8_t mask;    /* the pairs laid (bit per pair), 0 = no piece */
  uint8_t state;   /* a switch: 0 its first pair (lowest bit), 1 the second */
  uint8_t fixed;   /* laid by the level (cannot be taken back) */
  uint8_t passed;  /* the train has been on it (cannot be taken back) */
  int8_t owner;    /* the seat that built it, -1 the level */
  int8_t wagon;    /* T_STATION: the wagon waiting (W_*), -1 none or taken */
  uint8_t taken;   /* T_BUNDLE: the crate is gone */
  int32_t placed_tick;
} sim_tile;

/* a stretch the train has run: a tile, the side it came in and the side it leaves */
typedef struct { int8_t c, r, in, out; } sim_seg;
#define SEG_HIST 24

enum {
  EV_PLACE = 1 << 0, EV_TAKE = 1 << 1, EV_SWITCH = 1 << 2, EV_BUNDLE = 1 << 3, EV_CANT = 1 << 4, EV_WHISTLE = 1 << 5,
};
/* the train's events this tick */
enum {
  TE_STOP = 1 << 0,     /* came to a stop at the end of the track */
  TE_GO = 1 << 1,       /* moving again */
  TE_COUPLE = 1 << 2,   /* a wagon coupled */
  TE_ARRIVE = 1 << 3,   /* pulled into the goal */
  TE_OUT = 1 << 4,      /* out of track: the round is over */
  TE_TILE = 1 << 5,     /* entered a tile */
  TE_BRIDGE = 1 << 6,   /* onto a bridge */
  TE_TUNNEL = 1 << 7,   /* into a tunnel */
  TE_STATION = 1 << 8,  /* stopping at a station */
};

typedef struct {
  int c, r;          /* the cursor */
  int shape;         /* which of the shapes that fit (sim_shapes) */
  uint32_t ev;       /* EV_* this tick */
  int placed, used;  /* pieces built; built pieces the train ran over */
  int bridges, tunnels, switches, bundles;
  int cpu_t;         /* a computer seat's clock */
  int move_t;        /* ticks since the cursor last moved */
  bool whistle_held;
} sim_seat;

typedef struct {
  int w;                       /* columns */
  sim_tile t[ROWS][MAXW];
  int start_r;                 /* the row the train starts on (column 0, heading east) */
  float speed;                 /* tiles a second */
  int slack;                   /* pieces over the shortest route */
  int wagons_total;
} sim_level;

enum { RS_LOOK, RS_RUN, RS_WON, RS_OUT };

typedef struct {
  sim_level L;
  int level;
  int state, ticks, look_t;
  int supply, supply_start;
  /* the train */
  sim_seg seg[SEG_HIST]; /* seg[0] the stretch the engine is on, then back along where it came from */
  int nseg;
  float u, v;            /* metres along seg[0]; metres a second */
  float dwell;           /* seconds left standing at a station */
  bool hurry;            /* the whistle held */
  int wagons, wagon_kind[MAX_WAGONS];
  float wait_t, stuck_t, run_t;
  bool stopped;
  uint32_t tev;          /* TE_* this tick */
  int stars;
  /* seats */
  int seats;              /* people */
  int cpu_level;          /* 0 off, 1 gentle, 2 busy */
  sim_seat s[SEATS];
  bool cpu_seat[SEATS];   /* a computer kid holds this seat */
  int view_c;             /* the first column the camera shows */
  /* the cue: the next piece the planner would lay (cue_c < 0: none) */
  int cue_c, cue_r, cue_pair;
  /* the planner's route from the end of the track (tests and the computer kids) */
  int plan_n;
  struct { int8_t c, r, pair; } plan[MAXW * ROWS];
  uint32_t hash;
  bool no_supply_test; /* (a control: build with no pieces at all) */
} sim_game;

/* a seat's input this tick */
typedef struct {
  int dc, dr;      /* cursor steps */
  bool build, next_shape, take, to_end;
  bool whistle; /* held */
  int pair;     /* -1: the shape the seat has picked; else this pair (a computer kid) */
} sim_input;

const char *sim_level_name(int level);
void sim_level_build(sim_level *L, int level);
void sim_game_init(sim_game *G, int level, int seats, int cpu_level, uint32_t seed);
void sim_game_tick(sim_game *G, const sim_input in[SEATS]);
/* computer kid's input for seat i (level 1 gentle, 2 busy) */
void sim_cpu_input(sim_game *G, int i, sim_input *in, int level);
/* the newcomer: only sees the cue on screen (the glowing tile); late and a little wrong (bad: walks away) */
void sim_newcomer_input(sim_game *G, int i, sim_input *in, int bad, uint32_t *rng);

/* the shapes that fit at (c, r) for a seat: pairs, best first; returns the count (0: nothing can go there) */
int sim_shapes(const sim_game *G, int c, int r, int out[PAIRS]);
bool sim_can_build(const sim_game *G, int c, int r);
bool sim_can_take(const sim_game *G, int c, int r);
/* the pair a train entering side `in` of tile (c, r) takes, -1 none */
int sim_route(const sim_level *L, int c, int r, int in);
/* the end of the track ahead of the train: the tile after the last joined one, and the side it would come in by */
bool sim_frontier(const sim_game *G, int *c, int *r, int *in);
/* where on the board a stretch puts a point d metres along it (x east, z south, tile (0,0) centred at TILE/2) and the
 * heading (radians, 0 = east, turning toward +z) */
void sim_seg_point(const sim_seg *s, float d, float *x, float *z, float *heading);
float sim_seg_len(const sim_seg *s);
/* a point `back` metres behind the engine along the track (cars, the tender) */
void sim_train_point(const sim_game *G, float back, float *x, float *z, float *heading);
bool sim_is_switch(const sim_tile *t);
int sim_pair_of_state(const sim_tile *t); /* a switch's chosen pair, or a plain piece's pair */
void sim_replan(sim_game *G);

/* the test's controls */
extern int sim_control_bad_pairs; /* 1: the pair table breaks (the rules test's control) */

#endif
