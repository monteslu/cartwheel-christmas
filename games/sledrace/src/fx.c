/* Effects: snow spray from each sled (more with speed, most in a hard carve), the grooves each sled cuts in the
 * snow behind it, bursts (a snowman's poof, a landing's powder, a present's sparkle, a gate's candy sparkle, the
 * finish confetti) and the snow falling round each person's camera. Nothing here flashes: particles fade in and out
 * over their life (color_ramp), and confetti is coloured paper, not light. Presentation only. */
#include "game.h"

float g_speedlines[MAX_PLAYERS];
static cw_node spray[RACERS], bursts[5], fall[MAX_PLAYERS];
static const sim_hill *H;

static cw_node particles(const char *name, int amount, float life) {
  cw_node n = cw_node_new("GPUParticles3D", name);
  cw_node_add_child(world_level(), n);
  cw_node_set(n, "amount", cw_val_int(amount));
  cw_node_set(n, "lifetime", cw_val_float(life));
  return n;
}
static cw_node podium_cf[4];
static void setf(cw_node n, const char *p, float v) { cw_node_set(n, p, cw_val_float(v)); }
static void sets(cw_node n, const char *p, const char *v) { cw_node_set(n, p, cw_val_string(v)); }

void fx_init(void) {
  for (int i = 0; i < RACERS; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Spray%d", i + 1);
    cw_node n = spray[i] = particles(nm, 420, 0.6f);
    cw_node_set(n, "emission_shape", cw_val_enum("BOX"));
    cw_node_set(n, "emission_extents", cw_val_vec3(0.35f, 0.05f, 0.2f));
    cw_node_set(n, "direction", cw_val_vec3(0, 1, -0.6f));
    setf(n, "spread", 35), setf(n, "speed_min", 1.5f), setf(n, "speed_max", 4.0f);
    cw_node_set(n, "gravity", cw_val_vec3(0, -7, 0));
    setf(n, "damping", 1.5f), setf(n, "size", 0.12f), setf(n, "size_random", 0.7f), setf(n, "lifetime_random", 0.4f);
    sets(n, "size_curve", "0 0.4, 0.2 1, 1 1.6");
    sets(n, "color_ramp", "0 1 1 1 0, 0.1 1 1 1 0.55, 1 0.92 0.96 1 0");
    cw_node_set(n, "blend", cw_val_enum("ALPHA"));
    setf(n, "soft_distance", 0.3f), setf(n, "camera_fade", 1.5f);
    cw_node_set(n, "emitting", cw_val_bool(false));
    cw_node_set(n, "seed", cw_val_int(11 + i));
  }
  /* the bursts: one system each, fired where they happen */
  static const char *const NAMES[5] = { "Poof", "Powder", "Sparkle", "Candy", "Confetti" };
  for (int k = 0; k < 5; k++) {
    cw_node n = bursts[k] = particles(NAMES[k], k == FXB_CONFETTI ? 1200 : 480, k == FXB_CONFETTI ? 3.2f : k == FXB_POOF ? 1.3f : 0.9f);
    cw_node_set(n, "bursts", cw_val_int(k == FXB_CONFETTI ? 6 : 8));
    setf(n, "explosiveness", 0.95f);
    cw_node_set(n, "one_shot", cw_val_bool(true));
    cw_node_set(n, "emitting", cw_val_bool(false));
    cw_node_set(n, "emission_shape", cw_val_enum("SPHERE"));
    cw_node_set(n, "blend", cw_val_enum("ALPHA"));
    cw_node_set(n, "seed", cw_val_int(101 + k));
    setf(n, "soft_distance", 0.2f);
    switch (k) {
      case FXB_POOF: /* a snowman goes up in chunks and powder */
        setf(n, "emission_radius", 0.6f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 80);
        setf(n, "speed_min", 2), setf(n, "speed_max", 6), cw_node_set(n, "gravity", cw_val_vec3(0, -9, 0)), setf(n, "damping", 1.2f);
        setf(n, "size", 0.35f), setf(n, "size_random", 0.7f), sets(n, "color_ramp", "0 1 1 1 0.9, 0.7 0.95 0.97 1 0.8, 1 0.9 0.95 1 0");
        break;
      case FXB_POWDER: /* a landing's puff */
        setf(n, "emission_radius", 0.5f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 75);
        setf(n, "speed_min", 1), setf(n, "speed_max", 3.5f), cw_node_set(n, "gravity", cw_val_vec3(0, -4, 0)), setf(n, "damping", 2);
        setf(n, "size", 0.4f), setf(n, "size_random", 0.5f), sets(n, "size_curve", "0 0.5, 1 1.8"), sets(n, "color_ramp", "0 1 1 1 0.7, 1 0.95 0.97 1 0");
        break;
      case FXB_SPARKLE: /* a present: gold glitter */
        setf(n, "emission_radius", 0.3f), cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 60);
        setf(n, "speed_min", 1.5f), setf(n, "speed_max", 4), cw_node_set(n, "gravity", cw_val_vec3(0, -3, 0)), setf(n, "damping", 1.5f);
        setf(n, "size", 0.1f), setf(n, "size_random", 0.5f), sets(n, "color_ramp", "0 1 0.85 0.3 0, 0.15 1 0.85 0.3 1, 1 1 0.6 0.2 0"), setf(n, "energy", 1.6f);
        break;
      case FXB_GATE: /* a gate: red and white sparkle */
        cw_node_set(n, "emission_shape", cw_val_enum("BOX")), cw_node_set(n, "emission_extents", cw_val_vec3(2, 1.2f, 0.2f));
        cw_node_set(n, "direction", cw_val_vec3(0, 0.5f, 1)), setf(n, "spread", 50), setf(n, "speed_min", 1), setf(n, "speed_max", 3);
        cw_node_set(n, "gravity", cw_val_vec3(0, -2, 0)), setf(n, "size", 0.12f), sets(n, "color_ramp", "0 1 0.2 0.25 0, 0.2 1 0.3 0.3 1, 0.6 1 1 1 1, 1 1 1 1 0");
        setf(n, "energy", 1.3f);
        break;
      case FXB_CONFETTI: /* paper over the finish */
        cw_node_set(n, "emission_shape", cw_val_enum("BOX")), cw_node_set(n, "emission_extents", cw_val_vec3(6, 0.5f, 2));
        cw_node_set(n, "direction", cw_val_vec3(0, 1, 0)), setf(n, "spread", 40), setf(n, "speed_min", 5), setf(n, "speed_max", 9);
        cw_node_set(n, "gravity", cw_val_vec3(0, -4, 0)), setf(n, "damping", 1.8f), setf(n, "turbulence", 1.5f);
        setf(n, "size", 0.12f), setf(n, "spin", 6), sets(n, "color_ramp", "0 1 0.25 0.25 1, 0.25 0.3 0.6 1 1, 0.5 1 0.85 0.2 1, 0.75 0.3 0.8 0.4 1, 1 1 0.4 0.8 0");
        break;
    }
  }
  /* confetti falling over the podium the whole time the results show: four papers of colour drifting down slowly,
   * turning as they go (coloured paper in the light, never a light of its own) */
  static const float CF[4][3] = { { 1, 0.2f, 0.25f }, { 1, 0.8f, 0.15f }, { 0.25f, 0.8f, 0.35f }, { 0.3f, 0.55f, 1 } };
  for (int k = 0; k < 4; k++) {
    char nm[20];
    snprintf(nm, sizeof nm, "PodiumConfetti%d", k + 1);
    cw_node n = podium_cf[k] = particles(nm, 160, 6.5f);
    cw_node_set(n, "emission_shape", cw_val_enum("BOX")), cw_node_set(n, "emission_extents", cw_val_vec3(9, 0.5f, 5));
    cw_node_set(n, "direction", cw_val_vec3(0, -1, 0)), setf(n, "spread", 30), setf(n, "speed_min", 0.4f), setf(n, "speed_max", 1.2f);
    cw_node_set(n, "gravity", cw_val_vec3(0, -1.1f, 0)), setf(n, "damping", 0.4f), setf(n, "turbulence", 0.9f), setf(n, "turbulence_scale", 0.3f);
    setf(n, "size", 0.14f), setf(n, "size_random", 0.4f), setf(n, "spin", 5), setf(n, "preprocess", 3);
    cw_node_set(n, "color", cw_val_color(CF[k][0], CF[k][1], CF[k][2], 1));
    sets(n, "color_ramp", "0 1 1 1 0, 0.06 1 1 1 1, 0.85 1 1 1 1, 1 1 1 1 0");
    cw_node_set(n, "blend", cw_val_enum("ALPHA")), setf(n, "camera_fade", 1.0f);
    cw_node_set(n, "seed", cw_val_int(301 + k));
    cw_node_set(n, "emitting", cw_val_bool(false));
  }
  for (int i = 0; i < MAX_PLAYERS; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Snowfall%d", i + 1);
    cw_node n = fall[i] = particles(nm, 900, 6);
    cw_node_set(n, "emission_shape", cw_val_enum("BOX"));
    cw_node_set(n, "emission_extents", cw_val_vec3(28, 1, 28));
    cw_node_set(n, "direction", cw_val_vec3(0, -1, 0));
    setf(n, "spread", 10), setf(n, "speed_min", 1.0f), setf(n, "speed_max", 1.8f), setf(n, "turbulence", 0.6f), setf(n, "turbulence_scale", 0.15f);
    cw_node_set(n, "gravity", cw_val_vec3(0, -0.3f, 0));
    setf(n, "size", 0.07f), setf(n, "size_random", 0.5f), setf(n, "preprocess", 6);
    sets(n, "color_ramp", "0 1 1 1 0, 0.1 1 1 1 0.85, 0.9 1 1 1 0.85, 1 1 1 1 0");
    cw_node_set(n, "blend", cw_val_enum("ALPHA"));
    setf(n, "camera_fade", 2.5f);
    cw_node_set(n, "seed", cw_val_int(201 + i));
    cw_node_set(n, "emitting", cw_val_bool(false));
  }
}

