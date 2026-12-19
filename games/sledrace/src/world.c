/* The hill as drawn: the groomed lane, its berms and the land around it as meshes built from the simulation's own
 * height function (so a sled, a tree and a snowman all stand on the snow that is drawn), the firs, the props, the
 * sky and the sun of each hill. Built once a race, chunked along the course so each view draws only what is near. */
#include "game.h"

#include "cartwheel/surface.h"
#include "cartwheel/noise.h"

static cw_node level_n, hill_n;
static t3_material *m_lane, *m_snow, *m_berm;
static cw_res fir_res;
int32_t g_props_placed, g_props_floating;
float g_podium_y; /* the podium's base (racers.c stands the winners on it) */
static const sim_hill *H;

cw_node world_level(void) { return level_n; }
/* the hill as built is the caller's now (the warm-up keeps Lantern Ridge and Pinewood Run in the tree beside the
 * title's hill until every material of theirs has been drawn): the next world_build leaves it alone */
cw_node world_hill(void) { return hill_n; }
cw_node world_hill_keep(void) {
  cw_node n = hill_n;
  hill_n = (cw_node){ 0 };
  return n;
}
static float foot_ground(float x, float z, float r);
float world_ground(float x, float z) { return sim_ground_height(H, x, z); }

static t3_texture *tex(const char *path, bool srgb) {
  cw_res_texture_set_srgb(path, srgb);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  t3_texture *t = cw_res_texture(r);
  if (!t) cw_error("sledrace: %s did not load", path);
  else t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}

static t3_material *snow_material(const char *c, const char *n, float rough, t3_color tint) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  t3_material_set_map(m, tex(c, true));
  t3_material_set_texture(m, T3_NORMAL_MAP, tex(n, false));
  m->normal_scale = (t3_vec2){ 0.8f, 0.8f };
  m->roughness = rough;
  m->metalness = 0;
  m->color = tint;
  m->vertex_colors = true;
  return m;
}

/* the snow's materials and the firs' model, in WORLD_INIT_PARTS parts (a texture, the material with its other
 * texture, for each of the three; then the firs and the surfaces): a texture's decoding is tens of milliseconds, and a
 * frame under the loading screen should hold no more than one */
void world_init_part(int part) {
  CW_PROFILE_SCOPE("sled.world_init");
  switch (part) {
  case 0:
    level_n = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Level");
    tex("textures/packed_c.png", true); /* (loaded now; the material below takes it from the resource cache) */
    return;
  case 1:
    m_lane = snow_material("textures/packed_c.png", "textures/packed_n.png", 0.62f, (t3_color){ 1.32f, 1.34f, 1.38f });
    m_lane->normal_scale = (t3_vec2){ 1.05f, 1.05f }; /* the groomed grain stands out a little more under the low sun */
    return;
  case 2: tex("textures/drift_c.png", true); return;
  case 3:
    m_berm = snow_material("textures/drift_c.png", "textures/drift_n.png", 0.8f, (t3_color){ 1.08f, 1.1f, 1.12f });
    return;
  case 4: tex("textures/snow_c.png", true); return;
  case 5:
    m_snow = snow_material("textures/snow_c.png", "textures/snow_n.png", 0.85f, (t3_color){ 1.0f, 1.0f, 1.0f });
    return;
  }
  fir_res = cw_res_load("models/trees/fir.glb", CW_RES_GLTF);
  /* the game's two surfaces (shaders/): snow on the boughs, glints in the snow */
  static const cw_surface_param cap[] = { { "amount", CW_SURFACE_FLOAT, 0, { 0.85f } }, { "scale", CW_SURFACE_FLOAT, 0, { 1.3f } } };
  static const cw_surface_param sp[] = { { "amount", CW_SURFACE_FLOAT, 0, { 14 } }, { "density", CW_SURFACE_FLOAT, 0, { 18 } }, { "sun", CW_SURFACE_VEC3, 0, { 0.4f, 0.6f, 0.7f } }, { "time", CW_SURFACE_FLOAT, 0, { 0 } } };
  cw_surface_register(&(cw_surface_desc){ .name = "snowcap", .params = cap, .param_count = 2 });
  cw_surface_register(&(cw_surface_desc){ .name = "sparkle", .params = sp, .param_count = 4 });
  cw_surface_apply(m_lane, "sparkle");
  cw_surface_apply(m_berm, "sparkle");
  cw_surface_apply(m_snow, "sparkle");
  /* the groomed lane glitters: more crystals, brighter, each swelling and fading on its own slow beat */
  cw_surface_set_float(m_lane, "sparkle", "amount", 9);
  cw_surface_set_float(m_lane, "sparkle", "density", 22);
}

/* ── mesh building ─────────────────────────────────────────────────── */

typedef struct {
  float *pos, *nrm, *uv, *col;
  uint32_t *idx;
  int nv, ni, cv, ci;
} mb;
static void mb_reserve(mb *b, int nv, int ni) {
  if (b->nv + nv > b->cv) {
    b->cv = (b->nv + nv) * 2;
    b->pos = cw_realloc(b->pos, sizeof(float) * 3 * b->cv, CW_MEM_GAME);
    b->nrm = cw_realloc(b->nrm, sizeof(float) * 3 * b->cv, CW_MEM_GAME);
    b->uv = cw_realloc(b->uv, sizeof(float) * 2 * b->cv, CW_MEM_GAME);
    b->col = cw_realloc(b->col, sizeof(float) * 3 * b->cv, CW_MEM_GAME);
  }
  if (b->ni + ni > b->ci) {
    b->ci = (b->ni + ni) * 2;
    b->idx = cw_realloc(b->idx, sizeof(uint32_t) * b->ci, CW_MEM_GAME);
  }
}
static int mb_vert(mb *b, float x, float y, float z, float u, float v, float r, float g, float bl) {
  mb_reserve(b, 1, 0);
  int i = b->nv++;
  b->pos[i * 3] = x, b->pos[i * 3 + 1] = y, b->pos[i * 3 + 2] = z;
  b->nrm[i * 3] = 0, b->nrm[i * 3 + 1] = 1, b->nrm[i * 3 + 2] = 0;
  b->uv[i * 2] = u, b->uv[i * 2 + 1] = v;
  b->col[i * 3] = r, b->col[i * 3 + 1] = g, b->col[i * 3 + 2] = bl;
  return i;
}
static void mb_tri(mb *b, int a, int c, int d) {
  mb_reserve(b, 0, 3);
  b->idx[b->ni++] = (uint32_t)a, b->idx[b->ni++] = (uint32_t)c, b->idx[b->ni++] = (uint32_t)d;
}
static void mb_free(mb *b) {
  cw_free(b->pos), cw_free(b->nrm), cw_free(b->uv), cw_free(b->col), cw_free(b->idx);
  memset(b, 0, sizeof *b);
}
/* smooth normals from the triangles */
static void mb_normals(mb *b) {
  memset(b->nrm, 0, sizeof(float) * 3 * b->nv);
  for (int t = 0; t < b->ni; t += 3) {
    int a = (int)b->idx[t], c = (int)b->idx[t + 1], d = (int)b->idx[t + 2];
    float *p0 = &b->pos[a * 3], *p1 = &b->pos[c * 3], *p2 = &b->pos[d * 3];
    float ux = p1[0] - p0[0], uy = p1[1] - p0[1], uz = p1[2] - p0[2], vx = p2[0] - p0[0], vy = p2[1] - p0[1], vz = p2[2] - p0[2];
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    for (int k = 0; k < 3; k++) {
      int q = (int)b->idx[t + k];
      b->nrm[q * 3] += nx, b->nrm[q * 3 + 1] += ny, b->nrm[q * 3 + 2] += nz;
    }
  }
  for (int i = 0; i < b->nv; i++) {
    float *n = &b->nrm[i * 3], l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l > 1e-9f) n[0] /= l, n[1] /= l, n[2] /= l;
    else n[1] = 1;
  }
}
static t3_mesh *mb_mesh(mb *b, t3_material *m, bool normals) {
  for (int k = 0; k < b->ni; k++)
    if (b->idx[k] >= (uint32_t)b->nv) CW_FATAL("sledrace: mesh index %u past its %d vertices", b->idx[k], b->nv);
  if (normals) mb_normals(b);
  t3_geometry *g = t3_geometry_new();
  t3_attribute *a = t3_attribute_new(T3_FLOAT32, b->pos, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, a), t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->nrm, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, a), t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->uv, b->nv, 2);
  t3_geometry_set_attribute(g, T3_ATTR_UV, a), t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->col, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, a), t3_release(a);
  a = t3_attribute_new(T3_UINT32, b->idx, b->ni, 1);
  t3_geometry_set_index(g, a), t3_release(a);
  t3_geometry_compute_bounding_box(g);
  t3_geometry_compute_bounding_sphere(g);
  t3_mesh *mesh = t3_mesh_new(g, m);
  t3_release(g);
  mesh->base.receive_shadow = true;
  mesh->base.cast_shadow = false;
  return mesh;
}
static void add_obj(t3_object *o) {
  t3_object_add(cw_node3d_object(hill_n), o);
  t3_release(o);
}

/* the snow's tint: white in the sun, a cool blue in the hollows and on slopes that face away */
static void snow_tint(float shade, float *r, float *g, float *b) {
  *r = 0.86f + 0.14f * shade, *g = 0.91f + 0.09f * shade, *b = 1.0f;
}

/* the firs by distance: each chunk of instanced firs is drawn only in the views whose camera is near enough (a full
 * fir within 300 m, 230 with three or four views; a light fir within 700 m) */
#define LOD_MAX 2400
static struct { t3_object *o; float x, y, z; int far; } lod[LOD_MAX]; /* far: 0 small props, 1 a light fir, 2 the land, 3 buildings and arches, 4 a fir's shadow proxy, 5 a full fir by the course, 6 the light stand-in for a class 5 chunk past its reach */
static int nlod;
static void lod_add(t3_object *o, float x, float y, float z, int far) {
  if (nlod < LOD_MAX) lod[nlod].o = o, lod[nlod].x = x, lod[nlod].y = y, lod[nlod].z = z, lod[nlod].far = far, nlod++;
}
/* three or four views: each view is a quarter of the screen, so the sun's shadow map is drawn at half the size (the same
 * detail on screen as one full view's). views 0: forget what was set (the warm-up drew with every count) */
