/* elfbowl: ten-pin bowling where the pins are elves, for one to four players taking turns on one lane. Built on
 * games-for-dad's bowling (its rules, throw, hook and Box3D pin action: CREDITS), dressed as the elves' workshop at
 * Christmas.
 *
 *   setup   after the join screen: the game's length (5 or 10 frames) and each bowler's helper (bumpers up and an easy
 *           straight roll), all picked with the pad or a tap; the cursor starts on Bowl!, so a press plays
 *   turn    the bowler's card in their colour (their pad rumbles once), the ball becomes their ornament, the elves
 *           wave hello and one of them wears the star hat, which hops along the back row until the ball is rolled
 *           (knock that elf down to earn a star)
 *   aim     seen from behind the bowler. left / right aim the line (a line of lights shows it), the shoulders step
 *           across the approach. Holding the throw button fills the power meter by the ball, up to full and back down,
 *           over and over; letting go rolls the ball with the power it shows (a tap rolls a medium ball, a firm one with
 *           the helper on). On a touch screen: pull back from the ball and let go. Nothing has to be done in time.
 *   roll    while the ball rolls, left / right (or a finger held on that side) wind spin on it that way, within a
 *           budget, and it bends; a swirl on the ball and lights ahead of it show the spin and where it goes. The elves
 *           brace, tumble, laugh and hop back up while the pinsetter clears the deck. A computer bowler's ball plays out
 *           three times as fast once any person presses throw (or taps).
 *   done    the elves cheer under the winner's ornament while confetti falls; every player's score and stars, an award
 *           for everyone, the winner's crown; play again or set up again
 *   elfbowl_auto: computer bowlers in all four seats, for cart-smoke and the soak. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/profile.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "bowl.h"
#include "dress.h"
#include "elves.h"
#include "game.h"
#include "project.h"
#include "sound.h"
#include "tex.h"
#include "view.h"

#ifndef ELFBOWL_AUTOPILOT
#define ELFBOWL_AUTOPILOT 0
#endif

typedef struct save_data { int32_t nframes, best, games; uint8_t helper_off[4]; } save_data;

game G;
static cw_action UI_UP, UI_DOWN, UI_LEFT, UI_RIGHT, UI_OK, UI_BACK;

/* WATCHER: a match of computer bowlers only (the join screen's Start with no pad seated) leaves every pad unheld, so
 * the setup card, the results and the hurry-up would hear nobody. Then player WATCHER reads every pad, the keyboard,
 * the mouse and touch (start), and the menus here listen to it too. */
#define WATCHER 4
/* debug fields (wasm debugState) */
static struct {
  int32_t state, up, players, nframes, frame, ball, done, standing, throws, cpu_throws, pad_throws, touch_throws, strikes, spares, gutters,
      bumper_hits, stars[4], totals[4], helper[4], kind[4], cursor, bumpers_up, cycling, playing, rumbles, moods[10], cheers, voices, star,
      power_x100, aim_mrad, spin_x100, fill_x100, charging, sweet, nudge_used_x100, launch_speed, power_set, balls, games, rolls[4][BW_MAX_ROLLS], nrolls[4], snd[SND_COUNT], turns, fx, ff_balls, ff,
      pops, scatter_rumbles, hats_off, peak_lift, airborne;
  float ball_x, ball_y, ball_z, stance, bumper_rise, aim_now, x_at_pins;
  int32_t ground_n, ground_worst_x1000;
  float bases[30];
  char ground_what[48];
  char prompt[240];
  int32_t screen;
} D;

static save_data *save(void) { return (save_data *)cw_shell_game_save(); }

cw_color seat_color(int seat) {
  static const cw_color C[4] = { { 0.89f, 0.16f, 0.18f, 1 }, { 0.20f, 0.46f, 0.95f, 1 }, { 0.20f, 0.72f, 0.32f, 1 }, { 0.98f, 0.76f, 0.12f, 1 } };
  return C[((seat % 4) + 4) % 4];
}
/* a seat's colour made light enough to read as text on the dark panels and over the alley */
cw_color seat_ink(int seat) {
  cw_color c = seat_color(seat);
  float l = 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b, k = l < 0.55f ? (0.55f - l) / (1.0f - l) : 0;
  return (cw_color){ c.r + (1 - c.r) * k, c.g + (1 - c.g) * k, c.b + (1 - c.b) * k, 1 };
}
const char *seat_name(int seat) {
  static const char *const N[4] = { "Red", "Blue", "Green", "Gold" };
  return N[((seat % 4) + 4) % 4];
}

static void rumble(int seat, float low, float high, int ms) {
  if (G.seat[seat].kind == SEAT_CPU) return;
  cw_input_rumble(seat, low, high, ms);
  D.rumbles++;
}

/* ELFBOWL_FX_OFF="glow,burst,banner,crowd" (the strike look check, tests/elfbowl-strike.mjs): leaves out each named
 * part of a celebration, so the check can measure what each one does to the frame */
bool fx_off(const char *part) {
  const char *v = cw_test_env("ELFBOWL_FX_OFF");
  return v && strstr(v, part);
}
static void banner(const char *s, cw_color c, float secs) {
  if (fx_off("banner")) return;
  snprintf(G.msg, sizeof G.msg, "%s", s);
  G.msg_c = c, G.msg_t = G.msg_len = secs;
}

/* ── the match ──────────────────────────────────────────────────────── */

/* the star elf: it hops along the back row (7, 8, 9, 10 in a bowler's numbers), one elf to the next every STAR_HOP
 * seconds, until the ball is rolled. Where it starts is the frame's, the same for every bowler, so it is fair; to earn a
 * star a bowler picks the moment and the line, and the back row is where a good ball, not any ball, reaches. */
#define STAR_HOP 1.3f
static const int STAR_WALK[6] = { 6, 7, 8, 9, 8, 7 };
static bool standing(int i) { return !G.sim.pins[i].down && !G.sim.pins[i].parked; }
/* the next standing elf on the walk from seq (seq itself first when first is set); -1 when the back row is down */
static int star_walk(bool first) {
  for (int k = first ? 0 : 1; k < 7; k++) {
    int s = (G.star_seq + k) % 6;
    if (standing(STAR_WALK[s])) {
      G.star_seq = s;
      return STAR_WALK[s];
    }
  }
  return -1;
}
static void star_tick(float dt) {
  if (G.star_was_down || G.star < 0) return;
  G.star_t += dt;
  if (G.star_t < STAR_HOP) return;
  G.star_t = 0;
  int was = G.star;
  G.star = star_walk(false);
  if (G.star != was) bw_sound_play(SND_HOP, 0.32f, 1.25f), elves_set_star(G.star);
}

