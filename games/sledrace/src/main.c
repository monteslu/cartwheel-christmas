/* sledrace: a sledding race down snowy Christmas hills for one to four players, computer kids in every other sled.
 *
 * The flow: title (a flight down the hill behind it) -> join (the shell: four seats) -> pick a hill or the Holiday Cup
 * -> the line-up at the start gate (each person picks a sled; an idle seat is ready after a few seconds) -> 3, 2, 1, go
 * -> the race -> the results at the foot of the hill (a podium, an award for everyone) -> the next hill or another go.
 *
 * Parts: sim.c / hill.c (the race and the hills: pure, headless-tested), world.c (the hill as drawn), racers.c (the
 * kids on their sleds), view.c (cameras, split screen), fx.c (snow spray, trails, bursts, falling snow), hud.c (the
 * screens drawn over play), audio.c (sounds and music made in code).
 *
 * Test switches (cw_test_env, read from frame 2): SLED_PLAYERS (people, default 1 in the _auto build), SLED_HILL (0-2:
 * straight to that hill), SLED_CUP (1: the cup), SLED_SEED, SLED_CPU (0-2 the computer kids' level), SLED_HELP (0:
 * steering help off), SLED_IDLE (1: the people never touch the pad, in the _auto build), SLED_BOT (newcomer: a bot
 * that steers only from the on-screen cues), SLED_STROBE (1: the flash check's control), SLED_LIFT (1: the grounding
 * check's control), SLED_LOOPS (races in a row before the auto build stops, default forever). */
#include "game.h"

game_state GS;
static cw_action a_left, a_right, a_tuck, a_spin, a_flip, a_grab, a_accept, a_back, a_ui_left, a_ui_right, a_ui_up, a_ui_down;
static int32_t d_phase, d_state, d_hill, d_races_done, d_ticks, d_players, d_places[RACERS], d_presents[RACERS], d_tricks[RACERS];
static int32_t d_wobbles[RACERS], d_human[RACERS], d_lineup_ready, d_results_t;
static float d_s[RACERS], d_v[RACERS], d_finish[RACERS], d_time, d_best_air[RACERS];
/* the jump as drawn, this race: the highest a racer's sled has been over the snow under it, and the most the rider and the
 * sled have turned in one trick (spin and flip, radians) (tests/sledrace-jump.mjs) */
static float d_air_h[RACERS], d_trick_rot[RACERS];
static int32_t d_air[RACERS], d_trick_now[RACERS], d_bumps[RACERS], d_pick; /* in the air now; the trick turning now (0 none) */
static uint32_t d_hash;
/* what has happened in this race so far, every racer: the EV_ bits seen (a test finds the frame of the first jump, the
 * first present, the first gate, the first snowman), and whether anyone is in the air now */
static int32_t d_events, d_air_any;
static int32_t d_newcomer_ok, d_newcomer_gap_ms, d_snowmen_hit;
static int title_t;
static sim_race attract_race;
static bool attract_built;
static bool auto_started;
int g_bot; /* the newcomer bot */
float g_cue_arrow[MAX_PLAYERS], g_cue_trick[MAX_PLAYERS];
static int loops_left = -1;

/* tuned: 1 once this build has put Auto graphics back at the rung it starts on (the top, or the host's preferred
 * preset's: a save from a build that made programs in play holds the rung those frames drove Auto down to, on any
 * machine) */
typedef struct { int32_t best_ms[HILLS], cups_won, races, tuned; } save_data;

const char *const AWARD_NAME[AW_COUNT] = { "Winner!", "Second!", "Third!", "Trick Star", "Big Air", "Present Hunter", "Smooth Rider", "Super Start", "Speedy Sledder", "Gate Ace", "Great Ride!" };

static const char *ENV(const char *n) { return cw_test_env(n); }
static int env_int(const char *n, int def) {
  const char *v = ENV(n);
  return v && *v ? atoi(v) : def;
}

/* ── the settings rows ─────────────────────────────────────────────── */
static const char *const HELP_CH[] = { "On", "Off" };
static const char *const CPU_CH[] = { "Gentle", "Normal", "Speedy" };
static cw_shell_setting SETTINGS[2] = {
  { .label = "Steering help", .key = "help", .value = &GS.set_help, .choices = HELP_CH, .count = 2 },
  { .label = "Computer kids", .key = "cpu", .value = &GS.set_cpu, .choices = CPU_CH, .count = 3 },
};

/* ── starting things ───────────────────────────────────────────────── */

/* A hill is built in HILL_PARTS parts, one a frame under a loading screen (a few tens of milliseconds each, where the
 * whole was a frame of a quarter of a second): its course and what stands on it, the WORLD_BUILD_PARTS of its
 * drawing (world.c), then its snow. In order, they are the one go build_hill makes. */
