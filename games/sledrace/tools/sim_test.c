/* sledrace's rules, headless: the hills, the sled physics, the kind catch-up, presents, tricks and determinism. Each
 * part has a control that must fail (printed "CONTROL <what> caught"). tests/sledrace-rules.mjs builds and runs it.
 *   sledrace_test            every test
 *   sledrace_test report     a table of whole races per hill (tuning) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/sim.h"

static int fails = 0, controls = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define CONTROL(cond, ...) do { if (cond) { printf("CONTROL "); printf(__VA_ARGS__); printf(" caught\n"); controls++; } else { printf("FAIL control not caught: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static sim_hill H;

/* a whole race: humans idle (steering help on unless no_help), returns ticks until done or max */
typedef struct {
  int ticks;
  bool done;
  float finish[RACERS];
  int places[RACERS];
  uint32_t hash;
  float best_air[RACERS];
  int presents[RACERS], tricks[RACERS], wobbles[RACERS], snowmen[RACERS];
  float min_s_by_30s;
} race_out;

typedef void (*human_fn)(sim_race *R, int tick, sim_input *in);

static race_out run_race(int hill, int humans, int cpu_level, uint64_t seed, bool no_catchup, bool no_help, human_fn fn, int max_ticks) {
  static sim_race R;
  sim_build_hill(&H, hill);
  sim_race_init(&R, &H, humans, NULL, NULL, cpu_level, seed);
  R.no_catchup = no_catchup;
  R.no_help = no_help;
  sim_race_go(&R);
  race_out o;
  memset(&o, 0, sizeof o);
  int t = 0;
  for (; t < max_ticks && R.state != RACE_DONE; t++) {
    sim_input in[RACERS];
    memset(in, 0, sizeof in);
    if (fn) fn(&R, t, in);
    sim_race_tick(&R, in);
  }
  o.ticks = t;
  o.done = R.state == RACE_DONE;
  o.hash = R.hash;
  for (int i = 0; i < RACERS; i++) {
    o.finish[i] = R.r[i].finished ? R.r[i].finish_time : -1;
    o.places[i] = R.r[i].place;
    o.best_air[i] = R.r[i].best_air;
    o.presents[i] = R.r[i].presents;
    o.tricks[i] = R.r[i].tricks;
    o.wobbles[i] = R.r[i].wobbles;
    o.snowmen[i] = R.r[i].snowmen_hit;
  }
  return o;
}

/* a person who plays like the computer at a level (the help does the rest) */
static int g_q = CPU_NORMAL;
static void human_like_cpu(sim_race *R, int tick, sim_input *in) {
  (void)tick;
  for (int i = 0; i < R->humans; i++) sim_cpu_input(R, i, &in[i], g_q);
}
/* a person pressing tricks at random in the air, and the trick button on the ground */
static void human_masher(sim_race *R, int tick, sim_input *in) {
  for (int i = 0; i < R->humans; i++) {
    in[i].spin = tick % 7 == 0;
    in[i].flip = tick % 11 == 0;
  }
}
/* a person holding the stick hard right the whole race */
static void human_right(sim_race *R, int tick, sim_input *in) {
  (void)tick;
  for (int i = 0; i < R->humans; i++) in[i].steer = 1;
}

/* the newcomer, as the game's bot (src/bot.c) plays from the screen: the arrow toward the good line (the game
 * computes it from the computer's target), seen a third of a second late, a little wrong; g_newcomer_dir -1 steers
 * the wrong way (the control) */
static int g_newcomer_dir = 1;
static float nc_hist[20];
static int nc_head;
static uint32_t nc_rs = 0x2545f491u;
static float nc_rnd(void) { nc_rs ^= nc_rs << 13, nc_rs ^= nc_rs >> 17, nc_rs ^= nc_rs << 5; return (float)(nc_rs >> 8) / 16777216.0f; }
static void human_newcomer(sim_race *R, int tick, sim_input *in) {
  (void)tick;
  sim_input a;
  sim_cpu_input(R, 0, &a, CPU_NORMAL);
  float cue = R->r[0].finished || R->state != RACE_GO ? 0 : fmaxf(-1, fminf(1, (R->r[0].ai_target - R->r[0].d) / 4.0f));
  nc_hist[nc_head] = cue;
  nc_head = (nc_head + 1) % 20;
  float seen = nc_hist[nc_head];
  float steer = seen * (0.8f + 0.4f * nc_rnd()) + (nc_rnd() - 0.5f) * 0.3f;
  if (g_newcomer_dir < 0) steer = -steer * 1.5f;
  in[0].steer = fmaxf(-1, fminf(1, steer));
  in[0].tuck = fabsf(seen) < 0.3f;
  if (R->r[0].air && R->r[0].air_peak > 0.5f && !R->r[0].trick && nc_rnd() < 0.08f) in[0].spin = true;
}