static void place_ball(void) {
  bw_sim_place_ball_at(&G.sim, G.seat[G.match.up].stance);
  bw_shot_reset(&G.shot);
  G.dragging = false;
}

static void plan_cpu(void) {
  seat_info *s = &G.seat[G.match.up];
  if (s->kind == SEAT_CPU) cpu_plan_ball(&G.cpu, s->level, &G.sim, s->stance, s->helper);
}

static void begin_turn(void) {
  int up = G.match.up;
  seat_info *s = &G.seat[up];
  cw_shell_set_turn(up);
  bw_sim_set_bumpers(&G.sim, s->helper);
  view_ball_seat(up);
  place_ball();
  const bw_game *g = &G.match.games[up];
  G.star_seq = (g->frame * 5) % 6, G.star_t = 0, G.star_was_down = false;
  G.star = star_walk(true);
  elves_turn(G.star);
  view_camera_show_rack(1.3f);
  G.state = ST_TURN, G.state_t = 0, G.card_t = 0, G.turn_card = true;
  G.last_turn_seat = up;
  bw_sound_play(SND_TURN, 0.5f, 1.0f + 0.06f * (float)up);
  rumble(up, 0.3f, 0.2f, 220);
  plan_cpu();
  D.turns++;
}

static void new_match(void) {
  bw_match_new(&G.match, G.players, G.nframes);
  for (int p = 0; p < BW_MAX_PLAYERS; p++) {
    bool h = G.seat[p].helper;
    int k = G.seat[p].kind, l = G.seat[p].level;
    memset(&G.seat[p], 0, sizeof G.seat[p]);
    G.seat[p].helper = h, G.seat[p].kind = k, G.seat[p].level = l;
  }
  bw_sim_reset_rack(&G.sim);
  G.nfx = 0, G.msg_t = 0, G.star = -1, G.ff = false;
  view_camera_party(false), elves_party(false);
  begin_turn();
}

static void open_setup(void) {
  G.state = ST_SETUP, G.state_t = 0;
  G.setup_cursor = SETUP_ROWS(G.players) - 1; /* on Bowl!: one press plays */
  view_camera_party(false), elves_party(false);
  G.ff = false;
  cw_shell_set_turn(-1);
  bw_sim_set_bumpers(&G.sim, false);
}

static void start(int players, void *u) {
  (void)u;
  G.players = players < 1 ? 1 : players > 4 ? 4 : players;
  save_data *sv = save();
  G.nframes = sv->nframes == 10 ? 10 : 5;
  for (int p = 0; p < 4; p++) {
    cw_shell_cpu_level lv;
    seat_info *s = &G.seat[p];
    memset(s, 0, sizeof *s);
    if (p < G.players && cw_shell_seat_cpu(p, &lv)) s->kind = SEAT_CPU, s->level = (int)lv;
    else s->kind = cw_shell_seat_hot(p) ? SEAT_HOT : SEAT_PAD;
    /* people bowl with the helper on unless they turned it off last time; an Easy computer bowler always has it */
    s->helper = s->kind == SEAT_CPU ? s->level == 0 : !sv->helper_off[p];
  }
  /* test switches (the gates): the length, everyone's helper, straight into the match */
  const char *f = cw_test_env("ELFBOWL_FRAMES"), *h = cw_test_env("ELFBOWL_HELPER");
  if (f && *f) G.nframes = atoi(f) == 10 ? 10 : 5;
  if (h && *h)
    for (int p = 0; p < 4; p++) G.seat[p].helper = atoi(h) != 0;
  const char *sb = cw_test_env("ELFBOWL_SCORE_BROKEN");
  bw_rules_broken = sb && atoi(sb);
  /* the scatter check's control: the pin action the game first shipped (a world built again before anything is thrown) */
  const char *old = cw_test_env("ELFBOWL_OLD_PIN_ACTION");
  bool want_old = old && atoi(old);
  if (want_old != G.sim.old_pins) {
    bool bumpers = G.sim.bumpers_up;
    bw_sim_destroy(&G.sim);
    bw_sim_build(&G.sim, want_old);
    bw_sim_set_bumpers(&G.sim, bumpers);
  }
  bool people = false;
  for (int p = 0; p < G.players; p++) people |= G.seat[p].kind != SEAT_CPU;
  if (people) cw_input_assign_pads(WATCHER, 0, 0);
  else cw_input_assign_pads(WATCHER, 0xF, CW_DEVICE_KEYBOARD | CW_DEVICE_MOUSE | CW_DEVICE_TOUCH);
  G.in_match = true;
  cpu_seed(0x5eedu + (unsigned)G.players * 77u);
  bw_sim_reset_rack(&G.sim);
  elves_turn(-1);
  const char *skip = cw_test_env("ELFBOWL_SKIP_SETUP");
  if (skip && atoi(skip)) new_match();
  else open_setup();
}

