/* The night sky over the street (world.c includes this): the dome, the Milky Way, the aurora, stars and the moon.
 * From games/sleigh/src/world.c (the same repository, MIT), unchanged but for the names it builds into. */
/* the ground: a snowy field with the street along the front and shovelled paths to each door */
static t3_geometry *quad_geometry(float x0, float x1, float z0, float z1, float y) {
  t3_geometry *g = t3_plane_geometry_new(x1 - x0, z1 - z0, 1, 1);
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ (x0 + x1) / 2, y, (z0 + z1) / 2 }, t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, -PI / 2), (t3_vec3){ 1, 1, 1 });
  t3_geometry_apply_matrix4(g, &m);
  return g;
}

/* a rolling snowy ridge far behind the town, its height from a few sines */
static t3_geometry *ridge_geometry(float x0, float x1, float z0, float z1, float hmax, float seed) {
  int nx = 160, nz = 10;
  t3_geometry *g = t3_plane_geometry_new(x1 - x0, z1 - z0, nx, nz);
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ (x0 + x1) / 2, 0, (z0 + z1) / 2 }, t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, -PI / 2), (t3_vec3){ 1, 1, 1 });
  t3_geometry_apply_matrix4(g, &m);
  t3_attribute *pos = g->attributes[T3_ATTR_POSITION];
  float *p = t3_attribute_f32(pos);
  for (int i = 0; i < pos->count; i++) {
    float x = p[i * 3], z = p[i * 3 + 2];
    float t = (z - z1) / (z0 - z1); /* 0 at the back edge, 1 at the front */
    float h = hmax * (0.55f + 0.25f * sinf(x * 0.021f + seed) + 0.15f * sinf(x * 0.057f + seed * 2.1f) + 0.05f * sinf(x * 0.17f + seed));
    p[i * 3 + 1] = h * sinf(t * PI) * (t < 0.5f ? 1.0f : 1.0f);
  }
  pos->version++;
  t3_geometry_compute_vertex_normals(g);
  return g;
}

/* an additive mesh lit by its own vertex colours (black adds nothing): the sky's glows, the aurora, light on the snow */
static t3_material *glow_add_mat(void) {
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->vertex_colors = true, m->transparent = true, m->depth_write = false, m->fog = false;
  m->blending = T3_ADDITIVE_BLENDING, m->side = T3_DOUBLE_SIDE;
  return m;
}

static uint32_t sky_rng = 12345;
static float sky_rand(void) {
  sky_rng ^= sky_rng << 13, sky_rng ^= sky_rng >> 17, sky_rng ^= sky_rng << 5;
  return (float)(sky_rng & 0xffffff) / 16777216.0f;
}

/* a point on the dome (radius r) at an azimuth (0 straight behind the town, + to the right) and an elevation */
static t3_vec3 dome_at(float r, float az, float el) { return (t3_vec3){ r * cosf(el) * sinf(az), r * sinf(el), -r * cosf(el) * cosf(az) }; }

/* a layer of stars: n points, each its own brightness and tint, size px; band: crowd them into the Milky Way */
static void star_layer(int n, float size, float lo, float hi, bool band) {
  float *sp = malloc(sizeof(float) * 3 * (size_t)n), *sc = malloc(sizeof(float) * 3 * (size_t)n);
  for (int i = 0; i < n; i++) {
    float az, el;
    if (band) { /* along a great circle tilted across the sky, thick in the middle */
      float t = sky_rand() * 2 - 1, off = (sky_rand() + sky_rand() + sky_rand() - 1.5f) * 0.16f;
      az = t * 1.6f, el = 0.95f - 0.5f * t + off;
    } else {
      az = (sky_rand() * 2 - 1) * 1.75f;
      el = 0.06f + 1.4f * sqrtf(sky_rand());
    }
    t3_vec3 p = dome_at(850, az, el);
    sp[i * 3] = p.x, sp[i * 3 + 1] = p.y, sp[i * 3 + 2] = p.z;
    float b = lo + (hi - lo) * sky_rand() * sky_rand(), tint = sky_rand();
    /* most stars white, some blue-white, a few warm */
    t3_color c = tint < 0.6f ? (t3_color){ 1, 1, 1 } : tint < 0.88f ? (t3_color){ 0.75f, 0.85f, 1.2f } : (t3_color){ 1.2f, 0.95f, 0.7f };
    sc[i * 3] = c.r * b, sc[i * 3 + 1] = c.g * b, sc[i * 3 + 2] = c.b * b;
  }
  t3_geometry *sg = t3_geometry_new();
  t3_geometry_set_attribute(sg, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, sp, n, 3));
  t3_geometry_set_attribute(sg, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, sc, n, 3));
  free(sp), free(sc);
  t3_material *pm = t3_points_material_new(0xffffff);
  pm->vertex_colors = true, pm->size = size, pm->size_attenuation = false, pm->fog = false;
  t3_mesh *pts = t3_points_new(sg, pm);
  ((t3_object *)pts)->render_order = -8;
  ((t3_object *)pts)->frustum_culled = false;
  t3_object_add(V.sky, pts);
  t3_release(pts), t3_release(sg), t3_release(pm);
}