static void build_hill_part(int hill, int part) {
  CW_PROFILE_SCOPE("sled.build_hill");
  if (part == 0) {
    sim_build_hill(&GS.hill_data, hill);
    /* SLED_FLAT=1 (the jump gate's control): every kicker flattened, so nobody leaves the snow */
    const char *flat = ENV("SLED_FLAT");
    if (flat && atoi(flat))
      for (int r = 0; r < GS.hill_data.ramps; r++) GS.hill_data.ramp[r].h = 0;
    return;
  }
  if (part <= WORLD_BUILD_PARTS) {
    world_build_part(&GS.hill_data, part - 1);
    return;
  }
  fx_build(&GS.hill_data);
  attract_built = false;
}
static void build_hill(int hill) {
  for (int p = 0; p < HILL_PARTS; p++) build_hill_part(hill, p);
}

/* the warm-up's (warm.c): part of a hill, the hill the game shows once its last part is built */
void game_build_hill_part(int hill, int part) {
  build_hill_part(hill, part);
  if (part == HILL_PARTS - 1) GS.hill = hill;
}

/* the line-up: people on the front row in their seat's colours, computer kids behind */
static void lineup(void) {
  int used[RACERS] = { 0 };
  for (int i = 0; i < GS.players; i++) GS.racer_kid[i] = i, used[i] = 1;
  int k = 0;
  for (int i = GS.players; i < RACERS; i++) {
    while (used[k]) k++;
    GS.racer_kid[i] = k, used[k] = 1;
  }
  for (int i = 0; i < RACERS; i++)
    if (i >= GS.players || GS.ph != PH_LINEUP) GS.racer_sled[i] = KIDS[GS.racer_kid[i]].sled;
  GS.seed = (uint32_t)env_int("SLED_SEED", 1) * 7919u + (uint32_t)GS.hill * 31u + (uint32_t)GS.cup_round * 101u + (uint32_t)d_races_done * 13u;
  int lv = ENV("SLED_CPU") ? env_int("SLED_CPU", 1) : GS.set_cpu;
  sim_race_init(&GS.race, &GS.hill_data, GS.players, GS.racer_sled, GS.racer_kid, lv, GS.seed);
  bool help = ENV("SLED_HELP") ? env_int("SLED_HELP", 1) != 0 : GS.set_help == 0;
  for (int i = 0; i < RACERS; i++) GS.race.help[i] = help;
  memset(GS.ready, 0, sizeof GS.ready);
  GS.lineup_t = 0;
  racers_podium(false);
  racers_spawn(&GS.race);
  world_reset_presents();
  fx_build(&GS.hill_data); /* fresh snow: the last race's grooves go */
  view_setup(GS.players);
}

/* Another hill is built under a loading screen (cw_loading_begin), never in a frame of play, a part a frame (building
 * its meshes and sending them to the GPU took a frame of a quarter of a second in one go). Its programs were all made at the start (warm.c), so the
 * screen is up for a few frames. */
static int loading_hill = -1, loading_step;
static void enter_lineup(int hill);
static bool hill_step(void *user) {
  (void)user;
  cw_loading_set(loading_step, HILL_PARTS + 1, CW_LOAD_MESHES);
  if (loading_step++ == 0) return false; /* (the screen is shown before the frame that builds) */
  build_hill_part(loading_hill, loading_step - 2); /* a part a frame */
  if (loading_step - 1 < HILL_PARTS) return false;
  enter_lineup(loading_hill);
  loading_hill = -1;
  return true;
}
static void go_lineup(int hill) {
  if (hill != GS.hill || !GS.hill_data.n || env_int("SLED_LIFT", 0)) { /* (the grounding control lifts what the title already built) */
    loading_hill = hill, loading_step = 0;
    builds_loading();
    cw_loading_begin(hill_step, NULL);
    return;
  }
  enter_lineup(hill);
}
static void enter_lineup(int hill) {
  GS.hill = hill;
  GS.ph = PH_LINEUP;
  for (int i = 0; i < RACERS; i++) GS.racer_sled[i] = KIDS[i < GS.players ? i : 0].sled;
  for (int i = 0; i < GS.players; i++) GS.racer_sled[i] = KIDS[i].sled;
  lineup();
  audio_music(MUS_TITLE);
}

static void start(int players, void *user) {
  (void)user;
  GS.players = players < 1 ? 1 : players > MAX_PLAYERS ? MAX_PLAYERS : players;
  GS.cup = false;
  GS.cup_round = 0;
  memset(GS.cup_points, 0, sizeof GS.cup_points);
  int hill = ENV("SLED_HILL") ? env_int("SLED_HILL", 0) : -1;
  if (ENV("SLED_CUP") && env_int("SLED_CUP", 0)) GS.cup = true, hill = 0;
  if (hill >= 0 && hill < HILLS) go_lineup(hill);
  else {
    GS.ph = PH_PICK;
    GS.pick = 0;
    view_setup(1);
  }
}

