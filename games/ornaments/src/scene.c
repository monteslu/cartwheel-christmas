/* The room and the trees as drawn: a cosy living room at night (oak floor, papered walls, tall windows onto the
 * snow, a garland with bows and bulbs along the wall), and each seat's tree on its red felt skirt with presents at its
 * foot, its light string, its star and its ornaments. The ornaments play out each drop's events in time (rules.h):
 * an ornament falls from the hook down its column and swings where it lands, its neighbours jiggle; a line swells and
 * bursts into glitter; the ones above drop into the gaps; the bottom branch lets go into the presents when the tree is
 * full. The tree's lights come on stage by stage from the star down, each swelling in over half a second (never a
 * flash), and a warm light in front of the tree grows with them. Presentation only: nothing here feeds the rules. */
#include "game.h"

#include "cartwheel/gi.h"
#include "geo.h"
#include "tex.h"
#include "tree_layout.h"

#define SPR_MAX 64
#define GLITTER_MAX 900
#define DOTS_PER 9
#define RAIL_Y 3.2f
#define HELD_DROP 0.10f /* the held ornament's loop under the hook */

enum { S_FREE, S_HANG, S_FALL, S_POP, S_DUMP };
typedef struct {
  uint8_t kind, state;
  int8_t r, c;
  float fr;        /* falling from this branch (float; -1: the rail) */
  int t0, dur;     /* ticks of the tree's clock */
  float sw, swv;   /* the swing about the hook, radians */
  t3_vec3 dump_v, at;
} spr;

typedef struct {
  float x;                         /* the tree's place */
  cw_node node;
  t3_object *star;
  t3_material *star_m;
  t3_instanced_mesh *bulbs, *beads, *halos;
  float stage_k[ORN_STAGES];       /* each stage's glow, easing to 0 or 1 */
  int stages;                      /* stages lit now */
  cw_node glow;                    /* the warm light in front of it */
  spr S[SPR_MAX];
  int grid[ORN_ROWS][ORN_COLS];
  uint32_t seq;
  int clk, evi;
  float hook_x, hook_v;            /* the hook on its rail (x over the tree, m) */
  float held_sw, held_swv;
  int toss_t, swap_t;              /* ticks since the last toss up to the hook, since the last swap (big: none) */
  int last_drops, last_swaps;
  uint8_t shown_held, shown_next;
  float done_k;
  cw_node skirt, presents[5];
} tree_vis;

static struct {
  cw_node level, root, cam;
  cw_res tree_res, orn_res, presents_res, garland_res, wreath_res;
  tree_vis T[ORN_SEATS];
  int trees;
  t3_geometry *body_g[7], *cap_g[7];
  t3_material *body_m[7], *gold_m, *thread_m, *bulb_m, *dot_m, *ring_m, *arrow_m, *glitter_m;
  t3_instanced_mesh *body[7], *cap[7], *thread, *dots, *rings, *arrows, *glitter, *backs;
  struct { t3_vec3 p, v; t3_color c; float life, max, size, spin; } G[GLITTER_MAX];
  int gn;
  float t;
  float cam_v[8];
  bool cam_on, warm;
  float lift; /* the grounding control */
  float ksy[7], kxz[7]; /* each kind drawn this much bigger than the grid: tall, and across (orn_fit) */
  float hang_lo[ORN_SEATS][ORN_ROWS][ORN_COLS], hang_hi[ORN_SEATS][ORN_ROWS][ORN_COLS]; /* a frame's hanging ones: bottom, loop top */
  cw_node rail_node;
  t3_instanced_mesh *hooks, *rails, *carrier;
  flash_meter fm_lights, fm_glitter, fm_star;
} V;

int32_t g_hooks_off, g_props_floating, g_props_placed, g_bursts, g_stage_lit[ORN_SEATS], g_col_gap_mm = 9999, g_col_pairs;
float g_burst_xy[2]; /* where the last glitter burst is on screen (canvas px over its size, 0..1) */

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color srgb(uint32_t hex) { return (t3_color){ lin((float)((hex >> 16) & 255) / 255.0f), lin((float)((hex >> 8) & 255) / 255.0f), lin((float)(hex & 255) / 255.0f) }; }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }
static void orn_fit(void);
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float sm(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }

cw_node scene_camera(void) { return V.cam; }
cw_node scene_level(void) { return V.level; }

/* ── building helpers (from the elfbowl game's dressing) ─────────────── */
static t3_texture *texture(uint8_t *px, int w, int h, bool repeat) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  t->generate_mipmaps = true;
  if (repeat) t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}
static cw_node attach(cw_node parent, const char *name, t3_object *o) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  t3_object *grp = t3_group_new();
  t3_object_add(grp, o);
  cw_node3d_set_object(n, grp);
  t3_release(o), t3_release(grp);
  return n;
}
static cw_node piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = receive;
  t3_release(g), t3_release(m);
  return attach(parent, name, &mesh->base);
}
static void set_mat(t3_object *o, t3_material *m) {
  if (!o || o->type != T3_MESH) CW_FATAL("ornaments: a model part is not a mesh");
  t3_mesh *mesh = (t3_mesh *)o;
  for (int i = 0; i < mesh->material_count; i++) t3_retain(m), t3_release(mesh->materials[i]), mesh->materials[i] = m;
  o->cast_shadow = o->receive_shadow = true;
}
static t3_object *named(t3_object *root, const char *name) {
  t3_object *o = t3_object_get_by_name(root, name);
  if (!o) CW_FATAL("ornaments: a model has no %s", name);
  return o;
}
static cw_node instance(cw_node parent, const char *name, cw_res res, t3_vec3 at, float yaw, float scale) {
  t3_object *inst = cw_gltf_instantiate(res);
  if (!inst) CW_FATAL("ornaments: %s did not instantiate", name);
  cw_node n = attach(parent, name, inst);
  cw_node3d_set_position(n, at);
  cw_node3d_set_quaternion(n, t3_quat_from_axis_angle(v3(0, 1, 0), yaw));
  cw_node3d_set_scale(n, v3(scale, scale, scale));
  return n;
}
static t3_material *paper(uint32_t hex) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = 0.42f, m->clearcoat = 0.4f, m->clearcoat_roughness = 0.25f;
  return m;
}
static t3_material *felt(uint32_t hex) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  t3_color c = srgb(hex);
  m->color = c, m->roughness = 0.95f, m->sheen = 0.6f, m->sheen_roughness = 0.5f;
  m->sheen_color = (t3_color){ 0.1f + c.r * 0.9f, 0.1f + c.g * 0.9f, 0.1f + c.b * 0.9f };
  return m;
}
static t3_material *gold(void) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = srgb(0xf2c45a), m->roughness = 0.26f, m->metalness = 1;
  return m;
}
static t3_material *glow(uint32_t hex, float k) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  t3_color c = srgb(hex);
  m->color = c, m->roughness = 0.35f, m->emissive = c, m->emissive_intensity = k;
  return m;
}
static t3_instanced_mesh *imesh(cw_node parent, const char *name, t3_geometry *g, t3_material *m, int cap, bool cast) {
  t3_instanced_mesh *im = t3_instanced_mesh_new(g, m, cap);
  im->mesh.base.cast_shadow = cast, im->mesh.base.receive_shadow = true;
  im->mesh.base.frustum_culled = false;
  t3_retain(im);
  attach(parent, name, &im->mesh.base);
  return im;
}
static void im_set(t3_instanced_mesh *im, int i, t3_vec3 p, t3_quat q, t3_vec3 s) {
  t3_mat4 m;
  t3_mat4_compose(&m, p, q, s);
  t3_instanced_mesh_set_matrix_at(im, i, &m);
}
static void im_done(t3_instanced_mesh *im, int n) {
  im->count = n;
  if (im->instance_matrix) im->instance_matrix->version++;
  if (im->instance_color) im->instance_color->version++;
}
static t3_geometry *geo_of(t3_object *o) {
  if (!o || o->type != T3_MESH) CW_FATAL("ornaments: ornaments.glb part is not a mesh");
  t3_geometry *g = ((t3_mesh *)o)->geometry;
  t3_retain(g);
  return g;
}

/* ── the room ──────────────────────────────────────────────────────── */
#define RX 9.0f    /* the side walls */
#define RZ0 -1.9f  /* the back wall */
#define RZ1 14.0f
#define CEIL 4.7f
#define GARL_Y 4.05f /* the garland along the back wall, over the windows */

/* a C9 bulb, 4.5 cm tall, standing on its base */
static t3_geometry *bulb_geometry(float s) {
  static const float P[][2] = { { 0, 6 }, { 2.4f, 6.2f }, { 3.8f, 8.5f }, { 4.6f, 11.5f }, { 4.2f, 14.5f }, { 3.0f, 16.8f }, { 1.4f, 18.0f }, { 0, 18.3f } };
  t3_vec2 pts[8];
  for (int i = 0; i < 8; i++) pts[i] = (t3_vec2){ P[i][0] * s, (P[i][1] - 6) * s };
  return t3_lathe_geometry_new(pts, 8, 12, 0, 6.2831853f);
}

