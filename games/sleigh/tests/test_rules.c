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

static void run_mixed2(sl_world *w, int street, uint32_t seed, int idle, int as_cpu) {
  sl_start(w, street, 2, seed, 0, 2);
  w->sleighs[0].cpu = as_cpu, w->sleighs[0].cpu_level = 2;
  w->sleighs[1].cpu = 1, w->sleighs[1].cpu_level = 1;
  int t = 0;
  while (!(w->done && w->ticks - w->done_tick > 120) && t < 60 * 400) {
    sl_input in[SL_MAXP] = { 0 };
    in[0] = sl_cpu(w, 0);
    if (idle) in[0].drop = 0;
    in[1] = sl_cpu(w, 1);
    sl_tick(w, in);
    t++;
  }
}

/* drop one present from sleigh 0 placed so it falls from (x, y) moving with the street, and run until it lands */
static int drop_at(sl_world *w, float world_x, float y, int help) {
  w->help = help;
  sl_sleigh *s = &w->sleighs[0];
  w->scroll = world_x;
  s->sx = -SL_DROP_DX, s->sy = y - SL_DROP_DY, s->vx = 0, s->vy = 0;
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

/* street with sleigh 0 a person (cpu 0) flown by the helper logic at Hard (idle: never presses), sleigh 1 a Normal helper;
 * as_cpu: sleigh 0 counts as a helper too (the control) */
static void run_mixed(sl_world *w, int street, uint32_t seed, int idle) { run_mixed2(w, street, seed, idle, 0); }
static int person_share(sl_world *w, int street, int as_cpu, int *lit) {
  run_mixed2(w, street, 21 + (uint32_t)street, 0, as_cpu);
  int mine = 0;
  for (int i = 0; i < w->nhouses; i++) mine += w->houses[i].by == 0;
  *lit += w->lit;
  return mine;
}
/* the most two whole drawn sleighs (reindeer and all) overlap on screen (m2), the room kept between them included */
static float worst_overlap(const sl_world *w) {
  float worst = 0;
  for (int p = 0; p < w->players; p++)
    for (int q = p + 1; q < w->players; q++) {
      const sl_sleigh *a = &w->sleighs[p], *b = &w->sleighs[q];
      float ox = SL_DRAW_X1 - SL_DRAW_X0 + SL_APART_X - fabsf(a->sx - b->sx), oy = SL_DRAW_Y1 - SL_DRAW_Y0 + SL_APART_Y - fabsf(a->sy - b->sy);
      if (ox > 1e-3f && oy > 1e-3f && ox * oy > worst) worst = ox * oy;
    }
  return worst;
}
/* four seats pressing the pad at random (each holds a direction for a while, as a child does, often straight into
 * another sleigh): the ticks on which two drawn sleighs overlap */
static int random_flock(sl_world *w, uint32_t seed, int ticks) {
  sl_start(w, 3, 4, seed, 0, 2);
  uint32_t r = seed * 2654435761u + 1;
  sl_input in[SL_MAXP] = { 0 };
  int bad = 0;
  for (int t = 0; t < ticks; t++) {
    for (int p = 0; p < 4; p++)
      if (t % (20 + p * 7) == 0) {
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        in[p].mx = (float)((int)(r % 3) - 1), in[p].my = (float)((int)((r >> 4) % 3) - 1);
        /* now and then everyone heads for the same spot */
        if ((r >> 8) % 4 == 0) in[p].mx = w->sleighs[p].sx > -3 ? -1.0f : 1.0f, in[p].my = w->sleighs[p].sy > 12 ? -1.0f : 1.0f;
      }
    sl_tick(w, in);
    if (worst_overlap(w) > 0) bad++;
  }
  return bad;
}

/* A child's press over the gold marker: on every street, a sleigh held at one spot (three heights, two places along the
 * band), and each time its marker turns gold the child presses `delay` ticks later. Counts the drops and how many
 * went down a chimney or into a stocking (*roof: how many landed on a roof instead). */
static int gold_drops(int help, int delay, int *presses, int *roof) {
  static const float HY[3] = { SL_Y_MIN + 0.3f, 12.5f, SL_Y_MAX - 0.3f }, HX[2] = { -8.0f, -3.0f };
  int hits = 0;
  *presses = 0, *roof = 0;
  for (int street = 0; street < SL_STREETS; street++)
    for (int a = 0; a < 3; a++)
      for (int b = 0; b < 2; b++) {
        sl_start(&W, street, 1, 5 + (uint32_t)street, 0, help);
        sl_sleigh *s = &W.sleighs[0];
        s->sx = HX[b], s->sy = HY[a];
        int was_on = 0, wait = -1;
        while (!W.done) {
          sl_input in[SL_MAXP] = { 0 };
          in[0].mx = (HX[b] - s->sx) * 0.6f, in[0].my = (HY[a] - s->sy) * 0.6f;
          if (wait == 0) in[0].drop = 1;
          if (wait >= 0) wait--;
          sl_tick(&W, in);
          for (int i = 0; i < W.nevents; i++) {
            int k = W.events[i].kind;
            if (k == EV_DROP) (*presses)++; /* a press in the cooldown after another drops nothing */
            if (k == EV_CHIMNEY || k == EV_STOCKING) hits++;
            if (k == EV_ROOF) (*roof)++;
          }
          int on = s->mark_kind == PS_CHIMNEY || s->mark_kind == PS_STOCKING;
          if (on && !was_on && wait < 0) wait = delay;
          was_on = on;
        }
      }
  return hits;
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
      if (W.geese[i].active) { float dy = W.geese[i].y - (W.sleighs[0].sy + (SL_BOX_Y0 + SL_BOX_Y1) * 0.5f); in[0].my = dy > 0.3f ? 1 : dy < -0.3f ? -1 : 0; break; }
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

  /* 6. helpers leave the houses to people: a person (flown here by the helper logic, as a child who aims well) with a
   * Normal helper beside them on Big help lights most houses themselves; the helper only takes what passes them by */
  int mine = 0, all = 0, mine_c = 0, all_c = 0;
  for (int street = 0; street < 3; street++) {
    mine += person_share(&W, street, 0, &all);
    mine_c += person_share(&W, street, 1, &all_c);
  }
  printf("a person beside a helper lit %d of %d houses lit (as helpers alone: %d of %d)\n", mine, all, mine_c, all_c);
  CHECK(mine * 4 >= all * 3, "a person beside a helper lights three quarters of the lit houses (%d of %d)", mine, all);
  CONTROL(mine_c * 4 < all_c * 3, "two helpers share the houses (the person-first rule is what leaves them to people)");
  /* a person who never drops: the helper mops up the street */
  run_mixed(&W, 0, 7, 1);
  CHECK(W.lit * 2 >= W.nhouses, "a helper beside an idle person lights half the street (%d of %d)", W.lit, W.nhouses);

  /* 7. sleighs ease apart: four started on one spot end up side by side, not on top of each other */
  sl_start(&W, 0, 4, 3, 0, 2);
  for (int p = 0; p < 4; p++) W.sleighs[p].sx = -2, W.sleighs[p].sy = 12.5f;
  float before = worst_overlap(&W);
  for (int t = 0; t < 240; t++) { sl_input in[SL_MAXP] = { 0 }; sl_tick(&W, in); }
  float after = worst_overlap(&W);
  printf("four sleighs on one spot: overlap %.2f m2, after 4 s %.2f m2\n", before, after);
  CHECK(after == 0, "sleighs on one spot come apart (%.2f m2 still overlapping)", after);
  CONTROL(before >= 0.3f, "sleighs on one spot overlap before they move");
  /* the band holds four: two rows of two, none covering another, all in the band */
  float lo_y = 1e9f, hi_y = -1e9f;
  for (int p = 0; p < 4; p++) lo_y = fminf(lo_y, W.sleighs[p].sy), hi_y = fmaxf(hi_y, W.sleighs[p].sy);
  CHECK(lo_y >= SL_Y_MIN && hi_y <= SL_Y_MAX, "sleighs left the band: %.2f to %.2f", lo_y, hi_y);
  /* four children steering at random, into each other: no two sleighs ever cover one another */
  int rbad = 0, rticks = 0;
  for (uint32_t seed = 1; seed <= 6; seed++) rbad += random_flock(&W, seed, 3600), rticks += 3600;
  printf("four random seats: sleighs overlap on %d of %d ticks\n", rbad, rticks);
  CHECK(rbad == 0, "four random seats: sleighs overlap on %d of %d ticks", rbad, rticks);
  sl_apart_soft_only = 1;
  int soft = 0;
  for (uint32_t seed = 1; seed <= 6; seed++) soft += random_flock(&W, seed, 3600);
  sl_apart_soft_only = 0;
  printf("the same with easing alone: overlap on %d ticks\n", soft);
  CONTROL(soft > 0, "easing alone lets random seats cover one another");
  /* and four helpers over a whole busy street stay out of each other's way: overlap on few ticks */
  sl_start(&W, 3, 4, 13, 0, 2);
  for (int p = 0; p < 4; p++) W.sleighs[p].cpu = 1, W.sleighs[p].cpu_level = p % 3;
  int busy = 0, ticks = 0;
  while (!W.done) {
    sl_input in[SL_MAXP] = { 0 };
    for (int p = 0; p < 4; p++) in[p] = sl_cpu(&W, p);
    sl_tick(&W, in);
    ticks++;
    if (worst_overlap(&W) > 0) busy++;
  }
  printf("four helpers over the busiest street: sleighs overlap on %d of %d ticks\n", busy, ticks);
  CHECK(busy == 0, "four helpers overlap on %d of %d ticks", busy, ticks);

  /* 8. a roof landing counts the moment it touches the roof and lights the house, then slides down to the doorstep */
  sl_start(&W, 0, 1, 3, 0, 0);
  {
    const sl_house *h0 = &W.houses[0];
    const sl_house_dims *m0 = &SL_DIMS[h0->kind];
    W.help = 0, W.speed = 0, W.scroll = h0->x - m0->half_w + 0.6f;
    sl_sleigh *s = &W.sleighs[0];
    s->sx = -SL_DROP_DX, s->sy = 15 - SL_DROP_DY;
    sl_input in[SL_MAXP] = { { 0, 0, 1 } };
    int t_roof = -1, t_door = -1, score_at_roof = -1, lit_at_roof = -1;
    for (int t = 0; t < 400 && t_door < 0; t++) {
      sl_tick(&W, in);
      in[0].drop = 0;
      for (int i = 0; i < W.nevents; i++) {
        if (W.events[i].kind == EV_ROOF) t_roof = t, score_at_roof = W.team_score, lit_at_roof = W.houses[0].delivered != 0;
        if (W.events[i].kind == EV_DOOR) t_door = t;
      }
    }
    printf("a roof landing: counted %d star(s) and lit=%d as it touched the roof, on the doorstep %d ticks later\n", score_at_roof, lit_at_roof, t_door - t_roof);
    CHECK(t_roof >= 0 && score_at_roof == 1 && lit_at_roof == 1, "a roof landing counts and lights the house at once (score %d, lit %d)", score_at_roof, lit_at_roof);
    CHECK(t_door > t_roof && t_door - t_roof <= 32, "the present reaches the doorstep %d ticks after the roof", t_door - t_roof);
    CHECK(W.team_score == 1, "the doorstep arrival adds nothing more (score %d)", W.team_score);
  }
  /* 9. a first-time child's presses over the gold marker land, at the default (Big) help: pressing at once, and pressing
   * a quarter second late (a child's reaction); the control is no help, where the late press misses */
  {
    int n0, r0, n1, r1, n2, r2;
    int h0 = gold_drops(2, 1, &n0, &r0), h1 = gold_drops(2, 15, &n1, &r1), h2 = gold_drops(0, 15, &n2, &r2);
    printf("presses over the gold marker, Big help: at once %d of %d land (%d on a roof), a quarter second late %d of %d (%d on a roof); no help, late: %d of %d\n",
           h0, n0, r0, h1, n1, r1, h2, n2);
    CHECK(n0 > 40 && h0 == n0, "Big help, pressed at once: %d of %d presses over a gold marker land", h0, n0);
    CHECK(n1 > 40 && h1 == n1, "Big help, pressed a quarter second late: %d of %d land", h1, n1);
    CONTROL(h2 * 100 < n2 * 97, "with no help a late press over the gold marker misses");
    sl_gold_lock_off = 1;
    int n3, r3, h3 = gold_drops(2, 1, &n3, &r3), n4, r4, h4 = gold_drops(2, 15, &n4, &r4);
    sl_gold_lock_off = 0;
    printf("the same without keeping to the gold target: at once %d of %d, late %d of %d\n", h3, n3, h4, n4);
    CONTROL(h3 < n3 && h4 < n4, "without keeping to the gold target some presses over the gold marker miss");
  }

  printf("%s: %d failures, %d controls caught\n", fails ? "FAIL" : "ok", fails, controls);
  return fails ? 1 : 0;
}
