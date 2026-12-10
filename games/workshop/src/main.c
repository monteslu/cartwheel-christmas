/* workshop (codename), "Elf Toyworks": a toy workshop rush for one to four elves on one shared screen, on cartwheel.
 *
 * The flow: the engine's shell (title, join with computer seats, pause, settings), then the ready card (the elves stand
 * in the workshop and can walk about; left and right pick the night; each person says ready), the 3-2-1, a night,
 * the sleigh flying off, and the results. On the title computer elves work a night behind the menu.
 *
 *   workshop_auto plays itself: computer elves in every seat, night after night.
 * Test switches (cw_test_env): WS_SEATS=p,c0,c1 starts from the title with those seats (p a person on the next pad,
 * c0..c2 a computer elf); WS_NIGHT=<1..3> the night; WS_SEED=<n> its seed; WS_SECS=<n> its length; WS_NO_HUD=1 the
 * workshop alone (art); WS_COVER=ex,ey,ez,tx,ty,tz[,fov] the camera (art); WS_NO_HAMMER=1 benches that never build (the
 * pipeline gate's control); WS_LIFT=1 every prop lifted (the grounding gate's control); WS_STROBE=1 the flash gate's
 * control; WS_LOW_CONTRAST=1 the contrast gate's control; WS_NO_CUES=1 no arrows or bubbles (the newcomer control). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
#include "cartwheel/ui.h"
#include "build_count.h"
#include "hud.h"
#include "tex.h"
#include "models.h"
#include "world.h"

typedef struct save_data { uint8_t best[NIGHTS], seats_set; int32_t nights; uint8_t pad_[4]; } save_data;

game_view G;
static cw_action A_MOVE[4], A_GRAB, A_WORK, A_DASH, A_ACCEPT;

static int length_choice = 1; /* 2, 2.5, 3.5 minutes */
static const char *const LENGTHS[] = { "Short (2 min)", "Normal (2.5 min)", "Long (3.5 min)" };
static const cw_shell_setting SETTINGS[] = { { .label = "Night", .key = "night_len", .value = &length_choice, .choices = LENGTHS, .count = 3 } };

static save_data *save(void) { return (save_data *)cw_shell_game_save(); }
static bool env_on(const char *k) { const char *v = cw_test_env(k); return v && *v && strcmp(v, "0") != 0; }

static uint32_t next_seed(void) {
  const char *v = cw_test_env("WS_SEED");
  if (v && *v) return (uint32_t)atoi(v);
  G.seed = G.seed * 1103515245u + 12345u;
  return G.seed;
}
static int night_ticks(void) {
  const char *v = cw_test_env("WS_SECS");
  if (v && *v && atoi(v) > 0) return atoi(v) * TICK_HZ;
  static const int T[3] = { 120, 150, 210 };
  return T[length_choice < 0 || length_choice > 2 ? 1 : length_choice] * TICK_HZ;
}
/* WS_PLAY=<night>:<seats> (one switch for a survey run: the night and the seats) */
static const char *env_play(int part) {
  static char buf[2][32];
  const char *v = cw_test_env("WS_PLAY");
  if (!v || !*v) return NULL;
  const char *c = strchr(v, ':');
  if (!c) return NULL;
  if (part == 0) snprintf(buf[0], sizeof buf[0], "%.*s", (int)(c - v), v);
  else snprintf(buf[1], sizeof buf[1], "%s", c + 1);
  return buf[part];
}
static int env_night(void) {
  const char *v = cw_test_env("WS_NIGHT");
  if (env_play(0)) v = env_play(0);
  return v && *v ? (atoi(v) < 1 ? 0 : atoi(v) > NIGHTS ? NIGHTS - 1 : atoi(v) - 1) : -1;
}

/* a new night with the match's seats; ready: the ready card first */
static void new_night(int night, bool ready_card) {
  sim_init(&G.S, night, G.players, next_seed(), night_ticks());
  G.S.no_hammer = env_on("WS_NO_HAMMER");
  for (int i = 0; i < G.players; i++) {
    cpu_reset(&G.mem[i], i, G.S.rng);
    G.ready[i] = G.cpu[i] >= 0;
  }
  G.S.hold = ready_card;
  G.P = G.S;
  G.mode = ready_card ? M_READY : M_PLAY;
  G.mode_ticks = 0;
  G.night_pick = night;
  memset(G.road, 0, sizeof G.road), memset(G.road_first, 0, sizeof G.road_first);
  world_reset(&G.S);
  hud_reset();
  elves_party(false);
}

