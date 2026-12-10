/* snowball (codename): up to four snowmen in a snowball fight on one shared screen, on cartwheel.
 *
 * The flow: the engine's shell (title, join with CPU seats, pause, settings), then the ready card (the snowmen stand
 * in the yard and can walk about; each person says ready and picks big or small aim help), the 3-2-1, a round, and
 * the awards. On the title a round of computer snowmen plays behind the menu.
 *
 *   snowball_auto plays itself: computer snowmen in every seat, round after round.
 * Test switches (cw_test_env): SNOWBALL_SEATS=p,c0,c0,c0 starts from the title with those seats (p a person on the
 * next pad, c0..c2 a computer snowman); SNOWBALL_NO_HUD=1 draws the yard alone (art); SNOWBALL_COVER=ex,ey,ez,tx,ty,tz[,fov]
 * puts the camera there (art); SNOWBALL_CAM_FAR=<m> the round camera's widest view and SNOWBALL_NO_LEASH=1 lets the snowmen walk apart freely (the framing check's control); SNOWBALL_ROUND=<seconds> sets the round's length; SNOWBALL_SEED=<n> the round's seed;
 * SNOWBALL_ALONE=1 leaves the join screen's seats empty on a first run and lets a round start with fewer than
 * three snowmen (0.6.0's empty yard: the solo gate's control); SNOWBALL_OLD_THROW=1 the
 * 0.6.0 throw and its look (the throw gate's control). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/profile.h"
#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/math.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/surface.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "hud.h"
#include "world.h"

enum { M_TITLE, M_READY, M_PLAY, M_AWARDS };

/* seats_set: the join screen's seats have had their first-run default (the computer snowmen below); a save from before
 * it reads 0 here (the shell keeps the bytes a struct shares with a longer one and zeros the rest) */
typedef struct save_data { uint8_t aim_small[MAXP]; int32_t rounds, best_stars; uint8_t seats_set, pad_[3]; } save_data;

game_view G;
static cw_action A_MOVE[4], A_AIM[4], A_THROW, A_SLIDE, A_HELP;

static int round_choice = 1; /* 60, 90, 120 s */
static const char *const ROUND_CHOICES[] = { "Short (1 min)", "Normal (1.5 min)", "Long (2 min)" };
static const cw_shell_setting SETTINGS[] = { { .label = "Round", .key = "round", .value = &round_choice, .choices = ROUND_CHOICES, .count = 3 } };

static save_data *save(void) { return (save_data *)cw_shell_game_save(); }
static void default_seats(void);

static uint32_t next_seed(void) {
  const char *v = cw_test_env("SNOWBALL_SEED");
  if (v && *v) return (uint32_t)atoi(v);
  G.seed = G.seed * 1103515245u + 12345u;
  return G.seed;
}

static int round_ticks(void) {
  const char *v = cw_test_env("SNOWBALL_ROUND");
  if (v && *v && atoi(v) > 0) return atoi(v) * TICK_HZ;
  static const int T[3] = { 60, 90, 120 };
  return T[round_choice < 0 || round_choice > 2 ? 1 : round_choice] * TICK_HZ;
}

/* a new round in the yard with the match's seats; ready: the ready card first */
static void new_round(bool ready_card) {
  sim_init(&G.S, G.players, next_seed());
  G.S.clock = round_ticks();
  for (int i = 0; i < G.players; i++) {
    G.S.p[i].aim_help = G.cpu[i] < 0 ? !save()->aim_small[i] : false;
    G.S.p[i].exact_aim = G.cpu[i] >= 0;
    cpu_reset(&G.mem[i], i, G.S.rng);
    G.ready[i] = G.cpu[i] >= 0;
  }
  G.S.hold = ready_card;
  { const char *v = cw_test_env("SNOWBALL_NO_LEASH"); G.S.no_leash = v && *v && strcmp(v, "0") != 0; }
  { const char *v = cw_test_env("SNOWBALL_OLD_THROW"); G.S.old_throw = v && *v && strcmp(v, "0") != 0; }
  G.P = G.S;
  G.mode = ready_card ? M_READY : M_PLAY;
  G.mode_ticks = 0;
  G.awards_ticks = 0;
  world_reset(&G.S);
  hud_reset();
}