static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  bw_sound_play(SND_CLACK, s == CW_SHELL_SND_MOVE ? 0.25f : 0.4f, s == CW_SHELL_SND_BACK ? 0.85f : s == CW_SHELL_SND_MOVE ? 1.3f : 1.1f);
}
static void shell_quit(void *u) {
  (void)u;
  G.in_match = false;
  bw_sound_stop(SND_ROLL);
  cw_shell_set_turn(-1);
}
static void publish(void);
static bool test_started;
static void menu_update(cw_shell_screen screen, void *u) {
  (void)u;
  publish(); /* the menus own these ticks (the scene tree, and with it fixed_update, is paused): the debug fields still follow */
  if (screen != CW_SHELL_TITLE || test_started) return;
  const char *v = cw_test_env("ELFBOWL_SEATS");
#if ELFBOWL_AUTOPILOT
  if (!v || !*v) {
    if (cw_frame_index() < 4) return; /* a test switch arrives with the load: give it a few frames */
    v = "c0,c1,c2,c1";
  }
#endif
  if (!v || !*v) return;
  int seats[4], n = 0;
  for (const char *c = v; *c && n < 4;) {
    if (*c == 'p') seats[n++] = CW_SHELL_SEAT_PAD;
    else if (*c == 'h') seats[n++] = CW_SHELL_SEAT_HOT;
    else if (*c == 'c' && c[1] >= '0' && c[1] <= '2') seats[n++] = c[1] - '0', c++;
    else CW_FATAL("elfbowl: ELFBOWL_SEATS=%s: seats are p (pad), h (hot seat), c0..c2 (computer), separated by , or :", v);
    c++;
    if (*c == ',' || *c == ':') c++;
  }
  test_started = true;
  cw_shell_start_seats(n, seats);
}
static const char *const PAUSE_ITEMS[2] = { "New game", "Setup" };
static void pause_item(int index, void *u) {
  (void)u;
  if (!G.in_match) return;
  bw_sound_stop(SND_ROLL), G.rolling_sound = false;
  if (index == 0) new_match();
  else open_setup();
}

/* the awards: one for every player, the best first (top score, most stars, most strikes, most spares, most pins) */
static void awards(void) {
  int best = -1;
  G.winner_mask = 0;
  int totals[4];
  for (int p = 0; p < G.players; p++) {
    int fr[BW_MAX_FRAMES];
    totals[p] = bw_score(G.match.games[p].rolls, G.match.games[p].nrolls, G.nframes, fr);
    if (totals[p] > best) best = totals[p];
  }
  for (int p = 0; p < G.players; p++) G.award[p] = -1;
  for (int p = 0; p < G.players; p++)
    if (totals[p] == best) G.winner_mask |= 1 << p, G.award[p] = 0;
  /* 1 most stars, 2 most strikes, 3 most spares, 4 the most pins in one ball (always someone's) */
  for (int a = 1; a <= 3; a++) {
    int top = 0, who = -1;
    for (int p = 0; p < G.players; p++) {
      int v = a == 1 ? G.seat[p].stars : a == 2 ? G.seat[p].strikes : G.seat[p].spares;
      if (G.award[p] < 0 && v > top) top = v, who = p;
    }
    if (who >= 0) G.award[who] = a;
  }
  for (int p = 0; p < G.players; p++)
    if (G.award[p] < 0) G.award[p] = 4;
}

static void end_of_ball(void) {
  int up = G.match.up;
  seat_info *s = &G.seat[up];
  int down = bw_sim_count_down(&G.sim);
  bool turn_over;
  bw_ball_result r = bw_match_end_of_ball(&G.match, down, &turn_over);
  bw_sound_stop(SND_ROLL);
  G.rolling_sound = false;
  G.ff = false;
  G.last_knocked = r.knocked;
  s->pins += r.knocked;
  /* the star elf */
  if (G.star >= 0 && !G.star_was_down && G.sim.pins[G.star].down) {
    G.star_was_down = true;
    s->stars++;
    bw_sound_play(SND_STAR, 0.7f, 1);
    hud_burst(3);
  }
  if (r.strike) {
    banner("STRIKE!", seat_color(up), 2.8f);
    bw_sound_play(SND_STRIKE, 0.8f, 1), bw_sound_play(SND_YAY, 0.6f, 1);
    if (!fx_off("burst")) hud_burst(2);
    view_celebrate(2), rumble(up, 0.5f, 0.7f, 450);
    if (!fx_off("crowd")) elves_crowd(2);
    s->strikes++, D.strikes++;
  } else if (r.spare) {
    banner("SPARE!", seat_color(up), 2.4f);
    bw_sound_play(SND_SPARE, 0.75f, 1), bw_sound_play(SND_YAY, 0.45f, 1.08f);
    hud_burst(1), view_celebrate(1), rumble(up, 0.35f, 0.5f, 300);
    elves_crowd(1);
    s->spares++, D.spares++;
  } else if (r.knocked == 0) {
    bw_sound_play(SND_AWW, 0.4f, 1.05f);
    elves_crowd(-1);
  } else elves_crowd(0);
  D.balls++;
  bw_sim_begin_cycle(&G.sim, r.rack);
  if (G.match.done) {
    G.state = ST_DONE, G.state_t = 0;
    cw_shell_set_turn(-1);
    awards();
    /* the results: the elves cheer under the winner's ornament */
    view_camera_party(true), view_trophy(G.winner_mask), elves_party(true);
    bw_sim_set_bumpers(&G.sim, false);
    save()->games++;
    for (int p = 0; p < G.players; p++) {
      int fr[BW_MAX_FRAMES];
      int t = bw_score(G.match.games[p].rolls, G.match.games[p].nrolls, G.nframes, fr);
      if (G.seat[p].kind != SEAT_CPU && t > save()->best) save()->best = t;
    }
#if !ELFBOWL_AUTOPILOT
    cw_shell_save_commit();
#endif
    D.games++;
    return;
  }
  if (turn_over) begin_turn();
  else {
    /* the same bowler again: a moment to watch the elves hop up while the pinsetter clears the deck */
    place_ball();
    G.state = ST_TURN, G.state_t = 0, G.card_t = 0, G.turn_card = false;
    /* the star elf, if it still stands, goes on hopping along what stands of the back row */
    if (!G.star_was_down && G.star >= 0) {
      G.star_t = 0;
      G.star = star_walk(true);
      elves_set_star(G.star);
    }
    plan_cpu();
  }
}

static void throw_ball(int how) {
  float vx, vz;
  if (!bw_shot_launch(&G.shot, &vx, &vz)) return;
  bw_sim_throw(&G.sim, vx, vz, 0);
  G.shot.curve = 0, G.shot.nudge_used = 0, G.roll_t = 0, G.power_shown = 1.4f;
  if (G.shot.sweet) bw_sound_play(SND_STAR, 0.35f, 1.3f);
  D.launch_speed = (int32_t)lroundf(sqrtf(vx * vx + vz * vz));
  elves_ball();
  G.scatter_rumbled = false, D.peak_lift = 0;
  G.state = ST_ROLL, G.state_t = 0;
  float sp = sqrtf(vx * vx + vz * vz);
  bw_sound_play(SND_ROLL, 0.55f, 0.88f + sp / BW_MAX_SPEED * 0.22f);
  G.rolling_sound = true;
  D.throws++;
  if (how == 0) D.pad_throws++;
  else if (how == 1) D.touch_throws++;
  else D.cpu_throws++;
  rumble(G.match.up, 0.12f, 0.0f, 90);
}

