/* train (Tinsel Tracks): lay track ahead of a little steam train so it reaches the station, stop after stop, all the
 * way to the North Pole. One to four kids on one screen, computer kids in the seats nobody holds.
 *
 * The flow: title (computer kids playing the first stop behind it) -> join (the shell: four seats) -> the map of the six
 * stops -> a round (ready, go: the train sets off and the kids lay its way) -> the round's end (the train at the
 * station, the stars, an award for each kid) -> the next stop, or try again.
 *
 * Parts: sim.c / levels.c (the rules and the maps: pure, headless-tested), world.c (the land, the props, the light),
 * track.c (the pieces laid, the cursors, the cue), train3d.c (the train), kids.c (the kids), view.c (the camera), fx.c
 * (steam, puffs, glitter, confetti, snow), hud.c (the screens over play), audio.c (sounds and music made in code),
 * warm.c / builds.c (everything built under the loading screen), flash.c (the flash meters).
 *
 * Test switches (cw_test_env, read from frame 2): TRAIN_PLAYERS (people, default 1 in the _auto build), TRAIN_LEVEL
 * (the first stop), TRAIN_SEED, TRAIN_CPU (0 off, 1 gentle, 2 busy: the computer seats), TRAIN_IDLE (1: the people never
 * touch the pad), TRAIN_BOT (1: the newcomer, who reads only the gold tile; 2: the newcomer's control, who walks away from
 * it), TRAIN_NO_SUPPLY (1: no track at all, a control), TRAIN_LOOPS (rounds before the auto build stops), TRAIN_STROBE,
 * TRAIN_LIFT, TRAIN_WARM_SKIP, TRAIN_CONTRAST_AUDIT, TRAIN_PILL_OLD, TRAIN_NO_HUD (the gates' switches). */
#include "game.h"

#include "cartwheel/pick3d.h"

game_state GS;
const char *const AWARD_NAME[AW_COUNT] = { "Track Boss", "Bridge Builder", "Tunnel Digger", "Switch Star", "Crate Finder", "Super Helper" };
static cw_action a_left, a_right, a_up, a_down, a_build, a_shape, a_take, a_whistle, a_to_end, a_accept, a_ui_left, a_ui_right;
static int32_t d_phase, d_state, d_level, d_supply, d_wagons, d_stars, d_rounds, d_won, d_out, d_ticks, d_players, d_hash, d_engine_c, d_view_c;
static int32_t d_placed[SEATS], d_cursor[SEATS * 2], d_couples, d_bridges, d_tunnels, d_switches, d_crates, d_events, d_kids_floating, d_round_ticks;
static int32_t d_newcomer_ok, d_cue_c, d_cue_r, d_stopped;
static float d_wait, d_speed, d_u;
static int loops_left = -1;
static bool auto_started;
static sim_game attract;
static int title_t;
#ifdef TRAIN_AUTO
static uint32_t bot_rng = 12345;
#endif
static int rep_t[SEATS][4];

static const char *ENV(const char *n) { return cw_test_env(n); }
static int env_int(const char *n, int def) {
  const char *v = ENV(n);
  return v && *v ? atoi(v) : def;
}

static const char *const CPU_CH[] = { "Gentle", "Busy", "Off" };
static cw_shell_setting SETTINGS[1] = {
  { .label = "Computer kids", .key = "cpu", .value = &GS.set_cpu, .choices = CPU_CH, .count = 3 },
};
static int cpu_level(void) {
  if (ENV("TRAIN_CPU")) return env_int("TRAIN_CPU", 1);
  return GS.set_cpu == 0 ? 1 : GS.set_cpu == 1 ? 2 : 0;
}

/* ── building a stop ── */
static int built_level = -1;
void game_build_level(int level) {
  sim_game_init(&GS.game, level, 1, 2, 1);
  world_build(&GS.game.L, level);
  track_build(&GS.game);
  train3d_reset(&GS.game);
  kids_reset(&GS.game);
  fx_level(level);
  built_level = level;
}

