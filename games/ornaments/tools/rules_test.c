/* Twinkle Tree's rules, headless (src/rules.c): the tree's hooks, drops and gravity, lines across and down, the
 * snowflake, chains and their lights, the full tree letting its bottom branch go, whole nights of computer kids at
 * every level on two and four trees, an idle person, a newcomer who follows the glowing hint, and determinism. Each
 * part has a control that must fail (printed "CONTROL <what> caught"). tests/ornaments-rules.mjs builds and runs it.
 *   ornaments_rules_test          every test
 *   ornaments_rules_test report   a table of whole nights (tuning) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/rules.h"

static int fails = 0, controls = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define CONTROL(cond, ...) do { if (cond) { printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); controls++; } else { printf("FAIL control not caught: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static void put(orn_tree *t, int r, int c, int k) { t->cell[r][c] = (uint8_t)k; }
static void drop_at(orn_tree *t, int c, int k, bool nograv, bool nochain) {
  t->busy = 0, t->col = (int8_t)c, t->held = (uint8_t)k;
  orn_tree_drop(t, nograv, nochain);
}
static int count(const orn_tree *t) {
  int n = 0;
  for (int r = 0; r < ORN_ROWS; r++)
    for (int c = 0; c < ORN_COLS; c++) n += t->cell[r][c] != 0;
  return n;
}

/* a whole night: humans follow fn (NULL: idle) */
typedef void (*human_fn)(orn_night *n, int i, orn_input *in, void *ctx);
typedef struct { int ticks, reason, lit[ORN_SEATS], lights[ORN_SEATS], drops[ORN_SEATS], place[ORN_SEATS], done_tick[ORN_SEATS], dumps[ORN_SEATS], best_chain[ORN_SEATS]; uint32_t hash; } night_out;
static night_out run_night(int trees, int humans, int night, int lv, uint32_t seed, human_fn fn, void *ctx) {
  static orn_night N;
  orn_night_init(&N, trees, humans, night, lv, seed, true);
  int t = 0;
  for (; t < ORN_NIGHT_TICKS + ORN_COUNT_TICKS + 10 && N.state != NIGHT_DONE; t++) {
    orn_input in[ORN_SEATS];
    memset(in, 0, sizeof in);
    if (fn)
      for (int i = 0; i < humans; i++) fn(&N, i, &in[i], ctx);
    orn_night_tick(&N, in);
  }
  night_out o;
  memset(&o, 0, sizeof o);
  o.ticks = N.tick, o.reason = N.end_reason, o.hash = N.hash;
  for (int i = 0; i < N.trees; i++) {
    o.lit[i] = N.t[i].done, o.lights[i] = N.t[i].lights, o.drops[i] = N.t[i].drops, o.place[i] = N.place[i];
    o.done_tick[i] = N.t[i].done_tick, o.dumps[i] = N.t[i].dumps, o.best_chain[i] = N.t[i].best_chain;
  }
  return o;
}

/* the autopilot: a person's tree played as a computer kid would */
static void as_cpu(orn_night *n, int i, orn_input *in, void *ctx) {
  int lv = *(int *)ctx;
  n->t[i].cpu_level = lv;
  orn_cpu_input(n, i, in);
}

/* the newcomer: sees only the screen (the glowing column), reacts 0.4 s late, presses the wrong way now and then,
 * never swaps. follow 0: ignores the glow and drops wherever it happens to be (the control) */
typedef struct { int follow, wait, seen; uint32_t rng; } newcomer;
static void newcomer_fn(orn_night *n, int i, orn_input *in, void *ctx) {
  newcomer *b = ctx;
  orn_tree *t = &n->t[i];
  b->rng = b->rng * 1103515245u + 12345u;
  int r = (int)((b->rng >> 16) % 100);
  if (b->wait > 0) { b->wait--; return; }
  if (t->busy > 0) return;
  if (b->follow && !t->hint_show) return;
  int want = b->follow ? t->hint_col : (int)((b->rng >> 8) % ORN_COLS);
  if (b->follow && r < 10) want = (want + (r & 1 ? 1 : 6)) % ORN_COLS; /* a slip */
  if (t->col != want) { in->move = want > t->col ? 1 : -1; b->wait = 12; return; }
  in->drop = true;
  b->wait = 24 + r / 4;
}

