/* sleigh's rules headless (src/sim.c): every street with CPU seats at 1..4 players, the outcomes a present can have on
 * hand-placed drops, the aim helper, the bumps that only wobble, determinism, stars and medals. Each check prints ok;
 * each control (a case that must fail the same check) prints "CONTROL <what> caught". Exit 1 on any failure.
 * tests/sleigh-rules.mjs builds and runs it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/sim.h"

static int fails, controls;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define CONTROL(c, what) do { if (!(c)) { fails++; printf("FAIL control did not fail: %s\n", what); } else { controls++; printf("CONTROL %s caught\n", what); } } while (0)

static sl_world W;

/* a whole street with CPU seats; returns the ticks it took */
static int run_cpu(sl_world *w, int street, int players, uint32_t seed, int level, int help, int idle_mask) {
  sl_start(w, street, players, seed, 0, help);
  for (int p = 0; p < players; p++) w->sleighs[p].cpu = 1, w->sleighs[p].cpu_level = level;
  int t = 0;
  while (!(w->done && w->ticks - w->done_tick > 120) && t < 60 * 400) {
    sl_input in[SL_MAXP] = { 0 };
    for (int p = 0; p < players; p++)
      if (!(idle_mask >> p & 1)) in[p] = sl_cpu(w, p);
    sl_tick(w, in);
    t++;
  }
  return t;
}

/* drop one present from sleigh 0 placed so it falls from (x, y) moving with the street, and run until it lands */
static int drop_at(sl_world *w, float world_x, float y, int help) {
  w->help = help;
  sl_sleigh *s = &w->sleighs[0];
  w->scroll = world_x;
  s->sx = 0.4f, s->sy = y - 0.3f, s->vx = 0, s->vy = 0;
  s->cooldown = 0, s->hold = 0, s->wobble = 0;
  int before[7] = { s->chimneys, s->stockings, s->doorsteps, 0, 0, 0, 0 };
  sl_input in[SL_MAXP] = { { 0, 0, 1 } };
  float speed = w->speed;
  w->speed = 0; /* the street stands still for a hand-placed drop: the present falls straight */
  sl_tick(w, in);
  in[0].drop = 0;
  int n = 0;
  int outcome = -1;
  while (n++ < 400) {
    w->nevents = 0;
    sl_tick(w, in);
    for (int i = 0; i < w->nevents; i++) {
      int k = w->events[i].kind;
      if (k == EV_CHIMNEY || k == EV_STOCKING || k == EV_DOOR || k == EV_POOF) outcome = k;
    }
    if (outcome >= 0) break;
  }
  w->speed = speed;
  (void)before;
  return outcome;
}