static void start_round(int level) {
  GS.level = level;
  GS.seed = (uint32_t)env_int("TRAIN_SEED", 1) * 7919u + (uint32_t)level * 31u + (uint32_t)d_rounds * 13u;
  sim_game_init(&GS.game, level, GS.players, cpu_level(), GS.seed);
  if (env_int("TRAIN_NO_SUPPLY", 0)) GS.game.supply = 0;
  track_build(&GS.game);
  train3d_reset(&GS.game);
  kids_reset(&GS.game);
  kids_cheer(false);
  view_snap(&GS.game);
  GS.ph = PH_PLAY;
  GS.play_t = 0;
  for (int i = 0; i < SEATS; i++) GS.award[i] = -1;
  audio_music(MUS_PLAY);
}

/* another stop is built under a loading screen (cw_loading_begin), never in a frame of play */
static int loading_level = -1, loading_step;
static bool loading_play;
static void attract_reset(void);
static bool level_step(void *user) {
  (void)user;
  cw_loading_set(loading_step, 2, CW_LOAD_MESHES);
  if (loading_step++ == 0) return false;
  sim_level_build(&GS.game.L, loading_level);
  world_build(&GS.game.L, loading_level);
  fx_level(loading_level);
  built_level = loading_level;
  if (loading_play) start_round(loading_level);
  else attract_reset();
  loading_level = -1;
  return true;
}
/* to a stop: play a round there, or (play false) only build it for the title's background */
static void go_level(int level, bool play) {
  if (level != built_level || (play && env_int("TRAIN_LIFT", 0))) {
    loading_level = level, loading_step = 0, loading_play = play;
    builds_loading();
    cw_loading_begin(level_step, NULL);
    return;
  }
  if (play) start_round(level);
  else attract_reset();
}

static void start(int players, void *user) {
  (void)user;
  GS.players = players < 1 ? 1 : players > SEATS ? SEATS : players;
  int level = ENV("TRAIN_LEVEL") ? env_int("TRAIN_LEVEL", 0) : -1;
  if (level >= 0 && level < LEVELS) go_level(level, true);
  else {
    GS.ph = PH_MAP;
    save_data *sv = cw_shell_game_save();
    GS.pick = sv ? (sv->reached < LEVELS ? sv->reached : LEVELS - 1) : 0;
  }
}

static void quit(void *user) {
  (void)user;
  audio_quiet();
  kids_cheer(false);
  GS.ph = PH_ATTRACT;
  go_level(0, false);
  audio_music(MUS_TITLE);
}

static void shell_sound(cw_shell_sound s, void *user) {
  (void)user;
  audio_ui(s == CW_SHELL_SND_MOVE ? UI_MOVE : s == CW_SHELL_SND_BACK ? UI_BACK : UI_SELECT);
}

/* ── the title's background: computer kids playing the built stop ── */
static int attract_hold;
static void attract_reset(void) {
  sim_game *A = &attract;
  sim_game_init(A, built_level < 0 ? 0 : built_level, 0, 2, 5u + (uint32_t)title_t);
  for (int i = 0; i < SEATS; i++) A->cpu_seat[i] = true;
  track_build(A);
  train3d_reset(A);
  kids_reset(A);
  kids_cheer(false);
  view_snap(A);
  attract_hold = 0;
}
static void attract_tick(void) {
  sim_game *A = &attract;
  title_t++;
  if (A->L.w == 0 || A->level != built_level) { attract_reset(); return; }
  if (A->state == RS_WON || A->state == RS_OUT) {
    kids_cheer(A->state == RS_WON);
    if (++attract_hold > 300) attract_reset();
    return;
  }
  sim_input in[SEATS];
  memset(in, 0, sizeof in);
  for (int i = 0; i < SEATS; i++) sim_cpu_input(A, i, &in[i], 2);
  sim_game_tick(A, in);
}

static void publish(void);
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  publish(); /* (the menus' frames too: a test reads the phase on the title and the join) */
  if (screen == CW_SHELL_TITLE || screen == CW_SHELL_JOIN || screen == CW_SHELL_PAGE) attract_tick();
#ifdef TRAIN_AUTO
  static int title_ticks;
  if (screen == CW_SHELL_TITLE && !auto_started && ++title_ticks > 3) {
    auto_started = true;
    int n = env_int("TRAIN_PLAYERS", 1);
    cw_shell_start(n < 1 ? 1 : n > 4 ? 4 : n);
    loops_left = env_int("TRAIN_LOOPS", -1);
  }
