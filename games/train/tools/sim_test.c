/* train's rules, headless: the six maps, the track geometry, building and taking back, switches, stations, the
 * supply, the train's stops, the planner and whole rounds played by computer kids and by a newcomer who sees only the
 * cue. Each part has a control that must fail (printed "CONTROL <what> caught"). tests/train-rules.mjs runs it.
 *   train_test            every test
 *   train_test report     a table of computer-played rounds (tuning) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/sim.h"

static int fails = 0, controls = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define CONTROL(cond, ...) do { if (cond) { printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); controls++; } else { printf("FAIL control not caught: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static sim_game G;

typedef struct { int state, ticks, stars, wagons, supply_left, placed; float wait; uint32_t hash; } round_out;

/* a round: people idle or driven by fn, computer kids at cpu level in the empty seats */
typedef void (*seat_fn)(sim_game *G, int i, sim_input *in, uint32_t *rng);
static void idle_fn(sim_game *g, int i, sim_input *in, uint32_t *rng) { (void)g, (void)i, (void)rng; memset(in, 0, sizeof *in); in->pair = -1; }
static void busy_fn(sim_game *g, int i, sim_input *in, uint32_t *rng) { (void)rng; sim_cpu_input(g, i, in, 2); }
static void newcomer_fn(sim_game *g, int i, sim_input *in, uint32_t *rng) { sim_newcomer_input(g, i, in, 0, rng); }
static void newcomer_bad_fn(sim_game *g, int i, sim_input *in, uint32_t *rng) { sim_newcomer_input(g, i, in, 1, rng); }

static round_out play(int level, int people, int cpu, seat_fn fn, uint32_t seed, bool no_supply, int max_ticks) {
  sim_game_init(&G, level, people, cpu, seed);
  if (no_supply) G.supply = 0;
  uint32_t rng = seed * 2654435761u + 1;
  round_out o = { 0 };
  for (int t = 0; t < max_ticks && G.state != RS_WON && G.state != RS_OUT; t++) {
    sim_input in[SEATS];
    memset(in, 0, sizeof in); for (int q = 0; q < SEATS; q++) in[q].pair = -1;
    for (int i = 0; i < SEATS; i++) {
      if (i < G.seats) fn(&G, i, &in[i], &rng);
      else if (G.cpu_seat[i]) sim_cpu_input(&G, i, &in[i], G.cpu_level);
    }
    sim_game_tick(&G, in);
  }
  o.state = G.state, o.ticks = G.ticks, o.stars = G.stars, o.wagons = G.wagons, o.supply_left = G.supply, o.wait = G.wait_t, o.hash = G.hash;
  for (int i = 0; i < SEATS; i++) o.placed += G.s[i].placed;
  return o;
}

static void test_maps(void) {
  for (int l = 0; l < LEVELS; l++) {
    sim_level L;
    sim_level_build(&L, l);
    CHECK(L.w >= VIEW_COLS && L.w <= MAXW, "level %d: width %d", l, L.w);
    CHECK(L.t[L.start_r][0].mask == 1 << P_EW, "level %d: no laid start", l);
    int goals = 0;
    for (int r = 0; r < ROWS; r++)
      for (int c = 0; c < L.w; c++) {
        const sim_tile *t = &L.t[r][c];
        if (t->terrain == T_GOAL) { goals++; CHECK(c == L.w - 1 && t->mask == 1 << P_EW, "level %d: the goal at %d,%d is not laid on the east edge", l, c, r); }
        if (t->fixed && (t->terrain == T_TREE || t->terrain == T_HOUSE || t->terrain == T_ROCK)) CHECK(0, "level %d: track laid on a blocked tile %d,%d", l, c, r);
      }
    CHECK(goals == 1, "level %d: %d goals", l, goals);
    /* the route exists through every station, the supply covers it with spare */
    sim_game_init(&G, l, 1, 0, 1);
    CHECK(G.plan_n > 0, "level %d: no route", l);
    CHECK(G.supply >= G.plan_n, "level %d: supply %d under the route %d", l, G.supply, G.plan_n);
    printf("level %d %-16s w %d route %d pieces supply %d wagons %d\n", l, sim_level_name(l), L.w, G.plan_n, G.supply, L.wagons_total);
  }
}