/* a strip over the dome between two paths, coloured per vertex: the Milky Way's glow, the aurora's curtain */
typedef t3_color (*strip_col)(float u, float v);
static t3_object *sky_strip(int nu, int nv, t3_vec3 (*at)(float u, float v), strip_col col, int order) {
  t3_geometry *g = t3_plane_geometry_new(1, 1, nu, nv);
  t3_attribute *pos = g->attributes[T3_ATTR_POSITION];
  float *p = t3_attribute_f32(pos);
  float *c = malloc(sizeof(float) * 3 * (size_t)pos->count);
  for (int i = 0; i < pos->count; i++) {
    float u = p[i * 3] + 0.5f, v = p[i * 3 + 1] + 0.5f;
    t3_vec3 q = at(u, v);
    p[i * 3] = q.x, p[i * 3 + 1] = q.y, p[i * 3 + 2] = q.z;
    t3_color k = col(u, v);
    c[i * 3] = k.r, c[i * 3 + 1] = k.g, c[i * 3 + 2] = k.b;
  }
  pos->version++;
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, c, pos->count, 3));
  free(c);
  t3_material *m = glow_add_mat();
  t3_object *o = add_mesh(V.sky, g, m, 0, 0, 0);
  t3_release(m);
  o->render_order = order, o->frustum_culled = false, o->cast_shadow = o->receive_shadow = false;
  return o;
}
static t3_vec3 milky_at(float u, float v) { float t = u * 2 - 1; return dome_at(870, t * 1.6f, 0.95f - 0.5f * t + (v - 0.5f) * 0.42f); }
static t3_color milky_col(float u, float v) {
  float across = 1 - fabsf(v - 0.5f) * 2, along = sinf(u * PI);
  float k = across * across * along * (0.75f + 0.25f * sinf(u * 23.0f + v * 7.0f) * sinf(u * 9.0f));
  return (t3_color){ 0.05f * k, 0.055f * k, 0.09f * k };
}
/* the aurora: a wavy curtain low over the hills behind the town, green at its foot fading up into violet */
static float aurora_t;
static t3_vec3 aurora_at(float u, float v) {
  float az = -1.25f + 2.5f * u, wave = 0.05f * sinf(u * 9.0f + aurora_t * 0.35f) + 0.03f * sinf(u * 23.0f - aurora_t * 0.5f);
  return dome_at(860 - 40 * sinf(u * 7.0f + aurora_t * 0.2f), az + wave * (0.3f + v), 0.16f + 0.36f * v + 0.04f * sinf(u * 5.0f + 1.0f));
}
static t3_color aurora_col(float u, float v) {
  float edge = sinf(u * PI), fold = 0.65f + 0.35f * sinf(u * 17.0f) * sinf(u * 5.0f + 2.0f);
  float foot = v < 0.12f ? v / 0.12f : 1.0f, fade = (1 - v) * (1 - v);
  float k = edge * fold * foot;
  t3_color green = { 0.03f, 0.22f, 0.12f }, violet = { 0.12f, 0.03f, 0.2f };
  float m = v;
  return (t3_color){ (green.r + (violet.r - green.r) * m) * k * (0.3f + fade), (green.g + (violet.g - green.g) * m) * k * (0.3f + fade) * fade,
                     (green.b + (violet.b - green.b) * m) * k * (0.3f + fade) };
}
static t3_object *aurora_obj;

/* a round glow on the moon's face side, brightest at the middle */
static t3_object *radial_glow(t3_object *parent, float r, t3_color c, float x, float y, float z, int segs) {
  t3_geometry *g = t3_circle_geometry_new(r, segs);
  t3_attribute *pos = g->attributes[T3_ATTR_POSITION];
  const float *p = t3_attribute_f32(pos);
  float *col = malloc(sizeof(float) * 3 * (size_t)pos->count);
  for (int i = 0; i < pos->count; i++) {
    float d = sqrtf(p[i * 3] * p[i * 3] + p[i * 3 + 1] * p[i * 3 + 1]) / r, k = (1 - d) * (1 - d);
    col[i * 3] = c.r * k, col[i * 3 + 1] = c.g * k, col[i * 3 + 2] = c.b * k;
  }
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, col, pos->count, 3));
  free(col);
  t3_material *m = glow_add_mat();
  t3_object *o = add_mesh(parent, g, m, x, y, z);
  t3_release(m);
  o->cast_shadow = o->receive_shadow = false;
  return o;
}

