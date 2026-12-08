/* elfbowl's Christmas dressing (dress.h). Lengths are the simulation's px until VW() turns them into render units. */
#include "dress.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/resource.h"
#include "bowl.h"
#include "geo.h"
#include "tex.h"
#include "view.h"

#define CAP_X (BW_LANE_W * 0.5f + BW_GUT_W)
#define KICK_Z0 (BW_PIN_ROW_Z - 150.0f)
#define MASK_Z 4200.0f
#define MASK_Y0 560.0f
#define MASK_Y1 900.0f
#define BULB_COLOURS 4

static struct {
  cw_node root, rails[2], bulbs[BULB_COLOURS];
  t3_material *bulb_m[BULB_COLOURS], *tree_lights[BULB_COLOURS];
  float rise, t;
  cw_res tree, presents, garland, wreath;
  float raise_px;
  t3_material *lantern_m[3];
} D;

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color srgb(uint32_t hex) { return (t3_color){ lin((float)((hex >> 16) & 255) / 255.0f), lin((float)((hex >> 8) & 255) / 255.0f), lin((float)(hex & 255) / 255.0f) }; }
static t3_vec3 P3(float x, float y, float z) { return (t3_vec3){ VW(x), VW(y), VW(z) }; }

static t3_texture *texture(uint8_t *px, int w, int h, bool repeat) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  t->generate_mipmaps = true;
  if (repeat) t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}

static cw_node piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  t3_object *grp = t3_group_new();
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = receive;
  t3_object_add(grp, mesh);
  cw_node3d_set_object(n, grp);
  t3_release(mesh), t3_release(grp), t3_release(g), t3_release(m);
  return n;
}

static void set_mat(t3_object *o, t3_material *m) {
  if (!o || o->type != T3_MESH) CW_FATAL("elfbowl: a prop part is not a mesh");
  t3_mesh *mesh = (t3_mesh *)o;
  for (int i = 0; i < mesh->material_count; i++) t3_retain(m), t3_release(mesh->materials[i]), mesh->materials[i] = m;
  o->cast_shadow = o->receive_shadow = true;
}
static t3_object *named(t3_object *root, const char *name) {
  t3_object *o = t3_object_get_by_name(root, name);
  if (!o) CW_FATAL("elfbowl: a prop has no %s", name);
  return o;
}
static cw_node instance(cw_node parent, const char *name, cw_res res, t3_vec3 at, float yaw, float scale) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  t3_object *grp = t3_group_new();
  t3_object *inst = cw_gltf_instantiate(res);
  if (!inst) CW_FATAL("elfbowl: %s did not instantiate", name);
  t3_object_add(grp, inst);
  t3_release(inst);
  cw_node3d_set_object(n, grp);
  t3_release(grp);
  cw_node3d_set_position(n, at);
  cw_node3d_set_quaternion(n, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, yaw));
  cw_node3d_set_scale(n, (t3_vec3){ scale, scale, scale });
  return n;
}
static t3_material *paper(uint32_t hex) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = 0.42f, m->clearcoat = 0.4f, m->clearcoat_roughness = 0.25f;
  return m;
}
static t3_material *glow(uint32_t hex, float k) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  t3_color c = srgb(hex);
  m->color = c, m->roughness = 0.35f;
  m->emissive = c, m->emissive_intensity = k;
  return m;
}
static t3_material *gold(void) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = srgb(0xf2c45a), m->roughness = 0.26f, m->metalness = 1;
  return m;
}

/* a C9 bulb and its socket, 18 px tall, standing on its base */
static t3_geometry *bulb_geometry(void) {
  static const float P[][2] = { { 0, 6 }, { 2.4f, 6.2f }, { 3.8f, 8.5f }, { 4.6f, 11.5f }, { 4.2f, 14.5f }, { 3.0f, 16.8f }, { 1.4f, 18.0f }, { 0, 18.3f } };
  t3_vec2 pts[8];
  for (int i = 0; i < 8; i++) pts[i] = (t3_vec2){ VW(P[i][0]), VW(P[i][1]) };
  return t3_lathe_geometry_new(pts, 8, 14, 0, 6.2831853f);
}

/* strings of lights: bulbs at the given points (px), standing (up) or hanging (down), colours in turn */
typedef struct { float x, y, z; bool hang; } bulb_at;
static void lights(cw_node parent, const bulb_at *at, int n) {
  static const uint32_t COL[BULB_COLOURS] = { 0xff3a3a, 0xffc24a, 0x3aff6a, 0x4a8cff };
  t3_geometry *g = bulb_geometry();
  for (int c = 0; c < BULB_COLOURS; c++) {
    int k = 0;
    for (int i = c; i < n; i += BULB_COLOURS) k++;
    if (!D.bulb_m[c]) D.bulb_m[c] = glow(COL[c], 5.0f);
    t3_retain(D.bulb_m[c]);
    t3_instanced_mesh *im = t3_instanced_mesh_new(g, D.bulb_m[c], k);
    k = 0;
    for (int i = c; i < n; i += BULB_COLOURS) {
      t3_mat4 m;
      t3_quat q = at[i].hang ? t3_quat_from_axis_angle((t3_vec3){ 1, 0, 0 }, 3.14159265f) : t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, 0);
      t3_mat4_compose(&m, P3(at[i].x, at[i].y, at[i].z), q, (t3_vec3){ 1.6f, 1.6f, 1.6f });
      t3_instanced_mesh_set_matrix_at(im, k++, &m);
    }
    im->mesh.base.cast_shadow = false, im->mesh.base.receive_shadow = false;
    cw_node node = cw_node_new("Node3D", "Bulbs");
    cw_node_add_child(parent, node);
    t3_object *grp = t3_group_new();
    t3_object_add(grp, im);
    cw_node3d_set_object(node, grp);
    t3_release(im), t3_release(grp);
    D.bulbs[c] = node;
  }
  t3_release(g);
  /* the sockets: dark green, one instanced draw */
  t3_geometry *sg = t3_cylinder_geometry_new(VW(2.4f), VW(2.6f), VW(6.5f), 10, 1, false);
  t3_material *sm = t3_mesh_standard_material_new(0xffffff);
  sm->color = srgb(0x1d4a22), sm->roughness = 0.5f;
  t3_instanced_mesh *im = t3_instanced_mesh_new(sg, sm, n);
  for (int i = 0; i < n; i++) {
    t3_mat4 m;
    float y = at[i].hang ? at[i].y - 5.1f : at[i].y + 5.1f;
    t3_mat4_compose(&m, P3(at[i].x, y, at[i].z), t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, 0), (t3_vec3){ 1.6f, 1.6f, 1.6f });
    t3_instanced_mesh_set_matrix_at(im, i, &m);
  }
  cw_node node = cw_node_new("Node3D", "Sockets");
  cw_node_add_child(parent, node);
  t3_object *grp = t3_group_new();
  t3_object_add(grp, im);
  cw_node3d_set_object(node, grp);
  t3_release(im), t3_release(grp), t3_release(sg), t3_release(sm);
}

