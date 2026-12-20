/* The land as drawn: a snowy countryside built from the level's tile map. One height function (world_ground) makes
 * the snow, the river's channel and the mountains, and everything stands on it: the firs, the cottages, the rocks and
 * snowmen, the stations, the crates of track, the North Pole. Round the board the land goes on: fir woods rising to
 * hills in the north, a village beyond the goal, the line the train came in on to the west. The sky and the light are
 * the stop's own (a morning, noon, an afternoon, a golden hour, a sunset, the blue dusk at the North Pole). */
#include "game.h"

#include "cartwheel/surface.h"

static cw_node level_n, board_n;
static t3_material *m_snow;
static cw_res fir_res, firlo_res, prop_res[16];
int32_t g_props_placed, g_props_floating;
static const sim_level *LV;
static int level_id;
static cw_node water_n;
static cw_value vec4v(float x, float y, float z, float w) { cw_value v = { CW_T_VEC4 }; v.v[0] = x, v.v[1] = y, v.v[2] = z, v.v[3] = w; return v; }

cw_node world_level(void) { return level_n; }
cw_node world_board(void) { return board_n; }
cw_node world_keep(void) {
  cw_node n = board_n;
  board_n = (cw_node){ 0 };
  return n;
}

/* ── the height of the land ── */
static float hash2(int x, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}
static float vnoise(float x, float z) {
  int xi = (int)floorf(x), zi = (int)floorf(z);
  float fx = x - (float)xi, fz = z - (float)zi;
  fx = fx * fx * (3 - 2 * fx), fz = fz * fz * (3 - 2 * fz);
  float a = hash2(xi, zi), b = hash2(xi + 1, zi), c = hash2(xi, zi + 1), d = hash2(xi + 1, zi + 1);
  return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
}
static float fbm(float x, float z) { return vnoise(x, z) * 0.55f + vnoise(x * 2.03f + 7, z * 2.03f) * 0.3f + vnoise(x * 4.1f, z * 4.1f + 3) * 0.15f; }
static float smooth(float a, float b, float x) {
  float t = clampf((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}

/* the mountains: runs of mountain columns (they cross the whole board); the rivers: river columns */
static int n_mount, mount_c0[8], mount_c1[8], n_river, river_c[8];
static float board_w(void) { return (float)(LV ? LV->w : 18) * TILE; }

/* how far inside a mountain a point is (metres from its nearest face; < 0 outside) */
static float mount_depth(float x) {
  float best = -100;
  for (int k = 0; k < n_mount; k++) {
    float x0 = (float)mount_c0[k] * TILE, x1 = (float)(mount_c1[k] + 1) * TILE;
    float d = fminf(x - x0, x1 - x);
    if (d > best) best = d;
  }
  return best;
}
static float river_dist(float x) {
  float best = 100;
  for (int k = 0; k < n_river; k++) best = fminf(best, fabsf(x - ((float)river_c[k] + 0.5f) * TILE));
  return best;
}
/* the land outside the board: hills to the north, a rise to the south, low rolls east and west */
static float outer(float x, float z) {
  float H = (float)ROWS * TILE, W = board_w();
  float n = fbm(x * 0.045f, z * 0.045f);
  float north = smooth(2, 40, -z) * (2.5f + 7.0f * n) + smooth(30, 70, -z) * 6;
  float south = smooth(H + 4, H + 24, z) * (0.6f + 1.5f * n);
  float ew = (smooth(-2, -30, x) + smooth(W + 2, W + 30, x)) * (0.5f + 1.5f * n) * (1 - smooth(0, 6, -z));
  return north + south + ew;
}
float world_ground(float x, float z) {
  float h = 0.05f * (fbm(x * 0.35f, z * 0.35f) - 0.5f) + outer(x, z);
  /* the line the train came in on, west of the board: a level bed through the rise */
  if (x < 0 && LV) {
    float lz = ((float)LV->start_r + 0.5f) * TILE, k = 1 - smooth(2.2f, 5.0f, fabsf(z - lz));
    h *= 1 - k;
  }
  /* the river: a channel with soft banks (the water lies at -0.85) */
  float rd = river_dist(x);
  if (rd < 2.4f) {
    float k = 1 - smooth(1.0f, 2.2f, rd);
    h = h * (1 - k) + (-1.7f + 0.15f * fbm(x, z)) * k;
  }
  /* the mountains: a rocky face rising sharply from the board's edge to a snowy ridge */
  float md = mount_depth(x);
  if (md > -0.4f) {
    /* a rocky face to the portal's height, then a craggy ridge: knolls and gullies along it, boulders in its snow */
    float face = smooth(-0.4f, 0.7f, md) * 2.9f;
    float ridge = smooth(0.5f, 5.5f, md) * (1.4f + 2.6f * fbm(x * 0.16f + 3, z * 0.11f));
    float knoll = smooth(1.0f, 3.0f, md) * 1.3f * (fbm(x * 0.3f, z * 0.3f + 7) - 0.45f);
    float rough = smooth(0.0f, 1.2f, md) * 0.55f * (fbm(x * 1.1f, z * 1.1f) - 0.45f);
    h = fmaxf(h, face + ridge + knoll + rough);
  }
  return h;
}

static void world_init_surfaces(void);
/* ── textures and materials ── */
static t3_texture *tex(const char *path, bool srgb) {
  cw_res_texture_set_srgb(path, srgb);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("train: %s did not load", path);
  t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}

static const char *const PROP_FILE[] = {
  "models/props/cabin.glb", "models/props/gingerbread.glb", "models/props/snowman.glb", "models/props/lantern.glb",
  "models/props/present_a.glb", "models/props/present_b.glb", "models/props/candycane.glb", "models/props/fence.glb",
  "models/station.glb", "models/goal.glb", "models/northpole.glb", "models/crate.glb", "models/bufferstop.glb",
  "models/portal.glb", "models/rocks.glb", "models/props/fir_dress.glb",
};
enum { PR_CABIN, PR_GINGER, PR_SNOWMAN, PR_LANTERN, PR_PRESENT_A, PR_PRESENT_B, PR_CANE, PR_FENCE, PR_STATION, PR_GOAL,
       PR_NORTHPOLE, PR_CRATE, PR_BUFFER, PR_PORTAL, PR_ROCKS, PR_DRESS, PR_COUNT };

/* the snow's material and the models, in world_init_parts() parts, one a frame under the loading screen (main.c's
 * init_step): a texture, the material with the other, the firs, a prop's model a part, then the surfaces; in the
 * order one call made them */
int world_init_parts(void) { return 4 + PR_COUNT + 1; }
void world_init_part(int part) {
  if (part == 0) {
    level_n = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Level");
    tex("textures/snow_c.png", true); /* (loaded now; the material takes it from the resource cache) */
    return;
  }
  if (part == 2) { fir_res = cw_res_load("models/trees/fir.glb", CW_RES_GLTF); return; }
  if (part == 3) { firlo_res = cw_res_load("models/props/fir_lo.glb", CW_RES_GLTF); return; }
  if (part >= 4 && part < 4 + PR_COUNT) { prop_res[part - 4] = cw_res_load(PROP_FILE[part - 4], CW_RES_GLTF); return; }
  if (part != 1) { world_init_surfaces(); return; }
  m_snow = t3_mesh_standard_material_new(0xffffff);
  t3_material_set_map(m_snow, tex("textures/snow_c.png", true));
  t3_material_set_texture(m_snow, T3_NORMAL_MAP, tex("textures/snow_n.png", false));
  m_snow->normal_scale = (t3_vec2){ 0.8f, 0.8f };
  m_snow->roughness = 0.85f, m_snow->metalness = 0;
  m_snow->vertex_colors = true;
}
static void world_init_surfaces(void) {
  static const cw_surface_param sp[] = { { "amount", CW_SURFACE_FLOAT, 0, { 14 } }, { "density", CW_SURFACE_FLOAT, 0, { 18 } }, { "sun", CW_SURFACE_VEC3, 0, { 0.4f, 0.6f, 0.7f } }, { "time", CW_SURFACE_FLOAT, 0, { 0 } } };
  cw_surface_register(&(cw_surface_desc){ .name = "sparkle", .params = sp, .param_count = 4 });
  cw_surface_apply(m_snow, "sparkle");
  cw_surface_set_float(m_snow, "sparkle", "amount", 8);
}
void world_init(void) {
  for (int p = 0; p < world_init_parts(); p++) world_init_part(p);
}

/* ── the land mesh, in chunks (so a view draws what it sees) ── */
typedef struct {
  float *pos, *nrm, *uv, *col;
  uint32_t *idx;
  int nv, ni;
} mb;
#define CELL 0.5f
#define CHUNK 32
static void build_land(void) {
  float W = board_w(), H = (float)ROWS * TILE;
  float x0 = -44, x1 = W + 44, z0 = -52, z1 = H + 20;
  int nx = (int)((x1 - x0) / CELL), nz = (int)((z1 - z0) / CELL);
  float *gy = cw_alloc(sizeof(float) * (size_t)(nx + 1) * (size_t)(nz + 1), CW_MEM_GAME);
  for (int j = 0; j <= nz; j++)
    for (int i = 0; i <= nx; i++) gy[j * (nx + 1) + i] = world_ground(x0 + (float)i * CELL, z0 + (float)j * CELL);
  for (int cj = 0; cj < nz; cj += CHUNK)
    for (int ci = 0; ci < nx; ci += CHUNK) {
      int ex = ci + CHUNK > nx ? nx - ci : CHUNK, ez = cj + CHUNK > nz ? nz - cj : CHUNK;
      int nv = (ex + 1) * (ez + 1), ni = ex * ez * 6;
      mb b = { cw_alloc(sizeof(float) * 3 * (size_t)nv, CW_MEM_GAME), cw_alloc(sizeof(float) * 3 * (size_t)nv, CW_MEM_GAME),
               cw_alloc(sizeof(float) * 2 * (size_t)nv, CW_MEM_GAME), cw_alloc(sizeof(float) * 3 * (size_t)nv, CW_MEM_GAME),
               cw_alloc(sizeof(uint32_t) * (size_t)ni, CW_MEM_GAME), 0, 0 };
      for (int j = 0; j <= ez; j++)
        for (int i = 0; i <= ex; i++) {
          int gi = ci + i, gj = cj + j;
          float x = x0 + (float)gi * CELL, z = z0 + (float)gj * CELL, y = gy[gj * (nx + 1) + gi];
          float hl = gy[gj * (nx + 1) + (gi > 0 ? gi - 1 : gi)], hr = gy[gj * (nx + 1) + (gi < nx ? gi + 1 : gi)];
          float hd = gy[(gj > 0 ? gj - 1 : gj) * (nx + 1) + gi], hu = gy[(gj < nz ? gj + 1 : gj) * (nx + 1) + gi];
          float nxv = hl - hr, nzv = hd - hu, nyv = 2 * CELL, l = sqrtf(nxv * nxv + nyv * nyv + nzv * nzv);
          nxv /= l, nyv /= l, nzv /= l;
          int v = b.nv++;
          b.pos[v * 3] = x, b.pos[v * 3 + 1] = y, b.pos[v * 3 + 2] = z;
          b.nrm[v * 3] = nxv, b.nrm[v * 3 + 1] = nyv, b.nrm[v * 3 + 2] = nzv;
          /* snow: white, a cool blue in hollows; rock on steep faces (grey-brown, snow in its ledges); the river's bed
           * dark under the water; a little noise */
          float n = fbm(x * 0.9f, z * 0.9f), steep = smooth(0.55f, 0.8f, 1 - nyv);
          /* drifts: broad soft streaks a cooler blue between warmer ridges, the way wind leaves a field */
          float drift = fbm(x * 0.07f + z * 0.03f, z * 0.16f + 5);
          /* Bend the grain with the drifts. The water throws a cold tint onto the snow at its edge. */
          b.uv[v * 2] = x * 0.22f + 0.36f * drift;
          b.uv[v * 2 + 1] = z * 0.22f + 0.21f * drift - 0.055f * n;
          float bank = 1 - smooth(1.5f, 3.5f + drift, river_dist(x));
          float r = 0.68f + 0.09f * n + 0.35f * drift - 0.31f * bank;
          float g = 0.82f + 0.06f * n + 0.2f * drift - 0.08f * bank, bl = 1.04f;
          if (y < -0.5f) { float k = smooth(-0.5f, -1.3f, y); r = r * (1 - k) + 0.22f * k, g = g * (1 - k) + 0.27f * k, bl = bl * (1 - k) + 0.3f * k; }
          /* rock: warm grey-brown in strata, a little snow caught on the ledges */
          float strata = 0.5f + 0.5f * cw_sin(y * 5.5f + fbm(x * 0.7f, z * 0.7f) * 4);
          float rock = steep * (0.8f + 0.2f * fbm(x * 2.1f, z * 2.1f + y)) * (1 - 0.35f * smooth(0.75f, 0.95f, strata) * (1 - steep * 0.5f));
          /* on the mountains, outcrops of bare rock break through the snow (and its faces are rock) */
          float mdv = mount_depth(x);
          if (mdv > 0.2f) {
            float crag = smooth(0.52f, 0.66f, fbm(x * 0.28f + 11, z * 0.28f) + 0.12f * (1 - nyv) * 4) * smooth(0.2f, 1.5f, mdv);
            rock = fmaxf(rock, crag * (0.85f - 0.4f * smooth(0.9f, 1.0f, nyv) * (fbm(x * 3, z * 3) > 0.55f)));
          }
          float rv = 0.24f + 0.1f * n + 0.06f * strata;
          r = r * (1 - rock) + (rv * 1.08f) * rock, g = g * (1 - rock) + (rv * 0.98f) * rock, bl = bl * (1 - rock) + (rv * 0.9f) * rock;
          /* the board's tiles: a faint line in the snow along each tile's edge, so a kid sees where pieces go */
          if (x > 0 && x < board_w() && z > 0 && z < (float)ROWS * TILE && y > -0.2f && y < 0.2f) {
            float ex = fabsf(x / TILE - floorf(x / TILE + 0.5f)) * TILE, ez = fabsf(z / TILE - floorf(z / TILE + 0.5f)) * TILE;
            float line = 1 - smooth(0.04f, 0.2f, fminf(ex, ez));
            float k = 1 - 0.115f * line;
            r *= k, g *= k, bl *= 0.98f + 0.02f * k;
          }
          b.col[v * 3] = r, b.col[v * 3 + 1] = g, b.col[v * 3 + 2] = bl;
        }
      for (int j = 0; j < ez; j++)
        for (int i = 0; i < ex; i++) {
          uint32_t a = (uint32_t)(j * (ex + 1) + i), c = a + 1, d = a + (uint32_t)(ex + 1), e = d + 1;
          b.idx[b.ni++] = a, b.idx[b.ni++] = d, b.idx[b.ni++] = c;
          b.idx[b.ni++] = c, b.idx[b.ni++] = d, b.idx[b.ni++] = e;
        }
      t3_geometry *geo = t3_geometry_new();
      t3_attribute *at = t3_attribute_new(T3_FLOAT32, b.pos, b.nv, 3);
      t3_geometry_set_attribute(geo, T3_ATTR_POSITION, at), t3_release(at);
      at = t3_attribute_new(T3_FLOAT32, b.nrm, b.nv, 3);
      t3_geometry_set_attribute(geo, T3_ATTR_NORMAL, at), t3_release(at);
      at = t3_attribute_new(T3_FLOAT32, b.uv, b.nv, 2);
      t3_geometry_set_attribute(geo, T3_ATTR_UV, at), t3_release(at);
      at = t3_attribute_new(T3_FLOAT32, b.col, b.nv, 3);
      t3_geometry_set_attribute(geo, T3_ATTR_COLOR, at), t3_release(at);
      at = t3_attribute_new(T3_UINT32, b.idx, b.ni, 1);
      t3_geometry_set_index(geo, at), t3_release(at);
      t3_geometry_compute_bounding_box(geo);
      t3_geometry_compute_bounding_sphere(geo);
      t3_mesh *m = t3_mesh_new(geo, m_snow);
      t3_release(geo);
      m->base.receive_shadow = true, m->base.cast_shadow = true;
      t3_object_add(cw_node3d_object(board_n), &m->base);
      t3_release(&m->base);
      cw_free(b.pos), cw_free(b.nrm), cw_free(b.uv), cw_free(b.col), cw_free(b.idx);
    }
  cw_free(gy);
}

/* ── props ── */
static void shadows(t3_object *o, bool cast) {
  o->cast_shadow = cast, o->receive_shadow = true;
  for (int k = 0; k < o->child_count; k++) shadows(o->children[k], cast);
}
/* a prop at (x, z) turned by yaw and scaled, its base on the snow (the lowest snow under its footprint, so it never
 * hangs over a dip); returns the object */
static t3_object *prop(int p, float x, float z, float yaw, float s, float foot) {
  t3_object *o = cw_gltf_instantiate(prop_res[p]);
  if (!o) CW_FATAL("train: %s did not load", PROP_FILE[p]);
  float y = world_ground(x, z);
  for (int k = 0; k < 8 && foot > 0; k++) {
    float a = (float)k * 0.785f;
    y = fminf(y, world_ground(x + cw_cos(a) * foot, z + cw_sin(a) * foot));
  }
  if (cw_test_env("TRAIN_LIFT") && atoi(cw_test_env("TRAIN_LIFT"))) y += 0.6f; /* (the grounding gate's control) */
  t3_object_set_position(o, x, y, z);
  t3_object_set_rotation(o, 0, yaw, 0);
  o->scale = (t3_vec3){ s, s, s };
  shadows(o, true);
  t3_object_add(cw_node3d_object(board_n), o);
  t3_release(o);
  g_props_placed++;
  if (y > world_ground(x, z) + 0.05f) g_props_floating++;
  return o;
}

/* the firs: one instanced set (full firs near the board, light ones in the woods behind) */
typedef struct { t3_geometry *g; t3_material *m; } part;
static int gltf_parts(cw_res res, part *out, int cap) {
  t3_object *o = cw_gltf_instantiate(res);
  if (!o) return 0;
  int n = 0, sp = 0;
  t3_object *stack[64];
  stack[sp++] = o;
  while (sp) {
    t3_object *c = stack[--sp];
    if (c->type == T3_MESH && n < cap) {
      t3_mesh *m = (t3_mesh *)c;
      for (int k = 0; k < m->material_count && n < cap; k++) {
        out[n].g = m->geometry, out[n].m = m->materials[k];
        t3_retain(out[n].g), t3_retain(out[n].m);
        n++;
        break;
      }
    }
    for (int k = 0; k < c->child_count && sp < 64; k++) stack[sp++] = c->children[k];
  }
  t3_release(o);
  return n;
}
static void fir_tint(t3_material *m) {
  if (m && m->name && (!strcmp(m->name, "leaves") || !strcmp(m->name, "needles"))) m->color = (t3_color){ 0.72f, 0.92f, 0.84f };
}
#define MAX_FIRS 900
static t3_mat4 fir_m[MAX_FIRS], firlo_m[MAX_FIRS * 2];
static int n_fir, n_firlo;
static void fir_at(float x, float z, float s, float yaw, bool full) {
  float y = fminf(world_ground(x, z), fminf(world_ground(x + 0.5f, z), world_ground(x - 0.5f, z))) - 0.15f;
  t3_mat4 m;
  t3_quat q = t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, yaw);
  float crown = s * (0.76f + 0.46f * hash2((int)(z * 9), (int)(x * 13)));
  float height = s * (0.83f + 0.34f * hash2((int)(x * 7), (int)(z * 5)));
  float depth = crown * (0.85f + 0.3f * hash2((int)(x * 3), (int)(z * 17)));
  t3_mat4_compose(&m, (t3_vec3){ x, y, z }, q, (t3_vec3){ crown, height, depth });
  if (full && n_fir < MAX_FIRS) fir_m[n_fir++] = m;
  else if (n_firlo < MAX_FIRS * 2) firlo_m[n_firlo++] = m;
  g_props_placed++;
}
static void build_firs(void) {
  part p[4];
  int np = gltf_parts(fir_res, p, 4);
  for (int k = 0; k < np; k++) {
    fir_tint(p[k].m);
    if (!n_fir) break;
    t3_instanced_mesh *im = t3_instanced_mesh_new(p[k].g, p[k].m, n_fir);
    for (int i = 0; i < n_fir; i++) t3_instanced_mesh_set_matrix_at(im, i, &fir_m[i]);
    im->mesh.base.cast_shadow = true, im->mesh.base.receive_shadow = true;
    t3_object_add(cw_node3d_object(board_n), &im->mesh.base);
    t3_release(&im->mesh.base);
  }
  for (int k = 0; k < np; k++) t3_release(p[k].g), t3_release(p[k].m);
  np = gltf_parts(firlo_res, p, 4);
  for (int k = 0; k < np; k++) {
    fir_tint(p[k].m);
    if (!n_firlo) break;
    t3_instanced_mesh *im = t3_instanced_mesh_new(p[k].g, p[k].m, n_firlo);
    for (int i = 0; i < n_firlo; i++) t3_instanced_mesh_set_matrix_at(im, i, &firlo_m[i]);
    im->mesh.base.cast_shadow = true, im->mesh.base.receive_shadow = true;
    t3_object_add(cw_node3d_object(board_n), &im->mesh.base);
    t3_release(&im->mesh.base);
  }
  for (int k = 0; k < np; k++) t3_release(p[k].g), t3_release(p[k].m);
}

/* a fir dressed for Christmas: the fir (instanced with the others) and its baubles, lights and star at the same place,
 * turn and size */
static void dressed_fir(float x, float z, float sc, float yaw) {
  float y = fminf(world_ground(x, z), fminf(world_ground(x + 0.5f, z), world_ground(x - 0.5f, z))) - 0.15f;
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ x, y, z }, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, yaw), (t3_vec3){ sc, sc, sc });
  if (n_fir < MAX_FIRS) fir_m[n_fir++] = m;
  t3_object *o = cw_gltf_instantiate(prop_res[PR_DRESS]);
  if (!o) CW_FATAL("train: the fir's dressing did not load");
  t3_object_set_position(o, x, y, z);
  t3_object_set_rotation(o, 0, yaw, 0);
  o->scale = (t3_vec3){ sc, sc, sc };
  shadows(o, false);
  t3_object_add(cw_node3d_object(board_n), o);
  t3_release(o);
  g_props_placed++;
}