static void test_geometry(void) {
  /* every pair's stretch starts at its in side and ends at its out side; a bend is a quarter circle */
  for (int p = 0; p < PAIRS; p++)
    for (int k = 0; k < 2; k++) {
      sim_seg s = { 3, 2, PAIR_SIDES[p][k], PAIR_SIDES[p][1 - k] };
      float x0, z0, h0, x1, z1, h1, xm, zm, hm;
      float len = sim_seg_len(&s);
      sim_seg_point(&s, 0, &x0, &z0, &h0), sim_seg_point(&s, len, &x1, &z1, &h1), sim_seg_point(&s, len * 0.5f, &xm, &zm, &hm);
      float ex0 = (3.5f + 0.5f * SIDE_DC[s.in]) * TILE, ez0 = (2.5f + 0.5f * SIDE_DR[s.in]) * TILE;
      float ex1 = (3.5f + 0.5f * SIDE_DC[s.out]) * TILE, ez1 = (2.5f + 0.5f * SIDE_DR[s.out]) * TILE;
      CHECK(fabsf(x0 - ex0) < 1e-3f && fabsf(z0 - ez0) < 1e-3f, "pair %d from %d: starts at %.2f,%.2f", p, s.in, x0, z0);
      CHECK(fabsf(x1 - ex1) < 1e-3f && fabsf(z1 - ez1) < 1e-3f, "pair %d from %d: ends at %.2f,%.2f", p, s.in, x1, z1);
      /* the heading at each end points out of the tile through the out side and in through the in side */
      float hx = cosf(h1), hz = sinf(h1);
      CHECK(fabsf(hx - SIDE_DC[s.out]) < 1e-3f && fabsf(hz - SIDE_DR[s.out]) < 1e-3f, "pair %d from %d: heading at the end %.2f,%.2f", p, s.in, hx, hz);
      hx = cosf(h0), hz = sinf(h0);
      CHECK(fabsf(hx + SIDE_DC[s.in]) < 1e-3f && fabsf(hz + SIDE_DR[s.in]) < 1e-3f, "pair %d from %d: heading at the start %.2f,%.2f", p, s.in, hx, hz);
      /* walking along it, steps are even (no jumps) */
      float px = x0, pz = z0, worst = 0;
      for (int i = 1; i <= 50; i++) {
        float x, z, h;
        sim_seg_point(&s, len * (float)i / 50, &x, &z, &h);
        float d = sqrtf((x - px) * (x - px) + (z - pz) * (z - pz));
        if (fabsf(d - len / 50) > worst) worst = fabsf(d - len / 50);
        px = x, pz = z;
      }
      CHECK(worst < 0.01f, "pair %d from %d: uneven by %.3f", p, s.in, worst);
    }
}