/* ── the grooves each sled cuts: two runner lines (one broad smear for a saucer or a tube) a hand above the snow,
 * tapering to nothing at their tail, broken where the sled was in the air ── */
#define TRACK_N 90
typedef struct {
  t3_mesh *mesh;
  t3_attribute *pos;
  float px[TRACK_N], py[TRACK_N], pz[TRACK_N], rx[TRACK_N], rz[TRACK_N];
  uint8_t on[TRACK_N];
  int head, count;
  float last_s;
} groove;
static groove GR[RACERS];
static t3_material *m_groove;

static void groove_init(void) {
  m_groove = t3_mesh_standard_material_new(0x7088b8);
  m_groove->transparent = true;
  m_groove->opacity = 0.42f;
  m_groove->depth_write = false;
  m_groove->roughness = 0.9f;
  for (int i = 0; i < RACERS; i++) {
    groove *g = &GR[i];
    /* two strips of TRACK_N pairs */
    static float zero[TRACK_N * 4 * 3];
    static float nrm[TRACK_N * 4 * 3];
    for (int k = 0; k < TRACK_N * 4; k++) nrm[k * 3] = 0, nrm[k * 3 + 1] = 1, nrm[k * 3 + 2] = 0;
    static uint32_t idx[(TRACK_N - 1) * 2 * 6];
    int n = 0;
    for (int strip = 0; strip < 2; strip++)
      for (int k = 0; k + 1 < TRACK_N; k++) {
        uint32_t a = (uint32_t)(strip * TRACK_N * 2 + k * 2), b = a + 1, c = a + 2, d = a + 3;
        idx[n++] = a, idx[n++] = c, idx[n++] = b, idx[n++] = b, idx[n++] = c, idx[n++] = d;
      }
    t3_geometry *geo = t3_geometry_new();
    g->pos = t3_attribute_new(T3_FLOAT32, zero, TRACK_N * 4, 3);
    g->pos->usage = T3_DYNAMIC_DRAW;
    t3_geometry_set_attribute(geo, T3_ATTR_POSITION, g->pos);
    t3_attribute *na = t3_attribute_new(T3_FLOAT32, nrm, TRACK_N * 4, 3);
    t3_geometry_set_attribute(geo, T3_ATTR_NORMAL, na), t3_release(na);
    t3_attribute *ia = t3_attribute_new(T3_UINT32, idx, n, 1);
    t3_geometry_set_index(geo, ia), t3_release(ia);
    g->mesh = t3_mesh_new(geo, m_groove);
    t3_release(geo);
    g->mesh->base.frustum_culled = false;
    g->mesh->base.cast_shadow = false;
    g->mesh->base.receive_shadow = true;
    g->mesh->base.render_order = 1;
    t3_object_add(cw_node3d_object(world_level()), g->mesh);
  }
}
static void groove_reset(void) {
  for (int i = 0; i < RACERS; i++) {
    GR[i].count = GR[i].head = 0, GR[i].last_s = -1e9f;
    memset(t3_attribute_f32(GR[i].pos), 0, sizeof(float) * TRACK_N * 4 * 3);
    GR[i].pos->version++;
  }
}
static void groove_tick(const sim_race *R, int i) {
  groove *g = &GR[i];
  const sim_racer *r = &R->r[i];
  if (r->s < g->last_s - 5) g->count = g->head = 0, g->last_s = -1e9f; /* a new race */
  if (r->s - g->last_s < 0.7f || R->state == RACE_LINEUP) return;
  g->last_s = r->s;
  float x, z;
  sim_world(R->hill, r->s - 0.5f, r->d, &x, &z);
  int k = sim_sample(R->hill, r->s);
  float hd = cw_atan2(R->hill->tx[k], R->hill->tz[k]) + r->yaw;
  g->px[g->head] = x, g->pz[g->head] = z, g->py[g->head] = sim_surface(R->hill, r->s - 0.5f, r->d) + 0.02f;
  g->rx[g->head] = cw_cos(hd), g->rz[g->head] = -cw_sin(hd);
  g->on[g->head] = !r->air;
  g->head = (g->head + 1) % TRACK_N;
  if (g->count < TRACK_N) g->count++;
  /* the strips, newest first */
  bool wide = r->sled == SLED_SAUCER || r->sled == SLED_TUBE;
  float half = wide ? 0.34f : 0.06f, off = wide ? 0 : 0.2f;
  float *p = t3_attribute_f32(g->pos);
  for (int strip = 0; strip < 2; strip++)
    for (int j = 0; j < TRACK_N; j++) {
      int q = ((g->head - 1 - j) % TRACK_N + TRACK_N) % TRACK_N;
      float t = j < g->count ? 1.0f - (float)j / (float)TRACK_N : 0;
      float w = half * t * (g->on[q] ? 1.0f : 0.0f) * (j < g->count ? 1.0f : 0.0f);
      if (wide && strip == 1) w = 0;
      float side = strip ? off : -off;
      float cx = g->px[q] + g->rx[q] * side, cz = g->pz[q] + g->rz[q] * side;
      float *a = &p[(strip * TRACK_N * 2 + j * 2) * 3];
      a[0] = cx - g->rx[q] * w, a[1] = g->py[q], a[2] = cz - g->rz[q] * w;
      a[3] = cx + g->rx[q] * w, a[4] = g->py[q], a[5] = cz + g->rz[q] * w;
    }
  g->pos->version++;
}

