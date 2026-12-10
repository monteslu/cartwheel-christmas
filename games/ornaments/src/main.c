/* Twinkle Tree (codename ornaments): an ornament match puzzle for one to four players, each with a big Christmas
 * tree in a cosy living room at night. Drop ornaments down the tree, three of a kind in a line pop with glitter, and
 * every pop and chain lights the tree a stage further from the star down; the first tree lit wins the night. Computer
 * kids play the trees nobody holds.
 *
 * The flow: title (two computer kids decorating behind it) -> join (the shell: four seats) -> three nights, each a
 * count in, play until the trees are lit, the night's stars -> the final results with an award for every tree.
 *
 * Parts: rules.c (the trees, matching, chains, lights, the computer kids: pure and headless-tested), scene.c (the room,
 * the trees and the ornaments as drawn), elves.c (each tree's elf), hud.c (the screens over the room), audio.c,
 * warm.c / builds.c (everything built under the loading screen, and a count of anything built after it).
 *
 * Test switches (cw_test_env, read from frame 2): ORN_PLAYERS (people, in the _auto build), ORN_CPU (the computer
 * kids' level 0-2), ORN_SEED, ORN_TREES (trees, default by the players), ORN_NIGHT (the night to start on),
 * ORN_IDLE (1: the people never touch the pad), ORN_BOT (1: a newcomer who reads only the screen's cues; 2: one who
 * ignores them, the newcomer gate's control), ORN_HINTS (0: no hints), ORN_GAMES (whole games before the auto build
 * stops, default forever), ORN_STROBE (the flash gate's control), ORN_LIFT (the grounding gate's control),
 * ORN_NO_HUD (the art script's clean frames), ORN_CONTRAST_AUDIT (the contrast gate). */
#include "game.h"
#include "tex.h"

game_state GS;
orn_night g_attract;
static cw_action a_left, a_right, a_drop, a_down, a_swap, a_accept, a_back;
static int32_t d_phase, d_state, d_night, d_nights_done, d_games_done, d_ticks, d_players, d_trees, d_results_t, d_end_reason;
static int32_t d_lights[ORN_SEATS], d_done_tick[ORN_SEATS], d_place[ORN_SEATS], d_drops[ORN_SEATS], d_pops[ORN_SEATS], d_chain[ORN_SEATS];
static int32_t d_stars[ORN_SEATS], d_col[ORN_SEATS], d_hint_col[ORN_SEATS], d_hint_show[ORN_SEATS], d_held[ORN_SEATS], d_dumps[ORN_SEATS];
static int32_t d_newcomer_ok, d_newcomer_s, d_cpu_slowest_s, d_game_trees, d_last_end;
static uint32_t d_hash;
static int games_left = -1;
static bool auto_started;
static int move_hold[ORN_SEATS];

const seat_def SEATS[ORN_SEATS] = {
  { "Pip", 0xe33b2e, 0xd0141f, 0x1e9a3a },
  { "Juno", 0x2b6fe8, 0x2a6fd8, 0xd0141f },
  { "Theo", 0x2fb350, 0x1e9a3a, 0xd0141f },
  { "Mira", 0xf5c21b, 0xf2c230, 0x1e9a3a },
};

typedef struct { int32_t best_stars, games, nights_lit, unused; } save_data;

int env_int(const char *n, int def) {
  const char *v = cw_test_env(n);
  return v && *v ? atoi(v) : def;
}

/* ── the settings rows ─────────────────────────────────────────────── */
static const char *const ONOFF[] = { "On", "Off" };
static const char *const LEVEL[] = { "Gentle", "Normal", "Speedy" };
static cw_shell_setting SETTINGS[3] = {
  { .label = "Computer kids", .key = "cpu", .value = &GS.set_cpu, .choices = ONOFF, .count = 2 },
  { .label = "Their speed", .key = "level", .value = &GS.set_level, .choices = LEVEL, .count = 3 },
  { .label = "Hints", .key = "hints", .value = &GS.set_hints, .choices = ONOFF, .count = 2 },
};