static int shadow_views = -1;
void world_lod_shadows(int views) {
  if (views <= 0) { shadow_views = -1; return; }
  int sv = views > 2 ? 2 : 1;
  if (sv != shadow_views) {
    shadow_views = sv;
    cw_node_set(cw_node_get(level_n, "Sun"), "shadow_size", cw_val_int(sv == 2 ? 2048 : 4096));
    /* and they reach 80 m rather than 120 (in a quarter of the screen a shadow past that is a few pixels) */
    cw_node_set(cw_node_get(level_n, "Sun"), "shadow_distance", cw_val_float(sv == 2 ? 80.0f : 120.0f));
  }
}
void world_lod(int views) {
  world_lod_shadows(views < 1 ? 1 : views);
  t3_vec3 cam[4];
  int n = views < 1 ? 1 : views > 4 ? 4 : views;
  for (int v = 0; v < n; v++) cam[v] = cw_node3d_global_position(view_camera(v));
  for (int k = 0; k < nlod; k++) {
    /* the full firs by the course are the frame's biggest cost: with three or four views (each a quarter of the
     * screen, where a fir 50 m off is a few pixels tall) a chunk of them past 50 m is drawn as the light fir instead */
    static const float LIM[7][2] = { { 260, 110 }, { 650, 420 }, { 1200, 650 }, { 520, 220 }, { 150, 70 }, { 300, 50 }, { 650, 420 } };
    float lim = LIM[lod[k].far][n > 2], l2 = lim * lim;
    uint32_t mask = 0;
    if (lod[k].far == 6) { /* within the light firs' reach and past the full ones' */
      float near = LIM[5][n > 2];
      for (int v = 0; v < n; v++) {
        float dx = cam[v].x - lod[k].x, dy = cam[v].y - lod[k].y, dz = cam[v].z - lod[k].z, d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < l2 && d2 >= near * near) mask |= 1u << v;
      }
      lod[k].o->visible = mask != 0, cw_object_set_views(lod[k].o, n == 1 || !mask ? CW_VIEWS_ALL : mask);
      continue;
    }
    /* a fir's shadow proxy (class 4): the sun's shadow maps are drawn from the first view's list, so it is drawn there
     * alone, and only within the shadows' reach */
    for (int v = 0; v < (lod[k].far == 4 ? 1 : n); v++) {
      float dx = cam[v].x - lod[k].x, dy = cam[v].y - lod[k].y, dz = cam[v].z - lod[k].z;
      if (dx * dx + dy * dy + dz * dz < l2) mask |= 1u << v;
    }
    if (n == 1) lod[k].o->visible = mask != 0, cw_object_set_views(lod[k].o, CW_VIEWS_ALL);
    else lod[k].o->visible = mask != 0, cw_object_set_views(lod[k].o, mask ? mask : CW_VIEWS_ALL);
  }
}

/* ── the course: a ribbon along the centreline, the lane, the berms and the land each side out to OUT metres ── */
#define OUT 34.0f
#define RIB_CHUNK 60

static void build_course(void) {
  const sim_hill *h = H;
  /* Continuous wind-packed streaks across mesh chunks. A different seed per hill
   * keeps the same bend on two runs from having identical surface marks. */
  cw_noise wind = cw_noise_default();
  wind.seed += 73 * h->id;
  wind.frequency = 0.16f;
  float start = -PRE_S, end = (float)(h->n - 2) - PRE_S;
  for (float s0 = start; s0 < end; s0 += RIB_CHUNK) {
    float s1 = fminf(s0 + RIB_CHUNK, end);
    mb lane = { 0 }, side = { 0 };
    for (int part = 0; part < 2; part++) {
      mb *b = part == 0 ? &lane : &side;
      /* rows: every metre, every quarter metre around a ramp's lip */
      int rows = 0;
      static float rs[RIB_CHUNK * 4 + 8];
      for (float s = s0; s <= s1 + 1e-3f; s += 1.0f) {
        bool fine = false;
        for (int r = 0; r < h->ramps; r++)
          if (s > h->ramp[r].s - h->ramp[r].len - 1 && s < h->ramp[r].s + 2) fine = true;
        if (fine)
          for (int q = 0; q < 4 && s + q * 0.25f <= s1 + 1e-3f; q++) rs[rows++] = s + q * 0.25f;
        else rs[rows++] = s;
        if (rows > RIB_CHUNK * 4) break;
      }
      int cols = 0, base = b->nv;
      for (int ri = 0; ri < rows; ri++) {
        float s = rs[ri], w = sim_width(h, s), k = sim_lerp_at(h, h->k, s);
        /* the columns */
        float ds[96];
        int n = 0;
        if (part == 0) {
          const int m = 30; /* the same count on every row: the grid below needs it */
          for (int c = 0; c <= m; c++) ds[n++] = -w + 2 * w * (float)c / (float)m;
        } else {
          /* each side: the berm in 0.6 m steps, then the land, out to OUT metres; a placeholder in the middle (the lane) */
          static const float off[] = { 0, 0.6f, 1.2f, 1.8f, 2.4f, 3.0f, 3.6f, 4.5f, 5.5f, 7, 9, 12, 16, 21, 27, 34 };
          int no = (int)(sizeof off / sizeof off[0]);
          for (int c = no - 1; c >= 0; c--) ds[n++] = -(w + off[c]);
          ds[n++] = 0; /* a placeholder for the gap: split below */
          for (int c = 0; c < no; c++) ds[n++] = w + off[c];
        }
        cols = n;
        for (int c = 0; c < n; c++) {
          float d = ds[c], x, z, y;
          if (part == 1 && c == n / 2) d = 0; /* unused middle */
          /* on the inside of a turn the land is squeezed so the ribbon never folds over itself */
          if (part == 1 && fabsf(k) > 1e-4f) {
            float r = 1.0f / fabsf(k), inside = (k > 0) == (d < 0);
            if (inside && fabsf(d) > r * 0.8f) d = (d < 0 ? -1.0f : 1.0f) * r * 0.8f;
          }
          sim_world(h, s, d, &x, &z);
          y = fabsf(d) <= w + BERM ? sim_surface(h, s, d) : sim_ground_height(h, x, z);
          float gust = cw_noise_2d(&wind, d * 2.5f, s * 0.46f);
          float edge = fminf(fabsf(d) / (w + 0.01f), 1);
          float shade = part == 0 ? 1 - 0.4f * edge * edge : fabsf(d) < w + BERM + 1 ? 0.58f : 0.88f;
          float r, g, bl;
          snow_tint(shade, &r, &g, &bl);
          /* Fresh windblown powder over blue compressed ice at the margins. */
          r += gust * 0.085f - 0.28f * (1 - shade);
          g += gust * 0.046f - 0.09f * (1 - shade);
          /* a jump's lip is painted: a blue band across the kicker's last half metre, so it reads from far off */
          for (int q = 0; q < h->ramps && part == 0; q++)
            if (s > h->ramp[q].s - 0.75f && s < h->ramp[q].s && d > h->ramp[q].d0 - 0.2f && d < h->ramp[q].d1 + 0.2f) r = 0.25f, g = 0.5f, bl = 1.0f;
          float u = part == 0 ? d / 3.5f : x / 7.0f, v = part == 0 ? s / 3.5f : z / 7.0f; /* the groomed snow's grain finer on the lane, so it reads under the sled */
          mb_vert(b, x, y, z, u + 0.095f * gust, v + 0.16f * gust, r, g, bl);
        }
      }
      for (int ri = 0; ri + 1 < rows; ri++)
        for (int c = 0; c + 1 < cols; c++) {
          if (part == 1 && (c == cols / 2 - 1 || c == cols / 2)) continue; /* the lane's gap */
          int a = base + ri * cols + c, bb = a + 1, cc = a + cols, dd = cc + 1;
          mb_tri(b, a, bb, cc), mb_tri(b, bb, dd, cc);
        }
    }
    t3_mesh *lm = mb_mesh(&lane, m_lane, true), *sm = mb_mesh(&side, m_berm, true);
    add_obj(&lm->base), add_obj(&sm->base);
    { float cx, cz, sm_ = 0.5f * (s0 + s1); sim_world(h, sm_, 0, &cx, &cz); lod_add(&lm->base, cx, sim_lerp_at(h, h->y, sm_), cz, 2); lod_add(&sm->base, cx, sim_lerp_at(h, h->y, sm_), cz, 2); }
    mb_free(&lane), mb_free(&side);
  }
}

/* ── the lane's trim: a candy-striped kerb painted along each edge of the groomed lane, and the grooves earlier sleds
 * cut down it (pairs of runner tracks along the racing line and either side), so the snow under the camera always has
 * something to read: speed in the stripes rushing past, the line to take in the tracks ── */