/* ── input ──────────────────────────────────────────────────────────── */

static bool held(cw_action a) { return cw_action_pressed(G.match.up, a); }
static bool pressed(cw_action a) { return cw_action_just_pressed(G.match.up, a); }
static bool pressed_any(cw_action a) {
  for (int p = 0; p <= WATCHER; p++)
    if (cw_action_just_pressed(p, a)) return true;
  return false;
}

static void read_pointer(void) {
  G.ptr_was_down = G.ptr_down;
  G.ptr_down = false;
  const cw_raw_input *raw = cw_input_raw();
  if (!raw) return;
  int w, h;
  cw_window_size(&w, &h);
  float sx = 1920.0f / (float)(w > 0 ? w : 1920), sy = 1080.0f / (float)(h > 0 ? h : 1080);
  for (int i = 0; i < CW_MAX_TOUCHES; i++)
    if (raw->touches[i].active) {
      G.ptr_down = true, G.ptr_x = raw->touches[i].x * sx, G.ptr_y = raw->touches[i].y * sy;
      return;
    }
  if (raw->mouse_present && !raw->mouse_from_touch && (raw->mouse_buttons & 1)) G.ptr_down = true, G.ptr_x = raw->mouse_x * sx, G.ptr_y = raw->mouse_y * sy;
}
static bool tapped(void) { return G.ptr_down && !G.ptr_was_down; }

/* the lane's axes as they lie on screen at the ball: down the lane (+z) and across it (+x), unit vectors */
static void screen_axes(void) {
  float bx, by, bz;
  bw_sim_ball_pos(&G.sim, &bx, &by, &bz);
  cw_vec2 p0 = to_screen(bx, BW_BALL_R, BW_FOUL_Z + BW_BALL_R);
  cw_vec2 pz = to_screen(bx, BW_BALL_R, BW_FOUL_Z + BW_BALL_R + 900);
  cw_vec2 px = to_screen(bx + 200, BW_BALL_R, BW_FOUL_Z + BW_BALL_R);
  float zl = hypotf(pz.x - p0.x, pz.y - p0.y), al = hypotf(px.x - p0.x, px.y - p0.y);
  G.bx = p0.x, G.by = p0.y;
  if (zl > 0.001f && al > 0.001f) G.zx = (pz.x - p0.x) / zl, G.zy = (pz.y - p0.y) / zl, G.ax = (px.x - p0.x) / al, G.ay = (px.y - p0.y) / al;
}

#define STANCE_MAX (BW_LANE_W * 0.5f - BW_BALL_R - 8)

/* THE POWER METER's test switch: ELFBOWL_POWER_FIXED=1 (the power check's control) throws every ball at 0.7 whatever the
 * meter showed, as a press that ignored the release would */
static void let_go(bw_shot *s, int how) {
  if (!bw_shot_charge_release(s)) return;
  const char *fx = cw_test_env("ELFBOWL_POWER_FIXED");
  if (fx && atoi(fx)) s->power = 0.7f, s->sweet = bw_power_sweet(s->power);
  bw_sound_play(SND_CLACK, 0.4f, 1.25f);
  throw_ball(how);
}

static void aim_tick(float dt) {
  bw_shot *s = &G.shot;
  seat_info *st = &G.seat[G.match.up];
  float floor = st->helper ? BW_POWER_FLOOR_HELPER : BW_POWER_FLOOR;
  if (st->kind == SEAT_CPU) {
    /* a computer bowler presses, holds and lets go of the same button: the meter fills for it as it does for a person */
    float stance = st->stance;
    bool hold = cpu_tick(&G.cpu, s, &stance, dt);
    const char *stall = cw_test_env("ELFBOWL_SOAK_BREAK");
    if (stall && atoi(stall)) hold = true, G.cpu.step = 3; /* the soak's control: computer bowlers who never let go */
    if (stance != st->stance) st->stance = stance, bw_sim_place_ball_at(&G.sim, stance);
    if (hold && !s->charging && !s->power_set) bw_shot_charge_begin(s, floor), bw_sound_play(SND_CLACK, 0.3f, 0.9f);
    else if (hold) bw_shot_charge_tick(s, dt);
    else if (s->charging) let_go(s, 2);
    return;
  }
  /* the throw button: a fresh press starts the meter, holding fills it, letting go rolls */
  if (s->charging) {
    if (held(G.thr)) bw_shot_charge_tick(s, dt);
    else let_go(s, 0);
    return;
  }
  if (!s->power_set && !G.dragging && pressed(G.thr)) {
    bw_shot_charge_begin(s, floor);
    bw_sound_play(SND_CLACK, 0.3f, 0.9f);
    return;
  }
  /* a step across the approach (the shoulders). Seen from behind the bowler the lane's +x is on the left of the screen,
   * so right on the pad is -x, for the step and for the aim */
  if (!s->power_set && !G.dragging) {
    float step = (held(G.step_l) ? 1.0f : 0) - (held(G.step_r) ? 1.0f : 0);
    if (step != 0) {
      st->stance = CW_CLAMP(st->stance + step * 260 * dt, -STANCE_MAX, STANCE_MAX);
      bw_sim_place_ball_at(&G.sim, st->stance);
    }
    /* right on the pad is -x (the camera is behind the bowler); the stick's push sets how fast the line turns */
    float steer = cw_action_strength(G.match.up, G.left) - cw_action_strength(G.match.up, G.right);
    /* the aim check's control (ELFBOWL_AIM_STEPPED=1): the line shown jumps a degree at a time, as a stepping aim would */
    const char *stp = cw_test_env("ELFBOWL_AIM_STEPPED");
    static float smooth_aim;
    bool stepped = stp && atoi(stp);
    if (stepped) s->aim = smooth_aim;
    bw_shot_pad(s, steer, dt);
    if (stepped) smooth_aim = s->aim, s->aim = roundf(s->aim / 0.01745f) * 0.01745f;
  }
  /* the pointer: a drag pulls (from wherever it landed), the meter showing its power; letting go rolls */
  if (G.ptr_down) {
    if (!G.dragging) G.dragging = true, G.drag_x0 = G.ptr_x, G.drag_y0 = G.ptr_y;
    /* Reserve room to release inside the viewport. Only power scales, so a tap still cancels
     * and the direction of a diagonal drag is independent of the starting height. */
    float span = fminf(BW_MAX_PULL, fmaxf(64, 1080 - G.drag_y0 - 14));
    bw_shot_drag(s, span, G.ptr_x - G.drag_x0, G.ptr_y - G.drag_y0, G.zx, G.zy, G.ax, G.ay, floor);
  } else if (G.dragging) {
    G.dragging = false;
    if (bw_shot_release(s)) {
      bw_sound_play(SND_CLACK, 0.4f, 1.25f);
      throw_ball(1);
    }
  }
}

