/* sleigh: fly a reindeer sleigh over a snowy town at night and drop presents down chimneys, into stockings and onto
 * doorsteps. One to four players on one screen; computer helpers fill the seats nobody takes.
 *
 * The rules are src/sim.c (plain C, tested headless); the town and everything that moves is src/world.c; the songs
 * and sounds are synthesised in src/audio.c. This file is the app: the shell (title, join, settings, pause), the
 * town map, a street, the results, the HUD, the CPU seats pressing their pads, and the debug fields the gates read.
 *
 * Game flow inside the shell's play: the town map (pick a street) -> the street (about a minute) -> the street lights
 * up -> the results (stars; medals for everyone in a friendly street) -> back to the map, the next street picked.
 *
 * Builds: sleigh (the game) and sleigh_auto (straight into play with CPU seats, street after street: cart-smoke, the
 * gates and the art). Test switches (cw_test_env, read from frame 2): SLEIGH_SEATS ("c1,c2", "p,c0": a person on the
 * next pad or a CPU at a level), SLEIGH_STREET, SLEIGH_SEED, SLEIGH_FRIENDLY, SLEIGH_HELP (0..2), SLEIGH_LIFT (the
 * grounding control lifts a house), SLEIGH_STALL (the soak's control: the town never scrolls), SLEIGH_NOHUD, SLEIGH_AUTOSTREET (the map picks and flies on its own). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/profile.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"

#include "audio.h"
#include "flash_meter.h"
#include "sim.h"
#include "world.h"

#define TITLE "Starlight Sleigh"
/* a pop's life: up over POP_RISE ticks where the present landed, then each star flies to the score over POP_FLY ticks,
 * one after another */
#define POP_RISE 18
#define POP_FLY 26
#define POP_STAGGER 4
#define POP_END(stars) (POP_RISE + POP_FLY + POP_STAGGER * ((stars) < 5 ? (stars) - 1 : 4))

typedef struct save_data {
  int8_t stars[SL_STREETS]; /* the best stars on each street (0: never flown) */
  int32_t presents;         /* every present ever delivered */
  int32_t streets_flown;
} save_data;

enum { ST_MAP, ST_PLAY, ST_RESULTS };

static sl_world W;
static struct {
  int state, pick, players, state_ticks, ticks;
  int cpu[SL_MAXP], cpu_level[SL_MAXP];
  int friendly_setting, help_setting; /* the Settings rows: 0 Together / 1 Friendly; 0 Big, 1 Small, 2 Off */
  int stars_now, medals[SL_MAXP], new_best;
  uint32_t seed;
  int32_t streets_done, total_lit, total_houses, bumps, poofs, drops, chimneys, stockings_filled, doorsteps, stars_caught, trees_lit;
  int32_t human_drops, first_human_drop_tick;
  float map_scroll;
  int nohud, autostreet, art;
  int art_pose; /* art staging: the sleighs held in a climbing flock (cmd artpose) */
  bool title_world; /* W is the title's backdrop: the sleighs fly over the town on their own */
  /* stars over each delivery: they pop up where it landed, then fly to the score (where, how many, when, how big) */
  struct { float x, y, z; int stars, age, player, big; } pops[24];
  int npop;
  /* the score counters' pop (each player's, then the team's at SL_MAXP) and the scores they last showed */
  float score_pop[SL_MAXP + 1];
  int32_t shown_score[SL_MAXP + 1];
  /* the delivery gate's fields: the drawn size of a falling present (px of a 1080-line frame), the tick of the latest
   * landing, of the latest score change, the ticks between them, and the house's landing-to-lit time (world.c) */
  float fx_present_px;
  int32_t fx_land_tick, fx_land_kind, fx_score_tick, fx_land_to_score, fx_pending, fx_cel_delay, fx_cel_count, fx_landings;
  /* the cues a newcomer reads off the screen, per player (debug fields for the newcomer gate) */
  float cue_dx[SL_MAXP];      /* metres from the marker to the next chimney ahead that has no present (+: ahead) */
  int32_t cue_on[SL_MAXP];    /* the marker is gold (over a chimney or a stocking) */
  float cue_sy[SL_MAXP];      /* the sleigh's height */
  int32_t cue_prompt;         /* the drop prompt is on screen */
  int32_t grounding_floating;
  float grounding_worst;
  float lift;
} G;

/* ── the text audit (tests/sleigh-contrast.mjs) ─────────────────────────
 * With the test switch SLEIGH_CONTRAST_AUDIT=1 every text this file draws (cw_r2d_text, cw_prompt_text) is noted as it
 * is drawn: its box as a share of the canvas, its colour, its outline (colour and width as a share of the size), its
 * size in pixels of a 1080-line frame, its first characters and the line that drew it. The notes of a frame are the
 * debug field sl.contrast (JSON), rewritten at the end of every render, so a test that screenshots a frame and reads
 * the field without stepping gets that very frame's texts; the frame's pixels say what each sits on. Off it costs a
 * flag test per text. SLEIGH_CONTRAST_CONTROL=1 adds the gate's control: dark outlined words on a yellow pill. */
#define AUDIT_CAP 15000
static struct { bool on; char json[AUDIT_CAP]; char next[AUDIT_CAP]; int len, n; } AU;
static void au_note(int line, const char *s, float x0, float y0, float w, float h, float px, cw_color c, cw_color o, float ow) {
  if (!AU.on || AU.len > AUDIT_CAP - 400) return;
  cw_vec2 cv = cw_r2d_canvas_size();
  char t[33];
  int k = 0;
  for (const char *p = s; *p && k < 32; p++) t[k++] = (*p == '"' || *p == '\\' || (unsigned char)*p < 32) ? ' ' : *p;
  t[k] = 0;
  AU.len += snprintf(AU.next + AU.len, (size_t)(AUDIT_CAP - AU.len),
                     "%s{\"t\":\"%s\",\"at\":\"main.c:%d\",\"box\":[%.4f,%.4f,%.4f,%.4f],\"px\":%.1f,\"c\":[%.3f,%.3f,%.3f,%.3f],\"o\":[%.3f,%.3f,%.3f,%.3f],\"ow\":%.3f}",
                     AU.n++ ? "," : "", t, line, x0 / cv.x, y0 / cv.y, (x0 + w) / cv.x, (y0 + h) / cv.y, px * 1080.0f / cv.y,
                     c.r, c.g, c.b, c.a, o.r, o.g, o.b, o.a, ow);
}
static cw_text_metrics au_text(int line, cw_font f, const char *s, cw_vec2 p, const cw_text_style *st) {
  cw_text_metrics m = cw_r2d_text(f, s, p, st);
  if (AU.on) {
    cw_text_metrics mm = cw_font_measure(f, s, st);
    au_note(line, s, p.x, p.y, mm.width, mm.height, st->size, st->color, st->outline_color, st->size > 0 ? st->outline_width / st->size : 0);
  }
  return m;
}
static cw_vec2 au_prompt(int line, cw_font f, const char *text, int player, cw_vec2 pos, float size, cw_color color, cw_text_align align) {
  cw_vec2 d = cw_prompt_text(f, text, player, pos, size, color, align);
  if (AU.on) {
    /* the engine's prompt text: white unless a colour is given, a dark outline of 7% of its size (prompt.c) */
    cw_color c = color.a == 0 && color.r == 0 && color.g == 0 && color.b == 0 ? cw_rgba(1, 1, 1, 1) : color;
    float x0 = align == CW_ALIGN_CENTER ? pos.x - d.x * 0.5f : align == CW_ALIGN_RIGHT ? pos.x - d.x : pos.x;
    au_note(line, text, x0, pos.y, d.x, d.y, size, c, cw_rgba(0.03f, 0.03f, 0.06f, 0.85f * c.a), 0.07f);
  }
  return d;
}
static void au_begin(void) {
  const char *e = cw_test_env("SLEIGH_CONTRAST_AUDIT");
  AU.on = e && atoi(e);
  AU.len = AU.n = 0;
  AU.next[0] = 0;
}
static void au_end(void) {
  if (!AU.on) return;
  int n = snprintf(AU.json, AUDIT_CAP, "[%s]", AU.next);
  if (n >= 0 && n < AUDIT_CAP) memset(AU.json + n, 0, (size_t)(AUDIT_CAP - n)); /* the field is read whole: no old tail */
}
#define cw_r2d_text(...) au_text(__LINE__, __VA_ARGS__)
#define cw_prompt_text(...) au_prompt(__LINE__, __VA_ARGS__)

static cw_action a_left, a_right, a_up, a_down, a_drop, a_accept, a_uileft, a_uiright;
static cw_font font, logo_font; /* logo_font: room in its glyphs for the title's wide glow */
static flash_meter fl_glow, fl_tree, fl_pop;

static const char *const SEAT_NAMES[SL_MAXP] = { "Red", "Blue", "Green", "Purple" };
static const char *const PLAY_CHOICES[2] = { "Together", "Friendly" };
static const char *const HELP_CHOICES[3] = { "Big", "Small", "Off" };

static cw_color col_hex(uint32_t h, float a) { return cw_rgba(((h >> 16) & 255) / 255.0f, ((h >> 8) & 255) / 255.0f, (h & 255) / 255.0f, a); }
static save_data *save(void) { return (save_data *)cw_shell_game_save(); }
static bool world_ready;
static void ensure_world(void);
static void title_world(void);
static void title_flight(void);

