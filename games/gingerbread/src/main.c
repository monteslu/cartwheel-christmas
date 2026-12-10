/* gingerbread: build a gingerbread house from falling pieces before the clock runs out, for one to four bakers on one
 * shared screen, computer elves on every other board.
 *
 * The flow: title (computer elves building behind it) -> join (the shell) -> the mode card (Contest: a board each;
 * Together: one big board for everyone) -> three rounds, each: the round card (its targets) -> 3, 2, 1, build ->
 * the round (until every tray is empty or the clock runs out) -> the judges at each house (stars for height, candy
 * and style) -> after round three the podium, an award for every baker -> the mode card again.
 *
 * Parts: sim.c (the boards' physics, the rules and the computer elves: pure, headless-tested), world.c (the kitchen),
 * pieces.c (the pieces as drawn), elves.c (the bakers and the judges), view.c (the camera), fx.c (crumbs, sparkles,
 * confetti), hud.c (everything drawn over the picture), audio.c (sounds and music).
 *
 * Test switches (cw_test_env, read from frame 2): GB_PLAYERS (people, default 1 in the _auto build), GB_MODE (0
 * Contest, 1 Together), GB_SEED, GB_CPU (0-2 the computer elves' level), GB_IDLE (1: the people never touch the
 * pad, in the _auto build), GB_BOT (1: the newcomer, a bot that steers only from the on-screen cues; 2 its control,
 * which steers away from them), GB_ROUND (the first round, 0-2), GB_ROUNDS (rounds a game), GB_LOOPS (games before
 * the auto build stops), GB_STROBE (the flash check's control), GB_LIFT (the grounding check's control),
 * GB_NO_IDLE_READY (the idle seat check's control: an idle person's pieces never come down). */
#include "game.h"
#include "tex.h"

game_state GS;
const baker_def BAKERS[SEATS] = {
  { "Nutmeg", 0xe23a3a, 0xc81e28, 0xf7f0e6 },
  { "Clove", 0x2f7fe0, 0x1f5fc0, 0xf7f0e6 },
  { "Pepper", 0x2fb04a, 0x1e8a36, 0xf7f0e6 },
  { "Honey", 0xf2b51f, 0xe09a10, 0xf7f0e6 },
};
static cw_action a_left, a_right, a_drop, a_turn_l, a_turn_r, a_ice, a_accept, a_back, a_ui_left, a_ui_right;
static int32_t d_phase, d_state, d_round, d_games_done, d_rounds_done, d_players, d_mode, d_t, d_judge, d_ticks, d_boards, d_seats;
static int32_t d_stars[SEATS], d_round_stars[SEATS], d_placed[SEATS], d_lost[SEATS], d_candy[SEATS], d_left[SEATS], d_icing[SEATS], d_human[SEATS];
static int32_t d_board_lost[BOARDS], d_events, d_newcomer_ok, d_newcomer_stars, d_idle_ok, d_mixer, d_pick, d_award[SEATS], d_lift;
static float d_height[SEATS], d_time_left, d_best_height, d_px;
static uint32_t d_hash;
float g_cue_x[SEATS], g_cue_turn[SEATS];
int g_help;
static int loops_left = -1, rounds_per_game = ROUNDS, title_t;
static bool auto_started;
static sim_game attract;
static bool attract_on;
static int stage_ice_at = -1; /* the wobble stage: the tick the tower is iced */

typedef struct { int32_t games, best_stars, unused; } save_data;

static const char *ENV(const char *n) { return cw_test_env(n); }
static int env_int(const char *n, int def) {
  const char *v = ENV(n);
  return v && *v ? atoi(v) : def;
}

static const char *const HELP_CH[] = { "On", "Off" };
static const char *const CPU_CH[] = { "Gentle", "Normal", "Clever" };
static cw_shell_setting SETTINGS[2] = {
  { .label = "Builder help", .key = "help", .value = &GS.set_help, .choices = HELP_CH, .count = 2 },
  { .label = "Computer elves", .key = "cpu", .value = &GS.set_cpu, .choices = CPU_CH, .count = 3 },
};

/* ── where things are ──────────────────────────────────────────────── */

float board_x(const sim_game *g, int b) {
  if (g->mode == MODE_TOGETHER || g->boards <= 1) return 0;
  return ((float)b - (float)(g->boards - 1) * 0.5f) * 4.3f;
}
float seat_board_x(const sim_game *g, int s) { return board_x(g, g->s[s].board); }

/* ── starting things ───────────────────────────────────────────────── */

static int cpu_level(void) { return ENV("GB_CPU") ? env_int("GB_CPU", 1) : GS.set_cpu; }

