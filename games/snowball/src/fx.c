/* snowball: particles, sounds and rumble from the simulation's events. Render side only: nothing here feeds back.
 * Every flash swells and fades (no strobe) and nothing shakes the camera: a hit rumbles the pad that was hit. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/input.h"
#include "cartwheel/particles.h"
#include "cartwheel/shell.h"
#include "hud.h"
#include "world.h"

int32_t g_fx_rumbles, g_fx_flash_max;

static struct {
  cw_node root;
  cw_node chunks[6], cloud[6], small[6], sparkle[4], gold[4], confetti[3], swirl[4], trail[MAXS], snowfall, storm;
  int chunks_i, cloud_i, small_i, sparkle_i, gold_i, confetti_i, swirl_i;
  bool storm_on;
} F;

static struct {
  cw_sound throw_, splat, splat_big, hit, flop, rebuild, star, star_land, gift, gift_pop, slide, step[3], shield, crown, storm, tick, go, time, win, move, select, back;
  cw_sound music_play, music_title;
  cw_voice music;
  int music_which;
} S;

static cw_node pnode(const char *name, const char *const *kv, int seed) {
  cw_node n = cw_node_new("GPUParticles3D", name);
  cw_node_add_child(F.root, n);
  for (int i = 0; kv[i]; i += 2) {
    const cw_prop *p = cw_node_find_prop(n, kv[i], NULL);
    if (!p) CW_FATAL("snowball: no particle property %s", kv[i]);
    if (p->type == CW_T_ENUM) { cw_node_set(n, kv[i], cw_val_enum(kv[i + 1])); continue; }
    cw_value v;
    if (!cw_value_parse(kv[i + 1], p->type, &v)) CW_FATAL("snowball: bad particle setting %s = %s", kv[i], kv[i + 1]);
    cw_node_set(n, kv[i], v);
  }
  cw_node_set(n, "emitting", cw_val_bool(false));
  cw_node_set(n, "seed", cw_val_int(seed));
  return n;
}

static void burst(cw_node n, t3_vec3 at) {
  cw_node3d_set_position(n, at);
  cw_node3d_global_transform(n);
  cw_particles_restart(n);
}

/* chunks of packed snow: little lumps that fly and fall */
static const char *const CHUNKS[] = { "amount", "36", "lifetime", "0.8", "lifetime_random", "0.3", "explosiveness", "1", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.15", "direction", "vec3(0, 1, 0)", "spread", "70", "speed_min", "1.5", "speed_max", "4.5",
  "gravity", "vec3(0, -11, 0)", "damping", "0.5", "draw_mode", "MESH", "mesh_primitive", "SPHERE", "size", "0.075", "size_random", "0.6",
  "size_curve", "\"0 1, 0.8 1, 1 0.3\"", "color", "color(1, 1, 1, 1)", "color_ramp", "\"0 1 1 1 1, 1 0.85 0.9 1 1\"", "blend", "OPAQUE", NULL };
/* a soft cloud of powder */
static const char *const CLOUD[] = { "amount", "24", "lifetime", "0.9", "lifetime_random", "0.3", "explosiveness", "1", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.25", "spread", "180", "speed_min", "0.4", "speed_max", "1.8", "gravity", "vec3(0, -0.6, 0)",
  "damping", "3", "size", "0.55", "size_random", "0.4", "size_curve", "\"0 0.4, 0.3 1, 1 1.5\"",
  "color_ramp", "\"0 1 1 1 0, 0.1 1 1 1 0.75, 1 0.9 0.94 1 0\"", "blend", "ALPHA", "soft_distance", "0.3", NULL };
/* a footstep's or a landing's small puff */
static const char *const SMALL[] = { "amount", "8", "lifetime", "0.5", "explosiveness", "1", "one_shot", "true", "emission_shape", "SPHERE",
  "emission_radius", "0.12", "direction", "vec3(0, 1, 0)", "spread", "80", "speed_min", "0.3", "speed_max", "1.0", "gravity", "vec3(0, -1, 0)",
  "damping", "3", "size", "0.25", "size_random", "0.4", "size_curve", "\"0 0.5, 0.3 1, 1 1.3\"",
  "color_ramp", "\"0 1 1 1 0, 0.15 1 1 1 0.6, 1 0.9 0.94 1 0\"", "blend", "ALPHA", "soft_distance", "0.2", NULL };