#define MIN_ELVES 2
static void start(int players, void *u) {
  (void)u;
  G.players = players > MAXP ? MAXP : players;
  for (int i = 0; i < G.players; i++) {
    cw_shell_cpu_level lv;
    G.cpu[i] = cw_shell_seat_cpu(i, &lv) ? (int)lv : -1;
    G.human[i] = G.cpu[i] < 0;
  }
  /* a workshop needs a helper: a person alone gets an Easy computer elf beside them (WS_ALONE=1: really alone) */
  if (!env_on("WS_ALONE"))
    while (G.players < MIN_ELVES) G.cpu[G.players] = CW_SHELL_CPU_EASY, G.human[G.players] = false, G.players++;
  for (int i = G.players; i < MAXP; i++) G.cpu[i] = -1, G.human[i] = false;
  int n = env_night();
  if (n < 0) { /* the first night without three stars */
    n = 0;
    while (n < NIGHTS - 1 && save()->best[n] >= 3) n++;
  }
#ifdef WORKSHOP_AUTOPILOT
  new_night(n, false);
#else
  new_night(n, true);
#endif
  G.attract = false;
  fx_music(2);
}
static void players_changed(int players, void *u) { (void)u; start(players, NULL); }
static void pause_item(int index, void *u) {
  (void)u;
  if (index == 0) new_night(G.S.night, true), fx_music(2);
}
static void quit(void *u) {
  (void)u;
  G.mode = M_TITLE;
  G.attract = false;
}

static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  cw_audio_play(fx_menu_sound(s == CW_SHELL_SND_MOVE ? 0 : s == CW_SHELL_SND_BACK ? 2 : 1), &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = 0.7f });
}
static void shell_screen(cw_shell_screen from, cw_shell_screen to, void *u) {
  (void)from, (void)u;
  if (to == CW_SHELL_TITLE || to == CW_SHELL_JOIN || to == CW_SHELL_PAGE) fx_music(1);
  else if (to == CW_SHELL_PLAY) fx_music(G.mode == M_RESULTS ? 3 : 2);
}

/* ── the computer elves and the cues ── */
static void cpu_seats(void) {
  for (int i = 0; i < G.players; i++) {
    if (G.cpu[i] < 0) continue;
    ws_input c = cpu_think(&G.S, i, G.cpu[i], &G.mem[i]);
    cw_action_value v[3] = { { A_GRAB, c.grab ? 1.0f : 0 }, { A_WORK, c.work ? 1.0f : 0 }, { A_DASH, c.dash ? 1.0f : 0 } };
    cw_input_set_actions(i, v, 3);
    cw_input_set_vector(i, A_MOVE[0], A_MOVE[1], A_MOVE[2], A_MOVE[3], (cw_vec2){ c.mx, c.mz });
  }
}
static ws_input read_seat(int i) {
  cw_vec2 m = cw_input_vector(i, A_MOVE[0], A_MOVE[1], A_MOVE[2], A_MOVE[3], CW_DEADZONE_SCALED_RADIAL, 0.2f);
  ws_input in = { m.x, m.y, cw_action_just_pressed(i, A_GRAB), cw_action_pressed(i, A_WORK), cw_action_just_pressed(i, A_DASH), 0 };
  /* where the elf means to act wins in reach: a computer elf's goal, a person's arrow */
  in.prefer1 = (int16_t)((G.cpu[i] >= 0 ? G.mem[i].goal_cell : G.cue[i]) + 1);
  return in;
}
static void cues(void) {
  bool off = env_on("WS_NO_CUES");
  for (int i = 0; i < MAXP; i++) {
    G.cue[i] = -1;
    if (i < G.players && G.human[i] && G.S.state == ST_PLAY) {
      /* idle for 5 s (no stick, no button): the helpers may take what the arrow points at */
      cw_vec2 m = cw_input_vector(i, A_MOVE[0], A_MOVE[1], A_MOVE[2], A_MOVE[3], CW_DEADZONE_RADIAL, 0.2f);
      bool busy = m.x * m.x + m.y * m.y > 0.04f || cw_action_pressed(i, A_GRAB) || cw_action_pressed(i, A_WORK);
      G.idle[i] = busy ? 0 : G.idle[i] + 1;
      int c = cpu_cue(&G.S, i, &G.cue_act[i], G.idle[i] < 5 * TICK_HZ);
      if (!off) G.cue[i] = c;
    }
    world_set_cue(i, G.cue[i], i < G.players && G.human[i] && !off);
  }
}

