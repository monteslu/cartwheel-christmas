/* workshop: the rules (sim.c), the computer elves (cpu.c) and what the view reads.
 *
 * The simulation is plain C floats on the fixed 60 Hz tick (built with -ffp-contract=off; no trigonometry: facings
 * are unit vectors), one seeded random stream and one input per elf per tick: every host replays it bit for bit.
 * The 3D side only reads it, through the state and the events of each tick.
 *
 * The workshop floor is a grid of GW x GH cells of one metre. World: metres, x to the right on screen, z toward the
 * camera (down the screen), y up; cell (c, r) has its middle at (c - GW/2 + 0.5, r - GH/2 + 0.5).
 *
 * A toy's road: PARTS (a tray of loose parts, dropped by a chute onto a belt) -> a hammer bench (hold work: a part
 * hops into place each hit) -> BUILT -> a paint booth (put it in: it paints itself the booth's colour) -> PAINTED ->
 * a wrap table (hold work) -> WRAPPED -> the sleigh. A present that matches an order on the board fills it. */
#ifndef WORKSHOP_GAME_H
#define WORKSHOP_GAME_H

#include <stdbool.h>
#include <stdint.h>

#define MAXP 4
#define GW 15
#define GH 8
#define MAXI 40       /* toys in the workshop */
#define MAXBELT 6
#define MAXBC 16      /* cells a belt */
#define MAXBOOTH 3
#define MAXCHUTE 2
#define MAXORD 4
#define MAXEV 96
#define TICK_HZ 60
#define NIGHTS 3

#define ELF_R 0.3f
#define WALK 3.3f         /* m/s */
#define BELT_SPEED 0.9f   /* m/s */
#define BELT_GAP 0.8f     /* toys on a belt keep this apart */
#define REACH 0.62f       /* from an elf's middle to a cell's box */
#define HAMMER_HITS 5
#define HIT_TICKS 18      /* a hammer swing / a fold of paper / a bang on a chute */
#define WRAP_FOLDS 4
#define UNJAM_BANGS 4
#define PAINT_TICKS 150   /* a booth paints a toy in 2.5 s */
#define DASH_TICKS 9
#define DASH_COOL 48
#define COUNT_TICKS (3 * TICK_HZ)
#define END_TICKS (5 * TICK_HZ)   /* the sleigh flies away before the results */

enum { ST_COUNT, ST_PLAY, ST_END };
enum { TOY_TRAIN, TOY_TEDDY, TOY_CAR, TOY_ROCKET, TOY_KINDS };
enum { COL_RED, COL_BLUE, COL_YELLOW, COL_N };
enum { STG_PARTS, STG_BUILT, STG_PAINTED, STG_WRAPPED };
/* cells */
enum { C_FLOOR, C_SHELF, C_COUNTER, C_BENCH, C_WRAP, C_BELT, C_RAIL, C_SLEIGH, C_CHUTE_BOX };
/* where a toy is */
enum { AT_NONE, AT_HAND, AT_CELL, AT_BELT, AT_BOOTH };

typedef struct ws_input {
  float mx, mz;     /* walk, -1..1 (z toward the camera) */
  bool grab;        /* the grab button went down this tick */
  bool work;        /* the work button is held */
  bool dash;        /* the dash button went down this tick */
  int16_t prefer1;  /* the cell the elf means to act on, plus one (0 none): the cue's place for a person, the goal for a
                     * computer elf. In reach, it wins over whatever else is near (a corner between a belt and a bench) */
} ws_input;

typedef struct toy {
  bool live;
  int8_t kind, stage, color;  /* color: -1 not painted */
  int8_t at;                  /* AT_* */
  int8_t who;                 /* AT_HAND: the elf; AT_BELT: the belt; AT_BOOTH: the booth */
  int16_t cell;               /* AT_CELL: the cell (r * GW + c) */
  float s;                    /* AT_BELT: metres along the belt from its first cell's start */
  int16_t hits;               /* hammer hits (PARTS), folds (PAINTED being wrapped) */
  int16_t paint;              /* ticks in a booth */
  int8_t paint_from;          /* the colour it had going in (-1 bare wood) */
  int8_t by;                  /* the elf who put it in its booth (the paint job is theirs) */
  int age;                    /* ticks since it came down the chute */
  uint16_t serial;
} toy;