#else
  (void)auto_started;
#endif
}

/* ── one tick of play ── */
static bool repeat(int i, int k, cw_action a) {
  if (!cw_action_pressed(i, a)) { rep_t[i][k] = 0; return false; }
  int t = rep_t[i][k]++;
  return t == 0 || (t >= 14 && (t - 14) % 6 == 0);
}
static void read_input(int i, sim_input *in) {
  memset(in, 0, sizeof *in);
  in->pair = -1;
#ifdef TRAIN_AUTO
  if (env_int("TRAIN_IDLE", 0)) return;
  int bot = env_int("TRAIN_BOT", 0);
  if (bot) { sim_newcomer_input(&GS.game, i, in, bot == 2, &bot_rng); return; }
  sim_cpu_input(&GS.game, i, in, 2);
  return;
#endif
  if (repeat(i, 0, a_left)) in->dc = -1;
  else if (repeat(i, 1, a_right)) in->dc = 1;
  if (repeat(i, 2, a_up)) in->dr = -1;
  else if (repeat(i, 3, a_down)) in->dr = 1;
  in->build = cw_action_just_pressed(i, a_build);
  in->next_shape = cw_action_just_pressed(i, a_shape);
  in->take = cw_action_just_pressed(i, a_take);
  in->whistle = cw_action_pressed(i, a_whistle);
  in->to_end = cw_action_just_pressed(i, a_to_end);
}
static bool any_pressed(cw_action a) {
  for (int i = 0; i < GS.players; i++)
    if (cw_action_just_pressed(i, a)) return true;
  return false;
}

static void give_awards(void) {
  const sim_game *G = &GS.game;
  /* each kid the first award they earned that nobody has yet (the most pieces the train ran over first); a kid who
   * earned none is a Super Helper */
  bool taken[AW_COUNT] = { false };
  int order[SEATS] = { 0, 1, 2, 3 };
  for (int a = 0; a < SEATS; a++)
    for (int b = a + 1; b < SEATS; b++)
      if (G->s[order[b]].used > G->s[order[a]].used) { int t = order[a]; order[a] = order[b], order[b] = t; }
  for (int k = 0; k < SEATS; k++) {
    int i = order[k];
    const sim_seat *s = &G->s[i];
    int want[5], n = 0;
    if (k == 0 && s->used > 0) want[n++] = AW_BUILDER;
    if (s->tunnels > 0) want[n++] = AW_TUNNEL;
    if (s->bridges > 0) want[n++] = AW_BRIDGE;
    if (s->switches > 0) want[n++] = AW_SWITCH;
    if (s->bundles > 0) want[n++] = AW_CRATE;
    GS.award[i] = AW_HELPER;
    for (int q = 0; q < n; q++)
      if (!taken[want[q]]) { GS.award[i] = want[q], taken[want[q]] = true; break; }
  }
}

static void finish_round(void) {
  GS.ph = PH_END;
  GS.end_t = 0;
  const sim_game *G = &GS.game;
  give_awards();
  d_rounds++;
  if (G->state == RS_WON) {
    d_won++;
    save_data *sv = cw_shell_game_save();
    if (sv) {
      if (G->stars > sv->stars[GS.level]) sv->stars[GS.level] = G->stars;
      if (GS.level + 1 > sv->reached && GS.level + 1 < LEVELS) sv->reached = GS.level + 1;
      sv->rounds++;
      cw_shell_save_commit();
    }
    audio_music(MUS_END);
    kids_cheer(true);
  } else {
    d_out++;
    audio_music(MUS_NONE);
  }
  /* the newcomer's check: the first round reached the station */
  d_newcomer_ok = G->state == RS_WON;
}

static void tick_map(void) {
  save_data *sv = cw_shell_game_save();
  int reached = sv ? sv->reached : 0;
  if (any_pressed(a_ui_left) && GS.pick > 0) GS.pick--, audio_ui(UI_MOVE);
  if (any_pressed(a_ui_right) && GS.pick < reached && GS.pick < LEVELS - 1) GS.pick++, audio_ui(UI_MOVE);
  if (any_pressed(a_accept)) audio_ui(UI_SELECT), go_level(GS.pick, true);
  attract_tick();
}

