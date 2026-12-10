/* gingerbread's rules, headless (tests/gingerbread-rules.mjs runs it): the physics of a house (a straight stack stands,
 * a crooked roof slides off, icing holds a house the mixer would shake down), whole rounds of computer elves on every
 * level and both modes (houses built, stars given, nothing stuck, the houses square), a person who never touches the pad, the judges,
 * and determinism. Every part has a control that must fail; a caught control prints "CONTROL ... caught".
 *
 *   gingerbread_test [--verbose]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/sim.h"

static int failures, controls, verbose;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } else if (verbose) { printf("ok   "); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define CONTROL(c, ...) do { if (c) { controls++; printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); } else { failures++; printf("FAIL control not caught: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static sim_game G;
static const sim_input NONE[SEATS];

static void run_ticks(sim_game *g, int n) { for (int i = 0; i < n; i++) sim_tick(g, NONE); }

/* a test board: a round object with one contest board, no seats steering, already in play */
static void bare(sim_game *g) {
  sim_round_init(g, MODE_CONTEST, 0, 1, CPU_NORMAL, false, 1);
  g->seats = 0; /* nobody drops pieces: the test places them */
  g->state = R_PLAY, g->time_left = 1e6f;
}

/* two walls and a slab, a roof put on it at an offset; returns the pieces lost after it settles */
static int roof_test(float roof_x, float roof_a) {
  bare(&G);
  sim_test_place(&G, 0, PK_WALL, -0.9f, 0.62f, 0);
  sim_test_place(&G, 0, PK_WALL, 0.9f, 0.62f, 0);
  run_ticks(&G, 60);
  sim_test_place(&G, 0, PK_SLAB, 0, 1.24f + 0.13f + 0.01f, 0);
  run_ticks(&G, 60);
  sim_test_place(&G, 0, PK_ROOF, roof_x, 1.50f + 0.33f + 0.05f, roof_a);
  run_ticks(&G, 360);
  return G.b[0].lost;
}

static void physics(void) {
  /* a house of two walls, a slab and a roof stands */
  int lost = roof_test(0, 0);
  CHECK(lost == 0, "a straight house stands (lost %d)", lost);
  CHECK(G.b[0].roof_on_top, "its roof is on top");
  CHECK(G.b[0].walls_up == 2, "two walls stand (%d)", G.b[0].walls_up);
  CHECK(G.b[0].height > 2.2f && G.b[0].height < 2.7f, "its height %.2f m", G.b[0].height);
  /* a crooked roof slides off the slab */
  int lost2 = roof_test(1.0f, 0.3f);
  CONTROL(lost2 >= 1, "a crooked roof (half a metre over, tilted) slides off: lost %d", lost2);
  /* a peppermint on a slab's end rolls off; a gumdrop sits */
  bare(&G);
  sim_test_place(&G, 0, PK_SLAB, 0, 0.14f, 0.0f);
  run_ticks(&G, 30);
  sim_test_place(&G, 0, PK_GUMDROP, 0.3f, 0.45f, 0);
  run_ticks(&G, 240);
  CHECK(G.b[0].lost == 0 && G.b[0].candy == 1, "a gumdrop sits on a slab (candy %d lost %d)", G.b[0].candy, G.b[0].lost);
}

/* a tall stack of bricks, offset; the mixer shakes the board: unglued it falls, iced it stands */
static int shake_test(bool iced) {
  bare(&G);
  G.round = 2;
  float y = 0.3f;
  /* three walls stood end on end: a tall thin tower */
  for (int k = 0; k < 3; k++) {
    sim_test_place(&G, 0, PK_WALL, 0.03f * (float)k, 0.62f + 1.245f * (float)k, 0);
    run_ticks(&G, 30);
  }
  (void)y;
  run_ticks(&G, 60);
  if (iced) CHECK(sim_test_ice(&G, 0) >= 2, "icing welds the stack");
  G.mixer_next = G.time + 0.01f;
  G.time_left = 100;
  G.seats = 0;
  for (int i = 0; i < 60 * 10; i++) sim_tick(&G, NONE);
  return G.b[0].lost;
}

static void icing(void) {
  int iced = shake_test(true);
  CHECK(iced == 0, "an iced stack of three walls stands through the mixer (lost %d)", iced);
  int bare_lost = shake_test(false);
  CONTROL(bare_lost >= 1, "the same stack with no icing falls in the mixer: lost %d", bare_lost);
}