/* a candy-cane bumper rail along one gutter: straight to the deck, hooked over at the bowler's end */
static cw_node rail(cw_node parent, float side, t3_material *m) {
  gb b = { 0 };
  enum { N = 120 };
  float pts[N][3];
  const float R = BW_BUMPER_H * 0.5f + 2, x = side * (BW_LANE_W * 0.5f + R), y = R, z0 = BW_FOUL_Z, z1 = BW_PIN_ROW_Z - 150;
  /* the crook: a circle standing over the rail's end, from the end of its curl round to the rail */
  const float hr = 30, yc = y + hr, zc = z0 + hr;
  const int HOOK = 22;
  int k = 0;
  for (int i = 0; i < HOOK; i++, k++) {
    float an = 3.14159265f * 1.3f * (1 - (float)i / (float)(HOOK - 1));
    pts[k][0] = VW(x), pts[k][1] = VW(yc - cosf(an) * hr), pts[k][2] = VW(zc - sinf(an) * hr);
  }
  for (int i = 1; k < N; i++, k++) {
    float t = (float)i / (float)(N - HOOK);
    pts[k][0] = VW(x), pts[k][1] = VW(y), pts[k][2] = VW(zc + (z1 - zc) * t);
  }
  gb_tube(&b, (const float (*)[3])pts, N, VW(R), 28);
  /* posts down into the channel every few boards, so the rail stands on the gutter, not over it */
  for (float z = zc + 200; z < z1 - 60; z += 420) gb_cyl(&b, VW(x), VW(-40), VW(z), VW(y), VW(7), 14, false);
  /* the texture's v runs one stripe repeat every few points */
  for (int i = 0; i < b.nv; i++) b.uv[i * 2 + 1] *= 0.12f;
  t3_retain(m);
  return piece(parent, "BumperRail", gb_geometry(&b), m, true, true);
}

/* ── the room ──────────────────────────────────────────────────────────── */

/* the workshop round the lane: its walls, the ceiling and everything hanging from it, the toy shelf (px) */
#define RX 860.0f   /* the side walls */
#define RZ0 -3700.0f /* deep enough for the aim camera, high behind the bowler, to stand inside */
#define RZ1 4900.0f /* the end wall behind the curtain */
#define CEIL 1500.0f
#define BAY 900.0f

/* a set of meshes in a few colours, each colour one draw */
enum { TOY_RED, TOY_GREEN, TOY_BLUE, TOY_GOLD, TOY_WHITE, TOY_FUR, TOY_DARK, TOY_SKIN, TOY_YELLOW, TOY_PURPLE, TOY_CREAM, TOY_N };
static gb TOY[TOY_N];