/* ── the attract night behind the title ── */
static void attract_tick(void) {
  if (!G.attract) {
    G.attract = true;
    G.players = MAXP;
    for (int i = 0; i < MAXP; i++) G.cpu[i] = 1, G.human[i] = false;
    new_night((int)(G.seed % NIGHTS), false);
    G.S.clock = 600 * TICK_HZ;
  }
  G.alpha_acc = 0;
  G.P = G.S;
  ws_input in[MAXP];
  for (int i = 0; i < G.S.players; i++) in[i] = cpu_think(&G.S, i, 1, &G.mem[i]);
  sim_step(&G.S, in);
  if (G.S.state == ST_END) G.attract = false;
  world_events(&G.S);
  fx_events(&G.S, true);
  cues();
}

static int parse_seats(const char *v, int seats[MAXP]) {
  int n = 0;
  for (const char *c = v; *c && n < MAXP;) {
    if (*c == 'p') seats[n++] = CW_SHELL_SEAT_PAD;
    else if (*c == 'c' && c[1] >= '0' && c[1] <= '2') seats[n++] = c[1] - '0', c++;
    else CW_FATAL("WS_SEATS=%s: seats are p (a person on a pad) or c0..c2 (a computer elf), split by , or :", v);
    c++;
    if (*c == ',' || *c == ':') c++;
  }
  return n;
}

