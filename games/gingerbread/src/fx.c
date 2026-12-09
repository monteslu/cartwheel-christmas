/* Effects: crumbs (a piece landing, a piece crumbling away on the counter), candy sparkle (candy landing, a star
 * given), a puff of icing (the house iced), gold stars over a judged house, confetti over the podium. Bursts fade in
 * and out over their life (color_ramp): nothing flashes. Presentation only. */
#include "game.h"

static cw_node bursts[FXB_COUNT], podium_cf[4];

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
  static const char *const NAMES[FXB_COUNT] = { "Crumbs", "Sparkle", "IcingPuff", "Stars", "Confetti" };
  for (int k = 0; k < FXB_COUNT; k++) {
    cw_node n = bursts[k] = particles(NAMES[k], k == FXB_CONFETTI ? 1200 : 600, k == FXB_CONFETTI ? 3.2f : k == FXB_CRUMBS ? 1.1f : 1.0f);
    cw_node_set(n, "bursts", cw_val_int(k == FXB_CONFETTI ? 4 : 10));
    setf(n, "explosiveness", 0.95f);
    cw_node_set(n, "one_shot", cw_val_bool(true));
    cw_node_set(n, "emitting", cw_val_bool(false));
    cw_node_set(n, "emission_shape", cw_val_enum("SPHERE"));
    cw_node_set(n, "blend", cw_val_enum("ALPHA"));
    cw_node_set(n, "seed", cw_val_int(201 + k));
    setf(n, "soft_distance", 0.1f);
    switch (k) {
      case FXB_CRUMBS: /* gingerbread crumbs: little brown bits that bounce down */
        setf(n, "emission_radius", 0.25f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0.3f)), setf(n, "spread", 70);
        setf(n, "speed_min", 1.0f), setf(n, "speed_max", 3.2f), cw_node_set(n, "gravity", cw_val_vec3(0, -9, 0)), setf(n, "damping", 0.6f);
        setf(n, "size", 0.06f), setf(n, "size_random", 0.6f), cw_node_set(n, "color", cw_val_color(0.55f, 0.3f, 0.12f, 1));
        sets(n, "color_ramp", "0 1 1 1 1, 0.8 1 1 1 1, 1 1 1 1 0");
        cw_node_set(n, "draw_mode", cw_val_enum("MESH")), cw_node_set(n, "mesh_primitive", cw_val_enum("BOX")), setf(n, "spin", 8);
        cw_node_set(n, "blend", cw_val_enum("OPAQUE"));
        break;
      case FXB_SPARKLE: /* sugar glitter */
        setf(n, "emission_radius", 0.25f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 70);
        setf(n, "speed_min", 1.0f), setf(n, "speed_max", 3), cw_node_set(n, "gravity", cw_val_vec3(0, -2.5f, 0)), setf(n, "damping", 1.5f);
        setf(n, "size", 0.08f), setf(n, "size_random", 0.5f), sets(n, "color_ramp", "0 1 0.9 0.6 0, 0.15 1 0.9 0.6 1, 1 1 0.7 0.4 0"), setf(n, "energy", 1.5f);
        break;
      case FXB_ICING: /* soft white puffs of icing sugar */
        setf(n, "emission_radius", 0.8f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 80);
        setf(n, "speed_min", 0.4f), setf(n, "speed_max", 1.6f), cw_node_set(n, "gravity", cw_val_vec3(0, -0.6f, 0)), setf(n, "damping", 2);
        setf(n, "size", 0.3f), setf(n, "size_random", 0.6f), sets(n, "size_curve", "0 0.4, 1 1.6"), sets(n, "color_ramp", "0 1 1 1 0, 0.15 1 1 1 0.6, 1 1 1 1 0");
        break;
      case FXB_STARS: /* gold stars swirling up over a judged house */
        setf(n, "emission_radius", 0.6f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 45);
        setf(n, "speed_min", 1.5f), setf(n, "speed_max", 3.5f), cw_node_set(n, "gravity", cw_val_vec3(0, -1, 0)), setf(n, "damping", 1.2f);
        setf(n, "size", 0.14f), setf(n, "size_random", 0.5f), sets(n, "color_ramp", "0 1 0.85 0.3 0, 0.2 1 0.85 0.3 1, 1 1 0.6 0.2 0"), setf(n, "energy", 1.6f);
        break;
      case FXB_CONFETTI:
        cw_node_set(n, "emission_shape", cw_val_enum("BOX")), cw_node_set(n, "emission_extents", cw_val_vec3(4, 0.5f, 1));
        cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 40), setf(n, "speed_min", 4), setf(n, "speed_max", 7);
        cw_node_set(n, "gravity", cw_val_vec3(0, -4, 0)), setf(n, "damping", 1.8f), setf(n, "turbulence", 1.5f);
        setf(n, "size", 0.1f), setf(n, "spin", 6), sets(n, "color_ramp", "0 1 0.25 0.25 1, 0.25 0.3 0.6 1 1, 0.5 1 0.85 0.2 1, 0.75 0.3 0.8 0.4 1, 1 1 0.4 0.8 0");
        break;
    }
  }
  /* confetti drifting down over the podium the whole time the results show */
  static const float CF[4][3] = { { 1, 0.2f, 0.25f }, { 1, 0.8f, 0.15f }, { 0.25f, 0.8f, 0.35f }, { 0.3f, 0.55f, 1 } };
  for (int k = 0; k < 4; k++) {
    char nm[20];
    snprintf(nm, sizeof nm, "PodiumConfetti%d", k + 1);
    cw_node n = podium_cf[k] = particles(nm, 140, 6.0f);
    cw_node_set(n, "emission_shape", cw_val_enum("BOX")), cw_node_set(n, "emission_extents", cw_val_vec3(4, 0.3f, 2));
    cw_node_set(n, "direction", cw_val_vec3(0, -1, 0)), setf(n, "spread", 30), setf(n, "speed_min", 0.3f), setf(n, "speed_max", 0.9f);
    cw_node_set(n, "gravity", cw_val_vec3(0, -0.8f, 0)), setf(n, "damping", 0.4f), setf(n, "turbulence", 0.9f), setf(n, "turbulence_scale", 0.3f);
    setf(n, "size", 0.1f), setf(n, "size_random", 0.4f), setf(n, "spin", 5), setf(n, "preprocess", 3);
    cw_node_set(n, "color", cw_val_color(CF[k][0], CF[k][1], CF[k][2], 1));
    sets(n, "color_ramp", "0 1 1 1 0, 0.06 1 1 1 1, 0.85 1 1 1 1, 1 1 1 1 0");
    cw_node_set(n, "seed", cw_val_int(301 + k));
    cw_node_set(n, "emitting", cw_val_bool(false));
    cw_node3d_set_position(n, (t3_vec3){ 0, 5.5f, 1.0f });
  }
}

void fx_burst(int kind, t3_vec3 at) {
  { const char *e = cw_test_env("GB_NO_FX"); if (e && atoi(e)) return; }
  if (kind < 0 || kind >= FXB_COUNT) return;
  cw_particles_burst(bursts[kind], at, (t3_vec3){ 0, 0, 0 });
}

void fx_confetti(bool on) {
  for (int k = 0; k < 4; k++) cw_node_set(podium_cf[k], "emitting", cw_val_bool(on));
}

/* the warm-up: every system running in front of the title's camera, so each is drawn (its programs made) under the
 * loading screen; off again and emptied after */
void fx_warm(bool on) {
  t3_vec3 at = { 0, 2, 1 };
  for (int k = 0; k < FXB_COUNT; k++) {
    if (on) cw_node3d_set_position(bursts[k], at), cw_particles_burst(bursts[k], at, (t3_vec3){ 0, 0, 0 });
    else cw_particles_restart(bursts[k]), cw_node_set(bursts[k], "emitting", cw_val_bool(false));
  }
  for (int k = 0; k < 4; k++) {
    if (!on) cw_particles_restart(podium_cf[k]);
    cw_node_set(podium_cf[k], "emitting", cw_val_bool(on));
  }
}