/* a whole round; returns the summed stars over every board, writes the hash */
static int round_run(int mode, int round, int players, int level, uint32_t seed, bool idle_person, uint32_t *hash, int *placed, float *best_h) {
  sim_round_init(&G, mode, round, players, level, true, seed);
  for (int s = 0; s < players; s++) G.s[s].human = idle_person;
  int ticks = 0;
  while (G.state != R_DONE && ticks < 60 * 200) { sim_tick(&G, NONE); ticks++; }
  CHECK(G.state == R_DONE, "round %d mode %d ends (%d ticks)", round, mode, ticks);
  int stars = 0;
  *placed = 0, *best_h = 0;
  for (int b = 0; b < G.boards; b++) {
    sim_judge(&G, b);
    for (int k = 0; k < 3; k++) stars += G.b[b].stars[k];
    if (G.b[b].height > *best_h) *best_h = G.b[b].height;
  }
  for (int s = 0; s < G.seats; s++) *placed += G.s[s].placed;
  if (mode == MODE_CONTEST && !idle_person)
    for (int s = 0; s < G.seats; s++) CHECK(G.s[s].roofs_placed >= 1, "round %d: seat %d got its roof (the last piece of its tray)", round + 1, s);
  *hash = G.hash;
  if (verbose) {
    for (int b = 0; b < G.boards; b++)
      printf("     board %d: height %.2f candy %d walls %d roof %d lost %d stars %d %d %d\n", b, G.b[b].height, G.b[b].candy, G.b[b].walls_up, G.b[b].roof_on_top, G.b[b].lost, G.b[b].stars[0], G.b[b].stars[1], G.b[b].stars[2]);
  }
  return stars;
}

static void rounds(void) {
  static const char *LV[3] = { "gentle", "normal", "clever" };
  for (int lv = 0; lv < 3; lv++)
    for (int r = 0; r < ROUNDS; r++) {
      uint32_t h;
      int placed;
      float best;
      int stars = round_run(MODE_CONTEST, r, 1, lv, 11 + (uint32_t)r, false, &h, &placed, &best);
      if (verbose) printf("     contest %s round %d: stars %d placed %d best %.2f\n", LV[lv], r + 1, stars, placed, best);
      CHECK(placed >= 4 * 12, "contest %s round %d: %d pieces placed by four elves", LV[lv], r + 1, placed);
      CHECK(stars >= 4 * (lv == 0 ? 2 : 3), "contest %s round %d: %d stars over four boards", LV[lv], r + 1, stars);
      CHECK(best >= 1.4f, "contest %s round %d: the tallest house %.2f m", LV[lv], r + 1, best);
    }
  for (int r = 0; r < ROUNDS; r++) {
    uint32_t h;
    int placed;
    float best;
    int stars = round_run(MODE_TOGETHER, r, 3, CPU_NORMAL, 21 + (uint32_t)r, false, &h, &placed, &best);
    if (verbose) printf("     together round %d: stars %d placed %d height %.2f\n", r + 1, stars, placed, best);
    CHECK(placed >= 20 && stars >= 3, "together round %d: %d placed, %d stars", r + 1, placed, stars);
  }
  /* a person who never touches the pad: the pieces still come down and land (nothing waits for them) */
  {
    uint32_t h;
    int placed;
    float best;
    round_run(MODE_CONTEST, 0, 2, CPU_NORMAL, 5, true, &h, &placed, &best);
    CHECK(G.s[0].placed >= 12 && G.s[1].placed >= 12, "idle people still place pieces (%d, %d)", G.s[0].placed, G.s[1].placed);
  }
}

static void determinism(void) {
  uint32_t a, b, c;
  int p;
  float h;
  round_run(MODE_CONTEST, 2, 1, CPU_CLEVER, 77, false, &a, &p, &h);
  round_run(MODE_CONTEST, 2, 1, CPU_CLEVER, 77, false, &b, &p, &h);
  round_run(MODE_CONTEST, 2, 1, CPU_CLEVER, 78, false, &c, &p, &h);
  CHECK(a == b, "the same seed gives the same round (%08x %08x)", a, b);
  CONTROL(a != c, "another seed gives another round (%08x %08x)", a, c);
}

static void judges(void) {
  bare(&G);
  sim_judge(&G, 0);
  CONTROL(G.b[0].stars[0] == 0 && G.b[0].stars[1] == 0, "an empty board gets no height or candy stars (%d %d)", G.b[0].stars[0], G.b[0].stars[1]);
  roof_test(0, 0);
  sim_test_place(&G, 0, PK_GUMDROP, -0.5f, 1.8f, 0);
  run_ticks(&G, 200);
  sim_judge(&G, 0);
  CHECK(G.b[0].stars[0] >= 1 && G.b[0].stars[1] >= 1 && G.b[0].stars[2] == 3, "a little house with a roof and a gumdrop: stars %d %d %d", G.b[0].stars[0], G.b[0].stars[1], G.b[0].stars[2]);
  /* the order: every round has walls, slabs, roofs, candy and icing in its first 24 pieces */
  for (int r = 0; r < ROUNDS; r++) {
    int seen[PK_COUNT] = { 0 };
    for (int i = 0; i < 24; i++) seen[sim_order(9, r, i)]++;
    CHECK(seen[PK_WALL] >= 6 && seen[PK_SLAB] >= 3 && seen[PK_ROOF] == 0 && seen[PK_ICING] >= 1 && (seen[PK_GUMDROP] + seen[PK_MINT] + seen[PK_CANE]) >= 5,
          "round %d's order has every kind but the roof (it comes last)", r + 1);
  }
}