static void default_seats(void);
static void menu_update(cw_shell_screen screen, void *u) {
  (void)u;
  if (screen == CW_SHELL_TITLE && cw_frame_index() >= 4) default_seats();
  if (screen == CW_SHELL_TITLE || screen == CW_SHELL_JOIN || screen == CW_SHELL_PAGE) {
    if (!G.started_by_test && screen == CW_SHELL_TITLE) {
      const char *v = cw_test_env("WS_SEATS");
      if (env_play(1)) v = env_play(1);
      int seats[MAXP], n = 0;
#ifdef WORKSHOP_AUTOPILOT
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

static void fixed_update(void *u, double dt) {
  (void)u, (void)dt;
  if (!cw_shell_update()) return;
  if (G.mode == M_TITLE) return;
  G.mode_ticks++;
  cues(); /* first: a person's next place is claimed before the computer elves plan */
  cpu_seats();
  ws_input in[MAXP];
  memset(in, 0, sizeof in);
  for (int i = 0; i < G.players; i++) in[i] = read_seat(i);
  if (G.mode == M_READY) {
    /* the ready card: grab says ready; left / right (any person) picks the night */
    bool all = true;
    for (int i = 0; i < G.players; i++) {
      if (G.cpu[i] >= 0) continue;
      if (cw_action_just_pressed(i, A_MOVE[0]) || cw_action_just_pressed(i, A_MOVE[1])) {
        int d = cw_action_just_pressed(i, A_MOVE[0]) ? -1 : 1;
        int n = (G.night_pick + d + NIGHTS) % NIGHTS;
        bool keep[MAXP];
        for (int k = 0; k < MAXP; k++) keep[k] = G.ready[k];
        new_night(n, true);
        for (int k = 0; k < MAXP; k++) G.ready[k] = keep[k] || G.cpu[k] >= 0;
        cw_audio_play(fx_menu_sound(0), &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = 0.7f });
      }
      if (in[i].grab && !G.ready[i]) {
        G.ready[i] = true;
        cw_audio_play(fx_menu_sound(1), &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = 0.8f });
      }
      in[i].grab = false, in[i].mx = in[i].mz = 0; /* the stick picks the night here */
      all = all && G.ready[i];
    }
    if (all || G.mode_ticks > 40 * TICK_HZ) G.S.hold = false, G.mode = M_PLAY, G.mode_ticks = 0;
  }
  G.alpha_acc = 0;
  G.P = G.S;
  if (G.mode != M_RESULTS) sim_step(&G.S, in);
  else G.S.ev_n = 0;
  for (int e = 0; e < G.S.ev_n; e++) {
    static const int K[6] = { EV_DROP, EV_HAMMER, EV_BUILT, EV_PAINTED, EV_WRAPPED, EV_DELIVER };
    for (int k = 0; k < 6; k++)
      if (G.S.ev[e].kind == K[k]) { if (!G.road[k]++) G.road_first[k] = (int32_t)cw_frame_index(); }
  }
  world_events(&G.S);
  fx_events(&G.S, false);
  hud_events(&G.S);
  if (G.mode == M_PLAY && G.S.state == ST_END) {
    world_sleigh_away(cw_clampf((float)(G.S.state_ticks - 60) / 180.0f, 0, 1));
    elves_party(G.S.state_ticks > 30);
    if (G.S.state_ticks >= END_TICKS) {
      G.mode = M_RESULTS, G.mode_ticks = 0;
      if (G.S.stars > save()->best[G.S.night]) save()->best[G.S.night] = (uint8_t)G.S.stars;
      save()->nights++;
      cw_shell_save_commit();
      G.nights_done++;
      fx_music(3);
    }
  }
  if (G.mode == M_RESULTS) {
    int next = (G.S.night + 1) % NIGHTS;
#ifdef WORKSHOP_AUTOPILOT
    if (G.mode_ticks > 6 * TICK_HZ) new_night(env_night() >= 0 ? env_night() : next, false), fx_music(2);
#else
    if (G.mode_ticks > 90)
      for (int i = 0; i < G.players; i++)
        if (G.cpu[i] < 0 && (cw_action_just_pressed(i, A_ACCEPT) || cw_action_just_pressed(i, A_GRAB))) { new_night(G.S.stars ? next : G.S.night, true); fx_music(2); break; }
    if (G.mode == M_RESULTS && G.mode_ticks > 30 * TICK_HZ) {
      bool anyone = false;
      for (int i = 0; i < G.players; i++) anyone |= G.cpu[i] < 0;
      if (!anyone) new_night(next, true), fx_music(2);
    }
#endif
  }
  for (int n = 0; n < NIGHTS; n++) G.best_stars[n] = save()->best[n];
  G.tick_hash = G.S.hash;
  G.state_dbg = G.mode * 10 + G.S.state;
  G.clock_dbg = G.S.clock, G.score_dbg = G.S.score, G.stars_dbg = G.S.stars, G.filled_dbg = G.S.filled, G.night_dbg = G.S.night;
  for (int i = 0; i < MAXP; i++) {
    G.delivered_dbg[i] = i < G.players ? G.S.e[i].delivered : -1;
    G.pos_dbg[i * 2] = (int32_t)(G.S.e[i].x * 100), G.pos_dbg[i * 2 + 1] = (int32_t)(G.S.e[i].z * 100);
    G.hold_dbg[i] = i < G.players && G.S.e[i].hold >= 0 ? G.S.t[G.S.e[i].hold].stage : -1;
  }
}

/* art staging (WS_COVER=ex,ey,ez,tx,ty,tz[,fov]): the camera somewhere else */
static void cover_camera(void) {
  const char *v = cw_test_env("WS_COVER");
  if (!v || !*v || strcmp(v, "0") == 0) return;
  float f[7] = { 0 };
  int n = sscanf(v, "%f,%f,%f,%f,%f,%f,%f", &f[0], &f[1], &f[2], &f[3], &f[4], &f[5], &f[6]);
  if (n < 6) CW_FATAL("WS_COVER: want ex,ey,ez,tx,ty,tz[,fov], got \"%s\"", v);
  cw_node cam = world_camera();
  cw_node3d_set_position(cam, (t3_vec3){ f[0], f[1], f[2] });
  cw_node3d_look_at(cam, (t3_vec3){ f[3], f[4], f[5] }, (t3_vec3){ 0, 1, 0 });
  if (n > 6) cw_node_set(cam, "fov", cw_val_float(f[6]));
}

static void update(void *u, double dt) {
  (void)u;
  hud_prompt_pad();
  cw_quality_auto_measure(cw_shell_screen_now() == CW_SHELL_PLAY && G.mode == M_PLAY && !warm_busy());
  bool ticking = cw_shell_screen_now() == CW_SHELL_PLAY || G.mode == M_TITLE;
  G.alpha_acc += (float)dt;
  float alpha = cw_clampf(G.alpha_acc * TICK_HZ, 0, 1);
  world_set_lift(env_on("WS_LIFT") ? 0.3f : 0);
  world_update(&G.S, &G.P, ticking ? alpha : 1, (float)dt);
  fx_update(&G.S, (float)dt);
  cover_camera();
  warm_finish();
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  builds_frame();
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = false });
  cw_vec2 cs = cw_r2d_canvas_size();
  hud_audit_begin(cs);
  if (cw_shell_hud_shown() && !hud_hidden() && cw_shell_screen_now() == CW_SHELL_PLAY) {
    if (G.mode == M_READY) hud_draw_ready(cs);
    else if (G.mode == M_PLAY) hud_draw_play(cs);
    else if (G.mode == M_RESULTS) hud_draw_results(cs);
  }
  cw_r2d_end();
  cw_shell_draw();
  hud_audit_end();
}