static float TB_X, TB_Z, TB_C, TB_S;
static void tb(gb *b, float fx, float y, float fz, float rx, float ry, float rz) {
  gb_ellipsoid(b, TB_X + fx * TB_C - fz * TB_S, y, TB_Z + fx * TB_S + fz * TB_C, rx, ry, rz, 14);
}
/* a teddy bear sitting on a shelf, looking along yaw (0: into the room, +x) */
static void teddy(float x, float y, float z, float yaw, int fur) {
  TB_X = x, TB_Z = z, TB_C = cosf(yaw), TB_S = sinf(yaw);
  gb *f = &TOY[fur];
  tb(f, 0, y + 34, 0, 30, 34, 28);
  tb(f, 2, y + 86, 0, 25, 24, 25);
  tb(f, -2, y + 106, -19, 10, 10, 7);
  tb(f, -2, y + 106, 19, 10, 10, 7);
  tb(f, 20, y + 14, -24, 22, 11, 12);
  tb(f, 20, y + 14, 24, 22, 11, 12);
  tb(f, 10, y + 46, -30, 12, 22, 11);
  tb(f, 10, y + 46, 30, 12, 22, 11);
  tb(&TOY[TOY_CREAM], 22, y + 80, 0, 9, 9, 11);
  tb(&TOY[TOY_CREAM], 24, y + 36, 0, 8, 20, 18);
  tb(&TOY[TOY_DARK], 31, y + 84, 0, 4, 3.5f, 5);
  tb(&TOY[TOY_DARK], 21, y + 94, -9, 3, 4, 3);
  tb(&TOY[TOY_DARK], 21, y + 94, 9, 3, 4, 3);
  /* a red bow at the neck */
  tb(&TOY[TOY_RED], 20, y + 64, -8, 5, 7, 9);
  tb(&TOY[TOY_RED], 20, y + 64, 8, 5, 7, 9);
}
static void drum(float x, float y, float z, int body) {
  gb_cyl(&TOY[body], x, y + 4, z, y + 50, 32, 24, false);
  gb_cyl(&TOY[TOY_WHITE], x, y + 50, z, y + 52, 31, 24, true);
  gb_band(&TOY[TOY_GOLD], x, y, z, y + 6, 31, 34, 24);
  gb_band(&TOY[TOY_GOLD], x, y + 47, z, y + 53, 31, 34, 24);
}
static void blocks(float x, float y, float z) {
  gb_box(&TOY[TOY_RED], x, y + 18, z - 22, 18, 18, 18, 0.2f);
  gb_box(&TOY[TOY_BLUE], x, y + 18, z + 20, 18, 18, 18, -0.3f);
  gb_box(&TOY[TOY_YELLOW], x, y + 54, z, 18, 18, 18, 0.6f);
}
static void top(float x, float y, float z, int a, int b) {
  static const float P[][2] = { { 0.5f, 0 }, { 10, 6 }, { 24, 22 }, { 30, 32 }, { 24, 40 }, { 8, 46 }, { 4, 47 } };
  static const float Q[][2] = { { 4, 47 }, { 4, 66 }, { 6, 68 }, { 0, 69 } };
  gb_lathe(&TOY[a], x, y, z, P, 7, 24);
  gb_lathe(&TOY[b], x, y, z, Q, 4, 12);
  gb_band(&TOY[b], x, y + 28, z, y + 34, 29, 31, 24);
}
static void nutcracker(float x, float y, float z) {
  gb_cyl(&TOY[TOY_DARK], x, y, z - 8, y + 34, 7, 12, true);
  gb_cyl(&TOY[TOY_DARK], x, y, z + 8, y + 34, 7, 12, true);
  gb_cyl(&TOY[TOY_RED], x, y + 32, z, y + 82, 17, 16, true);
  gb_band(&TOY[TOY_GOLD], x, y + 40, z, y + 45, 17, 18.5f, 16);
  gb_ellipsoid(&TOY[TOY_SKIN], x, y + 96, z, 14, 16, 14, 14);
  gb_ellipsoid(&TOY[TOY_WHITE], x + 9, y + 86, z, 7, 9, 11, 10);
  gb_cyl(&TOY[TOY_DARK], x, y + 104, z, y + 134, 15, 16, true);
  gb_band(&TOY[TOY_GOLD], x, y + 106, z, y + 111, 15, 16.5f, 16);
  gb_ellipsoid(&TOY[TOY_DARK], x + 13, y + 99, z - 5, 2, 2.5f, 2, 6);
  gb_ellipsoid(&TOY[TOY_DARK], x + 13, y + 99, z + 5, 2, 2.5f, 2, 6);
  gb_ellipsoid(&TOY[TOY_RED], x + 14, y + 94, z, 2.5f, 2.5f, 2.5f, 6);
  for (int k = 0; k < 3; k++) gb_ellipsoid(&TOY[TOY_GOLD], x + 16.5f, y + 52 + (float)k * 10, z, 2, 2.5f, 2.5f, 6);
}
static void ball(float x, float y, float z, int a) {
  gb_ellipsoid(&TOY[a], x, y + 26, z, 26, 26, 26, 20);
  gb_band(&TOY[TOY_WHITE], x, y + 22, z, y + 30, 25.4f, 26.4f, 24);
}
/* a little engine on its wheels, running along z */
static void train(float x, float y, float z) {
  gb_box(&TOY[TOY_GREEN], x, y + 26, z, 20, 14, 38, 0);
  gb_cyl(&TOY[TOY_GREEN], x, y + 40, z + 14, y + 44, 17, 16, true);
  gb_box(&TOY[TOY_RED], x, y + 52, z - 22, 21, 24, 16, 0);
  gb_box(&TOY[TOY_DARK], x, y + 78, z - 22, 24, 3, 19, 0);
  gb_cyl(&TOY[TOY_DARK], x, y + 40, z + 26, y + 70, 6, 12, true);
  gb_band(&TOY[TOY_GOLD], x, y + 64, z + 26, y + 70, 6, 8, 12);
  for (int k = 0; k < 3; k++)
    for (int s = -1; s <= 1; s += 2) gb_ellipsoid(&TOY[TOY_DARK], x + (float)s * 21, y + 12, z - 24 + (float)k * 24, 3, 11, 11, 12);
}

/* a paper lantern hanging on its cord, its colour glowing from inside */
static void lantern(gb *paper, gb *gilt, float x, float yb, float z) {
  static const float P[][2] = { { 16, 0 }, { 38, 8 }, { 50, 26 }, { 54, 50 }, { 50, 74 }, { 38, 92 }, { 16, 100 } };
  gb_lathe(paper, x, yb, z, P, 7, 24);
  /* gold hoops round its middle */
  gb_band(gilt, x, yb + 30, z, yb + 34, 51, 53.5f, 24);
  gb_band(gilt, x, yb + 66, z, yb + 70, 51, 53.5f, 24);
  gb_cyl(gilt, x, yb - 8, z, yb + 4, 20, 16, true);
  gb_cyl(gilt, x, yb + 96, z, yb + 108, 20, 16, true);
  gb_cyl(gilt, x, yb + 108, z, CEIL, 2, 6, false);
  /* a tassel under it */
  gb_cyl(gilt, x, yb - 34, z, yb - 8, 3, 8, false);
  gb_ellipsoid(gilt, x, yb - 38, z, 7, 9, 7, 10);
}