/* THE NUDGE (bowl.h) while the ball rolls: left / right on the stick or the d-pad (or a finger held on that side of the
 * screen) wind the ball's spin that way; a computer bowler steers with the same push. ELFBOWL_NUDGE_OFF=1 (the nudge
 * check's control) winds the spin as shown but never lets it reach the ball. */
static void nudge_tick(float dt) {
  bw_shot *s = &G.shot;
  const seat_info *st = &G.seat[G.match.up];
  G.roll_t += dt;
  if (G.sim.hit_rack || G.sim.in_gutter || G.sim.crossed) return;
  float dir = 0;
  if (st->kind == SEAT_CPU) {
    float bx, by, bz;
    bw_sim_ball_pos(&G.sim, &bx, &by, &bz);
    t3_vec3 v = cw_body3d_velocity(G.sim.ball);
    dir = cpu_steer(&G.cpu, G.roll_t, bx, bz, v.x * BW_PPM, v.z * BW_PPM, s->curve);
  } else {
    /* right on the pad is the bowler's right (-x), the way + spin bends */
    dir = cw_action_strength(G.match.up, G.right) - cw_action_strength(G.match.up, G.left);
    if (G.ptr_down && dir == 0) dir = G.ptr_x > 960 ? 1.0f : -1.0f;
  }
  bw_shot_nudge(s, dir, dt);
  const char *off = cw_test_env("ELFBOWL_NUDGE_OFF");
  bw_sim_set_nudge(&G.sim, off && atoi(off) ? 0 : s->curve);
}

#define BIG_SCATTER 6 /* pops in one ball that make it a big scatter (a solid strike makes ten or more) */
static void roll_tick(void) {
  bw_sim *s = &G.sim;
  if (s->ev_gutter && G.rolling_sound) {
    bw_sound_stop(SND_ROLL), G.rolling_sound = false;
    bw_sound_play(SND_GUTTER, 0.6f, 1);
    rumble(G.match.up, 0.15f, 0.05f, 140);
    G.seat[G.match.up].gutters++, D.gutters++;
  }
  if (s->ev_bumper) {
    bw_sound_play(SND_BOING, 0.5f, 0.95f + 0.1f * (float)(D.bumper_hits % 3));
    rumble(G.match.up, 0.2f, 0.3f, 120);
    D.bumper_hits++;
  }
  if (s->ev_hit_rack) {
    bw_sound_stop(SND_ROLL), G.rolling_sound = false;
    float power = fminf(1, s->ev_hit_speed / (BW_MAX_SPEED * 0.7f));
    bw_sound_play(SND_PINHIT, 0.45f + power * 0.4f, 0.94f + power * 0.12f);
    bw_sound_play(SND_JINGLE, 0.35f + power * 0.3f, 0.95f + power * 0.1f);
    rumble(G.match.up, 0.25f + 0.45f * power, 0.3f + 0.5f * power, 160 + (int)(200 * power));
  }
  if (s->ev_pins_fell > 0) bw_sound_play(SND_PINCLACK, 0.4f, 0.86f + (float)(bw_sim_standing(s) % 5) * 0.07f);
  /* THE POP (sim.h): each tossed elf flails and whees, a puff of snow and sparkles where it was hit, a clack off a
   * kickback; once the rack is really flying the pad rumbles with it */
  for (int k = 0; k < s->ev_npop; k++) {
    const bw_pop *p = &s->ev_pop[k];
    elves_pop(p->pin, p->power);
    if (!fx_off("puff")) hud_puff(p->x, p->y, p->z, p->power);
    if (p->what == BW_POP_WALL) bw_sound_play(SND_PINCLACK, 0.25f + 0.25f * p->power, 1.15f + 0.1f * (float)(p->pin % 3));
    D.pops++;
  }
  if (s->pops >= BIG_SCATTER && !G.scatter_rumbled) {
    G.scatter_rumbled = true, D.scatter_rumbles++;
    rumble(G.match.up, 0.6f, 0.8f, 520);
  }
  if (G.rolling_sound && bw_sim_ball_speed(s) < 120) bw_sound_stop(SND_ROLL), G.rolling_sound = false;
}

/* the setup card: up / down pick a row, left / right / confirm change it, confirm on Bowl! plays; a tap does the same */
static void setup_change(int row, int dir) {
  if (row < G.players) {
    G.seat[row].helper = !G.seat[row].helper;
    if (G.seat[row].kind != SEAT_CPU) save()->helper_off[row] = !G.seat[row].helper;
    bw_sound_play(SND_HOP, 0.5f, G.seat[row].helper ? 1.15f : 0.9f);
  } else if (row == G.players) {
    G.nframes = G.nframes == 5 ? 10 : 5, save()->nframes = G.nframes;
    bw_sound_play(SND_CLACK, 0.4f, 1.1f);
  }
  (void)dir;
}
static void setup_tick(void) {
  int rows = SETUP_ROWS(G.players);
  if (pressed_any(UI_UP)) G.setup_cursor = (G.setup_cursor + rows - 1) % rows, bw_sound_play(SND_CLACK, 0.25f, 1.3f);
  if (pressed_any(UI_DOWN)) G.setup_cursor = (G.setup_cursor + 1) % rows, bw_sound_play(SND_CLACK, 0.25f, 1.3f);
  bool lr = pressed_any(UI_LEFT) || pressed_any(UI_RIGHT);
  bool ok = pressed_any(UI_OK);
  int tap_row = tapped() ? hud_setup_row_at(G.ptr_x, G.ptr_y) : -1;
  if (tap_row >= 0) G.setup_cursor = tap_row, ok = true;
#if ELFBOWL_AUTOPILOT
  if (G.state_t > 1.2f) G.setup_cursor = rows - 1, ok = true;
#endif
  if (G.state_t < 0.25f) return; /* the press that played is not this card's */
  if (G.setup_cursor == rows - 1) {
    if (ok) {
#if !ELFBOWL_AUTOPILOT
      cw_shell_save_commit();
#endif
      bw_sound_play(SND_JINGLE, 0.5f, 1.1f);
      new_match();
    }
  } else if (lr || ok) setup_change(G.setup_cursor, pressed_any(UI_LEFT) ? -1 : 1);
}