static void begin_round(void) {
  GS.seed = (uint32_t)env_int("GB_SEED", 1) * 7919u + (uint32_t)GS.round * 101u + (uint32_t)d_games_done * 13u + (uint32_t)GS.mode * 5u;
  sim_round_init(&GS.g, GS.mode, GS.round, GS.players, cpu_level(), true, GS.seed);
  GS.g.hold_idle = env_int("GB_NO_IDLE_READY", 0) != 0;
  if (ENV("GB_ROUND_LEN")) GS.g.round_len = GS.g.time_left = (float)env_int("GB_ROUND_LEN", 100); /* a test's short round */
  world_boards(&GS.g);
  elves_place(&GS.g);
  pieces_clear();
  hud_round_reset();
  view_tick(&GS.g, 0, true);
  GS.ph = PH_PLAY, GS.t = 0;
  audio_music(MUS_PLAY);
}

static void go_intro(void) {
  GS.ph = PH_INTRO, GS.t = 0;
  /* the boards of the coming round, empty, behind the card */
  sim_round_init(&GS.g, GS.mode, GS.round, GS.players, cpu_level(), true, GS.seed);
  world_boards(&GS.g);
  elves_place(&GS.g);
  pieces_clear();
  view_tick(&GS.g, 0, true);
}

static void new_game(int mode) {
  GS.mode = mode;
  GS.round = env_int("GB_ROUND", 0);
  if (GS.round < 0 || GS.round >= ROUNDS) GS.round = 0;
  memset(GS.stars, 0, sizeof GS.stars);
  memset(GS.round_stars, 0, sizeof GS.round_stars);
  attract_on = false;
  elves_podium(false, NULL);
  go_intro();
}

static void start(int players, void *user) {
  (void)user;
  GS.players = players < 1 ? 1 : players > MAX_PLAYERS ? MAX_PLAYERS : players;
  if (ENV("GB_MODE")) new_game(env_int("GB_MODE", 0) ? MODE_TOGETHER : MODE_CONTEST);
  else {
    GS.ph = PH_MODE, GS.t = 0, GS.pick = 0;
    attract_on = true;
  }
}

static void quit(void *user) {
  (void)user;
  audio_quiet();
  elves_podium(false, NULL);
  GS.ph = PH_ATTRACT;
  attract_on = true;
  audio_music(MUS_TITLE);
}

static void shell_sound(cw_shell_sound s, void *user) {
  (void)user;
  audio_ui(s == CW_SHELL_SND_MOVE ? UI_MOVE : s == CW_SHELL_SND_BACK ? UI_BACK : UI_SELECT);
}

/* the title's background: four computer elves building, the camera drifting along the counter */
static void attract_tick(void) {
  if (!attract.boards || attract.state == R_DONE) {
    sim_round_init(&attract, MODE_CONTEST, (title_t / 6000) % ROUNDS, 1, CPU_CLEVER, true, 31u + (uint32_t)title_t);
    attract.s[0].human = false; /* (nobody plays behind the title) */
    world_boards(&attract);
    elves_place(&attract);
    pieces_clear();
  }
  sim_input none[SEATS];
  memset(none, 0, sizeof none);
  sim_tick(&attract, none);
  title_t++;
}
void game_attract_setup(void) {
  attract_tick();
  for (int k = 0; k < 600; k++) attract_tick(); /* a house already going up behind the title */
  pieces_draw(&attract, 1, TICK);
  view_attract(0);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  if (screen == CW_SHELL_TITLE || screen == CW_SHELL_JOIN || screen == CW_SHELL_PAGE) {
    GS.ph = PH_ATTRACT;
    attract_on = true;
    attract_tick();
    elves_tick(&attract, TICK);
  }
#ifdef GINGERBREAD_AUTOPILOT
  static int title_ticks;
  if (screen == CW_SHELL_TITLE && !auto_started && ++title_ticks > 3) { /* the test switches arrive with frame 2 */
    auto_started = true;
    int n = env_int("GB_PLAYERS", 1);
    loops_left = env_int("GB_LOOPS", -1);
    rounds_per_game = env_int("GB_ROUNDS", ROUNDS);
    if (rounds_per_game < 1 || rounds_per_game > ROUNDS) rounds_per_game = ROUNDS;
    cw_shell_start(n < 1 ? 1 : n > 4 ? 4 : n);
  }
#else
  (void)auto_started;
#endif
}

/* ── one tick of play ──────────────────────────────────────────────── */

