/* bowling_simcheck: the simulation without a window, for tests/bowling-sim.mjs. Prints one JSON line per check:
 *
 *   {"kind":"aim", ...}    a full-power straight ball aimed to arrive `target` px off the centre of the head pin:
 *                          how many pins fell (pin action: the ball itself can touch three or four)
 *   {"kind":"hook", ...}   a full-power ball aimed straight with a full curve each way: where it crossed the head
 *                          pin's line, the furthest it went, whether it stayed on the boards (slower curves are thrown
 *                          one at a time with the path mode below)
 *   {"kind":"cycle", ...}  the pinsetter after a ball: what stood still stands where it stood, the deadwood is gone,
 *                          and a fresh rack stands on its ten spots
 *   {"kind":"hash", ...}   the world's state hash after a fixed sequence (the same on every run and host)
 *
 * bowling_simcheck scatter: THE SCATTER (tests/elfbowl-sim.mjs), {"kind":"scatter", ...} for each of 23 balls from a fresh
 *                          rack: solid balls around both pockets, hooks into the pocket, slow balls
 *
 * bowling_simcheck nudge: THE NUDGE, {"kind":"nudge", ...} for straight balls at three powers with the stick held left,
 *                          not at all, and right for the whole roll: where each reached the rack and whether it stayed on
 *                          the boards
 *
 * bowling_simcheck path <aim rad> <power 0..1> <spin -1..1>: one ball from a fresh rack, logged as the cart's trace
 * logs it (BP <n> <x> <y> <z> after each step, BE <down> <gutter> <x> <y> <z> at rest), for the hook checks */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bowl.h"
#include "../src/shot.h"
#include "../src/sim.h"

#define DT (1.0f / 60.0f)

static bw_sim S;

static int roll(float aim, float power, float spin, float *x_at_pins, float *max_off, bool *gutter, int *steps) {
  bw_sim_place_ball(&S);
  bw_shot sh;
  memset(&sh, 0, sizeof sh);
  sh.aim = aim, sh.power_set = true, sh.power = power, sh.spin_set = true, sh.spin = spin;
  float vx, vz;
  if (!bw_shot_launch(&sh, &vx, &vz)) return -1;
  bw_sim_throw(&S, vx, vz, spin);
  *x_at_pins = 1e9f, *max_off = 0, *gutter = false;
  int n = 0;
  for (; n < 60 * 30; n++) {
    float bx, by, bz;
    bw_sim_ball_pos(&S, &bx, &by, &bz);
    if (*x_at_pins > 1e8f && bz >= BW_PIN_ROW_Z - BW_PIN_SPACING) *x_at_pins = bx;
    if (bz < BW_PIN_ROW_Z - BW_PIN_SPACING && fabsf(bx) > *max_off) *max_off = fabsf(bx);
    if (bw_sim_step(&S, DT)) break;
    if (S.in_gutter) *gutter = true;
  }
  *steps = n;
  return bw_sim_count_down(&S);
}

static void fresh_rack(void) { bw_sim_reset_rack(&S); }

/* THE NUDGE: a straight ball from the middle at this power, the stick held dir (-1..1) from the release for the whole
 * roll, as the game winds it (shot.c, then the sim): where it reached the rack's front, whether it went in a gutter, and
 * the spin wound. ELFBOWL_NUDGE_OFF=1 (the control) winds it but never hands it to the ball. */