static t3_material *m_kerb;
#define KERB_STRIPE 1.6f
static const float KERB_COL[HILLS][2][3] = {
  { { 0.55f, 0.01f, 0.02f }, { 0.92f, 0.91f, 0.89f } }, /* Cocoa Bend: candy-cane red and white */
  { { 0.5f, 0.012f, 0.015f }, { 0.92f, 0.9f, 0.86f } }, /* Pinewood Run: the same, a little warmer */
  { { 0.75f, 0.06f, 0.22f }, { 0.93f, 0.91f, 0.92f } }, /* Lantern Ridge: pink and white */
};
static void build_trim(void) {
  const sim_hill *h = H;
  if (!m_kerb) {
    m_kerb = t3_mesh_standard_material_new(0xffffff);
    m_kerb->vertex_colors = true;
    m_kerb->roughness = 0.42f;
    m_kerb->metalness = 0;
  }
  float start = 4, end = h->len + 12;
  for (float s0 = start; s0 < end; s0 += RIB_CHUNK) {
    float s1 = fminf(s0 + RIB_CHUNK, end);
    mb kb = { 0 }, gb = { 0 };
    /* the kerb: each stripe its own little grid (so its edges stay sharp), across from just inside the lane's edge to a
     * little way up the berm, following the snow (and a ramp's side) a hand above it */
    static const float ACROSS[4] = { -0.85f, -0.3f, 0.2f, 0.6f };
    for (float a = s0; a < s1 - 1e-3f; a += KERB_STRIPE) {
      int stripe = (int)floorf(a / KERB_STRIPE);
      const float *c = KERB_COL[h->id][stripe & 1];
      float b = fminf(a + KERB_STRIPE, s1);
      for (int side = -1; side <= 1; side += 2) {
        /* not where a jump's kicker runs out to this edge (the kerb would stand up as a wall on its side) */
        bool on_ramp = false;
        for (int q = 0; q < h->ramps; q++)
          if (b > h->ramp[q].s - h->ramp[q].len - 0.5f && a < h->ramp[q].s + 0.5f && (side < 0 ? h->ramp[q].d0 < -sim_width(h, a) + 2 : h->ramp[q].d1 > sim_width(h, a) - 2)) on_ramp = true;
        if (on_ramp) continue;
        int base = kb.nv;
        for (int ri = 0; ri <= 4; ri++) {
          float s = a + (b - a) * (float)ri / 4.0f, w = sim_width(h, s);
          for (int ci = 0; ci < 4; ci++) {
            float d = (float)side * (w + ACROSS[ci]), x, z;
            sim_world(h, s, d, &x, &z);
            float shade = ci == 0 || ci == 3 ? 0.86f : 1.0f; /* rounded edges a touch darker */
            mb_vert(&kb, x, sim_surface(h, s, d) + 0.03f, z, 0, 0, c[0] * shade, c[1] * shade, c[2] * shade);
          }
        }
        for (int ri = 0; ri < 4; ri++)
          for (int ci = 0; ci < 3; ci++) {
            int q = base + ri * 4 + ci, q1 = q + 1, q4 = q + 4, q5 = q + 5;
            if (side > 0) mb_tri(&kb, q, q1, q4), mb_tri(&kb, q1, q5, q4);
            else mb_tri(&kb, q, q4, q1), mb_tri(&kb, q1, q4, q5);
          }
      }
    }
    /* the grooves: pairs of runner tracks 0.5 m apart, a shade of blue cut into the groomed snow */
    static const float OFF[3] = { 0, 2.8f, -3.3f };
    for (int t = 0; t < 3; t++)
      for (int run = -1; run <= 1; run += 2) {
        int base = gb.nv, rows = 0;
        for (float s = s0; s <= s1 + 1e-3f; s += 1.0f, rows++) {
          float w = sim_width(h, s), line = sim_lerp_at(h, h->line, s) * (t == 0 ? 1.0f : 0.6f);
          float dc = fmaxf(-w + 1.0f, fminf(w - 1.0f, line + OFF[t] + 0.6f * cw_sin(s * 0.021f + (float)t * 2.0f))) + (float)run * 0.25f;
          for (int e = 0; e < 2; e++) {
            float d = dc + (e ? 0.05f : -0.05f), x, z;
            sim_world(h, s, d, &x, &z);
            float k = t == 0 ? 0.62f : 0.7f;
            mb_vert(&gb, x, sim_surface(h, s, d) + 0.012f, z, d / 6.0f, s / 6.0f, 0.66f * k + 0.1f, 0.76f * k + 0.1f, 1.0f * k + 0.12f);
          }
        }
        for (int ri = 0; ri + 1 < rows; ri++) {
          int q = base + ri * 2;
          mb_tri(&gb, q, q + 1, q + 2), mb_tri(&gb, q + 1, q + 3, q + 2);
        }
      }
    float cx, cz, sm_ = 0.5f * (s0 + s1), cy = sim_lerp_at(h, h->y, sm_);
    sim_world(h, sm_, 0, &cx, &cz);
    if (kb.nv) {
      t3_mesh *m = mb_mesh(&kb, m_kerb, true);
      add_obj(&m->base);
      lod_add(&m->base, cx, cy, cz, 0);
    }
    if (gb.nv) {
      t3_mesh *m = mb_mesh(&gb, m_lane, false);
      add_obj(&m->base);
      lod_add(&m->base, cx, cy, cz, 0);
    }
    mb_free(&kb), mb_free(&gb);
  }
}

/* ── the land beyond: a grid over the hill's bounds, cells near the course dropped (the ribbon covers them) ── */
#define CELL 3.0f
#define LAND_CHUNK 24
static void build_land(void) {
  const sim_hill *h = H;
  float x0 = h->minx - 150, x1 = h->maxx + 150, z0 = h->minz - 120, z1 = h->maxz + 160;
  int nx = (int)((x1 - x0) / CELL), nz = (int)((z1 - z0) / CELL);
  /* the height and the distance to the course at each grid point */
  float *gy = cw_alloc(sizeof(float) * (nx + 1) * (nz + 1), CW_MEM_GAME);
  float *gd = cw_alloc(sizeof(float) * (nx + 1) * (nz + 1), CW_MEM_GAME);
  for (int j = 0; j <= nz; j++)
    for (int i = 0; i <= nx; i++) {
      float x = x0 + i * CELL, z = z0 + j * CELL, s, d;
      sim_nearest(h, x, z, &s, &d);
      float w = sim_width(h, s);
      gd[j * (nx + 1) + i] = fabsf(d) - w - BERM;
      gy[j * (nx + 1) + i] = sim_ground_height(h, x, z);
      /* under the ribbon: tucked down out of sight */
      if (fabsf(d) - w - BERM < 29 && s > -PRE_S + 1 && s < (float)(h->n - 3) - PRE_S) gy[j * (nx + 1) + i] -= 1.2f;
    }
  for (int cj = 0; cj < nz; cj += LAND_CHUNK)
    for (int ci = 0; ci < nx; ci += LAND_CHUNK) {
      mb b = { 0 };
      int ej = cj + LAND_CHUNK > nz ? nz : cj + LAND_CHUNK, ei = ci + LAND_CHUNK > nx ? nx : ci + LAND_CHUNK;
      int w = ei - ci + 1;
      bool any = false;
      for (int j = cj; j <= ej; j++)
        for (int i = ci; i <= ei; i++) {
          float x = x0 + i * CELL, z = z0 + j * CELL, y = gy[j * (nx + 1) + i];
          float dd = gd[j * (nx + 1) + i], shade = 0.92f + 0.08f * fminf(1, dd / 80);
          float r, g, bl;
          snow_tint(shade, &r, &g, &bl);
          mb_vert(&b, x, y, z, x / 7.0f, z / 7.0f, r, g, bl);
        }
      for (int j = cj; j < ej; j++)
        for (int i = ci; i < ei; i++) {
          /* a cell wholly within the ribbon is left out */
          float m = fminf(fminf(gd[j * (nx + 1) + i], gd[j * (nx + 1) + i + 1]), fminf(gd[(j + 1) * (nx + 1) + i], gd[(j + 1) * (nx + 1) + i + 1]));
          float mx = fmaxf(fmaxf(gd[j * (nx + 1) + i], gd[j * (nx + 1) + i + 1]), fmaxf(gd[(j + 1) * (nx + 1) + i], gd[(j + 1) * (nx + 1) + i + 1]));
          (void)m;
          if (mx < 24) continue;
          int a = (j - cj) * w + (i - ci), bb = a + 1, cc = a + w, dd = cc + 1;
          mb_tri(&b, a, cc, bb), mb_tri(&b, bb, cc, dd);
          any = true;
        }
      if (any) {
        t3_mesh *lm = mb_mesh(&b, m_snow, true);
        add_obj(&lm->base);
        float mx = x0 + (ci + LAND_CHUNK / 2) * CELL, mz = z0 + (cj + LAND_CHUNK / 2) * CELL;
        lod_add(&lm->base, mx, gy[((cj + ej) / 2) * (nx + 1) + (ci + ei) / 2], mz, 2);
      }
      mb_free(&b);
    }
  cw_free(gy), cw_free(gd);
}

/* ── the firs: instanced, chunked along the hill; never on the course, thicker away from it ── */
typedef struct { t3_geometry *g; t3_material *m; } part;
static int gltf_parts(cw_res res, part *out, int cap) {
  t3_object *o = cw_gltf_instantiate(res);
  if (!o) return 0;
  int n = 0;
  t3_object *stack[64];
  int sp = 0;
  stack[sp++] = o;
  while (sp) {
    t3_object *c = stack[--sp];
    if ((c->type == T3_MESH) && n < cap) {
      t3_mesh *m = (t3_mesh *)c;
      out[n].g = m->geometry, out[n].m = m->materials[0];
      t3_retain(out[n].g), t3_retain(out[n].m);
      n++;
    }
    for (int k = 0; k < c->child_count && sp < 64; k++) stack[sp++] = c->children[k];
  }
  t3_release(o);
  return n;
}

/* the firs' needles a deeper blue-green (the grade's saturation turned the olive of the textures yellow) */
static void fir_tint(t3_material *m) {
  if (m && m->name && (!strcmp(m->name, "leaves") || !strcmp(m->name, "needles"))) m->color = (t3_color){ 0.72f, 0.92f, 0.84f };
}
/* the firs' shadows: a full fir's needle cards are costly to draw into the sun's shadow maps (a fir's every card,
 * for each cascade), so the full firs cast none and the light fir (fir_lo, a quarter of the triangles, solid) casts
 * in their place, drawn into the shadow maps only: in the views it writes no colour and no depth */