static void tick_play(void) {
  sim_game *G = &GS.game;
  sim_input in[SEATS];
  memset(in, 0, sizeof in);
  for (int i = 0; i < SEATS; i++) {
    in[i].pair = -1;
    if (i < G->seats) read_input(i, &in[i]);
    else if (G->cpu_seat[i]) sim_cpu_input(G, i, &in[i], G->cpu_level);
  }
  int prev_look = G->look_t;
  int prev_state = G->state;
  /* the cue a kid has: the shape best at the tile they stand on comes first (sim_shapes), so a fresh tile resets it */
  sim_game_tick(G, in);
  GS.play_t++;
  if (G->state == RS_LOOK && G->look_t >= 60 && G->look_t % 60 == 0 && G->look_t != prev_look) audio_ui(UI_COUNT);
  if (prev_state == RS_LOOK && G->state == RS_RUN) audio_ui(UI_GO);
  audio_events(G);
  for (int i = 0; i < SEATS; i++) {
    const sim_seat *s = &G->s[i];
    t3_vec3 tp = tile_pos(s->c, s->r);
    if (s->ev & EV_PLACE) {
      track_drop(s->c, s->r);
      kids_place(i);
      fx_burst(FXB_PUFF, (t3_vec3){ tp.x, 0.1f, tp.z }, 0);
      if (i < G->seats) cw_input_rumble(i, 0.15f, 0.25f, 70);
      d_events |= 1;
      const sim_tile *t = &G->L.t[s->r][s->c];
      if (t->terrain == T_RIVER) hud_toast(i, "Bridge!", KIDS[i].color), d_bridges++;
      if (t->terrain == T_MOUNT) hud_toast(i, "Tunnel!", KIDS[i].color), d_tunnels++;
    }
    if (s->ev & EV_BUNDLE) {
      fx_burst(FXB_SPARKLE, (t3_vec3){ tp.x + 0.9f, 0.8f, tp.z - 0.9f }, 0);
      hud_toast(i, "+3 track!", 0xffd040);
      d_crates++;
    }
    if (s->ev & EV_SWITCH) {
      fx_burst(FXB_STARS, (t3_vec3){ tp.x, 1.0f, tp.z }, KIDS[i].color);
      if (i < G->seats) cw_input_rumble(i, 0.3f, 0.2f, 90);
      d_switches++;
    }
    if (s->ev & EV_TAKE) fx_burst(FXB_PUFF, (t3_vec3){ tp.x, 0.1f, tp.z }, 0);
  }
  uint32_t t = G->tev;
  if (t & TE_COUPLE) {
    const sim_seg *sg = &G->seg[0];
    train3d_couple(G->wagons - 1, G->wagon_kind[G->wagons - 1], sg->c, sg->r);
    t3_vec3 p = tile_pos(sg->c, sg->r);
    fx_burst(FXB_SPARKLE, (t3_vec3){ p.x, 1.2f, p.z + 1.2f }, 0);
    hud_toast(-1, "Toy wagon!", 0xffd040);
    for (int i = 0; i < G->seats; i++) cw_input_rumble(i, 0.4f, 0.4f, 160);
    d_couples++, d_events |= 2;
  }
  if (t & TE_BRIDGE) d_events |= 4;
  if (t & TE_TUNNEL) d_events |= 8;
  if (t & TE_STOP) hud_toast(-1, "More track!", 0x9ad8ff);
  if (t & TE_ARRIVE) {
    t3_vec3 p = train3d_engine_pos();
    fx_burst(FXB_CONFETTI, (t3_vec3){ p.x, 2, p.z }, 0);
    for (int i = 0; i < G->seats; i++) cw_input_rumble(i, 0.5f, 0.5f, 300);
    d_events |= 16;
  }
  for (int i = 0; i < SEATS; i++)
    if (in[i].whistle && !(G->s[i].ev & EV_WHISTLE)) { /* (held) */ }
  static int done_t;
  if (G->state == RS_WON || G->state == RS_OUT) done_t++;
  else done_t = 0;
  if (done_t > (G->state == RS_WON ? 120 : 60)) finish_round(), done_t = 0;
}