static void quit(void *user) {
  (void)user;
  extern void audio_quiet(void);
  audio_quiet();
  racers_podium(false);
  GS.ph = PH_ATTRACT, attract_built = false;
  view_setup(1);
  audio_music(MUS_TITLE);
}

static void shell_sound(cw_shell_sound s, void *user) {
  (void)user;
  audio_ui(s == CW_SHELL_SND_MOVE ? UI_MOVE : s == CW_SHELL_SND_BACK ? UI_BACK : UI_SELECT);
}

/* the title's background: computer kids racing down Cocoa Bend, the camera flying with them */
static void attract_setup(void) {
  if (!GS.hill_data.n) build_hill(0), GS.hill = 0;
  if (!attract_built) {
    int sleds[RACERS], kids[RACERS];
    for (int i = 0; i < RACERS; i++) kids[i] = i, sleds[i] = KIDS[i].sled;
    sim_race_init(&attract_race, &GS.hill_data, 0, sleds, kids, CPU_NORMAL, 5 + (uint64_t)title_t);
    sim_race_go(&attract_race);
    racers_spawn(&attract_race);
    attract_built = true;
  }
}
/* the title's hill and its racers, built under the loading screen (warm.c) */
void game_attract_setup(void) {
  if (GS.hill != 0 || !GS.hill_data.n) build_hill(0), GS.hill = 0;
  attract_setup();
  racers_draw(&attract_race, -1, TICK);
  view_setup(1);
  view_attract(&GS.hill_data, 0);
  world_lod(1);
}
static void attract_tick(void) {
  attract_setup();
  sim_input in[RACERS];
  memset(in, 0, sizeof in);
  sim_race_tick(&attract_race, in);
  if (attract_race.state == RACE_DONE || attract_race.time > 150) attract_built = false;
  racers_draw(&attract_race, -1, TICK);
  title_t++;
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  if (screen == CW_SHELL_TITLE || screen == CW_SHELL_JOIN || screen == CW_SHELL_PAGE) {
    view_setup(1);
    attract_tick();
    world_lod(1);
  }
#ifdef SLEDRACE_AUTOPILOT
  static int title_ticks;
  if (screen == CW_SHELL_TITLE && !auto_started && ++title_ticks > 3) { /* the test switches arrive with frame 2 */
    auto_started = true;
    int n = env_int("SLED_PLAYERS", 1);
    cw_shell_start(n < 1 ? 1 : n > 4 ? 4 : n);
    loops_left = env_int("SLED_LOOPS", -1);
  }
#else
  (void)auto_started;
#endif
}

/* ── one tick of play ──────────────────────────────────────────────── */

static void read_input(int i, sim_input *in) {
  memset(in, 0, sizeof *in);
#ifdef SLEDRACE_AUTOPILOT
  if (env_int("SLED_IDLE", 0)) return;
  g_bot = env_int("SLED_BOT", 0);
  if (g_bot) {
    /* the newcomer: steers toward the arrow it sees, late and a little wrong, presses the trick the screen shows */
    extern void bot_input(int i, sim_input *in);
    bot_input(i, in);
    return;
  }
  sim_cpu_input(&GS.race, i, in, CPU_NORMAL);
  return;
#endif
  in->steer = cw_input_axis(i, a_left, a_right);
  in->tuck = cw_action_pressed(i, a_tuck);
  in->spin = cw_action_just_pressed(i, a_spin);
  in->flip = cw_action_just_pressed(i, a_flip);
  in->grab = cw_action_just_pressed(i, a_grab);
}

static bool any_pressed(cw_action a) {
  for (int i = 0; i < GS.players; i++)
    if (cw_action_just_pressed(i, a)) return true;
  return false;
}

