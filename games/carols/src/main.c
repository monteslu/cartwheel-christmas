/* carols (Lantern Choir): a caroling rhythm game for one to four players on one screen. Each player is a caroler with
 * a lantern and sings a part (melody, harmony, handbells, low voice); stars float down to the lantern and the player
 * sings on the beat as each reaches it. Sung well, the house lights up; sung together, its door opens. Computer
 * carolers sing every part nobody takes.
 *
 * The flow (inside the shell's play): pick a carol -> the street is built under a loading screen -> the count-in, three
 * houses with a walk between -> the results (stars, an award for every caroler) -> pick again. The title shows the
 * choir singing on the street.
 *
 * Parts: sim.c (the rules, headless-tested), songs.gen.h (the charts, tools/make-music.mjs), music.c (the carol on the
 * audio clock), world.c (the street), choir.c (the carolers), hud.c (the screens), audio.c (the sounds), warm.c and
 * builds.c (everything built under the loading screen, and the count of what was not), flash.c (the flash meters).
 *
 * Test switches (cw_test_env, read from frame 2): CAROLS_SONG (0..3: in the _auto build, sing that carol at once),
 * CAROLS_PEOPLE (the _auto build: seats sung by people on the pads, default 0), CAROLS_FEW (1: the "few" charts),
 * CAROLS_CPU (0..2), CAROLS_LOOPS (carols in a row before the _auto build goes back to the title), CAROLS_LIFT (the
 * grounding control lifts every prop), CAROLS_STROBE (the flash control), CAROLS_CONTRAST_AUDIT, CAROLS_WARM_SKIP. */
#include "game.h"

game_state GS;
const char *const PART_NAME[NP] = { "Melody", "Harmony", "Bells", "Low voice" };
const char *const AWARD_NAME[AW_COUNT] = { "Right on time", "Longest run", "Bell ringer", "Big voice", "Team singer", "Brightest lantern" };
int g_best_stars[CN_SONGS];
static cw_action a_sing, a_ring, a_accept, a_left, a_right;
static int loops_left = -1, auto_started, title_ticks;
static int32_t d_phase, d_song, d_ms, d_house, d_stars[CN_HOUSES], d_door[CN_HOUSES], d_great[NP], d_good[NP], d_miss[NP];
static int32_t d_people, d_finished, d_carols_done, d_cpu[NP], d_together[CN_HOUSES], d_total_stars, d_presses[NP], d_strays[NP];
static int32_t d_holds[NP], d_streak[NP], d_events_hit, d_doors_opened, d_props_placed, d_props_floating, d_award[NP], d_live_ms;
static float d_warmth[CN_HOUSES], d_err[NP], d_props_worst;
static uint32_t d_hash;

typedef struct { int8_t best[CN_SONGS]; int32_t carols; } save_data;

static const char *ENV(const char *n) { return cw_test_env(n); }
static int env_int(const char *n, int def) { const char *v = ENV(n); return v && *v ? atoi(v) : def; }

static const char *const NOTES_CH[] = { "Few", "More" };
static const char *const BELLS_CH[] = { "On", "Off" };
static const char *const CPU_CH[] = { "Gentle", "Normal", "Great" };
static const char *const DELAY_CH[] = { "0 ms", "40 ms", "80 ms", "120 ms", "160 ms" };
static cw_shell_setting SETTINGS[4] = {
  { .label = "Notes", .key = "notes", .value = &GS.set_notes, .choices = NOTES_CH, .count = 2 },
  { .label = "Bells", .key = "bells", .value = &GS.set_bells, .choices = BELLS_CH, .count = 2 },
  { .label = "Computer singers", .key = "cpu", .value = &GS.set_cpu, .choices = CPU_CH, .count = 3 },
  { .label = "Sound delay", .key = "delay", .value = &GS.set_delay, .choices = DELAY_CH, .count = 5 },
};
int delay_ms(void) { return GS.set_delay * 40; }
/* the carols from the gentlest to the busiest */
int song_order(int i) { return i < 0 || i >= CN_SONGS ? 0 : i; }