static void room(cw_node parent) {
  const float mx = 0, my = CEIL * 0.5f, mz = (RZ0 + RZ1) * 0.5f; /* the room's middle: every wall faces it */
  /* the walls: wainscot, a cap rail, green striped wallpaper with gold stars, a crown moulding; both sides and both ends */
  {
    t3_texture *wt = texture(bw_tex_wall(), BW_WALL_TEX, BW_WALL_TEX, true);
    t3_material *wm = t3_mesh_standard_material_new(0xffffff);
    wm->roughness = 0.75f;
    t3_material_set_map(wm, wt), t3_release(wt);
    gb w = { 0 };
    for (int s = -1; s <= 1; s += 2) {
      float x = (float)s * RX, u1 = (RZ1 - RZ0) / BAY;
      float p[4][3] = { { VW(x), 0, VW(RZ0) }, { VW(x), VW(CEIL), VW(RZ0) }, { VW(x), VW(CEIL), VW(RZ1) }, { VW(x), 0, VW(RZ1) } };
      float uv[4][2] = { { 0, 0 }, { 0, 1 }, { u1, 1 }, { u1, 0 } };
      gb_quad_facing(&w, p, uv, VW(mx), VW(my), VW(mz));
    }
    for (int e = 0; e < 2; e++) {
      float z = e ? RZ1 : RZ0, u1 = 2 * RX / BAY;
      float p[4][3] = { { VW(-RX), 0, VW(z) }, { VW(-RX), VW(CEIL), VW(z) }, { VW(RX), VW(CEIL), VW(z) }, { VW(RX), 0, VW(z) } };
      float uv[4][2] = { { 0, 0 }, { 0, 1 }, { u1, 1 }, { u1, 0 } };
      gb_quad_facing(&w, p, uv, VW(mx), VW(my), VW(mz));
    }
    piece(parent, "Walls", gb_geometry(&w), wm, false, true);
  }
  /* the ceiling: cream boards, crossed by red-painted beams with a gold edge, and two runs of beams along the room */
  {
    t3_texture *ct = texture(bw_tex_ceiling(), BW_CEIL_TEX, BW_CEIL_TEX, true);
    t3_material *cm = t3_mesh_standard_material_new(0xffffff);
    cm->roughness = 0.8f;
    t3_material_set_map(cm, ct), t3_release(ct);
    gb c = { 0 };
    float p[4][3] = { { VW(-RX), VW(CEIL), VW(RZ0) }, { VW(-RX), VW(CEIL), VW(RZ1) }, { VW(RX), VW(CEIL), VW(RZ1) }, { VW(RX), VW(CEIL), VW(RZ0) } };
    float uv[4][2] = { { 0, 0 }, { 0, (RZ1 - RZ0) / 700 }, { 2 * RX / 700, (RZ1 - RZ0) / 700 }, { 2 * RX / 700, 0 } };
    gb_quad_facing(&c, p, uv, VW(mx), VW(my), VW(mz));
    piece(parent, "Ceiling", gb_geometry(&c), cm, false, true);
    gb bm = { 0 }, tr = { 0 };
    for (float z = RZ0 + 400; z < RZ1 - 100; z += 700) {
      gb_box(&bm, 0, VW(CEIL - 44), VW(z), VW(RX), VW(44), VW(34), 0);
      gb_box(&tr, 0, VW(CEIL - 90), VW(z), VW(RX), VW(3), VW(36), 0);
    }
    for (int s = -1; s <= 1; s += 2) gb_box(&bm, VW((float)s * 440), VW(CEIL - 30), VW((RZ0 + RZ1) * 0.5f), VW(26), VW(30), VW((RZ1 - RZ0) * 0.5f), 0);
    /* the crown along the top of every wall */
    for (int s = -1; s <= 1; s += 2) gb_box(&bm, VW((float)s * (RX - 16)), VW(CEIL - 26), VW((RZ0 + RZ1) * 0.5f), VW(16), VW(26), VW((RZ1 - RZ0) * 0.5f), 0);
    gb_box(&bm, 0, VW(CEIL - 26), VW(RZ1 - 16), VW(RX), VW(26), VW(16), 0);
    t3_material *beam = t3_mesh_physical_material_new(0xffffff);
    beam->color = srgb(0xa81c22), beam->roughness = 0.5f, beam->clearcoat = 0.35f, beam->clearcoat_roughness = 0.3f;
    piece(parent, "Beams", gb_geometry(&bm), beam, false, true);
    piece(parent, "BeamTrim", gb_geometry(&tr), gold(), false, true);
  }
  /* windows: tall ones along both walls onto the snowy night (the toy shelf's stretch of the near wall has none), a wreath
   * in each; two tall windows in the end wall either side of the curtain and a wide one over it, onto the village */
  {
    t3_texture *gt = texture(bw_tex_window(), BW_WINDOW_TEX_W, BW_WINDOW_TEX_H, false);
    t3_material *glass = t3_mesh_standard_material_new(0xffffff);
    glass->color = (t3_color){ 0.02f, 0.02f, 0.03f }, glass->roughness = 0.2f;
    glass->emissive = (t3_color){ 1, 1, 1 }, glass->emissive_intensity = 1.15f;
    t3_material_set_texture(glass, T3_EMISSIVE_MAP, gt), t3_release(gt);
    t3_texture *vt = texture(bw_tex_view(), BW_VIEW_TEX_W, BW_VIEW_TEX_H, false);
    t3_material *view = t3_mesh_standard_material_new(0xffffff);
    view->color = (t3_color){ 0.02f, 0.02f, 0.03f }, view->roughness = 0.2f;
    view->emissive = (t3_color){ 1, 1, 1 }, view->emissive_intensity = 1.05f;
    t3_material_set_texture(view, T3_EMISSIVE_MAP, vt), t3_release(vt);
    t3_material *frame = t3_mesh_physical_material_new(0xffffff);
    frame->color = srgb(0xf1ece0), frame->roughness = 0.45f, frame->clearcoat = 0.3f;
    t3_material *snow = t3_mesh_physical_material_new(0xffffff);
    snow->color = srgb(0xf7f9ff), snow->roughness = 0.9f, snow->sheen = 1, snow->sheen_color = (t3_color){ 0.8f, 0.85f, 1 };
    gb gl = { 0 }, vw = { 0 }, fr = { 0 }, sn = { 0 };
    const float wy = 700, hw = 190, hh = 260;
    for (int s = -1; s <= 1; s += 2)
      for (float zc = RZ0 + BAY * 0.5f; zc < RZ1; zc += BAY) {
        if (s < 0 && zc > 2700) continue; /* the toy shelf */
        float x = (float)s * (RX - 2), in = -(float)s;
        float q[4][3] = { { VW(x), VW(wy - hh), VW(zc - hw) }, { VW(x), VW(wy + hh), VW(zc - hw) }, { VW(x), VW(wy + hh), VW(zc + hw) }, { VW(x), VW(wy - hh), VW(zc + hw) } };
        float quv[4][2] = { { s > 0 ? 1.0f : 0.0f, 0 }, { s > 0 ? 1.0f : 0.0f, 1 }, { s > 0 ? 0.0f : 1.0f, 1 }, { s > 0 ? 0.0f : 1.0f, 0 } };
        gb_quad_facing(&gl, q, quv, VW(mx), VW(my), VW(mz));
        float fx = x + in * 10;
        gb_box(&fr, VW(fx), VW(wy + hh + 14), VW(zc), VW(12), VW(14), VW(hw + 28), 0);
        gb_box(&fr, VW(fx + in * 6), VW(wy - hh - 10), VW(zc), VW(18), VW(10), VW(hw + 36), 0);
        gb_box(&fr, VW(fx), VW(wy), VW(zc - hw - 14), VW(12), VW(hh), VW(14), 0);
        gb_box(&fr, VW(fx), VW(wy), VW(zc + hw + 14), VW(12), VW(hh), VW(14), 0);
        gb_dome(&sn, VW(x + in * 14), VW(wy - hh), VW(zc - 70), VW(40), 16);
        gb_dome(&sn, VW(x + in * 14), VW(wy - hh), VW(zc + 50), VW(55), 16);
        cw_node w = instance(parent, "Wreath", D.wreath, P3(x + in * 26, wy + 30, zc), s > 0 ? -1.5707963f : 1.5707963f, 1.2f);
        t3_object *wo = cw_node3d_object(w);
        t3_material *needles = t3_mesh_physical_material_new(0xffffff);
        needles->color = srgb(0x2c7a3a), needles->roughness = 0.82f, needles->vertex_colors = true;
        set_mat(named(wo, "Ring"), needles), t3_release(needles);
        t3_material *red = paper(0xd01e2a);
        set_mat(named(wo, "Bow"), red), set_mat(named(wo, "Berries"), red), t3_release(red);
      }
    /* the end wall: two tall windows beside the curtain, and the wide one over it */
    static const struct { float x0, x1, y0, y1; } EW[3] = { { 380, 780, 160, 980 }, { -780, -380, 160, 980 }, { -560, 560, 1030, 1400 } };
    for (int k = 0; k < 3; k++) {
      float z = RZ1 - 2;
      float q[4][3] = { { VW(EW[k].x0), VW(EW[k].y0), VW(z) }, { VW(EW[k].x0), VW(EW[k].y1), VW(z) }, { VW(EW[k].x1), VW(EW[k].y1), VW(z) }, { VW(EW[k].x1), VW(EW[k].y0), VW(z) } };
      /* one view across all three: seen from inside the room +x is on the left, so u runs from +x to -x */
#define VU(x) ((RX - (x)) / (2 * RX))
#define VV(y) (((y) - 160) / (1400.0f - 160))
      float quv[4][2] = { { VU(EW[k].x0), VV(EW[k].y0) }, { VU(EW[k].x0), VV(EW[k].y1) }, { VU(EW[k].x1), VV(EW[k].y1) }, { VU(EW[k].x1), VV(EW[k].y0) } };
#undef VU
#undef VV
      gb_quad_facing(&vw, q, quv, VW(mx), VW(my), VW(mz));
      float cx = (EW[k].x0 + EW[k].x1) * 0.5f, cy = (EW[k].y0 + EW[k].y1) * 0.5f, hx = (EW[k].x1 - EW[k].x0) * 0.5f, hy = (EW[k].y1 - EW[k].y0) * 0.5f;
      gb_box(&fr, VW(cx), VW(EW[k].y1 + 14), VW(z - 10), VW(hx + 28), VW(14), VW(12), 0);
      gb_box(&fr, VW(cx), VW(EW[k].y0 - 10), VW(z - 16), VW(hx + 36), VW(10), VW(18), 0);
      gb_box(&fr, VW(EW[k].x0 - 14), VW(cy), VW(z - 10), VW(14), VW(hy), VW(12), 0);
      gb_box(&fr, VW(EW[k].x1 + 14), VW(cy), VW(z - 10), VW(14), VW(hy), VW(12), 0);
      /* the glazing bars */
      int nx = k == 2 ? 3 : 1, ny = k == 2 ? 1 : 2;
      for (int i = 1; i <= nx; i++) gb_box(&fr, VW(EW[k].x0 + 2 * hx * (float)i / (float)(nx + 1)), VW(cy), VW(z - 6), VW(6), VW(hy), VW(6), 0);
      for (int i = 1; i <= ny; i++) gb_box(&fr, VW(cx), VW(EW[k].y0 + 2 * hy * (float)i / (float)(ny + 1)), VW(z - 6), VW(hx), VW(6), VW(6), 0);
      gb_dome(&sn, VW(cx - hx * 0.45f), VW(EW[k].y0), VW(z - 14), VW(46), 16);
      gb_dome(&sn, VW(cx + hx * 0.35f), VW(EW[k].y0), VW(z - 14), VW(36), 16);
    }
    piece(parent, "Windows", gb_geometry(&gl), glass, false, false);
    piece(parent, "View", gb_geometry(&vw), view, false, false);
    piece(parent, "WindowFrames", gb_geometry(&fr), frame, true, true);
    piece(parent, "Snow", gb_geometry(&sn), snow, false, true);
  }
  /* under every beam a fir garland with red bows, bulbs hanging from it; and a string of bulbs along the top of each wall */
  {
    bulb_at at[400];
    int n = 0;
    float sx = RX / 300.0f;
    for (float z = RZ0 + 400; z < RZ1 - 100; z += 700) {
      cw_node gn = instance(parent, "Garland", D.garland, P3(0, CEIL - 100, z - 40), 0, 1);
      cw_node3d_set_scale(gn, (t3_vec3){ sx, 1.6f, 1.2f });
      t3_object *o = cw_node3d_object(gn);
      t3_material *needles = t3_mesh_physical_material_new(0xffffff);
      needles->color = srgb(0x2f8a40), needles->roughness = 0.82f, needles->vertex_colors = true;
      set_mat(named(o, "Rope"), needles), t3_release(needles);
      t3_material *bow = paper(0xd01e2a);
      set_mat(named(o, "Bows"), bow), t3_release(bow);
      for (int i = 0; i < 24 && n < 400; i++) {
        float x = -300 + 600 * ((float)i + 0.5f) / 24.0f, k = fmodf((x + 300) / 200, 1);
        at[n++] = (bulb_at){ x * sx, CEIL - 100 - 1.6f * (46 * sinf(3.14159265f * k) + 12), z - 54, true };
      }
    }
    for (int s = -1; s <= 1; s += 2)
      for (float z = RZ0 + 80; z < RZ1 - 40 && n < 400; z += 130) at[n++] = (bulb_at){ (float)s * (RX - 34), CEIL - 70, z, true };
    lights(parent, at, n);
  }
  /* paper lanterns in red, gold and green between the beams, glowing */
  {
    static const uint32_t LC[3] = { 0xe8201c, 0xf59a12, 0x1fae3e };
    gb pp[3] = { { 0 } }, gilt = { 0 };
    int i = 0;
    for (float z = RZ0 + 750; z < RZ1 - 300; z += 700, i++)
      for (int s = -1; s <= 1; s += 2) {
        float x = (float)s * (560 + 60 * (float)((i + (s > 0)) % 2)), yb = 1040 + 70 * (float)((i * 2 + (s > 0)) % 3);
        lantern(&pp[(i * 2 + (s > 0 ? 1 : 0)) % 3], &gilt, x, yb, z);
      }
    /* built in px: to render units */
    for (int c = 0; c < 3; c++)
      for (int k = 0; k < pp[c].nv * 3; k++) pp[c].pos[k] = VW(pp[c].pos[k]);
    for (int k = 0; k < gilt.nv * 3; k++) gilt.pos[k] = VW(gilt.pos[k]);
    for (int c = 0; c < 3; c++) {
      t3_material *m = t3_mesh_physical_material_new(0xffffff);
      m->color = srgb(LC[c]), m->roughness = 0.9f, m->sheen = 0.6f, m->sheen_color = (t3_color){ 1, 0.9f, 0.7f };
      m->emissive = srgb(LC[c]), m->emissive_intensity = 1.3f;
      D.lantern_m[c] = m;
      t3_retain(m);
      piece(parent, "Lanterns", gb_geometry(&pp[c]), m, false, false);
    }
    piece(parent, "LanternGilt", gb_geometry(&gilt), gold(), false, false);
  }
  /* the toy shelf along the near wall by the deck: four cream shelves of toys */
  {
    const float x0 = -RX, depth = 140, za = 2900, zb = 4620;
    gb sh = { 0 };
    static const float SY[4] = { 170, 440, 710, 980 };
    for (int k = 0; k < 4; k++) gb_box(&sh, VW(x0 + depth * 0.5f), VW(SY[k] - 9), VW((za + zb) * 0.5f), VW(depth * 0.5f), VW(9), VW((zb - za) * 0.5f), 0);
    for (int k = 0; k < 3; k++) {
      float z = za + (zb - za) * (float)k / 2;
      gb_box(&sh, VW(x0 + depth * 0.5f), VW(SY[3] * 0.5f + 6), VW(z), VW(depth * 0.5f), VW(SY[3] * 0.5f + 6), VW(9), 0);
    }
    /* a gold lip along the front of every shelf */
    gb lip = { 0 };
    for (int k = 0; k < 4; k++) gb_box(&lip, VW(x0 + depth + 3), VW(SY[k] - 9), VW((za + zb) * 0.5f), VW(3), VW(10), VW((zb - za) * 0.5f), 0);
    piece(parent, "ShelfLip", gb_geometry(&lip), gold(), false, true);
    t3_material *shm = t3_mesh_physical_material_new(0xffffff);
    shm->color = srgb(0xb3242b), shm->roughness = 0.45f, shm->clearcoat = 0.3f, shm->clearcoat_roughness = 0.3f;
    piece(parent, "Shelf", gb_geometry(&sh), shm, true, true);
    /* the toys, facing the room (+x) */
    const float tx = x0 + depth * 0.5f;
    memset(TOY, 0, sizeof TOY);
    /* the bottom shelf */
    teddy(tx, SY[0], 3060, 0.2f, TOY_FUR);
    drum(tx, SY[0], 3260, TOY_RED);
    blocks(tx, SY[0], 3440);
    train(tx, SY[0], 3680);
    ball(tx, SY[0], 3900, TOY_BLUE);
    drum(tx, SY[0], 4080, TOY_BLUE);
    teddy(tx, SY[0], 4300, -0.3f, TOY_FUR);
    nutcracker(tx, SY[0], 4500);
    /* the second */
    nutcracker(tx, SY[1], 3000);
    top(tx, SY[1], 3160, TOY_PURPLE, TOY_GOLD);
    teddy(tx, SY[1], 3360, 0.1f, TOY_CREAM);
    ball(tx, SY[1], 3560, TOY_RED);
    top(tx, SY[1], 3720, TOY_GREEN, TOY_GOLD);
    blocks(tx, SY[1], 3900);
    drum(tx, SY[1], 4100, TOY_GREEN);
    nutcracker(tx, SY[1], 4280);
    top(tx, SY[1], 4460, TOY_RED, TOY_WHITE);
    /* the third */
    train(tx, SY[2], 3080);
    teddy(tx, SY[2], 3330, 0.3f, TOY_FUR);
    drum(tx, SY[2], 3530, TOY_YELLOW);
    nutcracker(tx, SY[2], 3700);
    ball(tx, SY[2], 3870, TOY_GREEN);
    top(tx, SY[2], 4040, TOY_BLUE, TOY_GOLD);
    blocks(tx, SY[2], 4230);
    teddy(tx, SY[2], 4460, -0.2f, TOY_CREAM);
    /* the top */
    top(tx, SY[3], 3020, TOY_YELLOW, TOY_RED);
    nutcracker(tx, SY[3], 3180);
    ball(tx, SY[3], 3360, TOY_PURPLE);
    teddy(tx, SY[3], 3560, 0, TOY_FUR);
    drum(tx, SY[3], 3780, TOY_RED);
    train(tx, SY[3], 4000);
    nutcracker(tx, SY[3], 4220);
    top(tx, SY[3], 4400, TOY_GREEN, TOY_WHITE);
    static const uint32_t TC[TOY_N] = { 0xd4232b, 0x2a9a45, 0x2d64d8, 0xf2c45a, 0xf6f3ec, 0xb4733c, 0x1a1418, 0xf2c6a0, 0xf5c930, 0x8a46c8, 0xefdcc0 };
    for (int c = 0; c < TOY_N; c++) {
      if (!TOY[c].nv) continue;
      /* the toys were built in px: to render units */
      for (int i = 0; i < TOY[c].nv * 3; i++) TOY[c].pos[i] = VW(TOY[c].pos[i]);
      t3_material *m = c == TOY_GOLD ? gold() : c == TOY_FUR || c == TOY_CREAM ? t3_mesh_physical_material_new(0xffffff) : paper(TC[c]);
      if (c == TOY_FUR || c == TOY_CREAM) m->color = srgb(TC[c]), m->roughness = 1, m->sheen = 1, m->sheen_color = (t3_color){ 1, 0.85f, 0.65f }, m->sheen_roughness = 0.5f;
      piece(parent, "Toys", gb_geometry(&TOY[c]), m, true, true);
    }
    /* presents on the shelves too */
    static const struct { float y, z, yaw, s; uint32_t paper, ribbon; int kind; } SP[] = {
      { SY[1], 3260, 0.4f, 0.55f, 0x2a6fd8, 0xf2c45a, 0 }, { SY[2], 3170, -0.3f, 0.5f, 0xd8262f, 0xf4f1ea, 1 }, { SY[3], 4560, 0.2f, 0.5f, 0x2fa443, 0xd8262f, 2 },
      { SY[0], 4180, 0.7f, 0.45f, 0xf2c230, 0xd8262f, 1 },
    };
    for (int i = 0; i < (int)(sizeof SP / sizeof SP[0]); i++) {
      cw_node n = instance(parent, "ShelfPresent", D.presents, P3(tx, SP[i].y, SP[i].z), SP[i].yaw, SP[i].s);
      t3_object *po = cw_node3d_object(n);
      for (int k = 0; k < 3; k++) {
        char nm[16];
        snprintf(nm, sizeof nm, "Present%d", k);
        named(po, nm)->visible = k == SP[i].kind;
      }
      char pn[16], rn[16];
      snprintf(pn, sizeof pn, "Paper%d", SP[i].kind), snprintf(rn, sizeof rn, "Ribbon%d", SP[i].kind);
      t3_material *pm = paper(SP[i].paper), *rbm = paper(SP[i].ribbon);
      set_mat(named(po, pn), pm), set_mat(named(po, rn), rbm);
      t3_release(pm), t3_release(rbm);
    }
  }
}