/* a snowball fight needs somebody to throw at: a round never starts with fewer than MIN_SNOWMEN snowmen. When the
 * seats the join screen sent are fewer (a person alone who turned the computer seats off), Easy computer snowmen
 * fill the next seats for the round. SNOWBALL_ALONE=1 (a test switch, the solo gate's control) lets a round start
 * with the seats as they came. */
#define MIN_SNOWMEN 3
static bool alone_test(void) {
  const char *v = cw_test_env("SNOWBALL_ALONE");
  return v && *v && strcmp(v, "0") != 0;
}
static void start(int players, void *u) {
  (void)u;
  G.players = players > MAXP ? MAXP : players;
  for (int i = 0; i < G.players; i++) {
    cw_shell_cpu_level lv;
    G.cpu[i] = cw_shell_seat_cpu(i, &lv) ? (int)lv : -1;
    G.human[i] = G.cpu[i] < 0;
  }
  if (!alone_test())
    while (G.players < MIN_SNOWMEN) G.cpu[G.players] = CW_SHELL_CPU_EASY, G.human[G.players] = false, G.players++;
  for (int i = G.players; i < MAXP; i++) G.cpu[i] = -1, G.human[i] = false;
#ifdef SNOWBALL_AUTOPILOT
  new_round(false);
#else
  new_round(true);
#endif
  fx_music(2);
}

static void players_changed(int players, void *u) {
  (void)u;
  start(players, NULL);
}

static void pause_item(int index, void *u) {
  (void)u;
  if (index == 0) new_round(true);
}

static void quit(void *u) {
  (void)u;
  G.mode = M_TITLE;
  new_round(false);
  G.attract = true;
}

/* ── the shell's sounds and music ── */
static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  cw_audio_play(fx_menu_sound(s == CW_SHELL_SND_MOVE ? 0 : s == CW_SHELL_SND_BACK ? 2 : 1), &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = 0.7f });
}
static void shell_screen(cw_shell_screen from, cw_shell_screen to, void *u) {
  (void)from, (void)u;
  if (to == CW_SHELL_TITLE || to == CW_SHELL_JOIN || to == CW_SHELL_PAGE) fx_music(1);
  else if (to == CW_SHELL_PLAY) fx_music(G.S.storm ? 3 : 2);
}

/* ── the attract round behind the title ── */
static void attract_tick(void) {
  if (!G.attract) {
    G.attract = true;
    G.players = MAXP;
    for (int i = 0; i < MAXP; i++) G.cpu[i] = 1, G.human[i] = false;
    new_round(false);
    G.S.clock = 120 * TICK_HZ;
  }
  G.alpha_acc = 0;
  G.P = G.S;
  sb_input in[MAXP];
  for (int i = 0; i < G.S.players; i++) in[i] = cpu_think(&G.S, i, 1, &G.mem[i], G.human);
  sim_step(&G.S, in);
  if (G.S.state == ST_END && G.S.state_ticks > 4 * TICK_HZ) G.attract = false; /* another */
  world_events(&G.S);
  fx_events_quiet(&G.S);
}

static int parse_seats(const char *v, int seats[MAXP]) {
  int n = 0;
  for (const char *c = v; *c && n < MAXP;) {
    if (*c == 'p') seats[n++] = CW_SHELL_SEAT_PAD;
    else if (*c == 'c' && c[1] >= '0' && c[1] <= '2') seats[n++] = c[1] - '0', c++;
    else CW_FATAL("SNOWBALL_SEATS=%s: seats are p (a person on a pad) or c0..c2 (a computer snowman), split by , or :", v);
    c++;
    if (*c == ',' || *c == ':') c++;
  }
  return n;
}