static void room(cw_node parent) {
  const float mx = 0, my = CEIL * 0.5f, mz = 4;
  /* the walls: wainscot, a cap rail, striped wallpaper with gold stars (elfbowl's painted bay), 1.5 m a bay */
  {
    t3_texture *wt = texture(bw_tex_wall(), BW_WALL_TEX, BW_WALL_TEX, true);
    t3_material *wm = t3_mesh_standard_material_new(0xffffff);
    wm->roughness = 0.8f;
    t3_material_set_map(wm, wt), t3_release(wt);
    gb w = { 0 };
    const float BAY = 1.9f;
    {
      float u1 = 2 * RX / BAY;
      float p[4][3] = { { -RX, 0, RZ0 }, { -RX, CEIL, RZ0 }, { RX, CEIL, RZ0 }, { RX, 0, RZ0 } };
      float uv[4][2] = { { 0, 0 }, { 0, 1 }, { u1, 1 }, { u1, 0 } }; /* one bay up the whole wall: the wainscot only at its foot */
      gb_quad_facing(&w, p, uv, mx, my, mz);
    }
    for (int s = -1; s <= 1; s += 2) {
      float x = (float)s * RX, u1 = (RZ1 - RZ0) / BAY;
      float p[4][3] = { { x, 0, RZ0 }, { x, CEIL, RZ0 }, { x, CEIL, RZ1 }, { x, 0, RZ1 } };
      float uv[4][2] = { { 0, 0 }, { 0, 1 }, { u1, 1 }, { u1, 0 } }; /* one bay up the whole wall: the wainscot only at its foot */
      gb_quad_facing(&w, p, uv, mx, my, mz);
    }
    piece(parent, "Walls", gb_geometry(&w), wm, false, true);
    /* the crown and the skirting board */
    gb tr = { 0 };
    gb_box(&tr, 0, CEIL - 0.12f, RZ0 + 0.06f, RX, 0.12f, 0.06f, 0);
    gb_box(&tr, 0, 0.07f, RZ0 + 0.03f, RX, 0.07f, 0.03f, 0);
    t3_material *trim = t3_mesh_physical_material_new(0xffffff);
    trim->color = srgb(0xf1ece0), trim->roughness = 0.45f, trim->clearcoat = 0.3f;
    piece(parent, "Trim", gb_geometry(&tr), trim, false, true);
  }
  /* the floor: honey oak planks, a clear coat */
  {
    t3_texture *ft = texture(bw_tex_floor(), BW_FLOOR_TEX, BW_FLOOR_TEX, true);
    ft->repeat = (t3_vec2){ 2 * RX / 2.8f, (RZ1 - RZ0) / 2.8f };
    t3_material *fm = t3_mesh_physical_material_new(0xffffff);
    fm->roughness = 0.42f, fm->clearcoat = 0.35f, fm->clearcoat_roughness = 0.3f;
    t3_material_set_map(fm, ft), t3_release(ft);
    gb b = { 0 };
    float p[4][3] = { { -RX, 0, RZ0 }, { -RX, 0, RZ1 }, { RX, 0, RZ1 }, { RX, 0, RZ0 } };
    float uv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
    gb_quad(&b, p, uv);
    piece(parent, "Floor", gb_geometry(&b), fm, false, true);
  }
  /* the windows in the back wall onto the snowy night, a wreath in each, snow on the sills */
  {
    t3_texture *gt = texture(bw_tex_window(), BW_WINDOW_TEX_W, BW_WINDOW_TEX_H, false);
    t3_material *glass = t3_mesh_standard_material_new(0xffffff);
    glass->color = (t3_color){ 0.02f, 0.02f, 0.03f }, glass->roughness = 0.2f;
    glass->emissive = (t3_color){ 1, 1, 1 }, glass->emissive_intensity = 0.9f;
    t3_material_set_texture(glass, T3_EMISSIVE_MAP, gt), t3_release(gt);
    t3_material *frame = t3_mesh_physical_material_new(0xffffff);
    frame->color = srgb(0xf1ece0), frame->roughness = 0.45f, frame->clearcoat = 0.3f;
    t3_material *snow = t3_mesh_physical_material_new(0xffffff);
    snow->color = srgb(0xf7f9ff), snow->roughness = 0.9f, snow->sheen = 1, snow->sheen_color = (t3_color){ 0.8f, 0.85f, 1 };
    gb gl = { 0 }, fr = { 0 }, sn = { 0 };
    const float wy = 2.52f, hw = 0.62f, hh = 0.9f, z = RZ0 + 0.01f;
    for (float xc = -7.2f; xc <= 7.3f; xc += 2.4f) {
      float q[4][3] = { { xc - hw, wy - hh, z }, { xc - hw, wy + hh, z }, { xc + hw, wy + hh, z }, { xc + hw, wy - hh, z } };
      float quv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
      gb_quad_facing(&gl, q, quv, mx, my, mz);
      gb_box(&fr, xc, wy + hh + 0.05f, z + 0.04f, hw + 0.1f, 0.05f, 0.04f, 0);
      gb_box(&fr, xc, wy - hh - 0.035f, z + 0.06f, hw + 0.13f, 0.035f, 0.06f, 0);
      gb_box(&fr, xc - hw - 0.05f, wy, z + 0.04f, 0.05f, hh, 0.04f, 0);
      gb_box(&fr, xc + hw + 0.05f, wy, z + 0.04f, 0.05f, hh, 0.04f, 0);
      gb_box(&fr, xc, wy, z + 0.02f, 0.02f, hh, 0.02f, 0);
      gb_box(&fr, xc, wy + 0.2f, z + 0.02f, hw, 0.02f, 0.02f, 0);
      gb_dome(&sn, xc - 0.25f, wy - hh, z + 0.05f, 0.14f, 14);
      gb_dome(&sn, xc + 0.2f, wy - hh, z + 0.05f, 0.18f, 14);
      cw_node w = instance(parent, "Wreath", V.wreath_res, v3(xc, wy + 0.32f, z + 0.1f), 0, 0.42f);
      t3_object *wo = cw_node3d_object(w);
      t3_material *needles = t3_mesh_physical_material_new(0xffffff);
      needles->color = srgb(0x2c7a3a), needles->roughness = 0.82f, needles->vertex_colors = true;
      set_mat(named(wo, "Ring"), needles), t3_release(needles);
      t3_material *red = paper(0xd01e2a);
      set_mat(named(wo, "Bow"), red), set_mat(named(wo, "Berries"), red), t3_release(red);
    }
    piece(parent, "Windows", gb_geometry(&gl), glass, false, false);
    piece(parent, "WindowFrames", gb_geometry(&fr), frame, true, true);
    piece(parent, "Snow", gb_geometry(&sn), snow, false, true);
  }
  /* a fir garland with red bows along the top of the back wall, bulbs hanging from it, gently breathing */
  {
    t3_geometry *bg = bulb_geometry(0.0026f);
    int nb = 0;
    t3_material *bm = t3_mesh_basic_material_new(0xffffff);
    t3_instanced_mesh *bi = imesh(parent, "WallBulbs", bg, bm, 160, false);
    static const uint32_t BC[4] = { 0xff3a3a, 0xffc24a, 0x3aff6a, 0x4a8cff };
    for (float x0 = -7.2f; x0 <= 7.3f; x0 += 2.4f) {
      cw_node gn = instance(parent, "Garland", V.garland_res, v3(x0, GARL_Y, RZ0 + 0.12f), 0, 1);
      /* garland.glb is in elfbowl's render units (1/90 of its px); a swag is 600 px wide: 2.4 m here */
      cw_node3d_set_scale(gn, v3(2.4f / (600.0f / 90.0f), 0.9f * 2.4f / (600.0f / 90.0f), 0.9f * 2.4f / (600.0f / 90.0f)));
      t3_object *o = cw_node3d_object(gn);
      t3_material *needles = t3_mesh_physical_material_new(0xffffff);
      needles->color = srgb(0x2f8a40), needles->roughness = 0.82f, needles->vertex_colors = true;
      set_mat(named(o, "Rope"), needles), t3_release(needles);
      t3_material *bow = paper(0xd01e2a);
      set_mat(named(o, "Bows"), bow), t3_release(bow);
      float k3 = 2.4f / (600.0f / 90.0f) / 90.0f; /* garland px to metres */
      for (int i = 0; i < 12 && nb < 160; i++) {
        float x = -300 + 600 * ((float)i + 0.5f) / 12.0f, k = fmodf((x + 300) / 200, 1);
        float y = GARL_Y - k3 * (46 * sinf(3.14159265f * k) + 16);
        im_set(bi, nb, v3(x0 + x * k3, y, RZ0 + 0.2f), t3_quat_from_axis_angle(v3(1, 0, 0), 3.14159265f), v3(1, 1, 1));
        t3_color c = srgb(BC[nb % 4]);
        t3_instanced_mesh_set_color_at(bi, nb, (t3_color){ c.r * 3, c.g * 3, c.b * 3 });
        nb++;
      }
    }
    im_done(bi, nb);
    t3_release(bi), t3_release(bg), t3_release(bm);
  }
}

/* ── the trees ─────────────────────────────────────────────────────── */
static t3_material *needles_m, *tufts_m, *trunk_m, *stand_m, *band_m, *skirt_m, *trim_m, *bead_m, *bow_m;
static t3_geometry *bead_g, *bow_g;