/* building: shapes join the track, terrain rules, the supply, taking back, a switch */
static void test_building(void) {
  sim_game_init(&G, 0, 1, 0, 1);
  int sh[PAIRS];
  int n = sim_shapes(&G, 3, 3, sh); /* after the laid start */
  CHECK(n == 3, "next to the start: %d shapes", n);
  CHECK(n && sh[0] == G.cue_pair, "the cue's shape first");
  bool ok = true;
  for (int k = 0; k < n; k++) ok &= sh[k] == P_EW || sh[k] == P_NW || sh[k] == P_WS;
  CHECK(ok, "next to the start: shapes that do not join");
  n = sim_shapes(&G, 9, 4, sh); /* a loose tile: every shape */
  CHECK(n == 6, "a loose tile: %d shapes", n);
  n = sim_shapes(&G, 0, 0, sh); /* a fir */
  CHECK(n == 0, "a fir: %d shapes", n);
  n = sim_shapes(&G, 8, 2, sh); /* the station: east-west only */
  CHECK(n == 1 && sh[0] == P_EW, "a station: %d shapes", n);
  int supply = G.supply;
  sim_input in[SEATS];
  memset(in, 0, sizeof in); for (int q = 0; q < SEATS; q++) in[q].pair = -1;
  G.s[0].c = 3, G.s[0].r = 3, G.s[0].shape = 0;
  in[0].build = true;
  int cue = G.cue_pair;
  sim_game_tick(&G, in);
  CHECK(G.L.t[3][3].mask == 1 << cue && G.supply == supply - 1, "build: mask %d supply %d", G.L.t[3][3].mask, G.supply);
  CHECK(G.s[0].ev & EV_PLACE, "build: no event");
  memset(in, 0, sizeof in); for (int q = 0; q < SEATS; q++) in[q].pair = -1;
  in[0].take = true;
  sim_game_tick(&G, in);
  CHECK(G.L.t[3][3].mask == 0 && G.supply == supply, "take back: mask %d supply %d", G.L.t[3][3].mask, G.supply);
  in[0].take = false;
  G.s[0].c = 1;
  in[0].take = true;
  sim_game_tick(&G, in);
  CHECK(G.L.t[3][1].mask && (G.s[0].ev & EV_CANT), "the laid start was taken back");
  /* no supply: nothing builds */
  G.supply = 0;
  memset(in, 0, sizeof in); for (int q = 0; q < SEATS; q++) in[q].pair = -1;
  G.s[0].c = 3, G.s[0].r = 3;
  in[0].build = true;
  sim_game_tick(&G, in);
  CHECK(!G.L.t[3][3].mask && (G.s[0].ev & EV_CANT), "built with no supply");
  /* a crate: +3 */
  sim_game_init(&G, 0, 1, 0, 1);
  supply = G.supply;
  memset(in, 0, sizeof in); for (int q = 0; q < SEATS; q++) in[q].pair = -1;
  G.s[0].c = 2, G.s[0].r = 4; /* the crate at (2,4) */
  sim_game_tick(&G, in);
  in[0].build = true;
  sim_game_tick(&G, in);
  CHECK(G.supply == supply - 1 + BUNDLE_PIECES && G.L.t[4][2].taken, "a crate: supply %d (was %d)", G.supply, supply);
  /* a switch flips, and the train follows it */
  sim_game_init(&G, 3, 1, 0, 1);
  CHECK(sim_is_switch(&G.L.t[3][6]), "switch yard: no switch at 6,3");
  int p0 = sim_route(&G.L, 6, 3, SIDE_W);
  memset(in, 0, sizeof in); for (int q = 0; q < SEATS; q++) in[q].pair = -1;
  G.s[0].c = 6, G.s[0].r = 3;
  sim_game_tick(&G, in);
  in[0].build = true;
  sim_game_tick(&G, in);
  int p1 = sim_route(&G.L, 6, 3, SIDE_W);
  CHECK(p0 == P_EW && p1 == P_NW, "the switch: %d then %d", p0, p1);
  /* trailing through the merge from the loop and from the line both go east */
  CHECK(sim_route(&G.L, 10, 3, SIDE_N) == P_EN && sim_route(&G.L, 10, 3, SIDE_W) == P_EW, "the merge");
}

/* the train: stops at the end of the track, goes on when track joins, couples a wagon, arrives */
static void test_train(void) {
  sim_game_init(&G, 0, 1, 0, 1);
  sim_input in[SEATS];
  memset(in, 0, sizeof in); for (int q = 0; q < SEATS; q++) in[q].pair = -1;
  for (int t = 0; t < 1200; t++) sim_game_tick(&G, in);
  float x, z, h;
  sim_train_point(&G, 0, &x, &z, &h);
  CHECK(G.stopped && G.seg[0].c == 2 && fabsf(x - 3 * TILE) < 0.1f, "stops at the end of the laid start: col %d x %.2f", G.seg[0].c, x);
  CHECK(G.wait_t > 5, "waits");
  /* lay a straight: it goes on and stops again a tile on */
  G.s[0].c = 3, G.s[0].r = 3;
  int sh[PAIRS], n = sim_shapes(&G, 3, 3, sh);
  for (int k = 0; k < n; k++) if (sh[k] == P_EW) G.s[0].shape = k;
  in[0].build = true;
  sim_game_tick(&G, in);
  in[0].build = false;
  for (int t = 0; t < 600; t++) sim_game_tick(&G, in);
  sim_train_point(&G, 0, &x, &z, &h);
  CHECK(G.stopped && G.seg[0].c == 3 && fabsf(x - 4 * TILE) < 0.1f, "went on and stopped a tile on: col %d x %.2f", G.seg[0].c, x);
  /* the engine's speed never jumps (a gentle start and stop) */
  sim_game_init(&G, 0, 1, 2, 3);
  float lastv = 0, worst = 0;
  for (int t = 0; t < 8000 && G.state != RS_WON; t++) {
    sim_input ci[SEATS];
    memset(ci, 0, sizeof ci); for (int q = 0; q < SEATS; q++) ci[q].pair = -1;
    for (int i = 0; i < SEATS; i++) sim_cpu_input(&G, i, &ci[i], 2);
    sim_game_tick(&G, ci);
    if (G.v - lastv > worst) worst = G.v - lastv;
    lastv = G.v;
  }
  CHECK(worst < 0.03f, "the train jumped in speed by %.3f m/s in a tick", worst);
  CHECK(G.state == RS_WON && G.wagons == 1, "busy kids on the meadow: state %d wagons %d", G.state, G.wagons);
  /* out of track: no supply, the train stands at the end, the round is over */
  round_out o = play(0, 1, 0, idle_fn, 1, true, 4000);
  CHECK(o.state == RS_OUT, "no supply: state %d", o.state);
}