static void menu_update(cw_shell_screen screen, void *u) {
  (void)u;
  hud_cover_hook();
  /* the first-run seats, once a test's switches have had their chance to arrive (from frame 2) and before the join
   * screen first opens (it opens from the title) */
  if (screen == CW_SHELL_TITLE && cw_frame_index() >= 4) default_seats();
  if (screen == CW_SHELL_TITLE || screen == CW_SHELL_JOIN || screen == CW_SHELL_PAGE) {
    if (!G.started_by_test && screen == CW_SHELL_TITLE) {
      const char *v = cw_test_env("SNOWBALL_SEATS");
      int seats[MAXP], n = 0;
#ifdef SNOWBALL_AUTOPILOT
      /* the default seats once a test's switches have had their chance to arrive (they come from frame 2) */
      if ((!v || !*v) && cw_frame_index() < 4) return;
      if (!v || !*v) v = "c1,c1,c1,c1";
#endif
      if (v && *v) n = parse_seats(v, seats);
      if (n) {
        G.started_by_test = true;
        G.attract = false;
        cw_shell_start_seats(n, seats);
        return;
      }
    }
    if (G.mode == M_TITLE) attract_tick();
  }
}

/* ── play ── */

static void cpu_seats(void) {
  for (int i = 0; i < G.players; i++) {
    if (G.cpu[i] < 0) continue;
    sb_input c = cpu_think(&G.S, i, G.cpu[i], &G.mem[i], G.human);
    cw_action_value v[3] = { { A_THROW, c.throw_held ? 1.0f : 0 }, { A_SLIDE, c.slide ? 1.0f : 0 }, { A_HELP, 0 } };
    cw_input_set_actions(i, v, 3);
    cw_input_set_vector(i, A_MOVE[0], A_MOVE[1], A_MOVE[2], A_MOVE[3], (cw_vec2){ c.mx, c.mz });
    cw_input_set_vector(i, A_AIM[0], A_AIM[1], A_AIM[2], A_AIM[3], (cw_vec2){ c.ax, c.az });
  }
}

static sb_input read_seat(int i) {
  cw_vec2 m = cw_input_vector(i, A_MOVE[0], A_MOVE[1], A_MOVE[2], A_MOVE[3], CW_DEADZONE_SCALED_RADIAL, 0.2f);
  cw_vec2 a = cw_input_vector(i, A_AIM[0], A_AIM[1], A_AIM[2], A_AIM[3], CW_DEADZONE_RADIAL, 0.3f);
  sb_input in = { m.x, m.y, a.x, a.y, cw_action_pressed(i, A_THROW), cw_action_just_pressed(i, A_SLIDE) };
  return in;
}

/* art staging (SNOWBALL_POSE=1, a test switch): the snowmen held in a group in the middle of the yard, facing each
 * other, throwing as they please, with a gift and a star beside them: the frames the cover and the icon are made from */
static void pose_pin(void) {
  static const float P[MAXP][3] = { { -2.6f, 2.2f, 1.2f }, { 2.4f, 2.0f, 2.0f }, { -0.6f, 0.2f, 1.45f }, { 1.3f, -0.6f, 1.75f } };
  for (int i = 0; i < G.S.players && i < MAXP; i++) {
    snowman *p = &G.S.p[i];
    p->x = P[i][0], p->z = P[i][1], p->vx = p->vz = 0;
    if (!p->throw_anim || p->throw_anim > 30) p->face = P[i][2];
  }
  if (!G.S.g[0].live) G.S.g[0] = (gift){ true, 0.1f, 2.3f, GIFT_TRIPLE, 30, 0 };
  else G.S.g[0].age = 30;
  if (!G.S.s[0].live) G.S.s[0] = (star){ true, -3.4f, 0.3f, 0, 100, 1 };
  else G.S.s[0].age = 100;
}