/* ── a game ────────────────────────────────────────────────────────── */
static int trees_for(int players) {
  int t = env_int("ORN_TREES", 0);
  if (t > 0) return t < players ? players : t > ORN_SEATS ? ORN_SEATS : t;
  if (GS.set_cpu == 1) return players; /* computer kids off */
  return players <= 2 ? 2 : 4;
}

static uint32_t seed_now(void) { return (uint32_t)env_int("ORN_SEED", 1) * 7919u + (uint32_t)d_games_done * 131u; }

static void begin_night(void) {
  int lv = cw_test_env("ORN_CPU") ? env_int("ORN_CPU", 1) : GS.set_level;
  bool hints = cw_test_env("ORN_HINTS") ? env_int("ORN_HINTS", 1) != 0 : GS.set_hints == 0;
  orn_night_init(&GS.N, GS.trees, GS.players, GS.night, lv, seed_now(), hints);
  if (env_int("ORN_NOMATCH", 0))
    for (int i = 0; i < GS.trees; i++) GS.N.t[i].no_match = true;
  scene_layout(GS.trees);
  scene_night(&GS.N);
  hud_new_night();
  elves_party(false);
  GS.ph = PH_NIGHT, GS.ph_t = 0;
  audio_music(MUS_PLAY);
}

static void start(int players, void *user) {
  (void)user;
  GS.players = players < 1 ? 1 : players > MAX_PLAYERS ? MAX_PLAYERS : players;
  GS.trees = trees_for(GS.players);
  GS.night = env_int("ORN_NIGHT", 0);
  if (GS.night < 0 || GS.night >= ORN_NIGHTS) GS.night = 0;
  memset(GS.stars, 0, sizeof GS.stars);
  memset(GS.best_chain, 0, sizeof GS.best_chain), memset(GS.best_pop, 0, sizeof GS.best_pop);
  memset(GS.pops, 0, sizeof GS.pops), memset(GS.fastest, 0, sizeof GS.fastest);
  begin_night();
}

static void attract_begin(void) {
  orn_night_init(&g_attract, 2, 0, 1, CPU_NORMAL, 77 + (uint32_t)GS.ticks, false);
  scene_layout(2);
  scene_night(&g_attract);
}

static void quit(void *user) {
  (void)user;
  GS.ph = PH_ATTRACT;
  elves_party(false);
  attract_begin();
  audio_music(MUS_TITLE);
}

static void shell_sound(cw_shell_sound s, void *user) {
  (void)user;
  audio_sfx(s == CW_SHELL_SND_MOVE ? SFX_UI_MOVE : s == CW_SHELL_SND_BACK ? SFX_UI_BACK : SFX_UI_SELECT, 0.6f, 1, -1);
}

static void attract_tick(void) {
  if (g_attract.state == NIGHT_DONE && ++GS.ph_t > 240) attract_begin(), GS.ph_t = 0;
  orn_night_tick(&g_attract, NULL);
  scene_tick(&g_attract);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  /* (the title alone begins the picture behind the menus: Settings opened from the pause menu keeps the night) */
  if (screen == CW_SHELL_TITLE && GS.ph != PH_ATTRACT) GS.ph = PH_ATTRACT, attract_begin(), audio_music(MUS_TITLE);
  if (GS.ph == PH_ATTRACT) attract_tick();
#ifdef ORNAMENTS_AUTOPILOT
  static int title_ticks;
  if (screen == CW_SHELL_TITLE && !auto_started && ++title_ticks > 3) { /* the test switches arrive with frame 2 */
    auto_started = true;
    int n = env_int("ORN_PLAYERS", 1);
    games_left = env_int("ORN_GAMES", -1);
    cw_shell_start(n < 1 ? 1 : n > 4 ? 4 : n);
  }
#else
  (void)auto_started;
#endif
}

/* ── the people's pads ─────────────────────────────────────────────── */
#ifdef ORNAMENTS_AUTOPILOT
/* the newcomer: sees only the screen (the gold arrow over a column once it shows, the hook where it is), reacts a
 * third of a second late, sometimes steps the wrong way, never swaps. ORN_BOT=2 ignores the arrow (the control). */