static t3_material *m_proxy;
static part proxy_parts[4];
static int n_proxy = -1;
static void shadow_proxy(const t3_mat4 *mats, int n, float cx, float cy, float cz) {
  if (n_proxy < 0) n_proxy = gltf_parts(cw_res_load("models/props/fir_lo.glb", CW_RES_GLTF), proxy_parts, 4);
  if (!m_proxy) {
    m_proxy = t3_mesh_basic_material_new(0xffffff);
    m_proxy->color_write = false, m_proxy->depth_write = false;
  }
  for (int p = 0; p < n_proxy; p++) {
    if (proxy_parts[p].m->name && !strcmp(proxy_parts[p].m->name, "snow")) continue; /* the needles and the trunk are the shape */
    t3_instanced_mesh *im = t3_instanced_mesh_new(proxy_parts[p].g, m_proxy, n);
    for (int i = 0; i < n; i++) t3_instanced_mesh_set_matrix_at(im, i, &mats[i]);
    im->mesh.base.cast_shadow = true, im->mesh.base.receive_shadow = false;
    add_obj((t3_object *)im);
    lod_add((t3_object *)im, cx, cy, cz, 4);
  }
}
static void build_trees(void) {
  const sim_hill *h = H;
  part parts[4];
  int np = gltf_parts(fir_res, parts, 4);
  if (!np) { cw_error("sledrace: models/trees/fir.glb has no meshes"); return; }
  for (int p = 0; p < np; p++) {
    cw_surface_apply(parts[p].m, "snowcap");
    if (parts[p].m->name && !strcmp(parts[p].m->name, "bark")) cw_surface_set_float(parts[p].m, "snowcap", "amount", 0.5f);
    fir_tint(parts[p].m);
  }
  cw_rng rng;
  cw_rng_seed(&rng, 991 + (uint64_t)h->id * 31);
  /* far away: the light fir (models/props/fir_lo.glb) */
  part lo[4];
  int nlo = gltf_parts(cw_res_load("models/props/fir_lo.glb", CW_RES_GLTF), lo, 4);
  for (int p = 0; p < nlo; p++) fir_tint(lo[p].m);
  enum { CH = 80, MAXT = 900 };
  static t3_mat4 mats[MAXT], far[MAXT];
  /* scatter in chunks of the course, both sides; density by hill (Pinewood is a forest) */
  float dens = h->id == 1 ? 1.0f : h->id == 2 ? 0.7f : 0.45f;
  for (float s0 = -PRE_S; s0 < h->len + RUNOUT; s0 += CH) {
    int n = 0, nf = 0;
    int want = (int)(150 * dens);
    for (int t = 0; t < want * 3 && n + nf < want && n < MAXT && nf < MAXT; t++) {
      float s = s0 + cw_rng_range(&rng, 0, CH);
      float side = cw_rng_int(&rng, 0, 1) ? 1.0f : -1.0f;
      float w = sim_width(h, s);
      float off = w + BERM + 3.0f + cw_rng_float(&rng) * cw_rng_float(&rng) * 150.0f;
      bool is_far = off > w + BERM + 14; /* full firs only along the course; the light ones behind them */
      float d = side * off, x, z;
      sim_world(h, s, d, &x, &z);
      /* not where the course comes back near: the nearest course place must be this one's side */
      float ns, nd;
      sim_nearest(h, x, z, &ns, &nd);
      if (fabsf(nd) < sim_width(h, ns) + BERM + 2.5f) continue;
      /* clumps: thin out between them */
      float clump = cw_sin(x * 0.045f + (float)h->id) * cw_sin(z * 0.037f) * 0.5f + 0.5f;
      if (cw_rng_float(&rng) > 0.35f + 0.65f * clump) continue;
      float y = sim_ground_height(h, x, z) - 0.25f; /* the trunk sunk a hand into the snow */
      float sc = cw_rng_range(&rng, 0.55f, 1.05f), rot = cw_rng_range(&rng, 0, 6.2831853f);
      float cs = cw_cos(rot), sn = cw_sin(rot);
      t3_mat4 *m = is_far ? &far[nf++] : &mats[n++];
      memset(m, 0, sizeof *m);
      m->e[0] = cs * sc, m->e[2] = -sn * sc, m->e[5] = sc, m->e[8] = sn * sc, m->e[10] = cs * sc;
      m->e[12] = x, m->e[13] = y, m->e[14] = z, m->e[15] = 1;
      g_props_placed++;
    }
    for (int p = 0; p < np && n; p++) {
      t3_instanced_mesh *im = t3_instanced_mesh_new(parts[p].g, parts[p].m, n);
      for (int i = 0; i < n; i++) t3_instanced_mesh_set_matrix_at(im, i, &mats[i]);
      im->mesh.base.cast_shadow = false; /* the proxy below casts */
      im->mesh.base.receive_shadow = true;
      add_obj((t3_object *)im);
      { float cx, cz; sim_world(h, s0 + CH / 2, 0, &cx, &cz); lod_add((t3_object *)im, cx, sim_lerp_at(h, h->y, s0 + CH / 2), cz, 5); }
    }
    if (n) { float cx, cz; sim_world(h, s0 + CH / 2, 0, &cx, &cz); shadow_proxy(mats, n, cx, sim_lerp_at(h, h->y, s0 + CH / 2), cz); }
    /* the same firs as light ones, for when the full ones are past their reach */
    for (int p = 0; p < nlo && n; p++) {
      t3_instanced_mesh *im = t3_instanced_mesh_new(lo[p].g, lo[p].m, n);
      for (int i = 0; i < n; i++) t3_instanced_mesh_set_matrix_at(im, i, &mats[i]);
      im->mesh.base.cast_shadow = false;
      im->mesh.base.receive_shadow = true;
      add_obj((t3_object *)im);
      { float cx, cz; sim_world(h, s0 + CH / 2, 0, &cx, &cz); lod_add((t3_object *)im, cx, sim_lerp_at(h, h->y, s0 + CH / 2), cz, 6); }
    }
    for (int p = 0; p < nlo && nf; p++) {
      t3_instanced_mesh *im = t3_instanced_mesh_new(lo[p].g, lo[p].m, nf);
      for (int i = 0; i < nf; i++) t3_instanced_mesh_set_matrix_at(im, i, &far[i]);
      im->mesh.base.cast_shadow = false;
      im->mesh.base.receive_shadow = true;
      add_obj((t3_object *)im);
      { float cx, cz; sim_world(h, s0 + CH / 2, 0, &cx, &cz); lod_add((t3_object *)im, cx, sim_lerp_at(h, h->y, s0 + CH / 2), cz, 1); }
    }
  }
  for (int p = 0; p < np; p++) t3_release(parts[p].g), t3_release(parts[p].m);
  for (int p = 0; p < nlo; p++) t3_release(lo[p].g), t3_release(lo[p].m);
}

/* ── props: glb models placed on the snow (by sim_ground_height at their footprint, so none floats) ── */
enum { P_SNOWMAN, P_PRESENT_A, P_PRESENT_B, P_PRESENT_C, P_CANE, P_ARCH_START, P_ARCH_FINISH, P_CABIN, P_LANTERN, P_FENCE, P_TREE_DRESS, P_PODIUM, P_FLAG,
  P_FIR, P_FIR_DRESS, P_ARCH_LIGHTS, P_ARCH_LANTERNS, P_GINGER, P_CROWD, P_TROPHY, P_BUNTING, P_COUNT };
static const char *const PROP_FILE[P_COUNT] = { "models/props/snowman.glb", "models/props/present_a.glb", "models/props/present_b.glb", "models/props/present_c.glb",
  "models/props/candycane.glb", "models/props/arch_start.glb", "models/props/arch_finish.glb", "models/props/cabin.glb", "models/props/lantern.glb",
  "models/props/fence.glb", "models/props/tree_dress.glb", "models/props/podium.glb", "models/props/ramp_flag.glb",
  "models/trees/fir.glb", "models/props/fir_dress.glb", "models/props/arch_lights.glb", "models/props/arch_lanterns.glb", "models/props/gingerbread.glb",
  "models/props/crowd_kid.glb", "models/props/trophy.glb", "models/props/bunting.glb" };
/* instanced props: whether each casts a shadow (small ones do not: their shadow is a few pixels for a whole draw of the
 * shadow map), and how far each is drawn (the lod table's class) */
static const bool PROP_CAST[P_COUNT] = { [P_CABIN] = true, [P_FIR] = true, [P_ARCH_LIGHTS] = true, [P_ARCH_LANTERNS] = true, [P_GINGER] = true };
static const uint8_t PROP_FAR[P_COUNT] = { [P_CABIN] = 3, [P_ARCH_LIGHTS] = 3, [P_ARCH_LANTERNS] = 3, [P_GINGER] = 3, [P_FIR] = 0, [P_FIR_DRESS] = 0 };
static cw_res prop_res[P_COUNT];
static t3_object *present_o[PRESENT_MAX], *snowman_o[SNOWMAN_MAX];
static float present_y[PRESENT_MAX];
static bool lift_ctl;
/* SLED_PERF (a test switch for frame time work): leave parts of the dressing out, by bits: 1 the lane's posts, strings,
 * crowds and snowmen; 2 the arches; 4 the kerbs and tracks; 8 the firs */
static int perf_off(void) { const char *e = cw_test_env("SLED_PERF"); return e ? atoi(e) : 0; }

static void tint(t3_object *o, uint32_t color) {
  if (o->type == T3_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    for (int k = 0; k < m->material_count; k++) {
      t3_material *old = m->materials[k];
      if (!old || !old->name || strcmp(old->name, "paint")) continue;
      t3_material *c = t3_material_clone(old);
      c->color = t3_color_hex(color);
      m->materials[k] = c;
      t3_release(old);
    }
  }
  for (int k = 0; k < o->child_count; k++) tint(o->children[k], color);
}
static void shadow_all(t3_object *o, bool cast) {
  o->cast_shadow = cast, o->receive_shadow = true;
  for (int k = 0; k < o->child_count; k++) shadow_all(o->children[k], cast);
}

/* a model at (x, z) turned yaw: its base at the lowest snow under a footprint of radius r, sunk by sink */
static t3_object *place(int p, float x, float z, float yaw, float scale, float r, float sink) {
  if (!prop_res[p].id) prop_res[p] = cw_res_load(PROP_FILE[p], CW_RES_GLTF);
  t3_object *o = cw_gltf_instantiate(prop_res[p]);
  if (!o) { cw_error("sledrace: %s did not load", PROP_FILE[p]); return NULL; }
  float y = world_ground(x, z);
  for (int k = 0; k < 8 && r > 0; k++) {
    float a = (float)k * 0.785398f, gy = world_ground(x + r * cw_cos(a), z + r * cw_sin(a));
    if (gy < y) y = gy;
  }
  y -= sink;
  if (lift_ctl) y += 0.6f; /* the grounding check's control: everything lifted */
  t3_object_set_position(o, x, y, z);
  t3_object_set_rotation(o, 0, yaw, 0);
  o->scale = (t3_vec3){ scale, scale, scale };
  shadow_all(o, true);
  add_obj(o); /* the hill holds it */
  g_props_placed++;
  /* a base higher than the snow under its middle floats */
  if (y > world_ground(x, z) + 0.05f) g_props_floating++;
  return o;
}
static float heading_at(float s) {
  int i = sim_sample(H, s);
  return cw_atan2(H->tx[i], H->tz[i]);
}
static void place_s(int p, float s, float d, float yaw_off, float scale, float r, float sink) {
  float x, z;
  sim_world(H, s, d, &x, &z);
  place(p, x, z, heading_at(s) + yaw_off, scale, r, sink);
}

static t3_material *m_bulb[4];

/* ── instanced props: every repeated prop (firs by the course, their dress, arches, lanterns, fences, cabins, the crowd)
 * goes into a list, then into one instanced mesh per part per stretch of the course, drawn only in the views near
 * it: a few hundred draws become a few dozen ── */
typedef struct { int16_t prop; float s, x, y, z, yaw, sx, sy, sz; uint32_t col[3]; } binst;
#define BINST_MAX 4000
static binst *BL;
static int nbl;
#define BATCH_CH 120.0f
static float foot_ground(float x, float z, float r) {
  float y = world_ground(x, z);
  for (int k = 0; k < 8 && r > 0; k++) {
    float a = (float)k * 0.785398f, gy = world_ground(x + r * cw_cos(a), z + r * cw_sin(a));
    if (gy < y) y = gy;
  }
  return y;
}
static binst *batch_push(int p, float s, float x, float y, float z, float yaw, float sx, float sy, float sz) {
  if (!BL) BL = cw_alloc(sizeof(binst) * BINST_MAX, CW_MEM_GAME);
  if (nbl >= BINST_MAX) { cw_error("sledrace: more than %d instanced props", BINST_MAX); return NULL; }
  binst *b = &BL[nbl++];
  *b = (binst){ .prop = (int16_t)p, .s = s, .x = x, .y = y, .z = z, .yaw = yaw, .sx = sx, .sy = sy, .sz = sz };
  g_props_placed++;
  return b;
}
/* a prop at (x, z): its base at the lowest snow under a footprint of radius r, sunk by sink (as place) */
static binst *batch_at(int p, float s, float x, float z, float yaw, float sc, float r, float sink) {
  float y = foot_ground(x, z, r) - sink;
  if (lift_ctl) y += 0.6f;
  if (y > world_ground(x, z) + 0.05f) g_props_floating++;
  return batch_push(p, s, x, y, z, yaw, sc, sc, sc);
}
static binst *batch_s(int p, float s, float d, float yaw_off, float sc, float r, float sink) {
  float x, z;
  sim_world(H, s, d, &x, &z);
  return batch_at(p, s, x, z, heading_at(s) + yaw_off, sc, r, sink);
}
/* an arch over the course at s: its two posts just past the berms' crests either side (out of every sled's reach; the
 * model is 20 m between posts, stretched across), its base at the lower post's snow */