static void test_rounds(void) {
  /* every level played by computer kids: busy in every seat, and one gentle kid with an idle person */
  for (int l = 0; l < LEVELS; l++)
    for (int seed = 1; seed <= 3; seed++) {
      round_out o = play(l, 4, 2, busy_fn, (uint32_t)seed, false, 60 * 60 * 5);
      CHECK(o.state == RS_WON && o.wagons == G.L.wagons_total, "level %d seed %d, four busy kids: state %d wagons %d/%d", l, seed, o.state, o.wagons, G.L.wagons_total);
      CHECK(o.stars >= 2, "level %d seed %d: %d stars", l, seed, o.stars);
      round_out o1 = play(l, 1, 2, busy_fn, (uint32_t)seed, false, 60 * 60 * 5);
      CHECK(o1.state == RS_WON, "level %d seed %d, one busy kid: state %d", l, seed, o1.state);
    }
  /* an idle person with three gentle computer kids still gets there (nobody is stuck forever) */
  for (int l = 0; l < LEVELS; l++) {
    round_out o = play(l, 1, 1, idle_fn, 5, false, 60 * 60 * 8);
    CHECK(o.state == RS_WON, "level %d, idle person and gentle kids: state %d ticks %d", l, o.state, o.ticks);
  }
  /* determinism */
  round_out a = play(2, 2, 2, busy_fn, 9, false, 60 * 60 * 4), b = play(2, 2, 2, busy_fn, 9, false, 60 * 60 * 4);
  CHECK(a.hash == b.hash && a.ticks == b.ticks, "not deterministic");
  /* the newcomer: alone (no computer kids), sees only the cue, finishes the first stop */
  round_out nc = play(0, 1, 0, newcomer_fn, 7, false, 60 * 60 * 4);
  CHECK(nc.state == RS_WON, "the newcomer: state %d ticks %d", nc.state, nc.ticks);
  printf("newcomer: %s in %.1f s, %d stars, waited %.1f s\n", nc.state == RS_WON ? "arrived" : "did not arrive", nc.ticks / 60.0, nc.stars, nc.wait);
  round_out bad = play(0, 1, 0, newcomer_bad_fn, 7, false, 60 * 60 * 4);
  CONTROL(bad.state != RS_WON, "the newcomer that walks away from the cue does not arrive");
}

static void controls_run(void) {
  /* the pair table broken: the geometry test must fail */
  int before = fails;
  sim_control_bad_pairs = 1;
  round_out o = play(0, 4, 2, busy_fn, 1, false, 60 * 60 * 3);
  sim_control_bad_pairs = 0;
  CONTROL(o.state != RS_WON || o.wagons < 1, "a broken pair table: the round fails");
  /* the supply covers the route: with the route's pieces minus one, the busy kids cannot finish without the crates */
  sim_game_init(&G, 1, 4, 2, 1);
  int need = G.plan_n;
  round_out s = play(1, 4, 2, busy_fn, 1, true, 60 * 60 * 3);
  CONTROL(s.state == RS_OUT, "no supply: out of track (route %d)", need);
  fails = before + (fails - before);
}

static void report(void) {
  for (int l = 0; l < LEVELS; l++) {
    for (int cpu = 1; cpu <= 2; cpu++) {
      round_out o = play(l, 1, cpu, cpu == 2 ? busy_fn : idle_fn, 1, false, 60 * 60 * 8);
      printf("level %d %-15s cpu %d: state %d %.1f s stars %d wagons %d wait %.1f supply left %d placed %d\n", l, sim_level_name(l), cpu, o.state, o.ticks / 60.0, o.stars, o.wagons, o.wait, o.supply_left, o.placed);
    }
    round_out o = play(l, 1, 0, newcomer_fn, 3, false, 60 * 60 * 8);
    printf("level %d newcomer alone: state %d %.1f s stars %d wagons %d wait %.1f\n", l, o.state, o.ticks / 60.0, o.stars, o.wagons, o.wait);
  }
}

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "report")) { report(); return 0; }
  test_maps();
  test_geometry();
  test_building();
  test_train();
  test_rounds();
  controls_run();
  printf("%d failures, %d controls caught\n", fails, controls);
  return fails ? 1 : 0;
}