/* ── a carol ── */
static int loading_song = -1, loading_step;
static void begin_carol(int song);
static bool carol_step(void *user) {
  (void)user;
  cw_loading_set(loading_step, 2, CW_LOAD_MESHES);
  if (loading_step++ == 0) return false;
  world_build(loading_song);
  begin_carol(loading_song);
  loading_song = -1;
  return true;
}
static void go_carol(int song) {
  if (song < 0 || song >= CN_SONGS) song = 0;
  loading_song = song, loading_step = 0;
  builds_loading();
  cw_loading_begin(carol_step, NULL);
}
static void begin_carol(int song) {
  GS.song = song;
  GS.ph = PH_SING;
  GS.attract = false;
  GS.sing_t = 0;
  int lv = ENV("CAROLS_CPU") ? env_int("CAROLS_CPU", 1) : GS.set_cpu;
  int players = cw_shell_players();
#ifdef CAROLS_AUTO
  players = env_int("CAROLS_PEOPLE", 0);
#endif
  for (int p = 0; p < NP; p++) {
    GS.who[p] = lv;
    cw_shell_cpu_level l;
    if (p < players) GS.who[p] = -1;
#ifndef CAROLS_AUTO
    if (p < players && cw_shell_seat_cpu(p, &l)) GS.who[p] = (int)l;
#else
    (void)l;
#endif
  }
  bool few = ENV("CAROLS_FEW") ? env_int("CAROLS_FEW", 0) != 0 : GS.set_notes == 0;
  cn_start(&GS.game, song, few, GS.set_bells == 0, GS.who, 1234u + (uint32_t)d_carols_done * 31u);
  for (int p = 0; p < NP; p++) music_part(p, 1);
  music_play(song, 900, 1.0f);
  choir_cheer(false);
}

/* the title: the choir sings the first carol to the first house, quietly, on its own */
static void attract_begin(void) {
  GS.ph = PH_ATTRACT;
  GS.attract = true;
  int who[NP] = { CPU_GREAT, CPU_GREAT, CPU_GREAT, CPU_GREAT };
  cn_start(&GS.game, 0, false, true, who, 99);
  world_build(0);
  music_play(0, 300, 0.55f);
  choir_cheer(false);
}

static void start(int players, void *user) {
  (void)user, (void)players;
#ifdef CAROLS_AUTO
  go_carol(env_int("CAROLS_SONG", 0));
#else
  GS.ph = PH_PICK;
  music_set_volume(0.35f, 0.8f);
#endif
}
static void quit(void *user) {
  (void)user;
  attract_begin();
}
static void shell_sound(cw_shell_sound s, void *user) {
  (void)user;
  audio_ui(s == CW_SHELL_SND_MOVE ? UI_MOVE : s == CW_SHELL_SND_BACK ? UI_BACK : UI_SELECT);
}
static void shell_screen(cw_shell_screen from, cw_shell_screen screen, void *user) {
  (void)from;
  (void)user;
  music_pause(screen == CW_SHELL_PAUSE || screen == CW_SHELL_SETTINGS);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user, (void)screen;
#ifdef CAROLS_AUTO
  if (screen == CW_SHELL_TITLE && !auto_started && ++title_ticks > 3) {
    auto_started = 1;
    loops_left = env_int("CAROLS_LOOPS", -1);
    int n = env_int("CAROLS_PEOPLE", 0);
    cw_shell_start(n < 1 ? 1 : n > NP ? NP : n);
  }
#else
  (void)auto_started, (void)title_ticks;
#endif
}

/* ── one tick ── */
static void give_awards(void) {
  const cn_game *g = &GS.game;
  bool taken[AW_COUNT] = { 0 }, given[NP] = { 0 };
  /* each caroler the award they are best at that nobody has yet, people first */
  for (int round = 0; round < 2; round++)
    for (int p = 0; p < NP; p++) {
      if (given[p] || (round == 0 && g->s[p].cpu)) continue;
      const cn_singer *s = &g->s[p];
      float best = -1e9f;
      int pick = -1;
      for (int a = 0; a < AW_COUNT; a++) {
        if (taken[a]) continue;
        float v[AW_COUNT] = { -(s->err_n ? s->abs_err_sum / (float)s->err_n : 999) / 20.0f, (float)s->best_streak / 8.0f, (float)s->bells_rung / 6.0f,
                              (float)s->holds / 2.0f, (float)s->together / 3.0f, (float)s->great / 15.0f };
        if (v[a] > best) best = v[a], pick = a;
      }
      if (pick < 0) pick = AW_COUNT - 1;
      taken[pick] = true, given[p] = true, GS.award[p] = pick;
    }
}