static void build_tree(int i) {
  tree_vis *T = &V.T[i];
  char nm[32];
  snprintf(nm, sizeof nm, "Tree%d", i);
  T->node = instance(V.root, nm, V.tree_res, v3(0, 0, 0), 0, 1);
  t3_object *o = cw_node3d_object(T->node);
  set_mat(named(o, "Boughs"), needles_m), set_mat(named(o, "Needles"), tufts_m), set_mat(named(o, "Trunk"), trunk_m);
  named(o, "Needles")->cast_shadow = false;
  set_mat(named(o, "Stand"), stand_m), set_mat(named(o, "StandBand"), band_m);
  T->star = named(o, "Star");
  T->star_m = glow(0xffa818, 0.0f);
  T->star_m->metalness = 1.0f, T->star_m->roughness = 0.2f, T->star_m->color = srgb(0xf2c45a), T->star_m->emissive = srgb(0xff8c00);
  set_mat(T->star, T->star_m);
  T->star->cast_shadow = false;
  /* the light string: its wire and its bulbs (unlit material, the colour per bulb: dark glass until its stage lights) */
  {
    gb w = { 0 };
    /* a string a tier: through its bulbs' sockets and round to the first again */
    static float pts[TL_BULBS + 1][3];
    for (int k0 = 0; k0 < TL_BULBS;) {
      int k1 = k0, n = 0;
      while (k1 < TL_BULBS && TL_BULB[k1][4] == TL_BULB[k0][4]) {
        pts[n][0] = TL_BULB[k1][0] * 0.99f, pts[n][1] = TL_BULB[k1][1] + 0.008f, pts[n][2] = TL_BULB[k1][2] * 0.99f;
        n++, k1++;
      }
      memcpy(pts[n], pts[0], sizeof pts[0]);
      if (n >= 2) gb_tube(&w, (const float (*)[3])pts, n + 1, 0.0035f, 5);
      k0 = k1;
    }
    t3_material *wm = t3_mesh_standard_material_new(0xffffff);
    wm->color = srgb(0x1d4a22), wm->roughness = 0.5f;
    t3_mesh *wire = t3_mesh_new(gb_geometry(&w), wm);
    t3_release(wm);
    wire->base.cast_shadow = false, wire->base.receive_shadow = true;
    t3_object_add(o, wire);
    t3_release(wire);
    t3_geometry *bg = bulb_geometry(0.0056f);
    t3_material *bm = t3_mesh_basic_material_new(0xffffff);
    T->bulbs = t3_instanced_mesh_new(bg, bm, TL_BULBS);
    T->bulbs->mesh.base.cast_shadow = false, T->bulbs->mesh.base.frustum_culled = false;
    for (int k = 0; k < TL_BULBS; k++) {
      /* the bulb points out from the trunk and a little down */
      float ax = TL_BULB[k][0], az = TL_BULB[k][2], l = sqrtf(ax * ax + az * az) + 1e-6f;
      /* (turning +y about (z, 0, -x) tips it outward: 2.2 radians leaves it pointing down and out) */
      t3_quat q = t3_quat_from_axis_angle(v3(az / l, 0, -ax / l), 2.2f + 0.25f * sinf((float)k * 2.3f));
      im_set(T->bulbs, k, v3(TL_BULB[k][0], TL_BULB[k][1], TL_BULB[k][2]), q, v3(1, 1, 1));
      t3_instanced_mesh_set_color_at(T->bulbs, k, (t3_color){ 0.05f, 0.05f, 0.05f });
    }
    im_done(T->bulbs, TL_BULBS);
    t3_object_add(o, T->bulbs);
    t3_release(bg), t3_release(bm);
    /* each bulb's glow: six nested discs added together (a soft falloff, brightest in the middle) facing the room,
     * dark until the bulb's stage lights; additive, so the halo takes the bulb's own colour */
    {
      gb hg = { 0 };
      static const float HR[6] = { 1.0f, 0.78f, 0.6f, 0.44f, 0.3f, 0.18f };
      for (int r = 0; r < 6; r++) gb_disc(&hg, 0, 0, 0, 0.042f * HR[r], 20);
      t3_material *hm = t3_mesh_basic_material_new(0xffffff);
      hm->transparent = true, hm->depth_write = false, hm->blending = T3_ADDITIVE_BLENDING;
      T->halos = t3_instanced_mesh_new(gb_geometry(&hg), hm, TL_BULBS);
      T->halos->mesh.base.cast_shadow = false, T->halos->mesh.base.receive_shadow = false, T->halos->mesh.base.frustum_culled = false;
      for (int k = 0; k < TL_BULBS; k++) {
        float ax = TL_BULB[k][0], az = TL_BULB[k][2], l = sqrtf(ax * ax + az * az) + 1e-6f;
        im_set(T->halos, k, v3(ax + ax / l * 0.012f, TL_BULB[k][1] - 0.012f, az + az / l * 0.012f), t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(1, 1, 1));
        t3_instanced_mesh_set_color_at(T->halos, k, (t3_color){ 0, 0, 0 });
      }
      im_done(T->halos, TL_BULBS);
      t3_object_add(o, T->halos);
      t3_release(hm);
    }
  }
  /* the gold beads a lit branch earns (drawn on as its stage lights, scene_draw), and the red bows */
  T->beads = t3_instanced_mesh_new(bead_g, bead_m, TL_BEADS);
  T->beads->mesh.base.cast_shadow = false, T->beads->mesh.base.frustum_culled = false;
  for (int k = 0; k < TL_BEADS; k++) im_set(T->beads, k, v3(TL_BEAD[k][0], TL_BEAD[k][1], TL_BEAD[k][2]), t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(0, 0, 0));
  im_done(T->beads, TL_BEADS);
  t3_object_add(o, T->beads);
  {
    t3_instanced_mesh *bw = t3_instanced_mesh_new(bow_g, bow_m, TL_BOWS);
    bw->mesh.base.cast_shadow = true, bw->mesh.base.receive_shadow = true, bw->mesh.base.frustum_culled = false;
    for (int k = 0; k < TL_BOWS; k++) im_set(bw, k, v3(TL_BOW[k][0], TL_BOW[k][1], TL_BOW[k][2]), t3_quat_from_axis_angle(v3(0, 1, 0), TL_BOW[k][3]), v3(1, 1, 1));
    im_done(bw, TL_BOWS);
    t3_object_add(o, bw);
    t3_release(bw);
  }
  /* the skirt: red felt round the stand, a white fur rim */
  {
    gb s = { 0 }, f = { 0 };
    static const float P[][2] = { { 0.0f, 0.012f }, { 0.55f, 0.012f }, { 0.78f, 0.006f } };
    gb_lathe(&s, 0, 0, 0, P, 3, 40);
    gb_band(&f, 0, 0.0f, 0, 0.03f, 0.74f, 0.83f, 40);
    t3_retain(skirt_m), t3_retain(trim_m);
    T->skirt = piece(T->node, "Skirt", gb_geometry(&s), skirt_m, false, true);
    piece(T->node, "SkirtRim", gb_geometry(&f), trim_m, false, true);
  }
  /* presents round its foot */
  static const struct { float x, z, yaw, s; uint32_t paper, ribbon; int kind; } PR[5] = {
    { -0.62f, 0.38f, 0.3f, 0.32f, 0xc8202a, 0xf2c45a, 0 }, { 0.55f, 0.45f, -0.5f, 0.28f, 0x2a6fd8, 0xf4f1ea, 1 }, { -0.2f, 0.62f, 0.9f, 0.26f, 0x2fa443, 0xd8262f, 2 },
    { 0.25f, -0.45f, 0.1f, 0.34f, 0xf2c230, 0xd8262f, 0 }, { -0.5f, -0.3f, 1.2f, 0.3f, 0x7a3cc8, 0xf2c45a, 1 },
  };
  for (int k = 0; k < 5; k++) {
    int kk = (k + i) % 5;
    cw_node n = instance(T->node, "Present", V.presents_res, v3(PR[k].x, 0.012f, PR[k].z), PR[kk].yaw + (float)i, PR[k].s);
    T->presents[k] = n;
    t3_object *po = cw_node3d_object(n);
    for (int q = 0; q < 3; q++) {
      char pn[16];
      snprintf(pn, sizeof pn, "Present%d", q);
      named(po, pn)->visible = q == PR[kk].kind;
    }
    char pn[16], rn[16];
    snprintf(pn, sizeof pn, "Paper%d", PR[kk].kind), snprintf(rn, sizeof rn, "Ribbon%d", PR[kk].kind);
    t3_material *pm = paper(PR[kk].paper), *rbm = paper(PR[kk].ribbon);
    rbm->roughness = 0.3f, rbm->sheen = 0.6f, rbm->sheen_color = (t3_color){ 1, 1, 1 };
    set_mat(named(po, pn), pm), set_mat(named(po, rn), rbm);
    t3_release(pm), t3_release(rbm);
  }
  /* the warm light the tree's lights throw on the room */
  snprintf(nm, sizeof nm, "Glow%d", i);
  T->glow = cw_node_new("OmniLight3D", nm);
  cw_node_add_child(V.root, T->glow);
  cw_node_set(T->glow, "color", cw_val_color(1.0f, 0.62f, 0.32f, 1));
  cw_node_set(T->glow, "energy", cw_val_float(0));
  cw_node_set(T->glow, "range", cw_val_float(6));
  for (int r = 0; r < ORN_ROWS; r++)
    for (int c = 0; c < ORN_COLS; c++) T->grid[r][c] = -1;
}

/* the squared distance from p to the triangle abc (the closest point on it: Ericson, Real-Time Collision Detection 5.1.5) */
static float tri_d2(const float *p, const float *a, const float *b, const float *c) {
  float ab[3], ac[3], ap[3], q[3];
  for (int k = 0; k < 3; k++) ab[k] = b[k] - a[k], ac[k] = c[k] - a[k], ap[k] = p[k] - a[k];
  float d1 = ab[0] * ap[0] + ab[1] * ap[1] + ab[2] * ap[2], d2 = ac[0] * ap[0] + ac[1] * ap[1] + ac[2] * ap[2];
  float bp[3], cp[3];
  for (int k = 0; k < 3; k++) bp[k] = p[k] - b[k], cp[k] = p[k] - c[k];
  float d3 = ab[0] * bp[0] + ab[1] * bp[1] + ab[2] * bp[2], d4 = ac[0] * bp[0] + ac[1] * bp[1] + ac[2] * bp[2];
  float d5 = ab[0] * cp[0] + ab[1] * cp[1] + ab[2] * cp[2], d6 = ac[0] * cp[0] + ac[1] * cp[1] + ac[2] * cp[2];
  float va = d3 * d6 - d5 * d4, vb = d5 * d2 - d1 * d6, vc = d1 * d4 - d3 * d2;
  if (d1 <= 0 && d2 <= 0) memcpy(q, a, sizeof q);
  else if (d3 >= 0 && d4 <= d3) memcpy(q, b, sizeof q);
  else if (d6 >= 0 && d5 <= d6) memcpy(q, c, sizeof q);
  else if (vc <= 0 && d1 >= 0 && d3 <= 0) { float v = d1 / (d1 - d3); for (int k = 0; k < 3; k++) q[k] = a[k] + v * ab[k]; }
  else if (vb <= 0 && d2 >= 0 && d6 <= 0) { float w = d2 / (d2 - d6); for (int k = 0; k < 3; k++) q[k] = a[k] + w * ac[k]; }
  else if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { float w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); for (int k = 0; k < 3; k++) q[k] = b[k] + w * (c[k] - b[k]); }
  else { float den = 1 / (va + vb + vc), v = vb * den, w = vc * den; for (int k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v + ac[k] * w; }
  float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
  return dx * dx + dy * dy + dz * dz;
}
/* the hooks against the boughs as modelled: each hook's point within 3 cm of the boughs' surface (its triangles) */
static void check_hooks(void) {
  t3_object *inst = cw_gltf_instantiate(V.tree_res);
  if (!inst) CW_FATAL("ornaments: tree.glb did not instantiate");
  t3_object *b = named(inst, "Boughs");
  t3_geometry *g = ((t3_mesh *)b)->geometry;
  const t3_attribute *pa = g->attributes[T3_ATTR_POSITION], *ia = g->index;
  if (!pa || !ia) CW_FATAL("ornaments: the boughs have no positions or no index");
  const float *p = pa->array;
  g_hooks_off = 0;
  for (int s = 0; s < 49; s++) {
    if (!orn_valid(s / 7, s % 7)) continue;
    float h[3] = { TL_HOOK[s][0], TL_HOOK[s][1], TL_HOOK[s][2] + V.lift }, best = 1e9f;
    for (int t = 0; t + 2 < ia->count; t += 3) {
      uint32_t i0, i1, i2;
      if (ia->type == T3_UINT32) i0 = ((const uint32_t *)ia->array)[t], i1 = ((const uint32_t *)ia->array)[t + 1], i2 = ((const uint32_t *)ia->array)[t + 2];
      else i0 = ((const uint16_t *)ia->array)[t], i1 = ((const uint16_t *)ia->array)[t + 1], i2 = ((const uint16_t *)ia->array)[t + 2];
      const float *A = p + i0 * 3;
      float dx = A[0] - h[0], dy = A[1] - h[1], dz = A[2] - h[2];
      if (dx * dx + dy * dy + dz * dz > 0.04f) continue; /* (a triangle's corner 20 cm away: not the nearest) */
      float d = tri_d2(h, A, p + i1 * 3, p + i2 * 3);
      if (d < best) best = d;
    }
    if (sqrtf(best) > 0.03f) g_hooks_off++;
  }
  t3_release(inst);
}