/* ── a street ───────────────────────────────────────────────────────── */

static void start_street(int street) {
  G.title_world = false;
  world_set_markers(G.art < 2);
  G.seed = G.seed * 1103515245u + 12345u;
  const char *seed = cw_test_env("SLEIGH_SEED");
  uint32_t s = seed ? (uint32_t)atoi(seed) + (uint32_t)street : G.seed;
  const char *fr = cw_test_env("SLEIGH_FRIENDLY"), *hp = cw_test_env("SLEIGH_HELP");
  int friendly = fr ? atoi(fr) : G.friendly_setting;
  int help = hp ? atoi(hp) : 2 - G.help_setting;
  sl_start(&W, street, G.players, s, friendly, help);
  const char *stall = cw_test_env("SLEIGH_STALL"); /* the soak's control: the town stops scrolling, so no street ends */
  if (stall && atoi(stall)) W.speed = 0;
  for (int p = 0; p < G.players; p++) W.sleighs[p].cpu = G.cpu[p], W.sleighs[p].cpu_level = G.cpu_level[p];
  world_set_lift(G.lift);
  world_build(&W);
  G.grounding_floating = world_grounding(&G.grounding_worst);
  G.state = ST_PLAY, G.state_ticks = 0, G.npop = 0;
  memset(G.shown_score, 0, sizeof G.shown_score), memset(G.score_pop, 0, sizeof G.score_pop);
  G.fx_pending = 0, G.fx_present_px = 0;
  G.human_drops = 0, G.first_human_drop_tick = -1;
  audio_music(1);
}

static void show_map(int pick) {
  G.title_world = false;
  G.state = ST_MAP, G.state_ticks = 0;
  G.pick = pick < 0 ? 0 : pick >= SL_STREETS ? SL_STREETS - 1 : pick;
  /* the map shows the picked street, quietly, with no one flying yet */
  sl_start(&W, G.pick, 0, 77u + (uint32_t)G.pick, 0, 2);
  world_build(&W);
  G.map_scroll = 20;
  audio_music(0);
}

static void finish_street(void) {
  G.state = ST_RESULTS, G.state_ticks = 0;
  G.stars_now = sl_stars(&W);
  sl_medals(&W, G.medals);
  save_data *sv = save();
  G.new_best = G.stars_now > sv->stars[W.street];
  if (G.new_best) sv->stars[W.street] = (int8_t)G.stars_now;
  int delivered = 0;
  for (int p = 0; p < W.players; p++) delivered += W.sleighs[p].chimneys + W.sleighs[p].stockings + W.sleighs[p].doorsteps;
  sv->presents += delivered;
  sv->streets_flown++;
  cw_shell_save_commit();
  G.streets_done++;
  G.total_lit += W.lit, G.total_houses += W.nhouses;
  audio_music(0);
}

/* ── the shell ──────────────────────────────────────────────────────── */

static void start(int players, void *user) {
  (void)user;
  G.players = players > SL_MAXP ? SL_MAXP : players;
  for (int p = 0; p < SL_MAXP; p++) {
    cw_shell_cpu_level lv;
    G.cpu[p] = p < G.players && cw_shell_seat_cpu(p, &lv);
    G.cpu_level[p] = G.cpu[p] ? (int)lv : 0;
  }
  const char *st = cw_test_env("SLEIGH_STREET");
  int first = st ? atoi(st) : 0;
  /* a new player starts on the first street not yet flown; the map lets anyone pick any */
  if (!st) for (first = 0; first < SL_STREETS - 1 && save()->stars[first] > 0; first++) {}
  bool everyone_cpu = true;
  for (int p = 0; p < G.players; p++) everyone_cpu &= G.cpu[p] != 0;
  if (everyone_cpu || G.autostreet) start_street(first);
  else show_map(first);
}

static void players_changed(int players, void *user) {
  /* someone joined from the pause menu: a new sleigh flies in on the next street; this one keeps its seats */
  (void)user;
  int before = G.players;
  G.players = players > SL_MAXP ? SL_MAXP : players;
  for (int p = before; p < G.players; p++) {
    cw_shell_cpu_level lv;
    G.cpu[p] = cw_shell_seat_cpu(p, &lv);
    G.cpu_level[p] = G.cpu[p] ? (int)lv : 0;
    if (G.state == ST_PLAY && p < SL_MAXP) {
      W.players = G.players;
      sl_sleigh *s = &W.sleighs[p];
      memset(s, 0, sizeof *s);
      s->active = 1, s->sx = SL_X_MIN + 2, s->sy = SL_Y_MAX - 1, s->target = -1, s->cpu = G.cpu[p], s->cpu_level = G.cpu_level[p];
    }
  }
  if (G.state == ST_PLAY && G.players != before) world_build(&W); /* the new sleigh's model */
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) show_map(W.street);
  else start_street(W.street);
}

static void shell_sound(cw_shell_sound s, void *user) {
  (void)user;
  audio_menu(s == CW_SHELL_SND_MOVE ? 0 : s == CW_SHELL_SND_BACK ? 2 : 1);
}
static void shell_screen(cw_shell_screen from, cw_shell_screen to, void *user) {
  (void)from, (void)user;
  if (to == CW_SHELL_TITLE) audio_music(0);
  if (to != CW_SHELL_PLAY) audio_bells(0);
}

/* the 3D town shows behind every menu */
/* behind the shell's own menus: the town at night stays the backdrop, and on the busy screens (joining, settings,
 * pause) a night-blue veil darkens the snow and the sleighs flying past, so the seat names and rows read against it */
static void draw_background(cw_shell_screen screen, cw_vec2 canvas, void *user) {
  (void)user;
  if (screen != CW_SHELL_JOIN && screen != CW_SHELL_SETTINGS && screen != CW_SHELL_PAUSE) return;
  cw_r2d_rect((cw_rect){ 0, 0, canvas.x, canvas.y }, cw_rgba(0.03f, 0.04f, 0.14f, 0.55f));
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  ensure_world();
  /* the town drifts by behind the title */
  G.map_scroll += 0.04f;
  if (W.end_x > 0 && G.map_scroll > W.end_x - 22) {
    if (G.title_world) title_world(); /* round again, every house dark */
    G.map_scroll = 12;
  }
  if (world_ready) { title_flight(); world_view(&W, G.map_scroll); }
  static bool started;
  if (started || screen != CW_SHELL_TITLE) return;
  const char *seats = cw_test_env("SLEIGH_SEATS");
#ifdef SLEIGH_AUTO
  /* the defaults only after a test's switches had their chance to arrive (a host sends them as a request after the
   * load, read from frame 2 on) */
  static int title_ticks;
  if (!seats && ++title_ticks > 30) seats = "c1,c2";
#endif
  if (!seats) return;
  int cpu[SL_MAXP], n = 0;
  for (const char *p = seats; *p && n < SL_MAXP; p++) {
    if (*p == 'p') cpu[n++] = CW_SHELL_SEAT_PAD;
    else if (*p == 'c') cpu[n++] = p[1] >= '0' && p[1] <= '2' ? p[1] - '0' : 1;
  }
  if (!n) return;
  started = true;
  const char *as = cw_test_env("SLEIGH_AUTOSTREET");
  G.autostreet = as && atoi(as);
  const char *lift = cw_test_env("SLEIGH_LIFT");
  G.lift = lift ? (float)atof(lift) : 0;
  cw_shell_start_seats(n, cpu);
}

/* the title's backdrop: Maple Lane with four sleighs flying over it on their own (title_flight) */
static void title_world(void) {
  sl_start(&W, 0, SL_MAXP, 77, 0, 2);
  world_set_markers(false);
  world_build(&W);
  G.title_world = true;
  G.map_scroll = 12;
}

/* the town: made at the end of the warm-up (warmup), so the shader phase draws it; the first tick finds it made */
static bool world_loaded; /* world_init has run (the warm-up runs it a frame before the rest) */
static void load_world(void) {
  if (world_loaded) return;
  world_loaded = true;
  CW_PROFILE_SCOPE("sleigh.world_init");
  world_init();
}
static void ensure_world(void) {
  if (world_ready || !cw_scene_app_tree() || !cw_node3d_object(world_node("Level"))) return;
  world_ready = true;
  load_world();
  CW_PROFILE_SCOPE("sleigh.title_world");
  title_world();

  world_view(&W, G.map_scroll);
}

/* ── one tick ───────────────────────────────────────────────────────── */

static void read_seat(int p, sl_input *in) {
  if (G.cpu[p] && G.state == ST_PLAY) {
    sl_input c = sl_cpu(&W, p);
    cw_action_value v[5] = { { a_left, c.mx < 0 ? -c.mx : 0 }, { a_right, c.mx > 0 ? c.mx : 0 },
                             { a_up, c.my > 0 ? c.my : 0 }, { a_down, c.my < 0 ? -c.my : 0 }, { a_drop, c.drop ? 1.0f : 0.0f } };
    cw_input_set_actions(p, v, 5);
  }
  in->mx = cw_input_axis(p, a_left, a_right);
  in->my = cw_input_axis(p, a_down, a_up);
  in->drop = cw_action_pressed(p, a_drop);
}