static void tick_end(void) {
  GS.end_t++;
  const sim_game *G = &GS.game;
  if (G->state == RS_WON)
    for (int k = 0; k < 3; k++) {
      bool has = k == 0 || (k == 1 && G->wagons >= G->L.wagons_total) || (k == 2 && G->wait_t < 8.0f);
      if (has && GS.end_t == 40 + k * 30 + 10) audio_ui(UI_STAR);
    }
  /* the world keeps going: the train at the station, steam, the kids cheering */
  sim_input in[SEATS];
  memset(in, 0, sizeof in);
  sim_game_tick(&GS.game, in);
  bool next = GS.end_t > 150 && any_pressed(a_accept);
#ifdef TRAIN_AUTO
  next = GS.end_t > 300;
#endif
  if (!next) return;
  audio_ui(UI_SELECT);
  kids_cheer(false);
  if (loops_left > 0 && --loops_left == 0) { GS.ph = PH_ATTRACT; go_level(0, false); return; }
  int lv = G->state == RS_WON ? (GS.level + 1) % LEVELS : GS.level;
#ifdef TRAIN_AUTO
  if (ENV("TRAIN_LEVEL") && env_int("TRAIN_STAY", 0)) lv = GS.level;
#endif
  go_level(lv, true);
}

static void publish(void) {
  const sim_game *G = GS.ph == PH_PLAY || GS.ph == PH_END ? &GS.game : &attract;
  d_phase = (int32_t)GS.ph, d_state = G->state, d_level = G->level, d_supply = G->supply, d_wagons = G->wagons, d_stars = G->stars;
  d_players = GS.players, d_hash = (int32_t)G->hash, d_engine_c = G->seg[0].c, d_view_c = G->view_c;
  d_wait = G->wait_t, d_speed = G->v, d_u = G->u, d_cue_c = G->cue_c, d_cue_r = G->cue_r, d_stopped = G->stopped;
  d_round_ticks = G->ticks;
  for (int i = 0; i < SEATS; i++) d_placed[i] = G->s[i].placed, d_cursor[i * 2] = G->s[i].c, d_cursor[i * 2 + 1] = G->s[i].r;
  int fl = 0;
  for (int i = 0; i < SEATS; i++) {
    t3_vec3 p = kid_pos(i);
    if (p.y > world_ground(p.x, p.z) + 0.05f) fl++;
  }
  d_kids_floating = fl;
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  if (!cw_shell_update()) return;
  d_ticks++;
  switch (GS.ph) {
    case PH_MAP: tick_map(); break;
    case PH_PLAY: tick_play(); break;
    case PH_END: tick_end(); break;
    case PH_ATTRACT: if (cw_shell_screen_now() == CW_SHELL_PLAY) attract_tick(); break;
  }
  publish();
}

static void update(void *user, double dt) {
  (void)user, (void)dt;
  warm_finish();
}

static int g_cam_on;
static float g_cam[7];
static double last_render;
static void render(void *user, double alpha) {
  (void)user;
  double now = cw_time();
  float fdt = last_render > 0 ? (float)fmin(now - last_render, 0.1) : 1.0f / 60;
  last_render = now;
  bool playing = GS.ph == PH_PLAY || GS.ph == PH_END;
  bool menu = cw_shell_screen_now() != CW_SHELL_PLAY && cw_shell_screen_now() != CW_SHELL_PAUSE && cw_shell_screen_now() != CW_SHELL_SETTINGS;
  const sim_game *G = playing && !menu ? &GS.game : &attract;
  if (G->L.w) {
    train3d_draw(G, (float)alpha, fdt);
    kids_draw(G, fdt);
    track_tick(G, fdt);
    world_tick(G, fdt);
    fx_tick(G, fdt);
    if (GS.ph == PH_END && !menu) view_end(G, (float)GS.end_t / 60.0f);
    else if (playing && !menu) view_tick(G, fdt);
    else view_attract(G, (float)title_t / 60.0f);
  }
  if (g_cam_on == 2) { /* camtrain: from beside the engine, toward a point along it */
    t3_vec3 e = train3d_engine_pos();
    float y = train3d_engine_yaw(), fx = cw_sin(y), fz = cw_cos(y), rx = fz, rz = -fx;
    cw_node c = view_camera();
    cw_node3d_set_position(c, (t3_vec3){ e.x + fx * g_cam[0] + rx * g_cam[2], e.y + g_cam[1], e.z + fz * g_cam[0] + rz * g_cam[2] });
    cw_node3d_look_at(c, (t3_vec3){ e.x + fx * g_cam[3], e.y + g_cam[4], e.z + fz * g_cam[3] }, (t3_vec3){ 0, 1, 0 });
    cw_node_set(c, "fov", cw_val_float(g_cam[5]));
  } else if (g_cam_on) {
    cw_node c = view_camera();
    cw_node3d_set_position(c, (t3_vec3){ g_cam[0], g_cam[1], g_cam[2] });
    cw_node3d_look_at(c, (t3_vec3){ g_cam[3], g_cam[4], g_cam[5] }, (t3_vec3){ 0, 1, 0 });
    cw_node_set(c, "fov", cw_val_float(g_cam[6]));
  }
  cw_quality_auto_measure(cw_shell_hud_shown() && GS.ph == PH_PLAY && !warm_busy());
  if (!warm_busy()) builds_frame();
  hud_draw();
  cw_shell_draw();
  if (cw_shell_screen_now() == CW_SHELL_TITLE) { /* the name over the shell's menu */
    cw_r2d_begin(NULL);
    hud_draw_title(cw_r2d_canvas_size(), (float)title_t / 60.0f);
    cw_r2d_end();
  }
}