static void give_awards(void) {
  sim_race *R = &GS.race;
  memset(GS.award, -1, sizeof GS.award);
  int best[AW_COUNT];
  for (int a = 0; a < AW_COUNT; a++) best[a] = -1;
  float bv[AW_COUNT] = { 0 };
  for (int i = 0; i < RACERS; i++) {
    const sim_racer *r = &R->r[i];
    float v[AW_COUNT] = { 0 };
    v[AW_TRICKS] = (float)r->trick_score, v[AW_AIR] = r->best_air, v[AW_PRESENTS] = (float)r->presents;
    v[AW_SMOOTH] = r->clean_t - 3.0f * (float)(r->snowmen_hit + r->wobbles), v[AW_START] = r->good_start ? 1.0f + r->start_boost_t : 0;
    v[AW_SPEED] = r->top_speed, v[AW_GATES] = (float)r->gates_hit;
    for (int a = AW_TRICKS; a <= AW_GATES; a++)
      if (v[a] > 0 && (best[a] < 0 || v[a] > bv[a] || (v[a] == bv[a] && R->r[best[a]].human < r->human))) best[a] = i, bv[a] = v[a];
  }
  for (int i = 0; i < RACERS; i++) {
    int pl = R->r[i].place, n = 0, own = 0;
    if (pl >= 1 && pl <= 3) GS.award[i][n++] = AW_FIRST + pl - 1;
    for (int a = AW_TRICKS; a <= AW_GATES && n < 2; a++)
      if (best[a] == i) GS.award[i][n++] = a, own++;
    if (!own) GS.award[i][n < 2 ? n : 1] = AW_TRIER; /* everyone gets one of their own */
  }
}

static void finish_race(void) {
  GS.ph = PH_RESULTS;
  GS.results_t = 0;
  sim_race *R = &GS.race;
  /* computer kids still on the hill finish where they would have */
  for (int i = 0; i < RACERS; i++) {
    sim_racer *r = &R->r[i];
    if (!r->finished) r->finish_time = R->time + (R->hill->len - r->s) / fmaxf(r->v, 8.0f);
  }
  for (int i = 0; i < RACERS; i++) {
    sim_racer *r = &R->r[i];
    if (r->finished) continue;
    int p = 1;
    for (int j = 0; j < RACERS; j++)
      if (j != i && (R->r[j].finished || R->r[j].finish_time < r->finish_time)) p++;
    r->place = p;
  }
  give_awards();
  /* the newcomer's check: the first person crossed the line in the race (not placed by estimate), not far behind
   * the slowest computer kid, and hit at most two snowmen (a sled steered from the on-screen cues) */
  {
    float slow = 0;
    for (int i = GS.players; i < RACERS; i++) slow = fmaxf(slow, R->r[i].finish_time);
    d_newcomer_gap_ms = (int32_t)((R->r[0].finish_time - slow) * 1000);
    d_snowmen_hit = R->r[0].snowmen_hit;
    d_newcomer_ok = R->r[0].finished && R->r[0].finish_time <= slow + 2.0f && R->r[0].snowmen_hit <= 2;
  }
  racers_podium(true);
  static const int POINTS[RACERS] = { 10, 8, 6, 5, 4, 3 };
  if (GS.cup)
    for (int i = 0; i < RACERS; i++) GS.cup_points[i] += POINTS[R->r[i].place - 1];
  save_data *sv = cw_shell_game_save();
  sv->races++;
  for (int i = 0; i < GS.players; i++) {
    int32_t ms = (int32_t)(R->r[i].finish_time * 1000);
    if (R->r[i].finished && (sv->best_ms[GS.hill] == 0 || ms < sv->best_ms[GS.hill])) sv->best_ms[GS.hill] = ms;
  }
  cw_shell_save_commit();
  d_races_done++;
  audio_music(MUS_RESULTS);
}

static void tick_pick(void) {
  if (any_pressed(a_ui_left)) GS.pick = (GS.pick + HILLS) % (HILLS + 1), audio_ui(UI_MOVE);
  if (any_pressed(a_ui_right)) GS.pick = (GS.pick + 1) % (HILLS + 1), audio_ui(UI_MOVE);
  if (any_pressed(a_accept)) {
    audio_ui(UI_SELECT);
    GS.cup = GS.pick == HILLS;
    GS.cup_round = 0;
    memset(GS.cup_points, 0, sizeof GS.cup_points);
    go_lineup(GS.cup ? 0 : GS.pick);
  }
  attract_tick();
}

static void tick_lineup(void) {
  GS.lineup_t++;
  for (int i = 0; i < GS.players; i++) {
    if (!GS.ready[i]) {
      int step = cw_action_just_pressed(i, a_ui_left) ? -1 : cw_action_just_pressed(i, a_ui_right) ? 1 : 0;
      if (step) {
        GS.racer_sled[i] = (GS.racer_sled[i] + step + SLEDS) % SLEDS;
        GS.race.r[i].sled = GS.racer_sled[i];
        audio_ui(UI_MOVE);
      }
      if (cw_action_just_pressed(i, a_accept) && GS.lineup_t > 20) GS.ready[i] = true, audio_ui(UI_SELECT);
    } else if (cw_action_just_pressed(i, a_back)) GS.ready[i] = false, audio_ui(UI_BACK);
  }
  bool all = true;
  for (int i = 0; i < GS.players; i++) all = all && GS.ready[i];
  /* an idle seat never holds the start: ready by itself after 10 s (sooner in a test build) */
  int idle_ready = 600;
#ifdef SLEDRACE_AUTOPILOT
  idle_ready = 90;
#endif
  if (GS.lineup_t > idle_ready && !env_int("SLED_NO_IDLE_READY", 0)) all = true;
  d_lineup_ready = 0;
  for (int i = 0; i < GS.players; i++) d_lineup_ready += GS.ready[i];
  view_lineup(&GS.race, GS.players);
  racers_draw(&GS.race, -1, TICK);
  if (all) {
    GS.ph = PH_RACE;
    sim_race_go(&GS.race);
    audio_music(MUS_RACE);
    view_setup(GS.players);
  }
}