static void update_cues(void) {
  for (int p = 0; p < W.players && p < SL_MAXP; p++) {
    const sl_sleigh *s = &W.sleighs[p];
    float best = 1e9f;
    for (int i = 0; i < W.nhouses; i++) {
      const sl_house *h = &W.houses[i];
      if (h->chimney_hits) continue;
      float cx = h->x + SL_DIMS[h->kind].chim_dx, d = cx - s->mark_x;
      /* the next chimney the marker can still reach: ahead of it, or a little behind */
      if (cx < W.scroll + SL_X_MIN + 2) continue;
      if (fabsf(d) < fabsf(best) && d > -2.5f) best = d;
    }
    G.cue_dx[p] = best > 1e8f ? 0 : best;
    G.cue_on[p] = s->mark_kind == PS_CHIMNEY || s->mark_kind == PS_STOCKING;
    G.cue_sy[p] = s->sy;
  }
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  if (!cw_shell_update()) return;
  G.ticks++, G.state_ticks++;
  bool any_accept = false;
  int any_lr = 0;
  for (int p = 0; p < G.players; p++) {
    if (G.cpu[p]) continue;
    if (cw_action_just_pressed(p, a_drop) || cw_action_just_pressed(p, a_accept)) any_accept = true;
    if (cw_action_just_pressed(p, a_uileft) || cw_action_just_pressed(p, a_left)) any_lr = -1;
    if (cw_action_just_pressed(p, a_uiright) || cw_action_just_pressed(p, a_right)) any_lr = 1;
  }
  if (G.state == ST_MAP) {
    G.map_scroll += 0.05f;
    if (G.map_scroll > W.end_x - 10) G.map_scroll = 10;
    world_view(&W, G.map_scroll);
    world_tick(&W);
    if (any_lr && G.state_ticks > 6) {
      int np = G.pick + any_lr;
      if (np >= 0 && np < SL_STREETS) { show_map(np); audio_menu(0); }
    }
    if ((any_accept && G.state_ticks > 15) || (G.autostreet && G.state_ticks > 90)) { audio_menu(1); start_street(G.pick); }
    return;
  }
  if (G.state == ST_RESULTS) {
    world_tick(&W);
    world_view(&W, W.scroll);
    bool all_cpu = true;
    for (int p = 0; p < G.players; p++) all_cpu &= G.cpu[p] != 0;
    int next = (W.street + 1) % SL_STREETS;
    if ((any_accept && G.state_ticks > 60) || ((all_cpu || G.autostreet) && G.state_ticks > 300)) {
      audio_menu(1);
      if (all_cpu || G.autostreet) start_street(next);
      else show_map(next);
    }
    return;
  }
  /* a street */
  sl_input in[SL_MAXP] = { 0 };
  for (int p = 0; p < W.players; p++) read_seat(p, &in[p]);
  sl_tick(&W, in);
  if (G.art_pose) /* the launcher art's flock: every sleigh calm, one above and ahead of the next */
    for (int p = 0; p < W.players; p++) {
      sl_sleigh *s = &W.sleighs[p];
      /* one sleigh's length apart (SL_DRAW_*, SL_APART_X): no reindeer reaches the sleigh ahead */
      s->sx = -15.0f + (SL_DRAW_X1 - SL_DRAW_X0 + SL_APART_X + 0.4f) * (float)p, s->sy = SL_Y_MIN + 0.25f + 1.05f * (float)p;
      if (G.art_pose == 2 && p > 0) s->sx = 40.0f; /* artpose 2: the red sleigh alone (the icon) */
      s->vx = 0, s->vy = 0.6f, s->wobble = 0, s->frost = 0;
    }
  if (G.art_pose) /* and no geese crossing the picture */
    for (int i = 0; i < W.ngeese; i++) W.geese[i].active = 0, W.geese[i].x = -1e4f;
  for (int i = 0; i < W.nevents; i++) {
    const sl_event *e = &W.events[i];
    audio_event(e);
    /* the stars pop where the present comes to rest (a roof's present: on the doorstep, when it gets there) */
    int stars = e->kind == EV_CHIMNEY ? 3 : e->kind == EV_STOCKING ? 2 : e->kind == EV_DOOR ? 1 : e->kind == EV_STAR ? 2 : e->kind == EV_TREE_STAR ? 5 : 0;
    float py = e->kind == EV_DOOR ? 1.6f : 1.2f;
    if (stars && G.npop < 24) G.pops[G.npop++] = (typeof(G.pops[0])){ e->x, e->y + py, e->z, stars, 0, e->player, e->kind == EV_CHIMNEY || e->kind == EV_TREE_STAR };
    if (e->kind == EV_CHIMNEY || e->kind == EV_ROOF || e->kind == EV_STOCKING || (e->kind == EV_DOOR && !e->arrived))
      G.fx_land_tick = W.ticks, G.fx_land_kind = e->kind, G.fx_pending = 1, G.fx_landings++;
    int p = e->player;
    switch (e->kind) {
    case EV_CHIMNEY: G.chimneys++; if (p >= 0) cw_input_rumble(p, 0.15f, 0.5f, 120); break;
    case EV_STOCKING: G.stockings_filled++; if (p >= 0) cw_input_rumble(p, 0.1f, 0.4f, 100); break;
    case EV_DOOR: G.doorsteps++; break;
    case EV_POOF: G.poofs++; break;
    case EV_DROP: G.drops++; if (p >= 0 && !G.cpu[p]) { G.human_drops++; if (G.first_human_drop_tick < 0) G.first_human_drop_tick = W.ticks; } break;
    case EV_BUMP_TREE: case EV_BUMP_GOOSE: G.bumps++; if (p >= 0) cw_input_rumble(p, 0.6f, 0.3f, 220); break;
    case EV_CLOUD: if (p >= 0) cw_input_rumble(p, 0.3f, 0.1f, 300); break;
    case EV_STAR: G.stars_caught++; if (p >= 0) cw_input_rumble(p, 0.1f, 0.6f, 150); break;
    case EV_TREE_STAR: G.trees_lit++; if (p >= 0) cw_input_rumble(p, 0.2f, 0.7f, 300); break;
    default: break;
    }
  }
  for (int i = 0; i < G.npop; i++)
    if (++G.pops[i].age > POP_END(G.pops[i].stars)) G.pops[i--] = G.pops[--G.npop];
  /* the counters: a pop the moment a score changes */
  for (int p = 0; p <= SL_MAXP; p++) {
    int32_t now = p == SL_MAXP ? W.team_score : p < W.players ? W.sleighs[p].score : 0;
    if (now != G.shown_score[p]) {
      if (now > G.shown_score[p]) G.score_pop[p] = 1;
      G.shown_score[p] = now;
      if (p == SL_MAXP) {
        G.fx_score_tick = W.ticks;
        if (G.fx_pending) G.fx_land_to_score = G.fx_score_tick - G.fx_land_tick, G.fx_pending = 0;
      }
    }
    G.score_pop[p] *= 0.9f;
  }
  G.fx_cel_delay = world_celebrate_delay(), G.fx_cel_count = world_celebrate_count();
  world_tick(&W);
  world_view(&W, W.scroll);
  update_cues();
  float flying = 0;
  for (int p = 0; p < W.players; p++) flying += 0.25f;
  audio_bells(W.done ? 0 : fminf(1, flying + 0.25f));
  if (W.done && W.ticks - W.done_tick > 240) finish_street();
}

/* how much of a pop is showing (the flash meter's view): it grows in, and shrinks as it reaches the counter */
static float pop_alpha(int age, int stars) {
  if (age < 6) return age / 6.0f;
  int end = POP_END(stars);
  return age > end - 6 ? (float)(end - age) / 6.0f : 1;
}

/* ── flash meters, fed each frame from what is drawn ────────────────── */

static void meters(void) {
  flash_meter_feed(&fl_glow, world_glow_level());
  flash_meter_feed(&fl_tree, world_tree_level());
  float pop = 0;
  for (int i = 0; i < G.npop; i++) pop = fmaxf(pop, pop_alpha(G.pops[i].age, G.pops[i].stars));
  flash_meter_feed(&fl_pop, pop);
}

/* ── drawing ────────────────────────────────────────────────────────── */

static void text_c(const char *s, float x, float y, float size, cw_color c) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.1f, .outline_color = cw_rgba(0.05f, 0.04f, 0.15f, 0.85f * c.a) }; /* the outline fades with the text */
  cw_text_metrics m = cw_font_measure(font, s, &st);
  cw_r2d_text(font, s, cw_v2(x - m.width * 0.5f, y), &st);
}
static void text_l(const char *s, float x, float y, float size, cw_color c) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.1f, .outline_color = cw_rgba(0.05f, 0.04f, 0.15f, 0.85f * c.a) }; /* the outline fades with the text */
  cw_r2d_text(font, s, cw_v2(x, y), &st);
}

