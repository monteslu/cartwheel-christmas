/* workshop's rules, headless (tests/workshop-rules.mjs builds and runs it): the nights' layouts, belts that carry and
 * queue and turn round, chutes that jam and are banged loose, the paint shop that moves, a toy's whole road from the
 * chute to the sleigh, orders and stars, whole nights of computer elves at every level and team size, elves that
 * spread out instead of bunching, determinism;
 * each part with a control that must fail.
 *
 *   workshop_test
 * Prints "ok ..." per check and "CONTROL <name> caught" per control; exits 1 on the first failure. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"

#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); exit(1); } } while (0)
#define CONTROL(name, caught) do { if (!(caught)) { printf("FAIL control %s was not caught\n", name); exit(1); } printf("CONTROL %s caught\n", name); } while (0)

#define NIGHT_CHUTES(n) ((n) == 2 ? 2 : 1)
#define NIGHT_TICKS (150 * TICK_HZ)

typedef struct night_stats {
  int ended, score, stars, filled, extras, ticks;
  int drops, built, painted, wrapped, delivered, jams, unjams, flips, shop_moves, hammer, folds, bangs;
  int in_solid, out_of_room, nopes;
  int longest_still; /* the most ticks a computer elf stood still holding a toy (a jam of elves) */
  int belt_reverse;     /* a toy on a flipped belt moved toward its first cell */
  int min_gap_milli;    /* the closest two toys on one belt came (mm) */
  int award_ok;
  int play_ticks, crowd_ticks; /* ticks of play; of them, ticks with three elves or more within 1.5 m of one (a bunch) */
  uint32_t hash;
  int per_elf_delivered[MAXP];
} night_stats;

static night_stats play(int night, uint32_t seed, int players, const int level[MAXP], bool no_hammer, int ticks) {
  static sim S;
  sim_init(&S, night, players, seed, ticks);
  S.no_hammer = no_hammer;
  cpu_mem mem[MAXP];
  for (int i = 0; i < players; i++) cpu_reset(&mem[i], i, seed);
  night_stats r;
  memset(&r, 0, sizeof r);
  r.min_gap_milli = 1 << 30;
  float last_s[MAXI];
  float px[MAXP] = { 0 }, pz[MAXP] = { 0 };
  int still_t[MAXP] = { 0 };
  for (int t = 0; t < COUNT_TICKS + ticks + 20 && S.state != ST_END; t++) {
    ws_input in[MAXP];
    memset(in, 0, sizeof in);
    for (int i = 0; i < players; i++)
      if (level[i] >= 0) in[i] = cpu_think(&S, i, level[i], &mem[i]);
    for (int i = 0; i < players; i++) if (level[i] >= 0) in[i].prefer1 = (int16_t)(mem[i].goal_cell + 1);
    for (int i = 0; i < MAXI; i++) last_s[i] = S.t[i].live && S.t[i].at == AT_BELT ? S.t[i].s : -99;
    sim_step(&S, in);
    if (getenv("WS_TRACE") && t % 30 == 0 && t < atoi(getenv("WS_TRACE")))
      for (int i = 0; i < players; i++)
        printf("t%d e%d at %.2f,%.2f hold %d tgt %d act %d goal %d gact %d in %.2f,%.2f g%d w%d toys %d\n", t, i, S.e[i].x, S.e[i].z, S.e[i].hold, S.e[i].target, S.e[i].target_act, mem[i].goal_cell, mem[i].goal_act, in[i].mx, in[i].mz, in[i].grab, in[i].work, S.serial);
    for (int i = 0; i < players; i++) {
      bool still = level[i] >= 0 && S.state == ST_PLAY && S.e[i].hold >= 0 && fabsf(S.e[i].x - px[i]) < 0.02f && fabsf(S.e[i].z - pz[i]) < 0.02f && S.e[i].work_t == 0;
      still_t[i] = still ? still_t[i] + 1 : 0;
      if (still_t[i] > r.longest_still) r.longest_still = still_t[i];
      px[i] = S.e[i].x, pz[i] = S.e[i].z;
    }
    if (S.state == ST_PLAY) {
      r.play_ticks++;
      bool bunch = false;
      for (int i = 0; i < players && !bunch; i++) {
        int near = 0;
        for (int j = 0; j < players; j++)
          if (j != i && hypotf(S.e[j].x - S.e[i].x, S.e[j].z - S.e[i].z) < 1.5f) near++;
        bunch = near >= 2;
      }
      r.crowd_ticks += bunch;
    }
    for (int i = 0; i < players; i++) {
      int c = sim_cell_at(S.e[i].x, S.e[i].z);
      if (c < 0) r.out_of_room++;
      else if (sim_solid(&S, c)) r.in_solid++;
    }
    for (int i = 0; i < MAXI; i++) {
      const toy *y = &S.t[i];
      if (!y->live || y->at != AT_BELT || last_s[i] < -50) continue;
      if (S.b[(int)y->who].flipped && y->s < last_s[i] - 1e-4f) r.belt_reverse++;
      for (int j = i + 1; j < MAXI; j++)
        if (S.t[j].live && S.t[j].at == AT_BELT && S.t[j].who == y->who) {
          int g = (int)(fabsf(S.t[j].s - y->s) * 1000);
          if (g < r.min_gap_milli) r.min_gap_milli = g;
        }
    }
    for (int e = 0; e < S.ev_n; e++) {
      const ws_event *v = &S.ev[e];
      switch (v->kind) {
      case EV_DROP: r.drops++; break;
      case EV_BUILT: r.built++; break;
      case EV_PAINTED: r.painted++; break;
      case EV_WRAPPED: r.wrapped++; break;
      case EV_DELIVER: r.delivered++; if (v->a < MAXP) r.per_elf_delivered[v->a]++; break;
      case EV_JAM: r.jams++; break;
      case EV_UNJAM: r.unjams++; break;
      case EV_FLIP: r.flips++; break;
      case EV_SHOP_MOVE: if (!v->b) r.shop_moves++; break;
      case EV_HAMMER: r.hammer++; break;
      case EV_FOLD: r.folds++; break;
      case EV_BANG: r.bangs++; break;
      case EV_NOPE: r.nopes++; break;
      }
    }
    r.ticks = t + 1;
  }
  r.ended = S.state == ST_END;
  r.score = S.score, r.stars = S.stars, r.filled = S.filled, r.extras = S.extras, r.hash = S.hash;
  r.award_ok = 1;
  for (int i = 0; i < players; i++)
    if (S.award[i] < 0 || S.award[i] >= AWARD_KINDS) r.award_ok = 0;
  return r;
}