static void nudge(float power, float dir) {
  fresh_rack();
  bw_sim_place_ball(&S);
  bw_shot sh;
  memset(&sh, 0, sizeof sh);
  sh.power_set = true, sh.power = power;
  float vx, vz;
  bw_shot_launch(&sh, &vx, &vz);
  bw_sim_throw(&S, vx, vz, 0);
  bool off = getenv("ELFBOWL_NUDGE_OFF") != NULL, gutter = false;
  int n = 0;
  for (; n < 60 * 30; n++) {
    if (!S.hit_rack && !S.in_gutter && !S.crossed) bw_shot_nudge(&sh, dir, DT);
    bw_sim_set_nudge(&S, off ? 0 : sh.curve);
    if (bw_sim_step(&S, DT)) break;
    if (S.in_gutter) gutter = true;
  }
  printf("{\"kind\":\"nudge\",\"power\":%.2f,\"dir\":%.0f,\"x_at_pins\":%.1f,\"crossed\":%s,\"gutter\":%s,\"curve\":%.2f,\"used\":%.2f,\"down\":%d}\n",
         power, dir, S.x_at_pins, S.crossed ? "true" : "false", gutter ? "true" : "false", sh.curve, sh.nudge_used, bw_sim_count_down(&S));
}

static int path(float aim, float power, float spin) {
  bw_sim_place_ball(&S);
  bw_shot sh;
  memset(&sh, 0, sizeof sh);
  sh.aim = aim, sh.power_set = true, sh.power = power, sh.spin_set = true, sh.spin = spin;
  float vx, vz, x, y, z;
  if (!bw_shot_launch(&sh, &vx, &vz)) return 1;
  bw_sim_throw(&S, vx, vz, spin);
  for (int n = 1; n <= 60 * 30; n++) {
    bool ended = bw_sim_step(&S, DT);
    bw_sim_ball_pos(&S, &x, &y, &z);
    printf("BP %d %.2f %.2f %.2f\n", n, x, y, z);
    if (ended) break;
  }
  printf("BE %d %d %.2f %.2f %.2f\n", bw_sim_count_down(&S), S.in_gutter ? 1 : 0, x, y, z);
  return 0;
}

/* THE SCATTER: one ball from a fresh rack, every elf watched until the ball is counted (6 s at most): how high its
 * lowest point gets off the deck (px), its fastest spin (rad/s), how far round it turns in all, whether it leaves its
 * spot by more than a pin spacing, reaches the pit or a kickback, and the count. */
static void scatter(const char *label, float target, float power, float spin) {
  fresh_rack();
  bw_sim_place_ball(&S);
  bw_shot sh;
  memset(&sh, 0, sizeof sh);
  sh.aim = atanf(target / (BW_PIN_ROW_Z - BW_FOUL_Z)), sh.power_set = true, sh.power = power, sh.spin_set = true, sh.spin = spin;
  float vx, vz;
  if (!bw_shot_launch(&sh, &vx, &vz)) {
    printf("{\"kind\":\"scatter\",\"label\":\"%s\",\"error\":\"no launch\"}\n", label);
    return;
  }
  bw_sim_throw(&S, vx, vz, spin);
  static const float prof[ELF_SECTIONS][4] = ELF_PROFILE;
  float peak = 0, peak_w = 0, turns[10] = { 0 }, far[10] = { 0 }, lifted[10] = { 0 };
  bool pit[10] = { false }, wall[10] = { false };
  for (int n = 0; n < 60 * 20; n++) {
    bool ended = bw_sim_step(&S, DT);
    for (int i = 0; i < 10; i++) {
      if (S.pins[i].parked) continue;
      cw_xform3 x = bw_sim_pin_xform(&S, i);
      t3_vec3 w = cw_body3d_angular_velocity(S.pins[i].body);
      float ws = sqrtf(w.x * w.x + w.y * w.y + w.z * w.z);
      if (ws > peak_w) peak_w = ws;
      turns[i] += ws * DT / 6.2831853f;
      float px = x.p.x * BW_PPM, pz = x.p.z * BW_PPM;
      float d = hypotf(px - S.pins[i].x, pz - S.pins[i].z);
      if (d > far[i]) far[i] = d;
      if (pz > BW_DECK_END_Z + BW_PIN_R) pit[i] = true;
      if (fabsf(px) > BW_LANE_W * 0.5f + BW_GUT_W - 30) wall[i] = true;
      if (pz > BW_DECK_END_Z) continue; /* lift is measured over the deck */
      /* the elf's lowest point: the rings of its outline turned with the body */
      float low = 1e9f;
      t3_quat q = x.q;
      for (int k = 0; k <= ELF_SECTIONS; k++) {
        float yy = (k < ELF_SECTIONS ? prof[k][0] : prof[k - 1][1]) - BW_PIN_H * 0.5f, r = k < ELF_SECTIONS ? prof[k][2] : prof[k - 1][3];
        for (int a = 0; a < 8; a++) {
          float an = (float)a * 0.785398f, vx3 = cosf(an) * r, vy3 = yy, vz3 = sinf(an) * r;
          float tx = 2 * (q.y * vz3 - q.z * vy3), tz = 2 * (q.x * vy3 - q.y * vx3);
          float ty = 2 * (q.z * vx3 - q.x * vz3);
          float wy = vy3 + q.w * ty + (q.z * tx - q.x * tz);
          float y = x.p.y * BW_PPM + wy;
          if (y < low) low = y;
        }
      }
      if (low > lifted[i]) lifted[i] = low;
      if (low > peak) peak = low;
    }
    if (ended) break;
  }
  int moved = 0, pits = 0, walls = 0, spun = 0, flew = 0;
  for (int i = 0; i < 10; i++)
    moved += far[i] > BW_PIN_SPACING, pits += pit[i], walls += wall[i], spun += turns[i] >= 1.0f, flew += lifted[i] > BW_PIN_R * 2;
  printf("{\"kind\":\"scatter\",\"label\":\"%s\",\"down\":%d,\"peak_px\":%.1f,\"peak_w\":%.1f,\"moved\":%d,\"pit\":%d,"
         "\"walls\":%d,\"spun\":%d,\"flew\":%d}\n",
         label, bw_sim_count_down(&S), peak, peak_w, moved, pits, walls, spun, flew);
}