static void arch_over(int p, float s) {
  float w = sim_width(H, s), half = w + BERM + 0.35f, xl, zl, xr, zr, x, z;
  sim_world(H, s, -half, &xl, &zl), sim_world(H, s, half, &xr, &zr), sim_world(H, s, 0, &x, &z);
  float gl = foot_ground(xl, zl, 0.25f), gr = foot_ground(xr, zr, 0.25f), y = fminf(gl, gr) - 0.35f;
  if (lift_ctl) y += 0.6f;
  if (y > fminf(world_ground(xl, zl), world_ground(xr, zr)) + 0.05f) g_props_floating++;
  float k = half / 10.0f;
  batch_push(p, s, x, y, z, heading_at(s), k, 1.0f + 0.15f * (k - 1), 1.0f);
}
static int gltf_parts(cw_res res, part *out, int cap);
/* the crowd hops (world_tick): each of its instanced meshes and the matrices it was placed with */
#define CROWD_IM 48
static struct { t3_instanced_mesh *im; t3_mat4 *base; int n; } crowd_im[CROWD_IM];
static int n_crowd_im;
static void batch_flush(void) {
  float smin = 1e9f, smax = -1e9f;
  for (int i = 0; i < nbl; i++) smin = fminf(smin, BL[i].s), smax = fmaxf(smax, BL[i].s);
  static t3_mat4 mats[BINST_MAX];
  static int idx[BINST_MAX];
  for (int p = 0; p < P_COUNT; p++) {
    part parts[16];
    int np = -1;
    for (float c0 = smin; c0 <= smax; c0 += BATCH_CH) {
      int n = 0;
      float cs = 0;
      for (int i = 0; i < nbl; i++)
        if (BL[i].prop == p && BL[i].s >= c0 && BL[i].s < c0 + BATCH_CH) idx[n++] = i, cs += BL[i].s;
      if (!n) continue;
      if (np < 0) {
        if (!prop_res[p].id) prop_res[p] = cw_res_load(PROP_FILE[p], CW_RES_GLTF);
        np = gltf_parts(prop_res[p], parts, 16);
        if (!np) { cw_error("sledrace: %s has no meshes", PROP_FILE[p]); break; }
        if (p == P_FIR)
          for (int q = 0; q < np; q++) {
            cw_surface_apply(parts[q].m, "snowcap");
            if (parts[q].m->name && !strcmp(parts[q].m->name, "bark")) cw_surface_set_float(parts[q].m, "snowcap", "amount", 0.5f);
            fir_tint(parts[q].m);
          }
      }
      for (int k = 0; k < n; k++) {
        const binst *b = &BL[idx[k]];
        float c = cw_cos(b->yaw), sn = cw_sin(b->yaw);
        t3_mat4 *m = &mats[k];
        memset(m, 0, sizeof *m);
        m->e[0] = c * b->sx, m->e[2] = -sn * b->sx, m->e[5] = b->sy, m->e[8] = sn * b->sz, m->e[10] = c * b->sz;
        m->e[12] = b->x, m->e[13] = b->y, m->e[14] = b->z, m->e[15] = 1;
      }
      for (int q = 0; q < np; q++) {
        t3_instanced_mesh *im = t3_instanced_mesh_new(parts[q].g, parts[q].m, n);
        const char *mn = parts[q].m->name ? parts[q].m->name : "";
        int ci = !strcmp(mn, "paint") ? 0 : !strcmp(mn, "hat") ? 1 : !strcmp(mn, "skin") ? 2 : -1;
        for (int k = 0; k < n; k++) {
          t3_instanced_mesh_set_matrix_at(im, k, &mats[k]);
          if (ci >= 0) {
            uint32_t col = BL[idx[k]].col[ci];
            t3_instanced_mesh_set_color_at(im, k, col ? t3_color_hex(col) : (t3_color){ 1, 1, 1 });
          }
        }
        im->mesh.base.cast_shadow = PROP_CAST[p] && p != P_FIR; /* a fir casts through its proxy */
        if (p == P_CROWD && n_crowd_im < CROWD_IM) {
          t3_mat4 *b = cw_alloc(sizeof(t3_mat4) * (size_t)n, CW_MEM_GAME);
          memcpy(b, mats, sizeof(t3_mat4) * (size_t)n);
          crowd_im[n_crowd_im].im = im, crowd_im[n_crowd_im].base = b, crowd_im[n_crowd_im].n = n, n_crowd_im++;
        }
        im->mesh.base.receive_shadow = true;
        add_obj((t3_object *)im);
        float sm = cs / (float)n, cx, cz;
        sim_world(H, sm, 0, &cx, &cz);
        lod_add((t3_object *)im, cx, sim_lerp_at(H, H->y, sm), cz, PROP_FAR[p]);
      }
      if (p == P_FIR) { float sm = cs / (float)n, cx, cz; sim_world(H, sm, 0, &cx, &cz); shadow_proxy(mats, n, cx, sim_lerp_at(H, H->y, sm), cz); }
    }
    for (int q = 0; q < (np > 0 ? np : 0); q++) t3_release(parts[q].g), t3_release(parts[q].m);
  }
  nbl = 0;
}

/* is s clear of the jumps (the run in, the lip and the landing)? */
static bool clear_of_ramps(float s, float before, float after) {
  for (int r = 0; r < H->ramps; r++) {
    float u = s - H->ramp[r].s;
    if (u > -H->ramp[r].len - before && u < after) return false;
  }
  return true;
}

/* the colours of each hill: Cocoa Bend red, white and green; Pinewood Run red, gold and green; Lantern Ridge pink,
 * gold and violet */
static const uint32_t PAPER[HILLS][6] = {
  { 0xe0202c, 0xf4f0ea, 0x1f9a48, 0x2b6fe8, 0xe0202c, 0x1f9a48 },
  { 0xd8202c, 0xf0b020, 0x1f8a40, 0xe86a20, 0xb01828, 0xf0b020 },
  { 0xf05a9a, 0xf5c21b, 0x9a40d0, 0x40c8d8, 0xf05a9a, 0xff8a50 },
};
static const uint32_t COATS[] = { 0xe33b2e, 0x2b6fe8, 0x2fb350, 0xf5c21b, 0x8a4ad0, 0xf08c1e, 0xf05a9a, 0x30c0d0 };
static const uint32_t HATS[] = { 0xf4f0ea, 0xe0202c, 0x1f9a48, 0xf5c21b, 0x2b6fe8, 0xf05a9a };
static const uint32_t SKINS[] = { 0xf3c9a6, 0xe0a882, 0xb87a52, 0x8a5636, 0x6a4028, 0xf6d6bc };

/* ── the lane's own dressing, where a racer's camera sees it every second: posts on the berms' crests either side
 * (candy canes and lamp posts), strings of coloured bulbs and bunting swagged between them, arches over the lane every
 * forty metres or so, little crowds of cheering kids and snowmen just past the posts, piles of presents at their feet ── */