static void check_maps(void) {
  for (int n = 0; n < NIGHTS; n++) {
    static sim S;
    sim_init(&S, n, 4, 1, NIGHT_TICKS);
    int benches = 0, wraps = 0;
    for (int c = 0; c < GW * GH; c++) benches += S.cell[c] == C_BENCH, wraps += S.cell[c] == C_WRAP;
    CHECK(S.nbelts >= 1 && S.nchutes >= 1 && S.nbooths >= NIGHT[n].colors && S.nsleigh >= 3 && benches >= 2 && wraps >= 2,
          "night %d: %d belts %d chutes %d booths %d sleigh cells %d benches %d wrap tables", n, S.nbelts, S.nchutes, S.nbooths, S.nsleigh, benches, wraps);
    for (int k = 0; k < S.nchutes; k++) CHECK(S.ch[k].belt >= 0 && S.b[S.ch[k].belt].n >= 3, "night %d: chute %d drops on no belt", n, k);
    for (int i = 0; i < 4; i++) CHECK(!sim_solid(&S, sim_cell_at(S.e[i].x, S.e[i].z)), "night %d: elf %d starts in a solid cell", n, i);
    /* every bench, wrap table, booth, sleigh cell and chute box can be reached from the start */
    int stand, next;
    for (int c = 0; c < GW * GH; c++) {
      int k = S.cell[c];
      if (k == C_BENCH || k == C_WRAP || k == C_SLEIGH || k == C_CHUTE_BOX || (k == C_RAIL && sim_booth_at(&S, c) >= 0)) {
        stand = cpu_path(&S, sim_cell_at(S.e[0].x, S.e[0].z), c, &next);
        CHECK(stand >= 0, "night %d: cell %d,%d (kind %d) cannot be reached", n, c % GW, c / GW, k);
      }
    }
    for (int b = 0; b < S.nbelts; b++)
      for (int k = 0; k < S.b[b].n; k++) {
        stand = cpu_path(&S, sim_cell_at(S.e[0].x, S.e[0].z), S.b[b].cell[k], &next);
        if (k == S.b[b].n - 1 || k == 0) CHECK(stand >= 0, "night %d: belt %d's end cannot be reached", n, b);
      }
  }
  printf("ok   the three nights' layouts: belts, chutes, booths, benches, wrap tables and the sleigh, every station reachable\n");
}