/* the station lights swell when a wagon is taken (world_station_lit) */
static struct { int c, r; t3_object *o; } stations[8];
static int n_stations;
void world_station_lit(int c, int r, float k) { (void)c, (void)r, (void)k; }

static t3_object *crate_o[ROWS][MAXW];

static void build_props(void) {
  const sim_level *L = LV;
  float W = board_w(), H = (float)ROWS * TILE;
  n_fir = n_firlo = 0, n_stations = 0;
  memset(crate_o, 0, sizeof crate_o);
  int goal_r = 0;
  for (int r = 0; r < ROWS; r++)
    if (L->t[r][L->w - 1].terrain == T_GOAL) goal_r = r;
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < L->w; c++) {
      const sim_tile *t = &L->t[r][c];
      t3_vec3 p = tile_pos(c, r);
      float h = hash2(c * 13 + level_id, r * 7), h2 = hash2(c * 5 + 1, r * 11 + level_id);
      switch (t->terrain) {
        case T_TREE: {
          /* half of them dressed for Christmas, presents under some. The camera looks north from the south, so a
           * tall fir just south of a tile track can lie on would stand in front of the train: those are young firs,
           * set back to the south of their tile */
          int tn = r > 0 ? L->t[r - 1][c].terrain : T_TREE;
          bool young = tn != T_TREE && tn != T_HOUSE && tn != T_ROCK;
          /* the round's end camera comes down to the goal from the south: young firs in front of it too */
          young |= r > goal_r && r <= goal_r + 3 && c >= L->w - 6;
          float ys = young ? 0.62f : 1.0f;
          if (young) p.z += 1.1f;
          if (h > 0.45f) {
            float fx = p.x + (h - 0.5f) * 1.0f, fz = p.z + (h2 - 0.5f) * (young ? 0.4f : 1.0f);
            dressed_fir(fx, fz, (0.22f + 0.06f * h) * ys, h * 6.28f);
            if (h2 > 0.35f)
              for (int q = 0; q < 2 + (h2 > 0.7f); q++) {
                float a = h * 9 + (float)q * 2.2f, rr = 1.35f + 0.15f * (float)q;
                prop(q % 2 ? PR_PRESENT_B : PR_PRESENT_A, fx + rr * cw_cos(a), fz + rr * cw_sin(a), a, 0.9f - 0.15f * (float)q, 0.2f);
              }
          } else fir_at(p.x + (h - 0.5f) * 1.2f, p.z + (h2 - 0.5f) * (young ? 0.4f : 1.2f), (0.27f + 0.1f * h) * ys, h * 6.28f, true);
          if (h2 > 0.55f && !young) fir_at(p.x + (h2 - 0.75f) * 3.0f, p.z - (h - 0.5f) * 1.6f, 0.13f + 0.04f * h2, h2 * 6.28f, true);
          break;
        }
        case T_HOUSE:
          if ((c + r + level_id) % 2) prop(PR_CABIN, p.x, p.z, (h - 0.5f) * 0.3f, 0.56f, 1.6f);
          else prop(PR_GINGER, p.x, p.z, (h - 0.5f) * 0.3f, 0.68f, 1.5f);
          break;
        case T_ROCK:
          if ((c * 3 + r) % 2) prop(PR_SNOWMAN, p.x, p.z, (h - 0.5f) * 1.2f, 0.95f, 0.5f);
          else prop(PR_ROCKS, p.x, p.z, h * 6.28f, 1.0f, 0.0f);
          break;
        case T_STATION:
          stations[n_stations].c = c, stations[n_stations].r = r;
          stations[n_stations++].o = prop(PR_STATION, p.x, p.z, 0, 1.0f, 0.0f);
          break;
        case T_GOAL:
          prop(level_id == LEVELS - 1 ? PR_NORTHPOLE : PR_GOAL, p.x - 0.2f, p.z, 0, 1.0f, 0.0f);
          prop(PR_BUFFER, p.x + TILE * 0.5f + 0.2f, p.z, -1.5708f, 1.0f, 0.0f);
          break;
        case T_BUNDLE:
          crate_o[r][c] = prop(PR_CRATE, p.x + 0.9f, p.z - 0.9f, (h - 0.5f) * 0.8f, 1.0f, 0.0f);
          break;
        case T_MOUNT: /* firs and boulders on the ridge (the tunnel runs under them) */
          fir_at(p.x + (h - 0.5f) * 2.4f, p.z + (h2 - 0.5f) * 2.4f, 0.13f + 0.07f * h, h * 6.28f, true);
          if (h2 > 0.45f) prop(PR_ROCKS, p.x - (h2 - 0.5f) * 2.6f, p.z + (h - 0.5f) * 2.6f, h2 * 6.28f, 0.8f + 0.4f * h, 0.0f);
          break;
        default: break;
      }
    }
  /* little things in the snow at the tiles' corners, where track never lies: snowballs and stones, a present or
   * two, a candy cane, a small snowman (never at a corner next to anything but open snow) */
  for (int r = 1; r < ROWS; r++)
    for (int c = 1; c < L->w; c++) {
      bool open = true;
      for (int k = 0; k < 4; k++) {
        int t = L->t[r - (k / 2)][c - (k % 2)].terrain;
        open &= t == T_SNOW || t == T_BUNDLE;
      }
      float h = hash2(c * 31 + level_id * 7, r * 17 + 3);
      if (!open || h > 0.3f) continue;
      float x = (float)c * TILE + (hash2(c, r * 5) - 0.5f) * 0.4f, z = (float)r * TILE + (hash2(c * 3, r) - 0.5f) * 0.4f;
      int kind = (int)(hash2(c * 7, r * 13 + level_id) * 5);
      switch (kind) {
        case 0: prop(PR_ROCKS, x, z, h * 30, 0.22f, 0.0f); break;
        case 1: prop(PR_PRESENT_A, x, z, h * 30, 0.8f, 0.2f); break;
        case 2: prop(PR_CANE, x, z, h * 30, 0.32f, 0.0f); break;
        case 3: prop(PR_SNOWMAN, x, z, h * 6 - 3, 0.38f, 0.25f); break;
        default: prop(PR_PRESENT_B, x, z, h * 30, 0.7f, 0.2f); break;
      }
    }
  /* a log fence along the north edge, in runs with gaps */
  for (float x = -6; x < W + 6; x += 4.5f) {
    if (river_dist(x) < 3.0f || mount_depth(x) > -2.5f) continue;
    if (hash2((int)(x * 3), 51 + level_id) < 0.25f) continue;
    prop(PR_FENCE, x, -0.9f, (hash2((int)x, 52) - 0.5f) * 0.06f, 0.9f, 1.6f);
  }
  /* the north edge of the board: lanterns along it and dressed firs between, a village of cottages in the woods */
  for (int k = 0; k * 9.0f < W + 8; k++) {
    float x = -4 + (float)k * 9.0f + (hash2(k, level_id) - 0.5f) * 2;
    if (river_dist(x) < 3.2f || mount_depth(x) > -1.2f) continue;
    if (k % 2) prop(PR_LANTERN, x, -1.6f, 0, 0.9f, 0.0f);
    else dressed_fir(x, -3.4f - hash2(k * 3, 7) * 1.5f, 0.26f + 0.06f * hash2(k, 9), hash2(k, 11) * 6.28f);
  }
  for (int k = 0; k * 22.0f < W + 10; k++) {
    float x = 6 + (float)k * 22.0f + (hash2(k, level_id * 3) - 0.5f) * 6, z = -10 - hash2(k * 5, level_id) * 6;
    if (river_dist(x) < 6 || mount_depth(x) > -5) continue;
    prop(k % 2 ? PR_GINGER : PR_CABIN, x, z, (hash2(k, 4) - 0.5f) * 0.6f, k % 2 ? 0.62f : 0.5f, 1.6f);
  }
  /* the woods round the board: thick firs in the north rising up the hills, a few in the south and the margins */
  uint32_t s = 1234u + (uint32_t)level_id * 77u;
  for (int k = 0; k < 900; k++) {
    s = s * 1664525u + 1013904223u;
    float u = (float)(s >> 8) / 16777216.0f;
    s = s * 1664525u + 1013904223u;
    float v = (float)(s >> 8) / 16777216.0f;
    float x = -40 + u * (W + 80), z = -50 + v * 46;
    if (z > -2.5f) continue;
    if (river_dist(x) < 3.2f) continue;
    bool near = z > -16;
    fir_at(x, z, near ? 0.3f + 0.12f * u : 0.32f + 0.14f * v, u * 40, near);
  }
  for (int k = 0; k < 160; k++) {
    s = s * 1664525u + 1013904223u;
    float u = (float)(s >> 8) / 16777216.0f;
    s = s * 1664525u + 1013904223u;
    float v = (float)(s >> 8) / 16777216.0f;
    float x = -40 + u * (W + 80), z = H + 3 + v * 16;
    if (river_dist(x) < 3.2f || mount_depth(x) > -1) continue;
    if (x > -4 && x < W + 4 && z < H + 8) continue;
    fir_at(x, z, 0.22f + 0.1f * u, v * 40, true);
  }
  /* west and east of the board: firs, and on the east the village round the goal */
  for (int r = -1; r <= ROWS; r++)
    for (int k = 0; k < 3; k++) {
      float z = ((float)r + 0.5f) * TILE + (hash2(r, k) - 0.5f) * 2;
      if (r == L->start_r || r == L->start_r - 1 || r == L->start_r + 1) continue;
      fir_at(-6 - (float)k * 5 - hash2(k, r) * 3, z, 0.25f + 0.1f * hash2(r * 3, k), k * 2.1f, true);
    }
  int gr = 0;
  for (int r = 0; r < ROWS; r++)
    if (L->t[r][L->w - 1].terrain == T_GOAL) gr = r;
  prop(PR_CABIN, W + 9, ((float)gr - 1.3f) * TILE, -1.2f, 0.6f, 1.6f);
  prop(PR_GINGER, W + 10, ((float)gr + 1.9f) * TILE, -1.9f, 0.7f, 1.5f);
  prop(PR_LANTERN, W + 3, ((float)gr - 0.4f) * TILE, 0, 0.9f, 0.0f);
  prop(PR_LANTERN, W + 3, ((float)gr + 1.4f) * TILE, 0, 0.9f, 0.0f);
  for (int k = 0; k < 5; k++) fir_at(W + 16 + (float)k * 4.5f, ((float)gr - 2.5f + (float)k * 1.4f) * TILE, 0.28f, (float)k, true);
  /* along the near edge: a fence with gaps, lanterns, presents and candy canes between */
  for (float x = -8; x < W + 8; x += 4.6f) {
    if (river_dist(x) < 3.0f || mount_depth(x) > -1.5f) continue;
    float hh = hash2((int)x, 99);
    if (hh < 0.35f) continue;
    prop(PR_FENCE, x, H + 4.2f, (hh - 0.5f) * 0.1f, 0.9f, 1.6f);
    if (hh > 0.8f) prop(PR_LANTERN, x + 2.3f, H + 4.3f, 0, 0.75f, 0.0f);
    else if (hh > 0.7f) prop(PR_CANE, x + 2.3f, H + 4.4f, hh * 6, 0.55f, 0.0f);
  }
  /* the line the train came in on: the laid track west of the board runs back to the woods (track.c lays it) */
  build_firs();
}