static void tick_race(void) {
  sim_race *R = &GS.race;
  sim_input in[RACERS];
  memset(in, 0, sizeof in);
  for (int i = 0; i < GS.players; i++) read_input(i, &in[i]);
  int prev = R->state;
  sim_race_tick(R, in);
  if (prev == RACE_COUNT && R->state == RACE_GO) audio_ui(UI_GO);
  audio_events(R);
  /* the pad answers bumps and landings: never the camera */
  for (int i = 0; i < GS.players; i++) {
    uint32_t e = R->r[i].ev;
    if (e & EV_LAND) cw_input_rumble(i, 0.25f + 0.1f * fminf(R->r[i].best_air, 2), 0.2f, 110);
    if (e & (EV_SNOWMAN | EV_BUMP)) cw_input_rumble(i, 0.45f, 0.5f, 140);
    if (e & EV_BERM) cw_input_rumble(i, 0.2f, 0.1f, 90);
    if (e & EV_PRESENT) cw_input_rumble(i, 0.0f, 0.25f, 60);
    if (e & EV_WOBBLE) cw_input_rumble(i, 0.35f, 0.2f, 220);
    /* a word for the moment */
    const sim_racer *r = &R->r[i];
    static const char *const TRICK[] = { "", "Spin!", "Flip!", "Grab!" };
    if (e & EV_GOOD_START) hud_toast(i, "Super start!", 0x9cffaa);
    else if ((e & EV_LAND) && r->tricks_air >= 2 && !(e & EV_WOBBLE)) {
      char t[32];
      snprintf(t, sizeof t, "Combo x%d!", r->tricks_air);
      hud_toast(i, t, 0xffd040);
    } else if ((e & EV_TRICK_DONE) && r->last_trick > 0) hud_toast(i, TRICK[r->last_trick], 0xffe070);
    else if ((e & EV_LAND) && r->air_t > 1.3f && !(e & EV_WOBBLE)) hud_toast(i, "Big air!", 0x9ad8ff);
    else if (e & EV_WOBBLE) hud_toast(i, "Whoa!", 0xffffff);
    else if (e & EV_GATE) hud_toast(i, "Candy gate!", 0xff7a8a);
    else if (e & EV_SNOWMAN) hud_toast(i, "Poof!", 0xffffff);
    else if (e & EV_PRESENT) hud_toast(i, "Present!", 0xffe680);
  }
  for (int i = 0; i < RACERS; i++) {
    uint32_t e = R->r[i].ev;
    if (e & EV_FINISH) GS.finish_t[i] = 0, racers_cheer(i, 1);
    if (R->r[i].finished) GS.finish_t[i]++;
    if (e & EV_PRESENT) {
      for (int p = 0; p < R->hill->presents; p++)
        if (R->r[i].got[p] == 1) { world_present_taken(i, p); ((sim_racer *)&R->r[i])->got[p] = 2; }
    }
  }
  for (int k = 0; k < R->hill->snowmen; k++)
    if (R->snowman_down[k]) world_snowman_down(k);
  /* the cues each person's view shows: the arrow toward the good line (the next present or gate, round snowmen),
   * shown when the sled is off it; the trick prompt in the air (hud.c draws both; the newcomer bot reads only these) */
  for (int i = 0; i < GS.players; i++) {
    sim_input a;
    sim_cpu_input(R, i, &a, CPU_NORMAL);
    float off = R->r[i].ai_target - R->r[i].d;
    g_cue_arrow[i] = R->r[i].finished || R->state != RACE_GO ? 0 : fmaxf(-1, fminf(1, off / 4.0f));
    g_cue_trick[i] = R->r[i].air && R->r[i].air_peak > 0.5f && !R->r[i].trick ? 1.0f : 0.0f;
  }
  racers_draw(R, -1, TICK);
  view_tick(R, GS.players, TICK);
  fx_tick(R, TICK);
  world_tick(R, GS.players);
  static int done_t;
  if (R->state == RACE_DONE) done_t++;
  else done_t = 0;
  if (done_t > 240) finish_race(), done_t = 0;
}