static void report(void) {
  for (int hill = 0; hill < HILLS; hill++)
    for (int lv = 0; lv < 3; lv++) {
      race_out o = run_race(hill, 0, lv, 7, false, false, NULL, 60 * 300);
      printf("%-14s level %d len %.0f done %d t %.1fs |", sim_hill_name(hill), lv, H.len, o.done, o.ticks / 60.0f);
      for (int i = 0; i < RACERS; i++) printf(" %d:%.1f air%.1f p%d tr%d w%d sm%d", o.places[i], o.finish[i], o.best_air[i], o.presents[i], o.tricks[i], o.wobbles[i], o.snowmen[i]);
      printf("\n");
    }
  for (int hill = 0; hill < HILLS; hill++) {
    race_out o = run_race(hill, 1, CPU_NORMAL, 7, false, false, NULL, 60 * 300);
    printf("%-14s idle person: place %d time %.1f (field %.1f..%.1f)\n", sim_hill_name(hill), o.places[0], o.finish[0], o.finish[1], o.finish[5]);
    g_q = CPU_SPEEDY;
    o = run_race(hill, 1, CPU_NORMAL, 7, false, true, human_like_cpu, 60 * 300);
    printf("%-14s skilled person: place %d time %.1f\n", sim_hill_name(hill), o.places[0], o.finish[0]);
  }
}

