/* Effects: the engine's steam (a soft plume while it runs, a puff on each beat of the drivers, a white cloud when it
 * whistles), a puff of snow where a piece lands, gold glitter when a wagon or a crate is taken, confetti when the
 * train pulls in, and snow falling over the board. Nothing flashes: every particle fades in and out over its life
 * (color_ramp), and confetti is coloured paper, not light. Presentation only. */
#include "game.h"

static cw_node steam, chuff, bursts[FXB_COUNT], fall;
static float chuff_d;

static cw_node particles(const char *name, int amount, float life) {
  cw_node n = cw_node_new("GPUParticles3D", name);
  cw_node_add_child(world_level(), n);
  cw_node_set(n, "amount", cw_val_int(amount));
  cw_node_set(n, "lifetime", cw_val_float(life));
  return n;
}
static void setf(cw_node n, const char *p, float v) { cw_node_set(n, p, cw_val_float(v)); }
static void sets(cw_node n, const char *p, const char *v) { cw_node_set(n, p, cw_val_string(v)); }

void fx_init(void) {
  /* the plume: soft white steam rising and spreading behind the engine */
  cw_node n = steam = particles("Steam", 260, 2.4f);
  cw_node_set(n, "emission_shape", cw_val_enum("SPHERE")), setf(n, "emission_radius", 0.12f);
  cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 14), setf(n, "speed_min", 1.6f), setf(n, "speed_max", 2.6f);
  cw_node_set(n, "gravity", cw_val_vec3(0, 0.25f, 0)), setf(n, "damping", 1.6f), setf(n, "turbulence", 0.5f), setf(n, "turbulence_scale", 0.4f);
  setf(n, "size", 0.55f), setf(n, "size_random", 0.4f), sets(n, "size_curve", "0 0.35, 0.3 1, 1 2.4");
  sets(n, "color_ramp", "0 1 1 1 0, 0.12 0.97 0.97 1 0.62, 0.6 0.93 0.95 1 0.32, 1 0.9 0.93 1 0");
  cw_node_set(n, "blend", cw_val_enum("ALPHA")), setf(n, "soft_distance", 0.4f), setf(n, "camera_fade", 1.0f);
  cw_node_set(n, "emitting", cw_val_bool(false)), cw_node_set(n, "seed", cw_val_int(7));
  /* the chuffs: a round puff each beat */
  n = chuff = particles("Chuff", 240, 1.8f);
  cw_node_set(n, "bursts", cw_val_int(24)), setf(n, "explosiveness", 0.9f), cw_node_set(n, "one_shot", cw_val_bool(true));
  cw_node_set(n, "emission_shape", cw_val_enum("SPHERE")), setf(n, "emission_radius", 0.15f);
  cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 35), setf(n, "speed_min", 2.2f), setf(n, "speed_max", 3.6f);
  cw_node_set(n, "gravity", cw_val_vec3(0, 0.4f, 0)), setf(n, "damping", 2.4f), setf(n, "turbulence", 0.4f);
  setf(n, "size", 0.5f), setf(n, "size_random", 0.4f), sets(n, "size_curve", "0 0.4, 0.25 1, 1 2.2");
  sets(n, "color_ramp", "0 1 1 1 0, 0.1 1 1 1 0.75, 0.6 0.95 0.96 1 0.35, 1 0.92 0.94 1 0");
  cw_node_set(n, "blend", cw_val_enum("ALPHA")), setf(n, "soft_distance", 0.4f), setf(n, "camera_fade", 1.0f);
  cw_node_set(n, "emitting", cw_val_bool(false)), cw_node_set(n, "seed", cw_val_int(8));
  static const char *const NAMES[FXB_COUNT] = { "Puff", "Sparkle", "Confetti", "Stars" };
  for (int k = 0; k < FXB_COUNT; k++) {
    n = bursts[k] = particles(NAMES[k], k == FXB_CONFETTI ? 1400 : 420, k == FXB_CONFETTI ? 3.4f : k == FXB_PUFF ? 1.1f : 1.0f);
    cw_node_set(n, "bursts", cw_val_int(k == FXB_CONFETTI ? 4 : 8));
    setf(n, "explosiveness", 0.95f);
    cw_node_set(n, "one_shot", cw_val_bool(true)), cw_node_set(n, "emitting", cw_val_bool(false));
    cw_node_set(n, "emission_shape", cw_val_enum("SPHERE"));
    cw_node_set(n, "blend", cw_val_enum("ALPHA"));
    cw_node_set(n, "seed", cw_val_int(101 + k));
    setf(n, "soft_distance", 0.2f);
    switch (k) {
      case FXB_PUFF: /* snow kicked up where a piece lands */
        cw_node_set(n, "emission_shape", cw_val_enum("BOX")), cw_node_set(n, "emission_extents", cw_val_vec3(1.6f, 0.1f, 1.6f));
        cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 70);
        setf(n, "speed_min", 1), setf(n, "speed_max", 3.2f), cw_node_set(n, "gravity", cw_val_vec3(0, -5, 0)), setf(n, "damping", 2);
        setf(n, "size", 0.32f), setf(n, "size_random", 0.5f), sets(n, "size_curve", "0 0.6, 1 1.7"), sets(n, "color_ramp", "0 1 1 1 0.8, 1 0.95 0.97 1 0");
        break;
      case FXB_SPARKLE: /* gold glitter */
        setf(n, "emission_radius", 0.6f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 70);
        setf(n, "speed_min", 1.5f), setf(n, "speed_max", 4.5f), cw_node_set(n, "gravity", cw_val_vec3(0, -3, 0)), setf(n, "damping", 1.5f);
        setf(n, "size", 0.13f), setf(n, "size_random", 0.5f), sets(n, "color_ramp", "0 1 0.85 0.3 0, 0.15 1 0.85 0.3 1, 1 1 0.6 0.2 0"), setf(n, "energy", 1.6f);
        break;
      case FXB_CONFETTI: /* paper over the station */
        cw_node_set(n, "emission_shape", cw_val_enum("BOX")), cw_node_set(n, "emission_extents", cw_val_vec3(5, 0.5f, 2));
        cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 40), setf(n, "speed_min", 5), setf(n, "speed_max", 9);
        cw_node_set(n, "gravity", cw_val_vec3(0, -4, 0)), setf(n, "damping", 1.8f), setf(n, "turbulence", 1.5f);
        setf(n, "size", 0.14f), setf(n, "spin", 6), sets(n, "color_ramp", "0 1 0.25 0.25 1, 0.25 0.3 0.6 1 1, 0.5 1 0.85 0.2 1, 0.75 0.3 0.8 0.4 1, 1 1 0.4 0.8 0");
        break;
      case FXB_STARS: /* a burst of glitter in a kid's colour (a switch thrown) */
        setf(n, "emission_radius", 0.4f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 50);
        setf(n, "speed_min", 1.2f), setf(n, "speed_max", 3), cw_node_set(n, "gravity", cw_val_vec3(0, -2, 0)), setf(n, "damping", 1.4f);
        setf(n, "size", 0.12f), sets(n, "color_ramp", "0 1 1 1 0, 0.2 1 1 1 1, 1 1 1 1 0"), setf(n, "energy", 1.3f);
        break;
    }
  }
  n = fall = particles("Snowfall", 1200, 7);
  cw_node_set(n, "emission_shape", cw_val_enum("BOX")), cw_node_set(n, "emission_extents", cw_val_vec3(36, 1, 26));
  cw_node_set(n, "direction", cw_val_vec3(0, -1, 0));
  setf(n, "spread", 10), setf(n, "speed_min", 1.0f), setf(n, "speed_max", 1.8f), setf(n, "turbulence", 0.6f), setf(n, "turbulence_scale", 0.15f);
  cw_node_set(n, "gravity", cw_val_vec3(0, -0.3f, 0));
  setf(n, "size", 0.09f), setf(n, "size_random", 0.5f), setf(n, "preprocess", 7);
  sets(n, "color_ramp", "0 1 1 1 0, 0.1 1 1 1 0.85, 0.9 1 1 1 0.85, 1 1 1 1 0");
  cw_node_set(n, "blend", cw_val_enum("ALPHA")), setf(n, "camera_fade", 2.5f);
  cw_node_set(n, "seed", cw_val_int(201));
  cw_node_set(n, "emitting", cw_val_bool(true));
}