static void tick_results(void) {
  extern void audio_quiet(void);
  if (GS.results_t == 0) audio_quiet();
  GS.results_t++;
  racers_draw(&GS.race, -1, TICK);
  fx_tick(&GS.race, TICK);
  bool next = GS.results_t > 90 && any_pressed(a_accept);
#ifdef SLEDRACE_AUTOPILOT
  next = GS.results_t > 420;
#endif
  if (next) {
    audio_ui(UI_SELECT);
    if (loops_left > 0 && --loops_left == 0) { GS.ph = PH_ATTRACT, attract_built = false; racers_podium(false); view_setup(1); return; }
    if (GS.cup && GS.cup_round < HILLS - 1) { GS.cup_round++; go_lineup(GS.cup_round); return; }
#ifdef SLEDRACE_AUTOPILOT
    go_lineup((GS.hill + (ENV("SLED_HILL") ? 0 : 1)) % HILLS);
#else
    GS.ph = PH_PICK;
    racers_podium(false);
    attract_built = false;
    view_setup(1);
#endif
  }
}

static void publish(void) {
  sim_race *R = &GS.race;
  d_phase = (int32_t)GS.ph, d_state = R->state, d_hill = GS.hill, d_players = GS.players, d_time = R->time;
  d_hash = R->hash, d_results_t = GS.results_t, d_pick = GS.pick;
  if (R->state == RACE_COUNT) d_events = 0;
  d_air_any = 0;
  for (int i = 0; i < RACERS; i++) {
    if (GS.ph == PH_RACE) d_events |= (int32_t)R->r[i].ev, d_air_any |= R->r[i].air;
    d_places[i] = R->r[i].place, d_presents[i] = R->r[i].presents, d_tricks[i] = R->r[i].tricks, d_wobbles[i] = R->r[i].wobbles;
    d_s[i] = R->r[i].s, d_v[i] = R->r[i].v, d_finish[i] = R->r[i].finished ? R->r[i].finish_time : -1, d_best_air[i] = R->r[i].best_air;
    d_human[i] = R->r[i].human;
    d_air[i] = R->r[i].air, d_trick_now[i] = R->r[i].trick, d_bumps[i] = R->r[i].snowmen_hit;
    if (R->state == RACE_COUNT || !R->hill) d_air_h[i] = d_trick_rot[i] = 0;
    else {
      const sim_racer *r = &R->r[i];
      float above = r->y - sim_surface(R->hill, r->s, r->d), rot = fabsf(r->spin) + fabsf(r->flip);
      if (r->air && above > d_air_h[i]) d_air_h[i] = above;
      if (r->trick && rot > d_trick_rot[i]) d_trick_rot[i] = rot;
    }
  }
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  if (!cw_shell_update()) return;
  GS.ticks++, d_ticks++;
  switch (GS.ph) {
    case PH_PICK: tick_pick(); break;
    case PH_LINEUP: tick_lineup(); break;
    case PH_RACE: tick_race(); break;
    case PH_RESULTS: tick_results(); break;
    case PH_ATTRACT: attract_tick(); break;
  }
  world_lod(GS.ph == PH_RACE || GS.ph == PH_LINEUP ? GS.players : 1);
  publish();
}

/* the first frame after the warm-up: the loading screen's last (warm.c draws what the shader phase could not) */
static void update(void *user, double dt) {
  (void)user, (void)dt;
  warm_finish();
}

static int g_cam_on;
static void apply_cam(void);
static double last_render;
static void render(void *user, double alpha) {
  (void)user;
  extern void view_draw(int views, float alpha);
  bool attract = cw_shell_screen_now() != CW_SHELL_PLAY && cw_shell_screen_now() != CW_SHELL_PAUSE && cw_shell_screen_now() != CW_SHELL_SETTINGS;
  const sim_race *R = attract || GS.ph == PH_PICK || GS.ph == PH_ATTRACT ? &attract_race : &GS.race;
  float a = (float)alpha;
  double now = cw_time();
  float fdt = last_render > 0 ? (float)fminf((float)(now - last_render), 0.1f) : 1.0f / 60;
  last_render = now;
  if (R->hill) racers_draw(R, a, fdt);
  if (attract || GS.ph == PH_PICK || GS.ph == PH_ATTRACT) {
    if (GS.hill_data.n) view_attract(&GS.hill_data, (float)title_t / 60.0f + a / 60.0f);
  } else if (GS.ph == PH_RACE) view_draw(GS.players, a);
  else if (GS.ph == PH_RESULTS) view_results(&GS.race, (float)GS.results_t / 60.0f);
  if (g_cam_on) apply_cam();
  cw_quality_auto_measure(cw_shell_hud_shown() && GS.ph == PH_RACE && !warm_busy());
  if (!warm_busy()) builds_frame();
  hud_draw();
  cw_shell_draw();
}