static void finish_carol(void) {
  GS.ph = PH_RESULTS;
  GS.results_t = 0;
  choir_cheer(true);
  give_awards();
  audio_ui(10);
  int stars = cn_total_stars(&GS.game);
  save_data *sv = cw_shell_game_save();
  if (sv) {
    if (stars > sv->best[GS.song]) sv->best[GS.song] = (int8_t)stars;
    sv->carols++;
    cw_shell_save_commit();
    for (int i = 0; i < CN_SONGS; i++) g_best_stars[i] = sv->best[i];
  }
  d_carols_done++;
  for (int p = 0; p < NP; p++)
    if (!GS.game.s[p].cpu) cw_input_rumble(p, 0.3f, 0.5f, 350);
}

static void sing_tick(void) {
  if (!GS.game.song) { if (GS.ph == PH_ATTRACT) attract_begin(); return; }
  cn_game *g = &GS.game;
  GS.ms = (float)music_ms();
  GS.judge_ms = GS.ms - (float)delay_ms();
  int pressed[NP] = { 0 }, held[NP] = { 0 };
  for (int p = 0; p < NP; p++) {
    if (g->s[p].cpu) continue;
    pressed[p] = (cw_action_just_pressed(p, a_sing) ? CN_SING : 0) | (cw_action_just_pressed(p, a_ring) ? CN_RING : 0);
    held[p] = (cw_action_pressed(p, a_sing) ? CN_SING : 0) | (cw_action_pressed(p, a_ring) ? CN_RING : 0);
    if (pressed[p]) d_presses[p]++;
  }
  cn_tick(g, (int32_t)lroundf(GS.attract ? GS.ms : GS.judge_ms), pressed, held);
  for (int i = 0; i < g->nev; i++) {
    const cn_event *e = &g->ev[i];
    switch (e->kind) {
      case EV_GREAT:
      case EV_GOOD: {
        const cn_note *n = cn_note_of(g, e->singer, e->value);
        bool tog = n->flags & CN_TOGETHER;
        choir_hit(e->singer, e->kind == EV_GREAT, tog);
        hud_word(e->singer, e->kind == EV_GREAT ? 0 : 1);
        music_part(e->singer, 1);
        if (!g->s[e->singer].cpu) cw_input_rumble(e->singer, 0.0f, e->kind == EV_GREAT ? 0.22f : 0.12f, 50);
        d_events_hit++;
        break;
      }
      case EV_MISS: choir_miss(e->singer); music_part(e->singer, 0); break;
      case EV_STRAY: d_strays[e->singer]++; break;
      case EV_TOGETHER:
        for (int p = 0; p < NP; p++) hud_word(p, 2);
        break;
      case EV_STAR:
        hud_house(e->house, e->value);
        world_house_cheer(e->house);
        if (!GS.attract) world_burst("StarBurst", world_roof(e->house));
        break;
      case EV_DOOR:
        d_doors_opened++;
        world_burst("Fountain", world_door(e->house));
        world_burst("SparkGold", world_door(e->house));
        for (int p = 0; p < NP; p++)
          if (!g->s[p].cpu) cw_input_rumble(p, 0.35f, 0.45f, 300);
        break;
      default: break;
    }
    if (!GS.attract) audio_event(e);
  }
  GS.sing_t++;
  if (GS.attract && (g->finished || g->house_now >= 1)) attract_begin();
  else if (!GS.attract && g->finished) finish_carol();
}

static bool any_pressed(cw_action a) {
  for (int i = 0; i < cw_shell_players(); i++)
    if (cw_action_just_pressed(i, a)) return true;
  return false;
}