void fx_build(const sim_hill *h) {
  H = h;
  if (!m_groove) groove_init();
  groove_reset();
}

void fx_burst(int kind, t3_vec3 at, uint32_t color) {
  (void)color;
  if (kind < 0 || kind > 4) return;
  cw_particles_burst(bursts[kind], at, (t3_vec3){ 0, 0, 0 });
}

/* the warm-up: every system running where the title's camera looks, so each is drawn (and its programs made) under
 * the loading screen; off again and emptied after */
void fx_warm(bool on) {
  t3_vec3 at = racer_pos(0);
  at.y += 1;
  cw_node all[RACERS + 5 + 4 + MAX_PLAYERS];
  int n = 0;
  for (int i = 0; i < RACERS; i++) all[n++] = spray[i];
  for (int k = 0; k < 5; k++) all[n++] = bursts[k];
  for (int k = 0; k < 4; k++) all[n++] = podium_cf[k];
  for (int i = 0; i < MAX_PLAYERS; i++) all[n++] = fall[i];
  for (int k = 0; k < n; k++) {
    if (on) cw_node3d_set_position(all[k], at);
    else cw_particles_restart(all[k]);
    cw_node_set(all[k], "emitting", cw_val_bool(on));
  }
  if (on)
    for (int k = 0; k < 5; k++) cw_particles_burst(bursts[k], at, (t3_vec3){ 0, 0, 0 });
}