/* the river's water: one surface under the whole land (the land hides it but in the channels) */
static void build_water(void) {
  if (cw_node_valid(water_n)) cw_node_free(water_n), water_n = (cw_node){ 0 };
  if (!n_river) return;
  float W = board_w(), H = (float)ROWS * TILE;
  water_n = cw_node_new("Water3D", "River");
  cw_node_add_child(board_n, water_n);
  float xs = 1e9f, xe = -1e9f;
  for (int k = 0; k < n_river; k++) xs = fminf(xs, (float)river_c[k] * TILE), xe = fmaxf(xe, (float)(river_c[k] + 1) * TILE);
  cw_node3d_set_position(water_n, (t3_vec3){ (xs + xe) * 0.5f, -0.85f, (H - 52 + H + 20) * 0.5f - H * 0.5f + H * 0.5f - 16 });
  cw_node_set(water_n, "size", cw_val_vec2(xe - xs + 2, H + 72));
  cw_node_set(water_n, "subdivisions", cw_val_int(64));
  cw_node_set(water_n, "reflection", cw_val_bool(true));
  cw_node_set(water_n, "refraction", cw_val_bool(false));
  cw_node_set(water_n, "resolution_scale", cw_val_float(0.5f));
  cw_node_set(water_n, "wave_count", cw_val_int(4));
  cw_node_set(water_n, "wave0", vec4v(84, 3.71f, 0.032f, 0.21f));
  cw_node_set(water_n, "wave1", vec4v(113, 1.91f, 0.019f, 0.27f));
  cw_node_set(water_n, "wave2", vec4v(64, 1.29f, 0.011f, 0.18f));
  cw_node_set(water_n, "wave3", vec4v(128, 0.83f, 0.006f, 0.15f));
  cw_node_set(water_n, "flow_direction", cw_val_vec2(0, 1));
  cw_node_set(water_n, "flow_speed", cw_val_float(0.05f));
  cw_node_set(water_n, "color", cw_val_color(0.28f, 0.8f, 0.92f, 1));
  cw_node_set(water_n, "deep_color", cw_val_color(0.018f, 0.205f, 0.32f, 1));
  cw_node_set(water_n, "floor_map_size", cw_val_int(0));
  cw_node_set(water_n, "shore_foam", cw_val_float(0));
  (void)W;
}