/* white-blue glints (a rebuild, a shield) */
static const char *const SPARKLE[] = { "amount", "40", "lifetime", "0.9", "lifetime_random", "0.4", "explosiveness", "0.9", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.6", "spread", "180", "speed_min", "0.3", "speed_max", "1.5", "gravity", "vec3(0, 0.8, 0)",
  "damping", "1.5", "size", "0.09", "size_random", "0.5", "size_curve", "\"0 0, 0.2 1, 1 0\"", "color", "color(0.8, 0.9, 1, 1)", "energy", "3",
  "blend", "ADD", NULL };
static const char *const GOLD[] = { "amount", "40", "lifetime", "0.8", "lifetime_random", "0.3", "explosiveness", "1", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.2", "direction", "vec3(0, 1, 0)", "spread", "100", "speed_min", "1.5", "speed_max", "4",
  "gravity", "vec3(0, -4, 0)", "damping", "1", "size", "0.1", "size_random", "0.5", "size_curve", "\"0 1, 1 0\"", "color", "color(1, 0.75, 0.2, 1)",
  "energy", "3", "blend", "ADD", NULL };
static const char *const CONFETTI[] = { "amount", "60", "lifetime", "1.3", "lifetime_random", "0.3", "explosiveness", "1", "one_shot", "true",
  "emission_shape", "SPHERE", "emission_radius", "0.2", "direction", "vec3(0, 1, 0)", "spread", "50", "speed_min", "3", "speed_max", "6",
  "gravity", "vec3(0, -6, 0)", "damping", "2.5", "draw_mode", "MESH", "mesh_primitive", "BOX", "size", "0.038", "size_random", "0.3", "spin", "8",
  "color_ramp", "\"0 1 0.15 0.1 1, 0.33 0.15 0.8 0.2 1, 0.66 1 0.8 0.1 1, 1 0.2 0.4 1 1\"", "blend", "OPAQUE", NULL };
static const char *const SWIRL[] = { "amount", "70", "lifetime", "1.1", "explosiveness", "0.6", "one_shot", "true", "emission_shape", "RING",
  "emission_radius", "0.9", "emission_inner_radius", "0.6", "direction", "vec3(0, 1, 0)", "spread", "15", "speed_min", "1", "speed_max", "2.2",
  "gravity", "vec3(0, 0, 0)", "damping", "0.5", "turbulence", "2.5", "turbulence_scale", "0.8", "size", "0.12", "size_random", "0.5",
  "size_curve", "\"0 0, 0.2 1, 1 0.2\"", "color_ramp", "\"0 1 1 1 0, 0.15 1 1 1 0.9, 1 0.8 0.9 1 0\"", "blend", "ALPHA", NULL };
static const char *const TRAIL[] = { "amount", "40", "lifetime", "0.7", "emission_shape", "SPHERE", "emission_radius", "0.15", "spread", "180",
  "speed_min", "0.1", "speed_max", "0.5", "gravity", "vec3(0, 0.5, 0)", "damping", "1", "size", "0.12", "size_random", "0.5",
  "size_curve", "\"0 1, 1 0\"", "color", "color(1, 0.8, 0.3, 1)", "energy", "2.5", "blend", "ADD", NULL };
static const char *const SNOWFALL[] = { "amount", "900", "lifetime", "7", "emission_shape", "BOX", "emission_extents", "vec3(16, 0.5, 11)",
  "direction", "vec3(0, -1, 0)", "spread", "10", "speed_min", "0.9", "speed_max", "1.5", "gravity", "vec3(0.1, -0.15, 0)", "damping", "0",
  "turbulence", "0.6", "turbulence_scale", "0.4", "size", "0.075", "size_random", "0.5", "color_ramp", "\"0 1 1 1 0, 0.08 1 1 1 0.9, 0.9 1 1 1 0.9, 1 1 1 1 0\"",
  "blend", "ALPHA", "preprocess", "7", NULL };