static void tick_pick(void) {
  if (any_pressed(a_left)) GS.pick = (GS.pick + CN_SONGS - 1) % CN_SONGS, audio_ui(UI_MOVE);
  if (any_pressed(a_right)) GS.pick = (GS.pick + 1) % CN_SONGS, audio_ui(UI_MOVE);
  if (any_pressed(a_accept)) audio_ui(UI_SELECT), go_carol(song_order(GS.pick));
}

static void tick_results(void) {
  GS.results_t++;
  bool next = GS.results_t > 250 && any_pressed(a_accept);
#ifdef CAROLS_AUTO
  next = GS.results_t > 480;
#endif
  if (!next) return;
  audio_ui(UI_SELECT);
  if (loops_left > 0 && --loops_left == 0) { cw_shell_to_title(); attract_begin(); return; }
#ifdef CAROLS_AUTO
  go_carol(ENV("CAROLS_SONG") ? env_int("CAROLS_SONG", 0) : (GS.song + 1) % CN_SONGS);
#else
  GS.pick = (GS.pick + 1) % CN_SONGS;
  GS.ph = PH_PICK;
  music_set_volume(0.35f, 0.8f);
#endif
}

static void publish(void) {
  const cn_game *g = &GS.game;
  d_phase = GS.ph, d_song = GS.song, d_ms = (int32_t)GS.ms, d_house = g->house_now, d_finished = g->finished;
  d_hash = cn_hash(g), d_total_stars = cn_total_stars(g), d_people = g->people;
  for (int h = 0; h < CN_HOUSES; h++) d_stars[h] = g->stars[h], d_door[h] = g->door[h], d_warmth[h] = g->warmth[h], d_together[h] = g->together_all[h];
  for (int p = 0; p < NP; p++) {
    const cn_singer *s = &g->s[p];
    d_great[p] = s->great, d_good[p] = s->good, d_miss[p] = s->miss, d_cpu[p] = s->cpu, d_holds[p] = s->holds, d_streak[p] = s->best_streak;
    d_err[p] = s->err_n ? s->abs_err_sum / (float)s->err_n : 0;
    d_award[p] = GS.award[p];
  }
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  extern void music_debug_tick(void);
  music_tick(TICK);
  music_debug_tick();
  bool play = cw_shell_update();
  GS.ticks++;
  if (!play) {
    /* the title, join and pages: the choir sings on the street behind them */
    if (GS.ph != PH_ATTRACT && !cw_loading_active() && (cw_shell_screen_now() == CW_SHELL_TITLE)) attract_begin();
    if (GS.ph == PH_ATTRACT) sing_tick();
  } else {
    switch (GS.ph) {
      case PH_SING: sing_tick(); break;
      case PH_PICK: tick_pick(); break;
      case PH_RESULTS: tick_results(); break;
      case PH_ATTRACT: sing_tick(); break;
    }
  }
  GS.ms = (float)music_ms();
  publish();
}

static void update(void *user, double dt) {
  (void)user, (void)dt;
  warm_finish();
}

static double last_render;
static void render(void *user, double alpha) {
  (void)user, (void)alpha;
  double now = cw_time();
  float fdt = last_render > 0 ? fminf((float)(now - last_render), 0.1f) : TICK;
  last_render = now;
  float ms = GS.ph == PH_SING || GS.ph == PH_ATTRACT ? (float)music_ms() : GS.ms;
  if (GS.ph == PH_SING || GS.ph == PH_ATTRACT) GS.ms = ms;
  choir_tick(&GS.game, ms, fdt);
  world_tick(&GS.game, ms, fdt);
  world_view((float)now);
  cw_quality_auto_measure(cw_shell_hud_shown() && GS.ph == PH_SING && !warm_busy());
  if (!warm_busy()) builds_frame();
  hud_draw();
  cw_shell_draw();
  d_live_ms = (int32_t)ms;
}

static void draw_page(int index, cw_vec2 canvas, void *user) {
  (void)user;
  hud_draw_page(index, canvas);
}