void world_build(const sim_level *L, int level) {
  LV = L, level_id = level;
  if (cw_node_valid(board_n)) cw_node_free(board_n);
  board_n = cw_node_new("Node3D", "Board");
  cw_node_add_child(level_n, board_n);
  water_n = (cw_node){ 0 };
  g_props_placed = g_props_floating = 0;
  n_mount = n_river = 0;
  for (int c = 0; c < L->w; c++) {
    int t = L->t[0][c].terrain;
    if (t == T_RIVER && n_river < 8) river_c[n_river++] = c;
    if (t == T_MOUNT) {
      if (n_mount && mount_c1[n_mount - 1] == c - 1) mount_c1[n_mount - 1] = c;
      else if (n_mount < 8) mount_c0[n_mount] = mount_c1[n_mount] = c, n_mount++;
    }
  }
  build_land();
  build_props();
  build_water();
  /* the tunnel mouths: a portal on each face of every mountain, on each row (the track that comes through uses one;
   * the others are old mouths, the land behind them solid) */
  for (int k = 0; k < n_mount; k++)
    for (int r = 0; r < ROWS; r++) {
      t3_vec3 p = tile_pos(mount_c0[k], r);
      t3_vec3 q = tile_pos(mount_c1[k], r);
      (void)p, (void)q;
    }
  world_light(level);
}