static void star_shape(cw_vec2 c, float r, cw_color fill) {
  cw_vec2 pts[10];
  for (int i = 0; i < 10; i++) {
    float a = -1.5708f + i * 0.6283f, rr = i % 2 ? r * 0.45f : r;
    pts[i] = cw_v2(c.x + rr * cosf(a), c.y + rr * sinf(a));
  }
  cw_r2d_fan(c, pts, 10, true, fill);
}
static void heart_shape(cw_vec2 c, float r, cw_color fill) {
  cw_vec2 pts[40];
  for (int i = 0; i < 40; i++) {
    float t = i / 40.0f * 6.2832f;
    float x = 16 * powf(sinf(t), 3), y = 13 * cosf(t) - 5 * cosf(2 * t) - 2 * cosf(3 * t) - cosf(4 * t);
    pts[i] = cw_v2(c.x + x * r / 17, c.y - y * r / 17);
  }
  cw_r2d_fan(c, pts, 40, true, fill);
}
static void tree_shape(cw_vec2 c, float r, cw_color fill) {
  cw_vec2 a[3] = { cw_v2(c.x, c.y - r), cw_v2(c.x + r * 0.6f, c.y - r * 0.05f), cw_v2(c.x - r * 0.6f, c.y - r * 0.05f) };
  cw_vec2 b[3] = { cw_v2(c.x, c.y - r * 0.5f), cw_v2(c.x + r * 0.85f, c.y + r * 0.55f), cw_v2(c.x - r * 0.85f, c.y + r * 0.55f) };
  cw_r2d_polygon(a, 3, fill), cw_r2d_polygon(b, 3, fill);
  cw_r2d_rect((cw_rect){ c.x - r * 0.15f, c.y + r * 0.55f, r * 0.3f, r * 0.4f }, fill);
}
static void bell_shape(cw_vec2 c, float r, cw_color fill) {
  cw_r2d_circle(cw_v2(c.x, c.y - r * 0.2f), r * 0.55f, 24, fill);
  cw_vec2 p[4] = { cw_v2(c.x - r * 0.55f, c.y - r * 0.2f), cw_v2(c.x + r * 0.55f, c.y - r * 0.2f), cw_v2(c.x + r * 0.85f, c.y + r * 0.55f), cw_v2(c.x - r * 0.85f, c.y + r * 0.55f) };
  cw_r2d_polygon(p, 4, fill);
  cw_r2d_circle(cw_v2(c.x, c.y + r * 0.72f), r * 0.2f, 12, fill);
}
static void player_shape(int p, cw_vec2 c, float r, float alpha) {
  cw_color dark = cw_rgba(0.05f, 0.04f, 0.15f, 0.8f * alpha), fill = col_hex(PLAYER_COLOR[p], alpha);
  void (*fn)(cw_vec2, float, cw_color) = p == 0 ? star_shape : p == 1 ? heart_shape : p == 2 ? tree_shape : bell_shape;
  fn(c, r * 1.18f, dark);
  fn(c, r, fill);
}
static void house_icon(cw_vec2 c, float s, bool lit, cw_color wall) {
  cw_color roof = lit ? cw_rgba(0.95f, 0.97f, 1, 1) : cw_rgba(0.55f, 0.6f, 0.78f, 0.9f);
  cw_r2d_rect((cw_rect){ c.x - s * 0.42f, c.y - s * 0.1f, s * 0.84f, s * 0.6f }, lit ? wall : cw_rgba(0.2f, 0.24f, 0.4f, 0.85f));
  cw_vec2 t[3] = { cw_v2(c.x - s * 0.55f, c.y - s * 0.08f), cw_v2(c.x + s * 0.55f, c.y - s * 0.08f), cw_v2(c.x, c.y - s * 0.55f) };
  cw_r2d_polygon(t, 3, roof);
  cw_r2d_rect((cw_rect){ c.x + s * 0.18f, c.y - s * 0.5f, s * 0.14f, s * 0.26f }, lit ? cw_rgba(0.75f, 0.3f, 0.25f, 1) : cw_rgba(0.3f, 0.3f, 0.45f, 0.9f));
  cw_r2d_rect((cw_rect){ c.x - s * 0.12f, c.y + s * 0.05f, s * 0.24f, s * 0.22f }, lit ? cw_rgba(1, 0.85f, 0.45f, 1) : cw_rgba(0.12f, 0.14f, 0.28f, 1));
}
static void present_icon(cw_vec2 c, float s, cw_color wrap) {
  cw_r2d_round_rect((cw_rect){ c.x - s * 0.5f, c.y - s * 0.4f, s, s * 0.85f }, s * 0.08f, 4, wrap);
  cw_r2d_rect((cw_rect){ c.x - s * 0.08f, c.y - s * 0.4f, s * 0.16f, s * 0.85f }, cw_rgba(1, 0.95f, 0.8f, 1));
  cw_r2d_rect((cw_rect){ c.x - s * 0.5f, c.y - s * 0.05f, s, s * 0.14f }, cw_rgba(1, 0.95f, 0.8f, 1));
  cw_r2d_circle(cw_v2(c.x - s * 0.16f, c.y - s * 0.5f), s * 0.14f, 12, cw_rgba(1, 0.95f, 0.8f, 1));
  cw_r2d_circle(cw_v2(c.x + s * 0.16f, c.y - s * 0.5f), s * 0.14f, 12, cw_rgba(1, 0.95f, 0.8f, 1));
}

static cw_vec2 project(t3_vec3 p, bool *ok) {
  float depth = 0;
  cw_vec2 c = cw_r2d_canvas_size();
  cw_vec2 s = cw_camera3d_world_to_screen(world_camera(), (cw_rect){ 0, 0, c.x, c.y }, p, &depth);
  if (ok) *ok = depth > 0;
  return s;
}

/* a prompt line every seat reads, centred on a dark pill so it reads over snow, sky or roofs alike */
static void prompt_line(const char *text, cw_vec2 at, float size) {
  cw_vec2 d = cw_prompt_text_size(font, text, -1, size);
  float px = size * 0.7f, py = size * 0.3f;
  cw_r2d_round_rect((cw_rect){ at.x - d.x * 0.5f - px, at.y - py, d.x + px * 2, d.y + py * 2 }, (d.y + py * 2) * 0.5f, 12, cw_rgba(0.05f, 0.06f, 0.2f, 0.8f));
  cw_prompt_text(font, text, -1, at, size, (cw_color){ 0 }, CW_ALIGN_CENTER);
}