static t3_vec3 at_racer(const sim_race *R, int i, float back, float up) {
  const sim_racer *r = &R->r[i];
  float x, z;
  sim_world(R->hill, r->s - back, r->d, &x, &z);
  return (t3_vec3){ x, r->y + up, z };
}

void fx_tick(const sim_race *R, float dt) {
  (void)dt;
  if (!R || !R->hill) return;
  for (int i = 0; i < RACERS; i++) {
    const sim_racer *r = &R->r[i];
    groove_tick(R, i);
    bool on = !r->air && r->v > 4 && R->state != RACE_LINEUP && !(r->finished && r->v < 2);
    cw_node_set(spray[i], "emitting", cw_val_bool(on));
    if (on) {
      cw_node3d_set_position(spray[i], at_racer(R, i, 0.7f, 0.05f));
      float carve = fabsf(r->lean);
      /* The runners kick powder behind the sled and out of the turn. */
      int k = sim_sample(R->hill, r->s);
      float tx = R->hill->tx[k], tz = R->hill->tz[k], edge = -1.6f * r->lean;
      cw_node_set(spray[i], "direction", cw_val_vec3(edge * tz - tx, 0.78f + carve * 0.4f, -edge * tx - tz));
      setf(spray[i], "speed_max", 2.0f + r->v * 0.12f + carve * 3.0f);
      setf(spray[i], "size", 0.08f + 0.006f * r->v + 0.08f * carve);
    }
    uint32_t e = r->ev;
    if (e & EV_SNOWMAN) {
      for (int k = 0; k < R->hill->snowmen; k++)
        if (fabsf(R->hill->snowman[k].s - r->s) < 3) {
          float x, z;
          sim_world(R->hill, R->hill->snowman[k].s, R->hill->snowman[k].d, &x, &z);
          fx_burst(FXB_POOF, (t3_vec3){ x, sim_surface(R->hill, R->hill->snowman[k].s, R->hill->snowman[k].d) + 0.9f, z }, 0);
        }
    }
    if ((e & EV_LAND) && r->air_t > 0.4f) fx_burst(FXB_POWDER, at_racer(R, i, 0.2f, 0.1f), 0);
    if (e & EV_PRESENT) fx_burst(FXB_SPARKLE, at_racer(R, i, -0.6f, 0.6f), 0);
    if (e & EV_GATE) fx_burst(FXB_GATE, at_racer(R, i, -1.0f, 1.2f), 0);
    if (e & EV_FINISH && r->place <= 3) {
      float x, z;
      sim_world(R->hill, R->hill->len + 6, 0, &x, &z);
      fx_burst(FXB_CONFETTI, (t3_vec3){ x, sim_surface(R->hill, R->hill->len + 6, 0) + 5.0f, z }, 0);
    }
  }
  /* confetti over the podium while the results show */
  {
    static bool cf_on;
    bool on = GS.ph == PH_RESULTS;
    if (on != cf_on) {
      cf_on = on;
      float x, z, s = R->hill->len + PODIUM_S;
      sim_world(R->hill, s, 0, &x, &z);
      for (int k = 0; k < 4; k++) {
        cw_node3d_set_position(podium_cf[k], (t3_vec3){ x, sim_surface(R->hill, s, 0) + 9.5f, z });
        cw_node_set(podium_cf[k], "emitting", cw_val_bool(on));
      }
    }
  }
  /* snow falling round each person's view, ahead of their sled (fewer flakes each when four views share the frame) */
  static int fall_players = -1;
  if (fall_players != GS.players) {
    fall_players = GS.players;
    for (int i = 0; i < MAX_PLAYERS; i++) cw_node_set(fall[i], "amount", cw_val_int(GS.players > 2 ? 450 : 900));
  }
  for (int i = 0; i < MAX_PLAYERS; i++) {
    bool on = i < GS.players && GS.ph == PH_RACE;
    cw_node_set(fall[i], "emitting", cw_val_bool(on));
    if (on) {
      t3_vec3 p = at_racer(R, i, -14, 14);
      cw_node3d_set_position(fall[i], p);
    }
  }
}