/* scene_init in parts, one a frame under the loading screen (main.c's init_step), in the order one call made them:
 * the room, the trees' materials, a tree a part, the rest */
static void init_room(void) {
  V.level = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Level");
  if (!cw_node_valid(V.level)) CW_FATAL("ornaments: main.cwscene has no Level");
  V.cam = cw_node_get(V.level, "Camera");
  V.tree_res = cw_res_load("models/tree.glb", CW_RES_GLTF);
  V.orn_res = cw_res_load("models/ornaments.glb", CW_RES_GLTF);
  V.presents_res = cw_res_load("models/presents.glb", CW_RES_GLTF);
  V.garland_res = cw_res_load("models/garland.glb", CW_RES_GLTF);
  V.wreath_res = cw_res_load("models/wreath.glb", CW_RES_GLTF);
  cw_res all[5] = { V.tree_res, V.orn_res, V.presents_res, V.garland_res, V.wreath_res };
  for (int k = 0; k < 5; k++)
    if (cw_res_get_state(all[k]) != CW_RES_STATE_READY) CW_FATAL("ornaments: a model did not load (%d)", k);
  V.root = cw_node_new("Node3D", "Room");
  cw_node_add_child(V.level, V.root);
  room(V.root);
}
static void init_materials(void) {
  /* the tree's materials, shared by every tree */
  needles_m = t3_mesh_physical_material_new(0xffffff);
  needles_m->color = srgb(0x1f5e2c), needles_m->roughness = 0.84f, needles_m->vertex_colors = true;
  needles_m->sheen = 0.5f, needles_m->sheen_color = (t3_color){ 0.3f, 0.6f, 0.35f }, needles_m->sheen_roughness = 0.5f;
  /* the needles themselves (tools/models/make-models.mjs's tufts): matte, their tips lighter (vertex colours) */
  tufts_m = t3_mesh_standard_material_new(0xffffff);
  tufts_m->color = srgb(0x4a9a52), tufts_m->roughness = 0.75f, tufts_m->vertex_colors = true;
  trunk_m = t3_mesh_standard_material_new(0xffffff);
  trunk_m->color = srgb(0x6b4226), trunk_m->roughness = 0.9f;
  stand_m = paper(0xc8202a);
  band_m = gold();
  skirt_m = felt(0xb3141e);
  trim_m = felt(0xf4f1ea);
  bead_m = t3_mesh_standard_material_new(0xffffff);
  bead_m->color = srgb(0xffd56a), bead_m->metalness = 0.55f, bead_m->roughness = 0.2f;
  bead_m->emissive = srgb(0x7a5210), bead_m->emissive_intensity = 0.5f;
  bead_g = t3_sphere_geometry_new(0.0115f, 10, 8);
  bow_m = felt(0xb0101c);
  {
    t3_object *inst = cw_gltf_instantiate(V.orn_res);
    if (!inst) CW_FATAL("ornaments: ornaments.glb did not instantiate");
    bow_g = geo_of(named(inst, "BowMesh"));
    t3_release(inst);
  }
}
static void init_rest(void) {
  check_hooks();
  /* the ornaments: one instanced draw a kind for the bodies and one for the caps, over every tree */
  {
    t3_object *inst = cw_gltf_instantiate(V.orn_res);
    if (!inst) CW_FATAL("ornaments: ornaments.glb did not instantiate");
    static const uint32_t TINT[7] = { 0, 0xffffff, 0xffffff, 0xffffff, 0xffffff, 0xffffff, 0xffffff };
    V.gold_m = gold();
    for (int k = 1; k <= 6; k++) {
      char bn[16], cn[16];
      snprintf(bn, sizeof bn, "Body%d", k), snprintf(cn, sizeof cn, "Cap%d", k);
      V.body_g[k] = geo_of(named(inst, bn)), V.cap_g[k] = geo_of(named(inst, cn));
      t3_material *m = t3_mesh_physical_material_new(0xffffff);
      m->color = srgb(TINT[k]), m->vertex_colors = true;
      m->roughness = 0.1f, m->metalness = 0.3f, m->clearcoat = 1, m->clearcoat_roughness = 0.04f;
      if (k == ORN_GOLD) m->metalness = 0.85f, m->roughness = 0.2f;
      if (k == ORN_GREEN) m->roughness = 0.35f, m->metalness = 0.1f, m->clearcoat = 0.6f; /* a frosted cone */
      if (k == ORN_WILD) m->iridescence = 1, m->iridescence_ior = 1.4f, m->metalness = 0.55f, m->roughness = 0.15f;
      V.body_m[k] = m;
      V.body[k] = imesh(V.root, "Ornaments", V.body_g[k], m, ORN_SEATS * (SPR_MAX + 4), true);
      V.cap[k] = imesh(V.root, "Caps", V.cap_g[k], V.gold_m, ORN_SEATS * (SPR_MAX + 4), false);
      im_done(V.body[k], 0), im_done(V.cap[k], 0);
    }
    t3_release(inst);
  }
  /* the threads: a thin gold cylinder from each hook down to its ornament's loop */
  {
    t3_geometry *g = t3_cylinder_geometry_new(0.0012f, 0.0012f, 1, 4, 1, false);
    V.thread_m = gold();
    V.thread = imesh(V.root, "Threads", g, V.thread_m, ORN_SEATS * (SPR_MAX + 4), false);
    im_done(V.thread, 0);
    t3_release(g);
  }
  /* the hook rail over each tree: a red velvet ribbon with gold bows at its ends; the gold hook rides on it */
  {
    t3_geometry *rg = t3_cylinder_geometry_new(0.016f, 0.016f, 1, 12, 1, false);
    t3_material *rm = gold();
    rm->roughness = 0.35f;
    V.rails = imesh(V.root, "Rails", rg, rm, ORN_SEATS * 3, true);
    t3_release(rg), t3_release(rm);
    gb h = { 0 };
    float pts[14][3];
    for (int k = 0; k < 14; k++) {
      float u = (float)k / 13.0f;
      if (u < 0.45f) pts[k][0] = 0, pts[k][1] = 0.02f - u / 0.45f * 0.08f, pts[k][2] = 0;
      else {
        float a = (u - 0.45f) / 0.55f * 3.6f;
        pts[k][0] = -0.016f + 0.016f * cosf(a), pts[k][1] = -0.06f - 0.016f * sinf(a), pts[k][2] = 0;
      }
    }
    gb_tube(&h, (const float (*)[3])pts, 14, 0.0035f, 6);
    V.hooks = imesh(V.root, "Hooks", gb_geometry(&h), gold(), ORN_SEATS, true);
    /* a little fairy light: a glowing gold bead the hook hangs from (bloom gives it its halo) */
    V.carrier = imesh(V.root, "Carriers", t3_sphere_geometry_new(0.032f, 16, 12), glow(0xffc23a, 4.0f), ORN_SEATS, false);
  }
  /* the guide down the hook's column, the ring where it will land, the hint's arrow */
  {
    t3_geometry *dg = t3_sphere_geometry_new(0.017f, 10, 8);
    V.dot_m = t3_mesh_basic_material_new(0xffffff);
    V.dots = imesh(V.root, "GuideDots", dg, V.dot_m, ORN_SEATS * DOTS_PER, false);
    t3_release(dg);
    t3_geometry *rg = t3_torus_geometry_new(0.125f, 0.008f, 8, 36, 6.2831853f);
    V.ring_m = t3_mesh_basic_material_new(0xffffff);
    V.ring_m->transparent = true, V.ring_m->opacity = 0.85f, V.ring_m->depth_write = false;
    V.rings = imesh(V.root, "LandingRings", rg, V.ring_m, ORN_SEATS * 3, false); /* (the landing, the hint, the next one) */
    t3_release(rg);
    /* a soft dark disc behind the next ornament inside its ring, so it stands out from the tree behind it */
    gb bk = { 0 };
    gb_disc(&bk, 0, 0, 0, 0.118f, 32);
    t3_material *bm = t3_mesh_basic_material_new(0xffffff);
    bm->transparent = true, bm->opacity = 0.62f, bm->depth_write = false;
    V.backs = imesh(V.root, "NextBacks", gb_geometry(&bk), bm, ORN_SEATS, false);
    t3_release(bm);
    gb a = { 0 };
    static const float AP[][2] = { { 0, 0 }, { 0.07f, 0.09f }, { 0.03f, 0.09f }, { 0.03f, 0.2f }, { 0, 0.2f } };
    gb_lathe(&a, 0, 0, 0, AP, 5, 4);
    V.arrow_m = glow(0xffd24a, 2.2f);
    V.arrows = imesh(V.root, "HintArrows", gb_geometry(&a), V.arrow_m, ORN_SEATS, false);
  }
  /* glitter: little four-pointed sparkles, unlit, in the colours of what burst */
  {
    gb s = { 0 };
    static const float SP[][2] = { { 0, 0.014f }, { 0.004f, 0.004f }, { 0.014f, 0 }, { 0.004f, -0.004f }, { 0, -0.014f }, { -0.004f, -0.004f }, { -0.014f, 0 }, { -0.004f, 0.004f } };
    for (int f = 0; f < 2; f++) {
      float pz = f ? -0.001f : 0.001f;
      for (int k = 0; k < 8; k++) {
        float p[4][3] = { { 0, 0, pz }, { SP[k][0], SP[k][1], pz }, { SP[(k + 1) % 8][0], SP[(k + 1) % 8][1], pz }, { 0, 0, pz } };
        float uv[4][2] = { { 0.5f, 0.5f }, { 0, 0 }, { 1, 0 }, { 0.5f, 0.5f } };
        gb_quad_facing(&s, p, uv, 0, 0, f ? -1.0f : 1.0f);
      }
    }
    V.glitter_m = t3_mesh_basic_material_new(0xffffff);
    V.glitter_m->side = T3_DOUBLE_SIDE;
    V.glitter = imesh(V.root, "Glitter", gb_geometry(&s), V.glitter_m, GLITTER_MAX, false);
    for (int k = 0; k < GLITTER_MAX; k++) t3_instanced_mesh_set_color_at(V.glitter, k, (t3_color){ 1, 1, 1 });
    im_done(V.glitter, 0);
  }
  elves_init(V.root);
  flash_init(&V.fm_lights, "lights");
  flash_init(&V.fm_glitter, "glitter");
  flash_init(&V.fm_star, "star");
  cw_debug_i32("orn.hooks_off", &g_hooks_off);
  cw_debug_i32("props.floating", &g_props_floating);
  cw_debug_i32("props.placed", &g_props_placed);
  cw_debug_i32("orn.bursts", &g_bursts);
  cw_debug_i32("orn.col_gap_mm", &g_col_gap_mm);
  cw_debug_i32("orn.col_pairs", &g_col_pairs);
  cw_debug_f32_array("orn.burst_xy", g_burst_xy, 2);
  cw_debug_field("orn.stage_lit", g_stage_lit, CW_DBG_I32, ORN_SEATS);
}
int scene_init_parts(void) { return 2 + ORN_SEATS + 1; }
void scene_init_part(int part) {
  if (part == 0) init_room();
  else if (part == 1) init_materials();
  else if (part < 2 + ORN_SEATS) build_tree(part - 2);
  else init_rest();
}
void scene_init(void) {
  for (int p = 0; p < scene_init_parts(); p++) scene_init_part(p);
}

