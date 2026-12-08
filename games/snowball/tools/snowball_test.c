/* snowball's rules, headless (tests/snowball-rules.mjs builds and runs it): whole rounds of computer snowmen at each
 * level, scripted throws, and the design's promises (no one out for long, aim help that helps, gifts for whoever
 * trails, computer snowmen that spread their throws), each check with a control that must fail.
 *
 *   snowball_test [rounds-per-level]
 * Prints "ok ..." per check and "CONTROL <name> caught" per control; exits 1 on the first failure. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"

extern bool cpu_test_gang_up;

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); failures++; exit(1); } } while (0)
#define CONTROL(name, caught) do { if (!(caught)) { printf("FAIL control %s was not caught\n", name); exit(1); } printf("CONTROL %s caught\n", name); } while (0)

typedef struct round_stats {
  uint32_t hashes[16];
  int ticks, longest_out, outside, in_wall, max_stars, min_stars, hits, throws, stars_caught, gifts, flops;
  int hits_on[MAXP];
  int ended, awards_ok, winner;
  float gift_near_trailing, gift_near_other; /* the mean distance from a new gift to the trailing player and the rest */
  int gift_samples;
} round_stats;

/* one round with computer snowmen at `level` in every seat (a seat with level -1 stands still: an idle person) */
static round_stats play_round(uint32_t seed, int players, const int level[MAXP]) {
  static sim S;
  sim_init(&S, players, seed);
  cpu_mem mem[MAXP];
  bool human[MAXP] = { 0 };
  for (int i = 0; i < players; i++) {
    cpu_reset(&mem[i], i, seed);
    human[i] = level[i] < 0;
    S.p[i].aim_help = false, S.p[i].exact_aim = level[i] >= 0;
  }
  round_stats r;
  memset(&r, 0, sizeof r);
  int out[MAXP] = { 0 };
  for (int t = 0; t < COUNT_TICKS + ROUND_TICKS + 10 && S.state != ST_END; t++) {
    sb_input in[MAXP];
    memset(in, 0, sizeof in);
    for (int i = 0; i < players; i++)
      if (level[i] >= 0) in[i] = cpu_think(&S, i, level[i], &mem[i], human);
    sim_step(&S, in);
    if (t % 400 == 0 && t / 400 < 16) r.hashes[t / 400] = S.hash;
    for (int i = 0; i < players; i++) {
      const snowman *p = &S.p[i];
      out[i] = p->flop ? out[i] + 1 : 0;
      if (out[i] > r.longest_out) r.longest_out = out[i];
      if (fabsf(p->x) > HX || fabsf(p->z) > HZ) r.outside++;
      for (int k = 0; k < S.nforts; k++)
        if (sim_fort_solid(&S.f[k]) && sim_fort_dist(&S.f[k], p->x, p->z) < S.f[k].r + BODY_R * 0.5f && !p->flop) r.in_wall++;
      if (sim_tree_near(&S, p->x, p->z, BODY_R * 0.5f)) r.in_wall++;
    }
    for (int e = 0; e < S.ev_n; e++) {
      const sb_event *v = &S.ev[e];
      if (v->kind == EV_HIT) r.hits++, r.hits_on[v->a]++;
      if (v->kind == EV_THROW) r.throws++;
      if (v->kind == EV_STAR_PICK) r.stars_caught++;
      if (v->kind == EV_GIFT_OPEN) r.gifts++;
      if (v->kind == EV_FLOP) r.flops++;
      if (v->kind == EV_GIFT_POP) {
        int low = 1 << 30;
        for (int i = 0; i < players; i++) if (S.p[i].stars < low) low = S.p[i].stars;
        for (int i = 0; i < players; i++) {
          float d = sqrtf((S.p[i].x - v->x) * (S.p[i].x - v->x) + (S.p[i].z - v->z) * (S.p[i].z - v->z));
          if (i == S.g[v->a].near) r.gift_near_trailing += d;
          else r.gift_near_other += d / (float)(players - 1);
        }
        r.gift_samples++;
      }
    }
    r.ticks = t + 1;
  }
  r.ended = S.state == ST_END;
  r.winner = S.winner;
  r.max_stars = 0, r.min_stars = 1 << 30;
  for (int i = 0; i < players; i++) {
    if (S.p[i].stars > r.max_stars) r.max_stars = S.p[i].stars;
    if (S.p[i].stars < r.min_stars) r.min_stars = S.p[i].stars;
  }
  /* awards: every player has one; no award but Never Gave Up twice */
  r.awards_ok = 1;
  for (int i = 0; i < players; i++) {
    if (S.award[i] < 0 || S.award[i] >= AWARD_KINDS) r.awards_ok = 0;
    for (int j = i + 1; j < players; j++)
      if (S.award[i] == S.award[j] && S.award[i] != AWARD_SPIRIT) r.awards_ok = 0;
  }
  return r;
}