void dress_build(cw_node parent) {
  memset(&D, 0, sizeof D);
  D.root = parent;
  D.tree = cw_res_load("models/tree.glb", CW_RES_GLTF);
  D.presents = cw_res_load("models/presents.glb", CW_RES_GLTF);
  D.garland = cw_res_load("models/garland.glb", CW_RES_GLTF);
  D.wreath = cw_res_load("models/wreath.glb", CW_RES_GLTF);
  if (cw_res_get_state(D.tree) != CW_RES_STATE_READY || cw_res_get_state(D.presents) != CW_RES_STATE_READY || cw_res_get_state(D.garland) != CW_RES_STATE_READY ||
      cw_res_get_state(D.wreath) != CW_RES_STATE_READY)
    CW_FATAL("elfbowl: the workshop's models did not load");

  /* the workshop's floor: honey oak planks all round the lane, and the crowd's rug */
  {
    t3_texture *ft = texture(bw_tex_floor(), BW_FLOOR_TEX, BW_FLOOR_TEX, true);
    ft->repeat = (t3_vec2){ 3.6f, 13.5f };
    t3_material *fm = t3_mesh_physical_material_new(0xffffff);
    fm->roughness = 0.42f, fm->clearcoat = 0.35f, fm->clearcoat_roughness = 0.3f;
    t3_material_set_map(fm, ft), t3_release(ft);
    gb b = { 0 };
    float p[4][3] = { { VW(-RX), VW(-2), VW(RZ0) }, { VW(-RX), VW(-2), VW(RZ1) }, { VW(RX), VW(-2), VW(RZ1) }, { VW(RX), VW(-2), VW(RZ0) } };
    float uv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
    gb_quad(&b, p, uv);
    piece(parent, "Floor", gb_geometry(&b), fm, false, true);
    t3_texture *rt = texture(bw_tex_rug(), BW_RUG_TEX, BW_RUG_TEX, false);
    t3_material *rm = t3_mesh_physical_material_new(0xffffff);
    rm->roughness = 1, rm->sheen = 1, rm->sheen_color = (t3_color){ 0.5f, 0.2f, 0.2f }, rm->sheen_roughness = 0.6f;
    t3_material_set_map(rm, rt), t3_release(rt);
    gb r = { 0 };
    float q[4][3] = { { VW(320), VW(-1), VW(2300) }, { VW(320), VW(-1), VW(2900) }, { VW(720), VW(-1), VW(2900) }, { VW(720), VW(-1), VW(2300) } };
    gb_quad(&r, q, uv);
    piece(parent, "Rug", gb_geometry(&r), rm, false, true);
  }

  /* the tree beside the deck, on the far side, its presents round its foot; more presents along the far side */
  {
    cw_node tree = instance(parent, "Tree", D.tree, P3(560, 0, 3330), 0.4f, 1.15f);
    t3_object *o = cw_node3d_object(tree);
    t3_material *needles = t3_mesh_physical_material_new(0xffffff);
    needles->color = srgb(0x2c7a3a), needles->roughness = 0.82f, needles->vertex_colors = true;
    needles->sheen = 0.5f, needles->sheen_color = (t3_color){ 0.3f, 0.6f, 0.35f }, needles->sheen_roughness = 0.5f;
    set_mat(named(o, "Boughs"), needles), t3_release(needles);
    t3_material *wood = t3_mesh_standard_material_new(0xffffff);
    wood->color = srgb(0x6b4226), wood->roughness = 0.9f;
    set_mat(named(o, "Trunk"), wood), t3_release(wood);
    t3_material *pot = paper(0xc8202a);
    set_mat(named(o, "Stand"), pot), t3_release(pot);
    t3_material *g = gold();
    set_mat(named(o, "StandBand"), g);
    t3_material *orn = t3_mesh_physical_material_new(0xffffff);
    orn->color = (t3_color){ 1, 1, 1 }, orn->roughness = 0.12f, orn->clearcoat = 1, orn->clearcoat_roughness = 0.03f, orn->vertex_colors = true;
    set_mat(named(o, "Ornaments"), orn), t3_release(orn);
    static const char *const LN[BULB_COLOURS] = { "LightsRed", "LightsGold", "LightsGreen", "LightsBlue" };
    static const uint32_t LC[BULB_COLOURS] = { 0xff3a3a, 0xffc24a, 0x3aff6a, 0x4a8cff };
    for (int c = 0; c < BULB_COLOURS; c++) {
      D.tree_lights[c] = glow(LC[c], 3.5f);
      set_mat(named(o, LN[c]), D.tree_lights[c]);
      named(o, LN[c])->cast_shadow = false;
    }
    t3_material *star = glow(0xffd65a, 2.4f);
    star->metalness = 0.6f, star->roughness = 0.3f;
    set_mat(named(o, "Star"), star), t3_release(star);
    t3_release(g);
    static const struct { float x, z, yaw, s; uint32_t paper, ribbon; int kind; } PR[] = {
      { 420, 3060, 0.3f, 1.2f, 0xc8202a, 0xf2c45a, 0 }, { 470, 3620, -0.5f, 1.0f, 0x2a6fd8, 0xf4f1ea, 1 }, { 700, 3080, 0.9f, 1.3f, 0x2fa443, 0xd8262f, 2 },
      { 690, 3640, 0.1f, 0.9f, 0xf2c230, 0xd8262f, 0 }, { 380, 3380, 1.2f, 0.8f, 0x7a3cc8, 0xf2c45a, 1 }, { 700, 3000, -0.2f, 1.1f, 0xf4f1ea, 0xd8262f, 2 },
      { 690, 1900, 0.6f, 1.0f, 0xd8262f, 0x2fa443, 1 }, { 660, 1700, -0.4f, 1.3f, 0x2fa443, 0xf2c45a, 0 }, { 700, 800, 0.2f, 1.1f, 0x2a6fd8, 0xf2c45a, 2 },
      { 680, 1000, 1.0f, 0.8f, 0xd8262f, 0xf4f1ea, 1 }, { 400, 2100, 0.5f, 0.9f, 0xf2c230, 0x2fa443, 2 }, { -400, 900, 0.2f, 1.0f, 0x2fa443, 0xd8262f, 0 },
      { -420, 3000, -0.6f, 1.2f, 0x2a6fd8, 0xf2c45a, 1 }, { -560, 3150, 0.3f, 0.9f, 0xd8262f, 0xf2c45a, 2 },
    };
    for (int i = 0; i < (int)(sizeof PR / sizeof PR[0]); i++) {
      cw_node n = instance(parent, "Present", D.presents, P3(PR[i].x, 0, PR[i].z), PR[i].yaw, PR[i].s);
      t3_object *po = cw_node3d_object(n);
      for (int k = 0; k < 3; k++) {
        char nm[16];
        snprintf(nm, sizeof nm, "Present%d", k);
        named(po, nm)->visible = k == PR[i].kind;
      }
      char pn[16], rn[16];
      snprintf(pn, sizeof pn, "Paper%d", PR[i].kind), snprintf(rn, sizeof rn, "Ribbon%d", PR[i].kind);
      t3_material *pm = paper(PR[i].paper), *rbm = paper(PR[i].ribbon);
      rbm->roughness = 0.3f, rbm->sheen = 0.6f, rbm->sheen_color = (t3_color){ 1, 1, 1 };
      set_mat(named(po, pn), pm), set_mat(named(po, rn), rbm);
      t3_release(pm), t3_release(rbm);
    }
  }

  room(parent);

  /* the garland across the masking panel, and lights hanging from it; lights standing along both cappings */
  {
    cw_node gn = instance(parent, "Garland", D.garland, P3(0, MASK_Y1 - 30, MASK_Z - 16), 0, 1);
    cw_node3d_set_scale(gn, (t3_vec3){ (CAP_X + BW_CAP_W) / 300.0f, 1, 1 });
    t3_object *o = cw_node3d_object(gn);
    t3_material *needles = t3_mesh_physical_material_new(0xffffff);
    needles->color = srgb(0x2c7a3a), needles->roughness = 0.82f, needles->vertex_colors = true;
    set_mat(named(o, "Rope"), needles), t3_release(needles);
    t3_material *bow = paper(0xd01e2a);
    set_mat(named(o, "Bows"), bow), t3_release(bow);
    bulb_at at[160];
    int n = 0;
    float sx = (CAP_X + BW_CAP_W) / 300.0f;
    for (int i = 0; i < 24; i++) {
      float x = -300 + 600 * ((float)i + 0.5f) / 24.0f, k = fmodf((x + 300) / 200, 1);
      at[n++] = (bulb_at){ x * sx, MASK_Y1 - 30 - 46 * sinf(3.14159265f * k) - 12, MASK_Z - 30, true };
    }
    for (int s = -1; s <= 1; s += 2)
      for (float z = BW_FOUL_Z + 60; z < KICK_Z0 - 40 && n < 160; z += 110)
        at[n++] = (bulb_at){ (float)s * (CAP_X + BW_CAP_W * 0.5f), BW_CAP_H + 3, z, false };
    lights(parent, at, n);
  }

  /* the bumpers' candy-cane rails, down in the gutters until a bowler wants them */
  {
    t3_texture *ct = texture(bw_tex_candy(), BW_CANDY_TEX, BW_CANDY_TEX, true);
    t3_material *cm = t3_mesh_physical_material_new(0xffffff);
    cm->roughness = 0.3f, cm->clearcoat = 1, cm->clearcoat_roughness = 0.08f;
    t3_material_set_map(cm, ct), t3_release(ct);
    D.rails[0] = rail(parent, -1, cm), D.rails[1] = rail(parent, 1, cm);
    t3_release(cm);
  }
}