static int g_bot;
/* the newcomer: it sees only the screen (the twinkle over the good spot, the turn hint), late and a little wrong */
__attribute__((unused)) static void bot_input(int s, sim_input *in) {
  static float seen_x[SEATS][24], seen_t[SEATS][24];
  static int head[SEATS];
  memset(in, 0, sizeof *in);
  const sim_seat *st = &GS.g.s[s];
  if (st->piece < 0) return;
  const sim_piece *p = &GS.g.b[st->board].p[st->piece];
  /* what the screen showed 20 ticks ago */
  head[s] = (head[s] + 1) % 24;
  seen_x[s][head[s]] = g_cue_x[s], seen_t[s][head[s]] = g_cue_turn[s];
  int k = (head[s] + 24 - 20) % 24;
  float cx = seen_x[s][k];
  if (cx > 90) return;
  float wrong = 0.08f * cw_sin((float)GS.g.ticks * 0.05f + (float)s);
  float target = g_bot == 2 ? (cx > 0 ? cx - 1.6f : cx + 1.6f) : cx + wrong;
  float dx = target - p->x;
  in->steer = fabsf(dx) < 0.05f ? 0 : dx > 0 ? 1 : -1;
  if (fabsf(dx) < 0.25f) in->steer *= 0.4f;
  if (seen_t[s][k] > 0.5f && GS.g.ticks % 40 == 0) in->turn_r = true; /* the turn hint, now and then */
  in->fast = fabsf(dx) < 0.08f && (GS.g.ticks / 30) % 3 != 0;     /* drops when it is over the spot, mostly */
}

static void read_input(int i, sim_input *in) {
  memset(in, 0, sizeof *in);
#ifdef GINGERBREAD_AUTOPILOT
  if (env_int("GB_IDLE", 0)) return;
  g_bot = env_int("GB_BOT", 0);
  if (g_bot) { bot_input(i, in); return; }
  sim_cpu_input(&GS.g, i, in);
  return;
#endif
  in->steer = cw_input_axis(i, a_left, a_right);
  in->fast = cw_action_pressed(i, a_drop);
  in->turn_l = cw_action_just_pressed(i, a_turn_l);
  in->turn_r = cw_action_just_pressed(i, a_turn_r);
  in->ice = cw_action_just_pressed(i, a_ice);
}

static bool any_pressed(cw_action a) {
  for (int i = 0; i < GS.players; i++)
    if (cw_action_just_pressed(i, a)) return true;
  return false;
}

static void tick_mode(void) {
  GS.t++;
  if (any_pressed(a_ui_left) || any_pressed(a_ui_right)) GS.pick ^= 1, audio_ui(UI_MOVE);
  bool go = GS.t > 20 && any_pressed(a_accept);
#ifdef GINGERBREAD_AUTOPILOT
  go = GS.t > 60; /* the self-playing build picks Contest (GB_MODE picks before this card) */
#endif
  if (go) audio_ui(UI_SELECT), new_game(GS.pick ? MODE_TOGETHER : MODE_CONTEST);
  attract_tick();
  elves_tick(&attract, TICK);
}

static void tick_intro(void) {
  GS.t++;
  elves_tick(&GS.g, TICK);
  /* GB_STAGE (the art script): a staged board in place of the round, e.g. GB_STAGE=house */
  { const char *st = ENV("GB_STAGE"); if (st && *st && GS.t == 2) { extern void stage_named(const char *kind); stage_named(st); return; } }
  bool go = GS.t > 150 || (GS.t > 40 && any_pressed(a_accept));
  if (go) begin_round();
}

/* the cues: the good spot for each person's piece (shown as a twinkle with the help on, and always in round one) */
static void cues(void) {
  g_help = GS.round == 0 || GS.set_help == 0 || env_int("GB_HELP", 0);
  for (int s = 0; s < SEATS; s++) g_cue_x[s] = 99, g_cue_turn[s] = 0, GS.g.s[s].help_x = 99;
  if (!g_help) return;
  for (int s = 0; s < GS.g.seats; s++) {
    sim_seat *st = &GS.g.s[s];
    if (!st->human || st->piece < 0 || GS.g.state != R_PLAY) continue;
    static float cx[SEATS];
    static int ct[SEATS];
    static uint32_t last_id[SEATS];
    const sim_piece *p = &GS.g.b[st->board].p[st->piece];
    if (p->id != last_id[s] || GS.g.ticks % 45 == 0) {
      float x;
      int t;
      if (sim_best_spot(&GS.g, s, &x, &t)) cx[s] = x, ct[s] = t;
      last_id[s] = p->id;
    }
    g_cue_x[s] = cx[s];
    st->help_x = cx[s], st->help_turn = ct[s];
    g_cue_turn[s] = (p->turn % 2) != (ct[s] % 2) ? 1.0f : 0.0f;
  }
}