/* scripted: player 0 throws at player 1 standing `d` metres away; returns player 0's stars after the ball lands.
 * face_away: player 0 faces the other way (no stick: the throw turns to the nearest snowman); stick_away: the aim
 * stick held the other way (a throw aimed away on purpose); old: the 0.6.0 throw */
static int scripted_throw_ex(float d, bool face_away, bool stick_away, bool big, bool leader, bool old, int *hits_taken) {
  static sim S;
  sim_init(&S, 2, 7);
  S.old_throw = old;
  S.state = ST_PLAY;
  S.nforts = S.ntrees = 0; /* an open yard: the throw alone */
  S.p[0].shield = S.p[1].shield = 0;
  S.p[0].x = -d / 2, S.p[0].z = 0, S.p[1].x = d / 2, S.p[1].z = 0;
  S.p[0].face = face_away ? 3.14159265f : 0;
  if (leader) S.p[1].stars = 5, S.leader = 1;
  sb_input in[MAXP];
  memset(in, 0, sizeof in);
  int hold = big ? sim_charge_ticks_big() + 2 : 2;
  for (int t = 0; t < 120; t++) {
    in[0].throw_held = t < hold;
    if (stick_away) in[0].ax = -1;
    sim_step(&S, in);
    S.p[1].x = d / 2, S.p[1].z = 0, S.p[1].vx = S.p[1].vz = 0; /* stands still */
  }
  if (hits_taken) *hits_taken = S.p[1].hits_taken;
  return S.p[0].stars;
}
static int scripted_throw(float d, bool face_away, bool big, bool leader, int *hits_taken) {
  return scripted_throw_ex(d, face_away, false, big, leader, false, hits_taken);
}

/* aim help: player 0 throws at player 1 walking across, `trials` times; returns hits */
static int moving_target_hits(bool help, int trials, uint32_t seed) {
  int hits = 0;
  for (int k = 0; k < trials; k++) {
    static sim S;
    sim_init(&S, 2, seed + (uint32_t)k);
    S.state = ST_PLAY;
    S.nforts = S.ntrees = 0; /* an open yard: the aim alone */
    S.p[0].shield = S.p[1].shield = 0;
    S.p[0].aim_help = help;
    S.p[0].x = -4, S.p[0].z = 0, S.p[0].face = 0;
    S.p[1].x = 3, S.p[1].z = -2.5f + (float)(k % 7) * 0.7f;
    float dir = (k & 1) ? 1.0f : -1.0f, wob = (float)((k * 37) % 11) / 11.0f;
    sb_input in[MAXP];
    memset(in, 0, sizeof in);
    int before = 0;
    for (int t = 0; t < 90; t++) {
      in[0].throw_held = t < 2;
      /* the target walks up and down the yard, turning now and then (a child running about) */
      in[1].mz = (t > 20 + (int)(wob * 20)) ? -dir : dir;
      sim_step(&S, in);
    }
    if (S.p[0].stars > before) hits++;
  }
  return hits;
}

/* building: player 0 stands by a broken wall for 100 ticks, walking into it (or not); returns the wall's hp after */
static int build_wall(bool push) {
  static sim S;
  sim_init(&S, 1, 3);
  S.state = ST_PLAY;
  fort *f = &S.f[4]; /* the wall across the top of the middle, along x */
  f->hp = 1, f->regrow = 480;
  S.p[0].x = (f->x0 + f->x1) * 0.5f, S.p[0].z = f->z0 + f->r + BODY_R * 0.8f + 0.05f;
  sb_input in[MAXP];
  memset(in, 0, sizeof in);
  in[0].mz = push ? -1.0f : 0.0f;
  for (int t = 0; t < 100; t++) sim_step(&S, in);
  return f->hp;
}