static void hud_play(cw_vec2 cv, float size) {
  /* the street's houses as a row of little houses, lit as they get presents */
  int n = W.nhouses;
  float iw = fminf(size * 1.0f, cv.x * 0.42f / (float)n), x0 = cv.x * 0.5f - iw * n * 0.5f;
  cw_r2d_round_rect((cw_rect){ x0 - iw * 0.6f, size * 0.35f, iw * (n + 1.2f), iw * 1.5f }, iw * 0.4f, 8, cw_rgba(0.05f, 0.05f, 0.18f, 0.42f));
  for (int i = 0; i < n; i++) {
    const sl_house *h = &W.houses[i];
    house_icon(cw_v2(x0 + iw * (i + 0.5f), size * 0.35f + iw * 0.8f), iw * 0.85f, h->delivered != 0, cw_rgba(0.95f, 0.55f, 0.35f, 1));
  }
  /* the team's presents and streak (together), or each sleigh's (friendly) */
  char s[48];
  if (!W.friendly) {
    /* the counter pops the moment a present counts: it swells gold with a warm glow behind, and settles */
    float pp = G.score_pop[SL_MAXP];
    if (pp > 0.02f) cw_r2d_circle(cw_v2(size * 2.6f, size * 1.4f), size * (1.6f + 1.2f * pp), 32, cw_rgba(1, 0.8f, 0.35f, 0.35f * pp));
    present_icon(cw_v2(size * 1.4f, size * 1.4f), size * 1.3f * (1 + 0.25f * pp), cw_rgba(0.85f, 0.2f, 0.25f, 1));
    snprintf(s, sizeof s, "%d", W.team_score);
    float ts = size * 1.4f * (1 + 0.6f * pp);
    text_l(s, size * 2.4f, size * 1.4f - ts * 0.6f, ts, cw_rgba(1, 0.92f - 0.1f * pp, 0.6f - 0.3f * pp, 1));
    if (W.team_streak >= 2) {
      snprintf(s, sizeof s, "x%d", W.team_streak);
      bell_shape(cw_v2(size * 1.4f, size * 3.4f), size * 0.6f, cw_rgba(1, 0.8f, 0.3f, 1));
      text_l(s, size * 2.2f, size * 2.75f, size * 1.1f, cw_rgba(1, 0.85f, 0.4f, 1));
    }
  } else {
    for (int p = 0; p < W.players; p++) {
      float x = p < 2 ? size * 1.2f : cv.x - size * 5.5f, y = (p % 2) ? cv.y - size * 2.4f : size * 1.4f;
      if (p < 2 && p == 1) y = size * 3.6f;
      if (p >= 2) y = p == 2 ? size * 1.4f : size * 3.6f;
      float pp = G.score_pop[p];
      if (pp > 0.02f) cw_r2d_circle(cw_v2(x + size * 1.2f, y + size * 0.6f), size * (1.3f + 1.0f * pp), 32, cw_rgba(1, 0.8f, 0.35f, 0.35f * pp));
      player_shape(p, cw_v2(x, y + size * 0.6f), size * 0.75f * (1 + 0.25f * pp), 1);
      snprintf(s, sizeof s, "%d", W.sleighs[p].score);
      float ts = size * 1.2f * (1 + 0.6f * pp);
      text_l(s, x + size * 1.1f, y + size * 0.6f - ts * 0.6f, ts, cw_rgba(1, 1, 1 - 0.4f * pp, 1));
    }
  }
  /* each sleigh's own shape over its sack, so everyone finds theirs (inside the sleigh's own room: SL_DRAW_Y1) */
  for (int p = 0; p < W.players; p++) {
    const sl_sleigh *sl = &W.sleighs[p];
    bool ok;
    cw_vec2 at = project((t3_vec3){ W.scroll + sl->sx - 0.6f * SL_SLEIGH_K, sl->sy + SL_DRAW_Y1 - 0.2f, 0.5f - 0.35f * p }, &ok);
    if (!ok) continue;
    player_shape(p, at, size * 0.45f, 0.9f);
    /* a person's sleigh over a chimney shows the drop button, behind the sleigh (never up under the house bar) */
    if (!G.cpu[p] && G.cue_on[p] && !W.done) cw_prompt_action(a_drop, p, cw_v2(at.x - size * 2.2f, at.y - size * 0.55f), size * 1.1f, (cw_color){ 0 });
  }
  /* stars popping up where presents land, then flying one after another to the score (each one that arrives makes
   * the counter twinkle) */
  for (int i = 0; i < G.npop; i++) {
    const typeof(G.pops[0]) *pop = &G.pops[i];
    int n = pop->stars < 5 ? pop->stars : 5;
    float r = size * (pop->big ? 1.25f : 0.95f), gap = r * 2.0f;
    bool ok;
    float rise = (float)(pop->age < POP_RISE ? pop->age : POP_RISE);
    cw_vec2 at = project((t3_vec3){ pop->x, pop->y + rise * 0.05f, pop->z }, &ok);
    if (!ok) continue;
    int seat = W.friendly && pop->player >= 0 && pop->player < W.players ? pop->player : SL_MAXP;
    cw_vec2 to = cw_v2(size * 1.4f, size * 1.4f);
    if (seat < SL_MAXP) {
      float x = seat < 2 ? size * 1.2f : cv.x - size * 5.5f, y = seat == 1 || seat == 3 ? size * 3.6f : size * 1.4f;
      to = cw_v2(x, y + size * 0.6f);
    }
    for (int k = 0; k < n; k++) {
      cw_vec2 from = cw_v2(at.x + (k - (n - 1) * 0.5f) * gap, at.y);
      int fa = pop->age - POP_RISE - POP_STAGGER * k; /* this star's flight */
      float grow = pop->age < 6 ? pop->age / 6.0f * 1.35f : pop->age < 12 ? 1.35f - 0.35f * (pop->age - 6) / 6.0f : 1;
      cw_vec2 c = from;
      float sc = grow;
      if (fa >= POP_FLY) continue; /* it is home */
      if (fa >= 0) {
        float u = (float)fa / POP_FLY, e = u * u * (3 - 2 * u);
        c = cw_v2(from.x + (to.x - from.x) * e, from.y + (to.y - from.y) * e - size * 3.0f * sinf(3.14159f * u));
        sc = 1 - 0.5f * e;
        if (fa == POP_FLY - 1) G.score_pop[seat] = fmaxf(G.score_pop[seat], 0.55f);
      }
      star_shape(c, r * sc * 1.25f, cw_rgba(0.55f, 0.3f, 0.05f, 0.55f));
      star_shape(c, r * sc, cw_rgba(1, 0.86f, 0.3f, 1));
    }
  }
  /* the delivery gate's view: how tall a falling present is drawn, in pixels of a 1080-line frame */
  float px = 0;
  for (int k = 0; k < SL_MAX_PRESENTS; k++) {
    const sl_present *pr = &W.presents[k];
    if (pr->state != PS_FALL) continue;
    bool ok1, ok2;
    float yc = pr->y + WORLD_PRESENT_SIZE * 0.42f;
    cw_vec2 a = project((t3_vec3){ pr->x, yc - WORLD_PRESENT_SIZE * 0.5f, 0.2f }, &ok1), b = project((t3_vec3){ pr->x, yc + WORLD_PRESENT_SIZE * 0.5f, 0.2f }, &ok2);
    if (ok1 && ok2) px = fmaxf(px, fabsf(a.y - b.y) * 1080.0f / cv.y);
  }
  if (px > 0) G.fx_present_px = px;
  /* the controls, while a person has not dropped yet or for the first seconds */
  bool any_person = false;
  for (int p = 0; p < W.players; p++) any_person |= !G.cpu[p];
  G.cue_prompt = any_person && !W.done && (W.ticks < 60 * 8 || G.human_drops < 3);
  if (G.cue_prompt)
    prompt_line("{fly_left|fly_right|fly_up|fly_down} fly      {drop} drop a present", cw_v2(cv.x * 0.5f, cv.y - size * 2.2f), size * 1.05f);
  /* the street's name as it begins */
  if (W.ticks < 200) {
    float a = W.ticks < 20 ? W.ticks / 20.0f : W.ticks > 160 ? (200 - W.ticks) / 40.0f : 1;
    text_c(SL_STREET_NAME[W.street], cv.x * 0.5f, cv.y * 0.22f, size * 2.2f, cw_rgba(1, 0.95f, 0.8f, a));
  }
  if (W.done) {
    float t = (float)(W.ticks - W.done_tick), a = fminf(1, t / 30.0f);
    text_c(W.lit == W.nhouses ? "Every house got a present!" : "The street is lit!", cv.x * 0.5f, cv.y * 0.24f, size * 2.0f, cw_rgba(1, 0.92f, 0.55f, a));
  }
}

/* each medal's picture, so a child who cannot read knows what it is for (SL_MEDAL order) */
static void medal_picture(int m, cw_vec2 c, float s) {
  cw_color gold = cw_rgba(1, 0.82f, 0.28f, 1), red = cw_rgba(0.85f, 0.2f, 0.25f, 1), white = cw_rgba(1, 0.97f, 0.9f, 1);
  switch (m) {
  case 0: /* down the chimney: a present over a brick chimney */
    cw_r2d_rect((cw_rect){ c.x - s * 0.3f, c.y - s * 0.05f, s * 0.6f, s * 0.6f }, cw_rgba(0.68f, 0.26f, 0.2f, 1));
    cw_r2d_rect((cw_rect){ c.x - s * 0.38f, c.y - s * 0.12f, s * 0.76f, s * 0.14f }, cw_rgba(0.55f, 0.58f, 0.65f, 1));
    for (int k = 0; k < 3; k++) cw_r2d_rect((cw_rect){ c.x - s * 0.3f, c.y + s * (0.12f + k * 0.15f), s * 0.6f, s * 0.025f }, cw_rgba(0.85f, 0.75f, 0.65f, 1));
    present_icon(cw_v2(c.x, c.y - s * 0.42f), s * 0.42f, red);
    break;
  case 1: { /* a stocking */
    cw_vec2 sock[6] = { cw_v2(c.x - s * 0.22f, c.y - s * 0.35f), cw_v2(c.x + s * 0.12f, c.y - s * 0.35f), cw_v2(c.x + s * 0.12f, c.y + s * 0.15f),
                        cw_v2(c.x + s * 0.42f, c.y + s * 0.3f), cw_v2(c.x + s * 0.3f, c.y + s * 0.55f), cw_v2(c.x - s * 0.22f, c.y + s * 0.4f) };
    cw_r2d_fan(cw_v2(c.x, c.y + s * 0.1f), sock, 6, true, red);
    cw_r2d_round_rect((cw_rect){ c.x - s * 0.3f, c.y - s * 0.52f, s * 0.5f, s * 0.2f }, s * 0.06f, 4, white);
    break;
  }
  case 2: /* a streak: three bells climbing */
    for (int k = 0; k < 3; k++) bell_shape(cw_v2(c.x + (k - 1) * s * 0.36f, c.y + s * 0.2f - k * s * 0.22f), s * 0.24f, gold);
    break;
  case 3: /* a caught star */
    star_shape(c, s * 0.55f, gold);
    star_shape(cw_v2(c.x + s * 0.45f, c.y - s * 0.4f), s * 0.16f, white);
    break;
  case 4: /* a busy elf: a stack of presents */
    present_icon(cw_v2(c.x - s * 0.22f, c.y + s * 0.3f), s * 0.42f, red);
    present_icon(cw_v2(c.x + s * 0.24f, c.y + s * 0.3f), s * 0.42f, cw_rgba(0.25f, 0.55f, 0.95f, 1));
    present_icon(cw_v2(c.x, c.y - s * 0.1f), s * 0.4f, cw_rgba(0.2f, 0.7f, 0.35f, 1));
    break;
  default: /* the doorstep: a house with a present at its door */
    house_icon(cw_v2(c.x, c.y), s * 0.9f, true, cw_rgba(0.3f, 0.65f, 0.7f, 1));
    present_icon(cw_v2(c.x + s * 0.3f, c.y + s * 0.42f), s * 0.28f, red);
    break;
  }
}

/* a gold medal on two ribbons in the player's colour, its picture in the middle */
static void medal(int m, int player, cw_vec2 c, float r) {
  cw_color rib = col_hex(PLAYER_COLOR[player], 1);
  for (int s = -1; s <= 1; s += 2) {
    cw_vec2 t[4] = { cw_v2(c.x + s * r * 0.15f, c.y - r * 0.2f), cw_v2(c.x + s * r * 0.75f, c.y - r * 0.2f),
                     cw_v2(c.x + s * r * 0.95f, c.y + r * 1.25f), cw_v2(c.x + s * r * 0.45f, c.y + r * 1.0f) };
    cw_r2d_polygon(t, 4, rib);
  }
  cw_r2d_circle(c, r * 1.06f, 40, cw_rgba(0.45f, 0.28f, 0.05f, 1));
  cw_r2d_circle(c, r, 40, cw_rgba(1, 0.78f, 0.25f, 1));
  cw_r2d_circle(c, r * 0.8f, 40, cw_rgba(1, 0.95f, 0.8f, 1));
  if (m >= 0) medal_picture(m, c, r * 1.05f);
}

