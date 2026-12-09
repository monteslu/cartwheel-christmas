/* workshop: particles, sounds and rumble from the simulation's events (world.h). Render side only.
 * Nothing flashes and nothing shakes the camera: a hammer hit, a bang or a delivery rumbles the pad of the elf that
 * did it, softly. Particle systems from snowball's (games/snowball/src/fx.c), recoloured for the workshop. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/input.h"
#include "cartwheel/particles.h"
#include "cartwheel/shell.h"
#include "models.h"
#include "world.h"

int32_t g_fx_rumbles;
#define NB 5

static struct {
  cw_node root;
  cw_node sys[FX_KINDS][NB];
  int next[FX_KINDS];
} F;

static struct {
  cw_sound hammer, built, spray, painted, fold, wrapped, deliver, extra, grab, put, nope, drop, jam, bang, unjam, flip_warn, flip, shop_move, order, dash, step, count, go, time, star, move, select, back;
  cw_sound music_play, music_title, music_results, belt_loop;
  cw_voice music, belt;
  int music_which;
} S;

static cw_node pnode(const char *name, const char *const *kv, int seed) {
  cw_node n = cw_node_new("GPUParticles3D", name);
  cw_node_add_child(F.root, n);
  for (int i = 0; kv[i]; i += 2) {
    const cw_prop *p = cw_node_find_prop(n, kv[i], NULL);
    if (!p) CW_FATAL("workshop: no particle property %s", kv[i]);
    if (p->type == CW_T_ENUM) { cw_node_set(n, kv[i], cw_val_enum(kv[i + 1])); continue; }
    cw_value v;
    if (!cw_value_parse(kv[i + 1], p->type, &v)) CW_FATAL("workshop: bad particle setting %s = %s", kv[i], kv[i + 1]);
    cw_node_set(n, kv[i], v);
  }
  cw_node_set(n, "emitting", cw_val_bool(false));
  cw_node_set(n, "seed", cw_val_int(seed));
  return n;
}

/* sawdust and wood chips off the hammer */
static const char *const DUST[] = { "amount", "22", "lifetime", "0.7", "lifetime_random", "0.3", "explosiveness", "1", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.12", "direction", "vec3(0, 1, 0)", "spread", "70", "speed_min", "1.2", "speed_max", "3",
  "gravity", "vec3(0, -9, 0)", "damping", "1", "draw_mode", "MESH", "mesh_primitive", "BOX", "size", "0.03", "size_random", "0.6", "spin", "10",
  "color_ramp", "\"0 0.95 0.75 0.45 1, 1 0.8 0.55 0.3 1\"", "blend", "OPAQUE", NULL };
/* gold stars: a toy built, a jam banged loose */
static const char *const SPARKS[] = { "amount", "30", "lifetime", "0.8", "lifetime_random", "0.3", "explosiveness", "1", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.2", "direction", "vec3(0, 1, 0)", "spread", "100", "speed_min", "1.2", "speed_max", "3.2",
  "gravity", "vec3(0, -3, 0)", "damping", "1.2", "size", "0.09", "size_random", "0.5", "size_curve", "\"0 1, 1 0\"", "color", "color(1, 0.78, 0.25, 1)",
  "energy", "3", "blend", "ADD", NULL };
/* a booth's spray of paint: a soft cloud in the booth's colour (fx_mist_color sets it) */
static const char *const MIST[] = { "amount", "40", "lifetime", "0.9", "lifetime_random", "0.3", "explosiveness", "0.6", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.15", "direction", "vec3(0, -1, 0.3)", "spread", "40", "speed_min", "0.6", "speed_max", "1.6",
  "gravity", "vec3(0, -0.5, 0)", "damping", "2.5", "size", "0.16", "size_random", "0.5", "size_curve", "\"0 0.4, 0.3 1, 1 1.4\"",
  "color_ramp", "\"0 1 1 1 0, 0.15 1 1 1 0.75, 1 1 1 1 0\"", "blend", "ALPHA", NULL };
/* ribbon confetti: a present wrapped, a delivery */
static const char *const CONFETTI[] = { "amount", "50", "lifetime", "1.2", "lifetime_random", "0.3", "explosiveness", "1", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.2", "direction", "vec3(0, 1, 0)", "spread", "45", "speed_min", "2.5", "speed_max", "5",
  "gravity", "vec3(0, -6, 0)", "damping", "2.5", "draw_mode", "MESH", "mesh_primitive", "BOX", "size", "0.035", "size_random", "0.3", "spin", "8",
  "color_ramp", "\"0 1 0.15 0.1 1, 0.33 0.15 0.8 0.2 1, 0.66 1 0.8 0.1 1, 1 0.2 0.4 1 1\"", "blend", "OPAQUE", NULL };