static void fixed_update(void *u, double dt) {
  (void)u, (void)dt;
  if (!cw_shell_update()) return;
  if (G.mode == M_TITLE) return; /* the shell is still bringing the match up */
  G.mode_ticks++;
  cpu_seats();
  sb_input in[MAXP];
  memset(in, 0, sizeof in);
  for (int i = 0; i < G.players; i++) in[i] = read_seat(i);
  if (G.mode == M_READY) {
    /* the ready card: each person presses throw to say ready, help to switch their aim help */
    bool all = true;
    for (int i = 0; i < G.players; i++) {
      if (G.cpu[i] >= 0) continue;
      if (cw_action_just_pressed(i, A_HELP)) {
        save()->aim_small[i] ^= 1;
        G.S.p[i].aim_help = !save()->aim_small[i];
        cw_shell_save_commit();
        cw_audio_play(fx_menu_sound(0), &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = 0.7f });
      }
      if (cw_action_just_pressed(i, A_THROW) && !G.ready[i]) {
        G.ready[i] = true;
        cw_audio_play(fx_menu_sound(1), &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = 0.8f });
      }
      all = all && G.ready[i];
      in[i].throw_held = false;
    }
    if (all || G.mode_ticks > 30 * TICK_HZ) G.S.hold = false, G.mode = M_PLAY, G.mode_ticks = 0;
  }
  G.alpha_acc = 0;
  G.P = G.S;
  sim_step(&G.S, in);
  { const char *pose = cw_test_env("SNOWBALL_POSE"); if (pose && *pose && strcmp(pose, "0") != 0) pose_pin(); }
  world_events(&G.S);
  fx_events(&G.S);
  hud_events(&G.S);
  if (G.S.state == ST_PLAY && G.S.storm) fx_music(3);
  if (G.mode == M_PLAY && G.S.state == ST_END && G.S.state_ticks >= END_TICKS) {
    G.mode = M_AWARDS, G.mode_ticks = 0;
    save()->rounds++;
    for (int i = 0; i < G.players; i++)
      if (G.S.p[i].stars > save()->best_stars) save()->best_stars = G.S.p[i].stars;
    cw_shell_save_commit();
    fx_music(4);
    G.rounds++;
  }
  if (G.mode == M_AWARDS) {
    G.awards_ticks++;
#ifdef SNOWBALL_AUTOPILOT
    if (G.awards_ticks > 6 * TICK_HZ) new_round(false), fx_music(2);
#else
    if (G.awards_ticks > TICK_HZ)
      for (int i = 0; i < G.players; i++)
        if (G.cpu[i] < 0 && cw_action_just_pressed(i, cw_action_find("ui_accept"))) { new_round(true); fx_music(2); break; }
#endif
  }
  world_set_awards(&G.S, G.mode == M_AWARDS);
  G.tick_hash = G.S.hash;
  G.state_dbg = G.mode * 10 + G.S.state;
  for (int i = 0; i < MAXP; i++) {
    G.stars_dbg[i] = i < G.players ? G.S.p[i].stars : -1;
    G.hits_dbg[i] = i < G.players ? G.S.p[i].hits : -1;
    G.pos_dbg[i * 2] = (int32_t)(G.S.p[i].x * 100), G.pos_dbg[i * 2 + 1] = (int32_t)(G.S.p[i].z * 100);
    G.award_dbg[i] = G.S.state == ST_END ? G.S.award[i] : -1;
  }
  G.clock_dbg = G.S.clock;
}

static void update(void *u, double dt) {
  (void)u;
  hud_prompt_pad();
  bool ticking = cw_shell_screen_now() == CW_SHELL_PLAY || G.mode == M_TITLE;
  G.alpha_acc += (float)dt;
  float alpha = cw_clampf(G.alpha_acc * TICK_HZ, 0, 1);
  world_update(&G.S, &G.P, ticking ? alpha : 1, (float)dt);
  fx_update(&G.S, (float)dt);
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = false });
  cw_vec2 cs = cw_r2d_canvas_size();
  hud_audit_begin(cs);
  if (cw_shell_hud_shown() && !hud_hidden()) {
    if (G.mode == M_READY) hud_draw_ready(cs);
    else if (G.mode == M_PLAY) hud_draw_play(cs);
    else if (G.mode == M_AWARDS) hud_draw_awards(cs);
  }
  cw_r2d_end();
  cw_shell_draw(); /* the menus' backdrop and the title's pages (hud.c) are noted too */
  hud_audit_end();
  cw_quality_auto_measure(cw_shell_screen_now() == CW_SHELL_PLAY && G.mode == M_PLAY);
}