static void hud_results(cw_vec2 cv, float size) {
  cw_rect panel = { cv.x * 0.5f - size * 15, cv.y * 0.14f, size * 30, size * (W.friendly ? 19.5f : 17) };
  cw_r2d_round_rect(panel, size * 0.8f, 10, cw_rgba(0.06f, 0.06f, 0.2f, 0.78f));
  float cx = cv.x * 0.5f;
  text_c(SL_STREET_NAME[W.street], cx, panel.y + size * 0.7f, size * 1.7f, cw_rgba(1, 0.95f, 0.8f, 1));
  /* stars: the street's, filled one by one */
  for (int k = 0; k < 3; k++) {
    float show = (G.state_ticks - 20 - k * 25) / 12.0f;
    cw_vec2 c = cw_v2(cx + (k - 1) * size * 3.2f, panel.y + size * 4.4f);
    star_shape(c, size * 1.45f, cw_rgba(0.2f, 0.22f, 0.4f, 1));
    if (k < G.stars_now && show > 0) star_shape(c, size * 1.3f * fminf(1, show), cw_rgba(1, 0.82f, 0.28f, 1));
  }
  char s[64];
  /* the houses lit, as pictures and a count */
  snprintf(s, sizeof s, "%d / %d", W.lit, W.nhouses);
  house_icon(cw_v2(cx - size * 2.2f, panel.y + size * 7.6f), size * 1.6f, true, cw_rgba(0.95f, 0.55f, 0.35f, 1));
  text_l(s, cx - size * 1.0f, panel.y + size * 6.9f, size * 1.4f, cw_rgba(1, 1, 1, 1));
  if (!W.friendly) {
    present_icon(cw_v2(cx - size * 2.2f, panel.y + size * 10.0f), size * 1.3f, cw_rgba(0.85f, 0.2f, 0.25f, 1));
    snprintf(s, sizeof s, "%d", W.team_score);
    text_l(s, cx - size * 1.0f, panel.y + size * 9.3f, size * 1.4f, cw_rgba(1, 0.92f, 0.6f, 1));
    /* every sleigh with its own tally of presents */
    for (int p = 0; p < W.players; p++) {
      float x = cx + (p - (W.players - 1) * 0.5f) * size * 6;
      player_shape(p, cw_v2(x - size * 1.0f, panel.y + size * 13.2f), size * 0.7f, 1);
      snprintf(s, sizeof s, "%d", W.sleighs[p].chimneys + W.sleighs[p].stockings + W.sleighs[p].doorsteps);
      text_l(s, x - size * 0.1f, panel.y + size * 12.5f, size * 1.2f, cw_rgba(1, 1, 1, 1));
    }
  } else {
    /* a medal for everyone */
    /* everyone's medal side by side: the sleigh's shape, the medal with its picture, its name and the score */
    for (int p = 0; p < W.players; p++) {
      float x = cx + (p - (W.players - 1) * 0.5f) * size * 7.2f, y = panel.y + size * 9.2f;
      float pop = fminf(1, fmaxf(0, (G.state_ticks - 90 - p * 20) / 14.0f));
      player_shape(p, cw_v2(x, y), size * 0.6f, 1);
      if (pop > 0) medal(G.medals[p], p, cw_v2(x, y + size * 2.9f), size * 1.85f * (0.6f + 0.4f * pop));
      if (G.medals[p] >= 0) text_c(SL_MEDAL[G.medals[p]], x, y + size * 5.5f, size * 0.85f, cw_rgba(1, 0.92f, 0.6f, pop));
      snprintf(s, sizeof s, "%d", W.sleighs[p].score);
      text_c(s, x, y + size * 6.6f, size * 0.95f, cw_rgba(1, 1, 1, 1));
    }
  }
  if (G.state_ticks > 60) {
    bool all_cpu = true;
    for (int p = 0; p < G.players; p++) all_cpu &= G.cpu[p] != 0;
    if (!all_cpu) cw_prompt_text(font, "{drop} next street", -1, cw_v2(cx, panel.y + panel.h - size * 1.9f), size * 1.1f, (cw_color){ 0 }, CW_ALIGN_CENTER);
  }
}

static void street_icon(int i, cw_vec2 c, float s) {
  switch (i) {
  case 0: house_icon(c, s, true, cw_rgba(0.3f, 0.65f, 0.7f, 1)); break;
  case 1: tree_shape(cw_v2(c.x - s * 0.3f, c.y), s * 0.5f, cw_rgba(0.2f, 0.6f, 0.35f, 1)); tree_shape(cw_v2(c.x + s * 0.3f, c.y + s * 0.1f), s * 0.42f, cw_rgba(0.25f, 0.7f, 0.4f, 1)); break;
  case 2: {
    cw_r2d_rect((cw_rect){ c.x - s * 0.16f, c.y - s * 0.4f, s * 0.32f, s * 0.8f }, cw_rgba(0.9f, 0.25f, 0.3f, 1));
    cw_r2d_rect((cw_rect){ c.x - s * 0.16f, c.y - s * 0.1f, s * 0.32f, s * 0.16f }, cw_rgba(1, 1, 1, 1));
    cw_r2d_circle(cw_v2(c.x, c.y - s * 0.5f), s * 0.16f, 16, cw_rgba(1, 0.9f, 0.5f, 1));
    cw_r2d_rect((cw_rect){ c.x - s * 0.6f, c.y + s * 0.4f, s * 1.2f, s * 0.12f }, cw_rgba(0.3f, 0.45f, 0.85f, 1));
    break;
  }
  case 3: tree_shape(c, s * 0.62f, cw_rgba(0.2f, 0.6f, 0.35f, 1)); star_shape(cw_v2(c.x, c.y - s * 0.66f), s * 0.18f, cw_rgba(1, 0.85f, 0.3f, 1)); break;
  default: {
    cw_r2d_rect((cw_rect){ c.x - s * 0.45f, c.y - s * 0.1f, s * 0.9f, s * 0.55f }, cw_rgba(0.8f, 0.2f, 0.18f, 1));
    cw_vec2 r[5] = { cw_v2(c.x - s * 0.55f, c.y - s * 0.08f), cw_v2(c.x - s * 0.35f, c.y - s * 0.4f), cw_v2(c.x, c.y - s * 0.55f), cw_v2(c.x + s * 0.35f, c.y - s * 0.4f), cw_v2(c.x + s * 0.55f, c.y - s * 0.08f) };
    cw_r2d_polygon(r, 5, cw_rgba(0.95f, 0.97f, 1, 1));
    cw_r2d_rect((cw_rect){ c.x - s * 0.15f, c.y + s * 0.1f, s * 0.3f, s * 0.35f }, cw_rgba(1, 1, 1, 1));
    break;
  }
  }
}

static void hud_map(cw_vec2 cv, float size) {
  text_c("Pick a street", cv.x * 0.5f, cv.y * 0.1f, size * 1.6f, cw_rgba(1, 0.95f, 0.8f, 1));
  float cw = size * 7.2f, gap = size * 0.8f, x0 = cv.x * 0.5f - (cw * SL_STREETS + gap * (SL_STREETS - 1)) * 0.5f;
  for (int i = 0; i < SL_STREETS; i++) {
    bool sel = i == G.pick;
    float lift = sel ? size * 0.7f : 0;
    cw_rect r = { x0 + i * (cw + gap), cv.y * 0.32f - lift, cw, size * 9.5f };
    if (sel) cw_r2d_round_rect((cw_rect){ r.x - size * 0.25f, r.y - size * 0.25f, r.w + size * 0.5f, r.h + size * 0.5f }, size * 0.8f, 8, cw_rgba(1, 0.82f, 0.3f, 0.95f));
    cw_r2d_round_rect(r, size * 0.6f, 8, sel ? cw_rgba(0.1f, 0.12f, 0.36f, 0.95f) : cw_rgba(0.06f, 0.07f, 0.22f, 0.8f));
    street_icon(i, cw_v2(r.x + r.w * 0.5f, r.y + size * 3.0f), size * 3.2f);
    text_c(SL_STREET_NAME[i], r.x + r.w * 0.5f, r.y + size * 5.3f, size * 0.95f, cw_rgba(1, 1, 1, 1));
    int got = save()->stars[i];
    for (int k = 0; k < 3; k++) {
      cw_vec2 c = cw_v2(r.x + r.w * 0.5f + (k - 1) * size * 1.7f, r.y + size * 7.8f);
      star_shape(c, size * 0.7f, cw_rgba(0.25f, 0.27f, 0.45f, 1));
      if (k < got) star_shape(c, size * 0.6f, cw_rgba(1, 0.82f, 0.28f, 1));
    }
  }
  prompt_line("{fly_left|fly_right} pick      {drop} fly!", cw_v2(cv.x * 0.5f, cv.y * 0.32f + size * 11.0f), size * 1.1f);
}