typedef struct belt {
  int n;                      /* cells, in the direction of flow when not flipped */
  int16_t cell[MAXBC];
  bool flips;                 /* turns round every flip_ticks */
  bool flipped;               /* runs from its last cell to its first */
  int flip_t;                 /* ticks to the next flip */
  int chute;                  /* the chute that drops on it (-1 none): onto its first cell */
} belt;

typedef struct booth {
  int8_t color;
  int16_t cell_a, cell_b;     /* where it stands in each bay (the same for one that never moves) */
  float x;                    /* its middle now (it slides along the rail between bays) */
  int toy;                    /* the toy in it (-1 none) */
} booth;

typedef struct chute {
  int belt;
  int16_t box;                /* the cell of its bang box (beside the belt's first cell): where it is unjammed */
  int timer;                  /* ticks to the next drop */
  bool jammed;
  int jam_t;                  /* ticks to the next jam */
  int bangs;
} chute;

typedef struct order {
  bool live;
  int8_t kind, color;
  int age;                    /* ticks on the board */
  int fast;                   /* ticks a delivery still counts as fast */
} order;

typedef struct elf {
  bool on;
  float x, z, vx, vz;
  float fx, fz;               /* facing, a unit vector */
  int hold;                   /* the toy in its hands, -1 none */
  int work_t;                 /* ticks into the swing (0: not working) */
  int dash, dash_cool;
  int target;                 /* the cell it would grab from / put on / work at now (-1 none) */
  int target_toy;             /* the toy it would grab (-1 none) */
  int target_act;             /* ACT_* */
  int stride;                 /* cm walked (footsteps) */
  int nope;                   /* ticks of a head shake (it cannot put that there) */
  int hits, paints, wraps, delivered, bangs, carried; /* this night's tallies (the awards) */
} elf;
enum { ACT_NONE, ACT_GRAB, ACT_PUT, ACT_WORK, ACT_NOPE };

typedef struct ws_event { int kind, a, b, c; float x, z; } ws_event;
enum {
  EV_GRAB,      /* a: elf, b: toy */
  EV_PUT,       /* a: elf, b: toy, c: cell */
  EV_NOPE,      /* a: elf */
  EV_HAMMER,    /* a: elf, b: toy, c: hits so far */
  EV_BUILT,     /* a: elf, b: toy */
  EV_PAINTING,  /* a: booth, b: toy (put in) */
  EV_PAINTED,   /* a: booth, b: toy */
  EV_FOLD,      /* a: elf, b: toy, c: folds so far */
  EV_WRAPPED,   /* a: elf, b: toy */
  EV_DELIVER,   /* a: elf, b: toy, c: points; x: 1 filled an order (z: the order slot), 0 an extra */
  EV_DROP,      /* a: chute, b: toy */
  EV_JAM,       /* a: chute */
  EV_BANG,      /* a: elf, b: chute, c: bangs so far */
  EV_UNJAM,     /* a: chute, b: elf */
  EV_FLIP_WARN, /* a: belt */
  EV_FLIP,      /* a: belt */
  EV_SHOP_WARN, EV_SHOP_MOVE,
  EV_ORDER,     /* a: slot */
  EV_DASH,      /* a: elf */
  EV_STEP,      /* a: elf */
  EV_GO, EV_TIME, EV_TICK_DOWN /* b: seconds left */
};

/* a night's layout and pace (sim.c's NIGHT table) */
typedef struct night_def {
  const char *name;
  const char *map[GH];        /* rows of GW cells (sim.c says what each letter is) */
  int kinds;                  /* toy kinds in play (the first n) */
  int colors;                 /* booth colours in play */
  int drop_ticks;             /* a chute drops a tray this often */
  int order_ticks;            /* a new order this often (up to MAXORD) */
  int flip_ticks;             /* a flipping belt turns this often */
  int jam_min, jam_max;       /* a chute jams after this many ticks (0: never) */
  int shop_ticks;             /* the paint shop moves this often (0: never) */
  int stars[3];               /* points for one, two, three stars */
} night_def;
extern const night_def NIGHT[NIGHTS];