static int bot_wait[ORN_SEATS];
static uint32_t bot_rng = 12345;
static void bot_input(int i, orn_input *in, int mode) {
  const orn_tree *t = &GS.N.t[i];
  bot_rng = bot_rng * 1103515245u + 12345u;
  int r = (int)((bot_rng >> 16) % 100);
  if (bot_wait[i] > 0) { bot_wait[i]--; return; }
  if (t->busy > 0 || GS.N.state != NIGHT_PLAY) return;
  int want;
  if (mode == 1) {
    if (!d_hint_show[i]) return;
    want = d_hint_col[i];
    if (r < 10) want = (want + (r & 1 ? 1 : 6)) % ORN_COLS;
  } else want = (int)((bot_rng >> 8) % ORN_COLS);
  if (d_col[i] != want) { in->move = want > d_col[i] ? 1 : -1; bot_wait[i] = 12; return; }
  in->drop = true;
  bot_wait[i] = 20 + r / 4;
}
#endif

static void read_input(int i, orn_input *in) {
  memset(in, 0, sizeof *in);
#ifdef ORNAMENTS_AUTOPILOT
  if (env_int("ORN_IDLE", 0)) return;
  int bot = env_int("ORN_BOT", 0);
  if (bot) { bot_input(i, in, bot); return; }
  GS.N.t[i].cpu_level = cw_test_env("ORN_CPU") ? env_int("ORN_CPU", 1) : CPU_NORMAL;
  orn_cpu_input(&GS.N, i, in);
  return;
#endif
  /* left and right: a step on the press, then steps while held */
  bool l = cw_action_pressed(i, a_left), r = cw_action_pressed(i, a_right);
  int dir = l && !r ? -1 : r && !l ? 1 : 0;
  if (dir == 0) move_hold[i] = 0;
  else {
    if (move_hold[i] == 0 || (move_hold[i] >= 14 && (move_hold[i] - 14) % 6 == 0)) in->move = (int8_t)dir;
    move_hold[i]++;
  }
  in->drop = cw_action_just_pressed(i, a_drop) || cw_action_just_pressed(i, a_down);
  in->swap = cw_action_just_pressed(i, a_swap);
}

static bool any_pressed(cw_action a) {
  for (int i = 0; i < GS.players; i++)
    if (cw_action_just_pressed(i, a)) return true;
  return false;
}

/* the night's end: stars by place, the newcomer's verdict */
static void end_night(void) {
  orn_night *N = &GS.N;
  for (int i = 0; i < N->trees; i++) {
    const orn_tree *t = &N->t[i];
    GS.stars[i] += N->place[i] == 1 ? 3 : N->place[i] == 2 ? 2 : 1;
    if (t->best_chain > GS.best_chain[i]) GS.best_chain[i] = t->best_chain;
    if (t->best_pop > GS.best_pop[i]) GS.best_pop[i] = t->best_pop;
    GS.pops[i] += t->pops;
    if (t->done && (!GS.fastest[i] || t->done_tick < GS.fastest[i])) GS.fastest[i] = t->done_tick;
  }
  /* the newcomer check: the first person's tree lit, and not long after the slowest computer kid's */
  int slow = 0;
  for (int i = GS.players; i < N->trees; i++)
    if (N->t[i].done_tick > slow) slow = N->t[i].done_tick;
  d_newcomer_s = N->t[0].done ? N->t[0].done_tick / 60 : -1;
  d_cpu_slowest_s = slow / 60;
  d_newcomer_ok = N->t[0].done && (GS.trees == GS.players || N->t[0].done_tick <= slow + 30 * 60);
  save_data *sv = cw_shell_game_save();
  if (sv) {
    for (int i = 0; i < GS.players; i++) sv->nights_lit += N->t[i].done;
    cw_shell_save_commit();
  }
  d_nights_done++;
  d_last_end = N->end_reason; /* how the last night ended (orn.end_reason is the night now) */
  GS.ph = PH_NIGHT_RESULTS, GS.ph_t = 0;
  audio_music(MUS_RESULTS);
  audio_sfx(SFX_CHEER, 0.7f, 1, -1);
}