static void trace(int hill, int humans, int lv) {
  static sim_race R;
  sim_build_hill(&H, hill);
  sim_race_init(&R, &H, humans, NULL, NULL, lv, 7);
  sim_race_go(&R);
  for (int t = 0; t < 60 * 200 && R.state != RACE_DONE; t++) {
    sim_input in[RACERS];
    memset(in, 0, sizeof in);
    sim_race_tick(&R, in);
    if (t % 300 == 0) {
      printf("t%5.1f", t / 60.0);
      for (int i = 0; i < RACERS; i++) printf(" | s%5.0f d%5.1f v%4.1f%s", R.r[i].s, R.r[i].d, R.r[i].v, R.r[i].air ? "A" : " ");
      printf("\n");
    }
  }
}

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "report")) { report(); return 0; }
  if (argc > 3 && !strcmp(argv[1], "ntrace")) {
    static sim_race R;
    g_newcomer_dir = atoi(argv[3]);
    if (argc > 4) nc_rs = (uint32_t)atoi(argv[4]);
    bool quiet = argc > 5;
    sim_build_hill(&H, atoi(argv[2]));
    sim_race_init(&R, &H, 1, NULL, NULL, CPU_NORMAL, 7);
    R.no_help = true;
    sim_race_go(&R);
    for (int t = 0; t < 60 * 200 && !R.r[0].finished; t++) {
      sim_input in[RACERS];
      memset(in, 0, sizeof in);
      human_newcomer(&R, t, in);
      sim_race_tick(&R, in);
      if (R.r[0].finished && argc > 5) printf("seed %s finished %.1f\n", argv[4], R.r[0].finish_time);
      if (quiet && R.r[0].s > 30 && R.r[0].v < 8) { printf("slow at t%.1f s%.1f d%.2f v%.2f vd%.2f air%d\n", t / 60.0, R.r[0].s, R.r[0].d, R.r[0].v, R.r[0].vd, R.r[0].air); quiet = false; }
      if (!quiet && argc <= 5 && t % 120 == 0) printf("t%5.1f s%6.1f d%6.2f w%4.1f v%5.2f vd%6.2f air%d steer%5.2f tgt%6.2f k%7.4f\n", t / 60.0, R.r[0].s, R.r[0].d, sim_width(&H, R.r[0].s), R.r[0].v, R.r[0].vd, R.r[0].air, in[0].steer, R.r[0].ai_target, sim_lerp_at(&H, H.k, R.r[0].s));
    }
    return 0;
  }
  if (argc > 4 && !strcmp(argv[1], "trace")) { trace(atoi(argv[2]), atoi(argv[3]), atoi(argv[4])); return 0; }
  /* the hills: lengths, a falling course, lane widths, features where they belong, nothing beyond the bounds */
  for (int hill = 0; hill < HILLS; hill++) {
    sim_build_hill(&H, hill);
    CHECK(H.len > 900 && H.len < 1500, "%s length %.0f", sim_hill_name(hill), H.len);
    CHECK(H.ramps >= 2 && H.presents >= 20 && H.gates >= 3 && H.snowmen >= 8, "%s features r%d p%d g%d s%d", sim_hill_name(hill), H.ramps, H.presents, H.gates, H.snowmen);
    bool falls = true;
    for (float s = 5; s < H.len; s += 5)
      if (sim_lerp_at(&H, H.y, s) > sim_lerp_at(&H, H.y, s - 5)) falls = false;
    CHECK(falls, "%s: the course climbs somewhere before the finish", sim_hill_name(hill));
    for (int p = 0; p < H.presents; p++) CHECK(fabsf(H.present[p].d) < sim_width(&H, H.present[p].s), "%s present %d off the lane", sim_hill_name(hill), p);
    /* the land next to the course is the course's own snow (props stand on it) */
    float worst = 0;
    for (float s = 0; s < H.len; s += 13)
      for (float d = -6; d <= 6; d += 3) {
        float x, z;
        sim_world(&H, s, d, &x, &z);
        float e = fabsf(sim_ground_height(&H, x, z) - sim_surface(&H, s, d));
        if (e > worst) worst = e;
      }
    CHECK(worst < 0.25f, "%s: the land and the course disagree by %.2f m", sim_hill_name(hill), worst);
  }
  /* control: a lifted land must disagree */
  {
    sim_build_hill(&H, 0);
    float x, z;
    sim_world(&H, 300, 2, &x, &z);
    CONTROL(fabsf(sim_ground_height(&H, x, z) + 0.5f - sim_surface(&H, 300, 2)) > 0.25f, "land lifted by half a metre");
  }
  /* whole computer races finish on every hill at every level, within a sane time */
  for (int hill = 0; hill < HILLS; hill++)
    for (int lv = 0; lv < 3; lv++) {
      race_out o = run_race(hill, 0, lv, 11 + hill, false, false, NULL, 60 * 240);
      CHECK(o.done, "%s level %d: not done in 4 minutes", sim_hill_name(hill), lv);
      for (int i = 0; i < RACERS; i++) CHECK(o.finish[i] > 55 && o.finish[i] < 140, "%s level %d racer %d time %.1f", sim_hill_name(hill), lv, i, o.finish[i]);
      int air = 0;
      for (int i = 0; i < RACERS; i++) air += o.best_air[i] > 0.9f;
      CHECK(air >= 4, "%s: only %d racers got a jump of 0.9 s", sim_hill_name(hill), air);
    }
  /* an idle person finishes every hill (the sled rides by itself, the help steers) and stays in the race */
  for (int hill = 0; hill < HILLS; hill++) {
    race_out o = run_race(hill, 1, CPU_NORMAL, 21, false, false, NULL, 60 * 240);
    CHECK(o.done && o.finish[0] > 0, "%s: an idle person did not finish", sim_hill_name(hill));
    float last_cpu = 0;
    for (int i = 1; i < RACERS; i++) last_cpu = fmaxf(last_cpu, o.finish[i]);
    CHECK(o.finish[0] < last_cpu + 15, "%s: an idle person %.1f s behind the last computer kid", sim_hill_name(hill), o.finish[0] - last_cpu);
  }
  /* a person holding the stick hard over the whole way still finishes (the berms hold every sled on the course) */
  {
    race_out o = run_race(1, 1, CPU_NORMAL, 3, false, false, human_right, 60 * 300);
    CHECK(o.finish[0] > 0, "a sled steered hard right never finished");
  }
  /* the catch-up: with it an idle person ends closer to the field than without; and it never slows a person in front */
  {
    race_out a = run_race(0, 1, CPU_SPEEDY, 5, false, false, NULL, 60 * 240), b = run_race(0, 1, CPU_SPEEDY, 5, true, false, NULL, 60 * 240);
    float wa = a.finish[0] - a.finish[1], wb = b.finish[0] - b.finish[1];
    CHECK(wa < wb, "the catch-up does not help: %.1f s behind with it, %.1f without", wa, wb);
    CONTROL(!(wb < wa), "the catch-up's control (switched off) is not closer");
  }
  {
    static sim_race R;
    sim_build_hill(&H, 0);
    sim_race_init(&R, &H, 1, NULL, NULL, CPU_NORMAL, 1);
    sim_race_go(&R);
    R.r[0].s = 400; /* far in front */
    CHECK(sim_tailwind(&R, 0) == 0, "the leader has a tailwind");
    CONTROL(sim_tailwind(&R, 1) > 0.9f, "a racer 400 m back has no tailwind");
  }
  /* presents: a skilled person takes presents and gets faster for them */
  {
    g_q = CPU_SPEEDY;
    race_out o = run_race(0, 1, CPU_NORMAL, 9, false, false, human_like_cpu, 60 * 240);
    CHECK(o.presents[0] >= 6, "a skilled person took %d presents", o.presents[0]);
  }
  /* tricks: mashing the trick buttons never crashes out, and lands at least some */
  {
    race_out o = run_race(2, 1, CPU_NORMAL, 4, false, false, human_masher, 60 * 300);
    CHECK(o.finish[0] > 0, "a trick masher did not finish");
    CHECK(o.tricks[0] >= 2, "a trick masher landed %d tricks", o.tricks[0]);
  }
  /* determinism: the same seed is the same race; another seed another */
  {
    race_out a = run_race(1, 2, CPU_NORMAL, 77, false, false, human_masher, 60 * 200), b = run_race(1, 2, CPU_NORMAL, 77, false, false, human_masher, 60 * 200);
    CHECK(a.hash == b.hash, "the same race twice differs");
    race_out c = run_race(1, 2, CPU_NORMAL, 78, false, false, human_masher, 60 * 200);
    CONTROL(c.hash != a.hash, "another seed gives another race");
  }
  /* the idle person without help: the sled still goes (it is a hill) */
  {
    race_out o = run_race(0, 1, CPU_NORMAL, 2, false, true, NULL, 60 * 300);
    CHECK(o.finish[0] > 0, "an idle person with no help never finished");
  }
  /* the newcomer finishes from the cues close to the field, hitting few snowmen; steering against them does worse */
  for (int hill = 0; hill < HILLS; hill++) {
    static sim_race R2;
    float gap[2];
    int hit[2];
    for (int c = 0; c < 2; c++) {
      g_newcomer_dir = c ? -1 : 1;
      memset(nc_hist, 0, sizeof nc_hist), nc_head = 0;
      race_out o = run_race(hill, 1, CPU_NORMAL, 7, false, true, human_newcomer, 60 * 300);
      float slow = 0;
      for (int i = 1; i < RACERS; i++) slow = o.finish[i] < 0 ? 1e9f : fmaxf(slow, o.finish[i]); /* a computer kid still on the hill is behind */
      gap[c] = o.finish[0] - slow, hit[c] = o.snowmen[0];
      if (getenv("NC_DEBUG")) { for (int i = 0; i < RACERS; i++) printf(" %.1f", o.finish[i]); printf(" (rs %u)\n", nc_rs); }
      (void)R2;
    }
    printf("%s newcomer: %.1f s after the last computer kid, %d snowmen; the wrong way: %.1f s, %d snowmen\n", sim_hill_name(hill), gap[0], hit[0], gap[1], hit[1]);
    CHECK(gap[0] <= 2.0f && hit[0] <= 2, "%s: the newcomer is %.1f s behind the field with %d snowmen", sim_hill_name(hill), gap[0], hit[0]);
    CONTROL(gap[1] > 2.0f || hit[1] > 2, "%s: steering against the cues", sim_hill_name(hill));
  }
  printf("%s: %d failures, %d controls caught\n", fails ? "FAIL" : "ok", fails, controls);
  return fails ? 1 : 0;
}