typedef struct sim {
  int tick, state, state_ticks, clock; /* clock: ticks of the night left */
  int night;
  uint32_t rng;
  int players;
  uint8_t cell[GW * GH];      /* C_* */
  int8_t cell_belt[GW * GH];  /* the belt on a C_BELT cell */
  int16_t cell_toy[GW * GH];  /* the toy on a counter, bench or wrap table (-1) */
  int16_t cell_work[GW * GH]; /* ticks since an elf last worked here (the view's progress ring) */
  elf e[MAXP];
  toy t[MAXI];
  belt b[MAXBELT];
  int nbelts;
  booth bo[MAXBOOTH];
  int nbooths;
  bool shop_bay;              /* the paint shop is in bay b */
  int shop_t, shop_move;      /* ticks to the next move; ticks left of a move (0 still) */
  chute ch[MAXCHUTE];
  int nchutes;
  order o[MAXORD];
  int order_t;
  int16_t sleigh[8];          /* the sleigh's cells */
  int nsleigh;
  int score, filled, extras, fast, stars;
  uint16_t serial;
  bool hold;                  /* ST_COUNT waits (the ready card is up): elves walk, nothing drops, the clock waits */
  bool no_hammer;             /* test switch (the pipeline gate's control): a bench never builds */
  int award[MAXP];            /* ST_END: each elf's award (AWARD_*) */
  int ev_n;
  ws_event ev[MAXEV];
  uint32_t hash;
} sim;
enum { AWARD_HAMMER, AWARD_PAINT, AWARD_WRAP, AWARD_SLEIGH, AWARD_FIXER, AWARD_HELPER, AWARD_KINDS };

void sim_init(sim *s, int night, int players, uint32_t seed, int night_ticks);
void sim_step(sim *s, const ws_input in[MAXP]);
uint32_t sim_rand(sim *s);
static inline int cell_of(int c, int r) { return r * GW + c; }
static inline float cell_x(int cell) { return (float)(cell % GW) - GW * 0.5f + 0.5f; }
static inline float cell_z(int cell) { return (float)(cell / GW) - GH * 0.5f + 0.5f; }
int sim_cell_at(float x, float z);        /* -1 outside */
bool sim_solid(const sim *s, int cell);
/* a toy on a belt: where it is (world) */
void sim_belt_pos(const sim *s, int belt, float sv, float *x, float *z);
/* the booth standing on a cell now (-1 none; none while the shop moves) */
int sim_booth_at(const sim *s, int cell);
float sim_booth_z(const sim *s, int booth);
/* what elf i could do with a cell (ACT_*), and the toy (grab) */
int sim_action(const sim *s, int i, int cell, int *toy_out);
/* where a toy is in the world (its tray's middle, on what holds it); y the surface height */
void sim_toy_pos(const sim *s, int t, float *x, float *y, float *z);
/* an order a wrapped toy fills (-1 none) */
int sim_order_for(const sim *s, int kind, int color);
int sim_stars_for(const sim *s, int score);
int sim_star_need(const sim *s, int k); /* points for star k (0..2) with this team */
const char *sim_award_name(int a);
const char *sim_toy_name(int k);

/* cpu.c: one planner for the computer elves and for the cue a person sees (the next place for what it holds) */
typedef struct cpu_mem {
  int next_think;
  ws_input held;
  int goal_cell;    /* where it is headed to act (-1 none) */
  int goal_act;
  int stand_cell;   /* the floor cell it stands on to act */
  int stuck, last_cell;
  int work_hold;
  uint32_t rng;
} cpu_mem;
void cpu_reset(cpu_mem *m, int me, uint32_t seed);
extern bool cpu_no_spread; /* the rules test's control: computer elves that never spread out */
ws_input cpu_think(const sim *s, int me, int level, cpu_mem *m);
/* the place elf `me` should go next for what it holds (or to pick up), as the planner sees it: a cell, -1 none */
/* keep: the place is claimed for this person (the computer elves leave it to them; not when they have been idle) */
int cpu_cue(const sim *s, int me, int *act, bool keep);
/* the cell to stand on to act on `cell` from the floor (-1: none reachable), and the first step there */
int cpu_path(const sim *s, int from_cell, int cell, int *next_cell);

#endif