static void tick_night(void) {
  orn_night *N = &GS.N;
  orn_input in[ORN_SEATS];
  memset(in, 0, sizeof in);
  for (int i = 0; i < GS.players; i++) read_input(i, &in[i]);
  int prev = N->state, prev_bonks[ORN_SEATS];
  for (int i = 0; i < N->trees; i++) prev_bonks[i] = N->t[i].bonks;
  if (N->state == NIGHT_COUNT && N->count_ticks % 60 == 0) audio_sfx(SFX_COUNT, 0.7f, 1, -1);
  int prev_col[ORN_SEATS];
  for (int i = 0; i < N->trees; i++) prev_col[i] = N->t[i].col;
  orn_night_tick(N, in);
  if (prev == NIGHT_COUNT && N->state == NIGHT_PLAY) audio_sfx(SFX_GO, 0.8f, 1, -1);
  for (int i = 0; i < N->trees; i++) {
    if (N->t[i].bonks != prev_bonks[i]) {
      audio_sfx(SFX_BONK, 0.6f, 1, i), elves_cheer(i, -1);
      if (i < GS.players) cw_input_rumble(i, 0.35f, 0.15f, 120);
    }
    if (N->t[i].col != prev_col[i] && i < GS.players) audio_sfx(SFX_MOVE, 0.35f, 1 + 0.03f * (float)N->t[i].col, i);
  }
  scene_tick(N);
  if (N->state == NIGHT_DONE && ++GS.ph_t > 150) end_night();
}

/* an award for every tree: the most stars tops the tree; then, each to one tree that has none yet, the longest chain,
 * the biggest pop, the quickest tree lit and the most pops; any tree left is a merry maker */
static void give_awards(void) {
  int n = GS.trees, most = 0;
  for (int i = 0; i < n; i++) GS.award[i] = -1, most = GS.stars[i] > most ? GS.stars[i] : most;
  for (int i = 0; i < n; i++) if (GS.stars[i] == most) GS.award[i] = 0;
  for (int a = 1; a <= 4; a++) {
    int best = -1, bv = 0;
    for (int i = 0; i < n; i++) {
      if (GS.award[i] >= 0) continue;
      int v = a == 1 ? (GS.best_chain[i] >= 2 ? GS.best_chain[i] : 0) : a == 2 ? (GS.best_pop[i] >= 4 ? GS.best_pop[i] : 0) : a == 3 ? (GS.fastest[i] ? 1000000 - GS.fastest[i] : 0) : GS.pops[i];
      if (v > bv) bv = v, best = i;
    }
    if (best >= 0) GS.award[best] = a;
  }
  for (int i = 0; i < n; i++) if (GS.award[i] < 0) GS.award[i] = 5;
}

static void tick_results(bool final) {
  GS.ph_t++;
  bool next = GS.ph_t > 90 && any_pressed(a_accept);
  if (GS.ph_t > 900) next = true; /* nobody pressed: on by itself */
#ifdef ORNAMENTS_AUTOPILOT
  next = GS.ph_t > 240;
#endif
  scene_tick(&GS.N);
  if (!next) return;
  audio_sfx(SFX_UI_SELECT, 0.6f, 1, -1);
  if (!final) {
    if (GS.night + 1 < ORN_NIGHTS) { GS.night++; begin_night(); return; }
    GS.ph = PH_FINAL, GS.ph_t = 0;
    give_awards();
    elves_party(true);
    save_data *sv = cw_shell_game_save();
    if (sv) {
      sv->games++;
      for (int i = 0; i < GS.players; i++)
        if (GS.stars[i] > sv->best_stars) sv->best_stars = GS.stars[i];
      cw_shell_save_commit();
    }
    return;
  }
  d_games_done++;
  if (games_left > 0 && --games_left == 0) { GS.ph = PH_ATTRACT, attract_begin(); return; }
  start(GS.players, NULL);
}