static const char *const STORM[] = { "amount", "4000", "lifetime", "4", "emission_shape", "BOX", "emission_extents", "vec3(18, 0.5, 11)",
  "direction", "vec3(0.6, -1, 0)", "spread", "12", "speed_min", "2.5", "speed_max", "4", "gravity", "vec3(1.2, -0.4, 0)", "damping", "0",
  "turbulence", "1.4", "turbulence_scale", "0.3", "size", "0.13", "size_random", "0.5", "color_ramp", "\"0 1 1 1 0, 0.1 1 1 1 0.85, 0.9 1 1 1 0.85, 1 1 1 1 0\"",
  "blend", "ALPHA", NULL };

static cw_sound snd(const char *name) {
  char path[64];
  snprintf(path, sizeof path, "audio/%s", name);
  cw_sound s = cw_sound_load(path, NULL);
  if (!s.id) CW_FATAL("snowball: no sound %s", path);
  return s;
}

void fx_sounds_init(void) {
  S.throw_ = snd("throw.wav"), S.splat = snd("splat.wav"), S.splat_big = snd("splat_big.wav"), S.hit = snd("hit.wav"), S.flop = snd("flop.wav");
  S.rebuild = snd("rebuild.wav"), S.star = snd("star.wav"), S.star_land = snd("star_land.wav"), S.gift = snd("gift.wav"), S.gift_pop = snd("gift_pop.wav");
  S.slide = snd("slide.wav"), S.step[0] = snd("step0.wav"), S.step[1] = snd("step1.wav"), S.step[2] = snd("step2.wav"), S.shield = snd("shield.wav");
  S.crown = snd("crown.wav"), S.storm = snd("storm.wav"), S.tick = snd("tick.wav"), S.go = snd("go.wav"), S.time = snd("time.wav"), S.win = snd("win.wav");
  S.move = snd("move.wav"), S.select = snd("select.wav"), S.back = snd("back.wav");
  S.music_play = cw_sound_load("audio/music_play.ogg", &(cw_sound_desc){ .mode = CW_SOUND_STREAM, .loop = true });
  S.music_title = cw_sound_load("audio/music_title.ogg", &(cw_sound_desc){ .mode = CW_SOUND_STREAM, .loop = true });
  if (!S.music_play.id || !S.music_title.id) CW_FATAL("snowball: no music");
}

cw_sound fx_menu_sound(int which) { return which == 0 ? S.move : which == 1 ? S.select : S.back; }

void fx_music(int which) {
  if (which == S.music_which) return;
  if (cw_voice_is_playing(S.music)) cw_voice_stop(S.music, 0.6f);
  S.music_which = which;
  if (which == 1 || which == 2 || which == 3)
    S.music = cw_audio_play(which == 1 ? S.music_title : S.music_play, &(cw_play_desc){ .bus = cw_shell_music_bus(), .loop = true, .volume = 0.55f, .fade_in = 0.4f, .tempo = which == 3 ? 1.12f : 1 });
}

static bool quiet; /* the attract round behind the title: particles, no sounds or rumble */
static uint32_t jit = 12345;
static float jitter(float k) { jit = jit * 1664525u + 1013904223u; return 1.0f + k * ((float)(jit >> 9) / 4194304.0f - 1.0f); }
static void play(cw_sound s, float vol, float x) {
  if (quiet) return;
  cw_audio_play(s, &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = jitter(0.06f), .pan = cw_clampf(x / HX * 0.6f, -0.6f, 0.6f) });
}