int main(void) {
  /* 1. every street, every player count, CPU seats at each level: the street ends, most houses get a present */
  for (int street = 0; street < SL_STREETS; street++)
    for (int players = 1; players <= 4; players++) {
      int level = (street + players) % 3;
      int t = run_cpu(&W, street, players, 7 + street, level, 2, 0);
      CHECK(W.done, "street %d players %d: never ended", street, players);
      CHECK(W.lit * 2 >= W.nhouses, "street %d players %d level %d: only %d of %d houses lit", street, players, level, W.lit, W.nhouses);
      int dropped = 0;
      for (int p = 0; p < players; p++) dropped += W.sleighs[p].dropped;
      printf("street %d (%s) players: %d level %d: %d/%d houses lit, %d by chimney, score %d, %d presents, %.0f s\n", street, SL_STREET_NAME[street],
             players, level, W.lit, W.nhouses, W.chimney_houses, W.team_score, dropped, t / 60.0);
      CHECK(t / 60.0 > 40 && t / 60.0 < 150, "street %d: %.0f s long", street, t / 60.0);
    }
  /* control: CPUs that never drop light nothing */
  run_cpu(&W, 0, 2, 7, 2, 2, 3);
  CONTROL(W.lit * 2 < W.nhouses, "idle seats light half the street");

  /* 2. outcomes of hand-placed drops (street 0, the first house) */
  sl_start(&W, 0, 1, 3, 0, 0);
  const sl_house *h = &W.houses[0];
  const sl_house_dims *m = &SL_DIMS[h->kind];
  float cx = h->x + m->chim_dx;
  CHECK(drop_at(&W, cx, 15, 0) == EV_CHIMNEY, "a drop straight over the chimney goes down it");
  CHECK(W.houses[0].delivered, "a chimney present lights the house");
  CHECK(drop_at(&W, h->x - m->half_w + 0.6f, 15, 0) == EV_DOOR, "a drop on the roof slides off onto the doorstep");
  CHECK(drop_at(&W, cx + 1.5f, 15, 0) != EV_CHIMNEY, "1.5 m off the chimney with no help misses the flue");
  CONTROL(drop_at(&W, cx + 1.5f, 15, 0) != EV_CHIMNEY && drop_at(&W, cx + 1.5f, 15, 2) == EV_CHIMNEY, "big help curves a 1.5 m miss into the chimney");
  /* the street between yards: a poof, and the streak resets */
  float gap = 0;
  for (int i = 0; i + 1 < W.nhouses && !gap; i++) {
    float a = W.houses[i].x + SL_DIMS[W.houses[i].kind].yard, b = W.houses[i + 1].x - SL_DIMS[W.houses[i + 1].kind].yard;
    bool stock = false;
    for (int k = 0; k < W.nstockings; k++) if (W.stockings[k].x > a && W.stockings[k].x < b) stock = true;
    if (b - a > 0.6f && !stock) gap = (a + b) / 2;
  }
  CHECK(gap > 0, "street 0 has a gap between yards");
  CHECK(drop_at(&W, gap, 15, 0) == EV_POOF, "a present between yards lands in the street (poof)");
  CHECK(W.team_streak == 0, "a poof resets the streak");
  /* stockings catch in mid air */
  sl_start(&W, 1, 1, 3, 0, 0);
  CHECK(W.nstockings > 0, "street 1 has stocking lines");
  CHECK(drop_at(&W, W.stockings[0].x, 15, 0) == EV_STOCKING, "a drop over a stocking fills it");
  CHECK(drop_at(&W, W.stockings[0].x, 15, 0) != EV_STOCKING, "a filled stocking takes no more");

  /* 3. determinism: the same seed, the same street, the same hash; another seed, another street */
  run_cpu(&W, 3, 4, 11, 1, 2, 0);
  uint32_t a = W.hash;
  run_cpu(&W, 3, 4, 11, 1, 2, 0);
  CHECK(a == W.hash, "same seed, same hash");
  run_cpu(&W, 3, 4, 12, 1, 2, 0);
  CONTROL(a != W.hash, "another seed gives another hash");

  /* 4. bumps never end anything: a sleigh parked in a flock of geese wobbles and keeps flying */
  sl_start(&W, 3, 1, 5, 0, 2);
  int bumps = 0;
  for (int t = 0; t < 60 * 200 && !W.done; t++) {
    sl_input in[SL_MAXP] = { 0 };
    for (int i = 0; i < W.ngeese; i++)
      if (W.geese[i].active) { float dy = W.geese[i].y - (W.sleighs[0].sy + 1); in[0].my = dy > 0.3f ? 1 : dy < -0.3f ? -1 : 0; break; }
    sl_tick(&W, in);
    for (int i = 0; i < W.nevents; i++) if (W.events[i].kind == EV_BUMP_GOOSE) bumps++;
  }
  CHECK(bumps > 0, "flying into geese bumps (%d)", bumps);
  CHECK(W.done && W.sleighs[0].active, "after %d bumps the street still ends with the sleigh flying", bumps);

  /* 5. stars and medals */
  run_cpu(&W, 0, 2, 9, 2, 2, 0);
  int st = sl_stars(&W);
  CHECK(st >= 1 && st <= 3, "stars %d in 1..3", st);
  sl_start(&W, 0, 3, 1, 1, 2);
  W.done = 1;
  W.lit = W.nhouses, W.chimney_houses = W.nhouses;
  CHECK(sl_stars(&W) == 3, "every house, all by chimney: three stars");
  W.lit = W.nhouses / 2;
  CONTROL(sl_stars(&W) < 3, "half the houses is not three stars");
  W.sleighs[0].chimneys = 9, W.sleighs[1].stockings = 3, W.sleighs[2].stars = 2;
  int md[SL_MAXP];
  sl_medals(&W, md);
  CHECK(md[0] >= 0 && md[1] >= 0 && md[2] >= 0, "every player gets a medal");
  CHECK(md[0] != md[1] && md[1] != md[2] && md[0] != md[2], "three players, three different medals");
  CHECK(md[0] == 0 && md[1] == 1 && md[2] == 3, "each gets what they did best (%d %d %d)", md[0], md[1], md[2]);
  memset(W.sleighs, 0, sizeof W.sleighs);
  sl_medals(&W, md);
  CHECK(md[0] >= 0 && md[1] >= 0 && md[2] >= 0, "every player gets a medal even with nothing done");

  printf("%s: %d failures, %d controls caught\n", fails ? "FAIL" : "ok", fails, controls);
  return fails ? 1 : 0;
}