static void judge_all(void) {
  for (int b = 0; b < GS.g.boards; b++) sim_judge(&GS.g, b);
  for (int s = 0; s < GS.g.seats; s++) {
    const sim_board *bd = &GS.g.b[GS.g.s[s].board];
    int n = bd->stars[0] + bd->stars[1] + bd->stars[2];
    GS.round_stars[s][GS.round] = n;
    if (GS.mode == MODE_CONTEST || s == 0) GS.stars[s] += n;
  }
  /* the newcomer's check: round one with the first person's board judged at four stars or more, and at most seven
   * pieces lost (a house built from the on-screen cues) */
  if (GS.round == 0) {
    const sim_board *bd = &GS.g.b[GS.g.s[0].board];
    d_newcomer_stars = bd->stars[0] + bd->stars[1] + bd->stars[2];
    d_newcomer_ok = d_newcomer_stars >= 4 && GS.g.s[0].lost <= 7;
    /* the idle check: every person who never touched the pad still had their pieces come down and land */
    d_idle_ok = 1;
    for (int s = 0; s < GS.players; s++) d_idle_ok = d_idle_ok && GS.g.s[s].placed >= 12;
  }
}

static void tick_play(void) {
  sim_game *g = &GS.g;
  GS.t++;
  if (stage_ice_at >= 0 && (int)g->ticks == stage_ice_at) sim_test_ice(g, 0), stage_ice_at = -1;
  sim_input in[SEATS];
  memset(in, 0, sizeof in);
  for (int s = 0; s < g->seats; s++)
    if (g->s[s].human) read_input(s, &in[s]);
  int prev = g->state;
  cues();
  sim_tick(g, in);
  if (prev == R_COUNT && g->state == R_PLAY) audio_ui(UI_GO);
  audio_events(g);
  for (int s = 0; s < g->seats; s++) {
    uint32_t e = g->s[s].events;
    bool person = g->s[s].human;
    if (person) {
      if (e & EV_LAND) cw_input_rumble(s, 0.15f, 0.25f, 70);
      if (e & EV_BIG_LAND) cw_input_rumble(s, 0.35f, 0.3f, 110);
      if (e & EV_LOST) cw_input_rumble(s, 0.5f, 0.4f, 200);
      if (e & EV_ICED) cw_input_rumble(s, 0.1f, 0.35f, 160);
      if (e & EV_MIXER) cw_input_rumble(s, 0.45f, 0.45f, 1900);
      if (e & EV_NO_ICING) cw_input_rumble(s, 0.2f, 0.0f, 80);
    }
    if (e & EV_LOST) hud_toast(s, "Oops!", 0xffffff), elves_gasp(s);
    else if (e & EV_ICED) hud_toast(s, "Iced!", 0xe8f6ff), elves_cheer(s, 0.6f);
    else if (e & EV_ICING_GOT) hud_toast(s, "Icing!", 0xe8f6ff), elves_cheer(s, 0.7f);
    else if (e & EV_ROOF) hud_toast(s, "Roof!", 0xffd27a), elves_cheer(s, 0.8f);
    else if (e & EV_CANDY) hud_toast(s, "Yum!", 0xff9ad0);
    if (e & EV_MIXER_WARN) hud_toast(s, "Hold on!", 0xffe070);
  }
  elves_tick(g, TICK);
  if (g->state == R_DONE) {
    judge_all();
    GS.ph = PH_JUDGE, GS.t = 0, GS.judge_board = 0, GS.judge_t = 0;
    audio_music(MUS_NONE);
  }
}

static void give_awards(void) {
  /* everyone gets one: the most stars, the tallest house, the most candy, the tidiest (fewest lost), the most iced,
   * and a "Great baker!" for the rest */
  memset(GS.award, -1, sizeof GS.award);
  int n = GS.g.seats;
  bool used[8] = { 0 };
  float v[6][SEATS];
  for (int s = 0; s < n; s++) {
    const sim_board *bd = &GS.g.b[GS.g.s[s].board];
    v[0][s] = (float)GS.stars[s], v[1][s] = bd->height, v[2][s] = (float)bd->candy, v[3][s] = -(float)GS.g.s[s].lost;
    v[4][s] = (float)bd->iced_times, v[5][s] = (float)GS.g.s[s].placed;
  }
  for (int a = 0; a < 6; a++) {
    int best = -1;
    for (int s = 0; s < n; s++)
      if (GS.award[s] < 0 && (best < 0 || v[a][s] > v[a][best])) best = s;
    if (best >= 0 && !used[a]) GS.award[best] = a, used[a] = true;
  }
  for (int s = 0; s < n; s++)
    if (GS.award[s] < 0) GS.award[s] = 6;
}