/* soot and steam from a jammed chute */
static const char *const SMOKE[] = { "amount", "26", "lifetime", "1.4", "lifetime_random", "0.3", "explosiveness", "0.7", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.2", "direction", "vec3(0, 1, 0)", "spread", "30", "speed_min", "0.5", "speed_max", "1.4",
  "gravity", "vec3(0, 0.6, 0)", "damping", "1.5", "size", "0.35", "size_random", "0.4", "size_curve", "\"0 0.4, 0.3 1, 1 1.8\"",
  "color_ramp", "\"0 0.6 0.58 0.55 0, 0.1 0.6 0.58 0.55 0.7, 1 0.85 0.85 0.85 0\"", "blend", "ALPHA", NULL };
/* white-gold glints over the sleigh */
static const char *const SPARKLE[] = { "amount", "40", "lifetime", "0.9", "lifetime_random", "0.4", "explosiveness", "0.9", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.5", "spread", "180", "speed_min", "0.3", "speed_max", "1.5", "gravity", "vec3(0, 0.8, 0)",
  "damping", "1.5", "size", "0.09", "size_random", "0.5", "size_curve", "\"0 0, 0.2 1, 1 0\"", "color", "color(1, 0.92, 0.7, 1)", "energy", "3",
  "blend", "ADD", NULL };
/* a soft puff (a tray landing on the belt, a dash) */
static const char *const POOF[] = { "amount", "10", "lifetime", "0.5", "explosiveness", "1", "one_shot", "true", "emission_shape", "SPHERE",
  "emission_radius", "0.15", "direction", "vec3(0, 1, 0)", "spread", "80", "speed_min", "0.3", "speed_max", "1.0", "gravity", "vec3(0, -1, 0)",
  "damping", "3", "size", "0.22", "size_random", "0.4", "size_curve", "\"0 0.5, 0.3 1, 1 1.3\"",
  "color_ramp", "\"0 1 0.97 0.92 0, 0.15 1 0.97 0.92 0.6, 1 1 0.97 0.92 0\"", "blend", "ALPHA", NULL };

static cw_sound snd(const char *name) {
  char path[64];
  snprintf(path, sizeof path, "audio/%s.ogg", name);
  cw_sound s = cw_sound_load(path, NULL);
  if (!s.id) CW_FATAL("workshop: no sound %s", path);
  return s;
}

void fx_sounds_init(void) {
  S.hammer = snd("hammer"), S.built = snd("built"), S.spray = snd("spray"), S.painted = snd("painted"), S.fold = snd("fold");
  S.wrapped = snd("wrapped"), S.deliver = snd("deliver"), S.extra = snd("extra"), S.grab = snd("grab"), S.put = snd("put");
  S.nope = snd("nope"), S.drop = snd("drop"), S.jam = snd("jam"), S.bang = snd("bang"), S.unjam = snd("unjam");
  S.flip_warn = snd("flip_warn"), S.flip = snd("flip"), S.shop_move = snd("shop_move"), S.order = snd("order"), S.dash = snd("dash");
  S.step = snd("step"), S.count = snd("count"), S.go = snd("go"), S.time = snd("time"), S.star = snd("star");
  S.move = snd("ui_move"), S.select = snd("ui_select"), S.back = snd("ui_back");
  S.music_play = cw_sound_load("audio/music_play.ogg", &(cw_sound_desc){ .mode = CW_SOUND_STREAM, .loop = true });
  S.music_title = cw_sound_load("audio/music_title.ogg", &(cw_sound_desc){ .mode = CW_SOUND_STREAM, .loop = true });
  S.music_results = cw_sound_load("audio/music_results.ogg", &(cw_sound_desc){ .mode = CW_SOUND_STREAM, .loop = true });
  S.belt_loop = cw_sound_load("audio/belt_loop.ogg", &(cw_sound_desc){ .loop = true });
  if (!S.music_play.id || !S.music_title.id || !S.music_results.id || !S.belt_loop.id) CW_FATAL("workshop: no music");
}

cw_sound fx_menu_sound(int which) { return which == 0 ? S.move : which == 1 ? S.select : S.back; }

