/* sleigh: the town at night and everything in it (world.h). Models come from tools/blender/models.py (assets/models);
 * the ground, the sky, the hills, the markers and the ropes are made here. Render only: nothing here feeds the rules. */
#include "world.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/particles.h"
#include "cartwheel/resource.h"
#include "cartwheel/scene_file.h"

#define PI 3.14159265f
/* the side view: close enough that a sleigh and the house under it read across a room, the whole flight band and the
 * doorsteps in frame */
#define CAM_Y 10.25f
#define CAM_Z 30.5f
#define CAM_AT_Y 10.05f

const uint32_t PLAYER_COLOR[SL_MAXP] = { 0xF0403C, 0x3F7BFF, 0x2FC25A, 0xB05CF0 };
const char *const PLAYER_SHAPE[SL_MAXP] = { "star", "heart", "tree", "bell" };

enum {
  M_COTTAGE, M_TWOSTORY, M_AFRAME, M_SHOP, M_DORMER, M_TOWN, M_BARN, /* the order of sl_house_kind */
  M_PINE, M_PINE_TALL, M_BIG_TREE, M_PRESENT, M_LAMP, M_SNOWMAN, M_STOCKING, M_LINE_POST, M_CLOUD, M_STAR, M_GOOSE,
  M_BOAT, M_LIGHTHOUSE, M_DOCK, M_SLEIGH, M_REINDEER, M_BENCH, M_FENCE, M_KID_A, M_KID_B, M_KID_C, M_CAROLERS, M_SLED, M_BUSH,
  M_COUNT
};
static const char *const MODEL_FILE[M_COUNT] = {
  "models/house_cottage.glb", "models/house_twostory.glb", "models/house_aframe.glb", "models/house_shop.glb",
  "models/house_dormer.glb", "models/townhouse.glb", "models/barn.glb", "models/pine.glb", "models/pine_tall.glb",
  "models/big_tree.glb", "models/present.glb", "models/lamp_post.glb", "models/snowman.glb", "models/stocking.glb",
  "models/line_post.glb", "models/cloud.glb", "models/star.glb", "models/goose.glb", "models/boat.glb",
  "models/lighthouse.glb", "models/dock.glb", "models/sleigh.glb", "models/reindeer.glb", "models/bench.glb",
  "models/fence.glb", "models/kid_a.glb", "models/kid_b.glb", "models/kid_c.glb", "models/carolers.glb", "models/sled.glb",
  "models/bush_lights.glb",
};
static cw_res RES[M_COUNT];

/* the house palettes: walls, roof, shutters, door */
static const uint32_t PALETTE[8][4] = {
  { 0x2F8F9D, 0x3B4A78, 0x1E5C4A, 0xB02A37 }, { 0xE0A93B, 0x6A3B3B, 0x2E4F8A, 0x2E6B57 },
  { 0x8E6BBF, 0x37404F, 0xE0A93B, 0xC8303A }, { 0xE07A5F, 0x3D4660, 0xF2EEE4, 0x1F4E7A },
  { 0x6FBF8E, 0x7A3240, 0xC8303A, 0x8E2230 }, { 0x5B8FD9, 0x4A3B5C, 0xF2EEE4, 0xE0A93B },
  { 0xEFE3C8, 0x2E6B57, 0xC8303A, 0x2E6B57 }, { 0xB3443A, 0x34384A, 0xF2EEE4, 0x1F4E7A },
};

/* a node of main.cwscene by name (children of its top node, Root) */
cw_node world_node(const char *name) {
  cw_node root = cw_tree_root(cw_scene_app_tree());
  cw_node n = cw_node_get(root, name);
  if (!n.id) {
    char path[64];
    snprintf(path, sizeof path, "Root/%s", name);
    n = cw_node_get(root, path);
  }
  return n;
}
static cw_node level_node(void) { return world_node("Level"); }
cw_node world_camera(void) { return world_node("Camera"); }

/* ── materials ──────────────────────────────────────────────────────── */

static t3_color hexc(uint32_t h) {
  /* sRGB hex to linear, as three.js Color.setHex does with colour management on */
  float c[3];
  for (int i = 0; i < 3; i++) {
    float v = (float)((h >> (16 - 8 * i)) & 255) / 255.0f;
    c[i] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
  }
  return (t3_color){ c[0], c[1], c[2] };
}

/* recoloured copies of a model's named materials, shared by every instance asking for the same name and colour */
typedef struct { const t3_material *src; uint32_t hex; t3_material *m; } mat_entry;
static mat_entry mat_cache[256];
static int mat_cache_n;
static t3_material *recolour(const t3_material *src, uint32_t hex) {
  for (int i = 0; i < mat_cache_n; i++)
    if (mat_cache[i].src == src && mat_cache[i].hex == hex) return mat_cache[i].m;
  t3_material *m = t3_material_clone(src);
  m->color = hexc(hex);
  m->version++;
  if (mat_cache_n < 256) mat_cache[mat_cache_n++] = (mat_entry){ src, hex, m };
  return m;
}

typedef struct swap { const char *name; uint32_t hex; t3_material *to; } swap;
typedef struct swap_ctx { const swap *s; int n; t3_material *own[8]; const char *own_name[8]; int nown; bool own_glow; } swap_ctx;

static bool name_is(const t3_material *m, const char *n) { return m->name && !strcmp(m->name, n); }
static bool name_starts(const t3_material *m, const char *n) { return m->name && !strncmp(m->name, n, strlen(n)); }

static void swap_visit(t3_object *o, void *user) {
  swap_ctx *c = user;
  o->cast_shadow = o->receive_shadow = true;
  if (o->type != T3_MESH) return;
  t3_mesh *mesh = (t3_mesh *)o;
  for (int k = 0; k < mesh->material_count; k++) {
    t3_material *m = mesh->materials[k];
    for (int i = 0; i < c->n; i++)
      if (name_is(m, c->s[i].name)) {
        t3_material *to = c->s[i].to ? c->s[i].to : recolour(m, c->s[i].hex);
        t3_retain(to);
        t3_release(mesh->materials[k]);
        mesh->materials[k] = m = to;
      }
    /* materials this instance owns (its windows and string lights, which light up when it gets a present) */
    if (c->own_glow && (name_is(m, "Glow") || name_starts(m, "Bulb") || name_is(m, "StarGold"))) {
      t3_material *own = NULL;
      for (int j = 0; j < c->nown; j++)
        if (!strcmp(c->own_name[j], m->name)) own = c->own[j];
      if (!own && c->nown < 8) {
        own = t3_material_clone(m);
        c->own[c->nown] = own, c->own_name[c->nown] = m->name, c->nown++;
      }
      if (own) {
        t3_retain(own);
        t3_release(mesh->materials[k]);
        mesh->materials[k] = own;
      }
    }
  }
}

static t3_object *instance(int model) {
  t3_object *o = cw_gltf_instantiate(RES[model]);
  if (!o) cw_error("%s did not load: run games/sleigh/tools/make-models.sh and list it in assets/roots.txt", MODEL_FILE[model]);
  return o;
}

static t3_object *place(t3_object *parent, int model, float x, float y, float z, float ry, float s, const swap *sw, int nsw,
                        swap_ctx *own) {
  t3_object *o = instance(model);
  if (!o) return NULL;
  swap_ctx c = { sw, nsw };
  if (own) c.own_glow = true;
  t3_object_traverse(o, swap_visit, &c);
  if (own) *own = c;
  t3_object_set_position(o, x, y, z);
  t3_object_set_rotation(o, 0, ry, 0);
  t3_object_set_scale(o, s, s, s);
  t3_object_add(parent, o);
  t3_release(o);
  return o;
}

static void no_shadow_cast(t3_object *o, void *u) { (void)u; o->cast_shadow = false; }

/* a mesh of our own: standard material in a colour */
static t3_material *std_mat(uint32_t hex, float rough) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = hexc(hex);
  m->roughness = rough;
  m->metalness = 0;
  return m;
}
static t3_material *glow_mat(uint32_t hex, float k) {
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  t3_color c = hexc(hex);
  m->color = (t3_color){ c.r * k, c.g * k, c.b * k };
  return m;
}
static t3_object *add_mesh(t3_object *parent, t3_geometry *g, t3_material *m, float x, float y, float z) {
  t3_mesh *mesh = t3_mesh_new(g, m);
  t3_object_set_position(mesh, x, y, z);
  t3_object_add(parent, mesh);
  t3_release(mesh);
  t3_release(g);
  return (t3_object *)mesh;
}

/* ── the scene's parts ──────────────────────────────────────────────── */

typedef struct house_vis {
  t3_object *root;
  t3_material *glow, *bulb[4];
  float lit;               /* 0..1 as drawn */
  int cel_tick;            /* V.ticks a present last landed on it (-1: never) */
  float cel_k;             /* how big that celebration is (a chimney is the biggest) */
  bool cel_seen;           /* its glow has reached the top since (world_celebrate_delay) */
  t3_color bulb_base[4];
  t3_object *door_pile[8];
  int ndoor;
  cw_node porch, window; /* warm lights at the door and the front windows, on once the house has a present */
  t3_material *pool;      /* the warm light those throw on the snow in front (its colour follows lit) */
} house_vis;

typedef struct sleigh_vis {
  t3_object *root, *body, *deer, *legs[4], *marker, *ring, *arc[12];
  t3_material *ring_mat;
  t3_material *paint, *coat; /* its own paint and the driver's coat, frosted white-blue in a snow cloud */
  t3_color paint_base, coat_base;
  float frost;
  float phase, spin;
} sleigh_vis;

