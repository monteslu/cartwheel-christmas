/* Twinkle Tree's rules: the trees, the ornaments, matching, chains, the lights and a whole night of play, with the
 * computer kids and the hints. Pure game state in plain C (no engine calls, no floats in the rules): the game
 * (main.c) and the headless rules test (tools/rules_test.c) run the same code at the same fixed tick, so a night is
 * the same on every host.
 *
 * The tree is a grid of hooks, ORN_COLS columns by ORN_ROWS branches, branch 0 at the top. Branches 0-1 hold the
 * middle three columns, 2-3 the middle five, 4-6 all seven: the shape of a fir. An ornament dropped in a column falls
 * to the lowest free hook of that column. Three or more of a kind in a line along a branch or down a column pop; the
 * ornaments above fall into the gaps, and a line that fall makes pops too (a chain). Pops light the tree from the
 * star down. */
#ifndef ORNAMENTS_RULES_H
#define ORNAMENTS_RULES_H

#include <stdbool.h>
#include <stdint.h>

#define ORN_COLS 7
#define ORN_ROWS 7
#define ORN_SEATS 4
#define ORN_KINDS 5     /* red ball, gold bell, blue drop, green cone, purple star */
#define ORN_WILD 6      /* the silver snowflake: any kind */
#define ORN_NIGHTS 3
#define ORN_STAGES 8    /* what lights: the star, then the seven branches */
#define ORN_EV_MAX 160
#define ORN_TICK_HZ 60

enum { ORN_RED = 1, ORN_GOLD, ORN_BLUE, ORN_GREEN, ORN_PURPLE };
enum { CPU_GENTLE, CPU_NORMAL, CPU_SPEEDY };
enum { NIGHT_COUNT, NIGHT_PLAY, NIGHT_DONE };

/* what happened, for the drawing (main.c, scene.c): each at a tick after the drop that caused it */
enum {
  OEV_LAND,   /* kind lands at (r, c) falling from above the tree (r2: the branch it fell past to: -1) */
  OEV_POP,    /* (r, c) of kind pops, chain step n */
  OEV_FALL,   /* the ornament at (r2, c) falls to (r, c) */
  OEV_LIGHT,  /* the tree's lights reach n (of the target) */
  OEV_DUMP,   /* the bottom branch lets (r, c) of kind fall into the presents */
  OEV_CHAIN,  /* chain step n begins (n >= 2) */
  OEV_DONE,   /* the tree is lit */
};
typedef struct { uint8_t type, r, c, kind; int8_t r2; uint8_t n; uint16_t at; } orn_ev;

typedef struct { int8_t move; bool drop, swap; } orn_input; /* move: -1 / +1 on the tick it is pressed (or repeats) */

typedef struct {
  uint8_t cell[ORN_ROWS][ORN_COLS]; /* 0 empty, 1..5 a kind, ORN_WILD */
  uint8_t held, next;
  int8_t col;
  int busy;                  /* ticks until the last drop has settled (no drop until 0) */
  int lights, target, kinds;
  bool done;
  int done_tick;             /* the night's tick the tree was lit */
  uint32_t rng;
  int since_wild;
  /* the events of the last drop, for the drawing; ev_seq counts drops so a reader knows a new list */
  orn_ev ev[ORN_EV_MAX];
  int nev;
  uint32_t ev_seq;
  /* stats */
  int drops, pops, popped, best_chain, best_pop, dumps, swaps, bonks, idle_ticks;
  /* the computer kid (or the hint): where it wants the hook, whether it swaps first, when it acts */
  bool cpu;
  int cpu_level, cpu_wait, cpu_target, cpu_swap, cpu_step;
  uint32_t crng;
  int crng_init;
  /* the hint: the best column for the held ornament now, and whether a drop there pops */
  bool no_match;             /* the pop gate's control: nothing ever pops */
  int hint_col, hint_pop;
  bool hint_show;            /* the glow is up: hints on and no drop for a while (night one sooner) */
  int since_drop;
} orn_tree;

typedef struct {
  orn_tree t[ORN_SEATS];
  int trees, humans, night, tick, state, count_ticks;
  int first_done_tick;       /* -1 none yet */
  int end_reason;            /* 1 all lit, 2 the grace after the first, 3 the night's time ran out */
  int place[ORN_SEATS];      /* 1..trees once the night is done */
  uint32_t seed, hash;
  bool hints;
  bool no_gravity;           /* the rules test's control */
  bool no_chain;             /* the rules test's control: a chain step lights nothing more */
} orn_night;

#define ORN_GRACE_TICKS (40 * ORN_TICK_HZ)
#define ORN_NIGHT_TICKS (240 * ORN_TICK_HZ)
#define ORN_COUNT_TICKS (3 * ORN_TICK_HZ)

/* the hooks: is (r, c) on the tree; the top branch of column c */
bool orn_valid(int r, int c);
void orn_tree_dress(orn_tree *t, uint32_t seed);
int orn_col_top(int c);
/* the branch an ornament dropped in column c lands on (-1: the column is full) */
int orn_landing(const orn_tree *t, int c);
/* lights for a night: 4 kinds and 8 lights on night 0, then 5 kinds and 10, 12 */
int orn_night_kinds(int night);
int orn_night_target(int night);

void orn_tree_init(orn_tree *t, int kinds, int target, uint32_t seed);
/* drop the held ornament in the hook's column: false (a bonk) when the column is full or the tree is busy.
 * Resolves everything now (the board is final at once); the events say when each part shows. */
bool orn_tree_drop(orn_tree *t, bool no_gravity, bool no_chain);
void orn_tree_swap(orn_tree *t);
/* what a drop of kind in column c would do, without doing it: lights won, chain steps, same-kind neighbours made */
typedef struct { int lights, chain, popped, touch, height; bool ok; } orn_eval;
orn_eval orn_tree_eval(const orn_tree *t, int c, int kind);
/* the best column for kind (the hint and the computer kids): fills hint_col / hint_pop for the held ornament */
void orn_tree_hint(orn_tree *t);

void orn_night_init(orn_night *n, int trees, int humans, int night, int cpu_level, uint32_t seed, bool hints);
/* one tick: in[i] for each human tree (the computer trees play themselves) */
void orn_night_tick(orn_night *n, const orn_input *in);
/* what the computer kid would press on tree i this tick (the autopilot drives a person's tree with it) */
void orn_cpu_input(orn_night *n, int i, orn_input *in);

uint32_t orn_hash(const orn_night *n);

#endif