/* the title: the game's name over the town, set in its own font with a warm glow, a gold star at its shoulder */
static void draw_title_logo(cw_vec2 cv) {
  float size = cv.y * 0.125f;
  const char *name = TITLE;
  cw_text_style st = { .size = size, .color = cw_rgba(1.0f, 0.93f, 0.66f, 1), .outline_width = size * 0.085f,
                       .outline_color = cw_rgba(0.08f, 0.07f, 0.22f, 1), .shadow_color = cw_rgba(1.0f, 0.78f, 0.3f, 0.95f),
                       .shadow_spread = size * 0.1f, .shadow_softness = size * 0.1f, .fixed_size = true };
  cw_text_metrics m = cw_font_measure(logo_font, name, &st);
  float x = cv.x * 0.5f - m.width * 0.5f, y = cv.y * 0.07f;
  /* the warm glow: a wide soft gold halo under the name, then a closer brighter one (the name's own shadow) */
  cw_text_style halo = st;
  halo.color = cw_rgba(1, 0.8f, 0.35f, 0), halo.outline_width = 0;
  halo.shadow_color = cw_rgba(1.0f, 0.62f, 0.12f, 0.75f), halo.shadow_spread = size * 0.12f, halo.shadow_softness = size * 0.2f;
  cw_r2d_text(logo_font, name, cw_v2(x, y), &halo);
  cw_r2d_text(logo_font, name, cw_v2(x, y), &st);
  /* the star rides the top right of the name, a smaller one the left */
  star_shape(cw_v2(x + m.width + size * 0.12f, y + size * 0.22f), size * 0.36f, cw_rgba(0.08f, 0.07f, 0.22f, 1));
  star_shape(cw_v2(x + m.width + size * 0.12f, y + size * 0.22f), size * 0.3f, cw_rgba(1, 0.82f, 0.3f, 1));
  star_shape(cw_v2(x - size * 0.2f, y + size * 0.15f), size * 0.17f, cw_rgba(0.08f, 0.07f, 0.22f, 1));
  star_shape(cw_v2(x - size * 0.2f, y + size * 0.15f), size * 0.13f, cw_rgba(1, 0.9f, 0.55f, 1));
  cw_text_style sub = { .size = size * 0.3f, .color = cw_rgba(0.85f, 0.9f, 1, 1), .outline_width = size * 0.03f,
                        .outline_color = cw_rgba(0.05f, 0.04f, 0.15f, 0.9f), .fixed_size = true };
  const char *line = "deliver a present to every house";
  cw_text_metrics ms = cw_font_measure(font, line, &sub);
  cw_r2d_text(font, line, cw_v2(cv.x * 0.5f - ms.width * 0.5f, y + m.height * 1.02f), &sub);
}

/* behind the menus: the sleighs fly over the town in a loose flock, and every house they pass lights up */
static void title_flight(void) {
  if (!G.title_world) return;
  static int t;
  t++;
  W.scroll = G.map_scroll;
  for (int p = 0; p < SL_MAXP; p++) {
    sl_sleigh *s = &W.sleighs[p];
    float ph = t * 0.0025f + p * 0.27f + (p & 1) * 0.5f;
    /* each loops across the view from left to right at its own height, now and then dipping to a roof */
    float u = ph - floorf(ph);
    s->sx = -34.0f + 66.0f * u;
    s->sy = 10.8f + 0.8f * (float)(p % 2) + 0.35f * sinf(t * 0.02f + p);
    s->vy = 0.5f * cosf(t * 0.02f + p) * 0.02f * 60;
    s->vx = 2.0f;
    s->mark_kind = PS_POOF, s->narc = 0;
    float x = W.scroll + s->sx;
    for (int i = 0; i < W.nhouses; i++)
      if (!W.houses[i].delivered && fabsf(W.houses[i].x - x) < 1.5f) W.houses[i].delivered = 1;
  }
  world_tick(&W);
}

/* the title items: how to play (pictures) and credits */
static void draw_page(int index, cw_vec2 cv, void *user) {
  (void)user;
  float size = cv.y * 0.034f;
  cw_r2d_round_rect((cw_rect){ cv.x * 0.12f, cv.y * 0.1f, cv.x * 0.76f, cv.y * 0.75f }, size, 10, cw_rgba(0.05f, 0.06f, 0.2f, 0.85f));
  if (index == 0) {
    text_c("How to play", cv.x * 0.5f, cv.y * 0.13f, size * 1.6f, cw_rgba(1, 0.95f, 0.8f, 1));
    float y = cv.y * 0.28f;
    cw_prompt_text(font, "{fly_left|fly_right|fly_up|fly_down} fly your sleigh", -1, cw_v2(cv.x * 0.5f, y), size * 1.1f, (cw_color){ 0 }, CW_ALIGN_CENTER);
    cw_prompt_text(font, "{drop} drop a present", -1, cw_v2(cv.x * 0.5f, y + size * 2.4f), size * 1.1f, (cw_color){ 0 }, CW_ALIGN_CENTER);
    float row = y + size * 5.4f;
    house_icon(cw_v2(cv.x * 0.32f, row + size), size * 2.2f, true, cw_rgba(0.3f, 0.65f, 0.7f, 1));
    for (int k = 0; k < 3; k++) star_shape(cw_v2(cv.x * 0.32f + (k - 1) * size * 1.1f, row + size * 3.2f), size * 0.5f, cw_rgba(1, 0.82f, 0.28f, 1));
    text_c("chimney", cv.x * 0.32f, row + size * 4.1f, size, cw_rgba(1, 1, 1, 1));
    player_shape(0, cw_v2(cv.x * 0.5f, row + size), size * 1.2f, 1);
    for (int k = 0; k < 2; k++) star_shape(cw_v2(cv.x * 0.5f + (k - 0.5f) * size * 1.1f, row + size * 3.2f), size * 0.5f, cw_rgba(1, 0.82f, 0.28f, 1));
    text_c("stocking", cv.x * 0.5f, row + size * 4.1f, size, cw_rgba(1, 1, 1, 1));
    present_icon(cw_v2(cv.x * 0.68f, row + size), size * 1.8f, cw_rgba(0.85f, 0.2f, 0.25f, 1));
    star_shape(cw_v2(cv.x * 0.68f, row + size * 3.2f), size * 0.5f, cw_rgba(1, 0.82f, 0.28f, 1));
    text_c("doorstep", cv.x * 0.68f, row + size * 4.1f, size, cw_rgba(1, 1, 1, 1));
    text_c("Light up every house!", cv.x * 0.5f, row + size * 6.2f, size * 1.2f, cw_rgba(1, 0.9f, 0.5f, 1));
  } else {
    text_c("Credits", cv.x * 0.5f, cv.y * 0.13f, size * 1.6f, cw_rgba(1, 0.95f, 0.8f, 1));
    static const char *const L[] = {
      "Made with the cartwheel engine (MIT)",
      "Models made for this game in Blender",
      "Songs: our arrangements of two traditional carols",
      "Font: Fredoka (SIL Open Font License)",
      "Flash meter from the cartwheel starter (MIT)",
    };
    for (int i = 0; i < 5; i++) text_c(L[i], cv.x * 0.5f, cv.y * 0.27f + i * size * 2.0f, size, cw_rgba(1, 1, 1, 1));
  }
}

/* a keyboard player reads the pad's glyphs (the keyboard is pad 0 on every host) */
static void prompts_as_pad(void) {
  static bool as_pad[CW_INPUT_MAX_PLAYERS];
  for (int p = 0; p < CW_INPUT_MAX_PLAYERS; p++) {
    if (as_pad[p] && cw_prompt_device_of(p) == CW_PROMPT_PAD) cw_prompt_force_device(p, CW_PROMPT_NONE);
    as_pad[p] = false;
    cw_prompt_device d = cw_prompt_device_of(p);
    if (d == CW_PROMPT_KEYBOARD || d == CW_PROMPT_MOUSE) cw_prompt_force_device(p, CW_PROMPT_PAD), as_pad[p] = true;
  }
}

static void render(void *user, double alpha) {
  (void)user, (void)alpha;
  au_begin();
  cw_quality_auto_measure(cw_shell_hud_shown());
  meters();
  prompts_as_pad();
  if (cw_shell_hud_shown() && !G.nohud && !G.art) {
    cw_r2d_begin(NULL);
    cw_vec2 cv = cw_r2d_canvas_size();
    float size = cv.y * 0.034f;
    if (G.state == ST_PLAY) hud_play(cv, size);
    else if (G.state == ST_RESULTS) hud_results(cv, size);
    else hud_map(cv, size);
    cw_r2d_end();
  }
  cw_shell_draw();
  if (cw_shell_screen_now() == CW_SHELL_TITLE && !G.art) {
    cw_r2d_begin(NULL);
    draw_title_logo(cw_r2d_canvas_size());
    cw_r2d_end();
  }
  const char *ctl = cw_test_env("SLEIGH_CONTRAST_CONTROL");
  if (ctl && atoi(ctl)) {
    /* the contrast gate's control: dark outlined words on a yellow pill, which the gate must catch */
    cw_r2d_begin(NULL);
    cw_vec2 cv = cw_r2d_canvas_size();
    float s = cv.y * 0.04f;
    cw_r2d_round_rect((cw_rect){ cv.x * 0.36f, cv.y * 0.6f, cv.x * 0.28f, s * 1.8f }, s * 0.9f, 12, cw_rgba(1, 0.84f, 0.2f, 1));
    cw_text_style st = { .size = s, .color = cw_rgba(0.55f, 0.45f, 0.1f, 1), .outline_width = s * 0.1f, .outline_color = cw_rgba(0.3f, 0.2f, 0.05f, 1) };
    cw_r2d_text(font, "Super Streak", cw_v2(cv.x * 0.4f, cv.y * 0.6f + s * 0.35f), &st);
    cw_r2d_end();
  }
  au_end();
}