static void tick_judge(void) {
  GS.t++, GS.judge_t++;
  sim_input none[SEATS];
  memset(none, 0, sizeof none);
  sim_tick(&GS.g, none); /* the houses keep settling */
  elves_tick(&GS.g, TICK);
  const int PER = 170;
  if (GS.judge_t == 1) audio_play(SND_CARD, 0.8f, 1);
  if (GS.judge_t >= PER) {
    GS.judge_t = 0;
    if (++GS.judge_board >= GS.g.boards) {
      d_rounds_done++;
      if (GS.round + 1 < rounds_per_game && GS.round + 1 < ROUNDS) {
        GS.round++;
        go_intro();
      } else {
        GS.ph = PH_RESULTS, GS.t = 0;
        give_awards();
        int place[SEATS];
        for (int s = 0; s < SEATS; s++) {
          place[s] = 1;
          for (int o = 0; o < GS.g.seats; o++)
            if (o != s && (GS.stars[o] > GS.stars[s] || (GS.stars[o] == GS.stars[s] && o < s))) place[s]++; /* a tie: the lower seat stands higher */
          if (s >= GS.g.seats) place[s] = 0;
        }
        elves_podium(true, place);
        save_data *sv = cw_shell_game_save();
        sv->games++;
        for (int s = 0; s < GS.players; s++) if (GS.stars[s] > sv->best_stars) sv->best_stars = GS.stars[s];
        cw_shell_save_commit();
        audio_music(MUS_RESULTS);
        audio_play(SND_FANFARE, 0.8f, 1), audio_play(SND_CHEER, 0.7f, 1);
      }
    }
  }
}

static void tick_results(void) {
  GS.t++;
  elves_tick(&GS.g, TICK);
  bool next = GS.t > 120 && any_pressed(a_accept);
#ifdef GINGERBREAD_AUTOPILOT
  next = GS.t > 420;
#endif
  if (next) {
    audio_ui(UI_SELECT);
    d_games_done++;
    elves_podium(false, NULL);
    if (loops_left > 0 && --loops_left == 0) { GS.ph = PH_ATTRACT, attract_on = true; audio_music(MUS_TITLE); return; }
#ifdef GINGERBREAD_AUTOPILOT
    new_game(GS.mode);
#else
    GS.ph = PH_MODE, GS.t = 0, attract_on = true;
    audio_music(MUS_TITLE);
#endif
  }
}