/* ── the tick ───────────────────────────────────────────────────────── */

static void publish(void) {
  D.state = G.state, D.up = G.match.up, D.players = G.players, D.nframes = G.nframes;
  const bw_game *g = &G.match.games[G.match.up];
  D.frame = g->frame, D.ball = g->ball, D.done = G.match.done, D.cursor = G.setup_cursor;
  D.standing = bw_sim_standing(&G.sim);
  for (int p = 0; p < 4; p++) {
    int fr[BW_MAX_FRAMES];
    D.totals[p] = p < G.players ? bw_score(G.match.games[p].rolls, G.match.games[p].nrolls, G.nframes, fr) : 0;
    D.stars[p] = G.seat[p].stars, D.helper[p] = G.seat[p].helper, D.kind[p] = G.seat[p].kind;
    memcpy(D.rolls[p], G.match.games[p].rolls, sizeof D.rolls[p]);
    D.nrolls[p] = G.match.games[p].nrolls;
  }
  D.power_x100 = (int32_t)lroundf((G.shot.power_set ? G.shot.power : G.shot.fill) * 100);
  D.spin_x100 = (int32_t)lroundf(G.shot.curve * 100);
  D.fill_x100 = (int32_t)lroundf(G.shot.fill * 100), D.charging = G.shot.charging, D.sweet = G.shot.sweet;
  D.nudge_used_x100 = (int32_t)lroundf(G.shot.nudge_used * 100);
  D.x_at_pins = G.sim.crossed ? G.sim.x_at_pins : 0;
  D.aim_now = G.shot.aim * 57.29578f;
  D.aim_mrad = (int32_t)lroundf(G.shot.aim * 1000);
  D.power_set = G.shot.power_set;
  D.cycling = G.sim.cycling, D.bumpers_up = G.sim.bumpers_up, D.bumper_rise = dress_bumper_rise();
  D.playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  D.star = G.star, D.ff = G.ff;
  for (int i = 0; i < 10; i++) D.moods[i] = elves_mood(i);
  D.cheers = elves_cheers(), D.voices = elves_voices(), D.fx = G.nfx;
  /* the scatter as it flies: elves up off the deck now (their middles over 80 px, over the deck), and the highest
   * any has been this ball (px its middle rose) */
  D.hats_off = elves_hats_off(), D.airborne = 0;
  for (int i = 0; i < 10; i++) {
    if (G.sim.pins[i].parked || G.sim.pins[i].lifted || !G.sim.rolling) continue; /* thrown, not carried by the pinsetter */
    cw_xform3 x = bw_sim_pin_xform(&G.sim, i);
    float y = x.p.y * BW_PPM, z = x.p.z * BW_PPM;
    if (z > BW_DECK_END_Z) continue;
    if (y > 80) D.airborne++;
    if (G.state == ST_ROLL && y - BW_PIN_H * 0.5f > D.peak_lift) D.peak_lift = (int32_t)(y - BW_PIN_H * 0.5f);
  }
  D.stance = G.seat[G.match.up].stance;
  bw_sim_ball_pos(&G.sim, &D.ball_x, &D.ball_y, &D.ball_z);
  {
    const char *what;
    float worst = view_ground_worst(&G.sim, &D.ground_n, &what);
    D.ground_worst_x1000 = (int32_t)lroundf(worst * 1000);
    snprintf(D.ground_what, sizeof D.ground_what, "%s", what);
  }
  memcpy(D.snd, bw_sound_count, sizeof D.snd);
  memcpy(D.prompt, hud_prompt_text, sizeof D.prompt);
  D.screen = (int32_t)cw_shell_screen_now();
}

/* one step of the match: the screens, the simulation and the camera */
static void match_tick(float dt) {
  G.state_t += dt;
  if (G.msg_t > 0) G.msg_t -= dt;
  switch (G.state) {
  case ST_SETUP: setup_tick(); break;
  case ST_TURN: {
    /* the turn card: it waits until a STRIKE! or SPARE! banner has gone (they never share the screen), then a moment,
     * or the throw button / a tap to go on */
    if (G.msg_t <= 0) G.card_t += dt;
    bool cpu = G.seat[G.match.up].kind == SEAT_CPU;
    float wait = G.turn_card ? (cpu ? 0.9f : 1.2f) : 0.6f;
    if (G.card_t > wait || (G.card_t > 0.3f && !cpu && (pressed(G.thr) || tapped()))) G.state = ST_AIM, G.state_t = 0, view_camera_release();
    star_tick(dt);
    break;
  }
  case ST_AIM:
    star_tick(dt);
    aim_tick(dt);
    break;
  case ST_ROLL: nudge_tick(dt); break;
  default: break;
  }
  if (G.power_shown > 0) G.power_shown -= dt;
  bool ended = bw_sim_step(&G.sim, dt);
  if (!view_ground_cam()) view_camera_update(G.camera, &G.sim, dt);
  /* the launcher art's staged camera (tools/make-art.sh): ELFBOWL_COVER="ex,ey,ez,tx,ty,tz,fov" in the alley's px */
  const char *cov = cw_test_env("ELFBOWL_COVER");
  if (cov && *cov) {
    float c[7] = { 0, 0, 0, 0, 0, 0, 40 };
    if (sscanf(cov, "%f,%f,%f,%f,%f,%f,%f", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &c[6]) < 6) CW_FATAL("ELFBOWL_COVER: want ex,ey,ez,tx,ty,tz[,fov], got %s", cov);
    cw_node3d_set_position(G.camera, (t3_vec3){ VW(c[0]), VW(c[1]), VW(c[2]) });
    cw_node3d_look_at(G.camera, (t3_vec3){ VW(c[3]), VW(c[4]), VW(c[5]) }, (t3_vec3){ 0, 1, 0 });
    cw_node_set(G.camera, "fov", cw_val_float(c[6]));
    elves_face(c[0], c[2]);
  }
  if (G.state == ST_ROLL) {
    roll_tick();
    if (ended) end_of_ball();
  }
}