static struct {
  t3_object *street;       /* everything of this street (freed on the next build) */
  t3_object *sky;          /* the sky dome, stars and moon: follow the camera */
  t3_object *moon;
  house_vis houses[SL_MAX_HOUSES];
  t3_object *trees[SL_MAX_TREES];
  t3_material *tree_bulbs[SL_MAX_TREES][5];
  float tree_lit[SL_MAX_TREES];
  t3_object *stockings[SL_MAX_STOCKINGS], *stocking_fill[SL_MAX_STOCKINGS];
  float stocking_swell[SL_MAX_STOCKINGS];
  t3_object *geese[SL_MAX_GEESE], *wings[SL_MAX_GEESE][2];
  t3_object *clouds[SL_MAX_CLOUDS];
  t3_object *stars[SL_MAX_STARS];
  t3_object *presents[SL_MAX_PRESENTS];
  t3_object *boats[8]; int nboats;
  t3_object *glitter;     /* the moon's path on the harbour water */
  t3_material *wrap[SL_MAXP], *wrap_glow;
  sleigh_vis sl[SL_MAXP];
  cw_node lights[SL_MAX_HOUSES * 2 + SL_MAX_LAMPS + 8]; int nlights;
  cw_node wind[SL_MAX_WIND]; int nwind;
  cw_node smoke[SL_MAX_HOUSES]; int nsmoke;
  t3_object *kid_arm[64]; int kid_house[64]; float kid_phase[64]; int nkids;
  int built_street, built_seed;
  /* the chimney fountains: sparkles keep pouring out of a chimney for a moment after a present goes down it */
  struct { float x, y, z; int sys, age; } fount[12]; int nfount;
  int present_land[SL_MAX_PRESENTS];  /* ticks since each present landed (its squash), -1 while it falls */
  int present_state[SL_MAX_PRESENTS];
  int cel_delay, cel_count;           /* the last landing-to-lit time (ticks), and how many were seen */
  float glow_level, tree_level;
  float lift;
  int ticks;
  /* where things stand, for the grounding check */
  t3_object *grounded[SL_MAX_HOUSES * 6 + SL_MAX_TREES + SL_MAX_LAMPS + 64]; int ngrounded;
} V;

static void ground_note(t3_object *o) {
  if (o && V.ngrounded < (int)(sizeof V.grounded / sizeof V.grounded[0])) V.grounded[V.ngrounded++] = o;
}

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
  /* A bright folded hem fades through irregular rays into violet. */
  float curtain = u * 73 + 3 * sinf(u * 19) + 1.8f * sinf(u * 37 + v * 0.7f);
  float ray = 0.76f + 0.16f * sinf(curtain) + 0.08f * sinf(curtain * 2.31f + 0.5f);
  float k = edge * fold * foot * ray * (1.0f - v * v);
  t3_color green = { 0.018f, 0.52f, 0.36f }, violet = { 0.31f, 0.055f, 0.66f };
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

/* the moon's path on the harbour water: broken streaks of light in a band that runs from the quay out toward the moon
 * (world_view leans it under the moon each frame) */