static void publish(void) {
  /* the game in hand, or the last one played (a test reads a finished game behind the title); the title's own
   * round only before any game */
  const sim_game *g = GS.g.boards ? &GS.g : &attract;
  d_phase = GS.ph, d_state = g->state, d_round = GS.round, d_players = GS.players, d_mode = GS.mode, d_t = GS.t;
  d_judge = GS.judge_board, d_boards = g->boards, d_seats = g->seats, d_hash = g->hash, d_time_left = g->time_left, d_mixer = g->mixer_on;
  d_pick = GS.pick;
  d_best_height = 0;
  for (int b = 0; b < BOARDS; b++) d_board_lost[b] = b < g->boards ? g->b[b].lost : 0;
  /* the first seat's piece coming down: where it is across its board (99: none) */
  d_px = g->seats && g->s[0].piece >= 0 ? g->b[g->s[0].board].p[g->s[0].piece].x : 99;
  for (int s = 0; s < SEATS; s++) {
    bool on = s < g->seats;
    const sim_board *bd = on ? &g->b[g->s[s].board] : NULL;
    d_stars[s] = GS.stars[s], d_round_stars[s] = GS.round_stars[s][GS.round];
    d_placed[s] = on ? g->s[s].placed : 0, d_lost[s] = on ? g->s[s].lost : 0, d_left[s] = on ? g->s[s].left : 0;
    d_icing[s] = on ? g->s[s].icing : 0, d_human[s] = on && g->s[s].human;
    d_candy[s] = bd ? bd->candy : 0, d_height[s] = bd ? bd->height : 0;
    if (d_height[s] > d_best_height) d_best_height = d_height[s];
    d_award[s] = GS.award[s];
    if (GS.ph == PH_PLAY && on) d_events |= (int32_t)g->s[s].events;
  }
  if (GS.ph == PH_INTRO) d_events = 0;
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  if (!cw_shell_update()) return;
  d_ticks++;
  switch (GS.ph) {
    case PH_MODE: tick_mode(); break;
    case PH_INTRO: tick_intro(); break;
    case PH_PLAY: tick_play(); break;
    case PH_JUDGE: tick_judge(); break;
    case PH_RESULTS: tick_results(); break;
    case PH_ATTRACT: attract_tick(); elves_tick(&attract, TICK); break;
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
  float a = (float)alpha;
  double now = cw_time();
  float fdt = last_render > 0 ? fminf((float)(now - last_render), 0.1f) : 1.0f / 60;
  last_render = now;
  bool title = cw_shell_screen_now() != CW_SHELL_PLAY && cw_shell_screen_now() != CW_SHELL_PAUSE && cw_shell_screen_now() != CW_SHELL_SETTINGS;
  const sim_game *g = title || GS.ph == PH_ATTRACT || GS.ph == PH_MODE ? &attract : &GS.g;
  if (g->boards) {
    pieces_draw(g, a, fdt);
    world_tick(g, fdt);
  }
  if (title || GS.ph == PH_ATTRACT || GS.ph == PH_MODE) view_attract((float)title_t / 60.0f);
  else if (GS.ph == PH_JUDGE) view_judge(&GS.g, GS.judge_board, (float)GS.judge_t / 60.0f);
  else if (GS.ph == PH_RESULTS) view_results((float)GS.t / 60.0f);
  else view_tick(&GS.g, fdt, false);
  if (GS.ph == PH_JUDGE && !title) {
    const sim_board *bd = &GS.g.b[GS.judge_board];
    elves_judges(GS.judge_board, (float)GS.judge_t / 60.0f, bd->stars);
  } else elves_judges(-1, 0, NULL);
  if (g_cam_on) {
    cw_node c = view_camera();
    cw_node3d_set_position(c, (t3_vec3){ g_cam[0], g_cam[1], g_cam[2] });
    cw_node3d_look_at(c, (t3_vec3){ g_cam[3], g_cam[4], g_cam[5] }, (t3_vec3){ 0, 1, 0 });
    cw_node_set(c, "fov", cw_val_float(g_cam[6]));
  }
  cw_quality_auto_measure(cw_shell_hud_shown() && GS.ph == PH_PLAY && !warm_busy());
  if (!warm_busy()) builds_frame();
  hud_draw();
  cw_shell_draw();
}

static void draw_page(int index, cw_vec2 canvas, void *user) {
  (void)user;
  hud_draw_page(index, canvas);
}

/* a free camera for looking at the kitchen (dev and the art shots): "cam x y z lx ly lz [fov]", "cam off" */
static void cmd_cam(int argc, const char **argv, cw_reply *r) {
  if (argc >= 2 && !strcmp(argv[1], "off")) { g_cam_on = 0; cw_reply_printf(r, "{\"cam\":0}"); return; }
  if (argc < 7) { cw_reply_error(r, "cam x y z lx ly lz [fov] | cam off"); return; }
  for (int k = 0; k < 7 && k + 1 < argc; k++) g_cam[k] = (float)atof(argv[k + 1]);
  if (argc < 8) g_cam[6] = 40;
  g_cam_on = 1;
  cw_reply_printf(r, "{\"cam\":1}");
}
/* the wobble gate's stage (tests/gingerbread-wobble.mjs): one board, nobody steering, pieces put straight onto it.
 *   stage roof <x> <tilt>   two walls, a slab on them, a roof dropped on top <x> metres over and turned <tilt> radians
 *   stage tower <iced>      three walls end on end (round three's board); iced 1 ices it after a second; the mixer
 *                           starts a moment later */
extern int sim_test_place(sim_game *g, int b, int kind, float x, float y, float a);
extern int sim_test_ice(sim_game *g, int b);

void stage_run(int argc, const char **argv);
static void cmd_stage(int argc, const char **argv, cw_reply *r) {
  if (argc < 2) { cw_reply_error(r, "stage roof <x> <tilt> | stage tower <iced> | stage house"); return; }
  stage_run(argc, argv);
  cw_reply_printf(r, "{\"stage\":\"%s\"}", argv[1]);
}
void stage_run(int argc, const char **argv) {
  if (argc < 2) return;
  bool tower = !strcmp(argv[1], "tower");
  attract_on = false;
  GS.mode = MODE_CONTEST, GS.round = tower ? 2 : 0;
  sim_round_init(&GS.g, MODE_CONTEST, GS.round, 1, CPU_NORMAL, false, 1);
  GS.g.seats = 0, GS.g.state = R_PLAY, GS.g.time_left = 1e5f, GS.g.mixer_next = 1e9f;
  if (tower) {
    for (int k = 0; k < 3; k++) sim_test_place(&GS.g, 0, PK_WALL, 0.03f * (float)k, 0.62f + 1.245f * (float)k, 0);
    stage_ice_at = argc > 2 && atoi(argv[2]) ? (int)GS.g.ticks + 60 : -1;
    GS.g.mixer_next = 2.0f;
  } else if (!strcmp(argv[1], "house")) {
    /* the launcher art's house, mid-build: two storeys iced, gumdrops seated on the floors, a candy cane by the door,
     * and the roof coming down over it (hanging slowly in the air, its baker pointing up at it) */
    float y = 0;
    for (int st = 0; st < 2; st++) {
      sim_test_place(&GS.g, 0, PK_WALL, -0.9f, y + 0.62f, 0), sim_test_place(&GS.g, 0, PK_WALL, 0.9f, y + 0.62f, 0);
      sim_test_place(&GS.g, 0, PK_SLAB, 0, y + 1.24f + 0.135f, 0);
      y += 1.5f;
    }
    sim_test_place(&GS.g, 0, PK_GUMDROP, -0.3f, 1.5f + 0.1f, 0), sim_test_place(&GS.g, 0, PK_GUMDROP, 0.3f, 1.5f + 0.1f, 0);
    sim_test_place(&GS.g, 0, PK_GUMDROP, -0.3f, 3.0f + 0.1f, 0), sim_test_place(&GS.g, 0, PK_GUMDROP, 0.3f, 3.0f + 0.1f, 0);
    sim_test_place(&GS.g, 0, PK_CANE, -1.35f, 0.5f, 0);
    stage_ice_at = (int)GS.g.ticks + 30;
    GS.g.seats = 1, GS.g.stay = true, GS.g.s[0].human = false, GS.g.s[0].level = CPU_CLEVER;
    GS.g.s[0].left = 1, GS.g.s[0].next_kind = PK_ROOF, GS.g.s[0].wait = 0.5f, GS.g.fall_speed = 0.06f;
  } else {
    float x = argc > 2 ? (float)atof(argv[2]) : 0, a = argc > 3 ? (float)atof(argv[3]) : 0;
    sim_test_place(&GS.g, 0, PK_WALL, -0.9f, 0.62f, 0);
    sim_test_place(&GS.g, 0, PK_WALL, 0.9f, 0.62f, 0);
    sim_test_place(&GS.g, 0, PK_SLAB, 0, 1.24f + 0.13f + 0.005f, 0);
    sim_test_place(&GS.g, 0, PK_ROOF, x, 1.50f + 0.33f + 0.45f, a);
    stage_ice_at = -1;
  }
  world_boards(&GS.g);
  elves_place(&GS.g);
  pieces_clear();
  view_tick(&GS.g, 0, true);
  GS.ph = PH_PLAY, GS.t = 0;
}

static void cmd_status(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_reply_printf(r, "{\"phase\":%d,\"round\":%d,\"state\":%d,\"time_left\":%.2f}", GS.ph, GS.round, GS.g.state, GS.g.time_left);
}

static void init(void *user) {
  (void)user;
  cw_project_load_input();
  a_left = cw_action_find("move_left"), a_right = cw_action_find("move_right"), a_drop = cw_action_find("drop");
  a_turn_l = cw_action_find("turn_left"), a_turn_r = cw_action_find("turn_right"), a_ice = cw_action_find("ice");
  cw_quality_auto(true, 0);
  static const char *const titles[2] = { "How to play", "Credits" };
  cw_shell_desc d = {
    .title = "Gingerbread Builders",
    .subtitle = "stack a gingerbread house before the pieces run out",
    .max_players = MAX_PLAYERS,
    .shared_screen = true,
    .game_save_size = sizeof(save_data),
    .game_save_version = 1,
    .start = start,
    .quit = quit,
    .sound = shell_sound,
    .menu_update = menu_update,
    .draw_page = draw_page,
    .settings_items = SETTINGS,
    .settings_item_count = 2,
    .prompts_setting = true, /* the first round's buttons */
    .accent = { 1.0f, 0.78f, 0.35f, 1 },
  };
  d.title_items[0] = titles[0], d.title_items[1] = titles[1];
  for (int s = 0; s < MAX_PLAYERS; s++) d.seat_names[s] = BAKERS[s].name, d.seat_colors[s] = cw_hex((BAKERS[s].color << 8) | 0xff);
  cw_shell_init(&d);
  a_accept = cw_action_find("ui_accept"), a_back = cw_action_find("ui_back");
  a_ui_left = cw_action_find("ui_left"), a_ui_right = cw_action_find("ui_right");
  /* the kitchen, the pieces, the elves, the view, the effects, the HUD and the sounds are made under the loading
   * screen (init_step) */
  GS.ph = PH_ATTRACT;
  attract_on = true;
  builds_init();
  d_lift = env_int("GB_LIFT", 0);
  cw_debug_i32("gb.phase", &d_phase);
  cw_debug_i32("gb.state", &d_state);
  cw_debug_i32("gb.round", &d_round);
  cw_debug_i32("gb.players", &d_players);
  cw_debug_i32("gb.mode", &d_mode);
  cw_debug_i32("gb.t", &d_t);
  cw_debug_i32("gb.ticks", &d_ticks);
  cw_debug_i32("gb.games_done", &d_games_done);
  cw_debug_i32("gb.rounds_done", &d_rounds_done);
  cw_debug_i32("gb.judge_board", &d_judge);
  cw_debug_i32("gb.boards", &d_boards);
  cw_debug_i32("gb.seats", &d_seats);
  cw_debug_i32("gb.events", &d_events);
  cw_debug_i32("gb.mixer", &d_mixer);
  cw_debug_i32("gb.pick", &d_pick);
  cw_debug_i32("gb.newcomer_ok", &d_newcomer_ok);
  cw_debug_i32("gb.newcomer_stars", &d_newcomer_stars);
  cw_debug_i32("gb.idle_ok", &d_idle_ok);
  cw_debug_field("gb.board_lost", d_board_lost, CW_DBG_I32, BOARDS);
  cw_debug_u32("gb.hash", &d_hash);
  cw_debug_f32("gb.time_left", &d_time_left);
  cw_debug_f32("gb.best_height", &d_best_height);
  cw_debug_f32("gb.px", &d_px);
  cw_debug_field("gb.stars", d_stars, CW_DBG_I32, SEATS);
  cw_debug_field("gb.round_stars", d_round_stars, CW_DBG_I32, SEATS);
  cw_debug_field("gb.placed", d_placed, CW_DBG_I32, SEATS);
  cw_debug_field("gb.lost", d_lost, CW_DBG_I32, SEATS);
  cw_debug_field("gb.candy", d_candy, CW_DBG_I32, SEATS);
  cw_debug_field("gb.left", d_left, CW_DBG_I32, SEATS);
  cw_debug_field("gb.icing", d_icing, CW_DBG_I32, SEATS);
  cw_debug_field("gb.human", d_human, CW_DBG_I32, SEATS);
  cw_debug_field("gb.award", d_award, CW_DBG_I32, SEATS);
  cw_debug_f32_array("gb.height", d_height, SEATS);
  cw_debug_f32_array("cue.x", g_cue_x, SEATS);
  cw_debug_f32_array("cue.turn", g_cue_turn, SEATS);
  cw_debug_i32("props.placed", &g_props_placed);
  cw_debug_i32("props.floating", &g_props_floating);
  cw_debug_command("gb", "gb: the game's phase, round and clock", cmd_status);
  cw_debug_command("cam", "cam x y z lx ly lz [fov] | cam off: a free camera", cmd_cam);
  cw_debug_command("stage", "stage roof <x> <tilt> | stage tower <iced>: the wobble gate's board", cmd_stage);
}

/* The parts of the start too long for one frame, one a frame under the loading screen before the warm-up's own steps
 * (warm.c calls this until it is done): a frame that runs for long is a window that cannot be redrawn, and looks
 * locked up. The HUD's glyphs are baked about 20 ms a call (hud_glyphs_step). The first call is the frame init ran in. */
bool init_step(int *done, int *total) {
  enum { PARTS = 10 };
  static int part;
  switch (part) {
    case 0: break;
    case 1: if (!gt_prepare_step()) return *done = part, *total = PARTS, false; break; /* the painted surfaces (tex.c) */
    case 2: world_init(); break;
    case 3: pieces_init(); break;
    case 4: elves_init(); break;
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

/* the art script's stage, by name (GB_STAGE) */
void stage_named(const char *kind) {
  const char *argv[2] = { "stage", kind };
  stage_run(2, argv);
}

/* the best stars of a game so far (the mode card shows it) */
int game_best_stars(void) {
  save_data *sv = cw_shell_game_save();
  return sv ? sv->best_stars : 0;
}

/* the warm-up: the pieces drawn with one of everything (pieces_warm) before the shader phase draws them */
void game_warm_pieces(void) { pieces_draw(&attract, 1, TICK); }

/* the warm-up: the camera where the judges look at board i of the title's round, then where the podium is seen
 * (false after that) */
bool game_warm_view(int i) {
  if (i == attract.boards) { for (int k = 0; k < 200; k++) view_results(10); return true; }
  if (i > attract.boards) return false;
  for (int k = 0; k < 200; k++) view_judge(&attract, i, 1);
  return true;
}