/* debug requests */
static void cmd_carol(int argc, const char **argv, cw_reply *r) {
  int s = argc > 1 ? atoi(argv[1]) : 0;
  if (s < 0 || s >= CN_SONGS) { cw_reply_error(r, "carol <0..3>"); return; }
  go_carol(s);
  cw_reply_printf(r, "{\"carol\":%d}", s);
}
static void cmd_status(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_reply_printf(r, "{\"phase\":%d,\"song\":%d,\"ms\":%.0f,\"house\":%d,\"stars\":%d}", GS.ph, GS.song, GS.ms, GS.game.house_now, cn_total_stars(&GS.game));
}
static void cmd_grounding(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  d_props_floating = world_grounding(&d_props_worst, &d_props_placed);
  cw_reply_printf(r, "{\"placed\":%d,\"floating\":%d,\"worst\":%.3f}", d_props_placed, d_props_floating, d_props_worst);
}
static void cmd_results(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  /* the art's results: the carol skipped to its end with what was sung so far */
  if (GS.ph != PH_SING) { cw_reply_error(r, "results: not singing"); return; }
  finish_carol();
  cw_reply_printf(r, "{\"results\":1}");
}

int g_art;
static void cmd_art(int argc, const char **argv, cw_reply *r) {
  g_art = argc > 1 ? atoi(argv[1]) : 1;
  cw_reply_printf(r, "{\"art\":%d}", g_art);
}
static void cmd_artcam(int argc, const char **argv, cw_reply *r) {
  extern void world_art_cam(bool on, const float v[7]);
  float v[7] = { 0, 0, 0, 0, 0, 0, 46 };
  for (int k = 0; k < 7 && k + 1 < argc; k++) v[k] = (float)atof(argv[k + 1]);
  world_art_cam(argc >= 7, v);
  cw_reply_printf(r, "{\"artcam\":%d}", argc >= 7);
}