/* four people on the autopilot with the builder's help on, as the _auto cart plays (main.c: the cue each new piece and
 * every 45 ticks, then the computer elf's input for each person) */
static int autopilot_crooked(int round, int level, uint32_t seed) {
  sim_round_init(&G, MODE_CONTEST, round, 4, level, true, seed);
  uint32_t last_id[SEATS] = { 0 };
  float cx[SEATS] = { 0 };
  int ct[SEATS] = { 0 };
  for (int t = 0; G.state != R_DONE && t < 60 * 200; t++) {
    sim_input in[SEATS] = { 0 };
    for (int s = 0; s < 4; s++) {
      sim_seat *st = &G.s[s];
      st->help_x = 99;
      if (st->piece >= 0 && G.state == R_PLAY) {
        const sim_piece *p = &G.b[st->board].p[st->piece];
        if (p->id != last_id[s] || G.ticks % 45 == 0) {
          float x;
          int tt;
          if (sim_best_spot(&G, s, &x, &tt)) cx[s] = x, ct[s] = tt;
          last_id[s] = p->id;
        }
        st->help_x = cx[s], st->help_turn = ct[s];
      }
      sim_cpu_input(&G, s, &in[s]);
    }
    sim_tick(&G, in);
  }
  int cr = 0;
  for (int b = 0; b < G.boards; b++) cr += sim_crooked(&G, b, NULL);
  return cr;
}

/* square houses: the elves build storeys that stand straight (walls upright, slabs and roofs level), over whole rounds
 * of every round's pieces (canes from round two, the mixer in round three). The measure is checked first on a house
 * put up crooked on purpose, its control. */
static void square(void) {
  bare(&G);
  sim_test_place(&G, 0, PK_WALL, -0.9f, 0.62f, 0);
  sim_test_place(&G, 0, PK_WALL, 0.9f, 0.62f, 0);
  run_ticks(&G, 60);
  sim_test_place(&G, 0, PK_SLAB, 0, 1.24f + 0.13f + 0.01f, 0);
  sim_test_place(&G, 0, PK_WALL, 1.25f, 0.7f, 0.4f); /* leant on the house's right side */
  run_ticks(&G, 30);
  int of, c = sim_crooked(&G, 0, &of);
  CONTROL(c >= 1, "a wall leant on a little house counts as crooked (%d of %d)", c, of);
  static const char *LV[2] = { "gentle", "normal" };
  for (int lv = 0; lv < 2; lv++) {
    int cr = 0, houses = 0;
    for (uint32_t seed = 1; seed <= 3; seed++)
      for (int r = 0; r < ROUNDS; r++) {
        uint32_t h;
        int placed;
        float best;
        round_run(MODE_CONTEST, r, 1, lv, seed * 31 + (uint32_t)r, false, &h, &placed, &best);
        for (int b = 0; b < G.boards; b++) cr += sim_crooked(&G, b, NULL), houses++;
      }
    float per = (float)cr / (float)houses;
    if (verbose) printf("     %s: %d crooked pieces over %d houses\n", LV[lv], cr, houses);
    CHECK(per <= 2.0f, "%s elves build square: %.2f crooked pieces a house (2 or fewer)", LV[lv], per);
  }
  int cr = 0;
  for (int r = 0; r < ROUNDS; r++)
    for (uint32_t seed = 3; seed <= 4; seed++) cr += autopilot_crooked(r, CPU_GENTLE, seed);
  CHECK((float)cr / 24.0f <= 1.5f, "four people on the autopilot with the help build square: %.2f crooked pieces a house (1.5 or fewer)", (float)cr / 24.0f);
}

int main(int argc, char **argv) {
  verbose = argc > 1 && !strcmp(argv[1], "--verbose");
  physics();
  icing();
  judges();
  determinism();
  rounds();
  square();
  sim_round_free(&G);
  printf("%s: %d failures, %d controls caught\n", failures ? "FAIL" : "ok", failures, controls);
  return failures ? 1 : 0;
}