/* ── the layout: trees in a row along the back wall, the camera framing them ── */
static float tree_x[ORN_SEATS];
void scene_layout(int trees) {
  V.trees = trees;
  orn_fit();
  if (env_int("ORN_NO_PROBE", 0)) { cw_node pr = cw_node_get(V.level, "Probe"); if (cw_node_valid(pr)) cw_node_free(pr); } /* (an experiment switch) */
  { /* the grounding control (the test switches arrive with frame 2, after scene_init) */
    float lift = env_int("ORN_LIFT", 0) ? 0.12f : 0;
    if (lift != V.lift) V.lift = lift, check_hooks();
  }
  float sp = trees <= 2 ? 2.6f : 2.4f;
  for (int i = 0; i < ORN_SEATS; i++) {
    tree_vis *T = &V.T[i];
    bool on = i < trees;
    T->x = ((float)i - (float)(trees - 1) * 0.5f) * sp;
    tree_x[i] = T->x;
    cw_node3d_set_position(T->node, v3(T->x, V.lift > 0 ? 0.1f : 0, 0));
    cw_node_set(T->node, "visible", cw_val_bool(on));
    cw_node3d_set_position(T->glow, v3(T->x, 1.7f, 1.6f));
    cw_node_set(T->glow, "visible", cw_val_bool(on));
  }
  elves_layout(trees, tree_x);
  /* the room in the ornaments: captured under the loading screen only (warm.c: every graphics rung, both layouts). A
   * capture in play draws its faces with the graphics rung of the moment, and a rung Auto stepped to builds a
   * pipeline the loading screen did not (tests/ornaments-hitch.mjs caught one at Medium) */
  if (cw_loading_active() || warm_busy()) { cw_node pr = cw_node_get(V.level, "Probe"); if (cw_node_valid(pr)) cw_reflection_probe_update(pr); }
  /* the camera: every tree whole, from the floor in front of them to over the stars, with room over them for the HUD */
  float fov = 34.0f * 3.14159265f / 180.0f;
  cw_vec2 cv = cw_r2d_canvas_size();
  float aspect = cv.y > 0 ? cv.x / cv.y : 16.0f / 9.0f;
  float w = (float)trees * sp + (trees == 1 ? 2.6f : 0.25f), h = 4.4f;
  float th = tanf(fov * 0.5f);
  float d = fmaxf(h * 0.5f / th, w * 0.5f / (th * aspect));
  float cy = 2.0f;
  cw_node3d_set_position(V.cam, v3(0, cy + 0.25f, d + 0.9f));
  cw_node3d_look_at(V.cam, v3(0, cy, 0.9f), v3(0, 1, 0));
  cw_node_set(V.cam, "fov", cw_val_float(34.0f));
  if (V.cam_on) { /* the art shots' camera stays through a new layout */
    cw_node3d_set_position(V.cam, v3(V.cam_v[0], V.cam_v[1], V.cam_v[2]));
    cw_node3d_look_at(V.cam, v3(V.cam_v[3], V.cam_v[4], V.cam_v[5]), v3(0, 1, 0));
    cw_node_set(V.cam, "fov", cw_val_float(V.cam_v[6]));
  }
  elves_set_raise(V.lift > 0 ? 0.1f : 0);
}

/* ── events ────────────────────────────────────────────────────────── */
static int spr_new(tree_vis *T) {
  for (int k = 0; k < SPR_MAX; k++)
    if (T->S[k].state == S_FREE) return k;
  return -1;
}
static void slot_pos(int tree, int r, int c, float *x, float *y, float *z) {
  const float *s = TL_SLOT[r * 7 + c];
  *x = V.T[tree].x + s[0], *y = s[1], *z = s[2] + V.lift;
}
static void kick(tree_vis *T, int r, int c, float v) {
  if (r < 0 || r >= ORN_ROWS || c < 0 || c >= ORN_COLS) return;
  int k = T->grid[r][c];
  if (k >= 0) T->S[k].swv += v;
}

static const uint32_t KIND_RGB[7] = { 0xffffff, 0xff2a2a, 0xffc23a, 0x3a7aff, 0x40d860, 0xc060ff, 0xe8f4ff };
static uint32_t g_rng = 0x2545f491u;
static float frand(void) { g_rng ^= g_rng << 13, g_rng ^= g_rng >> 17, g_rng ^= g_rng << 5; return (float)(g_rng & 0xffffff) / 16777215.0f; } /* the same on every host */
static void burst(t3_vec3 at, int kind, int n, float speed) {
  g_bursts++;
  {
    cw_vec2 cv = cw_r2d_canvas_size();
    cw_vec2 p = cw_camera3d_world_to_screen(V.cam, (cw_rect){ 0, 0, cv.x, cv.y }, at, NULL);
    g_burst_xy[0] = cv.x > 0 ? p.x / cv.x : 0, g_burst_xy[1] = cv.y > 0 ? p.y / cv.y : 0;
  }
  for (int k = 0; k < n; k++) {
    if (V.gn >= GLITTER_MAX) break;
    float a = frand() * 6.2831853f, b = frand() * 2 - 1, s = speed * (0.4f + 0.6f * frand());
    float cb = sqrtf(1 - b * b);
    int idx = V.gn++;
    V.G[idx].p = at;
    V.G[idx].v = v3(cosf(a) * cb * s, b * s + 0.9f, sinf(a) * cb * s * 0.6f + 0.4f);
    t3_color c = srgb((k % 3) ? KIND_RGB[kind] : 0xffe08a);
    float br = 3.0f + 3.0f * frand();
    V.G[idx].c = (t3_color){ c.r * br, c.g * br, c.b * br };
    V.G[idx].max = V.G[idx].life = 0.8f + 0.7f * frand();
    V.G[idx].size = 1.0f + 1.3f * frand();
    V.G[idx].spin = (frand() - 0.5f) * 12;
  }
}

void scene_night(const orn_night *n) {
  for (int i = 0; i < ORN_SEATS; i++) {
    tree_vis *T = &V.T[i];
    memset(T->S, 0, sizeof T->S);
    for (int r = 0; r < ORN_ROWS; r++)
      for (int c = 0; c < ORN_COLS; c++) T->grid[r][c] = -1;
    T->seq = i < n->trees ? n->t[i].ev_seq : 0;
    T->clk = 0, T->evi = 0, T->stages = 0;
    for (int s = 0; s < ORN_STAGES; s++) T->stage_k[s] = 0;
    T->hook_x = (float)(n->t[i].col - 3) * TL_DX, T->hook_v = 0;
    T->toss_t = T->swap_t = 999;
    T->last_drops = 0, T->last_swaps = 0, T->done_k = 0;
    /* the ornaments the night starts with (orn_tree_dress), already hanging */
    if (i < n->trees)
      for (int r = 0; r < ORN_ROWS; r++)
        for (int c = 0; c < ORN_COLS; c++) {
          int kind = n->t[i].cell[r][c], k;
          if (!kind || (k = spr_new(T)) < 0) continue;
          T->S[k] = (spr){ (uint8_t)kind, S_HANG, (int8_t)r, (int8_t)c, (float)r, 0, 1 };
          T->S[k].sw = 0.05f * sinf((float)(r * 7 + c) * 1.7f);
          T->grid[r][c] = k;
        }
  }
  V.gn = 0;
}