static void init(void *user) {
  (void)user;
  cw_project_load_input();
  a_sing = cw_action_find("sing"), a_ring = cw_action_find("ring");
  cw_quality_auto(true, 0);
  static const char *const titles[2] = { "How to play", "Credits" };
  cw_shell_desc d = {
    .title = "Lantern Choir",
    .subtitle = "sing carols from house to house",
    .max_players = NP,
    .shared_screen = true,
    .cpu_seats = true,
    .game_save_size = sizeof(save_data),
    .game_save_version = 1,
    .start = start,
    .quit = quit,
    .sound = shell_sound,
    .screen_changed = shell_screen,
    .menu_update = menu_update,
    .draw_page = draw_page,
    .settings_items = SETTINGS,
    .settings_item_count = 4,
    .prompts_setting = true, /* the first house's "sing on the stars" */
    .accent = { 1.0f, 0.82f, 0.36f, 1 },
  };
  d.title_items[0] = titles[0], d.title_items[1] = titles[1];
  for (int s = 0; s < NP; s++) d.seat_names[s] = CAROLER[s].name, d.seat_colors[s] = cw_hex((CAROLER[s].color << 8) | 0xff);
  GS.set_cpu = 1;
  d.font = cw_font_load("fonts/Fredoka-Bold.ttf", NULL);
  cw_shell_init(&d);
  {
    save_data *sv = cw_shell_game_save();
    if (sv) for (int i = 0; i < CN_SONGS; i++) g_best_stars[i] = sv->best[i];
  }
  a_accept = cw_action_find("ui_accept"), a_left = cw_action_find("ui_left"), a_right = cw_action_find("ui_right");
  /* the street, the choir, the HUD, the music and the sounds are made under the loading screen (init_step) */
  builds_init();
  GS.ph = PH_ATTRACT;
  cw_debug_i32("cn.phase", &d_phase);
  cw_debug_i32("cn.song", &d_song);
  cw_debug_i32("cn.ms", &d_ms);
  cw_debug_i32("cn.live_ms", &d_live_ms);
  cw_debug_i32("cn.house", &d_house);
  cw_debug_i32("cn.people", &d_people);
  cw_debug_i32("cn.finished", &d_finished);
  cw_debug_i32("cn.carols_done", &d_carols_done);
  cw_debug_i32("cn.total_stars", &d_total_stars);
  cw_debug_i32("cn.hits", &d_events_hit);
  cw_debug_i32("cn.doors_opened", &d_doors_opened);
  cw_debug_u32("cn.hash", &d_hash);
  cw_debug_field("cn.stars", d_stars, CW_DBG_I32, CN_HOUSES);
  cw_debug_field("cn.door", d_door, CW_DBG_I32, CN_HOUSES);
  cw_debug_field("cn.together", d_together, CW_DBG_I32, CN_HOUSES);
  cw_debug_f32_array("cn.warmth", d_warmth, CN_HOUSES);
  cw_debug_field("cn.great", d_great, CW_DBG_I32, NP);
  cw_debug_field("cn.good", d_good, CW_DBG_I32, NP);
  cw_debug_field("cn.miss", d_miss, CW_DBG_I32, NP);
  cw_debug_field("cn.cpu", d_cpu, CW_DBG_I32, NP);
  cw_debug_field("cn.holds", d_holds, CW_DBG_I32, NP);
  cw_debug_field("cn.streak", d_streak, CW_DBG_I32, NP);
  cw_debug_field("cn.presses", d_presses, CW_DBG_I32, NP);
  cw_debug_field("cn.strays", d_strays, CW_DBG_I32, NP);
  cw_debug_field("cn.award", d_award, CW_DBG_I32, NP);
  cw_debug_f32_array("cn.err", d_err, NP);
  cw_debug_f32_array("cue.y", g_cue_y, NP);
  cw_debug_f32_array("cue.ring_y", g_cue_ring_y, NP);
  cw_debug_f32_array("cue.hold", g_cue_hold, NP);
  cw_debug_field("cue.kind", g_cue_kind, CW_DBG_I32, NP);
  cw_debug_i32("props.placed", &d_props_placed);
  cw_debug_i32("props.floating", &d_props_floating);
  cw_debug_f32("props.worst", &d_props_worst);
  cw_debug_command("carol", "carol <0..3>: sing that carol now", cmd_carol);
  cw_debug_command("cn", "cn: the phase, carol, song time, house and stars", cmd_status);
  cw_debug_command("grounding", "grounding: how many models stand off the ground (props.floating)", cmd_grounding);
  cw_debug_command("art", "art <0|1>: hide the HUD for launcher art", cmd_art);
  cw_debug_command("artcam", "artcam px py pz tx ty tz [fov] | artcam off: a camera for launcher art (x from the choir)", cmd_artcam);
  cw_debug_command("results", "results: end the carol now (the art's results)", cmd_results);
  extern void music_debug(void);
  music_debug();
}

/* The parts of the start too long for one frame, one a frame under the loading screen before the warm-up's own steps
 * (warm.c calls this until it is done): a frame that runs for long is a window that cannot be redrawn, and looks
 * locked up. The HUD's glyphs are baked about 20 ms a call (hud_glyphs_step). The first call is the frame init ran in. */
bool init_step(int *done, int *total) {
  static int part, world;
  const int PARTS = 7 + world_init_parts();
  switch (part) {
    case 0: break;
    case 1:
      world_init_part(world++);
      if (world < world_init_parts()) return *done = part + world, *total = PARTS, false;
      break;
    case 2: choir_init(); break;
    case 3: hud_init(); break;
    case 4: if (!hud_glyphs_step(20)) return *done = part + world, *total = PARTS, false; break;
    case 5: music_init(); break;
    case 6: audio_init(); break;
  }
  part++;
  *done = part + world, *total = PARTS;
  return part > 6;
}

static void tick_hook(void *user, double dt) {
  static int lift_read;
  if (!lift_read && GS.ticks > 2) {
    lift_read = 1;
    float lift = (float)env_int("CAROLS_LIFT", 0) * 0.25f;
    if (lift > 0) world_set_lift(lift), world_build(GS.song);
  }
  fixed_update(user, dt);
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .width = 1920, .height = 1080, .debug = true, .init = init, .fixed_update = tick_hook, .update = update, .render = render, .warmup = warm_step };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &app);
}