static void draw_background(cw_shell_screen screen, cw_vec2 canvas, void *u) {
  (void)u;
  hud_draw_menu_backdrop(screen, canvas);
}

static void title_page(int index, cw_vec2 canvas, void *u) {
  (void)u;
  if (index == 0) hud_draw_how_to(canvas);
  else hud_draw_credits(canvas);
}

/* The warm-up, a step a frame under the loading screen: the yard in four steps (world.c), the effects, then the fonts'
 * glyphs about 20 ms of them a frame. Its first call shares the frame of init, so it only names the stage. */
static cw_node level_node;
static bool warmup(void *u) {
  (void)u;
  enum { YARD = 4, BEFORE_GLYPHS = 1 + YARD + 1 }; /* the init's frame, the yard, the effects */
  static int step;
  static bool yard;
  int done, total;
  if (step == 0) {
    step++;
  } else if (!yard) {
    yard = world_init_step(level_node);
    step++;
  } else if (step < BEFORE_GLYPHS) {
    fx_init(level_node);
    step++;
  } else {
    bool all = hud_warmup_step(20, &done, &total);
    cw_loading_set(BEFORE_GLYPHS + done, BEFORE_GLYPHS + total, CW_LOAD_TEXTURES);
    return all;
  }
  cw_loading_set(step, BEFORE_GLYPHS + HUD_WARM_GLYPHS, CW_LOAD_MESHES);
  return false;
}

/* The first time the game runs, the join screen's other three seats hold Easy computer snowmen, so a child who joins
 * alone and presses Start plays against three snowmen; a person who joins takes one over, and up / down on a seat
 * turns it off or changes its level (the shell keeps the choice for next time). The shell has no call for a default
 * seat setup, so this writes its saved join setup (shell_save.seats in the engine's src/shell/shell.c: three bits a
 * seat, 0 empty, 1 a hot seat, 2 + the level a computer) once, after checking the block is the layout it expects
 * (the magic "WSHL" and shell save version 1); any other layout stops the game here rather than guess. */