static void play_event(int i, const orn_tree *t, const orn_ev *e) {
  tree_vis *T = &V.T[i];
  switch (e->type) {
    case OEV_LAND: {
      int k = spr_new(T);
      if (k < 0) break;
      spr *s = &T->S[k];
      *s = (spr){ e->kind, S_FALL, (int8_t)e->r, (int8_t)e->c, -1, T->clk, 6 + 3 * (e->r + 1) };
      T->grid[e->r][e->c] = k;
      audio_sfx(SFX_DROP, 0.55f, 1.0f + 0.04f * (float)(e->c - 3), i);
      break;
    }
    case OEV_FALL: {
      int k = T->grid[e->r2][e->c];
      if (k < 0) break;
      spr *s = &T->S[k];
      s->state = S_FALL, s->fr = (float)e->r2, s->r = (int8_t)e->r, s->t0 = T->clk, s->dur = 6 + 4 * (e->r - e->r2);
      T->grid[e->r2][e->c] = -1, T->grid[e->r][e->c] = k;
      break;
    }
    case OEV_POP: {
      int k = T->grid[e->r][e->c];
      if (k < 0) break;
      T->S[k].state = S_POP, T->S[k].t0 = T->clk;
      T->grid[e->r][e->c] = -1;
      kick(T, e->r, e->c - 1, 1.5f), kick(T, e->r, e->c + 1, -1.5f), kick(T, e->r - 1, e->c, 1.0f);
      break;
    }
    case OEV_DUMP: {
      int k = T->grid[e->r][e->c];
      if (k < 0) break;
      spr *s = &T->S[k];
      float x, y, z;
      slot_pos(i, e->r, e->c, &x, &y, &z);
      s->state = S_DUMP, s->t0 = T->clk, s->at = v3(x, y, z);
      s->dump_v = v3(((float)e->c - 3) * 0.35f, 0.6f, 0.9f);
      T->grid[e->r][e->c] = -1;
      if (e->c == 3) audio_sfx(SFX_DUMP, 0.6f, 1, i);
      break;
    }
    case OEV_LIGHT: {
      int st = t->target > 0 ? e->n * ORN_STAGES / t->target : 0;
      if (st > ORN_STAGES) st = ORN_STAGES;
      if (st > T->stages) audio_sfx(SFX_LIGHT, 0.6f, 0.9f + 0.06f * (float)st, i);
      T->stages = st;
      break;
    }
    case OEV_CHAIN: {
      char w[24];
      snprintf(w, sizeof w, "Chain x%d!", e->n);
      hud_toast(i, w, 0xffd24a);
      audio_sfx(SFX_CHAIN, 0.8f, 0.9f + 0.12f * (float)e->n, i);
      elves_cheer(i, 2);
      if (i < GS.players && GS.ph == PH_NIGHT) cw_input_rumble(i, 0.3f, 0.5f, 160);
      break;
    }
    case OEV_DONE:
      hud_toast(i, "Tree lit!", 0xfff0a0);
      audio_sfx(SFX_LIT, 0.9f, 1, i);
      elves_cheer(i, 3);
      if (i < GS.players && GS.ph == PH_NIGHT) cw_input_rumble(i, 0.5f, 0.6f, 400);
      break;
  }
}

void scene_tick(const orn_night *n) {
  for (int i = 0; i < n->trees; i++) {
    tree_vis *T = &V.T[i];
    const orn_tree *t = &n->t[i];
    if (t->ev_seq != T->seq) {
      /* a new drop: whatever was still falling or bursting lands now */
      for (; T->evi < t->nev; T->evi++) (void)0;
      T->seq = t->ev_seq, T->clk = 0, T->evi = 0;
      T->toss_t = 0;
      elves_toss(i);
    }
    int pops = 0, chained = 0;
    while (T->evi < t->nev && t->ev[T->evi].at <= T->clk) {
      const orn_ev *e = &t->ev[T->evi++];
      if (e->type == OEV_POP) pops++;
      if (e->type == OEV_CHAIN) chained = 1;
      play_event(i, t, e);
    }
    if (pops) {
      audio_sfx(SFX_POP, 0.8f, 1.0f + 0.03f * (float)pops, i);
      if (!t->done && !chained) hud_toast(i, pops >= 5 ? "Super pop!" : pops >= 4 ? "Big pop!" : "Pop!", pops >= 4 ? 0xffd24a : 0xfff4e0);
      elves_cheer(i, 1);
      if (i < GS.players && GS.ph == PH_NIGHT) cw_input_rumble(i, 0.15f, 0.35f, 90);
    }
    if (t->swaps != T->last_swaps) T->last_swaps = t->swaps, T->swap_t = 0, audio_sfx(SFX_SWAP, 0.5f, 1, i);
    T->clk++, T->toss_t++, T->swap_t++;
    /* the sprites' own clocks: falls end in a bounce, pops burst, dumps leave */
    for (int k = 0; k < SPR_MAX; k++) {
      spr *s = &T->S[k];
      if (s->state == S_FALL && T->clk - s->t0 >= s->dur) {
        s->state = S_HANG;
        s->swv += ((float)((k * 7) % 5) - 2) * 0.6f;
        kick(T, s->r, s->c - 1, 0.8f), kick(T, s->r, s->c + 1, -0.8f), kick(T, s->r + 1, s->c, 0.5f);
        if (s->fr < 0) audio_sfx(SFX_LAND, 0.45f, 0.9f + 0.05f * (float)s->kind, i);
      } else if (s->state == S_POP) {
        int age = T->clk - s->t0;
        if (age == 9) {
          float x, y, z;
          slot_pos(i, s->r, s->c, &x, &y, &z);
          burst(v3(x, y, z + 0.05f), s->kind, 56, 1.9f);
        }
        if (age > 9) s->state = S_FREE;
      } else if (s->state == S_DUMP && T->clk - s->t0 > 50) s->state = S_FREE;
    }
  }
}

/* ── drawing ───────────────────────────────────────────────────────── */
/* Every ornament's loop hangs ORN_LOOP over its slot's middle, whatever its kind, so a column's loops are a row apart
 * (TL_DY) and an ornament drawn bigger than the grid grows down from its loop. Each kind is drawn as big as fits a row
 * with ORN_GAP to spare (its height, the bottom of its body to the top of its loop, measured on its model): up to
 * 1.2x across, and as tall as fits, at most a ninth squatter than round. Drawn 1.2x all round they touched the one
 * under them in a column (the tall drop by 7 cm). ORN_TOUCH=1 draws them so again (the grounding gate's control). */
#define ORN_LOOP 0.15f
#define ORN_GAP 0.02f
static float orn_h[7];
static bool g_touch;
static void orn_fit(void) {
  bool touch = g_touch = env_int("ORN_TOUCH", 0) != 0; /* (read at each layout: the test switches arrive after scene_init) */
  for (int k = 1; k <= 6; k++) {
    if (!orn_h[k]) {
      t3_geometry_compute_bounding_box(V.body_g[k]), t3_geometry_compute_bounding_box(V.cap_g[k]);
      float top = fmaxf(TL_KIND_TOP[k], V.cap_g[k]->bounding_box.max.y);
      orn_h[k] = top - V.body_g[k]->bounding_box.min.y;
    }
    float sy = fminf(1.2f, (TL_DY - ORN_GAP) / orn_h[k]);
    V.ksy[k] = touch ? 1.2f : sy, V.kxz[k] = touch ? 1.2f : fminf(1.2f, sy * 1.125f);
  }
}
static int nb[7], nc[7], nth;
static void put_ornament(int kind, t3_vec3 hook, float hang, float sw, float scale, bool thread) {
  if (kind < 1 || kind > 6) return;
  /* (the models are sized to the grid; drawn bigger, they fill the tree and read from across the room: orn_fit) */
  float sy = scale * V.ksy[kind], sxz = scale * V.kxz[kind];
  float top = TL_KIND_TOP[kind] * sy;
  /* the loop's top hangs hang metres under the hook, the ornament swung sw about the hook */
  float sx = sinf(sw), cx = cosf(sw);
  t3_vec3 loop = v3(hook.x + sx * hang, hook.y - cx * hang, hook.z);
  t3_vec3 c = v3(loop.x + sx * top, loop.y - cx * top, loop.z);
  t3_quat q = t3_quat_from_axis_angle(v3(0, 0, 1), sw);
  if (kind == ORN_PURPLE || kind == ORN_WILD) q = t3_quat_multiply(q, t3_quat_from_axis_angle(v3(0, 1, 0), 0.25f * sinf(V.t * 0.7f + hook.x * 3)));
  t3_vec3 s = v3(sxz, sy, sxz);
  if (nb[kind] < ORN_SEATS * (SPR_MAX + 4)) im_set(V.body[kind], nb[kind]++, c, q, s), im_set(V.cap[kind], nc[kind]++, c, q, s);
  if (thread && hang > 0.004f && nth < ORN_SEATS * (SPR_MAX + 4)) {
    /* a cylinder of unit height from the loop up to the hook */
    float dx = hook.x - loop.x, dy = hook.y - loop.y, dz = hook.z - loop.z, l = sqrtf(dx * dx + dy * dy + dz * dz);
    t3_vec3 mid = v3((hook.x + loop.x) * 0.5f, (hook.y + loop.y) * 0.5f, (hook.z + loop.z) * 0.5f);
    t3_vec3 up = v3(dx / l, dy / l, dz / l);
    t3_vec3 ax = v3(up.z, 0, -up.x);
    float al = sqrtf(ax.x * ax.x + ax.z * ax.z), ang = acosf(clampf(up.y, -1, 1));
    t3_quat tq = al > 1e-5f ? t3_quat_from_axis_angle(v3(ax.x / al, 0, ax.z / al), ang) : t3_quat_from_axis_angle(v3(0, 1, 0), 0);
    im_set(V.thread, nth++, mid, tq, v3(1, l, 1));
  }
}

static void hook_point(int tree, int r, int c, float *x, float *y, float *z) {
  const float *h = TL_HOOK[r * 7 + c];
  *x = V.T[tree].x + h[0], *y = h[1], *z = h[2] + V.lift;
}