/* a person (any seat that is not a computer bowler) pressed throw, or tapped the screen */
static bool person_pressed(void) {
  for (int p = 0; p < G.players; p++)
    if (G.seat[p].kind != SEAT_CPU && cw_action_just_pressed(p, G.thr)) return true;
  return cw_action_just_pressed(WATCHER, G.thr) || tapped();
}

static void fixed_update(void *u, double dt_d) {
  (void)u;
  float dt = (float)dt_d;
  G.ticks++;
  if (!cw_shell_update()) {
    publish();
    return;
  }
  if (!G.in_match || !G.built) return;
  read_pointer();
  screen_axes();
  bw_music(0.32f);
  /* a computer bowler's ball: any person's throw button or a tap plays it out three times as fast */
  if (G.seat[G.match.up].kind == SEAT_CPU && (G.state == ST_TURN || G.state == ST_AIM || G.state == ST_ROLL) && !G.ff && person_pressed()) {
    G.ff = true, D.ff_balls++;
    bw_sound_play(SND_CLACK, 0.3f, 1.4f);
  }
  int reps = G.ff ? 3 : 1;
  for (int r = 0; r < reps; r++) {
    match_tick(dt);
    if (!G.ff) break; /* the fast ball ended: the next one starts at its own pace */
  }
  if (G.state == ST_DONE) {
    bool again = pressed_any(G.thr) || tapped();
#if ELFBOWL_AUTOPILOT
    again = G.state_t > 6;
#endif
    if (G.state_t > 1.2f && again) new_match();
    else if (G.state_t > 1.2f && pressed_any(UI_BACK)) open_setup();
  }
  hud_tick(dt);
  publish();
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  if (G.built && view_ground_camera(G.camera)) {
    float b[10][4];
    int n = view_ground_bases(&G.sim, b, 10);
    memset(D.bases, 0, sizeof D.bases);
    for (int i = 0; i < n; i++) {
      cw_vec2 c = to_screen(b[i][0], b[i][1], b[i][2]), e = to_screen(b[i][0] + fabsf(b[i][3]), b[i][1], b[i][2]);
      D.bases[i * 3] = c.x, D.bases[i * 3 + 1] = c.y, D.bases[i * 3 + 2] = copysignf(fabsf(e.x - c.x), b[i][3]);
    }
  }
  if (G.sim_built && G.built) {
    static double last;
    double now = cw_time();
    view_sync(&G.sim, last > 0 ? (float)fmin(0.1, now - last) : 0.016f);
    last = now;
  }
  const char *nh = cw_test_env("ELFBOWL_NO_HUD");
  bool no_hud = (nh && atoi(nh)) || view_ground_cam();
  if (G.in_match && cw_shell_hud_shown() && !no_hud) {
    cw_r2d_begin(NULL);
    hud_draw();
    cw_r2d_end();
  }
  /* The probes already reflect the room. Auto avoids a second full-screen
   * ray march and multisampled HDR while keeping the UI at native resolution. */
  static int auto_post = -1;
  int automatic = cw_quality_is_auto();
  if (auto_post != automatic) {
    cw_node post = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Main/Post");
    if (cw_node_valid(post)) {
      cw_node_set(post, "ssr", cw_val_bool(!automatic));
      cw_node_set(post, "msaa", cw_val_int(automatic ? 1 : 4));
      auto_post = automatic;
    }
  }
  cw_quality_auto_measure(cw_shell_screen_now() == CW_SHELL_PLAY);
  cw_shell_draw();
}

/* the title's backdrop: the alley behind the menus */
static void draw_page(int index, cw_vec2 canvas, void *u) {
  (void)index, (void)u;
  hud_page(canvas);
}

/* ── start up ───────────────────────────────────────────────────────── */

/* The warm-up, a step a frame under the loading screen. Its first call shares the frame of init: it only finds the
 * scene's nodes. Then the HUD font's glyphs and the slowest textures (tex.c), about 20 ms of them a frame, in the order
 * the alley used to make them in one go, and then the alley a part a frame (view_build_step, nine parts). The bar:
 * the glyphs a tenth, the textures half, the parts the rest. */