#define GLITTER_NU 6
#define GLITTER_NV 90
static float glitter_u[(GLITTER_NU + 1) * (GLITTER_NV + 1)], glitter_z[(GLITTER_NU + 1) * (GLITTER_NV + 1)];
static t3_object *moon_glitter(t3_object *S) {
  t3_geometry *g = t3_plane_geometry_new(1, 1, GLITTER_NU, GLITTER_NV);
  t3_attribute *pos = g->attributes[T3_ATTR_POSITION];
  float *p = t3_attribute_f32(pos);
  float *c = malloc(sizeof(float) * 3 * (size_t)pos->count);
  uint32_t r = 99;
  for (int i = 0; i < pos->count; i++) {
    float u = p[i * 3], v = p[i * 3 + 1] + 0.5f; /* v 0 at the quay, 1 far out */
    float z = -5.0f - 180.0f * v * v;
    glitter_u[i] = u, glitter_z[i] = z;
    p[i * 3] = 0, p[i * 3 + 1] = 0.07f, p[i * 3 + 2] = z;
    r ^= r << 13, r ^= r >> 17, r ^= r << 5;
    float across = 1 - fabsf(u) * 2, streak = (float)(r & 0xff) / 255.0f;
    float k = across * across * streak * streak * streak * (0.1f + 0.9f * v);
    c[i * 3] = 0.7f * k, c[i * 3 + 1] = 0.78f * k, c[i * 3 + 2] = 1.0f * k;
  }
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, c, pos->count, 3));
  free(c);
  pos->version++;
  t3_material *m = glow_add_mat();
  t3_object *o = add_mesh(S, g, m, 0, 0, 0);
  t3_release(m);
  o->cast_shadow = o->receive_shadow = false, o->frustum_culled = false, o->render_order = 4;
  return o;
}
static void glitter_view(float cx, float moon_x) {
  if (!V.glitter) return;
  t3_attribute *pos = ((t3_mesh *)V.glitter)->geometry->attributes[T3_ATTR_POSITION];
  float *p = t3_attribute_f32(pos);
  for (int i = 0; i < pos->count; i++) {
    float z = glitter_z[i], t = (CAM_Z - z) / (CAM_Z + 700.0f);
    float width = 1.5f + 0.09f * (CAM_Z - z);
    p[i * 3] = cx + moon_x * t + glitter_u[i] * width;
  }
  pos->version++;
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

/* the glow of each emissive material the models share (Blender's emission strength does not travel): lamps,
 * windows far away, string lights on boats and trees, the gold of a star */
static void glow_visit(t3_object *o, void *u) {
  (void)u;
  if (o->type != T3_MESH) return;
  t3_mesh *m = (t3_mesh *)o;
  for (int k = 0; k < m->material_count; k++) {
    t3_material *mt = m->materials[k];
    float e = name_is(mt, "Lamp") ? 7.0f : name_is(mt, "Glow") ? 1.8f : name_starts(mt, "Bulb") ? 3.5f : name_is(mt, "StarGold") ? 5.0f : -1;
    if (e >= 0) mt->emissive_intensity = e, mt->version++;
  }
}

/* A model's file read ahead under the loading screen (the warm-up, main.c), one a call: world_init (the first tick)
 * then finds each loaded already, where reading them all held the loading screen's last picture for a fifth of a
 * second. Only the files: nothing is made in the tree or drawn. True once all are read. */
bool world_preload_step(int *done, int *total) {
  static int next;
  static cw_res held[M_COUNT];
  if (next < M_COUNT) held[next] = cw_res_load(MODEL_FILE[next], CW_RES_GLTF), next++;
  *done = next, *total = M_COUNT;
  return next >= M_COUNT;
}

void world_init(void) {
  for (int i = 0; i < M_COUNT; i++) {
    RES[i] = cw_res_load(MODEL_FILE[i], CW_RES_GLTF);
    t3_object *o = instance(i); /* shares the resource's materials: set once for every instance */
    if (o) t3_object_traverse(o, glow_visit, NULL), t3_release(o);
  }
  build_sky();
  V.built_street = -1;
}

/* the meshes' lowest point in the world (for the grounding check) */
typedef struct low_ctx { float y; } low_ctx;
static void low_visit(t3_object *o, void *u) {
  low_ctx *c = u;
  if (o->type != T3_MESH) return;
  t3_geometry *g = ((t3_mesh *)o)->geometry;
  t3_attribute *pa = g->attributes[T3_ATTR_POSITION];
  if (!pa) return;
  const float *p = t3_attribute_f32(pa);
  const float *e = o->matrix_world.e;
  for (int i = 0; i < pa->count; i++) {
    float y = e[1] * p[i * 3] + e[5] * p[i * 3 + 1] + e[9] * p[i * 3 + 2] + e[13];
    if (y < c->y) c->y = y;
  }
}

int world_grounding(float *worst) {
  int floating = 0;
  float w = 0;
  for (int i = 0; i < V.ngrounded; i++) {
    t3_object *o = V.grounded[i];
    t3_object_update_matrix_world(o, true);
    low_ctx c = { 1e9f };
    t3_object_traverse(o, low_visit, &c);
    if (c.y > 0.06f) floating++;
    if (c.y > w) w = c.y;
  }
  if (worst) *worst = w;
  return floating;
}

int world_dims_check(char *report, int cap) {
  int bad = 0, at = 0;
  report[0] = 0;
  for (int k = 0; k < HK_COUNT; k++) {
    t3_object *o = instance(k);
    if (!o) return -1;
    t3_object *ct = t3_object_get_by_name(o, "ChimneyTop"), *pk = t3_object_get_by_name(o, "RoofPeak"), *el = t3_object_get_by_name(o, "EaveL");
    const sl_house_dims *d = &SL_DIMS[k];
    if (!ct || !pk || !el) { bad++; at += snprintf(report + at, (size_t)(cap - at), "model %d has no marks; ", k); t3_release(o); continue; }
    float e[4] = { fabsf(ct->position.x - d->chim_dx), fabsf(ct->position.y - d->chim_y), fabsf(pk->position.y - d->peak_y), fabsf(-el->position.x - d->half_w) };
    for (int j = 0; j < 4; j++)
      if (e[j] > 0.05f && at < cap - 80) { bad++; at += snprintf(report + at, (size_t)(cap - at), "%s mark %d off by %.2f; ", MODEL_FILE[k], j, e[j]); }
    t3_release(o);
  }
  return bad;
}

void world_set_lift(float lift) { V.lift = lift; }

/* ── a street ───────────────────────────────────────────────────────── */

static void free_street(void) {
  if (V.street) t3_object_remove(cw_node3d_object(level_node()), V.street);
  V.street = NULL;
  for (int i = 0; i < V.nlights; i++) cw_node_free(V.lights[i]);
  for (int i = 0; i < V.nwind; i++) cw_node_free(V.wind[i]);
  for (int i = 0; i < V.nsmoke; i++) cw_node_free(V.smoke[i]);
  V.nsmoke = V.nkids = 0;
  V.nlights = V.nwind = 0;
  V.glitter = NULL;
  V.ngrounded = 0;
  V.nboats = 0;
  memset(V.houses, 0, sizeof V.houses);
  for (int i = 0; i < SL_MAX_HOUSES; i++) V.houses[i].cel_tick = -1;
  V.nfount = 0;
  for (int k = 0; k < SL_MAX_PRESENTS; k++) V.present_land[k] = -1, V.present_state[k] = PS_FREE;
  memset(V.trees, 0, sizeof V.trees);
  memset(V.tree_bulbs, 0, sizeof V.tree_bulbs);
  memset(V.tree_lit, 0, sizeof V.tree_lit);
  memset(V.stockings, 0, sizeof V.stockings);
  memset(V.stocking_fill, 0, sizeof V.stocking_fill);
  memset(V.stocking_swell, 0, sizeof V.stocking_swell);
}

static cw_node add_light(float x, float y, float z, float r, float g, float b, float energy, float range) {
  cw_node n = cw_node_new("OmniLight3D", NULL);
  cw_node_add_child(level_node(), n);
  cw_node_set(n, "color", cw_val_color(r, g, b, 1));
  cw_node_set(n, "energy", cw_val_float(energy));
  cw_node_set(n, "range", cw_val_float(range));
  cw_node3d_set_position(n, (t3_vec3){ x, y, z });
  if (V.nlights < (int)(sizeof V.lights / sizeof V.lights[0])) V.lights[V.nlights++] = n;
  return n;
}

/* light on the snow: a warm round glow lying on the ground, brightest at its middle (under a lamp, before a lit door) */
static t3_object *ground_glow(t3_object *parent, float x, float z, float r, t3_color c) {
  t3_object *o = radial_glow(parent, r, c, x, 0.04f, z, 40);
  t3_object_set_rotation(o, -PI / 2, 0, 0);
  t3_object_set_scale(o, 1.25f, 1, 1); /* wider along the street than deep */
  return o;
}

static void house_at(t3_object *parent, int kind, int palette, float x, float z, float s, house_vis *hv, bool front) {
  const uint32_t *pal = PALETTE[palette & 7];
  swap sw[4] = { { "Wall", pal[0] }, { "Roof", pal[1] }, { "Trim2", pal[2] }, { "Door", pal[3] } };
  int nsw = kind == HK_BARN ? 1 : 4; /* a barn keeps its red walls and white trim */
  if (kind == HK_BARN) sw[0] = (swap){ "Roof", pal[1] };
  swap_ctx own = { 0 };
  t3_object *o = place(parent, kind, x, 0, z, 0, s, sw, nsw, hv ? &own : NULL);
  if (!o) return;
  ground_note(o);
  if (!front) {
    t3_object_traverse(o, no_shadow_cast, NULL);
    return;
  }
  hv->root = o;
  for (int j = 0; j < own.nown; j++) {
    t3_material *m = own.own[j];
    if (!strcmp(own.own_name[j], "Glow")) hv->glow = m;
    for (int b = 0; b < 4; b++) {
      static const char *const BN[4] = { "BulbR", "BulbG", "BulbB", "BulbY" };
      if (!strcmp(own.own_name[j], BN[b])) hv->bulb[b] = m, hv->bulb_base[b] = m->emissive;
    }
    t3_release(m);
  }
  hv->porch = add_light(x + SL_DIMS[kind].door_dx, 2.4f, z + SL_DIMS[kind].door_z - 1.2f,  1.0f, 0.66f, 0.32f, 0.0f, 12.0f);
  hv->window = add_light(x, 2.2f, z + SL_DIMS[kind].door_z - 0.6f, 1.0f, 0.72f, 0.4f, 0.0f, 10.0f);
  t3_object *pool = ground_glow(parent, x + SL_DIMS[kind].door_dx * 0.5f, z + SL_DIMS[kind].door_z + 1.6f, 5.5f, (t3_color){ 0.55f, 0.32f, 0.12f });
  hv->pool = ((t3_mesh *)pool)->materials[0];
  hv->pool->color = (t3_color){ 0, 0, 0 };
  /* a shovelled path from the door to the street */
  const sl_house_dims *d = &SL_DIMS[kind];
  t3_material *pm = std_mat(0xC9D3EA, 0.9);
  add_mesh(parent, quad_geometry(x + d->door_dx - 0.7f, x + d->door_dx + 0.7f, z + d->door_z - 0.4f, 7.2f, 0.02f), pm, 0, 0, 0)->receive_shadow = true;
  t3_release(pm);
}

/* a stocking line: two posts, a sagging rope, the stockings */
static void stocking_line(t3_object *parent, const sl_world *w, int first, int n) {
  float x0 = w->stockings[first].x - 1.1f, x1 = w->stockings[first + n - 1].x + 1.1f;
  for (int s = 0; s < 2; s++) ground_note(place(parent, M_LINE_POST, s ? x1 : x0, 0, 0.3f, 0, 1, NULL, 0, NULL));
  /* the rope: a thin tube through points that sag */
  int k = 16;
  t3_vec3 pts[17];
  for (int i = 0; i <= k; i++) {
    float t = (float)i / k;
    pts[i] = (t3_vec3){ x0 + (x1 - x0) * t, 5.0f - 0.55f * sinf(t * PI), 0.3f };
  }
  t3_material *rm = std_mat(0xD9C9A8, 0.9);
  for (int i = 0; i < k; i++) {
    t3_vec3 a = pts[i], b = pts[i + 1];
    float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
    t3_object *seg = add_mesh(parent, t3_cylinder_geometry_new(0.025f, 0.025f, len, 5, 1, true), rm, (a.x + b.x) / 2, (a.y + b.y) / 2, a.z);
    t3_object_set_rotation(seg, 0, 0, atan2f(dy, dx) - PI / 2);
  }
  t3_release(rm);
  static const uint32_t SOCK[4] = { 0xD32F3A, 0x2E8B57, 0x3F6FD8, 0xE8B64A };
  for (int i = 0; i < n; i++) {
    const sl_stocking *st = &w->stockings[first + i];
    swap sw[1] = { { "Wrap", SOCK[(first + i) % 4] } };
    t3_object *o = place(parent, M_STOCKING, st->x, st->y - 0.55f, 0.3f, 0, 0.9f, sw, 1, NULL);
    V.stockings[first + i] = o;
    /* the present that pokes out of a filled stocking */
    t3_object *f = place(o, M_PRESENT, 0.0f, 0.95f, 0, 0.3f, 0.5f, NULL, 0, NULL);
    if (f) f->visible = false;
    V.stocking_fill[first + i] = f;
  }
}

static void make_wind(const sl_wind *g) {
  cw_node n = cw_node_new("GPUParticles3D", NULL);
  cw_node_add_child(level_node(), n);
  float len = g->x1 - g->x0;
  cw_node_set(n, "amount", cw_val_int(260));
  cw_node_set(n, "lifetime", cw_val_float(2.2f));
  cw_node_set(n, "preprocess", cw_val_float(2.2f));
  cw_node_set(n, "emission_shape", cw_val_enum("BOX"));
  cw_node_set(n, "emission_extents", cw_val_vec3(len * 0.5f, 8.0f, 2.0f));
  float dir = g->force > 0 ? 1.0f : -1.0f;
  cw_node_set(n, "direction", cw_val_vec3(dir, 0, 0));
  cw_node_set(n, "spread", cw_val_float(6));
  cw_node_set(n, "speed_min", cw_val_float(5.0f));
  cw_node_set(n, "speed_max", cw_val_float(8.0f));
  cw_node_set(n, "gravity", cw_val_vec3(0, -0.4f, 0));
  cw_node_set(n, "turbulence", cw_val_float(0.6f));
  cw_node_set(n, "draw_mode", cw_val_enum("STRETCHED"));
  cw_node_set(n, "stretch", cw_val_float(0.12f));
  cw_node_set(n, "size", cw_val_float(0.07f));
  cw_node_set(n, "color", cw_val_color(0.9f, 0.95f, 1, 0.75f));
  cw_node_set(n, "energy", cw_val_float(1.6f));
  cw_node_set(n, "blend", cw_val_enum("ALPHA"));
  cw_node_set(n, "color_ramp", cw_val_string("0 1 1 1 0, 0.15 1 1 1 1, 0.85 1 1 1 1, 1 1 1 1 0"));
  cw_node3d_set_position(n, (t3_vec3){ (g->x0 + g->x1) / 2, 11.0f, 0.5f });
  if (V.nwind < SL_MAX_WIND) V.wind[V.nwind++] = n;
}

static t3_geometry *marker_geometry(int shape) {
  t3_shape *s = t3_shape_new(NULL, 0);
  float r = 0.55f;
  switch (shape) {
  case 0: /* star */
    for (int i = 0; i < 10; i++) {
      float a = PI / 2 + i * PI / 5, rr = i % 2 ? r * 0.45f : r;
      if (i == 0) t3_path_move_to(s, rr * cosf(a), rr * sinf(a)); else t3_path_line_to(s, rr * cosf(a), rr * sinf(a));
    }
    break;
  case 1: /* heart */
    t3_path_move_to(s, 0, -r);
    t3_path_bezier_curve_to(s, -r * 0.3f, -r * 0.6f, -r * 1.1f, -r * 0.1f, -r * 0.9f, r * 0.45f);
    t3_path_bezier_curve_to(s, -r * 0.7f, r * 0.95f, -r * 0.1f, r * 0.9f, 0, r * 0.45f);
    t3_path_bezier_curve_to(s, r * 0.1f, r * 0.9f, r * 0.7f, r * 0.95f, r * 0.9f, r * 0.45f);
    t3_path_bezier_curve_to(s, r * 1.1f, -r * 0.1f, r * 0.3f, -r * 0.6f, 0, -r);
    break;
  case 2: /* tree */
    t3_path_move_to(s, 0, r);
    t3_path_line_to(s, r * 0.5f, r * 0.15f), t3_path_line_to(s, r * 0.25f, r * 0.15f);
    t3_path_line_to(s, r * 0.75f, -r * 0.5f), t3_path_line_to(s, r * 0.15f, -r * 0.5f);
    t3_path_line_to(s, r * 0.15f, -r), t3_path_line_to(s, -r * 0.15f, -r), t3_path_line_to(s, -r * 0.15f, -r * 0.5f);
    t3_path_line_to(s, -r * 0.75f, -r * 0.5f), t3_path_line_to(s, -r * 0.25f, r * 0.15f), t3_path_line_to(s, -r * 0.5f, r * 0.15f);
    break;
  default: /* bell */
    t3_path_move_to(s, -r * 0.8f, -r * 0.55f);
    t3_path_quadratic_curve_to(s, -r * 0.55f, -r * 0.4f, -r * 0.5f, r * 0.2f);
    t3_path_quadratic_curve_to(s, -r * 0.45f, r * 0.75f, 0, r * 0.8f);
    t3_path_quadratic_curve_to(s, r * 0.45f, r * 0.75f, r * 0.5f, r * 0.2f);
    t3_path_quadratic_curve_to(s, r * 0.55f, -r * 0.4f, r * 0.8f, -r * 0.55f);
    t3_path_line_to(s, r * 0.15f, -r * 0.55f);
    t3_path_absarc(s, 0, -r * 0.62f, r * 0.16f, 0, -PI, true);
    break;
  }
  t3_extrude_options eo = t3_extrude_options_default();
  eo.depth = 0.12f, eo.bevel_thickness = 0.04f, eo.bevel_size = 0.03f, eo.bevel_segments = 2, eo.curve_segments = 8;
  const t3_shape *ss[1] = { s };
  t3_geometry *g = t3_extrude_geometry_new(ss, 1, &eo);
  t3_release(s);
  return g;
}

/* give one instance its own copy of a named material (to tint it alone: a frosted sleigh) */
typedef struct own_ctx { const char *name; t3_material *mine; } own_ctx;
static void own_visit(t3_object *o, void *u) {
  own_ctx *c = u;
  if (o->type != T3_MESH) return;
  t3_mesh *mesh = (t3_mesh *)o;
  for (int k = 0; k < mesh->material_count; k++)
    if (name_is(mesh->materials[k], c->name)) {
      if (!c->mine) c->mine = t3_material_clone(mesh->materials[k]);
      else t3_retain(c->mine);
      t3_release(mesh->materials[k]);
      mesh->materials[k] = c->mine;
    }
}
static t3_material *own_material(t3_object *root, const char *name) {
  own_ctx c = { name, NULL };
  if (root) t3_object_traverse(root, own_visit, &c);
  return c.mine;
}

static void build_sleighs(t3_object *parent, const sl_world *w) {
  for (int p = 0; p < SL_MAXP; p++) {
    sleigh_vis *v = &V.sl[p];
    memset(v, 0, sizeof *v);
    if (p >= w->players) continue;
    v->root = t3_group_new();
    t3_object_add(parent, v->root);
    t3_release(v->root);
    static const uint32_t PAINT[SL_MAXP] = { 0xC8141E, 0x1F4FD6, 0x15963E, 0x8130C8 }, COAT[SL_MAXP] = { 0x24406E, 0x8E2F3C, 0xC98A1E, 0x1E7A78 };
    swap sw[2] = { { "Paint", PAINT[p] }, { "Coat", COAT[p] } };
    v->body = place(v->root, M_SLEIGH, 0, 0, 0, 0, 1, sw, 2, NULL);
    v->paint = own_material(v->body, "Paint"), v->coat = own_material(v->body, "Coat");
    if (v->paint) v->paint_base = v->paint->color;
    if (v->coat) v->coat_base = v->coat->color;
    v->deer = place(v->root, M_REINDEER, 2.85f, 0.25f, 0, 0, 0.92f, sw, 1, NULL);
    static const char *const LEGS[4] = { "LegFL", "LegFR", "LegBL", "LegBR" };
    for (int k = 0; k < 4 && v->deer; k++) v->legs[k] = t3_object_get_by_name(v->deer, LEGS[k]);
    /* reins from the driver's hands to the reindeer's collar */
    t3_material *rm = std_mat(0x2A2420, 0.6);
    for (int s = -1; s <= 1; s += 2) {
      float ax = 2.3f, ay = 1.32f, bx = 3.55f, by = 1.78f, len = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
      t3_object *seg = add_mesh(v->root, t3_cylinder_geometry_new(0.016f, 0.016f, len, 4, 1, true), rm, (ax + bx) / 2, (ay + by) / 2, s * 0.22f);
      t3_object_set_rotation(seg, 0, 0, atan2f(by - ay, bx - ax) - PI / 2);
    }
    t3_release(rm);
    /* the landing marker: the player's shape, and a ring that turns gold over a chimney or a stocking */
    t3_material *mm = glow_mat(PLAYER_COLOR[p], 2.2f);
    v->marker = add_mesh(parent, marker_geometry(p), mm, 0, 0, 0);
    v->marker->cast_shadow = false;
    t3_release(mm);
    v->ring_mat = glow_mat(0xFFD34A, 3.0f);
    v->ring = add_mesh(v->marker, t3_torus_geometry_new(0.78f, 0.06f, 8, 32, 2 * PI), v->ring_mat, 0, 0, 0.06f);
    v->ring->cast_shadow = false;
    t3_release(v->ring_mat);
    t3_material *dm = glow_mat(PLAYER_COLOR[p], 1.6f);
    dm->transparent = true, dm->opacity = 0.75f;
    for (int k = 0; k < 12; k++) {
      v->arc[k] = add_mesh(parent, t3_sphere_geometry_new(0.09f, 8, 6), dm, 0, -50, 0);
      v->arc[k]->cast_shadow = false;
    }
    t3_release(dm);
  }
}

/* ── the street dressed: what a child looks at between deliveries ──── */

static uint32_t dress_rng;
static float dress_rand(void) {
  dress_rng ^= dress_rng << 13, dress_rng ^= dress_rng >> 17, dress_rng ^= dress_rng << 5;
  return (float)(dress_rng & 0xffffff) / 16777216.0f;
}
static float dress_range(float a, float b) { return a + (b - a) * dress_rand(); }

/* a waving child: the arm is hinged at the shoulder (models.py figure) */
static void add_kid(t3_object *S, float x, float z, float ry, int house) {
  static const int KIDS[3] = { M_KID_A, M_KID_B, M_KID_C };
  t3_object *o = place(S, KIDS[dress_rng % 3], x, 0, z, ry, 1.0f, NULL, 0, NULL);
  ground_note(o);
  if (o && V.nkids < (int)(sizeof V.kid_arm / sizeof V.kid_arm[0])) {
    V.kid_arm[V.nkids] = t3_object_get_by_name(o, "ArmWave");
    V.kid_house[V.nkids] = house;
    V.kid_phase[V.nkids] = dress_rand() * 6.28f;
    V.nkids++;
  }
}

/* footprints in the snow: pairs of little hollows along a wandering line from (x, z) */
static void footprints(t3_object *S, float x, float z, float dir, int n) {
  static t3_material *fm;
  if (!fm) fm = std_mat(0xAEBEDF, 0.95);
  float a = dir;
  for (int i = 0; i < n; i++) {
    a += dress_range(-0.25f, 0.25f);
    x += cosf(a) * 0.42f, z += sinf(a) * 0.42f;
    float side = i & 1 ? 0.12f : -0.12f;
    t3_object *p = add_mesh(S, t3_circle_geometry_new(0.1f, 10), fm, x - sinf(a) * side, 0.018f, z + cosf(a) * side);
    t3_object_set_rotation(p, -PI / 2, 0, -a);
    t3_object_set_scale(p, 1.5f, 0.8f, 1);
    p->receive_shadow = true, p->cast_shadow = false;
  }
}

/* chimney smoke: a slow soft plume from every house on the delivery row */
static void chimney_smoke(float x, float y, float z) {
  if (V.nsmoke >= SL_MAX_HOUSES) return;
  cw_node n = cw_node_new("GPUParticles3D", NULL);
  cw_node_add_child(level_node(), n);
  cw_node_set(n, "amount", cw_val_int(36));
  cw_node_set(n, "lifetime", cw_val_float(4.5f));
  cw_node_set(n, "preprocess", cw_val_float(4.5f));
  cw_node_set(n, "emission_shape", cw_val_enum("SPHERE"));
  cw_node_set(n, "emission_radius", cw_val_float(0.15f));
  cw_node_set(n, "direction", cw_val_vec3(0, 1, 0));
  cw_node_set(n, "spread", cw_val_float(12));
  cw_node_set(n, "speed_min", cw_val_float(0.5f));
  cw_node_set(n, "speed_max", cw_val_float(0.8f));
  cw_node_set(n, "gravity", cw_val_vec3(-0.18f, 0.12f, 0));
  cw_node_set(n, "damping", cw_val_float(0.1f));
  cw_node_set(n, "turbulence", cw_val_float(0.25f));
  cw_node_set(n, "size", cw_val_float(0.55f));
  cw_node_set(n, "size_random", cw_val_float(0.35f));
  cw_node_set(n, "size_curve", cw_val_string("0 0.35, 0.4 1, 1 1.8"));
  cw_node_set(n, "color", cw_val_color(0.78f, 0.82f, 0.95f, 0.32f));
  cw_node_set(n, "energy", cw_val_float(0.9f));
  cw_node_set(n, "blend", cw_val_enum("ALPHA"));
  cw_node_set(n, "color_ramp", cw_val_string("0 1 1 1 0, 0.15 1 1 1 1, 0.7 1 1 1 0.6, 1 1 1 1 0"));
  cw_node3d_set_position(n, (t3_vec3){ x, y + 0.35f, z });
  V.smoke[V.nsmoke++] = n;
}

/* which side of house i's path a child waves from (0: none), so the yard leaves that side open: no fence in front of
 * the child, the whole child in view from boots to mitten */
static int yard_kid_side(const sl_world *w, int i) {
  uint32_t hsh = ((uint32_t)i * 2654435761u) ^ ((uint32_t)w->seed * 40503u + 7u);
  hsh ^= hsh >> 15, hsh *= 2246822519u, hsh ^= hsh >> 13;
  if (hsh % 100u >= 55u) return 0;
  int taken = (i * 7 + w->seed) % 5 == 1 ? (i & 1 ? -1 : 1) : (i * 3 + w->seed) % 7 == 2 ? 1 : 0; /* the yard's snowman or bench */
  return taken > 0 ? -1 : taken < 0 ? 1 : ((hsh >> 8) & 1 ? -1 : 1);
}

static void dress_street(t3_object *S, const sl_world *w) {
  dress_rng = (uint32_t)w->seed * 2654435761u + 977u * (uint32_t)(w->street + 1);
  if (!dress_rng) dress_rng = 1;
  /* the yards before the delivery row: garden lights by the walls, children waving beside the path (the side no
   * snowman or bench took), now and then a sled, and carollers singing in a gap between two houses */
  float x0 = -60, x1 = w->end_x + 60;
  int carol_left = 1 + (w->street >= 3);
  for (int i = 0; i < w->nhouses; i++) {
    const sl_house *h = &w->houses[i];
    const sl_house_dims *d = &SL_DIMS[h->kind];
    for (int s = -1; s <= 1; s += 2)
      if (dress_rand() < 0.6f) ground_note(place(S, M_BUSH, h->x + s * (d->half_w - 0.9f), 0, 3.25f, 0, dress_range(0.5f, 0.65f), NULL, 0, NULL));
    if (yard_kid_side(w, i)) {
      float s = (float)yard_kid_side(w, i);
      float kx = h->x + d->door_dx + s * 1.5f;
      add_kid(S, kx, 3.4f, dress_range(-0.25f, 0.25f), i);
      footprints(S, kx + s * 0.2f, 3.7f, s > 0 ? 0.2f : PI - 0.2f, 7);
      if (dress_rand() < 0.35f) ground_note(place(S, M_SLED, kx + s * 1.1f, 0, 3.9f, s * 0.4f, 0.95f, NULL, 0, NULL));
    }
    /* carollers in the gap after this house when it holds no stocking line and no lamp */
    if (carol_left > 0 && (i & 1) && i + 1 < w->nhouses && dress_rand() < 0.45f) { /* odd gaps: no street lamp there (sl_start) */
      float gx0 = h->x + d->half_w, gx1 = w->houses[i + 1].x - SL_DIMS[w->houses[i + 1].kind].half_w;
      bool stock = false;
      for (int k = 0; k < w->nstockings; k++) stock |= w->stockings[k].x > gx0 - 0.5f && w->stockings[k].x < gx1 + 0.5f;
      if (!stock && gx1 - gx0 > 4.4f) {
        carol_left--;
        ground_note(place(S, M_CAROLERS, (gx0 + gx1) * 0.5f, 0, 3.6f, -0.1f, 1.0f, NULL, 0, NULL));
        footprints(S, (gx0 + gx1) * 0.5f + 1.0f, 4.0f, 0.3f, 9);
      }
    }
    chimney_smoke(h->x + d->chim_dx, d->chim_y, d->chim_dz);
  }
  /* before the first house and after the last: a little park as full as a yard, so a street never opens on bare snow:
   * a row of pines at the back with a fence before them, lit garden bushes, lamps with their warm pools, and in
   * between a snowman with children, a bench, a sled, carollers (once a park) */
  if (w->nhouses > 0) {
    const sl_house *first = &w->houses[0], *last = &w->houses[w->nhouses - 1];
    float spans[2][2] = { { -40.0f, first->x - SL_DIMS[first->kind].half_w - 2.0f }, { last->x + SL_DIMS[last->kind].half_w + 3.0f, w->end_x + 40.0f } };
    for (int k = 0; k < 2; k++) {
      float lamp_at = -1e9f;
      int carols = 1, turn = (int)(dress_rand() * 5);
      /* the back: pines, some tall, now and then two together */
      for (float x = spans[k][0]; x < spans[k][1] + 1.0f; x += dress_range(3.2f, 4.6f)) {
        ground_note(place(S, dress_rand() < 0.25f ? M_PINE_TALL : M_PINE, x, 0, dress_range(-3.0f, -1.2f), x, dress_range(0.8f, 1.2f), NULL, 0, NULL));
        if (dress_rand() < 0.2f) ground_note(place(S, M_PINE, x + 1.6f, 0, dress_range(-0.6f, 0.0f), x * 1.7f, dress_range(0.6f, 0.8f), NULL, 0, NULL));
      }
      /* a fence before the pines (behind everything else, so no child stands behind it), a gap now and then */
      for (float x = spans[k][0] + 2.0f; x + 2.0f < spans[k][1]; x += 4.0f)
        if (dress_rand() < 0.8f) ground_note(place(S, M_FENCE, x, 0, 0.9f, 0, 1, NULL, 0, NULL));
      /* the middle: one thing every few metres, taking turns so no two neighbours are alike */
      for (float x = spans[k][0] + dress_range(0.5f, 1.5f); x < spans[k][1]; x += dress_range(3.0f, 4.2f)) {
        ground_note(place(S, M_BUSH, x + dress_range(-0.8f, 0.8f), 0, dress_range(1.6f, 2.4f), 0, dress_range(0.6f, 0.9f), NULL, 0, NULL));
        if (x - lamp_at > 9.0f) {
          lamp_at = x;
          ground_note(place(S, M_LAMP, x + 1.2f, 0, 4.4f, 0, 1, NULL, 0, NULL));
          add_light(x + 1.2f, 4.0f, 4.4f, 1.0f, 0.72f, 0.42f, 10.0f, 11.0f);
          ground_glow(S, x + 1.2f, 4.4f, 3.4f, (t3_color){ 0.42f, 0.27f, 0.11f });
          continue;
        }
        switch (turn++ % 5) {
        case 0:
          ground_note(place(S, M_SNOWMAN, x, 0, 2.5f, dress_range(-0.4f, 0.4f), 1.0f, NULL, 0, NULL));
          add_kid(S, x + 1.2f, 3.3f, dress_range(-0.3f, 0.3f), -1);
          if (dress_rand() < 0.6f) add_kid(S, x - 1.2f, 3.2f, dress_range(-0.3f, 0.3f), -1);
          footprints(S, x + 0.9f, 3.6f, dress_range(-0.5f, 0.5f), 10);
          break;
        case 1:
          ground_note(place(S, M_BENCH, x, 0, 2.9f, 0, 1, NULL, 0, NULL));
          ground_note(place(S, M_BUSH, x + 1.4f, 0, 2.6f, 0, 0.7f, NULL, 0, NULL));
          break;
        case 2:
          ground_note(place(S, M_SLED, x, 0, 3.5f, dress_range(-0.6f, 0.6f), 1.0f, NULL, 0, NULL));
          add_kid(S, x - 0.9f, 3.2f, dress_range(-0.3f, 0.3f), -1);
          footprints(S, x - 0.4f, 3.6f, PI + dress_range(-0.4f, 0.4f), 12);
          break;
        case 3:
          if (carols-- > 0) { ground_note(place(S, M_CAROLERS, x, 0, 3.0f, -0.1f, 1.0f, NULL, 0, NULL)); x += 1.5f; }
          else ground_note(place(S, M_SNOWMAN, x, 0, 2.6f, dress_range(-0.4f, 0.4f), 0.85f, NULL, 0, NULL));
          break;
        default:
          ground_note(place(S, M_PINE, x, 0, dress_range(1.8f, 2.3f), x, dress_range(0.55f, 0.75f), NULL, 0, NULL));
          ground_note(place(S, M_BUSH, x + 1.0f, 0, 3.0f, 0, 0.65f, NULL, 0, NULL));
          break;
        }
      }
    }
  }
  /* the middle band behind the delivery row: little pines, lit gardens and lamps on the back lanes */
  for (float x = x0 + dress_range(0, 6); x < x1; x += dress_range(4, 9)) {
    float z = dress_range(-18.5f, -6.5f), k = dress_rand();
    if (w->street == 2) break; /* the harbour: water behind the row */
    if (k < 0.5f) ground_note(place(S, M_PINE, x, 0, z, x, dress_range(0.7f, 1.2f), NULL, 0, NULL));
    else if (k < 0.75f) ground_note(place(S, M_BUSH, x, 0, z, 0, dress_range(0.7f, 1.0f), NULL, 0, NULL));
    else if (k < 0.88f) {
      ground_note(place(S, M_LAMP, x, 0, z, 0, 1, NULL, 0, NULL));
      add_light(x, 4.0f, z, 1.0f, 0.72f, 0.42f, 9.0f, 10.0f);
      ground_glow(S, x, z, 3.2f, (t3_color){ 0.36f, 0.22f, 0.09f });
    } else ground_note(place(S, M_SNOWMAN, x, 0, z, dress_range(-0.5f, 0.5f), 0.9f, NULL, 0, NULL));
  }
}

/* children wave, and wave harder the moment their house lights up */
static void dress_tick(const sl_world *w) {
  for (int i = 0; i < V.nkids; i++) {
    if (!V.kid_arm[i]) continue;
    int h = V.kid_house[i];
    float lit = h >= 0 && h < SL_MAX_HOUSES ? V.houses[h].lit : 0.6f; /* the park's children wave from the start */
    float amp = 0.25f + 0.35f * lit, speed = 0.1f + 0.08f * lit;
    t3_object_set_rotation(V.kid_arm[i], 0, 0, amp * sinf(V.ticks * speed + V.kid_phase[i]) - 0.15f);
  }
  (void)w;
}

void world_build(const sl_world *w) {
  free_street();
  V.street = t3_group_new();
  t3_object_add(cw_node3d_object(level_node()), V.street);
  t3_release(V.street);
  t3_object *S = V.street;
  V.built_street = w->street, V.built_seed = w->seed;
  /* ground, street and sidewalk */
  float x0 = -80, x1 = w->end_x + 120;
  t3_material *snow = std_mat(0xEEF3FF, 0.85);
  add_mesh(S, quad_geometry(x0, x1, -260, 60, 0), snow, 0, 0, 0)->receive_shadow = true;
  t3_material *road = std_mat(0xAEB8D2, 0.8), *walk = std_mat(0xD7DFF0, 0.85), *rut = std_mat(0x8F9AB8, 0.75);
  add_mesh(S, quad_geometry(x0, x1, 7.2f, 13.0f, 0.015f), road, 0, 0, 0)->receive_shadow = true;
  add_mesh(S, quad_geometry(x0, x1, 6.0f, 7.2f, 0.03f), walk, 0, 0, 0)->receive_shadow = true;
  for (int r = 0; r < 2; r++) add_mesh(S, quad_geometry(x0, x1, 8.6f + r * 2.2f, 9.0f + r * 2.2f, 0.02f), rut, 0, 0, 0)->receive_shadow = true;
  t3_release(road), t3_release(walk), t3_release(rut);
  /* the hills far behind, with forests on them */
  t3_material *hill = std_mat(0xDCE4F8, 0.9);
  float back = w->street == 2 ? -80.0f : 0.0f; /* the harbour's bay pushes the hills back */
  add_mesh(S, ridge_geometry(x0 - 200, x1 + 200, -240 + back, -120 + back, 38, (float)w->street), hill, 0, 0, 0)->receive_shadow = true;
  add_mesh(S, ridge_geometry(x0 - 300, x1 + 300, -420 + back, -230 + back, 80, 2.0f + w->street), hill, 0, 0, 0);
  t3_release(hill);
  t3_release(snow);
  for (float x = x0; x < x1; x += 7.5f) {
    float z = -128 - 6 * sinf(x * 0.7f) + back;
    t3_object *t = place(S, M_PINE, x + 3 * sinf(x), 0, z, x, 1.3f + 0.4f * sinf(x * 1.7f), NULL, 0, NULL);
    if (t) t3_object_traverse(t, no_shadow_cast, NULL);
  }
  /* the background rows (the harbor's far row is the water, its boats and a lighthouse) */
  for (int i = 0; i < w->nbg; i++) {
    const sl_bg *b = &w->bg[i];
    if (w->street == 2) continue; /* the harbour: water behind the row */
    house_at(S, b->kind, b->palette, b->x, b->z, b->scale, NULL, false);
  }
  if (w->street == 2) {
    /* the harbour: the houses stand on a stone quay with the water right behind them, boats at their moorings, a
     * lighthouse out on the point and the lights of the far shore across the bay */
    t3_material *water = t3_mesh_standard_material_new(0xffffff);
    water->color = hexc(0x14245A), water->roughness = 0.12f, water->metalness = 0.2f;
    add_mesh(S, quad_geometry(x0 - 200, x1 + 200, -190, -4.2f, 0.05f), water, 0, 0, 0)->receive_shadow = true;
    t3_release(water);
    t3_material *quay = std_mat(0x8A8F99, 0.9);
    add_mesh(S, quad_geometry(x0, x1, -4.4f, -3.0f, 0.1f), quay, 0, 0, 0)->receive_shadow = true;
    t3_release(quay);
    for (float x = 6; x < w->end_x + 20; x += 22) place(S, M_DOCK, x, 0, -6.5f, 0, 1, NULL, 0, NULL);
    for (float x = 14; x < w->end_x + 20 && V.nboats < 8; x += w->end_x / 7.0f) {
      static const uint32_t HULL[4] = { 0x2F6FA8, 0xC8303A, 0x2E8B57, 0xE0A93B };
      swap sw[1] = { { "Wall", HULL[V.nboats % 4] } };
      V.boats[V.nboats] = place(S, M_BOAT, x, -0.35f, -10.0f - (V.nboats % 3) * 5.0f, (V.nboats % 2) ? PI : 0, 1.5f, sw, 1, NULL);
      V.nboats++;
    }
    for (int k = 0; k < 2; k++) {
      float lx = w->end_x * (0.3f + 0.5f * k);
      place(S, M_LIGHTHOUSE, lx, 0, -70, 0, 1.5f, NULL, 0, NULL);
      add_light(lx, 22, -68, 1, 0.85f, 0.55f, 40, 40);
      t3_object *g = radial_glow(S, 5.0f, (t3_color){ 0.5f, 0.4f, 0.22f }, lx, 19.5f, -68.5f, 40);
      g->render_order = 5;
    }
    dress_rng = 4242u;
    /* the far shore: little houses with lit windows and pines along the water's edge */
    for (float x = x0 - 160; x < x1 + 160; x += dress_range(10, 18)) {
      static const int FAR[3] = { HK_COTTAGE, HK_DORMER, HK_TWOSTORY };
      house_at(S, FAR[(int)(dress_rand() * 3) % 3], (int)(dress_rand() * 8), x, -192 + dress_range(-3, 3), 1.2f, NULL, false);
      place(S, M_PINE, x + 6, 0, -196, x, 1.8f, NULL, 0, NULL);
    }
    /* the moon's path on the water (moved under the moon each frame: world_view) */
    V.glitter = moon_glitter(S);
  }
  /* the delivery row */
  for (int i = 0; i < w->nhouses; i++) {
    const sl_house *h = &w->houses[i];
    house_at(S, h->kind, h->palette, h->x, 0, 1, &V.houses[i], true);
    if (i == 0 && V.lift > 0 && V.houses[0].root) t3_object_set_position(V.houses[0].root, h->x, V.lift, 0); /* the control */
    const sl_house_dims *d = &SL_DIMS[h->kind];
    /* yards: fences either side of the path, now and then a snowman or a bench */
    float fz = d->door_z + 0.9f;
    for (int s = -1; s <= 1; s += 2) {
      float fx = h->x + d->door_dx + s * 2.9f;
      if (fabsf(fx - h->x) + 2.0f < d->yard + 0.3f && yard_kid_side(w, i) != s) ground_note(place(S, M_FENCE, fx, 0, fz, 0, 1, NULL, 0, NULL));
    }
    if ((i * 7 + w->seed) % 5 == 1) ground_note(place(S, M_SNOWMAN, h->x + d->door_dx + (i & 1 ? -2.2f : 2.2f), 0, fz - 1.4f, (float)i, 0.9f, NULL, 0, NULL));
    else if ((i * 3 + w->seed) % 7 == 2) ground_note(place(S, M_BENCH, h->x + d->door_dx + 2.3f, 0, fz - 1.2f, 0, 1, NULL, 0, NULL));
  }
  dress_street(S, w);
  /* trees in the gaps */
  for (int i = 0; i < w->ntrees; i++) {
    const sl_tree *t = &w->trees[i];
    int model = t->kind == TREE_BIG ? M_BIG_TREE : t->kind == TREE_TALL ? M_PINE_TALL : M_PINE;
    swap_ctx own = { 0 };
    t3_object *o = place(S, model, t->x, 0, t->z, t->kind == TREE_BIG ? 0.0f : t->x * 0.37f, t->scale, NULL, 0, t->kind == TREE_BIG ? &own : NULL);
    V.trees[i] = o;
    ground_note(o);
    for (int j = 0; j < own.nown && j < 5; j++) V.tree_bulbs[i][j] = own.own[j], t3_release(own.own[j]);
  }
  /* stocking lines */
  for (int i = 0; i < w->nstockings;) {
    int n = 1;
    while (i + n < w->nstockings && w->stockings[i + n].x - w->stockings[i + n - 1].x < 3.0f) n++;
    stocking_line(S, w, i, n);
    i += n;
  }
  /* street lamps along the front, each a warm light */
  for (int i = 0; i < w->nlamps; i++) {
    ground_note(place(S, M_LAMP, w->lamps[i], 0, 5.3f, 0, 1, NULL, 0, NULL));
    add_light(w->lamps[i], 4.0f, 5.3f,  1.0f, 0.72f, 0.42f, 12.0f, 12.0f);
    ground_glow(S, w->lamps[i], 5.6f, 3.6f, (t3_color){ 0.42f, 0.27f, 0.11f });
  }
  /* the air */
  for (int i = 0; i < w->ngeese; i++) {
    t3_object *o = place(S, M_GOOSE, 0, -50, 0, PI, 0.85f, NULL, 0, NULL);
    V.geese[i] = o;
    V.wings[i][0] = o ? t3_object_get_by_name(o, "WingL") : NULL;
    V.wings[i][1] = o ? t3_object_get_by_name(o, "WingR") : NULL;
  }
  for (int i = 0; i < w->nclouds; i++) {
    V.clouds[i] = place(S, M_CLOUD, w->clouds[i].x, w->clouds[i].y - 0.4f, -0.5f, 0, 0.9f, NULL, 0, NULL);
    if (V.clouds[i]) t3_object_traverse(V.clouds[i], no_shadow_cast, NULL);
  }
  static t3_material *star_glow;
  if (!star_glow) star_glow = glow_mat(0xFFC22E, 1.35f);
  swap star_sw[1] = { { "StarGold", 0, star_glow } };
  for (int i = 0; i < w->nstars; i++) V.stars[i] = place(S, M_STAR, w->stars[i].x, w->stars[i].y, 0, 0, 1.3f, star_sw, 1, NULL);
  for (int i = 0; i < w->nwind; i++) make_wind(&w->wind[i]);
  /* presents in flight (a wrap per player, a glowing one for star power) */
  for (int k = 0; k < SL_MAX_PRESENTS; k++) {
    t3_object *o = place(S, M_PRESENT, 0, -50, 0, 0, WORLD_PRESENT_K, NULL, 0, NULL);
    V.presents[k] = o;
    if (o) o->visible = false;
  }
  if (!V.wrap[0]) {
    t3_object *probe = instance(M_PRESENT);
    t3_material *src = NULL;
    for (int i = 0; probe && i < probe->child_count && !src; i++) {
      t3_object *c = probe->children[i];
      if (c->type == T3_MESH)
        for (int k = 0; k < ((t3_mesh *)c)->material_count; k++)
          if (name_is(((t3_mesh *)c)->materials[k], "Wrap")) src = ((t3_mesh *)c)->materials[k];
    }
    for (int p = 0; p < SL_MAXP && src; p++) {
      /* each player's colour, glowing a little of itself so a present reads against the night from across a room */
      V.wrap[p] = recolour(src, PLAYER_COLOR[p]);
      V.wrap[p]->emissive = hexc(PLAYER_COLOR[p]), V.wrap[p]->emissive_intensity = 0.45f;
      V.wrap[p]->version++;
    }
    if (src) {
      V.wrap_glow = t3_material_clone(src);
      V.wrap_glow->color = hexc(0xFFD34A);
      V.wrap_glow->emissive = hexc(0xFFB020);
      V.wrap_glow->emissive_intensity = 1.6f;
    }
    if (probe) t3_release(probe);
  }
  build_sleighs(S, w);
  V.glow_level = V.tree_level = 0;
}

static bool hide_markers;
void world_set_markers(bool show);
/* ── each tick ──────────────────────────────────────────────────────── */

static void set_present_wrap(t3_object *o, t3_material *m) {
  if (!o || !m) return;
  for (int i = 0; i < o->child_count; i++) {
    t3_object *c = o->children[i];
    if (c->type != T3_MESH) continue;
    t3_mesh *mesh = (t3_mesh *)c;
    for (int k = 0; k < mesh->material_count; k++)
      if (mesh->materials[k]->name && !strncmp(mesh->materials[k]->name, "Wrap", 4) && mesh->materials[k] != m) {
        t3_retain(m);
        t3_release(mesh->materials[k]);
        mesh->materials[k] = m;
      }
  }
}

static cw_node node(const char *name) { return world_node(name); }

static void burst(int system, float x, float y, float z) {
  char name[16];
  snprintf(name, sizeof name, "Sparkles%d", system);
  cw_particles_burst(node(name), (t3_vec3){ x, y, z }, (t3_vec3){ 0, 1, 0 });
}
static void puff(float x, float y, float z) { cw_particles_burst(node("Puffs"), (t3_vec3){ x, y, z }, (t3_vec3){ 0, 1, 0 }); }
/* a soft sparkle left behind a falling present, and the big sparkles that pour out of a chimney */
static void trail(float x, float y, float z) { cw_particles_burst(node("Trail"), (t3_vec3){ x, y, z }, (t3_vec3){ 0, 1, 0 }); }
static void fountain(float x, float y, float z) { cw_particles_burst(node("Fountain"), (t3_vec3){ x, y, z }, (t3_vec3){ 0, 1, 0 }); }
/* a present landed on house i: its windows, porch and string lights swell warm (k: how big), then settle lit */
static void celebrate(int i, float k) {
  if (i < 0 || i >= SL_MAX_HOUSES) return;
  house_vis *hv = &V.houses[i];
  hv->cel_tick = V.ticks, hv->cel_k = k, hv->cel_seen = false;
}
/* the swell's shape: up over 8 ticks, then down slowly over about a second (a swell, never a flash) */
static float swell_at(const house_vis *hv) {
  if (hv->cel_tick < 0) return 0;
  float t = (float)(V.ticks - hv->cel_tick);
  return hv->cel_k * (t < 8 ? t / 8.0f : expf(-(t - 8) / 30.0f));
}

static float ease(float a, float b, float k) { return a + (b - a) * k; }

void world_tick(const sl_world *w) {
  V.ticks++;
  /* events: bursts and puffs where things land */
  for (int i = 0; i < w->nevents; i++) {
    const sl_event *e = &w->events[i];
    int sys = e->player >= 0 && e->player < SL_MAXP ? e->player : 4;
    switch (e->kind) {
    case EV_CHIMNEY:
      /* the biggest: sparkles pour up out of the chimney for half a second, snow puffs off the roof, the house swells */
      burst(sys, e->x, e->y + 0.3f, e->z); burst(4, e->x, e->y + 0.6f, e->z);
      if (V.nfount < 12) V.fount[V.nfount++] = (typeof(V.fount[0])){ e->x, e->y + 0.2f, e->z, sys, 0 };
      puff(e->x - 0.9f, e->y - 0.6f, e->z + 0.9f), puff(e->x + 0.9f, e->y - 0.6f, e->z + 0.9f);
      celebrate(e->index, 1.0f);
      break;
    case EV_ROOF:
      /* on the roof: a puff of snow where it touched, and the house swells warm while it slides down to the door */
      puff(e->x, e->y + 0.2f, 0.4f), puff(e->x, e->y + 0.2f, 1.2f);
      celebrate(e->index, 0.7f);
      break;
    case EV_STOCKING:
      burst(sys, e->x, e->y, 0.4f);
      if (e->index >= 0 && V.stocking_fill[e->index]) V.stocking_fill[e->index]->visible = true, V.stocking_swell[e->index] = 1;
      break;
    case EV_DOOR: {
      puff(e->x, 0.3f, e->z), puff(e->x, 0.5f, e->z + 0.6f);
      burst(sys, e->x, 0.8f, e->z); burst(4, e->x, 1.2f, e->z);
      if (!e->arrived) celebrate(e->index, 0.7f); /* in the yard (one down from the roof swelled it already) */
      house_vis *hv = e->index >= 0 ? &V.houses[e->index] : NULL;
      if (hv && hv->root && hv->ndoor < 8) {
        /* the present stays on the doorstep: a little pile grows */
        const sl_house *h = &w->houses[e->index];
        const sl_house_dims *d = &SL_DIMS[h->kind];
        int k = hv->ndoor++;
        float ox = (k % 4 - 1.5f) * 0.62f, oy = (float)(k / 4) * 0.55f;
        t3_object *o = place(V.street, M_PRESENT, h->x + d->door_dx + ox, 0.3f + oy, d->door_z - 1.3f, (float)k * 0.7f, 0.8f, NULL, 0, NULL);
        set_present_wrap(o, V.wrap[sys < 4 ? sys : 0]);
        hv->door_pile[k] = o;
      }
      break;
    }
    case EV_POOF: puff(e->x, 0.25f, e->z); break;
    case EV_STAR: burst(4, e->x, e->y, 0); burst(sys, e->x, e->y, 0); break;
    case EV_TREE_STAR: burst(4, e->x, e->y, 0.5f); burst(4, e->x, e->y - 3, 0.5f); break;
    case EV_BUMP_TREE: puff(e->x, e->y - 1, e->z + 1.5f); break;
    case EV_CLOUD: puff(e->x, e->y, 0.5f); break;
    default: break;
    }
  }
  /* chimney fountains: a burst every third tick for half a second */
  for (int i = 0; i < V.nfount; i++) {
    typeof(V.fount[0]) *f = &V.fount[i];
    if (f->age % 3 == 0) fountain(f->x, f->y, f->z);
    if (f->age % 9 == 4) burst(f->sys, f->x, f->y + 0.4f, f->z);
    if (++f->age > 30) V.fount[i--] = V.fount[--V.nfount];
  }
  /* houses: a lit house's windows swell warm and its string lights come on; each present that lands on one swells it
   * again, warm on the snow in front, then it settles lit */
  float glow = 0;
  for (int i = 0; i < w->nhouses; i++) {
    house_vis *hv = &V.houses[i];
    float want = w->houses[i].delivered ? 1.0f : 0.0f;
    hv->lit = want > hv->lit ? fminf(want, hv->lit + 1.0f / 10.0f) : hv->lit;
    float sw = swell_at(hv);
    bool active = hv->cel_tick >= 0 && V.ticks - hv->cel_tick < 200;
    /* how much light the house gives now, for the flash meter: the settled glow and the swell on top */
    if (active) glow = fmaxf(glow, fminf(1, 0.6f * hv->lit + 0.4f * sw));
    if (hv->cel_tick >= 0 && !hv->cel_seen && hv->lit >= 0.9f && sw >= 0.9f * hv->cel_k) {
      hv->cel_seen = true, V.cel_delay = V.ticks - hv->cel_tick, V.cel_count++;
    }
    if (hv->glow) {
      /* dark glass until the house gets its present, then warm gold */
      t3_color dark = { 0.035f, 0.045f, 0.09f }, warm = { 1.0f, 0.68f, 0.3f };
      hv->glow->color = (t3_color){ dark.r + (warm.r - dark.r) * hv->lit, dark.g + (warm.g - dark.g) * hv->lit, dark.b + (warm.b - dark.b) * hv->lit };
      hv->glow->emissive_intensity = 0.02f + 5.4f * hv->lit + 5.0f * sw;
      hv->glow->version++;
    }
    if (hv->porch.id) cw_node_set(hv->porch, "energy", cw_val_float(16.0f * hv->lit + 30.0f * sw));
    if (hv->window.id) cw_node_set(hv->window, "energy", cw_val_float(10.0f * hv->lit + 16.0f * sw));
    if (hv->pool) { float l = hv->lit + 0.9f * sw; hv->pool->color = (t3_color){ l, l, l }; hv->pool->version++; }
    for (int b = 0; b < 4; b++)
      if (hv->bulb[b]) { hv->bulb[b]->emissive_intensity = 7.0f * hv->lit + 6.0f * sw; hv->bulb[b]->version++; }
  }
  V.glow_level = glow;
  /* the big tree lights up when its star is flown through */
  float tree = 0;
  for (int i = 0; i < w->ntrees; i++) {
    if (w->trees[i].kind != TREE_BIG) continue;
    float before = V.tree_lit[i];
    if (w->trees[i].lit) V.tree_lit[i] = fminf(1, V.tree_lit[i] + 1.0f / 40.0f);
    if (V.tree_lit[i] != before) tree = V.tree_lit[i];
    for (int j = 0; j < 5; j++)
      if (V.tree_bulbs[i][j]) { V.tree_bulbs[i][j]->emissive_intensity = 0.25f + 4.0f * V.tree_lit[i]; V.tree_bulbs[i][j]->version++; }
  }
  V.tree_level = tree;
  dress_tick(w);
  /* stockings swing; a filled one stays plump */
  for (int i = 0; i < w->nstockings; i++) {
    t3_object *o = V.stockings[i];
    if (!o) continue;
    float sw = V.stocking_swell[i];
    V.stocking_swell[i] *= 0.97f;
    float s = 0.9f * (1 + 0.15f * (w->stockings[i].filled ? 1 : 0) + 0.15f * sw);
    t3_object_set_scale(o, s, s, s);
    t3_object_set_rotation(o, 0, 0, 0.25f * sw * sinf(V.ticks * 0.25f) + 0.04f * sinf(V.ticks * 0.03f + i));
  }
  /* geese, clouds, stars */
  for (int i = 0; i < w->ngeese; i++) {
    t3_object *o = V.geese[i];
    if (!o) continue;
    const sl_goose *g = &w->geese[i];
    o->visible = g->active;
    if (!g->active) continue;
    t3_object_set_position(o, g->x, g->y, -0.2f);
    float f = sinf(V.ticks * 0.22f + g->flap) * 0.75f;
    if (V.wings[i][0]) t3_object_set_rotation(V.wings[i][0], f, 0, 0);
    if (V.wings[i][1]) t3_object_set_rotation(V.wings[i][1], -f, 0, 0);
  }
  for (int i = 0; i < w->nstars; i++) {
    t3_object *o = V.stars[i];
    if (!o) continue;
    o->visible = !w->stars[i].taken;
    t3_object_set_position(o, w->stars[i].x, w->stars[i].y + 0.25f * sinf(V.ticks * 0.05f + i), 0);
    t3_object_set_rotation(o, 0, 0.5f * sinf(V.ticks * 0.05f + i), 0);
  }
  for (int i = 0; i < V.nboats; i++)
    if (V.boats[i]) t3_object_set_rotation(V.boats[i], 0.03f * sinf(V.ticks * 0.03f + i), V.boats[i]->rotation.y, 0.04f * sinf(V.ticks * 0.025f + i * 2));
  /* presents in flight: big, in the player's colour, turning slowly as they fall with a soft sparkle trail; a squash
   * where they land; down a roof they slide and hop onto the doorstep */
  for (int k = 0; k < SL_MAX_PRESENTS; k++) {
    t3_object *o = V.presents[k];
    const sl_present *pr = &w->presents[k];
    if (!o) continue;
    if (pr->state != V.present_state[k]) {
      /* it landed (on a roof, down a chimney, in a stocking, in the snow) or set off: the squash starts */
      V.present_land[k] = pr->state == PS_FALL || pr->state == PS_FREE ? -1 : 0;
      V.present_state[k] = pr->state;
    } else if (V.present_land[k] >= 0) V.present_land[k]++;
    bool show = pr->state == PS_FALL || pr->state == PS_SLIDE || (pr->state == PS_CHIMNEY && pr->age < 16) || (pr->state == PS_POOF && pr->age < 40);
    o->visible = show;
    if (!show) continue;
    set_present_wrap(o, pr->glow ? V.wrap_glow : V.wrap[pr->owner & 3]);
    float half = WORLD_PRESENT_SIZE * 0.5f;
    float y = pr->y + half * 0.85f, z = pr->state == PS_FALL ? 0.2f : pr->z;
    if (pr->state == PS_CHIMNEY) y = pr->y + half - pr->age * 0.09f; /* sinks into the flue */
    if (pr->state == PS_POOF) y = 0.25f + half * 0.85f - pr->age * 0.006f;
    t3_object_set_position(o, pr->x, y, z);
    float spin = 0, tip = 0;
    if (pr->state == PS_FALL) spin = pr->age * 0.07f * (pr->owner & 1 ? 1 : -1), tip = 0.25f * sinf(pr->age * 0.11f + k);
    if (pr->state == PS_SLIDE) tip = pr->age > 16 ? (pr->age - 16) * 0.35f : -0.35f; /* tipped down the slope, then a tumble off the eave */
    t3_object_set_rotation(o, tip, spin, tip * 0.4f);
    /* the squash: flattened and wide the moment it lands, back to its shape with a little bounce */
    float sq = 0, s = WORLD_PRESENT_K;
    int la = V.present_land[k];
    if (la >= 0 && la < 14) sq = 0.38f * cosf(la * 0.45f) * expf(-la / 5.0f);
    if (pr->state == PS_CHIMNEY) s *= fmaxf(0.55f, 1.0f - pr->age / 28.0f);
    t3_object_set_scale(o, s * (1 + 0.6f * sq), s * (1 - sq), s * (1 + 0.6f * sq));
    /* the trail: a few soft sparkles every other tick while it falls */
    if (pr->state == PS_FALL && (pr->age + k) % 2 == 0) trail(pr->x, y, z - 0.3f);
  }
  /* the sleighs */
  for (int p = 0; p < w->players && p < SL_MAXP; p++) {
    sleigh_vis *v = &V.sl[p];
    const sl_sleigh *s = &w->sleighs[p];
    if (!v->root) continue;
    float x = w->scroll + s->sx, lane = 0.5f - 0.35f * p;
    t3_object_set_scale(v->root, SL_SLEIGH_K, SL_SLEIGH_K, SL_SLEIGH_K);
    v->phase += 0.2f + 0.02f * fabsf(s->vx);
    v->spin = s->wobble > 0 ? v->spin + 0.28f : ease(v->spin, roundf(v->spin / (2 * PI)) * 2 * PI, 0.2f);
    float bob = 0.05f * sinf(v->phase * 0.5f + p);
    t3_object_set_position(v->root, x, s->sy + bob, lane);
    t3_object_set_rotation(v->root, v->spin, 0, s->vy * 0.012f - s->vx * 0.004f); /* a little climb and dive (sl_sim's SL_APART_Y room) */
    for (int k = 0; k < 4; k++)
      if (v->legs[k]) t3_object_set_rotation(v->legs[k], 0, 0, 0.55f * sinf(v->phase + (k >= 2 ? PI * 0.85f : 0) + (k & 1) * 0.35f));
    if (v->deer) t3_object_set_position(v->deer, 2.85f, 0.25f + 0.1f * sinf(v->phase * 2), 0);
    /* frost: in a snow cloud the sleigh and its driver frost over white-blue, glittering, and thaw as it flies on */
    float fw = s->frost > 0 ? 1.0f : 0.0f;
    v->frost += (fw - v->frost) * (fw > v->frost ? 0.2f : 0.03f);
    t3_color ice = { 0.72f, 0.86f, 1.0f };
    if (v->paint) {
      v->paint->color = (t3_color){ v->paint_base.r + (ice.r - v->paint_base.r) * v->frost * 0.8f, v->paint_base.g + (ice.g - v->paint_base.g) * v->frost * 0.8f, v->paint_base.b + (ice.b - v->paint_base.b) * v->frost * 0.8f };
      v->paint->emissive = (t3_color){ 0.25f * v->frost, 0.4f * v->frost, 0.6f * v->frost }, v->paint->emissive_intensity = 1;
      v->paint->version++;
    }
    if (v->coat) {
      v->coat->color = (t3_color){ v->coat_base.r + (ice.r - v->coat_base.r) * v->frost * 0.7f, v->coat_base.g + (ice.g - v->coat_base.g) * v->frost * 0.7f, v->coat_base.b + (ice.b - v->coat_base.b) * v->frost * 0.7f };
      v->coat->version++;
    }
    if (s->frost > 0 && (V.ticks + p * 5) % 9 == 0) cw_particles_burst(node("Frost"), (t3_vec3){ x + 1.2f * SL_SLEIGH_K, s->sy + 1.2f * SL_SLEIGH_K, lane + 0.6f }, (t3_vec3){ 0, 1, 0 });
    /* the marker and its arc */
    bool on = s->mark_kind == PS_CHIMNEY || s->mark_kind == PS_STOCKING;
    float my = s->mark_y + (s->mark_kind == PS_CHIMNEY ? 0.9f : s->mark_kind == PS_STOCKING ? 0.0f : 0.7f);
    t3_object_set_position(v->marker, s->mark_x, my + 0.08f * sinf(V.ticks * 0.08f + p), s->mark_z + 0.6f);
    float ms = on ? 1.15f : 0.85f;
    t3_object_set_scale(v->marker, ms, ms, ms);
    v->ring->visible = on;
    v->marker->visible = !w->done && !hide_markers;
    for (int k = 0; k < 12; k++) {
      bool vis = !w->done && !hide_markers && k < s->narc && k > 0;
      v->arc[k]->visible = vis;
      if (vis) t3_object_set_position(v->arc[k], s->arc[k][0], s->arc[k][1], lane * 0.5f);
    }
  }
}

static bool cam_override;
void world_set_markers(bool show) { hide_markers = !show; }
static t3_vec3 cam_pos, cam_at; /* relative to the scroll in x */
void world_set_camera(bool on, t3_vec3 pos, t3_vec3 at) { cam_override = on, cam_pos = pos, cam_at = at; }

void world_view(const sl_world *w, float scroll) {
  float cx = scroll - 0.8f;
  cw_node cam = world_camera();
  if (cam_override) {
    cw_node3d_set_position(cam, (t3_vec3){ cx + cam_pos.x, cam_pos.y, cam_pos.z });
    cw_node3d_look_at(cam, (t3_vec3){ cx + cam_at.x, cam_at.y, cam_at.z }, (t3_vec3){ 0, 1, 0 });
  } else {
    cw_node3d_set_position(cam, (t3_vec3){ cx, CAM_Y, CAM_Z });
    cw_node3d_look_at(cam, (t3_vec3){ cx, CAM_AT_Y, 0 }, (t3_vec3){ 0, 1, 0 });
  }
  sky_tick();
  if (V.sky) {
    t3_object_set_position(V.sky, cx, 0, 34);
    /* the moon crosses the sky over the night: one street a fifth of the way */
    float night = (w->street + (w->end_x > 0 ? fminf(1, scroll / w->end_x) : 0)) / (float)SL_STREETS;
    float mx = -260 + 520 * night;
    if (V.moon) t3_object_set_position(V.moon, mx, 175 - 45 * fabsf(night - 0.5f) * 2, -700);
    glitter_view(cx, mx);
  }
  cw_node3d_set_position(node("Snow"), (t3_vec3){ cx, 24, 4 });
}

float world_glow_level(void) { return V.glow_level; }
int world_celebrate_delay(void) { return V.cel_delay; }
int world_celebrate_count(void) { return V.cel_count; }
float world_tree_level(void) { return V.tree_level; }