void scene_draw(const orn_night *n, float alpha, float dt) {
  V.t += dt;
  for (int k = 1; k <= 6; k++) nb[k] = nc[k] = 0;
  nth = 0;
  int ndots = 0, nrings = 0, narrows = 0, nhooks = 0, nrails = 0, nbacks = 0;
  float lights_sum = 0, star_sum = 0;
  for (int i = 0; i < ORN_SEATS; i++)
    for (int r = 0; r < ORN_ROWS; r++)
      for (int c = 0; c < ORN_COLS; c++) V.hang_lo[i][r][c] = V.hang_hi[i][r][c] = -1;
  for (int i = 0; i < V.trees && i < n->trees; i++) {
    tree_vis *T = &V.T[i];
    const orn_tree *t = &n->t[i];
    float clk = (float)T->clk + alpha;
    /* the hanging ornaments swing on their threads, damped */
    for (int k = 0; k < SPR_MAX; k++) {
      spr *s = &T->S[k];
      if (s->state == S_FREE) continue;
      s->swv += (-38.0f * s->sw - 2.6f * s->swv) * dt;
      s->sw += s->swv * dt;
      s->sw = clampf(s->sw, -0.6f, 0.6f);
      float hx, hy, hz, sx, sy, sz;
      if (s->state == S_HANG) {
        hook_point(i, s->r, s->c, &hx, &hy, &hz);
        slot_pos(i, s->r, s->c, &sx, &sy, &sz);
        float loop = g_touch ? TL_KIND_TOP[s->kind] : ORN_LOOP; /* (the control: hung as before) */
        float hang = fmaxf(0, hy - (sy + loop));
        put_ornament(s->kind, v3(hx, hy, sz - 0.01f), hang, s->sw, 1, true);
        if (s->r >= 0 && s->r < ORN_ROWS && s->c >= 0 && s->c < ORN_COLS) { /* where it hangs, for the column check */
          float ly = hy - hang;
          V.hang_hi[i][s->r][s->c] = ly, V.hang_lo[i][s->r][s->c] = ly - orn_h[s->kind] * V.ksy[s->kind];
        }
      } else if (s->state == S_FALL) {
        float u = clampf((clk - (float)s->t0) / (float)s->dur, 0, 1), g = u * u;
        slot_pos(i, s->r, s->c, &sx, &sy, &sz);
        float fx, fy, fz;
        if (s->fr < 0) fx = T->x + (float)(s->c - 3) * TL_DX, fy = RAIL_Y - HELD_DROP - ORN_LOOP, fz = TL_FRONT_Z;
        else slot_pos(i, (int)s->fr, s->c, &fx, &fy, &fz);
        float y = fy + (sy - fy) * g, z = s->fr < 0 ? fz + (sz - fz) * sm((u - 0.55f) / 0.45f) : fz + (sz - fz) * u;
        put_ornament(s->kind, v3(sx, y + ORN_LOOP, z), 0, s->sw * 0.3f, 1, false);
      } else if (s->state == S_POP) {
        float age = clk - (float)s->t0, k2 = clampf(age / 9.0f, 0, 1);
        slot_pos(i, s->r, s->c, &sx, &sy, &sz);
        float sc = 1 + 0.4f * sm(k2) + 0.05f * sinf(age * 2.4f);
        float t0 = TL_KIND_TOP[s->kind] * V.ksy[s->kind]; /* (it swells about its middle) */
        put_ornament(s->kind, v3(sx, sy + ORN_LOOP - t0 + t0 * sc, sz), 0, 0.15f * sinf(age * 1.7f), sc, false);
      } else if (s->state == S_DUMP) {
        float age = (clk - (float)s->t0) / 60.0f;
        float y = s->at.y + s->dump_v.y * age - 4.9f * age * age;
        if (y < 0.12f) y = 0.12f;
        float sc = 1 - sm((age - 0.5f) / 0.35f);
        if (sc > 0.02f) put_ornament(s->kind, v3(s->at.x + s->dump_v.x * age, y + ORN_LOOP, s->at.z + s->dump_v.z * age), 0, age * 6, sc, false);
      }
    }
    /* the hook on its rail over the tree, eased to its column, and the held ornament swinging under it */
    float want = (float)(t->col - 3) * TL_DX;
    float acc = (want - T->hook_x) * 260.0f - T->hook_v * 30.0f;
    T->hook_v += acc * dt, T->hook_x += T->hook_v * dt;
    T->held_swv += (-30.0f * T->held_sw - 3.0f * T->held_swv + acc * 0.06f) * dt;
    T->held_sw = clampf(T->held_sw + T->held_swv * dt, -0.7f, 0.7f);
    t3_vec3 hk = v3(T->x + T->hook_x, RAIL_Y, TL_FRONT_Z);
    if (!t->done) {
      float bob = 0.02f * sinf(V.t * 2.6f + (float)i);
      hk.y += bob;
      im_set(V.carrier, nhooks, v3(hk.x, hk.y + 0.055f, hk.z), t3_quat_multiply(t3_quat_from_axis_angle(v3(0, 0, 1), 0.3f * sinf(V.t * 1.7f + (float)i)), t3_quat_from_axis_angle(v3(1, 0, 0), 1.5707963f)), v3(1, 1, 1));
      im_set(V.hooks, nhooks++, hk, t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(1.4f, 1.4f, 1.4f));
      /* the held one: tossed up from the elf's hands (or swapped with the next one), then on the hook */
      float tu = clampf((float)T->toss_t / 15.0f, 0, 1), su = clampf((float)T->swap_t / 14.0f, 0, 1);
      t3_vec3 hands = elves_hands(i);
      t3_vec3 hold = v3(hk.x, hk.y - 0.08f, hk.z);
      float u = fminf(tu, su);
      if (u < 1) {
        float e = sm(u);
        t3_vec3 p = v3(hands.x + (hold.x - hands.x) * e, hands.y + (hold.y - hands.y) * e + sinf(u * 3.14159f) * 0.5f, hands.z + (hold.z - hands.z) * e);
        put_ornament(t->held, p, 0, u * 6.2831853f, 1, false);
        if (su < 1) { /* the swapped one goes down to the hands */
          t3_vec3 q = v3(hold.x + (hands.x - hold.x) * e, hold.y + (hands.y - hold.y) * e + sinf(u * 3.14159f) * 0.35f, hold.z + (hands.z - hold.z) * e);
          put_ornament(t->next, q, 0, -u * 6.2831853f, 1, false);
        }
      } else put_ornament(t->held, hold, HELD_DROP - 0.08f, T->held_sw, 1, true);
      /* the next one, held up over the elf's head as big as one on the tree, in a ring of its own colour that breathes:
       * what comes after this drop reads at a glance (drawn small and bare it was lost against the tree) */
      if (su >= 1) {
        float k = tu < 1 ? sm(tu) : 1;
        float bob = 0.025f * sinf(V.t * 3.0f + (float)i);
        t3_vec3 up = v3(hands.x, hands.y + 0.06f + bob, hands.z + 0.05f);
        put_ornament(t->next, up, 0, 0.12f * sinf(V.t * 2.2f + (float)i), k, false);
        if (k > 0.05f && GS.ph == PH_NIGHT && t->next >= 1 && t->next <= 6) {
          float mid = up.y - orn_h[t->next] * 0.5f * V.ksy[t->next] * k; /* (its middle: half its height under its loop) */
          float g = (1.3f + 0.35f * sinf(V.t * 3.4f + (float)i)) * k;
          t3_color kc2 = srgb(KIND_RGB[t->next]);
          float rs = 1.45f * k;
          im_set(V.rings, nrings, v3(up.x, mid, up.z - 0.04f), t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(rs, rs, rs));
          im_set(V.backs, nbacks, v3(up.x, mid, up.z - 0.06f), t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(rs, rs, rs));
          t3_instanced_mesh_set_color_at(V.backs, nbacks++, (t3_color){ 0.012f, 0.016f, 0.035f });
          t3_instanced_mesh_set_color_at(V.rings, nrings++, (t3_color){ kc2.r * g, kc2.g * g, kc2.b * g });
        }
      }
      /* the guide down the column to where it will land, in the held ornament's colour; the ring there */
      int lr = orn_landing(t, t->col);
      t3_color kc = srgb(KIND_RGB[t->held]);
      if (lr >= 0 && t->busy == 0 && u >= 1 && !t->cpu && GS.ph == PH_NIGHT) { /* (a person's tree only: the computer kids' guides would be noise) */
        float sx, sy, sz;
        slot_pos(i, lr, t->col, &sx, &sy, &sz);
        float top = RAIL_Y - 0.3f;
        for (int d = 0; d < DOTS_PER; d++) {
          float k = ((float)d + fmodf(V.t * 1.2f, 1.0f)) / (float)DOTS_PER;
          float y = top + (sy + 0.16f - top) * k;
          if (y < sy + 0.14f) continue;
          float a = 0.35f + 0.65f * sinf(k * 3.14159f);
          im_set(V.dots, ndots, v3(T->x + (float)(t->col - 3) * TL_DX, y, TL_FRONT_Z - 0.02f), t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(1, 1, 1));
          t3_instanced_mesh_set_color_at(V.dots, ndots++, (t3_color){ kc.r * 2.2f * a, kc.g * 2.2f * a, kc.b * 2.2f * a });
        }
        float pulse = 1.6f + 0.5f * sinf(V.t * 4.0f);
        im_set(V.rings, nrings, v3(sx, sy, sz + 0.03f), t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(1, 1, 1));
        t3_instanced_mesh_set_color_at(V.rings, nrings++, (t3_color){ kc.r * pulse, kc.g * pulse, kc.b * pulse });
      }
      /* the hint: a gold arrow bobbing over the best column, and its landing ring breathing gold */
      if (t->hint_show && i < GS.players && GS.ph == PH_NIGHT && !t->cpu) {
        float bob = 0.04f * sinf(V.t * 5.0f);
        im_set(V.arrows, narrows++, v3(T->x + (float)(t->hint_col - 3) * TL_DX, RAIL_Y + 0.2f + bob, TL_FRONT_Z), t3_quat_from_axis_angle(v3(0, 1, 0), 0.785f), v3(1.7f, 1.7f, 1.7f));
        int hr = orn_landing(t, t->hint_col);
        if (hr >= 0 && t->hint_col != t->col) {
          float sx, sy, sz;
          slot_pos(i, hr, t->hint_col, &sx, &sy, &sz);
          float g = 1.4f + 0.6f * sinf(V.t * 3.0f);
          im_set(V.rings, nrings, v3(sx, sy, sz + 0.03f), t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(1.15f, 1.15f, 1.15f));
          t3_instanced_mesh_set_color_at(V.rings, nrings++, (t3_color){ 1.0f * g, 0.75f * g, 0.2f * g });
        }
      }
    }

    /* the lights: each stage swells in over half a second as it lights (the star first), then breathes slowly */
    int lit = t->done ? ORN_STAGES : T->stages;
    if (V.warm) lit = ORN_STAGES;
    g_stage_lit[i] = lit;
    for (int st = 0; st < ORN_STAGES; st++) {
      float want_k = st < lit ? 1.0f : 0.0f;
      T->stage_k[st] += (want_k - T->stage_k[st]) * (1 - expf(-dt * 4.0f));
    }
    T->done_k += ((t->done ? 1.0f : 0.0f) - T->done_k) * (1 - expf(-dt * 1.5f));
    /* the bulbs' colours, linear: deep enough that a lit bulb keeps its colour through the tone curve */
    static const t3_color BC[5] = { { 1, 0.05f, 0.03f }, { 1, 0.4f, 0.02f }, { 0.04f, 0.8f, 0.1f }, { 0.06f, 0.22f, 1 }, { 0.9f, 0.1f, 0.6f } };
    for (int k = 0; k < TL_BULBS; k++) {
      int st = (int)TL_BULB[k][3];
      float sk = T->stage_k[st];
      /* Each string has its own colour order and slow pulse. */
      unsigned seed = ((unsigned)k + 331u * (unsigned)i + 17u) * 2654435761u;
      seed = (seed ^ (seed >> 15)) * 2246822519u;
      t3_color c = BC[(seed >> 12) % 5];
      float breathe = 1 + 0.21f * sinf(V.t * (0.72f + 0.003f * (seed & 255)) + (seed >> 24) * 0.025f);
      float b = 0.18f + sk * (4.5f + 2.0f * T->done_k) * breathe; /* (unlit: coloured glass in the dark) */
      t3_instanced_mesh_set_color_at(T->bulbs, k, (t3_color){ c.r * b + 0.012f, c.g * b + 0.012f, c.b * b + 0.014f });
      float h = sk * (0.2f + 0.12f * T->done_k) * breathe;
      t3_instanced_mesh_set_color_at(T->halos, k, (t3_color){ c.r * h + 0.02f * h, c.g * h + 0.02f * h, c.b * h + 0.02f * h });
    }
    if (T->bulbs->instance_color) T->bulbs->instance_color->version++;
    if (T->halos->instance_color) T->halos->instance_color->version++;
    /* the gold beads: each lit branch's garland drawn on along its swags as its lights swell in */
    for (int k = 0; k < TL_BEADS; k++) {
      float sk = T->stage_k[(int)TL_BEAD[k][3]], u = TL_BEAD[k][4];
      float sc = sm((sk * 1.25f - u) / 0.12f);
      im_set(T->beads, k, v3(TL_BEAD[k][0], TL_BEAD[k][1], TL_BEAD[k][2]), t3_quat_from_axis_angle(v3(0, 1, 0), 0), v3(sc, sc, sc));
    }
    im_done(T->beads, TL_BEADS);
    float star = T->stage_k[0];
    T->star_m->emissive_intensity = star * (0.18f + 0.15f * T->done_k + 0.04f * sinf(V.t * 1.1f));
    if (star > star_sum) star_sum = star;
    float lk = 0;
    for (int st = 0; st < ORN_STAGES; st++) lk += T->stage_k[st];
    lk /= ORN_STAGES;
    lights_sum += lk;
    star_sum += star;
    cw_node_set(T->glow, "energy", cw_val_float(lk * (6.0f + 3.0f * T->done_k)));
  }
  /* a column's ornaments: the room between each hanging one and the one hanging in the row under it */
  {
    int gap = 9999, pairs = 0;
    for (int i = 0; i < ORN_SEATS; i++)
      for (int r = 0; r + 1 < ORN_ROWS; r++)
        for (int c = 0; c < ORN_COLS; c++)
          if (V.hang_hi[i][r][c] > 0 && V.hang_hi[i][r + 1][c] > 0) {
            int g = (int)lroundf((V.hang_lo[i][r][c] - V.hang_hi[i][r + 1][c]) * 1000);
            pairs++, gap = g < gap ? g : gap;
          }
    g_col_gap_mm = gap, g_col_pairs = pairs;
  }
  flash_feed(&V.fm_star, star_sum); /* (once a frame: the brightest star) */
  flash_feed(&V.fm_lights, lights_sum / (float)(V.trees > 0 ? V.trees : 1));
  im_done(V.hooks, nhooks), im_done(V.carrier, nhooks), im_done(V.rails, nrails), im_done(V.dots, ndots), im_done(V.rings, nrings), im_done(V.arrows, narrows), im_done(V.backs, nbacks);
  for (int k = 1; k <= 6; k++) im_done(V.body[k], nb[k]), im_done(V.cap[k], nc[k]);
  im_done(V.thread, nth);
  /* glitter: falls slowly, drifts, twinkles out */
  int out = 0;
  float gl = 0;
  for (int k = 0; k < V.gn; k++) {
    if (V.G[k].life <= 0) continue;
    V.G[k].life -= dt;
    V.G[k].v.y -= 2.2f * dt;
    V.G[k].v.x *= 1 - dt * 1.8f, V.G[k].v.y *= 1 - dt * 1.8f, V.G[k].v.z *= 1 - dt * 1.8f;
    V.G[k].p.x += V.G[k].v.x * dt, V.G[k].p.y += V.G[k].v.y * dt, V.G[k].p.z += V.G[k].v.z * dt;
    if (V.G[k].life <= 0) continue;
    V.G[out] = V.G[k];
    float lf = V.G[out].life / V.G[out].max, s = V.G[out].size * (lf < 0.3f ? lf / 0.3f : 1);
    im_set(V.glitter, out, V.G[out].p, t3_quat_from_axis_angle(v3(0, 0, 1), V.G[out].spin * V.G[out].life), v3(s, s, s));
    t3_instanced_mesh_set_color_at(V.glitter, out, V.G[out].c);
    { float px = 0.028f * s * 245.0f; gl += px * px * fminf(1.0f, lf * 2.0f); } /* its area on screen (px), lit as it fades */
    out++;
  }
  V.gn = out;
  { /* the glitter as a flash: its lit area against a sixth of the screen (the Harding area), as the meter judges a flash */
    cw_vec2 cv = cw_r2d_canvas_size();
    flash_feed(&V.fm_glitter, fminf(1, gl / fmaxf(1, cv.x * cv.y / 6.0f)));
  }
  im_done(V.glitter, out);
  elves_sync(n, dt);
  /* the grounding check: every stand on the floor, every present on the skirt (1.2 cm of felt), every elf on its soles */
  int placed = 0, floating = 0;
  for (int i = 0; i < V.trees; i++) {
    t3_vec3 p = cw_node3d_global_position(V.T[i].node);
    placed++, floating += p.y > 0.005f;
    for (int k = 0; k < 5; k++) {
      t3_vec3 q = cw_node3d_global_position(V.T[i].presents[k]);
      placed++, floating += q.y > 0.012f + 0.005f;
    }
    placed++, floating += elves_sole_y(i) > 0.005f + elves_hop(i);
  }
  g_props_placed = placed, g_props_floating = floating;
}