static bool warmup(void *u) {
  (void)u;
  enum { FIRST = 32, LAST = 126, PARTS = 9, BAR = 1000 };
  static int phase, glyph = FIRST, parts;
  int done = 0, total = 1;
  switch (phase) {
  case 0: {
    cw_node root = cw_tree_root(cw_scene_app_tree());
    G.camera = cw_node_get(root, "Main/Camera");
    if (!cw_node_valid(G.camera)) CW_FATAL("elfbowl: the scene has no Camera");
    view_init(cw_node_get(root, "Main"));
    view_camera(G.camera);
    phase = 1;
    break;
  }
  case 1: {
    uint64_t t0 = cw_profile_now_ns();
    while (glyph <= LAST && (double)(cw_profile_now_ns() - t0) / 1e6 < 20) cw_font_preload_range(G.font, glyph, glyph), glyph++;
    if (glyph > LAST) phase = 2;
    break;
  }
  case 2:
    if (bw_tex_prebake_step(20, &done, &total)) phase = 3;
    break;
  default:
    parts++;
    if (view_build_step()) G.built = true;
    break;
  }
  if (phase >= 3) done = total = 1;
  int bar = BAR / 10 * (glyph - FIRST) / (LAST - FIRST + 1) + (phase >= 2 ? BAR / 2 * done / total : 0) + (BAR * 2 / 5) * parts / PARTS;
  cw_loading_set(bar, BAR, CW_LOAD_TEXTURES);
  return G.built;
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  G.left = cw_action_find("aim_left"), G.right = cw_action_find("aim_right"), 
  G.thr = cw_action_find("throw"), G.step_l = cw_action_find("step_left"), G.step_r = cw_action_find("step_right");
  G.font = cw_font_load("fonts/AtkinsonBold.ttf", &(cw_font_desc){ .sdf_padding = 10 });
  cw_prompt_set_font(G.font);
  static const char *const TITLE_ITEMS[2] = { "How to play", NULL };
  cw_shell_desc d = { .title = "JINGLE PINS", .subtitle = "bowling with the elves", .max_players = 4, .shared_screen = true, .cpu_seats = true, .hot_seats = true,
                      .game_save_size = sizeof(save_data), .game_save_version = 1, .start = start, .quit = shell_quit, .sound = shell_sound,
                      .pause_items = { PAUSE_ITEMS[0], PAUSE_ITEMS[1] }, .pause_item = pause_item,
                      .title_items = { TITLE_ITEMS[0], TITLE_ITEMS[1] }, .draw_page = draw_page, .menu_update = menu_update,
                      .prompts_setting = true, /* the help line at the foot of the screen */
                      .font = G.font, .accent = (cw_color){ 0.98f, 0.80f, 0.30f, 1 } };
  for (int s = 0; s < 4; s++) d.seat_names[s] = seat_name(s), d.seat_colors[s] = seat_color(s);
  /* graphics start on Auto (at the host's preferred preset's rung, else High's); a saved choice wins */
  cw_quality_auto(true, 16.7f);
  cw_shell_init(&d);
  UI_UP = cw_action_find("ui_up"), UI_DOWN = cw_action_find("ui_down"), UI_LEFT = cw_action_find("ui_left"), UI_RIGHT = cw_action_find("ui_right");
  UI_OK = cw_action_find("ui_accept"), UI_BACK = cw_action_find("ui_back");
  bw_sound_init();
  hud_init(G.font);
  bw_sim_build(&G.sim, false);
  G.sim_built = true;
  bw_match_new(&G.match, 1, 5);
  bw_shot_reset(&G.shot);
  G.players = 1, G.nframes = 5, G.state = ST_SETUP, G.star = -1;
  struct { const char *n; int32_t *p; int count; } F[] = {
    { "game.state", &D.state, 1 }, { "game.up", &D.up, 1 }, { "game.players", &D.players, 1 }, { "game.nframes", &D.nframes, 1 },
    { "game.frame", &D.frame, 1 }, { "game.ball", &D.ball, 1 }, { "game.done", &D.done, 1 }, { "game.standing", &D.standing, 1 },
    { "game.throws", &D.throws, 1 }, { "game.cpu_throws", &D.cpu_throws, 1 }, { "game.pad_throws", &D.pad_throws, 1 },
    { "game.touch_throws", &D.touch_throws, 1 }, { "game.strikes", &D.strikes, 1 }, { "game.spares", &D.spares, 1 },
    { "game.gutters", &D.gutters, 1 }, { "game.bumper_hits", &D.bumper_hits, 1 }, { "game.stars", D.stars, 4 }, { "game.totals", D.totals, 4 },
    { "game.helper", D.helper, 4 }, { "game.kind", D.kind, 4 }, { "game.cursor", &D.cursor, 1 }, { "game.bumpers_up", &D.bumpers_up, 1 },
    { "game.balls", &D.balls, 1 }, { "game.games", &D.games, 1 }, { "game.turns", &D.turns, 1 }, { "game.rolls0", D.rolls[0], BW_MAX_ROLLS },
    { "game.rolls1", D.rolls[1], BW_MAX_ROLLS }, { "game.nrolls", D.nrolls, 4 }, { "sim.cycling", &D.cycling, 1 }, { "game.playing", &D.playing, 1 },
    { "fx.rumbles", &D.rumbles, 1 }, { "fx.particles", &D.fx, 1 }, { "elves.moods", D.moods, 10 }, { "elves.cheers", &D.cheers, 1 },
    { "elves.voices", &D.voices, 1 }, { "elves.star", &D.star, 1 }, { "game.ff_balls", &D.ff_balls, 1 }, { "game.ff", &D.ff, 1 }, { "shot.power_x100", &D.power_x100, 1 }, { "shot.spin_x100", &D.spin_x100, 1 },
    { "shot.aim_mrad", &D.aim_mrad, 1 }, { "shot.fill_x100", &D.fill_x100, 1 }, { "shot.charging", &D.charging, 1 }, { "shot.sweet", &D.sweet, 1 },
    { "shot.nudge_used_x100", &D.nudge_used_x100, 1 }, { "ball.launch_speed", &D.launch_speed, 1 }, { "shot.power_set", &D.power_set, 1 }, { "snd.count", D.snd, SND_COUNT },
    { "elves.pops", &D.pops, 1 }, { "fx.scatter_rumbles", &D.scatter_rumbles, 1 }, { "elves.hats_off", &D.hats_off, 1 },
    { "elves.peak_lift", &D.peak_lift, 1 }, { "elves.airborne", &D.airborne, 1 },
  };
  for (int i = 0; i < (int)(sizeof F / sizeof F[0]); i++) cw_debug_field(F[i].n, F[i].p, CW_DBG_I32, F[i].count);
  cw_debug_f32("ball.x", &D.ball_x);
  cw_debug_f32("ball.y", &D.ball_y);
  cw_debug_f32("ball.z", &D.ball_z);
  cw_debug_f32("ball.x_at_pins", &D.x_at_pins); /* where the ball reached the rack's front this ball (0 until it has) */
  cw_debug_f32("shot.stance", &D.stance);
  cw_debug_f32("shot.aim_deg", &D.aim_now); /* the line now, degrees (the aim check) */
  cw_debug_f32("bumpers.rise", &D.bumper_rise);
  cw_debug_i32("ground.n", &D.ground_n);
  cw_debug_i32("ground.worst_x1000", &D.ground_worst_x1000);
  cw_debug_field("ground.bases", D.bases, CW_DBG_F32, 30);
  cw_debug_field("ground.what", D.ground_what, CW_DBG_BYTES, sizeof D.ground_what);
  cw_debug_field("hud.prompt", D.prompt, CW_DBG_BYTES, sizeof D.prompt);
  cw_debug_i32("shell.screen_now", &D.screen);
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Jingle Pins", .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup, .fixed_update = fixed_update,
                             .render = render, .touch_pointer = false };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