static void publish(void) {
  const orn_night *N = GS.ph == PH_ATTRACT ? &g_attract : &GS.N;
  d_phase = GS.ph, d_state = N->state, d_night = GS.night, d_players = GS.players, d_trees = N->trees, d_results_t = GS.ph_t;
  d_game_trees = GS.trees; /* (the game's, kept after it ends: orn.trees is the attract night's then) */
  d_hash = N->hash, d_end_reason = N->end_reason;
  for (int i = 0; i < ORN_SEATS; i++) {
    const orn_tree *t = &N->t[i];
    bool on = i < N->trees;
    d_lights[i] = on ? t->lights : 0, d_done_tick[i] = on ? t->done_tick : -1, d_place[i] = on ? N->place[i] : 0;
    d_drops[i] = on ? t->drops : 0, d_pops[i] = on ? t->pops : 0, d_chain[i] = on ? t->best_chain : 0, d_dumps[i] = on ? t->dumps : 0;
    d_stars[i] = GS.stars[i], d_col[i] = on ? t->col : 0, d_held[i] = on ? t->held : 0;
    d_hint_col[i] = on ? t->hint_col : 0, d_hint_show[i] = on && t->hint_show && i < GS.players && GS.ph == PH_NIGHT;
  }
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  if (!cw_shell_update()) return;
  GS.ticks++, d_ticks++;
  switch (GS.ph) {
    case PH_NIGHT: tick_night(); break;
    case PH_NIGHT_RESULTS: tick_results(false); break;
    case PH_FINAL: tick_results(true); break;
    case PH_ATTRACT: attract_tick(); break;
  }
  publish();
}

static void update(void *user, double dt) {
  (void)user, (void)dt;
  warm_finish();
}

static double last_render;
static void render(void *user, double alpha) {
  (void)user;
  double now = cw_time();
  float fdt = last_render > 0 ? fminf((float)(now - last_render), 0.1f) : 1.0f / 60;
  if (cw_is_deterministic_run()) fdt = 1.0f / 60; /* (a test run: the same picture on every host, whatever its clock) */
  last_render = now;
  const orn_night *N = GS.ph == PH_ATTRACT ? &g_attract : &GS.N;
  scene_draw(N, (float)alpha, fdt);
  cw_quality_auto_measure(cw_shell_hud_shown() && GS.ph == PH_NIGHT && !warm_busy());
  if (!warm_busy()) builds_frame();
  hud_draw();
  cw_shell_draw();
}

static void draw_page(int index, cw_vec2 canvas, void *user) {
  (void)user;
  hud_draw_page(index, canvas);
}

/* a free camera (the art shots): "cam x y z lx ly lz [fov]", "cam off" */
static void cmd_cam(int argc, const char **argv, cw_reply *r) {
  if (argc >= 2 && !strcmp(argv[1], "off")) { scene_cam_override(false, NULL); cw_reply_printf(r, "{\"cam\":0}"); return; }
  if (argc < 7) { cw_reply_error(r, "cam x y z lx ly lz [fov] | cam off"); return; }
  float v[7] = { 0, 0, 0, 0, 0, 0, 34 };
  for (int k = 0; k < 7 && k + 1 < argc; k++) v[k] = (float)atof(argv[k + 1]);
  scene_cam_override(true, v);
  cw_reply_printf(r, "{\"cam\":1}");
}
static void cmd_status(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_reply_printf(r, "{\"phase\":%d,\"night\":%d,\"state\":%d,\"tick\":%d}", GS.ph, GS.night, GS.N.state, GS.N.tick);
}