/* every hidden thing shown for the warm-up's draws: every tree, one of each ornament, the hook, the guide, a ring, an
 * arrow, glitter, every light lit, every face part of every elf */
void scene_warm(bool on) {
  V.warm = on;
  for (int i = 0; i < ORN_SEATS; i++) cw_node_set(V.T[i].node, "visible", cw_val_bool(on || i < V.trees));
  if (!on) return;
  t3_quat q0 = t3_quat_from_axis_angle(v3(0, 1, 0), 0);
  for (int k = 1; k <= 6; k++) {
    t3_vec3 p = v3(V.T[0].x + (float)(k - 3) * 0.25f, 1.5f, 1.2f);
    im_set(V.body[k], 0, p, q0, v3(1, 1, 1)), im_set(V.cap[k], 0, p, q0, v3(1, 1, 1));
    im_done(V.body[k], 1), im_done(V.cap[k], 1);
  }
  t3_vec3 p = v3(V.T[0].x, 2.0f, 1.2f);
  im_set(V.thread, 0, p, q0, v3(1, 0.05f, 1)), im_done(V.thread, 1);
  im_set(V.hooks, 0, p, q0, v3(1, 1, 1)), im_done(V.hooks, 1);
  im_set(V.carrier, 0, p, q0, v3(1, 1, 1)), im_done(V.carrier, 1);
  im_set(V.rails, 0, p, t3_quat_from_axis_angle(v3(0, 0, 1), 1.5707963f), v3(1, 1.9f, 1)), im_done(V.rails, 1);
  im_set(V.dots, 0, p, q0, v3(1, 1, 1)), t3_instanced_mesh_set_color_at(V.dots, 0, (t3_color){ 1, 1, 1 }), im_done(V.dots, 1);
  im_set(V.rings, 0, p, q0, v3(1, 1, 1)), t3_instanced_mesh_set_color_at(V.rings, 0, (t3_color){ 1, 1, 1 }), im_done(V.rings, 1);
  im_set(V.arrows, 0, p, q0, v3(1, 1, 1)), im_done(V.arrows, 1);
  im_set(V.backs, 0, p, q0, v3(1, 1, 1)), t3_instanced_mesh_set_color_at(V.backs, 0, (t3_color){ 0.012f, 0.016f, 0.035f }), im_done(V.backs, 1);
  im_set(V.glitter, 0, p, q0, v3(1, 1, 1)), t3_instanced_mesh_set_color_at(V.glitter, 0, (t3_color){ 2, 2, 2 }), im_done(V.glitter, 1);
  for (int i = 0; i < ORN_SEATS; i++) V.T[i].star_m->emissive_intensity = 2;
  if (!env_int("ORN_WARM_FACES_OFF", 0)) elves_warm(V.trees); /* (=1: the hitch gate's control for the faces) */
}

cw_vec2 scene_screen_of(int tree, int r, int c) {
  float x, y, z;
  if (r < 0) x = V.T[tree].x + (float)(c - 3) * TL_DX, y = RAIL_Y, z = TL_FRONT_Z;
  else slot_pos(tree, r, c, &x, &y, &z);
  cw_vec2 cv = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(V.cam, (cw_rect){ 0, 0, cv.x, cv.y }, v3(x, y, z), NULL);
}
cw_rect scene_tree_rect(int tree) {
  cw_vec2 cv = cw_r2d_canvas_size();
  cw_rect vp = { 0, 0, cv.x, cv.y };
  float x = V.T[tree].x;
  cw_vec2 a = cw_camera3d_world_to_screen(V.cam, vp, v3(x - 1.05f, TL_TOP, 0.4f), NULL);
  cw_vec2 b = cw_camera3d_world_to_screen(V.cam, vp, v3(x + 1.05f, 0, 0.4f), NULL);
  return (cw_rect){ a.x, a.y, b.x - a.x, b.y - a.y };
}

void scene_cam_override(bool on, const float *v) {
  V.cam_on = on;
  if (on && v) memcpy(V.cam_v, v, sizeof(float) * 7);
  scene_layout(V.trees);
}