int main(void) {
  check_maps();
  const int NORMAL4[MAXP] = { 1, 1, 1, 1 }, NORMAL1[MAXP] = { 1, -1, -1, -1 }, EASY2[MAXP] = { 0, 0, -1, -1 }, HARD4[MAXP] = { 2, 2, 2, 2 };
  const int IDLE[MAXP] = { -1, -1, -1, -1 };
  /* whole nights: every night, one to four computer elves */
  for (int n = 0; n < NIGHTS; n++) {
    struct { const char *name; int players; const int *lv; int min_stars; } T[] = {
      { "1 normal", 1, NORMAL1, 1 }, { "2 easy", 2, EASY2, 1 }, { "4 normal", 4, NORMAL4, 2 }, { "4 hard", 4, HARD4, 2 },
    };
    for (int k = 0; k < 4; k++) {
      int lo = 99, hi = 0, sum = 0;
      for (uint32_t seed = 1; seed <= 8; seed++) {
        night_stats r = play(n, seed * 31 + (uint32_t)n, T[k].players, T[k].lv, false, NIGHT_TICKS);
        CHECK(r.ended, "night %d %s seed %u: never ended", n, T[k].name, seed);
        CHECK(!r.in_solid && !r.out_of_room, "night %d %s seed %u: an elf in a solid cell %d ticks, outside %d", n, T[k].name, seed, r.in_solid, r.out_of_room);
        CHECK(r.stars >= T[k].min_stars, "night %d %s seed %u: %d stars (score %d, %d filled, %d extras), want %d", n, T[k].name, seed, r.stars, r.score, r.filled, r.extras, T[k].min_stars);
        CHECK(r.longest_still < 25 * TICK_HZ, "night %d %s seed %u: a computer elf stood still holding a toy for %d s (elves jammed)", n, T[k].name, seed, r.longest_still / TICK_HZ);
        CHECK(r.award_ok, "night %d %s: an elf without an award", n, T[k].name);
        CHECK(r.min_gap_milli >= (int)(BELT_GAP * 1000) - 2 || r.min_gap_milli == 1 << 30, "night %d: two toys %d mm apart on a belt", n, r.min_gap_milli);
        if (NIGHT[n].jam_max) CHECK(r.jams >= 1 && r.unjams >= r.jams - NIGHT_CHUTES(n), "night %d %s: %d jams, %d banged loose", n, T[k].name, r.jams, r.unjams);
        if (NIGHT[n].flip_ticks) CHECK(r.flips >= 3, "night %d: %d belt flips", n, r.flips);
        if (NIGHT[n].shop_ticks) CHECK(r.shop_moves >= 2, "night %d: the paint shop moved %d times", n, r.shop_moves);
        if (r.stars < lo) lo = r.stars;
        if (r.stars > hi) hi = r.stars;
        sum += r.score;
        if (seed == 1)
          printf("     night %d %-8s score %3d stars %d: %d filled %d extras, %d drops %d built %d painted %d wrapped, %d jams %d flips %d moves, %d nopes\n",
                 n + 1, T[k].name, r.score, r.stars, r.filled, r.extras, r.drops, r.built, r.painted, r.wrapped, r.jams, r.flips, r.shop_moves, r.nopes);
      }
      printf("ok   night %d, %s: every night ends, stars %d to %d (mean score %d)\n", n + 1, T[k].name, lo, hi, sum / 8);
    }
  }
  /* a toy's whole road happens: belt -> hammer -> paint -> wrap -> sleigh, each step counted */
  {
    night_stats r = play(0, 7, 2, NORMAL4, false, NIGHT_TICKS);
    CHECK(r.drops > 0 && r.hammer >= HAMMER_HITS && r.built > 0 && r.painted > 0 && r.folds >= WRAP_FOLDS && r.wrapped > 0 && r.delivered > 0,
          "the toy road: %d drops %d hits %d built %d painted %d folds %d wrapped %d delivered", r.drops, r.hammer, r.built, r.painted, r.folds, r.wrapped, r.delivered);
    printf("ok   a toy's road: %d trays dropped, %d hammer hits built %d, %d painted, %d folds wrapped %d, %d in the sleigh\n", r.drops, r.hammer, r.built, r.painted, r.folds, r.wrapped, r.delivered);
    night_stats c = play(0, 7, 2, NORMAL4, true, NIGHT_TICKS);
    CONTROL("benches that never build (no toy reaches the sleigh)", c.delivered == 0 && c.built == 0);
  }
  /* belts turn round: toys on a flipped belt ride toward its other end */
  {
    night_stats r = play(1, 3, 1, IDLE, false, 90 * TICK_HZ);
    CHECK(r.flips >= 2 && r.belt_reverse > 0, "night 2 with nobody working: %d flips, %d ticks of a toy riding back", r.flips, r.belt_reverse);
    printf("ok   belts turn round: %d flips in 90 s, toys ride back the other way (%d toy-ticks)\n", r.flips, r.belt_reverse);
    night_stats c = play(0, 3, 1, IDLE, false, 90 * TICK_HZ);
    CONTROL("night 1's belts never turn", c.flips == 0 && c.belt_reverse == 0);
  }
  /* a jammed chute drops nothing until banged loose */
  {
    night_stats idle = play(1, 5, 1, IDLE, false, 120 * TICK_HZ);
    night_stats busy = play(1, 5, 2, NORMAL4, false, 120 * TICK_HZ);
    CHECK(idle.jams >= 1 && idle.unjams == 0, "a jam with nobody to bang it: %d jams %d unjams", idle.jams, idle.unjams);
    CHECK(busy.unjams >= 1, "computer elves never banged a jam loose (%d jams)", busy.jams);
    printf("ok   jams: a jammed chute stays jammed until an elf bangs it (%d banged loose by two computer elves)\n", busy.unjams);
  }
  /* nobody working delivers nothing: the stars are earned */
  {
    night_stats c = play(0, 9, 4, IDLE, false, NIGHT_TICKS);
    CONTROL("four idle elves (no stars)", c.ended && c.stars == 0 && c.delivered == 0);
  }
  /* determinism: the same seed twice is the same night; another seed is another */
  {
    night_stats a = play(2, 42, 4, NORMAL4, false, NIGHT_TICKS), b = play(2, 42, 4, NORMAL4, false, NIGHT_TICKS);
    CHECK(a.hash == b.hash && a.score == b.score, "the same night twice: hash %08x %08x", a.hash, b.hash);
    night_stats c = play(2, 43, 4, NORMAL4, false, NIGHT_TICKS);
    printf("ok   determinism: night 3 twice, hash %08x both times\n", a.hash);
    CONTROL("another seed (another night)", c.hash != a.hash);
  }
  /* the computer elves spread out: four of them seldom stand three in a bunch (within 1.5 m of one), on every night;
   * the control is the same nights with elves that never spread out (no cost for a crowded place, idle elves stay put) */
  {
    const int N4[MAXP] = { 1, 1, 1, 1 }, H4[MAXP] = { 2, 2, 2, 2 };
    bool worse = true;
    for (int n = 0; n < NIGHTS; n++) {
      long ct[2] = { 0, 0 }, pt[2] = { 0, 0 };
      for (int ctl = 0; ctl < 2; ctl++) {
        cpu_no_spread = ctl;
        for (uint32_t seed = 1; seed <= 8; seed++) {
          night_stats r = play(n, seed * 31 + (uint32_t)n, 4, seed & 1 ? N4 : H4, false, NIGHT_TICKS);
          ct[ctl] += r.crowd_ticks, pt[ctl] += r.play_ticks;
        }
      }
      cpu_no_spread = false;
      double on = 100.0 * ct[0] / pt[0], off = 100.0 * ct[1] / pt[1];
      CHECK(on < 11.0, "night %d: four computer elves bunched %.1f%% of the night (want under 11%%)", n + 1, on);
      printf("ok   night %d: four computer elves bunched %.1f%% of the night (%.1f%% without spreading out)\n", n + 1, on, off);
      worse = worse && off > on;
    }
    CONTROL("elves that never spread out bunch more on every night", worse);
  }
  /* more elves make more toys */
  {
    int one = 0, four = 0;
    for (uint32_t seed = 1; seed <= 4; seed++) one += play(0, seed, 1, NORMAL1, false, NIGHT_TICKS).score, four += play(0, seed, 4, NORMAL4, false, NIGHT_TICKS).score;
    CHECK(four > one * 3 / 2, "four elves scored %d, one %d", four, one);
    printf("ok   teamwork: four computer elves score %d to one's %d over four nights\n", four, one);
  }
  return 0;
}