static void draw_background(cw_shell_screen screen, cw_vec2 canvas, void *u) { (void)u; hud_draw_menu_backdrop(screen, canvas); }
static void title_page(int index, cw_vec2 canvas, void *u) {
  (void)u;
  if (index == 0) hud_draw_how_to(canvas);
  else hud_draw_credits(canvas);
}
/* The parts of the start too long for one frame, one a frame under the loading screen before the warm-up's own steps:
 * a frame that runs for long is a window that cannot be redrawn, and looks locked up. The fonts' glyphs are baked
 * about 20 ms a call (hud_warmup). The first call is the frame init ran in. */
static cw_node init_level;
static bool init_step(int *done, int *total) {
  enum { PARTS = 6 };
  static int part, world;
  switch (part) {
    case 0: break;
    case 1: fx_sounds_init(); break;
    case 2: if (!bw_tex_prebake_step(20)) return *done = part, *total = PARTS, false; break; /* the room's textures */
    case 3:
      world_init_part(init_level, world++); /* (a part a frame) */
      if (world < WORLD_INIT_PARTS) return *done = part, *total = PARTS, false;
      break;
    case 4: fx_init(init_level); break;
    case 5: if (!hud_warmup(20)) return *done = part, *total = PARTS, false; break;
  }
  part++;
  *done = part, *total = PARTS;
  return part >= PARTS;
}
static bool warmup(void *u) {
  int d, all;
  if (!init_step(&d, &all)) return cw_loading_set(d, all, CW_LOAD_ASSETS), false;
  return warm_step(u);
}

/* The first time the game runs, the join screen's other three seats hold Easy computer elves (as snowball does: the
 * shell's saved join setup, shell_save.seats in the engine's src/shell/shell.c, three bits a seat, written once
 * after checking the block is the layout it expects). WS_ALONE=1 leaves them empty. */