#define SHELL_SAVE_MAGIC 0x4c485357u
#define SHELL_SAVE_SEATS 26 /* offsetof(shell_save, seats) */
static void default_seats(void) {
  static bool done;
  if (done) return;
  done = true;
  bool alone = alone_test();
  if (save()->seats_set && !alone) return;
  uint8_t *b = (uint8_t *)cw_shell_save_region();
  uint32_t magic;
  uint16_t version;
  memcpy(&magic, b, 4), memcpy(&version, b + 4, 2);
  if (magic != SHELL_SAVE_MAGIC || version != 1 || (uint8_t *)cw_shell_game_save() != b + SHELL_SAVE_SEATS + 6)
    CW_FATAL("snowball: the shell's save block is not the layout default_seats knows (magic %08x, version %u)", magic, version);
  uint32_t w = (uint32_t)b[SHELL_SAVE_SEATS] | (uint32_t)b[SHELL_SAVE_SEATS + 1] << 8 | (uint32_t)b[SHELL_SAVE_SEATS + 2] << 16;
  for (int s = 1; s < MAXP; s++)
    if (alone) w &= ~(7u << (3 * s)); /* the control: 0.6.0's first run, every seat empty (a host may keep the save) */
    else if (((w >> (3 * s)) & 7u) == 0) w |= (2u + CW_SHELL_CPU_EASY) << (3 * s);
  for (int i = 0; i < 3; i++) b[SHELL_SAVE_SEATS + i] = (uint8_t)(w >> (8 * i));
  save()->seats_set = !alone;
  cw_shell_save_commit();
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  const char *mv[4] = { "move_left", "move_right", "move_up", "move_down" }, *am[4] = { "aim_left", "aim_right", "aim_up", "aim_down" };
  for (int i = 0; i < 4; i++) {
    A_MOVE[i] = cw_action_find(mv[i]), A_AIM[i] = cw_action_find(am[i]);
    if (A_MOVE[i] < 0 || A_AIM[i] < 0) CW_FATAL("snowball: project.cwproj has no %s / %s", mv[i], am[i]);
  }
  A_THROW = cw_action_find("throw"), A_SLIDE = cw_action_find("slide"), A_HELP = cw_action_find("help");
  if (A_THROW < 0 || A_SLIDE < 0 || A_HELP < 0) CW_FATAL("snowball: project.cwproj lacks throw, slide or help");
  G.a_throw = A_THROW, G.a_slide = A_SLIDE, G.a_help = A_HELP;
  cw_shell_desc d = { .title = "Snowpal Scramble", .subtitle = "a snowball fight for up to four snowmen", .max_players = MAXP, .shared_screen = true,
                      .game_save_size = sizeof(save_data), .game_save_version = 1, .start = start, .quit = quit,
                      .pause_items = { "New round" }, .pause_item = pause_item, .players_changed = players_changed,
                      .sound = shell_sound, .screen_changed = shell_screen, .draw_background = draw_background,
                      .cpu_seats = true, .title_items = { "How to play", "Credits" }, .draw_page = title_page,
                      .menu_update = menu_update, .settings_items = SETTINGS, .settings_item_count = 1,
                      .prompts_setting = true, /* the throw and slide prompts under a newcomer */
                      .accent = cw_hex(0xffd23fff), .selection = CW_SHELL_SELECT_INVERSE, .selection_text = cw_hex(0x0b2a5bff) };
  for (int i = 0; i < MAXP; i++) d.seat_names[i] = SEAT_NAME[i], d.seat_colors[i] = cw_hex(SEAT_HEX[i]);
  hud_init();
  d.font = hud_font_ui();
  /* graphics start on Auto (at the host's preferred preset's rung, else High's); a saved choice wins */
  cw_quality_auto(true, 0);
  cw_shell_init(&d);
  fx_sounds_init();
  cw_node root = cw_tree_root(cw_scene_app_tree());
  cw_node level = cw_node_get(root, "Level");
  if (!cw_node_valid(level)) CW_FATAL("snowball: main.cwscene has no Level");
  level_node = level; /* the yard and the effects are built in the warm-up (warmup), under the loading screen */
  G.seed = 20261208u;
  G.mode = M_TITLE;
  cw_debug_i32("game.state", &G.state_dbg); /* mode * 10 + the round's state (ST_COUNT 0, ST_PLAY 1, ST_END 2) */
  cw_debug_i32("game.clock", &G.clock_dbg);
  cw_debug_i32("game.rounds", &G.rounds);
  cw_debug_i32("game.players", &G.players);
  cw_debug_u32("game.hash", &G.tick_hash);
  cw_debug_field("player.stars", G.stars_dbg, CW_DBG_I32, MAXP);
  cw_debug_field("player.hits", G.hits_dbg, CW_DBG_I32, MAXP);
  cw_debug_field("player.pos", G.pos_dbg, CW_DBG_I32, MAXP * 2);
  cw_debug_field("player.award", G.award_dbg, CW_DBG_I32, MAXP);
  cw_debug_field("player.cpu", G.cpu, CW_DBG_I32, MAXP);
  cw_debug_field("world.stats", g_world_stats, CW_DBG_I32, 8);
  cw_debug_i32("fx.rumbles", &g_fx_rumbles);
  cw_debug_i32("fx.flash_max", &g_fx_flash_max);
  hud_debug_fields();
  world_debug_fields();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static const cw_surface_param sparkle[] = { { "time", CW_SURFACE_FLOAT }, { "sun", CW_SURFACE_VEC4, .value = { 0.3f, 0.8f, 0.5f, 0 } } };
  if (!cw_surface_register(&(cw_surface_desc){ .name = "sparkle", .params = sparkle, .param_count = 2 })) CW_FATAL("snowball: the sparkle surface did not register");
  static cw_app_desc app = { .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup, .fixed_update = fixed_update,
                             .update = update, .render = render };
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