void dress_set_raise(float px) { D.raise_px = px; }

void dress_sync(float dt, bool bumpers_up) {
  D.t += dt;
  /* the rails rise out of the gutters in half a second, and sink back */
  D.rise += (bumpers_up ? 1 : -1) * dt / 0.5f;
  D.rise = CW_CLAMP(D.rise, 0, 1);
  float k = D.rise * D.rise * (3 - 2 * D.rise);
  for (int s = 0; s < 2; s++) {
    cw_node3d_set_position(D.rails[s], P3(0, (1 - k) * -110 + D.raise_px, 0));
    cw_node_set(D.rails[s], "visible", cw_val_bool(k > 0.001f));
  }
  /* the lights breathe: each colour swells and fades over a few seconds, out of step with the others (never a flash:
   * a slow sine within a third of the glow) */
  for (int c = 0; c < BULB_COLOURS; c++) {
    float g = 4.6f + 1.2f * sinf(D.t * (0.9f + 0.17f * (float)c) + (float)c * 1.7f);
    if (D.bulb_m[c]) D.bulb_m[c]->emissive_intensity = g;
    if (D.tree_lights[c]) D.tree_lights[c]->emissive_intensity = g * 1.1f;
  }
  /* the lanterns glow a little brighter and dimmer, slowly */
  for (int c = 0; c < 3; c++)
    if (D.lantern_m[c]) D.lantern_m[c]->emissive_intensity = 1.25f + 0.15f * sinf(D.t * 0.6f + (float)c * 2.1f);
}

float dress_bumper_rise(void) { return D.rise; }