#define SHELL_SAVE_MAGIC 0x4c485357u
#define SHELL_SAVE_SEATS 26
static void default_seats(void) {
  static bool done;
  if (done) return;
  done = true;
  bool alone = env_on("WS_ALONE");
  if (save()->seats_set && !alone) return;
  uint8_t *b = (uint8_t *)cw_shell_save_region();
  uint32_t magic;
  uint16_t version;
  memcpy(&magic, b, 4), memcpy(&version, b + 4, 2);
  if (magic != SHELL_SAVE_MAGIC || version != 1 || (uint8_t *)cw_shell_game_save() != b + SHELL_SAVE_SEATS + 6)
    CW_FATAL("workshop: the shell's save block is not the layout default_seats knows (magic %08x, version %u)", magic, version);
  uint32_t w = (uint32_t)b[SHELL_SAVE_SEATS] | (uint32_t)b[SHELL_SAVE_SEATS + 1] << 8 | (uint32_t)b[SHELL_SAVE_SEATS + 2] << 16;
  for (int s = 1; s < MAXP; s++)
    if (alone) w &= ~(7u << (3 * s));
    else if (((w >> (3 * s)) & 7u) == 0) w |= (2u + CW_SHELL_CPU_EASY) << (3 * s);
  for (int i = 0; i < 3; i++) b[SHELL_SAVE_SEATS + i] = (uint8_t)(w >> (8 * i));
  save()->seats_set = !alone;
  cw_shell_save_commit();
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  const char *mv[4] = { "move_left", "move_right", "move_up", "move_down" };
  for (int i = 0; i < 4; i++) {
    A_MOVE[i] = cw_action_find(mv[i]);
    if (A_MOVE[i] < 0) CW_FATAL("workshop: project.cwproj has no %s", mv[i]);
  }
  A_GRAB = cw_action_find("grab"), A_WORK = cw_action_find("work"), A_DASH = cw_action_find("dash"), A_ACCEPT = cw_action_find("ui_accept");
  if (A_GRAB < 0 || A_WORK < 0 || A_DASH < 0) CW_FATAL("workshop: project.cwproj lacks grab, work or dash");
  cw_shell_desc d = { .title = "Elf Toyworks", .subtitle = "build, paint and wrap toys before the sleigh leaves", .max_players = MAXP, .shared_screen = true,
                      .game_save_size = sizeof(save_data), .game_save_version = 1, .start = start, .quit = quit,
                      .pause_items = { "Start the night again" }, .pause_item = pause_item, .players_changed = players_changed,
                      .sound = shell_sound, .screen_changed = shell_screen, .draw_background = draw_background,
                      .cpu_seats = true, .title_items = { "How to play", "Credits" }, .draw_page = title_page,
                      .menu_update = menu_update, .settings_items = SETTINGS, .settings_item_count = 1,
                      .accent = cw_hex(0xffd23fff), .selection = CW_SHELL_SELECT_INVERSE, .selection_text = cw_hex(0x4a0f0aff) };
  for (int i = 0; i < MAXP; i++) d.seat_names[i] = SEAT_NAME[i], d.seat_colors[i] = cw_hex(SEAT_HEX[i]);
  hud_init();
  d.font = hud_font_ui();
  /* graphics start on Auto (at the host's preferred preset's rung, else High's); a saved choice wins */
  cw_quality_auto(true, 0);
  cw_shell_init(&d);
  cw_node root = cw_tree_root(cw_scene_app_tree());
  init_level = cw_node_get(root, "Level");
  if (!cw_node_valid(init_level)) CW_FATAL("workshop: main.cwscene has no Level");
  /* the sounds, the world and the effects are made under the loading screen (init_step) */
  builds_init();
  G.seed = 20261209u;
  G.mode = M_TITLE;
  cw_debug_i32("game.state", &G.state_dbg); /* mode * 10 + the night's state (ST_COUNT 0, ST_PLAY 1, ST_END 2) */
  cw_debug_i32("game.clock", &G.clock_dbg);
  cw_debug_i32("game.nights", &G.nights_done);
  cw_debug_i32("game.players", &G.players);
  cw_debug_i32("game.score", &G.score_dbg);
  cw_debug_i32("game.stars", &G.stars_dbg);
  cw_debug_i32("game.filled", &G.filled_dbg);
  cw_debug_i32("game.night", &G.night_dbg);
  cw_debug_u32("game.hash", &G.tick_hash);
  cw_debug_field("player.delivered", G.delivered_dbg, CW_DBG_I32, MAXP);
  cw_debug_field("player.pos", G.pos_dbg, CW_DBG_I32, MAXP * 2);
  cw_debug_field("player.hold", G.hold_dbg, CW_DBG_I32, MAXP);
  cw_debug_field("player.cpu", G.cpu, CW_DBG_I32, MAXP);
  cw_debug_field("ws.road", G.road, CW_DBG_I32, 6);
  cw_debug_field("ws.road_first", G.road_first, CW_DBG_I32, 6);
  cw_debug_i32("fx.rumbles", &g_fx_rumbles);
  hud_debug_fields();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc app = { .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup, .fixed_update = fixed_update,
                             .update = update, .render = render };
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