void fx_init(cw_node root) {
  F.root = cw_node_new("Node3D", "Fx");
  cw_node_add_child(root, F.root);
  for (int i = 0; i < 6; i++) {
    F.chunks[i] = pnode("Chunks", CHUNKS, 10 + i);
    F.cloud[i] = pnode("Cloud", CLOUD, 20 + i);
    F.small[i] = pnode("Small", SMALL, 30 + i);
  }
  for (int i = 0; i < 4; i++) {
    F.sparkle[i] = pnode("Sparkle", SPARKLE, 40 + i);
    F.gold[i] = pnode("Gold", GOLD, 50 + i);
    F.swirl[i] = pnode("Swirl", SWIRL, 60 + i);
  }
  for (int i = 0; i < 3; i++) F.confetti[i] = pnode("Confetti", CONFETTI, 70 + i);
  for (int i = 0; i < MAXS; i++) F.trail[i] = pnode("Trail", TRAIL, 80 + i);
  F.snowfall = pnode("Snowfall", SNOWFALL, 90);
  cw_node3d_set_position(F.snowfall, (t3_vec3){ 0, 9, 0 });
  cw_node_set(F.snowfall, "emitting", cw_val_bool(true));
  F.storm = pnode("Storm", STORM, 91);
  cw_node3d_set_position(F.storm, (t3_vec3){ -3, 9, 0 });
}

/* lumps of snow: up, or flung along dir */
static void chunk_dir(t3_vec3 at, t3_vec3 dir) {
  cw_node n = F.chunks[F.chunks_i++ % 6];
  cw_node_set(n, "direction", cw_val_vec3(dir.x, dir.y, dir.z));
  burst(n, at);
}
static void chunk(t3_vec3 at) { chunk_dir(at, (t3_vec3){ 0, 1, 0 }); }

static void rumble(const sim *s, int who, float lo, float hi, int ms) {
  (void)s;
  if (quiet) return;
  cw_input_rumble(who, lo, hi, ms);
  g_fx_rumbles++;
}