/* a portal at each end of a tunnel the kids have laid (track.c asks when a piece goes into a mountain) */

/* the sky and the light of each stop */
typedef struct {
  float tod, sun, sky, hemi, exposure, fog, mie;
  float sky_col[3], ground_col[3], fog_col[3];
  float sat, shade_l, shade_k, warm;
  float shade_col[3];
} stop_light;
static const stop_light LIGHT[LEVELS] = {
  /* Snowy Meadow: a crisp blue morning */
  { 10.2f, 5.6f, 1.5f, 1.4f, 0.92f, 0.0008f, 0.22f, { 0.32f, 0.55f, 1.0f }, { 0.75f, 0.8f, 0.95f }, { 0.66f, 0.8f, 1.0f }, 1.3f, 0.55f, 0.5f, 0.06f, { 0.78f, 0.9f, 1.25f } },
  /* Frozen River: bright noon */
  { 12.4f, 5.6f, 1.5f, 1.42f, 0.93f, 0.0008f, 0.25f, { 0.34f, 0.56f, 1.0f }, { 0.78f, 0.8f, 0.9f }, { 0.7f, 0.82f, 1.0f }, 1.28f, 0.5f, 0.5f, 0.06f, { 0.8f, 0.9f, 1.22f } },
  /* Mountain Pass: afternoon */
  { 14.4f, 5.5f, 1.5f, 1.45f, 0.94f, 0.0009f, 0.3f, { 0.36f, 0.54f, 1.0f }, { 0.8f, 0.76f, 0.74f }, { 0.85f, 0.85f, 0.9f }, 1.32f, 0.5f, 0.5f, 0.1f, { 0.8f, 0.88f, 1.25f } },
  /* Switch Yard: a golden afternoon */
  { 15.9f, 5.6f, 1.6f, 1.6f, 1.05f, 0.0009f, 0.4f, { 0.38f, 0.52f, 1.0f }, { 0.85f, 0.74f, 0.68f }, { 0.95f, 0.85f, 0.75f }, 1.35f, 0.5f, 0.5f, 0.13f, { 0.82f, 0.86f, 1.25f } },
  /* Forest Village: sunset, pink and gold */
  { 16.5f, 7.6f, 2.2f, 1.38f, 1.01f, 0.0009f, 0.8f, { 0.55f, 0.45f, 0.95f }, { 0.95f, 0.66f, 0.62f }, { 1.0f, 0.7f, 0.72f }, 1.45f, 0.55f, 0.6f, 0.2f, { 0.85f, 0.8f, 1.3f } },
  /* North Pole: the last of the sun, a deep rosy sky, every light lit */
  { 16.8f, 8.0f, 2.4f, 1.25f, 0.97f, 0.0011f, 0.95f, { 0.45f, 0.42f, 1.0f }, { 0.85f, 0.6f, 0.7f }, { 0.8f, 0.62f, 0.85f }, 1.5f, 0.6f, 0.65f, 0.22f, { 0.8f, 0.78f, 1.35f } },
};
static const char *GRADE_GLSL =
  "vec3 cw_scene_grade(vec3 c, vec2 uv) {\n"
  "  float l = dot(c, vec3(0.2126, 0.7152, 0.0722));\n"
  "  c = max(mix(vec3(l), c, u_sg0.x), vec3(0.0));\n"
  "  float sh = (1.0 - smoothstep(0.0, u_sg0.y, l)) * u_sg0.z;\n"
  "  c *= mix(vec3(1.0), u_sg1.rgb, sh);\n"
  "  float hi = smoothstep(0.6, 2.0, l) * u_sg0.w;\n"
  "  c *= vec3(1.0 + hi * 0.5, 1.0 + hi * 0.2, 1.0 - hi * 0.3);\n"
  "  return c;\n"
  "}\n";