static void build_sky(void) {
  V.sky = t3_group_new();
  t3_object_add(cw_node3d_object(level_node()), V.sky);
  t3_release(V.sky);
  /* the dome: deep blue overhead, a rich royal blue, then violet and a little rose down at the horizon */
  t3_geometry *g = t3_sphere_geometry_new(900, 48, 24);
  t3_attribute *pos = g->attributes[T3_ATTR_POSITION];
  float *p = t3_attribute_f32(pos);
  float *col = malloc(sizeof(float) * 3 * (size_t)pos->count);
  static const float STOP[5] = { 0.0f, 0.06f, 0.2f, 0.45f, 1.0f };
  static const t3_color SKY[5] = { { 0.24f, 0.10f, 0.30f }, { 0.15f, 0.07f, 0.30f }, { 0.04f, 0.06f, 0.26f }, { 0.012f, 0.025f, 0.12f }, { 0.004f, 0.008f, 0.05f } };
  for (int i = 0; i < pos->count; i++) {
    float t = fmaxf(0, p[i * 3 + 1] / 900.0f);
    int k = 0;
    while (k < 3 && t > STOP[k + 1]) k++;
    float f = fminf(1, (t - STOP[k]) / (STOP[k + 1] - STOP[k]));
    f = f * f * (3 - 2 * f);
    col[i * 3] = SKY[k].r + (SKY[k + 1].r - SKY[k].r) * f;
    col[i * 3 + 1] = SKY[k].g + (SKY[k + 1].g - SKY[k].g) * f;
    col[i * 3 + 2] = SKY[k].b + (SKY[k + 1].b - SKY[k].b) * f;
  }
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, col, pos->count, 3));
  free(col);
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->vertex_colors = true, m->side = T3_BACK_SIDE, m->fog = false, m->depth_write = false;
  t3_object *dome = add_mesh(V.sky, g, m, 0, 0, 0);
  dome->render_order = -10;
  dome->cast_shadow = dome->receive_shadow = false;
  t3_release(m);
  /* the Milky Way's glow, then the stars: many faint, some bright, a few that bloom, and a crowd along the band */
  sky_strip(96, 8, milky_at, milky_col, -9);
  aurora_obj = sky_strip(160, 10, aurora_at, aurora_col, -9);
  sky_rng = 12345;
  star_layer(2600, 1.8f, 0.35f, 1.4f, false);
  star_layer(2200, 1.5f, 0.25f, 0.9f, true);
  star_layer(420, 2.8f, 0.8f, 2.0f, false);
  star_layer(50, 4.2f, 2.5f, 4.0f, false);
  /* the moon: bright enough to bloom, wrapped in a soft glow that fades out to nothing */
  t3_material *mm = t3_mesh_basic_material_new(0xffffff);
  mm->color = (t3_color){ 3.6f, 3.4f, 2.9f };
  mm->fog = false;
  V.moon = add_mesh(V.sky, t3_sphere_geometry_new(26, 32, 16), mm, -120, 230, -700);
  t3_release(mm);
  radial_glow(V.moon, 120, (t3_color){ 0.16f, 0.18f, 0.32f }, 0, 0, -30, 64)->render_order = -9;
  radial_glow(V.moon, 48, (t3_color){ 0.35f, 0.36f, 0.42f }, 0, 0, -28, 48)->render_order = -9;
}

/* the aurora sways, slowly (no flash: its light never changes, only where the curtain hangs) */
static void sky_tick(void) {
  if (!aurora_obj) return;
  aurora_t += 1.0f / 60.0f;
  t3_geometry *g = ((t3_mesh *)aurora_obj)->geometry;
  t3_attribute *pos = g->attributes[T3_ATTR_POSITION];
  float *p = t3_attribute_f32(pos);
  int nu = 160, nv = 10;
  for (int j = 0; j <= nv; j++)
    for (int i = 0; i <= nu; i++) {
      int k = j * (nu + 1) + i;
      t3_vec3 q = aurora_at((float)i / nu, 1.0f - (float)j / nv);
      p[k * 3] = q.x, p[k * 3 + 1] = q.y, p[k * 3 + 2] = q.z;
    }
  pos->version++;
}