void fx_music(int which) {
  if (which == S.music_which) return;
  if (cw_voice_is_playing(S.music)) cw_voice_stop(S.music, 0.6f);
  S.music_which = which;
  cw_sound m = which == 1 ? S.music_title : which == 2 ? S.music_play : S.music_results;
  if (which >= 1 && which <= 3) S.music = cw_audio_play(m, &(cw_play_desc){ .bus = cw_shell_music_bus(), .loop = true, .volume = 0.5f, .fade_in = 0.4f });
}

static bool quiet;
static uint32_t jit = 12345;
static float jitter(float k) { jit = jit * 1664525u + 1013904223u; return 1.0f + k * ((float)(jit >> 9) / 4194304.0f - 1.0f); }
static void play(cw_sound s, float vol, float x) {
  if (quiet) return;
  cw_audio_play(s, &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = jitter(0.05f), .pan = cw_clampf(x / 8.0f * 0.6f, -0.6f, 0.6f) });
}
static void play_p(cw_sound s, float vol, float x, float pitch) {
  if (quiet) return;
  cw_audio_play(s, &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch, .pan = cw_clampf(x / 8.0f * 0.6f, -0.6f, 0.6f) });
}
/* a soft rumble on the pad of the person whose elf did it (never the screen) */
static void rumble(int seat, float lo, float hi, float secs_) {
  if (quiet || seat < 0 || seat >= MAXP) return;
  cw_input_rumble(seat, lo, hi, (int)(secs_ * 1000));
  g_fx_rumbles++;
}

void fx_burst(int kind, t3_vec3 at) {
  cw_node n = F.sys[kind][F.next[kind]++ % NB];
  cw_node3d_set_position(n, at);
  cw_node3d_global_transform(n);
  cw_particles_restart(n);
}
void fx_mist_color(int color) {
  const float *c = PAINT_LIN[color < 0 ? 0 : color];
  char ramp[160];
  snprintf(ramp, sizeof ramp, "\"0 %.3f %.3f %.3f 0, 0.15 %.3f %.3f %.3f 0.8, 1 %.3f %.3f %.3f 0\"", c[0] * 1.6f, c[1] * 1.6f, c[2] * 1.6f, c[0] * 1.6f, c[1] * 1.6f, c[2] * 1.6f, c[0], c[1], c[2]);
  cw_node n = F.sys[FX_MIST][F.next[FX_MIST] % NB];
  const cw_prop *p = cw_node_find_prop(n, "color_ramp", NULL);
  cw_value v;
  if (p && cw_value_parse(ramp, p->type, &v)) cw_node_set(n, "color_ramp", v);
}

void fx_init(cw_node root) {
  F.root = cw_node_new("Node3D", "Fx");
  cw_node_add_child(root, F.root);
  const char *const *K[FX_KINDS] = { DUST, SPARKS, MIST, CONFETTI, SMOKE, SPARKLE, POOF };
  static const char *const NAMES[FX_KINDS] = { "Dust", "Sparks", "Mist", "Confetti", "Smoke", "Sparkle", "Poof" };
  for (int k = 0; k < FX_KINDS; k++)
    for (int i = 0; i < NB; i++) F.sys[k][i] = pnode(NAMES[k], K[k], 10 * k + i + 1);
}

static t3_vec3 at_cell(int cell, float y) { return (t3_vec3){ cell_x(cell), y, cell_z(cell) }; }