static void draw_page(int index, cw_vec2 canvas, void *user) {
  (void)user;
  hud_draw_page(index, canvas);
}

/* a free camera for looking at the hill (dev and the art shots): "cam x y z lx ly lz [fov]" in world metres, "cam off";
 * "camr i back up side ahead [fov]": racer i seen from a place relative to its sled; "camt s d up ls ld lup [fov]": from a
 * place on the course (s along it, d across, up over the snow) toward another (the art shots of the props) */
static float g_cam[8];
static void cmd_cam(int argc, const char **argv, cw_reply *r) {
  if (argc >= 2 && !strcmp(argv[1], "off")) { g_cam_on = 0; cw_reply_printf(r, "{\"cam\":0}"); return; }
  if (argc >= 6 && !strcmp(argv[0], "camr")) {
    memset(g_cam, 0, sizeof g_cam);
    for (int k = 0; k < 6 && k + 1 < argc; k++) g_cam[k] = (float)atof(argv[k + 1]);
    g_cam_on = 2;
    cw_reply_printf(r, "{\"cam\":2}");
    return;
  }
  if (argc >= 7 && !strcmp(argv[0], "camt")) {
    const sim_hill *h = GS.race.hill;
    if (!h) { cw_reply_error(r, "camt: no hill yet"); return; }
    float v[7] = { 0, 0, 0, 0, 0, 0, 55 };
    for (int k = 0; k < 7 && k + 1 < argc; k++) v[k] = (float)atof(argv[k + 1]);
    float x, z, lx, lz;
    sim_world(h, v[0], v[1], &x, &z), sim_world(h, v[3], v[4], &lx, &lz);
    g_cam[0] = x, g_cam[1] = sim_ground_height(h, x, z) + v[2], g_cam[2] = z;
    g_cam[3] = lx, g_cam[4] = sim_ground_height(h, lx, lz) + v[5], g_cam[5] = lz, g_cam[6] = v[6];
    g_cam_on = 1;
    cw_reply_printf(r, "{\"cam\":1}");
    return;
  }
  if (argc < 7) { cw_reply_error(r, "cam x y z lx ly lz [fov] | cam off"); return; }
  for (int k = 0; k < 7 && k + 1 < argc; k++) g_cam[k] = (float)atof(argv[k + 1]);
  if (argc < 8) g_cam[6] = 55;
  g_cam_on = 1;
  cw_reply_printf(r, "{\"cam\":1}");
}
static void apply_cam(void) {
  cw_node c = view_camera(0);
  if (g_cam_on == 1) {
    cw_node3d_set_position(c, (t3_vec3){ g_cam[0], g_cam[1], g_cam[2] });
    cw_node3d_look_at(c, (t3_vec3){ g_cam[3], g_cam[4], g_cam[5] }, (t3_vec3){ 0, 1, 0 });
    cw_node_set(c, "fov", cw_val_float(g_cam[6]));
  } else if (g_cam_on == 2) {
    int i = (int)g_cam[0];
    const sim_race *R = &GS.race;
    if (i < 0 || i >= RACERS || !R->hill) return;
    const sim_racer *rr = &R->r[i];
    float x, z, lx, lz;
    sim_world(R->hill, rr->s - g_cam[1], rr->d + g_cam[3], &x, &z);
    sim_world(R->hill, rr->s + g_cam[4], rr->d, &lx, &lz);
    cw_node3d_set_position(c, (t3_vec3){ x, rr->y + g_cam[2], z });
    cw_node3d_look_at(c, (t3_vec3){ lx, rr->y + 0.6f, lz }, (t3_vec3){ 0, 1, 0 });
    cw_node_set(c, "fov", cw_val_float(g_cam[5] > 1 ? g_cam[5] : 50));
  }
}

static void cmd_status(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_reply_printf(r, "{\"phase\":%d,\"hill\":%d,\"state\":%d,\"time\":%.2f}", GS.ph, GS.hill, GS.race.state, GS.race.time);
}