int main(int argc, char **argv) {
#ifdef ELFBOWL_OLD_PIN_ACTION
  bw_sim_build(&S, true);
#else
  bw_sim_build(&S, false);
#endif
  /* ELFBOWL_HOOK=force020: the hook check's control (the push-only hook the port first shipped with) */
  /* ELFBOWL_HOOK_ORIGINAL_LOW=1: the original's hook at every power (the direction check's control) */
  S.hook_control = getenv("ELFBOWL_HOOK") && !strcmp(getenv("ELFBOWL_HOOK"), "force020") ? BW_HOOK_PUSH_ONLY
                   : getenv("ELFBOWL_HOOK_ORIGINAL_LOW") ? BW_HOOK_ORIGINAL_LOW : BW_HOOK_PLAY;
  if (getenv("ELFBOWL_BALL_SPEED")) bw_max_speed = strtof(getenv("ELFBOWL_BALL_SPEED"), NULL);
  if (argc >= 2 && !strcmp(argv[1], "aim")) {
    /* THE LINE on the pad: a full push right for 1.5 s, let go, left for 3 s, let go, then a light push (0.35) for 1 s;
     * the largest change a frame, the largest change of pace, the range, and the paces of the full and the light push */
    bw_shot sh;
    memset(&sh, 0, sizeof sh);
    float prev = 0, prevd = 0, step = 0, jerk = 0, lo = 0, hi = 0, pad = 0, stick = 0;
    struct { int frames; float steer; } legs[] = { { 90, 1 }, { 30, 0 }, { 180, -1 }, { 30, 0 }, { 60, 0.35f }, { 40, 0 } };
    int n = 0;
    for (int l = 0; l < 6; l++)
      for (int k = 0; k < legs[l].frames; k++, n++) {
        bw_shot_pad(&sh, legs[l].steer, DT);
        float a = sh.aim * 57.29578f;
        if (getenv("ELFBOWL_AIM_STEPPED")) a = roundf(a); /* the control: a line that jumps a degree at a time */
        float d = a - prev;
        if (fabsf(d) > step) step = fabsf(d);
        if (n > 1 && fabsf(d - prevd) > jerk) jerk = fabsf(d - prevd);
        if (a < lo) lo = a;
        if (a > hi) hi = a;
        if (l == 2 && k == 60) pad = fabsf(d);
        if (l == 4 && k == 50) stick = fabsf(d);
        prev = a, prevd = d;
      }
    printf("{\"kind\":\"aim\",\"step\":%.4f,\"jerk\":%.4f,\"lo\":%.2f,\"hi\":%.2f,\"pad\":%.4f,\"stick\":%.4f}\n", step, jerk, lo, hi, pad, stick);
    return 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "speed")) {
    /* THE BALL'S PACE: a full-power straight ball from the middle: how long it takes to reach the head pin and how
     * fast it is going there */
    fresh_rack();
    bw_sim_place_ball(&S);
    bw_shot sh;
    memset(&sh, 0, sizeof sh);
    sh.power_set = true, sh.power = 1, sh.spin_set = true;
    float vx, vz, x, y, z, pz = 0;
    bw_shot_launch(&sh, &vx, &vz);
    bw_sim_throw(&S, vx, vz, 0);
    for (int n = 1; n <= 60 * 10; n++) {
      bw_sim_step(&S, DT);
      bw_sim_ball_pos(&S, &x, &y, &z);
      if (z >= BW_PIN_ROW_Z - BW_PIN_SPACING) { /* a pin spacing short of the head pin: just before it meets an elf */
        printf("{\"kind\":\"speed\",\"launch\":%.0f,\"at_pins\":%.0f,\"seconds\":%.2f}\n", vz, (z - pz) * 60, n / 60.0f);
        return 0;
      }
      pz = z;
    }
    printf("{\"kind\":\"speed\",\"launch\":%.0f,\"at_pins\":0,\"seconds\":99}\n", vz);
    return 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "scatter")) {
    /* solid balls into and around both pockets, full-power hooks into the pocket, and slow balls */
    char label[32];
    for (int t = 36; t <= 60; t += 4)
      for (int side = 1; side >= -1; side -= 2) snprintf(label, sizeof label, "solid %+d", side * t), scatter(label, (float)(side * t), 1.0f, 0);
    for (int t = 70; t <= 90; t += 5) snprintf(label, sizeof label, "hook %+d", t), scatter(label, (float)t, 1.0f, 0.6f);
    for (int t = 80; t <= 110; t += 10) snprintf(label, sizeof label, "light %+d", t), scatter(label, (float)t, 0.33f, 0);
    return 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "nudge")) {
    static const float POW[] = { 0.32f, 0.45f, 0.7f, 1.0f };
    for (int p = 0; p < 4; p++)
      for (int d = -1; d <= 1; d++) nudge(POW[p], (float)d);
    return 0;
  }
  if (argc == 5 && !strcmp(argv[1], "path")) return path(strtof(argv[2], NULL), strtof(argv[3], NULL), strtof(argv[4], NULL));
  const float travel = BW_PIN_ROW_Z - BW_FOUL_Z;
  static const struct { float target; const char *label; } AIMS[] = {
    { 0, "dead centre" }, { 24, "slight right" }, { 48, "right pocket" }, { 90, "wide right" }, { 130, "edge right" },
    { -48, "left pocket" }, { -90, "wide left" }, { -130, "edge left" },
  };
  for (int i = 0; i < (int)(sizeof AIMS / sizeof AIMS[0]); i++) {
    fresh_rack();
    float aim = atanf(AIMS[i].target / travel), xp, mo;
    bool gut;
    int steps;
    int down = roll(aim, 1.0f, 0, &xp, &mo, &gut, &steps);
    printf("{\"kind\":\"aim\",\"label\":\"%s\",\"target\":%.0f,\"x_at_pins\":%.1f,\"down\":%d,\"gutter\":%s,\"steps\":%d}\n",
           AIMS[i].label, AIMS[i].target, xp, down, gut ? "true" : "false", steps);
  }
  for (int k = -1; k <= 1; k++) {
    fresh_rack();
    float xp, mo;
    bool gut;
    int steps;
    int down = roll(0, 1.0f, (float)k, &xp, &mo, &gut, &steps);
    printf("{\"kind\":\"hook\",\"spin\":%d,\"x_at_pins\":%.1f,\"max_off\":%.1f,\"gutter\":%s,\"down\":%d,\"steps\":%d}\n", k, xp, mo,
           gut ? "true" : "false", down, steps);
  }
  /* the pinsetter: a ball that leaves pins standing, then the deadwood cycle */
  {
    fresh_rack();
    float xp, mo;
    bool gut;
    int steps;
    int down = roll(atanf(110 / travel), 1.0f, 0, &xp, &mo, &gut, &steps);
    float before[10][2];
    bool stood[10];
    for (int i = 0; i < 10; i++) {
      cw_xform3 x = bw_sim_pin_xform(&S, i);
      before[i][0] = x.p.x * BW_PPM, before[i][1] = x.p.z * BW_PPM;
      stood[i] = !S.pins[i].down;
    }
    bw_sim_place_ball(&S);
    bw_sim_begin_cycle(&S, BW_RACK_CLEAR_DEADWOOD);
    float max_lift = 0;
    for (int n = 0; n < (int)(BW_CYCLE_S * 60) + 30; n++) {
      bw_sim_step(&S, DT);
      for (int i = 0; i < 10; i++)
        if (stood[i]) {
          float y = bw_sim_pin_xform(&S, i).p.y * BW_PPM - BW_PIN_H * 0.5f;
          if (y > max_lift) max_lift = y;
        }
    }
    int still = 0, moved = 0, gone = 0, left = 0;
    float worst = 0;
    for (int i = 0; i < 10; i++) {
      cw_xform3 x = bw_sim_pin_xform(&S, i);
      if (stood[i]) {
        float d = hypotf(x.p.x * BW_PPM - before[i][0], x.p.z * BW_PPM - before[i][1]);
        if (d > worst) worst = d;
        float up = 1 - 2 * (x.q.x * x.q.x + x.q.z * x.q.z);
        if (d < 4 && up > 0.99f && fabsf(x.p.y * BW_PPM - BW_PIN_H * 0.5f) < 3) still++;
        else moved++;
      } else if (S.pins[i].parked) gone++;
      else left++;
    }
    printf("{\"kind\":\"cycle\",\"rack\":\"deadwood\",\"down\":%d,\"stood\":%d,\"still\":%d,\"moved\":%d,\"gone\":%d,\"left\":%d,"
           "\"worst_px\":%.2f,\"max_lift\":%.0f,\"standing_after\":%d}\n",
           down, 10 - down, still, moved, gone, left, worst, max_lift, bw_sim_standing(&S));
    /* then a fresh rack after the next ball */
    roll(0, 0.8f, 0, &xp, &mo, &gut, &steps);
    bw_sim_place_ball(&S);
    bw_sim_begin_cycle(&S, BW_RACK_NEW);
    for (int n = 0; n < (int)(BW_CYCLE_S * 60) + 60; n++) bw_sim_step(&S, DT);
    int spotted = 0;
    for (int i = 0; i < 10; i++) {
      cw_xform3 x = bw_sim_pin_xform(&S, i);
      float up = 1 - 2 * (x.q.x * x.q.x + x.q.z * x.q.z);
      if (fabsf(x.p.x * BW_PPM - S.pins[i].x) < 1 && fabsf(x.p.z * BW_PPM - S.pins[i].z) < 1 && up > 0.999f &&
          fabsf(x.p.y * BW_PPM - BW_PIN_H * 0.5f) < 3 && !S.pins[i].parked && !S.pins[i].down)
        spotted++;
    }
    printf("{\"kind\":\"cycle\",\"rack\":\"new\",\"spotted\":%d,\"standing_after\":%d}\n", spotted, bw_sim_standing(&S));
  }
  cw_phys_stats st = cw_world3d_stats(S.world);
  printf("{\"kind\":\"hash\",\"hash\":%u,\"steps\":%d}\n", st.hash, st.steps);
  bw_sim_destroy(&S);
  return 0;
}