void fx_events(const sim *s, bool q) {
  quiet = q;
  for (int e = 0; e < s->ev_n; e++) {
    const ws_event *v = &s->ev[e];
    switch (v->kind) {
    case EV_HAMMER:
      play_p(S.hammer, 0.7f, v->x, 0.95f + 0.04f * (float)v->c);
      fx_burst(FX_DUST, (t3_vec3){ v->x, 1.0f, v->z });
      rumble(v->a, 0.25f, 0.15f, 0.08f);
      break;
    case EV_BUILT:
      play(S.built, 0.7f, v->x);
      fx_burst(FX_SPARKS, (t3_vec3){ v->x, 1.1f, v->z });
      break;
    case EV_PAINTING: {
      play(S.spray, 0.55f, v->x);
      fx_mist_color(s->bo[v->a].color);
      fx_burst(FX_MIST, (t3_vec3){ s->bo[v->a].x, 1.2f, sim_booth_z(s, v->a) });
      break;
    }
    case EV_PAINTED:
      play(S.painted, 0.65f, v->x);
      fx_mist_color(v->c);
      fx_burst(FX_MIST, (t3_vec3){ v->x, 1.0f, v->z });
      fx_burst(FX_SPARKS, (t3_vec3){ v->x, 0.9f, v->z + 0.2f });
      break;
    case EV_FOLD: play_p(S.fold, 0.6f, v->x, 0.9f + 0.08f * (float)v->c); rumble(v->a, 0.1f, 0.15f, 0.05f); break;
    case EV_WRAPPED:
      play(S.wrapped, 0.7f, v->x);
      fx_burst(FX_CONFETTI, (t3_vec3){ v->x, 1.2f, v->z });
      break;
    case EV_DELIVER:
      play(v->x > 0.5f ? S.deliver : S.extra, 0.8f, 7);
      fx_burst(FX_SPARKLE, (t3_vec3){ 8.0f, 1.3f, s->e[v->a].z });
      if (v->x > 0.5f) fx_burst(FX_CONFETTI, (t3_vec3){ 8.0f, 1.4f, s->e[v->a].z });
      rumble(v->a, 0.35f, 0.5f, 0.18f);
      break;
    case EV_GRAB: play(S.grab, 0.45f, v->x); break;
    case EV_PUT: play(S.put, 0.5f, v->x); break;
    case EV_NOPE: play(S.nope, 0.45f, v->x); rumble(v->a, 0.15f, 0.0f, 0.1f); break;
    case EV_DROP: play(S.drop, 0.55f, v->x); fx_burst(FX_POOF, (t3_vec3){ v->x, 0.85f, v->z }); break;
    case EV_JAM: play(S.jam, 0.7f, v->x); fx_burst(FX_SMOKE, (t3_vec3){ v->x, 1.0f, v->z }); break;
    case EV_BANG:
      play_p(S.bang, 0.65f, v->x, 0.9f + 0.06f * (float)v->c);
      fx_burst(FX_DUST, (t3_vec3){ v->x, 0.9f, v->z + 0.3f });
      rumble(v->a, 0.4f, 0.3f, 0.12f);
      break;
    case EV_UNJAM: play(S.unjam, 0.7f, v->x); fx_burst(FX_SPARKS, (t3_vec3){ v->x, 1.3f, v->z }); break;
    case EV_FLIP_WARN: play(S.flip_warn, 0.5f, 0); break;
    case EV_FLIP: play(S.flip, 0.55f, 0); break;
    case EV_SHOP_WARN: play(S.flip_warn, 0.5f, -3); break;
    case EV_SHOP_MOVE: if (!v->b) play(S.shop_move, 0.6f, -3); break;
    case EV_ORDER: play(S.order, 0.45f, 0); break;
    case EV_DASH: play(S.dash, 0.45f, v->x); fx_burst(FX_POOF, (t3_vec3){ v->x, 0.1f, v->z }); break;
    case EV_STEP: play_p(S.step, 0.14f, v->x, 0.9f + 0.2f * (float)(v->a % 3) / 2); break;
    case EV_TICK_DOWN: play(S.count, 0.5f, 0); break;
    case EV_GO: play(S.go, 0.7f, 0); break;
    case EV_TIME: play(S.time, 0.8f, 0); break;
    }
  }
  (void)at_cell;
}

void fx_update(const sim *s, float dt) {
  (void)dt;
  /* the belts' hum while a night runs */
  bool on = s->state == ST_PLAY && !quiet;
  if (on && !cw_voice_is_playing(S.belt)) S.belt = cw_audio_play(S.belt_loop, &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .loop = true, .volume = 0.18f, .fade_in = 0.5f });
  if (!on && cw_voice_is_playing(S.belt)) cw_voice_stop(S.belt, 0.4f);
}

/* the warm-up (warm.c): every particle system emitting in the middle of the floor, so its programs and pipelines are
 * made under the loading screen at every graphics rung; off: stopped again */
void fx_warm(bool on) {
  for (int k = 0; k < FX_KINDS; k++)
    for (int i = 0; i < NB; i++) {
      cw_node n = F.sys[k][i];
      if (on) cw_node3d_set_position(n, (t3_vec3){ -2.0f + 0.8f * (float)k, 1.0f, 1.0f });
      cw_node_set(n, "emitting", cw_val_bool(on));
      if (on) cw_particles_restart(n);
    }
}