static void draw_page(int index, cw_vec2 canvas, void *user) {
  (void)user;
  hud_draw_page(index, canvas);
}

/* a free camera for looking (dev and the art shots): "cam x y z lx ly lz [fov]", "cam off" */
static void cmd_cam(int argc, const char **argv, cw_reply *r) {
  if (argc >= 2 && !strcmp(argv[1], "off")) { g_cam_on = 0; cw_reply_printf(r, "{\"cam\":0}"); return; }
  if (!strcmp(argv[0], "camtrain")) {
    if (argc < 7) { cw_reply_error(r, "camtrain ahead up side look_ahead look_up fov"); return; }
    for (int k = 0; k < 6; k++) g_cam[k] = (float)atof(argv[k + 1]);
    g_cam_on = 2;
    cw_reply_printf(r, "{\"cam\":2}");
    return;
  }
  if (argc < 7) { cw_reply_error(r, "cam x y z lx ly lz [fov] | cam off"); return; }
  for (int k = 0; k < 7 && k + 1 < argc; k++) g_cam[k] = (float)atof(argv[k + 1]);
  if (argc < 8) g_cam[6] = 36;
  g_cam_on = 1;
  cw_reply_printf(r, "{\"cam\":1}");
}
static void cmd_status(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  const sim_game *G = &GS.game;
  cw_reply_printf(r, "{\"phase\":%d,\"level\":%d,\"state\":%d,\"supply\":%d,\"wagons\":%d,\"engine\":[%d,%d],\"cue\":[%d,%d,%d]}", GS.ph, G->level, G->state, G->supply, G->wagons, G->seg[0].c, G->seg[0].r, G->cue_c, G->cue_r, G->cue_pair);
}