#define POST_STEP 12.0f
#define POST_OUT 0.45f /* past the berm's crest: beyond where any sled can ride (sim.c holds a sled to w + BERM - 0.6) */
static float post_d(float s) { return sim_width(H, s) + BERM + POST_OUT; }
/* is a place beside the lane at s really beside this part of the course (not on another part looping back near)? */
static bool beside_here(float s, float x, float z, float margin) {
  float ns, nd;
  sim_nearest(H, x, z, &ns, &nd);
  return fabsf(ns - s) < 25 || fabsf(nd) > sim_width(H, ns) + BERM + margin;
}
/* a string of bulbs and (on some spans) a swag of bunting between two post tops a and b */
static void swag(mb *bulbs, mb *flags, const float a[3], const float b[3], float sag, int k, bool bunting, const uint32_t *paper) {
  int n = 14;
  /* the wire: a thin dark green strip, so the bulbs hang from something */
  {
    float px = 0, py = 0, pz = 0;
    for (int q = 0; q <= 28; q++) {
      float t = (float)q / 28.0f, x = a[0] + (b[0] - a[0]) * t, z = a[2] + (b[2] - a[2]) * t, y = a[1] + (b[1] - a[1]) * t - sag * 4 * t * (1 - t);
      if (q) {
        int v0 = mb_vert(flags, px, py + 0.018f, pz, 0, 0, 0.02f, 0.06f, 0.03f), v1 = mb_vert(flags, x, y + 0.018f, z, 0, 0, 0.02f, 0.06f, 0.03f);
        int v2 = mb_vert(flags, px, py - 0.018f, pz, 0, 0, 0.02f, 0.06f, 0.03f), v3 = mb_vert(flags, x, y - 0.018f, z, 0, 0, 0.02f, 0.06f, 0.03f);
        mb_tri(flags, v0, v1, v2), mb_tri(flags, v1, v3, v2), mb_tri(flags, v0, v2, v1), mb_tri(flags, v1, v2, v3);
      }
      px = x, py = y, pz = z;
    }
  }
  for (int q = 1; q < n; q++) {
    float t = (float)q / (float)n, x = a[0] + (b[0] - a[0]) * t, z = a[2] + (b[2] - a[2]) * t;
    float y = a[1] + (b[1] - a[1]) * t - sag * 4 * t * (1 - t);
    mb *m = &bulbs[(q + k) % 4];
    /* a bulb: a rounded drop of six sides on a short cap, hanging under the wire, big enough to read from a sled 30 m
     * away */
    float r = 0.07f;
    static const float RING[3][2] = { { -0.25f, 0.75f }, { -1.1f, 1.0f }, { -1.9f, 0.62f } }; /* (height in r, radius in r) */
    int top = mb_vert(m, x, y - 0.02f, z, 0, 0, 1, 1, 1), bot = mb_vert(m, x, y - r * 2.6f, z, 0, 0, 1, 1, 1), ring[3][6];
    for (int g = 0; g < 3; g++)
      for (int e = 0; e < 6; e++) {
        float ang = (float)e * 1.0471976f;
        ring[g][e] = mb_vert(m, x + cw_cos(ang) * r * RING[g][1], y + r * RING[g][0], z + cw_sin(ang) * r * RING[g][1], 0, 0, 1, 1, 1);
      }
    for (int e = 0; e < 6; e++) {
      int f = (e + 1) % 6;
      mb_tri(m, top, ring[0][f], ring[0][e]);
      for (int g = 0; g < 2; g++) mb_tri(m, ring[g][e], ring[g][f], ring[g + 1][e]), mb_tri(m, ring[g][f], ring[g + 1][f], ring[g + 1][e]);
      mb_tri(m, bot, ring[2][e], ring[2][f]);
    }
  }
  if (!bunting) return;
  /* bunting: pennants hanging from a lower swag, both faces */
  int nf = 11;
  float dx = (b[0] - a[0]) / (float)nf, dz = (b[2] - a[2]) / (float)nf;
  for (int q = 0; q < nf; q++) {
    float t0 = ((float)q + 0.12f) / (float)nf, t1 = ((float)q + 0.88f) / (float)nf, tm = 0.5f * (t0 + t1);
    float x0 = a[0] + (b[0] - a[0]) * t0, z0 = a[2] + (b[2] - a[2]) * t0, x1 = a[0] + (b[0] - a[0]) * t1, z1 = a[2] + (b[2] - a[2]) * t1;
    float y0 = a[1] + (b[1] - a[1]) * t0 - 0.35f - sag * 1.6f * 4 * t0 * (1 - t0), y1 = a[1] + (b[1] - a[1]) * t1 - 0.35f - sag * 1.6f * 4 * t1 * (1 - t1);
    float xm = a[0] + (b[0] - a[0]) * tm, zm = a[2] + (b[2] - a[2]) * tm, ym = 0.5f * (y0 + y1) - 0.42f;
    uint32_t c = paper[(q + k) % 6];
    float cr = powf(((c >> 16) & 255) / 255.0f, 2.2f), cg = powf(((c >> 8) & 255) / 255.0f, 2.2f), cb = powf((c & 255) / 255.0f, 2.2f);
    int v0 = mb_vert(flags, x0, y0, z0, 0, 0, cr, cg, cb), v1 = mb_vert(flags, x1, y1, z1, 0, 0, cr, cg, cb), v2 = mb_vert(flags, xm + dz * 0.05f, ym, zm - dx * 0.05f, 0, 0, cr * 0.8f, cg * 0.8f, cb * 0.8f);
    mb_tri(flags, v0, v1, v2), mb_tri(flags, v1, v0, v2);
  }
}
/* the strings and bunting of a stretch of the course, drawn only in the views near it */
static void dressing_flush(mb *bulbs, mb *flags, float sm) {
  float cx, cz;
  sim_world(H, sm, 0, &cx, &cz);
  for (int c = 0; c < 5; c++) {
    mb *b = c < 4 ? &bulbs[c] : flags;
    if (b->nv) {
      t3_mesh *m = mb_mesh(b, c < 4 ? m_bulb[c] : m_kerb, c == 4);
      m->base.receive_shadow = c == 4;
      add_obj(&m->base);
      lod_add(&m->base, cx, sim_lerp_at(H, H->y, sm), cz, 0);
    }
    mb_free(b);
  }
}
static void build_lane_dressing(cw_rng *rng, const uint32_t *paper) {
  const sim_hill *h = H;
  static const uint32_t COL[4] = { 0xff3a40, 0x40d060, 0xffc830, 0x4a90ff };
  for (int c = 0; c < 4; c++) {
    if (!m_bulb[c]) {
      m_bulb[c] = t3_mesh_standard_material_new(COL[c]);
      m_bulb[c]->emissive = t3_color_hex(COL[c]);
      m_bulb[c]->emissive_intensity = 6;
      m_bulb[c]->vertex_colors = true;
    }
  }
  mb bulbs[4] = { 0 }, flags = { 0 };
  float chunk_s = 6;
  float prev[2][3] = { { 0 } };
  bool have[2] = { false, false };
  int k = 0;
  for (float s = 6; s < h->len + 8 + POST_STEP; s += POST_STEP, k++) {
    if (s - chunk_s >= 96 || s >= h->len + 8) {
      dressing_flush(bulbs, &flags, 0.5f * (chunk_s + s));
      chunk_s = s;
      if (s >= h->len + 8) break;
    }
    for (int si = 0; si < 2; si++) {
      float side = si ? 1.0f : -1.0f, d = side * post_d(s), x, z;
      /* the random numbers are drawn whatever is placed, so a place left out (beside_here, which a last bit of float can
       * tip on another host) never shifts what comes after it */
      float pile_r[6];
      for (int q = 0; q < 6; q++) pile_r[q] = cw_rng_float(rng);
      sim_world(h, s, d, &x, &z);
      if (!beside_here(s, x, z, 0.5f)) { have[si] = false; continue; }
      /* candy canes and lamp posts by turns (Lantern Ridge: lamp posts, a cane every fourth) */
      bool lamp = h->id == 2 ? (k % 4 != 2) : ((k + si) % 2 == 1);
      binst *p = lamp ? batch_at(P_LANTERN, s, x, z, heading_at(s) + (side > 0 ? 3.14159f : 0), 1.0f, 0.12f, 0.3f)
                      : batch_at(P_CANE, s, x, z, heading_at(s) + (side > 0 ? 3.14159f : 0), 1.0f, 0.1f, 0.35f);
      if (!p) continue;
      float top[3] = { x, p->y + (lamp ? 2.84f : 2.3f), z }; /* the lamp post's ring, the cane's crook */
      if (have[si]) swag(bulbs, &flags, prev[si], top, 0.32f, k + si, (k + si) % 3 == 0, paper);
      memcpy(prev[si], top, sizeof top);
      have[si] = true;
      /* a pile of presents at the foot of some posts, on the far side of it */
      if ((k * 7 + si * 3) % 5 == 0) {
        for (int q = 0; q < 3; q++) {
          float ox, oz;
          sim_world(h, s + (float)(q - 1) * 0.75f, d + side * (0.7f + 0.35f * (float)(q % 2)), &ox, &oz);
          binst *pb = batch_at(P_PRESENT_A + (q + k) % 3, s, ox, oz, pile_r[q * 2] * 6.28f, 2.2f + pile_r[q * 2 + 1], 0.4f, 0.04f);
          if (pb) pb->col[0] = paper[(q + k + si) % 6];
        }
      }
    }
  }
  /* little crowds of cheering kids along the lane, a snowman with some of them, facing the racers */
  for (float s = 40; s < h->len - 30; s += cw_rng_range(rng, 22, 34)) {
    if (!clear_of_ramps(s, 4, 10)) continue;
    float side = cw_rng_int(rng, 0, 1) ? 1.0f : -1.0f;
    int n = cw_rng_int(rng, 2, 4);
    for (int q = 0; q < n; q++) {
      float ss = s + (float)q * 1.15f + cw_rng_range(rng, -0.2f, 0.2f), d = side * (post_d(ss) + 1.0f + (float)(q % 2) * 0.8f), x, z;
      float yaw = cw_rng_range(rng, -0.3f, 0.3f), sc = cw_rng_range(rng, 0.95f, 1.15f);
      int coat = cw_rng_int(rng, 0, 7), hat = cw_rng_int(rng, 0, 5), skin = cw_rng_int(rng, 0, 5);
      sim_world(h, ss, d, &x, &z);
      if (!beside_here(ss, x, z, 1.0f)) continue;
      binst *b = batch_at(P_CROWD, ss, x, z, heading_at(ss) + (side > 0 ? -1.5708f : 1.5708f) - side * 0.5f + yaw, sc, 0.2f, 0.04f);
      if (b) b->col[0] = COATS[coat], b->col[1] = HATS[hat], b->col[2] = SKINS[skin];
    }
    float snow_sc = cw_rng_range(rng, 1.0f, 1.2f);
    if (cw_rng_float(rng) < 0.55f) {
      float ss = s + (float)n * 1.15f + 0.6f, d = side * (post_d(ss) + 1.3f), x, z;
      sim_world(h, ss, d, &x, &z);
      if (beside_here(ss, x, z, 1.0f)) batch_at(P_SNOWMAN, ss, x, z, heading_at(ss) + (side > 0 ? -1.5708f : 1.5708f) - side * 0.6f, snow_sc, 0.45f, 0.08f);
    }
  }
}

/* the props in PROPS_PARTS parts, a frame each under the loading screen (all of them in one was the longest part of a
 * hill), in the order one go places them; the random stream runs on from part to part */