static const char *GRADE_WGSL =
  "fn cw_scene_grade(c0: vec3f, uv: vec2f) -> vec3f {\n"
  "  var c = c0;\n"
  "  let l = dot(c, vec3f(0.2126, 0.7152, 0.0722));\n"
  "  c = max(mix(vec3f(l), c, u.u_sg0.x), vec3f(0.0));\n"
  "  let sh = (1.0 - smoothstep(0.0, u.u_sg0.y, l)) * u.u_sg0.z;\n"
  "  c = c * mix(vec3f(1.0), u.u_sg1.xyz, sh);\n"
  "  let hi = smoothstep(0.6, 2.0, l) * u.u_sg0.w;\n"
  "  c = c * vec3f(1.0 + hi * 0.5, 1.0 + hi * 0.2, 1.0 - hi * 0.3);\n"
  "  return c;\n"
  "}\n";

void world_light(int level) {
  const stop_light *L = &LIGHT[level < 0 ? 0 : level >= LEVELS ? LEVELS - 1 : level];
  cw_node sky = cw_node_get(level_n, "Sky"), env = cw_node_get(level_n, "Env"), fog = cw_node_get(level_n, "Fog"), post = cw_node_get(level_n, "Post");
  cw_node_set(sky, "time_of_day", cw_val_float(L->tod));
  cw_node_set(sky, "north", cw_val_float(160)); /* the sun over the camera's shoulder, the long shadows across the board */
  cw_node_set(sky, "sun_energy", cw_val_float(L->sun));
  cw_node_set(sky, "sky_energy", cw_val_float(L->sky));
  cw_node_set(sky, "mie", cw_val_float(L->mie));
  cw_node_set(sky, "rayleigh", cw_val_float(1.25f));
  cw_node_set(sky, "ground_color", cw_val_color(0.86f, 0.9f, 0.97f, 1));
  cw_node_set(sky, "sun_disk_intensity", cw_val_float(0.04f));
  cw_node_set(env, "ambient_energy", cw_val_float(0.04f));
  cw_node_set(env, "hemi_energy", cw_val_float(L->hemi));
  cw_node_set(env, "sky_color", cw_val_color(L->sky_col[0], L->sky_col[1], L->sky_col[2], 1));
  cw_node_set(env, "ground_color", cw_val_color(L->ground_col[0], L->ground_col[1], L->ground_col[2], 1));
  cw_node_set(fog, "density", cw_val_float(L->fog));
  cw_node_set(fog, "height_falloff", cw_val_float(0.004f));
  cw_node_set(fog, "base_height", cw_val_float(-600));
  cw_node_set(fog, "use_sky_color", cw_val_bool(false));
  cw_node_set(fog, "color", cw_val_color(L->fog_col[0], L->fog_col[1], L->fog_col[2], 1));
  cw_node_set(fog, "max_opacity", cw_val_float(0.45f));
  cw_node_set(fog, "start_distance", cw_val_float(78)); /* (the board itself is never in the haze: only the woods beyond) */
  cw_node_set(fog, "sky_distance", cw_val_float(0));
  cw_node_set(post, "exposure", cw_val_float(L->exposure));
  cw_pipeline *pl = cw_pipeline_of(cw_scene_app_tree());
  static bool graded;
  if (!graded) graded = true, cw_pipeline_set_scene_grade(pl, GRADE_GLSL, GRADE_WGSL);
  const float g0[4] = { L->sat, L->shade_l, L->shade_k, L->warm }, g1[4] = { L->shade_col[0], L->shade_col[1], L->shade_col[2], 0 };
  cw_pipeline_set_scene_grade_params(pl, g0, g1);
}

static float spin_t;
void world_tick(const sim_game *G, float dt) {
  spin_t += dt;
  const t3_mat4 *m = cw_node3d_global_transform(cw_node_get(level_n, "Sun"));
  if (m) {
    float v[3] = { m->e[8], m->e[9], m->e[10] }, l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-6f) v[0] /= l, v[1] /= l, v[2] /= l, cw_surface_set_global("sparkle", "sun", v, 3);
  }
  { float t = fmodf(spin_t, 600.0f); cw_surface_set_global("sparkle", "time", &t, 1); }
  /* the crates of track: a gentle bob until taken; a taken one shrinks into the track */
  if (!G) return;
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < G->L.w; c++) {
      t3_object *o = crate_o[r][c];
      if (!o) continue;
      if (G->L.t[r][c].taken) {
        float s = o->scale.x - dt * 3;
        if (s <= 0) { o->visible = false; continue; }
        o->scale = (t3_vec3){ s, s, s };
      } else o->visible = true, o->scale = (t3_vec3){ 1, 1, 1 }; /* (a new round on the same stop) */
    }
}