/* ── debug requests ─────────────────────────────────────────────────── */

static int want_street = -1;
static void cmd_street(int argc, const char **argv, cw_reply *r) {
  want_street = argc > 1 ? atoi(argv[1]) : 0;
  cw_reply_printf(r, "{\"street\":%d}", want_street);
}
static void cmd_grounding(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  float worst = 0;
  int n = world_grounding(&worst);
  cw_reply_printf(r, "{\"floating\":%d,\"worst\":%.3f}", n, worst);
}
static void cmd_dims(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  char rep[512];
  int bad = world_dims_check(rep, sizeof rep);
  cw_reply_printf(r, "{\"bad\":%d,\"report\":\"%s\"}", bad, rep);
}
/* art staging: hide the HUD and hold the scroll still at x (screenshots for the launcher art) */
static void cmd_artpose(int argc, const char **argv, cw_reply *r) {
  G.art_pose = argc > 1 ? atoi(argv[1]) : 1;
  cw_reply_printf(r, "{\"artpose\":%d}", G.art_pose);
}
static void cmd_art(int argc, const char **argv, cw_reply *r) {
  G.art = argc > 1 ? atoi(argv[1]) : 1;
  world_set_markers(G.art < 2); /* art 2: no markers either */
  cw_reply_printf(r, "{\"art\":%d}", G.art);
}
/* artcam px py pz tx ty tz (x relative to the scroll), or artcam off */
static void cmd_artcam(int argc, const char **argv, cw_reply *r) {
  if (argc >= 7) world_set_camera(true, (t3_vec3){ (float)atof(argv[1]), (float)atof(argv[2]), (float)atof(argv[3]) }, (t3_vec3){ (float)atof(argv[4]), (float)atof(argv[5]), (float)atof(argv[6]) });
  else world_set_camera(false, (t3_vec3){ 0 }, (t3_vec3){ 0 });
  cw_reply_printf(r, "{\"artcam\":%d}", argc >= 7);
}

static void init(void *user) {
  (void)user;
  cw_project_load_input();
  a_left = cw_action_find("fly_left"), a_right = cw_action_find("fly_right");
  a_up = cw_action_find("fly_up"), a_down = cw_action_find("fly_down"), a_drop = cw_action_find("drop");
  cw_quality_auto(true, 0);
  static const cw_shell_setting rows[2] = {
    { "Play", "play", &G.friendly_setting, PLAY_CHOICES, 2 },
    { "Aim help", "help", &G.help_setting, HELP_CHOICES, 3 },
  };
  cw_shell_desc d = {
    .title = "", /* the title screen draws its own logo (draw_title_logo) */
    .max_players = SL_MAXP,
    .shared_screen = true,
    .cpu_seats = true,
    .game_save_size = sizeof(save_data),
    .game_save_version = 1,
    .start = start,
    .players_changed = players_changed,
    .pause_items = { "Town map", "Fly this street again" },
    .pause_item = pause_item,
    .settings_items = rows,
    .settings_item_count = 2,
    .sound = shell_sound,
    .screen_changed = shell_screen,
    .draw_background = draw_background,
    .title_items = { "How to play", "Credits" },
    .draw_page = draw_page,
    .menu_update = menu_update,
    .accent = { 1, 0.82f, 0.3f, 1 },
  };
  for (int p = 0; p < SL_MAXP; p++) d.seat_names[p] = SEAT_NAMES[p], d.seat_colors[p] = col_hex(PLAYER_COLOR[p], 1);
  font = cw_font_load("fonts/Fredoka-Bold.ttf", NULL);
  logo_font = cw_font_load("fonts/Fredoka-Bold.ttf", &(cw_font_desc){ .mode = CW_FONT_SDF, .bake_size = 64, .sdf_padding = 22 });
  d.font = font;
  cw_shell_init(&d);
  a_accept = cw_action_find("ui_accept"), a_uileft = cw_action_find("ui_left"), a_uiright = cw_action_find("ui_right");
  /* the sounds are made in the warm-up (warmup), under the loading screen */
  G.seed = 20261224u;
  cw_debug_i32("sl.state", &G.state);
  cw_debug_i32("sl.street", &W.street);
  cw_debug_i32("sl.players", &W.players);
  cw_debug_i32("sl.ticks", &W.ticks);
  cw_debug_f32("sl.scroll", &W.scroll);
  cw_debug_f32("sl.end", &W.end_x);
  cw_debug_i32("sl.done", &W.done);
  cw_debug_i32("sl.lit", &W.lit);
  cw_debug_i32("sl.houses", &W.nhouses);
  cw_debug_i32("sl.chimney_houses", &W.chimney_houses);
  cw_debug_i32("sl.score", &W.team_score);
  cw_debug_u32("sl.hash", &W.hash);
  cw_debug_i32("sl.stars", &G.stars_now);
  cw_debug_i32("sl.streets_done", &G.streets_done);
  cw_debug_i32("sl.total_lit", &G.total_lit);
  cw_debug_i32("sl.total_houses", &G.total_houses);
  cw_debug_i32("sl.drops", &G.drops);
  cw_debug_i32("sl.human_drops", &G.human_drops);
  cw_debug_i32("sl.chimneys", &G.chimneys);
  cw_debug_i32("sl.stockings", &G.stockings_filled);
  cw_debug_i32("sl.doorsteps", &G.doorsteps);
  cw_debug_i32("sl.poofs", &G.poofs);
  cw_debug_i32("sl.bumps", &G.bumps);
  cw_debug_i32("sl.stars_caught", &G.stars_caught);
  cw_debug_i32("sl.trees_lit", &G.trees_lit);
  cw_debug_i32("sl.pick", &G.pick);
  cw_debug_i32("sl.grounding_floating", &G.grounding_floating);
  cw_debug_f32("sl.grounding_worst", &G.grounding_worst);
  cw_debug_f32_array("cue.dx", G.cue_dx, SL_MAXP);
  cw_debug_field("cue.on", G.cue_on, CW_DBG_I32, SL_MAXP);
  cw_debug_f32_array("cue.sy", G.cue_sy, SL_MAXP);
  cw_debug_i32("cue.prompt", &G.cue_prompt);
  cw_debug_f32("fx.present_px", &G.fx_present_px);
  cw_debug_i32("fx.land_tick", &G.fx_land_tick);
  cw_debug_i32("fx.land_kind", &G.fx_land_kind); /* sl_event_kind of the latest landing (EV_ROOF: on a roof) */
  cw_debug_i32("fx.score_tick", &G.fx_score_tick);
  cw_debug_i32("fx.land_to_score", &G.fx_land_to_score);
  cw_debug_i32("fx.lit_delay", &G.fx_cel_delay);
  cw_debug_i32("fx.lit_count", &G.fx_cel_count);
  cw_debug_i32("fx.landings", &G.fx_landings);
  cw_debug_bytes("sl.contrast", AU.json, AUDIT_CAP);
  cw_debug_command("street", "street <n>: fly street n (0..4) now", cmd_street);
  cw_debug_command("grounding", "grounding: how many houses, trees, lamps, fences and posts float above the ground", cmd_grounding);
  cw_debug_command("dims", "dims: the house models' marks against the rules' table", cmd_dims);
  cw_debug_command("art", "art <0|1>: hide the HUD for launcher art", cmd_art);
  cw_debug_command("artpose", "artpose <0|1|2>: hold the sleighs in a calm climbing flock for launcher art, no geese (2: the red one alone)", cmd_artpose);
  cw_debug_command("artcam", "artcam px py pz tx ty tz | off: a camera for launcher art (x relative to the scroll)", cmd_artcam);
  flash_meter_init(&fl_glow, "glow");
  flash_meter_init(&fl_tree, "tree");
  flash_meter_init(&fl_pop, "pop");
  flash_meter_register(&fl_glow);
  flash_meter_register(&fl_tree);
  flash_meter_register(&fl_pop);
}

static void tick_hook(void *user, double dt) {
  ensure_world();
  /* a street asked for by the debug channel starts here, a tick after the request */
  if (want_street >= 0 && cw_shell_hud_shown()) { start_street(want_street); want_street = -1; }
  const char *nh = cw_test_env("SLEIGH_NOHUD");
  G.nohud = nh && atoi(nh);
  fixed_update(user, dt);
}

/* The warm-up, under the loading screen: the songs and the effects, about 20 ms of them a frame (audio.c), then in a
 * frame of its own each the town's models and the town behind the title, so the shader phase that follows draws it
 * and its programs are made there, not in the first frame of the title. */
static bool warmup(void *user) {
  (void)user;
  int done, total;
  static bool sounds;
  if (!sounds) {
    sounds = audio_init_step(20, &done, &total);
    cw_loading_set(done, total + 1, CW_LOAD_ASSETS);
    return false;
  }
  static int step;
  if (step++ == 0) {
    load_world();
    cw_loading_set(1, 2, CW_LOAD_MESHES);
    return false;
  }
  ensure_world();
  cw_loading_set(2, 2, CW_LOAD_MESHES);
  return true;
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup, .fixed_update = tick_hook, .render = render };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &app);
}