static cw_rng props_rng;
static void build_props(int stage) {
  const sim_hill *h = H;
  const uint32_t *paper = PAPER[h->id];
  cw_rng rng = props_rng;
  switch (stage) {
  case 0: {
    const char *lc = cw_test_env("SLED_LIFT");
    lift_ctl = lc && atoi(lc) != 0;
    nbl = 0;
    cw_rng_seed(&rng, 4242 + (uint64_t)h->id);
    /* presents on the course, spinning slowly (world_tick) */
    for (int p = 0; p < h->presents; p++) {
      float x, z;
      sim_world(h, h->present[p].s, h->present[p].d, &x, &z);
      t3_object *o = place(P_PRESENT_A + p % 3, x, z, cw_rng_range(&rng, 0, 6.28f), 1.35f, 0.25f, 0.0f);
      if (o) { tint(o, paper[(p / 3 + p) % 6]); present_o[p] = o; present_y[p] = o->position.y; }
    }
    /* candy-cane gates: two posts, the hooks turned in */
    for (int g = 0; g < h->gates; g++) {
      place_s(P_CANE, h->gate[g].s, h->gate[g].d - GATE_HALF - 0.1f, 3.14159f, 1.0f, 0.1f, 0.4f);
      place_s(P_CANE, h->gate[g].s, h->gate[g].d + GATE_HALF + 0.1f, 0, 1.0f, 0.1f, 0.4f);
    }
    /* snowmen face up the hill, toward the racers */
    for (int k = 0; k < h->snowmen; k++) {
      float x, z;
      sim_world(h, h->snowman[k].s, h->snowman[k].d, &x, &z);
      snowman_o[k] = place(P_SNOWMAN, x, z, heading_at(h->snowman[k].s) + 3.14159f + cw_rng_range(&rng, -0.4f, 0.4f), cw_rng_range(&rng, 0.9f, 1.1f), 0.45f, 0.08f);
    }
    /* each jump: a flag at both ends of its lip, and a painted blue line across the snow at the lip */
    for (int r = 0; r < h->ramps; r++) {
      float w = sim_width(h, h->ramp[r].s);
      if (h->ramp[r].d0 < -w + 1) place_s(P_FLAG, h->ramp[r].s, -w - 0.6f, 0, 1.0f, 0.05f, 0.3f);
      if (h->ramp[r].d1 > w - 1) place_s(P_FLAG, h->ramp[r].s, w + 0.6f, 3.14159f, 1.0f, 0.05f, 0.3f);
    }
    /* the start gate over the start line, the finish arch over the finish line */
    place_s(P_ARCH_START, 0, 0, 0, 1.0f, 0, 0.2f);
    place_s(P_ARCH_FINISH, h->len, 0, 0, 1.0f, 0, 0.2f);
    /* piles of big presents either side of the start pad and the finish */
    for (int side = -1; side <= 1; side += 2)
      for (int k = 0; k < 7; k++) {
        float s = (k < 4 ? -8.0f + (float)k * 2.2f : h->len - 14 + (float)(k - 4) * 3.0f), w = sim_width(h, s);
        binst *b = batch_s(P_PRESENT_A + k % 3, s, (float)side * (w + 0.8f + (float)(k % 2) * 1.1f), cw_rng_range(&rng, 0, 6.28f), cw_rng_range(&rng, 2.4f, 3.6f), 0.5f, 0.05f);
        if (b) b->col[0] = paper[(k + (side > 0)) % 6];
      }
    /* the podium, and round it: a trophy, bunting on two candy-cane poles, a big lit tree behind */
    {
      float x, z, s = h->len + PODIUM_S;
      sim_world(h, s, 0, &x, &z);
      t3_object *pod = place(P_PODIUM, x, z, heading_at(s), 1.0f, 0.9f, 0.05f);
      g_podium_y = pod ? pod->position.y : sim_surface(h, s, 0);
      { /* the trophy on the snow at the front corner of the top block, clear of the kids and their sleds */
        float tx, tz;
        sim_world(h, s + 1.45f, 1.25f, &tx, &tz);
        t3_object *tr = place(P_TROPHY, tx, tz, heading_at(s) + 0.3f, 0.72f, 0.2f, 0.02f);
        (void)tr;
      }
      /* a crowd of kids cheering behind the podium, facing down the hill (the results camera) */
      for (int k = 0; k < 12; k++) {
        float d = (float)(k - 6) * 1.25f + 0.6f + cw_rng_range(&rng, -0.25f, 0.25f), ss = s - 3.6f - (float)(k % 2) * 1.1f - fabsf(d) * 0.15f;
        binst *b = batch_s(P_CROWD, ss, d, cw_rng_range(&rng, -0.3f, 0.3f), cw_rng_range(&rng, 0.95f, 1.15f), 0.2f, 0.04f);
        if (b) b->col[0] = COATS[(k * 3 + 1) % 8], b->col[1] = HATS[(k * 5 + 2) % 6], b->col[2] = SKINS[(k * 7) % 6];
      }
      for (int side = -1; side <= 1; side += 2) place_s(P_CANE, s - 1.2f, (float)side * 7.6f, side > 0 ? 3.14159f : 0, 1.35f, 0.1f, 0.4f);
      float bx, bz;
      sim_world(h, s - 1.2f, 0, &bx, &bz);
      t3_object *bt = place(P_BUNTING, bx, bz, heading_at(s), 1.0f, 0, 0);
      if (bt) bt->position.y = world_ground(bx, bz) + 4.1f, bt->scale = (t3_vec3){ 1.25f, 1, 1 };
      /* the big tree, lit and dressed, behind the podium where the results camera looks */
      float w = sim_width(h, s - 16), tx, tz;
      sim_world(h, s - 16, -(w + BERM + 3), &tx, &tz);
      if (fir_res.id) {
        part parts[4];
        int np = gltf_parts(fir_res, parts, 4);
        float y = world_ground(tx, tz) - 0.3f;
        for (int p = 0; p < np; p++) {
          t3_mesh *m = t3_mesh_new(parts[p].g, parts[p].m);
          t3_object_set_position(m, tx, y, tz);
          m->base.scale = (t3_vec3){ 1.6f, 1.6f, 1.6f };
          shadow_all(&m->base, true);
          add_obj(&m->base);
          t3_release(parts[p].g), t3_release(parts[p].m);
        }
        place(P_TREE_DRESS, tx, tz, 0, 1.0f, 0, 0.3f);
      }
      /* a gingerbread house across from it */
      sim_world(h, s - 10, w + BERM + 6, &tx, &tz);
      place(P_GINGER, tx, tz, heading_at(s) - 1.5708f - 0.5f, 1.0f, 2.6f, 0.15f);
    }
    break;
  }
  case 1: {
    /* the crowd: kids cheering either side of the finish, behind the fences */
    for (int side = -1; side <= 1; side += 2)
      for (int k = 0; k < (h->id == 2 ? 14 : 11); k++) {
        float s = h->len - 30 + (float)k * 3.2f + cw_rng_range(&rng, -0.8f, 0.8f), w = sim_width(h, s);
        float d = (float)side * (w + BERM + 1.6f + (float)(k % 3) * 0.9f + cw_rng_range(&rng, 0, 0.4f));
        binst *b = batch_s(P_CROWD, s, d, (side > 0 ? -1.5708f : 1.5708f) + cw_rng_range(&rng, -0.35f, 0.35f), cw_rng_range(&rng, 0.9f, 1.15f), 0.2f, 0.04f);
        if (b) b->col[0] = COATS[cw_rng_int(&rng, 0, 7)], b->col[1] = HATS[cw_rng_int(&rng, 0, 5)], b->col[2] = SKINS[cw_rng_int(&rng, 0, 5)];
      }
    /* the village at the foot of the hill: cabins round the runout */
    for (int k = 0; k < 6; k++) {
      float s = h->len + 18 + (float)(k / 2) * 22, side = k % 2 ? 1.0f : -1.0f, w = sim_width(h, s);
      batch_s(P_CABIN, s, side * (w + BERM + 9 + (float)(k % 3) * 2), side > 0 ? -1.5708f : 1.5708f, 1.0f, 3.6f, 0.15f);
    }
    /* light arches over the course: candy-striped with coloured bulbs, or paper lanterns (most of them on Lantern Ridge) */
    {
      int want = (int)((h->len - 80) / 40.0f); /* one every forty metres or so: always one ahead */
      float step = (h->len - 80) / (float)want;
      for (int k = 0; k < want; k++) {
        float s = 50 + step * ((float)k + 0.5f);
        for (int t = 0; t < 12 && !clear_of_ramps(s, 6, 32); t++) s += 6;
        if (!clear_of_ramps(s, 6, 32)) continue;
        if (!(perf_off() & 2)) arch_over(h->id == 2 ? (k % 3 != 2 ? P_ARCH_LANTERNS : P_ARCH_LIGHTS) : (k % 3 == 1 ? P_ARCH_LANTERNS : P_ARCH_LIGHTS), s);
      }
    }
    break;
  }
  case 2: {
    /* small decorated firs by the course, dressed with balls, bulbs and a star */
    {
      float every = h->id == 0 ? 20 : h->id == 1 ? 13 : 24;
      int side = 1;
      for (float s = 30; s < h->len - 10; s += every * cw_rng_range(&rng, 0.8f, 1.2f), side = -side) {
        float d = (float)side * (post_d(s) + cw_rng_range(&rng, 2.6f, 4.2f)), x, z; /* just past the posts and the crowds, in sight of the lane */
        sim_world(h, s, d, &x, &z);
        float ns, nd;
        sim_nearest(h, x, z, &ns, &nd);
        if (fabsf(nd) < sim_width(h, ns) + BERM - 0.5f) continue;
        float sc = cw_rng_range(&rng, 0.3f, 0.46f), yaw = cw_rng_range(&rng, 0, 6.28f);
        binst *b = batch_at(P_FIR, s, x, z, yaw, sc, 0.2f, 0.2f);
        if (b) {
          batch_push(P_FIR_DRESS, s, x, b->y, z, yaw, sc, sc, sc);
          /* presents under some of them */
          if (cw_rng_float(&rng) < 0.45f)
            for (int q = 0; q < 3; q++) {
              float a = yaw + (float)q * 2.1f, rr = 1.1f + 0.3f * (float)q, px = x + rr * cw_cos(a), pz = z + rr * cw_sin(a);
              binst *pb = batch_at(P_PRESENT_A + q, s, px, pz, a * 1.7f, cw_rng_range(&rng, 1.8f, 2.6f), 0.4f, 0.04f);
              if (pb) pb->col[0] = paper[(q + (int)s) % 6];
            }
        }
      }
    }
    /* each hill its own dressing */
    if (h->id == 0) {
      /* Cocoa Bend: a few cabins up the hill, gingerbread houses */
      for (float s = 160; s < h->len - 100; s += 260) {
        float side = ((int)s / 260) % 2 ? 1.0f : -1.0f;
        batch_s(P_CABIN, s, side * (sim_width(h, s) + BERM + 14), side > 0 ? -1.5708f : 1.5708f, 1.0f, 3.6f, 0.15f);
        batch_s(P_GINGER, s + 30, -side * (sim_width(h, s + 30) + BERM + 9), side > 0 ? 1.5708f : -1.5708f, 1.0f, 2.6f, 0.15f);
      }
    }
    if (h->id == 1) {
      /* Pinewood Run: cabins in clearings, a gingerbread house half way */
      batch_s(P_CABIN, h->len * 0.33f, sim_width(h, h->len * 0.33f) + BERM + 12, -1.5708f, 1.0f, 3.6f, 0.15f);
      batch_s(P_CABIN, h->len * 0.66f, -(sim_width(h, h->len * 0.66f) + BERM + 12), 1.5708f, 1.0f, 3.6f, 0.15f);
      batch_s(P_GINGER, h->len * 0.5f, sim_width(h, h->len * 0.5f) + BERM + 9, -1.5708f, 1.0f, 2.6f, 0.15f);
    }
    if (h->id == 2) {
      /* Lantern Ridge: gingerbread houses */
      for (float s = 240; s < h->len - 100; s += 330) {
        float side = ((int)s / 330) % 2 ? 1.0f : -1.0f;
        batch_s(P_GINGER, s, side * (sim_width(h, s) + BERM + 9), side > 0 ? -1.5708f : 1.5708f, 1.0f, 2.6f, 0.15f);
      }
    }
    break;
  }
  case 3: {
    /* posts, strings of bulbs, bunting, arches, little crowds and snowmen along the lane */
    if (!(perf_off() & 1)) build_lane_dressing(&rng, paper);
    break;
  }
  case 4: {
    /* fences behind the crowds on some stretches */
    for (float s = 30; s < h->len - 20; s += 4.0f) {
      int seg = (int)(s / 90);
      if (seg % 3 != 1) continue;
      for (int side = -1; side <= 1; side += 2) {
        float x, z, d = (float)side * (post_d(s) + 4.2f);
        sim_world(h, s, d, &x, &z);
        if (beside_here(s, x, z, 2)) batch_at(P_FENCE, s, x, z, heading_at(s) + 1.5708f, 1.0f, 2.0f, 0.3f);
      }
    }
    batch_flush();
    break;
  }
  }
  props_rng = rng;
}