void fx_events(const sim *s) {
  for (int e = 0; e < s->ev_n; e++) {
    const sb_event *v = &s->ev[e];
    t3_vec3 at = { v->x, 0.2f, v->z };
    switch (v->kind) {
    case EV_THROW:
      play(S.throw_, v->b ? 0.7f : 0.5f, v->x);
      if (v->b) rumble(s, v->a, 0.15f, 0.1f, 70);
      break;
    case EV_HIT:
      play(S.hit, 0.8f, v->x);
      if (!s->old_throw) { /* a chunk of the snowman's snow flies off the way the ball was going */
        const snowman *q = &s->p[v->a];
        chunk_dir((t3_vec3){ v->x - q->hdx * 0.3f, 1.05f, v->z - q->hdz * 0.3f }, (t3_vec3){ q->hdx, 0.9f, q->hdz });
        chunk((t3_vec3){ v->x - q->hdx * 0.35f, 1.0f, v->z - q->hdz * 0.35f });
        burst(F.cloud[F.cloud_i++ % 6], (t3_vec3){ v->x - q->hdx * 0.35f, 1.1f, v->z - q->hdz * 0.35f });
        break;
      }
      chunk((t3_vec3){ v->x, 1.1f, v->z });
      burst(F.cloud[F.cloud_i++ % 6], (t3_vec3){ v->x, 1.1f, v->z });
      rumble(s, v->a, 0.35f, 0.5f, 140);
      break;
    case EV_FLOP:
      play(S.flop, 0.9f, v->x);
      burst(F.cloud[F.cloud_i++ % 6], (t3_vec3){ v->x, 0.6f, v->z });
      chunk((t3_vec3){ v->x, 0.8f, v->z });
      rumble(s, v->a, 0.6f, 0.4f, 260);
      break;
    case EV_REBUILD:
      play(S.rebuild, 0.6f, v->x);
      burst(F.swirl[F.swirl_i++ % 4], (t3_vec3){ v->x, 0.1f, v->z });
      burst(F.sparkle[F.sparkle_i++ % 4], (t3_vec3){ v->x, 1.0f, v->z });
      break;
    case EV_SPLAT:
      play(S.splat, 0.45f, v->x);
      if (!s->old_throw) { /* a splat a child sees: a puff of powder and lumps where the ball came down */
        float y = cw_clampf((float)v->c / 100.0f, 0.1f, 2.4f);
        chunk((t3_vec3){ v->x, y, v->z });
        burst(F.cloud[F.cloud_i++ % 6], (t3_vec3){ v->x, y, v->z });
        burst(F.small[F.small_i++ % 6], (t3_vec3){ v->x, 0.1f, v->z });
        break;
      }
      burst(F.small[F.small_i++ % 6], (t3_vec3){ v->x, v->a ? 0.6f : 0.1f, v->z });
      if (v->a) chunk((t3_vec3){ v->x, 0.6f, v->z });
      break;
    case EV_FORT:
      if (v->b == 0) { play(S.splat_big, 0.7f, v->x); burst(F.cloud[F.cloud_i++ % 6], (t3_vec3){ v->x, 0.4f, v->z }); }
      break;
    case EV_FORT_GROW: burst(F.small[F.small_i++ % 6], (t3_vec3){ v->x, 0.3f, v->z }); break;
    case EV_BUILD: /* a pat of snow onto a wall */
      play(S.splat, 0.4f, v->x);
      burst(F.small[F.small_i++ % 6], (t3_vec3){ v->x, 0.6f, v->z });
      burst(F.sparkle[F.sparkle_i++ % 4], (t3_vec3){ v->x, 0.7f, v->z });
      rumble(s, v->a, 0.1f, 0.15f, 50);
      break;
    case EV_STAR_LAND: play(S.star_land, 0.5f, v->x); burst(F.small[F.small_i++ % 6], at); break;
    case EV_STAR_PICK:
      play(S.star, 0.7f, v->x);
      burst(F.gold[F.gold_i++ % 4], (t3_vec3){ v->x, 0.6f, v->z });
      rumble(s, v->a, 0, 0.25f, 60);
      break;
    case EV_GIFT_POP: play(S.gift_pop, 0.5f, v->x); burst(F.small[F.small_i++ % 6], at); break;
    case EV_GIFT_OPEN:
      play(S.gift, 0.75f, v->x);
      burst(F.confetti[F.confetti_i++ % 3], (t3_vec3){ v->x, 0.5f, v->z });
      rumble(s, v->a, 0.1f, 0.3f, 90);
      break;
    case EV_SLIDE: play(S.slide, 0.55f, v->x); burst(F.small[F.small_i++ % 6], at); break;
    case EV_DODGE: burst(F.sparkle[F.sparkle_i++ % 4], (t3_vec3){ v->x, 0.6f, v->z }); break;
    case EV_STEP: if ((v->a + s->tick) % 2 == 0) play(S.step[(s->tick / 7) % 3], 0.22f, v->x); break;
    case EV_SHIELD: play(S.shield, 0.7f, v->x); burst(F.sparkle[F.sparkle_i++ % 4], (t3_vec3){ v->x, 1.0f, v->z }); break;
    case EV_CROWN: if (v->a >= 0) play(S.crown, 0.5f, v->x); break;
    case EV_STORM: play(S.storm, 0.7f, 0); break;
    case EV_TICK_DOWN: play(S.tick, 0.6f, 0); break;
    case EV_GO: play(S.go, 0.8f, 0); break;
    case EV_TIME: play(S.time, 0.7f, 0); play(S.win, 0.6f, 0); break;
    }
  }
}

void fx_update(const sim *s, float dt) {
  /* a gold trail behind every falling star */
  for (int k = 0; k < MAXS; k++) {
    const star *st = &s->s[k];
    bool on = st->live && st->y > 0.2f;
    cw_node_set(F.trail[k], "emitting", cw_val_bool(on));
    if (st->live) cw_node3d_set_position(F.trail[k], (t3_vec3){ st->x, st->y + 0.5f, st->z });
  }
  bool storm = s->storm && !world_awards_on();
  if (storm != F.storm_on) {
    F.storm_on = storm;
    cw_node_set(F.storm, "emitting", cw_val_bool(storm));
  }
  t3_vec3 at;
  if (world_awards_burst(s, dt, &at)) burst(F.confetti[F.confetti_i++ % 3], at);
}

void fx_events_quiet(const sim *s) {
  quiet = true;
  fx_events(s);
  quiet = false;
}