static void init(void *user) {
  (void)user;
  cw_project_load_input();
  a_left = cw_action_find("move_left"), a_right = cw_action_find("move_right"), a_up = cw_action_find("move_up"), a_down = cw_action_find("move_down");
  a_build = cw_action_find("build"), a_shape = cw_action_find("shape"), a_take = cw_action_find("take"), a_whistle = cw_action_find("whistle"), a_to_end = cw_action_find("to_end");
  if (a_left < 0 || a_build < 0 || a_to_end < 0) CW_FATAL("train: the input map is missing actions");
  cw_quality_auto(true, 0);
  static const char *const titles[2] = { "How to play", "Credits" };
  cw_shell_desc d = {
    .title = "", /* the title screen draws its own logo (hud_draw_title) */
    .max_players = SEATS,
    .game_save_size = sizeof(save_data),
    .game_save_version = 1,
    .start = start,
    .quit = quit,
    .sound = shell_sound,
    .menu_update = menu_update,
    .draw_page = draw_page,
    .settings_items = SETTINGS,
    .settings_item_count = 1,
    .prompts_setting = true, /* the buttons along the bottom */
    .accent = { 1.0f, 0.82f, 0.3f, 1 },
  };
  d.title_items[0] = titles[0], d.title_items[1] = titles[1];
  d.font = hud_font();
  if (!d.font.id) CW_FATAL("train: the word font did not load");
  for (int s = 0; s < SEATS; s++) d.seat_names[s] = KIDS[s].name, d.seat_colors[s] = cw_hex((KIDS[s].color << 8) | 0xff);
  cw_shell_init(&d);
  a_accept = cw_action_find("ui_accept");
  a_ui_left = cw_action_find("ui_left"), a_ui_right = cw_action_find("ui_right");
  /* the world, the track, the train, the kids, the view, the effects, the HUD and the sounds are made under the
   * loading screen (init_step) */
  builds_init();
  GS.ph = PH_ATTRACT;
  cw_debug_i32("train.phase", &d_phase);
  cw_debug_i32("train.state", &d_state);
  cw_debug_i32("train.level", &d_level);
  cw_debug_i32("train.supply", &d_supply);
  cw_debug_i32("train.wagons", &d_wagons);
  cw_debug_i32("train.stars", &d_stars);
  cw_debug_i32("train.rounds", &d_rounds);
  cw_debug_i32("train.won", &d_won);
  cw_debug_i32("train.out", &d_out);
  cw_debug_i32("train.ticks", &d_ticks);
  cw_debug_i32("train.round_ticks", &d_round_ticks);
  cw_debug_i32("train.players", &d_players);
  cw_debug_i32("train.hash", &d_hash);
  cw_debug_i32("train.engine_c", &d_engine_c);
  cw_debug_i32("train.view_c", &d_view_c);
  cw_debug_i32("train.couples", &d_couples);
  cw_debug_i32("train.bridges", &d_bridges);
  cw_debug_i32("train.tunnels", &d_tunnels);
  cw_debug_i32("train.switches", &d_switches);
  cw_debug_i32("train.crates", &d_crates);
  cw_debug_i32("train.events", &d_events);
  cw_debug_i32("train.newcomer_ok", &d_newcomer_ok);
  cw_debug_i32("train.cue_c", &d_cue_c);
  cw_debug_i32("train.cue_r", &d_cue_r);
  cw_debug_i32("train.cue_shown", &g_cue_shown);
  cw_debug_i32("train.stopped", &d_stopped);
  cw_debug_i32("kids.floating", &d_kids_floating);
  cw_debug_i32("props.placed", &g_props_placed);
  cw_debug_i32("props.floating", &g_props_floating);
  cw_debug_f32("train.wait", &d_wait);
  cw_debug_f32("train.speed", &d_speed);
  cw_debug_f32("train.u", &d_u);
  cw_debug_field("train.placed", d_placed, CW_DBG_I32, SEATS);
  cw_debug_field("train.cursor", d_cursor, CW_DBG_I32, SEATS * 2);
  cw_debug_command("train", "train: the phase, stop, round state, supply, wagons, engine and cue", cmd_status);
  cw_debug_command("cam", "cam x y z lx ly lz [fov] | cam off: a free camera", cmd_cam);
  cw_debug_command("camtrain", "camtrain ahead up side look_ahead look_up fov: a camera by the engine", cmd_cam);
}

/* The parts of the start too long for one frame, one a frame under the loading screen before the warm-up's own steps
 * (warm.c calls this until it is done): a frame that runs for long is a window that cannot be redrawn, and looks
 * locked up. The HUD's glyphs are baked about 20 ms a call (hud_glyphs_step). The first call is the frame init ran in. */
bool init_step(int *done, int *total) {
  enum { PARTS = 10 };
  static int part, world;
  switch (part) {
    case 0: break;
    case 1:
      world_init_part(world++); /* (a part a frame) */
      if (world < world_init_parts()) return *done = part, *total = PARTS, false;
      break;
    case 2: track_init(); break;
    case 3: train3d_init(); break;
    case 4: kids_init(); break;
    case 5: view_init(); break;
    case 6: fx_init(); break;
    case 7: hud_init(); break;
    case 8: if (!hud_glyphs_step(20)) return *done = part, *total = PARTS, false; break;
    case 9: audio_init(); break;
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