/* ── the mountains all round: a ring of snowy peaks a kilometre and more out, rock showing on the steep faces,
 * blue with distance (the fog) ── */
static float ridge(float a, int seed) {
  float v = 0, amp = 1, fr = 1;
  for (int o = 0; o < 5; o++) {
    float x = a * fr * 3.0f + (float)seed * 1.7f;
    float n = cw_sin(x * 1.0f + (float)o) * 0.5f + cw_sin(x * 2.17f + 1.3f * (float)o) * 0.3f + cw_sin(x * 4.9f) * 0.2f;
    v += (1 - fabsf(n)) * amp;
    amp *= 0.5f, fr *= 2.1f;
  }
  return v;
}
static t3_material *m_mount;
static void build_mountains(void) {
  const sim_hill *h = H;
  if (!m_mount) {
    m_mount = t3_mesh_standard_material_new(0xffffff);
    m_mount->vertex_colors = true;
    m_mount->roughness = 0.9f;
  }
  float cx = 0.5f * (h->minx + h->maxx), cz = 0.5f * (h->minz + h->maxz);
  float base = sim_lerp_at(h, h->y, h->len * 0.5f);
  mb b = { 0 };
  enum { SEG = 220, RINGS = 6 };
  for (int j = 0; j <= RINGS; j++)
    for (int i = 0; i <= SEG; i++) {
      float a = (float)i / SEG * 6.2831853f, t = (float)j / RINGS;
      float R = 1500 + t * 900 + 250 * ridge(a * 0.7f, h->id + 3);
      float peak = 120 + 330 * ridge(a, h->id) * (0.55f + 0.45f * cw_sin(a * 3 + (float)h->id));
      float y = base - 60 + peak * (t < 0.5f ? t * 2 : 1.0f - (t - 0.5f) * 0.3f);
      float x = cx + cw_sin(a) * R, z = cz + cw_cos(a) * R;
      /* snow above the tree line and on the gentle faces, rock below and on the steep */
      float steep = fabsf(ridge(a + 0.01f, h->id) - ridge(a, h->id)) * 30;
      float snow = t > 0.25f && steep < 0.6f ? 1.0f : 0.35f;
      float r = 0.55f + 0.45f * snow, g = 0.58f + 0.42f * snow, bl = 0.68f + 0.32f * snow;
      mb_vert(&b, x, y, z, 0, 0, r, g, bl);
    }
  for (int j = 0; j < RINGS; j++)
    for (int i = 0; i < SEG; i++) {
      int a = j * (SEG + 1) + i, c = a + 1, d = a + SEG + 1, e = d + 1;
      mb_tri(&b, a, c, d), mb_tri(&b, c, e, d);
    }
  t3_mesh *m = mb_mesh(&b, m_mount, true);
  m->base.receive_shadow = false;
  add_obj(&m->base);
  mb_free(&b);
}

/* A hill is built in WORLD_BUILD_PARTS parts, one a frame under a loading screen, in the order one go builds them:
 * the course, its trim, the land, the trees, the props (five parts), the mountains and the light. */
void world_build_part(const sim_hill *h, int part) {
  CW_PROFILE_SCOPE("sled.world_build");
  switch (part) {
  case 0:
    H = h;
  if (cw_node_valid(hill_n)) cw_node_free(hill_n);
  hill_n = cw_node_new("Node3D", "Hill");
  cw_node_add_child(level_n, hill_n);
  g_props_placed = g_props_floating = 0;
  memset(present_o, 0, sizeof present_o), memset(snowman_o, 0, sizeof snowman_o);
  nlod = 0;
  for (int k = 0; k < n_crowd_im; k++) cw_free(crowd_im[k].base);
  n_crowd_im = 0;
    build_course();
    break;
  case 1:
    if (!(perf_off() & 4)) build_trim();
    break;
  case 2:
    build_land();
    break;
  case 3:
    if (!(perf_off() & 8)) build_trees();
    break;
  case 4: case 5: case 6: case 7: case 8:
    build_props(part - 4);
    break;
  case 9:
    build_mountains();
    world_light(h->id);
    break;
  }
}

/* the sky and the sun: a bright blue morning, a golden afternoon, a pink and gold sunset. Sunny snow with colour: a
 * saturated blue sky fills the shade (the hemisphere light) so shaded snow goes a clear soft blue while sunlit snow
 * stays a warm white, and a grade of our own before the tone curve keeps the colours rich (the tone curve alone
 * washes them out) and lifts the shade toward blue rather than grey. */
typedef struct {
  float tod, sun, sky, hemi, exposure, fog, mie;
  float sky_col[3], ground_col[3], fog_col[3];
  float sat, shade_l, shade_k, warm; /* the grade: saturation, the brightness under which shade is tinted, its share, highlight warmth */
  float shade_col[3];
} hill_light;
static const hill_light LIGHT[HILLS] = {
  /* Cocoa Bend: a crisp blue morning */
  { 10.4f, 6.4f, 1.7f, 1.35f, 0.87f, 0.0006f, 0.22f, { 0.32f, 0.55f, 1.0f }, { 0.75f, 0.8f, 0.95f }, { 0.66f, 0.8f, 1.0f },
    1.32f, 0.55f, 0.55f, 0.06f, { 0.78f, 0.9f, 1.25f } },
  /* Pinewood Run: a golden afternoon */
  { 15.35f, 6.5f, 1.7f, 1.28f, 0.94f, 0.0007f, 0.35f, { 0.36f, 0.52f, 1.0f }, { 0.8f, 0.74f, 0.7f }, { 0.95f, 0.85f, 0.75f },
    1.35f, 0.5f, 0.5f, 0.12f, { 0.8f, 0.88f, 1.25f } },
  /* Lantern Ridge: a pink and gold sunset, the course kept bright (the lanterns and the strings light it) */
  { 16.72f, 8.2f, 2.75f, 1.68f, 1.12f, 0.0008f, 0.8f, { 0.52f, 0.4f, 1.0f }, { 0.95f, 0.7f, 0.8f }, { 1.0f, 0.61f, 0.62f },
    1.38f, 0.5f, 0.5f, 0.14f, { 0.88f, 0.84f, 1.25f } },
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
void world_light(int hill) {
  const hill_light *L = &LIGHT[hill];
  cw_node sky = cw_node_get(level_n, "Sky"), sun = cw_node_get(level_n, "Sun"), env = cw_node_get(level_n, "Env"), fog = cw_node_get(level_n, "Fog"), post = cw_node_get(level_n, "Post");
  cw_node_set(sky, "time_of_day", cw_val_float(L->tod));
  cw_node_set(sky, "north", cw_val_float(20)); /* the sun behind and to the side of a racer looking down the hill */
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
  cw_node_set(fog, "max_opacity", cw_val_float(0.5f));
  cw_node_set(fog, "start_distance", cw_val_float(110));
  cw_node_set(fog, "sky_distance", cw_val_float(0));
  cw_node_set(post, "exposure", cw_val_float(L->exposure));
  cw_pipeline *pl = cw_pipeline_of(cw_scene_app_tree());
  /* (the grade's text is set once: setting it again makes its program again, in the frame a hill is built) */
  static bool graded;
  if (!graded) graded = true, cw_pipeline_set_scene_grade(pl, GRADE_GLSL, GRADE_WGSL);
  const float g0[4] = { L->sat, L->shade_l, L->shade_k, L->warm }, g1[4] = { L->shade_col[0], L->shade_col[1], L->shade_col[2], 0 };
  cw_pipeline_set_scene_grade_params(pl, g0, g1);
  (void)sun;
}

/* presents turn slowly and bob a hand high, so they read as something to take */
static float spin_t;
void world_tick(const sim_race *R, int views) {
  (void)R, (void)views;
  spin_t += TICK;
  /* the glints follow the sun */
  const t3_mat4 *m = cw_node3d_global_transform(cw_node_get(level_n, "Sun"));
  if (m) {
    float v[3] = { m->e[8], m->e[9], m->e[10] }, l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-6f) v[0] /= l, v[1] /= l, v[2] /= l, cw_surface_set_global("sparkle", "sun", v, 3);
  }
  { float t = fmodf(spin_t, 600.0f); cw_surface_set_global("sparkle", "time", &t, 1); }
  /* the crowd hops, each kid on a beat of their own */
  for (int k = 0; k < n_crowd_im; k++)
    for (int i = 0; i < crowd_im[k].n; i++) {
      t3_mat4 m = crowd_im[k].base[i];
      float ph = spin_t * 5.5f + (float)i * 1.37f + m.e[12] * 0.3f, hop = cw_sin(ph);
      m.e[13] += hop > 0.4f ? (hop - 0.4f) * 0.42f : 0;
      t3_instanced_mesh_set_matrix_at(crowd_im[k].im, i, &m);
    }
  for (int p = 0; p < H->presents; p++) {
    t3_object *o = present_o[p];
    if (!o) continue;
    t3_object_set_rotation(o, 0, spin_t * 0.9f + (float)p, 0);
    o->position.y = present_y[p] + 0.06f + 0.06f * cw_sin(spin_t * 3 + (float)p);
  }
}
/* a present a person took is gone from that person's view (each racer has a set of their own) */
void world_present_taken(int racer, int present) {
  t3_object *o = present_o[present];
  if (!o || racer >= GS.players) return;
  if (GS.players <= 1) { o->visible = false; return; }
  uint32_t m = cw_object_views(o);
  cw_object_set_views(o, m & ~(1u << racer));
}
void world_reset_presents(void) {
  for (int k = 0; k < SNOWMAN_MAX; k++)
    if (snowman_o[k]) snowman_o[k]->visible = true;
  for (int p = 0; p < PRESENT_MAX; p++)
    if (present_o[p]) present_o[p]->visible = true, cw_object_set_views(present_o[p], CW_VIEWS_ALL);
}
/* a snowman hit is gone (a poof of snow where it stood: fx.c) */
void world_snowman_down(int k) {
  if (snowman_o[k]) snowman_o[k]->visible = false;
}