static void report(void) {
  static const char *LV[3] = { "gentle", "normal", "speedy" };
  for (int night = 0; night < ORN_NIGHTS; night++)
    for (int lv = 0; lv < 3; lv++) {
      int sum = 0, mx = 0, lit = 0, all = 0, chains = 0, dumps = 0;
      for (uint32_t s = 1; s <= 20; s++) {
        night_out o = run_night(4, 0, night, lv, s, NULL, NULL);
        for (int i = 0; i < 4; i++) {
          all++;
          if (o.lit[i]) { lit++; sum += o.done_tick[i]; if (o.done_tick[i] > mx) mx = o.done_tick[i]; }
          if (o.best_chain[i] > 1) chains++;
          dumps += o.dumps[i];
        }
      }
      printf("night %d %-6s: %d/%d lit, mean %.1f s, slowest %.1f s, chains in %d trees, %d dumps\n", night, LV[lv], lit, all, lit ? sum / 60.0 / lit : 0, mx / 60.0, chains, dumps);
    }
  for (int f = 1; f >= 0; f--) {
    int lit = 0, sum = 0;
    for (uint32_t s = 1; s <= 20; s++) {
      newcomer b = { f, 0, 0, s * 77u };
      night_out o = run_night(2, 1, 0, CPU_GENTLE, s, newcomer_fn, &b);
      if (o.lit[0]) lit++, sum += o.done_tick[0];
    }
    printf("newcomer follow=%d: %d/20 lit night 0, mean %.1f s\n", f, lit, lit ? sum / 60.0 / lit : 0);
  }
}

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "report")) { report(); return 0; }
  orn_tree t;

  /* the hooks: 37 in the shape of a fir */
  {
    int n = 0;
    for (int r = 0; r < ORN_ROWS; r++)
      for (int c = 0; c < ORN_COLS; c++) n += orn_valid(r, c);
    CHECK(n == 37, "the tree has %d hooks, not 37", n);
    CHECK(orn_col_top(3) == 0 && orn_col_top(1) == 2 && orn_col_top(0) == 4 && orn_col_top(6) == 4, "column tops");
  }
  /* a drop falls to the bottom of its column; a full column bonks */
  {
    orn_tree_init(&t, 4, 8, 1);
    drop_at(&t, 0, ORN_RED, false, false);
    CHECK(t.cell[6][0] == ORN_RED, "a drop in column 0 lands on the bottom branch");
    drop_at(&t, 0, ORN_GOLD, false, false), drop_at(&t, 0, ORN_RED, false, false);
    CHECK(t.cell[4][0] == ORN_RED && orn_landing(&t, 0) < 0, "column 0 holds three");
    int b = t.bonks;
    drop_at(&t, 0, ORN_BLUE, false, false);
    CHECK(t.bonks == b + 1 && count(&t) == 3, "a full column bonks and takes nothing");
  }
  /* three across a branch pop and light one; four light two */
  {
    orn_tree_init(&t, 4, 8, 1);
    put(&t, 6, 0, ORN_BLUE), put(&t, 6, 1, ORN_BLUE);
    drop_at(&t, 2, ORN_BLUE, false, false);
    CHECK(count(&t) == 0 && t.lights == 1, "three across pop and light 1 (left %d, lights %d)", count(&t), t.lights);
    orn_tree_init(&t, 4, 8, 1);
    put(&t, 6, 0, ORN_BLUE), put(&t, 6, 1, ORN_BLUE), put(&t, 6, 3, ORN_BLUE);
    drop_at(&t, 2, ORN_BLUE, false, false);
    CHECK(count(&t) == 0 && t.lights == 2, "four across light 2 (lights %d)", t.lights);
    /* two of a kind and a gap do not pop */
    orn_tree_init(&t, 4, 8, 1);
    put(&t, 6, 0, ORN_BLUE), put(&t, 6, 1, ORN_BLUE);
    drop_at(&t, 3, ORN_BLUE, false, false);
    CHECK(count(&t) == 3 && t.lights == 0, "a gap breaks a line");
  }
  /* three down a column pop */
  {
    orn_tree_init(&t, 4, 8, 1);
    drop_at(&t, 3, ORN_GREEN, false, false), drop_at(&t, 3, ORN_GREEN, false, false), drop_at(&t, 3, ORN_GREEN, false, false);
    CHECK(count(&t) == 0 && t.lights == 1, "three down pop");
  }
  /* the snowflake counts as any kind */
  {
    orn_tree_init(&t, 4, 8, 1);
    put(&t, 6, 0, ORN_RED), put(&t, 6, 1, ORN_WILD);
    drop_at(&t, 2, ORN_RED, false, false);
    CHECK(count(&t) == 0 && t.lights == 1, "red, snowflake, red pop");
    orn_tree_init(&t, 4, 8, 1);
    put(&t, 6, 0, ORN_RED), put(&t, 6, 1, ORN_GOLD);
    drop_at(&t, 2, ORN_RED, false, false);
    CONTROL(count(&t) == 3, "red, gold, red do not pop (the snowflake check's control)");
  }
  /* a chain: a line of reds pops on branch 4, the blue above falls into a column of two blues and they pop too */
  {
    orn_tree a, b, c;
    for (int mode = 0; mode < 3; mode++) {
      orn_tree *tt = mode == 0 ? &a : mode == 1 ? &b : &c;
      orn_tree_init(tt, 4, 8, 1);
      put(tt, 6, 3, ORN_BLUE), put(tt, 5, 3, ORN_BLUE), put(tt, 4, 3, ORN_RED), put(tt, 3, 3, ORN_BLUE);
      put(tt, 6, 2, ORN_GOLD), put(tt, 5, 2, ORN_GOLD), put(tt, 4, 2, ORN_RED);
      put(tt, 6, 4, ORN_GREEN), put(tt, 5, 4, ORN_PURPLE);
      drop_at(tt, 4, ORN_RED, mode == 1, mode == 2); /* lands on (4,4): red, red, red across */
    }
    CHECK(a.best_chain == 2 && a.lights == 3, "a chain: chain 2 lights 1 + 1 + 1 (got chain %d lights %d)", a.best_chain, a.lights);
    CONTROL(b.best_chain < 2, "with no gravity the blue never falls: no chain (the gravity check's control)");
    CONTROL(c.best_chain == 2 && c.lights == 2, "a chain that lights nothing extra (the chain-bonus control) lights %d", c.lights);
  }
  /* a full tree lets its bottom branch go and is never stuck */
  {
    orn_tree_init(&t, 5, 8, 1);
    /* a pattern with no three in a line, every hook filled */
    static const int P[3] = { ORN_RED, ORN_GOLD, ORN_BLUE };
    for (int r = 0; r < ORN_ROWS; r++)
      for (int c = 0; c < ORN_COLS; c++)
        if (orn_valid(r, c)) put(&t, r, c, (r + c) % 2 ? P[(r / 2 + c) % 3] : ORN_GREEN + ((r / 2) % 2));
    /* the last hook: (0,3) empty, then drop something there */
    put(&t, 0, 3, 0);
    int before = count(&t);
    drop_at(&t, 3, ORN_PURPLE, false, false);
    CHECK(t.dumps >= 1 && count(&t) < before + 1, "a full tree lets its bottom branch go (dumps %d, %d -> %d)", t.dumps, before, count(&t));
    bool room = false;
    for (int c = 0; c < ORN_COLS; c++) room = room || orn_landing(&t, c) >= 0;
    CHECK(room, "after the bottom branch lets go there is room again");
  }
  /* whole nights of computer kids: every night at every level on two and four trees ends with trees lit */
  {
    for (int night = 0; night < ORN_NIGHTS; night++)
      for (int lv = 0; lv < 3; lv++)
        for (int trees = 2; trees <= 4; trees += 2)
          for (uint32_t s = 1; s <= 4; s++) {
            night_out o = run_night(trees, 0, night, lv, s, NULL, NULL);
            int lit = 0;
            for (int i = 0; i < trees; i++) lit += o.lit[i];
            CHECK(o.reason == 1 || o.reason == 2, "night %d level %d trees %d seed %u ends with a tree lit (reason %d)", night, lv, trees, s, o.reason);
            CHECK(lit >= 1, "night %d level %d trees %d seed %u: %d lit", night, lv, trees, s, lit);
            CHECK(o.ticks <= 200 * ORN_TICK_HZ, "night %d level %d trees %d seed %u takes %.0f s", night, lv, trees, s, o.ticks / 60.0);
            int ones = 0;
            for (int i = 0; i < trees; i++) ones += o.place[i] == 1;
            CHECK(ones >= 1, "someone is first");
          }
  }
  /* an idle person never stops the night: it ends 40 s after the computer kid's tree is lit */
  {
    night_out o = run_night(2, 1, 0, CPU_NORMAL, 3, NULL, NULL);
    CHECK(o.reason == 2 && !o.lit[0] && o.lit[1] && o.place[1] == 1 && o.place[0] == 2, "an idle person: the night ends after the grace (reason %d)", o.reason);
  }
  /* determinism: the same seed and the same play give the same night; another seed another */
  {
    int lv = CPU_NORMAL;
    night_out a = run_night(4, 2, 1, lv, 9, as_cpu, &lv), b = run_night(4, 2, 1, lv, 9, as_cpu, &lv), c = run_night(4, 2, 1, lv, 10, as_cpu, &lv);
    CHECK(a.hash == b.hash && a.ticks == b.ticks, "the same night twice: the same hash");
    CONTROL(a.hash != c.hash, "another seed plays another night (the determinism check's control)");
  }
  /* the newcomer: follows the glowing column, late and sometimes wrong, and lights night one's tree before the
   * computer kid's grace runs out; ignoring the glow (the control) does not */
  {
    int ok = 0, ctl = 0;
    for (uint32_t s = 1; s <= 10; s++) {
      newcomer b = { 1, 0, 0, s * 77u }, d = { 0, 0, 0, s * 77u };
      night_out o = run_night(2, 1, 0, CPU_GENTLE, s, newcomer_fn, &b);
      night_out p = run_night(2, 1, 0, CPU_GENTLE, s, newcomer_fn, &d);
      ok += o.lit[0];
      ctl += p.lit[0];
    }
    CHECK(ok >= 9, "the newcomer lights night one's tree in %d of 10 nights", ok);
    CONTROL(ctl <= 3, "a player who ignores the glow lights it in %d of 10 (the newcomer check's control)", ctl);
  }
  printf("%s: %d failures, %d controls caught\n", fails ? "FAIL" : "ok", fails, controls);
  return fails ? 1 : 0;
}