static void init(void *user) {
  (void)user;
  cw_project_load_input();
  a_left = cw_action_find("move_left"), a_right = cw_action_find("move_right"), a_drop = cw_action_find("drop");
  a_down = cw_action_find("drop_down"), a_swap = cw_action_find("swap");
  cw_quality_auto(true, 0);
  static const char *const titles[2] = { "How to play", "Credits" };
  GS.set_level = CPU_GENTLE;
  cw_shell_desc d = {
    .title = "Twinkle Tree",
    .subtitle = "drop, match and light up your Christmas tree",
    .max_players = MAX_PLAYERS,
    .game_save_size = sizeof(save_data),
    .game_save_version = 1,
    .start = start,
    .quit = quit,
    .sound = shell_sound,
    .menu_update = menu_update,
    .draw_page = draw_page,
    .settings_items = SETTINGS,
    .settings_item_count = 3,
    .prompts_setting = true, /* the buttons under each tree */
    .accent = { 1.0f, 0.8f, 0.3f, 1 },
  };
  d.title_items[0] = titles[0], d.title_items[1] = titles[1];
  for (int s = 0; s < MAX_PLAYERS; s++) d.seat_names[s] = SEATS[s].name, d.seat_colors[s] = cw_hex((SEATS[s].color << 8) | 0xff);
  cw_shell_init(&d);
  /* Auto picks the graphics from the start (a player's saved choice wins): no rung forced here */
  a_accept = cw_action_find("ui_accept"), a_back = cw_action_find("ui_back");
  /* the room, the HUD, the sounds and the title's night are made under the loading screen (init_step) */
  GS.ph = PH_ATTRACT;
  builds_init();
  cw_debug_i32("orn.phase", &d_phase);
  cw_debug_i32("orn.state", &d_state);
  cw_debug_i32("orn.night", &d_night);
  cw_debug_i32("orn.nights_done", &d_nights_done);
  cw_debug_i32("orn.games_done", &d_games_done);
  cw_debug_i32("orn.ticks", &d_ticks);
  cw_debug_i32("orn.players", &d_players);
  cw_debug_i32("orn.trees", &d_trees);
  cw_debug_i32("orn.game_trees", &d_game_trees);
  cw_debug_i32("orn.results_t", &d_results_t);
  cw_debug_i32("orn.end_reason", &d_end_reason);
  cw_debug_i32("orn.last_end", &d_last_end);
  cw_debug_i32("orn.newcomer_ok", &d_newcomer_ok);
  cw_debug_i32("orn.newcomer_s", &d_newcomer_s);
  cw_debug_i32("orn.cpu_slowest_s", &d_cpu_slowest_s);
  cw_debug_u32("orn.hash", &d_hash);
  cw_debug_field("orn.lights", d_lights, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("orn.done_tick", d_done_tick, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("orn.place", d_place, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("orn.drops", d_drops, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("orn.pops", d_pops, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("orn.best_chain", d_chain, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("orn.dumps", d_dumps, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("orn.stars", d_stars, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("orn.held", d_held, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("cue.col", d_col, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("cue.hint_col", d_hint_col, CW_DBG_I32, ORN_SEATS);
  cw_debug_field("cue.hint_show", d_hint_show, CW_DBG_I32, ORN_SEATS);
  cw_debug_command("orn", "orn: the game's phase, night and clock", cmd_status);
  cw_debug_command("cam", "cam x y z lx ly lz [fov] | cam off: a free camera", cmd_cam);
}

/* The parts of the start too long for one frame, one a frame under the loading screen before the warm-up's own steps
 * (warm.c calls this until it is done): a frame that runs for long is a window that cannot be redrawn, and looks
 * locked up. The HUD's glyphs are baked about 20 ms a call (hud_glyphs_step). The first call is the frame init ran in. */
bool init_step(int *done, int *total) {
  enum { PARTS = 6 };
  /* the room's models, read a file a frame first: scene_init (scene.c) loads them again and gets these */
  static const char *const MODELS[] = { "models/tree.glb", "models/ornaments.glb", "models/presents.glb", "models/garland.glb", "models/wreath.glb" };
  enum { N_MODELS = sizeof MODELS / sizeof MODELS[0] };
  static cw_res held[N_MODELS];
  static int part, model, scene;
  switch (part) {
    case 0: break;
    case 1:
      if (!bw_tex_prebake_step(20)) return *done = part, *total = PARTS, false; /* the room's textures (tex.c) */
      if (model < N_MODELS) {
        held[model] = cw_res_load(MODELS[model], CW_RES_GLTF);
        if (cw_res_get_state(held[model]) != CW_RES_STATE_READY) CW_FATAL("ornaments: %s did not load", MODELS[model]);
        model++;
        return *done = part, *total = PARTS, false;
      }
      scene_init_part(scene++); /* (a part a frame) */
      if (scene < scene_init_parts()) return *done = part, *total = PARTS, false;
      break;
    case 2: hud_init(); break;
    case 3: if (!hud_glyphs_step(20)) return *done = part, *total = PARTS, false; break;
    case 4: audio_init(); break;
    case 5: attract_begin(); break;
  }
  part++;
  *done = part, *total = PARTS;
  return part >= PARTS;
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .width = 1920, .height = 1080, .debug = true, .init = init, .fixed_update = fixed_update, .update = update, .render = render, .warmup = warm_step };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &app);
}