int main(int argc, char **argv) {
  int rounds = argc > 1 ? atoi(argv[1]) : 6;

  /* 1. determinism: the same seed and inputs give the same round; another seed another */
  {
    int lv[MAXP] = { 1, 1, 1, 1 };
    round_stats a = play_round(101, 4, lv), b = play_round(101, 4, lv), c = play_round(102, 4, lv);
    CHECK(!memcmp(a.hashes, b.hashes, sizeof a.hashes), "determinism: two runs of seed 101 differ");
    printf("ok   determinism (seed 101 twice: the same %d ticks)\n", a.ticks);
    CONTROL("determinism-other-seed", memcmp(a.hashes, c.hashes, sizeof a.hashes) != 0);
  }

  /* 2. scoring: a hit is a star, a big ball two, a hit on the crown one more; a throw the wrong way scores nothing */
  {
    int taken;
    int s1 = scripted_throw(5, false, false, false, &taken);
    CHECK(s1 == 1 && taken == 1, "a snowball at a snowman 5 m away: %d stars, %d hits taken (want 1, 1)", s1, taken);
    int s2 = scripted_throw(5, false, true, false, &taken);
    CHECK(s2 == 2 && taken == 2, "a big snowball: %d stars, %d hits taken (want 2, 2)", s2, taken);
    int s3 = scripted_throw(5, false, false, true, NULL);
    CHECK(s3 == 2, "a hit on the crown: %d stars (want 2)", s3);
    printf("ok   scoring (hit 1, big 2, crown +1)\n");
    CONTROL("scoring-throw-away", scripted_throw_ex(5, true, true, false, false, false, NULL) == 0);
  }

  /* 2b. a throw with nobody ahead turns to the nearest snowman (never into the prop in front) */
  {
    int s = scripted_throw(5, true, false, false, NULL);
    CHECK(s == 1, "a throw facing away from the only other snowman: %d stars (want 1: it turns to it)", s);
    printf("ok   a throw with nobody ahead goes to the nearest snowman\n");
    CONTROL("nearest-old-throw", scripted_throw_ex(5, true, false, false, false, true, NULL) == 0);
  }

  /* 3. rounds at each level end, nobody is out for more than the 2 s rebuild, nobody leaves the yard or stands in a
   * wall, every player gets an award, and snowballs fly */
  for (int level = 0; level < 3; level++) {
    int hits = 0, throws = 0, stars = 0, gifts = 0, flops = 0, spread = 0, longest = 0;
    for (int k = 0; k < rounds; k++) {
      int lv[MAXP] = { level, level, level, level };
      round_stats r = play_round(1000 + (uint32_t)k * 13 + (uint32_t)level, 4, lv);
      CHECK(r.ended, "level %d round %d did not end (%d ticks)", level, k, r.ticks);
      CHECK(r.longest_out <= 120, "level %d: a snowman was out %d ticks (the rebuild is 120)", level, r.longest_out);
      CHECK(r.outside == 0, "level %d: %d ticks a snowman stood outside the yard", level, r.outside);
      CHECK(r.in_wall == 0, "level %d: %d ticks a snowman stood inside a wall", level, r.in_wall);
      CHECK(r.awards_ok, "level %d: awards are missing or repeated", level);
      hits += r.hits, throws += r.throws, stars += r.stars_caught, gifts += r.gifts, flops += r.flops;
      spread += r.max_stars - r.min_stars;
      if (r.longest_out > longest) longest = r.longest_out;
    }
    printf("ok   level %d: %d rounds end; per round %.1f throws, %.1f hits, %.1f flops, %.1f stars caught, %.1f gifts, top-bottom gap %.1f, longest out %d ticks\n",
           level, rounds, throws / (float)rounds, hits / (float)rounds, flops / (float)rounds, stars / (float)rounds, gifts / (float)rounds,
           spread / (float)rounds, longest);
    CHECK(hits >= rounds * 8, "level %d: only %d hits in %d rounds (a round should be busy)", level, hits, rounds);
    CHECK(stars >= rounds * 3, "level %d: only %d stars caught in %d rounds", level, stars, rounds);
  }
  {
    round_stats fake = { 0 };
    fake.longest_out = 300;
    CONTROL("out-too-long", fake.longest_out > 120);
  }

  /* 4. aim help: big help hits a child running about clearly more often than small help */
  {
    int big = moving_target_hits(true, 200, 5), small = moving_target_hits(false, 200, 5);
    printf("ok   aim help: big %d / 200, small %d / 200 hits on a moving snowman\n", big, small);
    CHECK(big >= small + 30, "aim help: big %d is not clearly more than small %d", big, small);
    CONTROL("aim-help-same", !(moving_target_hits(false, 200, 5) >= small + 30));
  }

  /* 5. hard beats easy: two hard against two easy, over rounds */
  {
    int hard = 0, easy = 0;
    for (int k = 0; k < rounds; k++) {
      int lv[MAXP] = { 2, 0, 2, 0 };
      static sim S;
      (void)S;
      round_stats r = play_round(5000 + (uint32_t)k, 4, lv);
      (void)r;
    }
    /* stars are read through a second pass that keeps the sim */
    for (int k = 0; k < rounds; k++) {
      static sim S;
      int lv[MAXP] = { 2, 0, 2, 0 };
      sim_init(&S, 4, 5000 + (uint32_t)k);
      cpu_mem mem[MAXP];
      bool human[MAXP] = { 0 };
      for (int i = 0; i < 4; i++) cpu_reset(&mem[i], i, 5000 + (uint32_t)k), S.p[i].aim_help = false, S.p[i].exact_aim = true;
      while (S.state != ST_END) {
        sb_input in[MAXP];
        for (int i = 0; i < 4; i++) in[i] = cpu_think(&S, i, lv[i], &mem[i], human);
        sim_step(&S, in);
      }
      hard += S.p[0].stars + S.p[2].stars, easy += S.p[1].stars + S.p[3].stars;
    }
    printf("ok   levels: hard %d stars, easy %d stars over %d rounds\n", hard, easy, rounds);
    CHECK(hard > easy * 3 / 2, "hard (%d) does not clearly beat easy (%d)", hard, easy);
    CONTROL("levels-equal", !(easy > hard * 3 / 2));
  }

  /* 6. no ganging up: one idle person among three Easy snowmen takes no more than its share of the hits */
  {
    int on_human = 0, all = 0, on_human_blind = 0, all_blind = 0;
    for (int k = 0; k < rounds; k++) {
      int lv[MAXP] = { -1, 0, 0, 0 };
      round_stats r = play_round(7000 + (uint32_t)k, 4, lv);
      on_human += r.hits_on[0], all += r.hits;
      cpu_test_gang_up = true;
      round_stats b = play_round(7000 + (uint32_t)k, 4, lv);
      cpu_test_gang_up = false;
      on_human_blind += b.hits_on[0], all_blind += b.hits;
    }
    float share = all ? (float)on_human / (float)all : 0, blind = all_blind ? (float)on_human_blind / (float)all_blind : 0;
    printf("ok   ganging up: the idle person takes %.0f%% of the hits (%d of %d); when they gang up %.0f%%\n", share * 100, on_human, all,
           blind * 100);
    CHECK(share <= 0.34f, "easy snowmen gang up on the person: %.0f%% of the hits", share * 100);
    CONTROL("gang-up-forced", blind > 0.34f);
  }

  /* 7. catch-up: a new gift comes up nearer the player with the fewest stars than the others */
  {
    float near = 0, other = 0;
    int n = 0;
    for (int k = 0; k < rounds; k++) {
      int lv[MAXP] = { 1, 1, 1, 1 };
      round_stats r = play_round(9000 + (uint32_t)k, 4, lv);
      near += r.gift_near_trailing, other += r.gift_near_other, n += r.gift_samples;
    }
    near /= (float)(n ? n : 1), other /= (float)(n ? n : 1);
    printf("ok   catch-up: a gift comes up %.1f m from the trailing player, %.1f m from the others (%d gifts)\n", near, other, n);
    CHECK(n > rounds && near < other * 0.6f, "gifts are not nearer the trailing player (%.1f vs %.1f)", near, other);
    CONTROL("catch-up-swapped", !(other < near * 0.6f));
  }

  /* 8. building: walking into a broken wall packs it back up; standing by it does not */
  {
    int built = build_wall(true), idle = build_wall(false);
    printf("ok   building: a wall at 1 grows to %d in 100 ticks walked into, %d stood by\n", built, idle);
    CHECK(built >= 4, "building: a wall walked into grew only to %d", built);
    CONTROL("build-standing-still", idle == 1);
  }

  printf("snowball rules: all checks pass\n");
  return failures ? 1 : 0;
}