void fx_level(int level) {
  /* the snow: light flurries most stops, a little more at the North Pole */
  cw_node_set(fall, "amount", cw_val_int(level == LEVELS - 1 ? 1600 : level % 2 ? 700 : 1000));
}

void fx_burst(int kind, t3_vec3 at, uint32_t color) {
  if (kind < 0 || kind >= FXB_COUNT) return;
  cw_node n = bursts[kind];
  if (kind == FXB_STARS) cw_node_set(n, "color", cw_val_color(((color >> 16) & 255) / 255.0f, ((color >> 8) & 255) / 255.0f, (color & 255) / 255.0f, 1));
  cw_particles_burst(n, at, (t3_vec3){ 0, 1, 0 });
}

void fx_tick(const sim_game *G, float dt) {
  t3_vec3 ch = train3d_chimney();
  bool run = G && G->state == RS_RUN;
  float v = G ? G->v : 0;
  cw_node3d_set_position(steam, ch);
  cw_node_set(steam, "emitting", cw_val_bool(run || (G && G->state == RS_LOOK)));
  setf(steam, "speed_scale", 1.0f);
  /* a chuff every quarter turn of the drivers (2.26 m round) */
  chuff_d += v * dt;
  if (run && v > 0.2f && chuff_d > 0.57f) {
    chuff_d = 0;
    cw_particles_burst(chuff, ch, (t3_vec3){ 0, 1, 0 });
  }
  /* the snow falls round the camera's view of the board */
  cw_node c = view_camera();
  t3_vec3 cp = cw_node3d_global_position(c);
  cw_node3d_set_position(fall, (t3_vec3){ cp.x, 16, (float)ROWS * TILE * 0.5f });
}

void fx_warm(bool on) {
  for (int k = 0; k < FXB_COUNT; k++) cw_node_set(bursts[k], "emitting", cw_val_bool(on));
  cw_node_set(steam, "emitting", cw_val_bool(on));
  cw_node_set(chuff, "emitting", cw_val_bool(on));
}