static void init(void *user) {
  (void)user;
  cw_project_load_input();
  a_left = cw_action_find("steer_left"), a_right = cw_action_find("steer_right"), a_tuck = cw_action_find("tuck");
  a_spin = cw_action_find("spin"), a_flip = cw_action_find("flip"), a_grab = cw_action_find("grab");
  cw_quality_auto(true, 0);
  /* where the engine starts Auto before a saved choice applies: High's rung, or the host's preferred preset's */
  cw_quality auto_start = cw_quality_get();
  static const char *const titles[2] = { "How to play", "Credits" };
  cw_shell_desc d = {
    .title = "Sled Dash",
    .subtitle = "a snowy race down Christmas hills",
    .max_players = MAX_PLAYERS,
    .game_save_size = sizeof(save_data),
    .game_save_version = 1,
    .start = start,
    .quit = quit,
    .sound = shell_sound,
    .menu_update = menu_update,
    .draw_page = draw_page,
    .settings_items = SETTINGS,
    .settings_item_count = 2,
    .prompts_setting = true, /* the steering and trick buttons */
    .accent = { 1.0f, 0.82f, 0.3f, 1 },
  };
  d.title_items[0] = titles[0], d.title_items[1] = titles[1];
  for (int s = 0; s < MAX_PLAYERS; s++) d.seat_names[s] = KIDS[s].name, d.seat_colors[s] = cw_hex((KIDS[s].color << 8) | 0xff);
  cw_shell_init(&d);
  {
    save_data *sv = cw_shell_game_save();
    if (sv && !sv->tuned && !cw_is_deterministic_run()) {
      if (cw_quality_is_auto()) cw_quality_set(auto_start, false);
      sv->tuned = 1;
      cw_shell_save_commit();
    }
  }
  a_accept = cw_action_find("ui_accept"), a_back = cw_action_find("ui_back");
  a_ui_left = cw_action_find("ui_left"), a_ui_right = cw_action_find("ui_right"), a_ui_up = cw_action_find("ui_up"), a_ui_down = cw_action_find("ui_down");
  /* the world, the racers, the views, the effects, the HUD and the sounds are made in the warm-up (warm.c) */
  GS.ph = PH_ATTRACT;
  builds_init();
  cw_debug_i32("sled.phase", &d_phase);
  cw_debug_i32("sled.state", &d_state);
  cw_debug_i32("sled.hill", &d_hill);
  cw_debug_i32("sled.players", &d_players);
  cw_debug_i32("sled.races_done", &d_races_done);
  cw_debug_i32("sled.ticks", &d_ticks);
  cw_debug_i32("sled.lineup_ready", &d_lineup_ready);
  cw_debug_i32("sled.results_t", &d_results_t);
  cw_debug_i32("sled.newcomer_ok", &d_newcomer_ok);
  cw_debug_i32("sled.newcomer_gap_ms", &d_newcomer_gap_ms);
  cw_debug_i32("sled.snowmen_hit", &d_snowmen_hit);
  cw_debug_f32("sled.time", &d_time);
  cw_debug_u32("sled.hash", &d_hash);
  cw_debug_field("sled.place", d_places, CW_DBG_I32, RACERS);
  cw_debug_field("sled.presents", d_presents, CW_DBG_I32, RACERS);
  cw_debug_field("sled.tricks", d_tricks, CW_DBG_I32, RACERS);
  cw_debug_field("sled.wobbles", d_wobbles, CW_DBG_I32, RACERS);
  cw_debug_field("sled.human", d_human, CW_DBG_I32, RACERS);
  cw_debug_f32_array("sled.s", d_s, RACERS);
  cw_debug_f32_array("sled.v", d_v, RACERS);
  cw_debug_f32_array("sled.finish", d_finish, RACERS);
  cw_debug_f32_array("sled.best_air", d_best_air, RACERS);
  cw_debug_f32_array("sled.air_h", d_air_h, RACERS);
  cw_debug_field("sled.air", d_air, CW_DBG_I32, RACERS);
  cw_debug_field("sled.bumps", d_bumps, CW_DBG_I32, RACERS);
  cw_debug_i32("sled.pick", &d_pick);
  cw_debug_i32("sled.events", &d_events);
  cw_debug_i32("sled.air_any", &d_air_any);
  cw_debug_field("sled.trick_now", d_trick_now, CW_DBG_I32, RACERS);
  cw_debug_f32_array("sled.trick_rot", d_trick_rot, RACERS);
  cw_debug_f32_array("cue.arrow", g_cue_arrow, MAX_PLAYERS);
  cw_debug_f32_array("cue.trick", g_cue_trick, MAX_PLAYERS);
  cw_debug_i32("props.placed", &g_props_placed);
  cw_debug_i32("props.floating", &g_props_floating);
  cw_debug_command("sled", "sled: the game's phase, hill and race clock", cmd_status);
  cw_debug_command("cam", "cam x y z lx ly lz [fov] | cam off: a free camera", cmd_cam);
  cw_debug_command("camt", "camt s d up ls ld lup [fov]: from a place on the course toward another", cmd_cam);
  cw_debug_command("camr", "camr i back up side ahead [fov]: racer i from a place behind, above and beside it", cmd_cam);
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
