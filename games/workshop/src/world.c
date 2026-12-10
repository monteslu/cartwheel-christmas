/* workshop: the workshop in 3D (world.h). Built in code at start up: the room (plank floor, panelled walls with
 * windows onto the snowy night, a tree in the corner, garlands and wreaths, a big open door with the sleigh at the
 * loading dock and a reindeer waiting outside), each night's stations (all three kept, one shown), the toys and the
 * presents in the sleigh. Moved from the simulation every frame. Render only: nothing here reaches the simulation. */
#include "world.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/resource.h"
#include "geo.h"
#include "hud.h"
#include "mesh.h"
#include "models.h"
#include "tex.h"

#define PI_F 3.14159265f
#define ROOM_X0 -8.3f
#define ROOM_X1 8.9f
#define ROOM_Z0 -4.75f
#define ROOM_Z1 6.0f
#define ROOM_H 4.0f
#define DOOR_Z0 -2.6f
#define DOOR_Z1 2.6f
#define DOOR_H 3.1f
#define SLEIGH_X 8.1f
#define PILE_MAX 20
#define FLY_TIME 0.6f
#define TOY_SCALE 1.3f /* toys are drawn big: a child reads them across the room */

int32_t g_world_stats[8];

/* a toy's view: its parts (made for its kind the first time the slot holds one), its tray, its present */
typedef struct tview {
  t3_object *root, *tray;
  t3_object *kind_root[TOY_KINDS];
  t3_object *part[TOY_KINDS][TOY_PARTS]; /* a group per part: its paint and trim meshes */
  t3_object *box[TOY_KINDS], *ribbon[TOY_KINDS], *bow[TOY_KINDS];
  t3_material *wood_m, *fur_m, *paper_m;
  int kind, stage, hits, serial;
  float hop[TOY_PARTS];
  float wrap_k, pop;
  int color_shown;
  bool live;
} tview;

/* a present flying into the sleigh, then lying in its load */
typedef struct pile_item {
  t3_object *root;
  t3_object *box[TOY_KINDS];
  t3_material *paper;
  bool live;
  float t, yaw;
  t3_vec3 from, to;
} pile_item;

typedef struct night_view {
  cw_node node;
  t3_material *belt_m[MAXBELT];
  t3_object *lamp[MAXCHUTE], *flap[MAXCHUTE];
  t3_object *box[MAXCHUTE];
  cw_node booth[MAXBOOTH];
  float flap_t[MAXCHUTE], lamp_k[MAXCHUTE], kick[MAXCHUTE];
  float scroll[MAXBELT];
} night_view;

static struct {
  cw_node level, root, camera, toys_node, sleigh_node, pile_node;
  night_view nv[NIGHTS];
  sim layout[NIGHTS];          /* each night's stations as sim_init lays them out */
  int night;
  tview tv[MAXI];
  pile_item pile[PILE_MAX];
  int pile_n;
  cw_node ring[MAXP], arrow[MAXP];
  int cue[MAXP];
  bool human[MAXP];
  float t, away, lift;
  float arrow_y[MAXP];
  float booth_spin[MAXBOOTH];
  bool show_all;
  /* the grounding gate */
  int ground_n, ground_floating;
  float ground_worst;
  const char *ground_what;
} W;

cw_node world_level(void) { return W.level; }
cw_node world_camera(void) { return W.camera; }

/* ── helpers ── */
static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color srgb(uint32_t hex) { return (t3_color){ lin((float)((hex >> 16) & 255) / 255.0f), lin((float)((hex >> 8) & 255) / 255.0f), lin((float)(hex & 255) / 255.0f) }; }
static cw_node node_with(cw_node parent, const char *name, t3_object *obj, t3_vec3 at, float yaw) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  cw_node3d_set_object(n, obj);
  t3_release(obj);
  cw_node3d_set_position(n, at);
  if (yaw != 0) cw_node3d_set_quaternion(n, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, yaw));
  return n;
}
static t3_texture *texture(uint8_t *px, int w, int h, bool repeat) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  t->generate_mipmaps = true;
  if (repeat) t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}
static void piece(cw_node parent, const char *name, gb *b, t3_material *m, bool cast, bool receive) {
  t3_geometry *g = gb_geometry(b);
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = receive;
  t3_object *grp = t3_group_new();
  t3_object_add(grp, &mesh->base);
  t3_release(mesh), t3_release(g);
  node_with(parent, name, grp, (t3_vec3){ 0, 0, 0 }, 0);
}
/* the grounding gate: each placed prop, what it stands on (m), and where it was put */
#define MAXPLACED 400
static struct { cw_node n; float support, base_y; const char *what; } PL[MAXPLACED];
static int n_placed;
static cw_node placed(cw_node n, float support, const char *what) {
  if (n_placed >= MAXPLACED) CW_FATAL("workshop: more than %d props", MAXPLACED);
  PL[n_placed++] = (typeof(PL[0])){ n, support, cw_node3d_position(n).y, what };
  return n;
}
static void min_y(t3_object *o, void *u) {
  float *m = u;
  if (o->type != T3_MESH || !o->visible) return;
  for (t3_object *p = o->parent; p; p = p->parent) if (!p->visible) return;
  t3_geometry *g = ((t3_mesh *)o)->geometry;
  if (!g) return;
  if (!g->has_bounding_box) t3_geometry_compute_bounding_box(g);
  for (int k = 0; k < 8; k++) {
    t3_vec3 c = { k & 1 ? g->bounding_box.max.x : g->bounding_box.min.x, k & 2 ? g->bounding_box.max.y : g->bounding_box.min.y, k & 4 ? g->bounding_box.max.z : g->bounding_box.min.z };
    c = t3_vec3_apply_mat4(c, &o->matrix_world);
    if (c.y < *m) *m = c.y;
  }
}
static void ground_measure(t3_object *o, float support, const char *what) {
  float m = 1e9f;
  t3_object_traverse(o, min_y, &m);
  if (m > 1e8f) return;
  W.ground_n++;
  float gap = m - support;
  if (gap > 0.015f) W.ground_floating++;
  if (gap > W.ground_worst) W.ground_worst = gap, W.ground_what = what;
}
static cw_res load_gltf(const char *path) {
  cw_res r = cw_res_load(path, CW_RES_GLTF);
  if (!cw_res_is_ready(r)) CW_FATAL("workshop: %s did not load", path);
  return r;
}
static cw_node gltf(cw_node parent, const char *name, cw_res r, t3_vec3 at, float yaw, float scale) {
  t3_object *grp = t3_group_new();
  t3_object *inst = cw_gltf_instantiate(r);
  if (!inst) CW_FATAL("workshop: %s did not instantiate", name);
  t3_object_add(grp, inst);
  t3_release(inst);
  cw_node n = node_with(parent, name, grp, at, yaw);
  cw_node3d_set_scale(n, (t3_vec3){ scale, scale, scale });
  return n;
}
static void set_mat(t3_object *o, t3_material *m) {
  if (!o || o->type != T3_MESH) CW_FATAL("workshop: a prop part is not a mesh");
  t3_mesh *mesh = (t3_mesh *)o;
  for (int i = 0; i < mesh->material_count; i++) t3_retain(m), t3_release(mesh->materials[i]), mesh->materials[i] = m;
  o->cast_shadow = o->receive_shadow = true;
}
static t3_object *named(t3_object *root, const char *name) {
  t3_object *o = t3_object_get_by_name(root, name);
  if (!o) CW_FATAL("workshop: a prop has no %s", name);
  return o;
}
static void cast_all(t3_object *o, void *u) {
  (void)u;
  if (o->type == T3_MESH) o->cast_shadow = o->receive_shadow = true;
}
static t3_material *paper_m(uint32_t hex) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = 0.42f, m->clearcoat = 0.4f, m->clearcoat_roughness = 0.25f;
  return m;
}

/* ── the room ── */
static void room(cw_res wreath, cw_res garland, cw_res tree, cw_res presents) {
  cw_node r = cw_node_new("Node3D", "Room");
  cw_node_add_child(W.root, r);
  const float mx = 0, my = ROOM_H * 0.5f, mz = 0;
  /* the floor: honey oak planks, a repeat every 1.6 m */
  {
    t3_texture *ft = texture(bw_tex_floor(), BW_FLOOR_TEX, BW_FLOOR_TEX, true);
    t3_material *m = t3_mesh_physical_material_new(0xffffff);
    t3_material_set_texture(m, T3_MAP, ft), t3_release(ft);
    m->roughness = 0.5f, m->clearcoat = 0.3f, m->clearcoat_roughness = 0.3f;
    m->color = (t3_color){ 0.86f, 0.8f, 0.78f };
    gb b = { 0 };
    const float S = 1 / 1.6f;
    float p[4][3] = { { ROOM_X0, 0, ROOM_Z0 }, { ROOM_X0, 0, ROOM_Z1 }, { ROOM_X1, 0, ROOM_Z1 }, { ROOM_X1, 0, ROOM_Z0 } };
    float uv[4][2] = { { ROOM_X0 * S, ROOM_Z0 * S }, { ROOM_X0 * S, ROOM_Z1 * S }, { ROOM_X1 * S, ROOM_Z1 * S }, { ROOM_X1 * S, ROOM_Z0 * S } };
    gb_quad_facing(&b, p, uv, 0, 5, 0);
    piece(r, "Floor", &b, m, false, true);
    t3_release(m);
  }
  /* the walls: wainscot, cap rail, green striped wallpaper with gold stars (elfbowl's); the right wall has the big door */
  {
    t3_texture *wt = texture(bw_tex_wall(), BW_WALL_TEX, BW_WALL_TEX, true);
    t3_material *wm = t3_mesh_standard_material_new(0xffffff);
    wm->roughness = 0.75f;
    t3_material_set_map(wm, wt), t3_release(wt);
    gb w = { 0 };
    const float BAYW = 2.4f;
    { /* the back wall */
      float p[4][3] = { { ROOM_X0, 0, ROOM_Z0 }, { ROOM_X0, ROOM_H, ROOM_Z0 }, { ROOM_X1, ROOM_H, ROOM_Z0 }, { ROOM_X1, 0, ROOM_Z0 } };
      float uv[4][2] = { { 0, 0 }, { 0, 1 }, { (ROOM_X1 - ROOM_X0) / BAYW, 1 }, { (ROOM_X1 - ROOM_X0) / BAYW, 0 } };
      gb_quad_facing(&w, p, uv, mx, my, mz);
    }
    { /* the left wall */
      float p[4][3] = { { ROOM_X0, 0, ROOM_Z0 }, { ROOM_X0, ROOM_H, ROOM_Z0 }, { ROOM_X0, ROOM_H, ROOM_Z1 }, { ROOM_X0, 0, ROOM_Z1 } };
      float uv[4][2] = { { 0, 0 }, { 0, 1 }, { (ROOM_Z1 - ROOM_Z0) / BAYW, 1 }, { (ROOM_Z1 - ROOM_Z0) / BAYW, 0 } };
      gb_quad_facing(&w, p, uv, mx, my, mz);
    }
    /* the right wall, either side of the door and over it */
    float zs[3][2] = { { ROOM_Z0, DOOR_Z0 }, { DOOR_Z1, ROOM_Z1 }, { DOOR_Z0, DOOR_Z1 } };
    for (int k = 0; k < 3; k++) {
      float y0 = k == 2 ? DOOR_H : 0;
      float p[4][3] = { { ROOM_X1, y0, zs[k][0] }, { ROOM_X1, ROOM_H, zs[k][0] }, { ROOM_X1, ROOM_H, zs[k][1] }, { ROOM_X1, y0, zs[k][1] } };
      float u0 = (zs[k][0] - ROOM_Z0) / BAYW, u1 = (zs[k][1] - ROOM_Z0) / BAYW;
      float uv[4][2] = { { u0, y0 / ROOM_H }, { u0, 1 }, { u1, 1 }, { u1, y0 / ROOM_H } };
      gb_quad_facing(&w, p, uv, mx, my, mz);
    }
    piece(r, "Walls", &w, wm, false, true);
    t3_release(wm);
  }
  /* the door's frame: a heavy timber surround in red with gold corner pieces, a garland across the top */
  {
    t3_material *fm = t3_mesh_physical_material_new(0xffffff);
    fm->color = srgb(0x9e1c22), fm->roughness = 0.45f, fm->clearcoat = 0.4f;
    gb f = { 0 };
    gb_box(&f, ROOM_X1 - 0.08f, DOOR_H * 0.5f, DOOR_Z0 - 0.12f, 0.12f, DOOR_H * 0.5f, 0.12f, 0);
    gb_box(&f, ROOM_X1 - 0.08f, DOOR_H * 0.5f, DOOR_Z1 + 0.12f, 0.12f, DOOR_H * 0.5f, 0.12f, 0);
    gb_box(&f, ROOM_X1 - 0.08f, DOOR_H + 0.12f, 0, 0.12f, 0.12f, DOOR_Z1 + 0.24f, 0);
    piece(r, "DoorFrame", &f, fm, true, true);
    t3_release(fm);
  }
  /* outside the door: snow underfoot and the evening beyond (elfbowl's painted view of the hills and the village) */
  {
    t3_material *sn = t3_mesh_physical_material_new(0xffffff);
    sn->color = srgb(0x9fb0d8), sn->roughness = 0.85f, sn->sheen = 1, sn->sheen_color = (t3_color){ 0.5f, 0.6f, 0.9f }; /* snow at night, blue */
    gb s = { 0 };
    gb_box(&s, ROOM_X1 + 4.0f, -0.02f, 0, 4.0f, 0.02f, 6.0f, 0);
    gb_dome(&s, ROOM_X1 + 1.6f, -0.1f, -2.2f, 0.7f, 18);
    gb_dome(&s, ROOM_X1 + 2.8f, -0.15f, 2.6f, 0.9f, 18);
    piece(r, "Snow", &s, sn, false, true);
    t3_release(sn);
    t3_texture *vt = texture(bw_tex_view(), BW_VIEW_TEX_W, BW_VIEW_TEX_H, false);
    t3_material *view = t3_mesh_standard_material_new(0xffffff);
    view->color = (t3_color){ 0.02f, 0.02f, 0.03f }, view->roughness = 0.2f;
    view->emissive = (t3_color){ 1, 1, 1 }, view->emissive_intensity = 1.0f;
    t3_material_set_texture(view, T3_EMISSIVE_MAP, vt), t3_release(vt);
    gb v = { 0 };
    float X = ROOM_X1 + 7.5f;
    float p[4][3] = { { X, -0.5f, -7 }, { X, 6, -7 }, { X, 6, 7 }, { X, -0.5f, 7 } };
    float uv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
    gb_quad_facing(&v, p, uv, 0, 2, 0);
    piece(r, "View", &v, view, false, false);
    t3_release(view);
  }
  /* windows in the back wall onto the snowy night, a wreath under each top; frames and snow on the sills */
  {
    t3_texture *gt = texture(bw_tex_window(), BW_WINDOW_TEX_W, BW_WINDOW_TEX_H, false);
    t3_material *glass = t3_mesh_standard_material_new(0xffffff);
    glass->color = (t3_color){ 0.02f, 0.02f, 0.03f }, glass->roughness = 0.2f;
    glass->emissive = (t3_color){ 1, 1, 1 }, glass->emissive_intensity = 1.1f;
    t3_material_set_texture(glass, T3_EMISSIVE_MAP, gt), t3_release(gt);
    t3_material *frame = t3_mesh_physical_material_new(0xffffff);
    frame->color = srgb(0xf1ece0), frame->roughness = 0.45f, frame->clearcoat = 0.3f;
    gb gl = { 0 }, fr = { 0 };
    const float wy0 = 2.0f, wy1 = 3.4f, hw = 0.55f, z = ROOM_Z0 + 0.01f;
    static const float WX[4] = { -5.4f, -1.8f, 1.8f, 5.4f };
    for (int k = 0; k < 4; k++) {
      float x = WX[k];
      float q[4][3] = { { x - hw, wy0, z }, { x - hw, wy1, z }, { x + hw, wy1, z }, { x + hw, wy0, z } };
      float quv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
      gb_quad_facing(&gl, q, quv, mx, my, mz);
      gb_box(&fr, x, wy1 + 0.06f, z + 0.05f, hw + 0.12f, 0.06f, 0.05f, 0);
      gb_box(&fr, x, wy0 - 0.05f, z + 0.08f, hw + 0.16f, 0.05f, 0.08f, 0);
      gb_box(&fr, x - hw - 0.06f, (wy0 + wy1) * 0.5f, z + 0.05f, 0.06f, (wy1 - wy0) * 0.5f, 0.05f, 0);
      gb_box(&fr, x + hw + 0.06f, (wy0 + wy1) * 0.5f, z + 0.05f, 0.06f, (wy1 - wy0) * 0.5f, 0.05f, 0);
      gb_box(&fr, x, (wy0 + wy1) * 0.5f, z + 0.03f, 0.025f, (wy1 - wy0) * 0.5f, 0.025f, 0);
      gb_box(&fr, x, (wy0 + wy1) * 0.55f, z + 0.03f, hw, 0.025f, 0.025f, 0);
      cw_node wr = gltf(r, "Wreath", wreath, (t3_vec3){ x, wy1 - 0.05f, z + 0.14f }, 0, 0.55f);
      t3_object *wo = cw_node3d_object(wr);
      t3_material *needles = t3_mesh_physical_material_new(0xffffff);
      needles->color = srgb(0x2c7a3a), needles->roughness = 0.82f, needles->vertex_colors = true;
      set_mat(named(wo, "Ring"), needles), t3_release(needles);
      t3_material *red = paper_m(0xd01e2a);
      set_mat(named(wo, "Bow"), red), set_mat(named(wo, "Berries"), red), t3_release(red);
    }
    piece(r, "Windows", &gl, glass, false, false);
    piece(r, "WindowFrames", &fr, frame, true, true);
    t3_release(glass), t3_release(frame);
  }
  /* a garland along the back wall's top with bulbs that glow, and across the door */
  {
    for (int k = 0; k < 4; k++) {
      cw_node g = gltf(r, "Garland", garland, (t3_vec3){ -6.3f + 4.2f * (float)k, 3.75f, ROOM_Z0 + 0.15f }, 0, 1.5f);
      t3_object_traverse(cw_node3d_object(g), cast_all, NULL);
    }
    cw_node g = gltf(r, "DoorGarland", garland, (t3_vec3){ ROOM_X1 - 0.25f, DOOR_H + 0.35f, 0 }, -PI_F * 0.5f, 1.6f);
    t3_object_traverse(cw_node3d_object(g), cast_all, NULL);
  }
  /* the tree in the back left corner, presents at its foot; presents and a sack in the front corners */
  {
    cw_node t = gltf(r, "Tree", tree, (t3_vec3){ -7.95f, 0, -4.35f }, 0.3f, 0.78f); /* in the corner, clear of the floor elves work on */
    t3_object_traverse(cw_node3d_object(t), cast_all, NULL);
    placed(t, 0, "tree");
    static const struct { float x, z, yaw, s; } P[] = { { -6.9f, -3.45f, 0.4f, 0.7f }, { -7.95f, -3.1f, -0.3f, 0.6f }, { 7.7f, 4.6f, 0.8f, 0.7f }, { -7.7f, 4.7f, -0.6f, 0.7f } };
    for (int k = 0; k < 4; k++) {
      cw_node p = gltf(r, "Presents", presents, (t3_vec3){ P[k].x, 0, P[k].z }, P[k].yaw, P[k].s);
      t3_object_traverse(cw_node3d_object(p), cast_all, NULL);
      placed(p, 0, "presents");
    }
  }
}

/* ── each night's stations ── */
static void night_build(int n) {
  night_view *v = &W.nv[n];
  sim *s = &W.layout[n];
  sim_init(s, n, MAXP, 1, 60);
  char name[16];
  snprintf(name, sizeof name, "Night%d", n + 1);
  v->node = cw_node_new("Node3D", name);
  cw_node_add_child(W.root, v->node);
  /* the night's rug over the middle of the floor: red with a green border, green with red, a deep blue with gold */
  {
    static const float FIELD[NIGHTS][3] = { { 0.56f, 0.06f, 0.08f }, { 0.07f, 0.34f, 0.15f }, { 0.08f, 0.14f, 0.42f } };
    static const float BORDER[NIGHTS][3] = { { 0.06f, 0.36f, 0.14f }, { 0.6f, 0.08f, 0.09f }, { 0.75f, 0.55f, 0.15f } };
    t3_texture *rt = texture(ws_tex_rug(1024, 576, FIELD[n], BORDER[n]), 1024, 576, true);
    t3_material *m = t3_mesh_physical_material_new(0xffffff);
    t3_material_set_texture(m, T3_MAP, rt), t3_release(rt);
    m->roughness = 0.95f, m->clearcoat = 0.04f, m->clearcoat_roughness = 0.9f; /* (the floor's program: a woven rug shows no gloss) */
    gb b = { 0 };
    const float X0 = -5.9f, X1 = 5.9f, Z0 = -2.75f, Z1 = 3.85f;
    float p[4][3] = { { X0, 0.006f, Z0 }, { X0, 0.006f, Z1 }, { X1, 0.006f, Z1 }, { X1, 0.006f, Z0 } };
    float uv[4][2] = { { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 1 } };
    gb_quad_facing(&b, p, uv, 0, 5, 0);
    piece(v->node, "Rug", &b, m, false, true);
    t3_release(m);
  }
  int seed = 0;
  for (int cell = 0; cell < GW * GH; cell++) {
    float x = cell_x(cell), z = cell_z(cell);
    int k = s->cell[cell];
    t3_object *o = NULL;
    const char *what = NULL;
    float yaw = 0;
    switch (k) {
    case C_COUNTER: o = model_counter(seed++), what = "counter"; break;
    case C_BENCH: o = model_bench(seed++), what = "bench"; break;
    case C_WRAP: o = model_wrap(seed++), what = "wrap table"; break;
    case C_SHELF: o = model_shelf(seed++ + n * 5), what = "shelf"; if (cell / GW == 0) yaw = 0; else if (cell % GW == 0) yaw = PI_F * 0.5f; else if (cell % GW == GW - 1) yaw = -PI_F * 0.5f; else yaw = PI_F; break;
    default: break;
    }
    if (o) {
      /* the counters and benches along the front face the camera; the side ones turn to face the floor */
      if (k != C_SHELF && cell % GW == 0) yaw = PI_F * 0.5f;
      placed(node_with(v->node, what, o, (t3_vec3){ x, 0, z }, yaw), 0, what);
    }
  }
  /* the paint shop's rail: the run of rail cells on the back row */
  {
    int c0 = -1, c1 = -1;
    for (int c = 0; c < GW; c++)
      if (s->cell[c] == C_RAIL) { if (c0 < 0) c0 = c; c1 = c; }
    if (c0 >= 0) placed(node_with(v->node, "Rail", model_rail(c1 - c0 + 1), (t3_vec3){ cell_x(c0) - 0.5f, 0, cell_z(c0) }, 0), 0, "rail");
  }
  for (int b = 0; b < s->nbooths; b++) {
    v->booth[b] = placed(node_with(v->node, "Booth", model_booth(s->bo[b].color), (t3_vec3){ s->bo[b].x, 0, cell_z(s->bo[b].cell_a) }, 0), 0, "booth");
  }
  for (int b = 0; b < s->nbelts; b++) {
    t3_object *o = model_belt(s, b, &v->belt_m[b]);
    placed(node_with(v->node, "Belt", o, (t3_vec3){ 0, 0, 0 }, 0), 0, "belt");
  }
  for (int c = 0; c < s->nchutes; c++) {
    const chute *ch = &s->ch[c];
    const belt *bl = &s->b[ch->belt];
    int drop = -1;
    for (int q = 0; q < bl->n; q++)
      if (bl->cell[q] == ch->box + GW || bl->cell[q] == ch->box + 1) drop = bl->cell[q];
    if (drop < 0) drop = bl->cell[0];
    t3_object *o = model_chute(cell_x(drop), cell_z(drop), cell_x(ch->box), cell_z(ch->box), &v->lamp[c], &v->flap[c]);
    v->box[c] = o;
    placed(node_with(v->node, "Chute", o, (t3_vec3){ 0, 0, 0 }, 0), 0, "chute box");
  }
  /* the dock in front of the sleigh */
  if (s->nsleigh) {
    int c0 = s->sleigh[0];
    placed(node_with(v->node, "Dock", model_dock(s->nsleigh), (t3_vec3){ cell_x(c0), 0, cell_z(c0) - 0.5f }, 0), 0, "dock");
  }
  cw_node_set(v->node, "visible", cw_val_bool(false));
}

/* ── toys ── */
static void tv_make_kind(tview *v, int kind) {
  if (v->kind_root[kind]) return;
  const toy_kind *K = &TOYS[kind];
  t3_object *kr = t3_group_new();
  t3_material *pm = K->fur ? v->fur_m : v->wood_m;
  for (int p = 0; p < TOY_PARTS; p++) {
    t3_object *pg = t3_group_new();
    const toy_part *P = &K->part[p];
    if (P->paint) { t3_mesh *m = t3_mesh_new(P->paint, pm); m->base.cast_shadow = m->base.receive_shadow = true; t3_object_add(pg, &m->base); t3_release(m); }
    if (P->trim) { t3_mesh *m = t3_mesh_new(P->trim, K->fur ? MAT.fur_trim : MAT.trim); m->base.cast_shadow = m->base.receive_shadow = true; t3_object_add(pg, &m->base); t3_release(m); }
    t3_object_add(kr, pg);
    v->part[kind][p] = pg;
    t3_release(pg);
  }
  t3_mesh *b = t3_mesh_new(K->box, v->paper_m);
  b->base.cast_shadow = b->base.receive_shadow = true;
  t3_object_add(kr, &b->base);
  v->box[kind] = &b->base;
  t3_release(b);
  t3_mesh *rb = t3_mesh_new(K->ribbon, MAT.ribbon);
  rb->base.cast_shadow = false;
  t3_object_add(kr, &rb->base);
  v->ribbon[kind] = &rb->base;
  t3_release(rb);
  t3_mesh *bw = t3_mesh_new(K->bow, MAT.ribbon);
  bw->base.cast_shadow = true;
  t3_object_add(kr, &bw->base);
  v->bow[kind] = &bw->base;
  t3_release(bw);
  t3_object_add(v->root, kr);
  v->kind_root[kind] = kr;
  t3_release(kr);
}
static void toys_init(void) {
  W.toys_node = cw_node_new("Node3D", "Toys");
  cw_node_add_child(W.root, W.toys_node);
  for (int i = 0; i < MAXI; i++) {
    tview *v = &W.tv[i];
    v->root = t3_group_new();
    v->wood_m = mat_toy_paint(false), v->fur_m = mat_toy_paint(true), v->paper_m = mat_paper();
    t3_mesh *tr = t3_mesh_new(TRAY_GEO, MAT.wood);
    tr->base.cast_shadow = tr->base.receive_shadow = true;
    t3_object_add(v->root, &tr->base);
    v->tray = &tr->base;
    t3_release(tr);
    v->kind = -1, v->serial = -1;
    char name[16];
    snprintf(name, sizeof name, "Toy%d", i);
    cw_node n = cw_node_new("Node3D", name);
    cw_node_add_child(W.toys_node, n);
    { t3_object *g = t3_group_new(); t3_object_add(g, v->root); cw_node3d_set_object(n, g); t3_release(g); } /* the node moves its group; the toy moves inside it */
    t3_release(v->root);
    v->root->visible = false;
  }
}
/* where a toy sits (its base), from the simulation, interpolated */
static t3_vec3 toy_base(const sim *s, const sim *prev, int i, float alpha, float *yaw) {
  const toy *t = &s->t[i];
  float x, y, z;
  *yaw = 0;
  switch (t->at) {
  case AT_HAND: {
    const elf *a = &prev->e[(int)t->who], *b = &s->e[(int)t->who];
    float ex = a->x + (b->x - a->x) * alpha, ez = a->z + (b->z - a->z) * alpha;
    x = ex + b->fx * 0.5f, z = ez + b->fz * 0.5f, y = 0.36f;
    *yaw = atan2f(b->fx, b->fz) - PI_F * 0.5f;
    break;
  }
  case AT_CELL: {
    int k = s->cell[t->cell];
    x = cell_x(t->cell), z = cell_z(t->cell), y = k == C_BENCH ? TOP_BENCH : k == C_WRAP ? TOP_WRAP : TOP_COUNTER;
    break;
  }
  case AT_BELT: {
    float sv = t->s;
    const toy *pt = &prev->t[i];
    if (pt->live && pt->at == AT_BELT && pt->who == t->who) sv = pt->s + (t->s - pt->s) * alpha;
    sim_belt_pos(s, t->who, sv, &x, &z);
    y = TOP_BELT;
    break;
  }
  case AT_BOOTH: x = s->bo[(int)t->who].x, z = sim_booth_z(s, t->who), y = BOOTH_TURN; *yaw = W.booth_spin[(int)t->who]; break;
  default: x = z = 0, y = -5;
  }
  return (t3_vec3){ x, y, z };
}
static float ease_out_back(float u) { float c = 1.7f; u -= 1; return 1 + (c + 1) * u * u * u + c * u * u; }

/* art and the contact sheet (WS_SHOWCASE=1): every kind of toy in each look, in rows on the floor at the front: parts in
 * the tray, built, painted (red, blue, yellow), wrapped */
static void showcase(void) {
  static const int STAGE[6] = { STG_PARTS, STG_BUILT, STG_PAINTED, STG_PAINTED, STG_PAINTED, STG_WRAPPED };
  static const int COLOR[6] = { -1, -1, COL_RED, COL_BLUE, COL_YELLOW, COL_RED };
  for (int k = 0; k < TOY_KINDS; k++)
    for (int st = 0; st < 6; st++) {
      tview *v = &W.tv[k * 6 + st];
      tv_make_kind(v, k);
      for (int q = 0; q < TOY_KINDS; q++) if (v->kind_root[q]) v->kind_root[q]->visible = q == k;
      v->root->visible = true;
      const toy_kind *K = &TOYS[k];
      int placed = STAGE[st] == STG_PARTS ? 2 : HAMMER_HITS;
      for (int p = 1; p < TOY_PARTS; p++) {
        const toy_part *P = &K->part[p];
        t3_object *o = v->part[k][p];
        bool on = p <= placed;
        o->position = on ? (t3_vec3){ P->at[0], P->at[1], P->at[2] } : (t3_vec3){ P->tray[0], P->tray[1], P->tray[2] };
        o->rotation = on ? (t3_euler){ 0, P->yaw, 0, T3_YXZ } : (t3_euler){ 0, P->tray_yaw, P->tray_roll, T3_YXZ };
        t3_object_rotation_changed(o);
        o->visible = STAGE[st] != STG_WRAPPED;
      }
      v->part[k][0]->visible = STAGE[st] != STG_WRAPPED;
      v->part[k][0]->position = (t3_vec3){ 0, STAGE[st] == STG_PARTS ? 0.03f : 0, 0 };
      v->tray->visible = STAGE[st] == STG_PARTS;
      mat_toy_set(K->fur ? v->fur_m : v->wood_m, K->fur, COLOR[st] < 0 || STAGE[st] == STG_WRAPPED ? -1 : COLOR[st], COLOR[st] < 0 || STAGE[st] == STG_WRAPPED ? -1 : COLOR[st], 0);
      mat_paper_set(v->paper_m, COLOR[st] < 0 ? 0 : COLOR[st]);
      bool wr = STAGE[st] == STG_WRAPPED;
      v->box[k]->visible = v->ribbon[k]->visible = v->bow[k]->visible = wr;
      v->box[k]->scale = v->ribbon[k]->scale = (t3_vec3){ 1, 1, 1 };
      v->bow[k]->position = (t3_vec3){ 0, K->box_h + 0.005f, 0 };
      v->bow[k]->scale = (t3_vec3){ 1, 1, 1 };
      v->root->position = (t3_vec3){ -4.5f + 1.8f * (float)st, 0.006f, 1.45f + 0.95f * (float)k };
      v->root->rotation = (t3_euler){ 0, k == TOY_TEDDY ? -1.57f : 0.45f, 0, T3_YXZ }; /* the teddies look at the camera */
      t3_object_rotation_changed(v->root);
      v->root->scale = (t3_vec3){ TOY_SCALE, TOY_SCALE, TOY_SCALE };
    }
}

static void toys_sync(const sim *s, const sim *prev, float alpha, float dt) {
  int drawn = 0;
  for (int i = 0; i < MAXI; i++) {
    tview *v = &W.tv[i];
    const toy *t = &s->t[i];
    if (!t->live) { v->root->visible = false, v->live = false; continue; }
    if (t->at == AT_HAND && s->state == ST_END && s->state_ticks > 30) { v->root->visible = false; continue; } /* (the elves line up to wave) */
    drawn++;
    if (!v->live || v->serial != t->serial) {
      v->live = true, v->serial = t->serial, v->stage = -1, v->hits = 0, v->wrap_k = 0, v->pop = 1;
      for (int p = 0; p < TOY_PARTS; p++) v->hop[p] = 0;
    }
    if (v->kind != t->kind) {
      tv_make_kind(v, t->kind);
      for (int k = 0; k < TOY_KINDS; k++) if (v->kind_root[k]) v->kind_root[k]->visible = k == t->kind;
      v->kind = t->kind;
    }
    v->root->visible = true;
    const toy_kind *K = &TOYS[t->kind];
    /* the paint: raw until a booth paints it, blending over the booth's time */
    t3_material *pm = K->fur ? v->fur_m : v->wood_m;
    if (t->at == AT_BOOTH && !(t->stage == STG_PAINTED && t->color == s->bo[(int)t->who].color)) {
      float k = (float)t->paint / PAINT_TICKS;
      mat_toy_set(pm, K->fur, t->paint_from, s->bo[(int)t->who].color, k * k * (3 - 2 * k));
    } else mat_toy_set(pm, K->fur, t->color, t->color, 0);
    mat_paper_set(v->paper_m, t->color);
    /* parts: in the tray until hammered on; a part hops into place when its hit lands */
    int placed = t->stage == STG_PARTS ? t->hits : HAMMER_HITS;
    if (placed > v->hits) for (int p = v->hits + 1; p <= placed && p < TOY_PARTS; p++) v->hop[p] = 1;
    v->hits = placed;
    if (t->stage != v->stage) {
      if (v->stage >= 0 && t->stage > v->stage) v->pop = 1;
      v->stage = t->stage;
    }
    v->pop = fmaxf(0, v->pop - dt * 3.5f);
    for (int p = 1; p < TOY_PARTS; p++) {
      const toy_part *P = &K->part[p];
      t3_object *o = v->part[t->kind][p];
      if (p <= placed) {
        v->hop[p] = fmaxf(0, v->hop[p] - dt * 3.2f);
        float u = 1 - v->hop[p];
        float h = sinf(u * PI_F) * 0.22f * (v->hop[p] > 0 ? 1 : 0);
        /* from the tray spot up and over into place */
        float k = ease_out_back(fminf(1, u * 1.15f));
        o->position = (t3_vec3){ P->tray[0] + (P->at[0] - P->tray[0]) * k, P->tray[1] + (P->at[1] - P->tray[1]) * k + h, P->tray[2] + (P->at[2] - P->tray[2]) * k };
        o->rotation = (t3_euler){ 0, P->tray_yaw * (1 - k) + P->yaw * k, P->tray_roll * (1 - k), T3_YXZ };
        t3_object_rotation_changed(o);
      } else {
        o->position = (t3_vec3){ P->tray[0], P->tray[1], P->tray[2] };
        o->rotation = (t3_euler){ 0, P->tray_yaw, P->tray_roll, T3_YXZ };
        t3_object_rotation_changed(o);
      }
    }
    v->part[t->kind][0]->position = (t3_vec3){ 0, t->stage == STG_PARTS ? 0.03f : 0, 0 };
    v->tray->visible = t->stage == STG_PARTS;
    /* the present: the box rises round the toy fold by fold, then the bow pops on */
    float want = t->stage == STG_WRAPPED ? 1.0f : t->stage == STG_PAINTED && t->at == AT_CELL && s->cell[t->cell] == C_WRAP ? (float)t->hits / WRAP_FOLDS : 0;
    v->wrap_k += (want - v->wrap_k) * (1 - expf(-dt * 14));
    if (want == 0 && v->wrap_k < 0.02f) v->wrap_k = 0;
    bool boxed = v->wrap_k > 0.01f;
    v->box[t->kind]->visible = boxed, v->ribbon[t->kind]->visible = boxed && v->wrap_k > 0.6f, v->bow[t->kind]->visible = t->stage == STG_WRAPPED;
    float bk = fmaxf(0.02f, v->wrap_k);
    v->box[t->kind]->scale = (t3_vec3){ 1, bk, 1 };
    v->ribbon[t->kind]->scale = (t3_vec3){ 1, bk, 1 };
    v->bow[t->kind]->position = (t3_vec3){ 0, K->box_h * bk + 0.005f, 0 };
    float bp = t->stage == STG_WRAPPED ? 1 + 0.35f * v->pop : 1;
    v->bow[t->kind]->scale = (t3_vec3){ bp, bp, bp };
    for (int p = 0; p < TOY_PARTS; p++) v->part[t->kind][p]->visible = !(t->stage == STG_WRAPPED && v->wrap_k > 0.97f);
    float yaw;
    t3_vec3 at = toy_base(s, prev, i, alpha, &yaw);
    float sq = 1 + 0.25f * v->pop * sinf(v->pop * PI_F * 2);
    v->root->position = (t3_vec3){ at.x, at.y + W.lift, at.z };
    v->root->rotation = (t3_euler){ 0, yaw, 0, T3_YXZ };
    t3_object_rotation_changed(v->root);
    v->root->scale = (t3_vec3){ TOY_SCALE / sqrtf(sq), TOY_SCALE * sq, TOY_SCALE / sqrtf(sq) };
  }
  g_world_stats[0] = drawn;
}

/* ── the sleigh and its load ── */
static void sleigh_init(cw_res presents) {
  (void)presents;
  W.sleigh_node = node_with(W.root, "Sleigh", model_sleigh(), (t3_vec3){ SLEIGH_X, 0, 0.1f }, 0);
  W.pile_node = cw_node_new("Node3D", "Load");
  cw_node_add_child(W.sleigh_node, W.pile_node);
  for (int k = 0; k < PILE_MAX; k++) {
    pile_item *p = &W.pile[k];
    p->root = t3_group_new();
    p->paper = mat_paper();
    for (int kind = 0; kind < TOY_KINDS; kind++) {
      t3_object *g = t3_group_new();
      t3_mesh *b = t3_mesh_new(TOYS[kind].box, p->paper);
      b->base.cast_shadow = b->base.receive_shadow = true;
      t3_object_add(g, &b->base);
      t3_release(b);
      t3_mesh *r = t3_mesh_new(TOYS[kind].ribbon, MAT.ribbon);
      t3_object_add(g, &r->base);
      t3_release(r);
      t3_mesh *bw = t3_mesh_new(TOYS[kind].bow, MAT.ribbon);
      bw->base.position.y = TOYS[kind].box_h;
      t3_object_add(g, &bw->base);
      t3_release(bw);
      t3_object_add(p->root, g);
      p->box[kind] = g;
      t3_release(g);
    }
    p->root->visible = false;
    cw_node n = cw_node_new("Node3D", "Present");
    cw_node_add_child(W.pile_node, n);
    { t3_object *g = t3_group_new(); t3_object_add(g, p->root); cw_node3d_set_object(n, g); t3_release(g); }
    t3_release(p->root);
  }
  /* a reindeer outside, hitched and waiting, and a second behind */
  placed(node_with(W.root, "Reindeer", model_reindeer(), (t3_vec3){ ROOM_X1 + 1.1f, 0, -3.9f }, PI_F * 0.12f), 0, "reindeer");
  placed(node_with(W.root, "Reindeer", model_reindeer(), (t3_vec3){ ROOM_X1 + 2.2f, 0, -4.4f }, PI_F * 0.2f), 0, "reindeer");
  placed(W.sleigh_node, 0, "sleigh");
}
/* a slot in the sleigh's load (sleigh-local): rows across its bed, stacking up */
static t3_vec3 pile_spot(int k) {
  int layer = k / 8, j = k % 8;
  float x = -0.3f + 0.6f * (float)(j % 2), z = -1.0f + 0.55f * (float)(j / 2);
  return (t3_vec3){ x + 0.05f * (float)layer, 0.47f + 0.42f * (float)layer, z + 0.12f * (float)layer };
}
static void pile_add(const sim *s, int kind, int color, float fx, float fz) {
  (void)s;
  pile_item *p = &W.pile[W.pile_n % PILE_MAX];
  W.pile_n++;
  p->live = true, p->t = 0;
  for (int k = 0; k < TOY_KINDS; k++) p->box[k]->visible = k == kind;
  mat_paper_set(p->paper, color);
  p->from = (t3_vec3){ fx - SLEIGH_X, 0.6f, fz - 0.1f };
  p->to = pile_spot((W.pile_n - 1) % PILE_MAX);
  p->yaw = 0.7f * (float)((W.pile_n * 7) % 5 - 2);
  p->root->visible = true;
}
static void pile_sync(float dt) {
  int n = 0;
  for (int k = 0; k < PILE_MAX; k++) {
    pile_item *p = &W.pile[k];
    if (!p->live) continue;
    n++;
    p->t += dt;
    float u = fminf(1, p->t / FLY_TIME), e = u * (2 - u);
    t3_vec3 a = p->from, b = p->to;
    p->root->position = (t3_vec3){ a.x + (b.x - a.x) * e, a.y + (b.y - a.y) * e + sinf(u * PI_F) * 1.1f, a.z + (b.z - a.z) * e };
    p->root->rotation = (t3_euler){ (1 - u) * 2.5f, p->yaw * u, 0, T3_YXZ };
    t3_object_rotation_changed(p->root);
    float sq = u >= 1 ? 1 + 0.2f * expf(-(p->t - FLY_TIME) * 8) * sinf((p->t - FLY_TIME) * 30) : 1;
    p->root->scale = (t3_vec3){ 0.85f, 0.85f * sq, 0.85f };
  }
  g_world_stats[1] = n;
}

void world_sleigh_away(float k) {
  W.away = k;
  /* off into the night: forward along -z out of the door, then up */
  /* it lifts off the dock first (toward the camera, up over the room), then away out of the door into the night */
  float up = k < 0.5f ? k / 0.5f : 1, out = k < 0.35f ? 0 : (k - 0.35f) / 0.65f;
  up = up * up * (3 - 2 * up), out = out * out;
  cw_node3d_set_position(W.sleigh_node, (t3_vec3){ SLEIGH_X + out * 9, up * 2.6f + out * 3, 0.1f - out * 3 });
  cw_node3d_set_quaternion(W.sleigh_node, t3_quat_multiply(t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, -out * 1.2f), t3_quat_from_axis_angle((t3_vec3){ 0, 0, 1 }, up * 0.12f)));
}

/* ── cues ── */
void world_set_cue(int seat, int cell, bool human) {
  if (seat < 0 || seat >= MAXP) return;
  W.cue[seat] = cell, W.human[seat] = human;
}
static float cue_height(const sim *s, int cell) {
  switch (s->cell[cell]) {
  case C_RAIL: return 2.25f;
  case C_CHUTE_BOX: return 1.55f;
  case C_SLEIGH: return 1.6f;
  case C_BELT: return 1.35f;
  default: return 1.5f;
  }
}
static void cues_sync(const sim *s, float dt) {
  for (int i = 0; i < MAXP; i++) {
    bool on = i < s->players && W.human[i];
    cw_node_set(W.ring[i], "visible", cw_val_bool(i < s->players && W.human[i]));
    cw_node_set(W.arrow[i], "visible", cw_val_bool(on && W.cue[i] >= 0 && s->state != ST_END));
    if (i < s->players) cw_node3d_set_position(W.ring[i], (t3_vec3){ s->e[i].x, 0, s->e[i].z });
    if (!on || W.cue[i] < 0) continue;
    int c = W.cue[i];
    float x = cell_x(c), z = cell_z(c);
    int bo = sim_booth_at(s, c);
    if (bo >= 0) x = s->bo[bo].x;
    if (s->cell[c] == C_SLEIGH) x += 0.3f;
    float bob = 0.12f * sinf(W.t * 5 + (float)i);
    /* two people's arrows at one place stand side by side */
    float off = 0;
    for (int j = 0; j < i; j++) if (j < s->players && W.human[j] && W.cue[j] == c) off += 0.32f;
    /* over the back row it stands a little in front, low, so the order board never hides it */
    float h = cue_height(s, c);
    if (c / GW == 0) z += 0.55f, h = s->cell[c] == C_RAIL ? 1.0f : 1.05f;
    cw_node3d_set_position(W.arrow[i], (t3_vec3){ x + off, h + bob, z });
    cw_node3d_set_quaternion(W.arrow[i], t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, W.t * 2.2f));
  }
  (void)dt;
}

/* ── the camera ── */
bool world_point_on_screen(t3_vec3 p, cw_vec2 canvas, cw_vec2 *out) {
  float depth;
  *out = cw_camera3d_world_to_screen(W.camera, (cw_rect){ 0, 0, canvas.x, canvas.y }, p, &depth);
  return depth > 0;
}
bool world_elf_head(int i, cw_vec2 canvas, cw_vec2 *out) {
  t3_vec3 p = cw_node3d_global_position(elves_node(i));
  p.y += 0.75f;
  return world_point_on_screen(p, canvas, out);
}

/* ── the frame ── */
void world_update(const sim *s, const sim *prev, float alpha, float dt) {
  W.t += dt;
  if (W.lift != 0)
    for (int k = 0; k < n_placed; k++) { t3_vec3 p = cw_node3d_position(PL[k].n); p.y = PL[k].base_y + W.lift; cw_node3d_set_position(PL[k].n, p); }
  if (s->night != W.night) world_reset(s);
  night_view *v = &W.nv[W.night];
  float belt_warn = 0;
  /* belts: the rubber scrolls with the toys (its chevrons point the way it runs) */
  for (int b = 0; b < s->nbelts; b++) {
    t3_material *m = v->belt_m[b];
    if (!m || !m->map) continue;
    float dir = s->b[b].flipped ? -1.0f : 1.0f;
    v->scroll[b] += dir * BELT_SPEED * dt * (s->state == ST_PLAY || s->state == ST_COUNT ? 1 : 0);
    m->map->offset.y = -v->scroll[b];
    m->map->rotation = s->b[b].flipped ? PI_F : 0;
    m->map->center = (t3_vec2){ 0.5f, 0.5f };
    /* the warning before a flip: the frame's tint swells gold and fades (no flash) */
    float warn = 0;
    if (s->b[b].flips && s->state == ST_PLAY && s->b[b].flip_t < 150) warn = 0.5f + 0.5f * sinf((float)s->b[b].flip_t / 150.0f * PI_F * 4 - PI_F * 0.5f);
    m->emissive = (t3_color){ 0.9f, 0.6f, 0.05f };
    m->emissive_intensity = 0.02f + 0.5f * warn;
    belt_warn = fmaxf(belt_warn, warn);
  }
  hud_flash(FL_BELT, belt_warn);
  /* booths ride the rail; a toy inside turns on the turntable while it paints */
  for (int b = 0; b < s->nbooths; b++) {
    cw_node3d_set_position(v->booth[b], (t3_vec3){ s->bo[b].x, W.lift, sim_booth_z(s, b) });
    bool painting = s->bo[b].toy >= 0 && !(s->t[s->bo[b].toy].stage == STG_PAINTED && s->t[s->bo[b].toy].color == s->bo[b].color);
    W.booth_spin[b] += dt * (painting ? 3.5f : 0.4f);
  }
  /* chutes: the flap swings open on a drop; the lamp swells red while jammed; the box jolts when banged */
  for (int c = 0; c < s->nchutes; c++) {
    v->flap_t[c] = fmaxf(0, v->flap_t[c] - dt * 2.5f);
    if (v->flap[c]) v->flap[c]->rotation.x = -1.3f * sinf(fminf(1, v->flap_t[c]) * PI_F), t3_object_rotation_changed(v->flap[c]);
    float want = s->ch[c].jammed ? 0.6f + 0.4f * sinf(W.t * 4) : 0;
    v->lamp_k[c] += (want - v->lamp_k[c]) * (1 - expf(-dt * 5));
    if (v->lamp[c] && v->lamp[c]->child_count > 0) {
      t3_mesh *lm = (t3_mesh *)v->lamp[c]->children[0];
      if (lm->material_count > 0) lm->materials[0]->emissive_intensity = 0.05f + 3.0f * v->lamp_k[c];
    }
    v->kick[c] = fmaxf(0, v->kick[c] - dt * 6);
  }
  { const char *sc = cw_test_env("WS_SHOWCASE"); if (sc && *sc && strcmp(sc, "0") != 0) showcase(); else toys_sync(s, prev, alpha, dt); }
  pile_sync(dt);
  elves_sync(s, prev, alpha, dt);
  cues_sync(s, dt);
  g_world_stats[2] = s->nbelts, g_world_stats[3] = s->nbooths;
  /* the grounding gate, twice a second: every prop of the night shown, every toy on a counter, bench or wrap table */
  if (((int)(W.t * 60)) % 30 == 0) {
    W.ground_n = W.ground_floating = 0, W.ground_worst = 0, W.ground_what = "";
    for (int k = 0; k < n_placed; k++) {
      bool shown = cw_node_visible_in_tree(PL[k].n);
      if (shown && !(PL[k].n.id == W.sleigh_node.id && W.away > 0)) ground_measure(cw_node3d_object(PL[k].n), PL[k].support, PL[k].what);
    }
    for (int i = 0; i < MAXI; i++)
      if (s->t[i].live && s->t[i].at == AT_CELL && W.tv[i].root->visible) {
        int k = s->cell[s->t[i].cell];
        ground_measure(W.tv[i].root, k == C_BENCH ? TOP_BENCH : k == C_WRAP ? TOP_WRAP : TOP_COUNTER, "toy");
      }
    g_world_stats[4] = W.ground_n, g_world_stats[5] = W.ground_floating, g_world_stats[6] = (int32_t)(W.ground_worst * 1000);
  }
}

void world_events(const sim *s) {
  night_view *v = &W.nv[W.night];
  for (int e = 0; e < s->ev_n; e++) {
    const ws_event *q = &s->ev[e];
    switch (q->kind) {
    case EV_DROP: if (q->a < MAXCHUTE) v->flap_t[q->a] = 1; break;
    case EV_BANG: if (q->b < MAXCHUTE) v->kick[q->b] = 1; break;
    case EV_DELIVER: {
      const toy *t = &s->t[q->b];
      pile_add(s, t->kind, t->color, cell_x(s->sleigh[0]), q->z * 0 + s->e[q->a].z);
      elves_cheer(q->a);
      break;
    }
    }
  }
}

void world_reset(const sim *s) {
  W.night = s->night;
  for (int n = 0; n < NIGHTS; n++) cw_node_set(W.nv[n].node, "visible", cw_val_bool(W.show_all || n == W.night));
  for (int k = 0; k < PILE_MAX; k++) W.pile[k].live = false, W.pile[k].root->visible = false;
  W.pile_n = 0;
  for (int i = 0; i < MAXI; i++) W.tv[i].live = false;
  world_sleigh_away(0);
}

void world_show_all_nights(bool on) {
  W.show_all = on;
  for (int n = 0; n < NIGHTS; n++) cw_node_set(W.nv[n].node, "visible", cw_val_bool(on || n == W.night));
}

float world_ground_worst(int *n, const char **what) {
  *n = W.ground_n, *what = W.ground_what;
  return W.ground_worst;
}
void world_set_lift(float m) { W.lift = m; }

/* The workshop, in WORLD_INIT_PARTS parts, one a frame under the loading screen (main.c's init_step): the models, a
 * glTF file a part, the room, a night's stations a part, the toys, the sleigh, the elves; in the order one call made
 * them, which held the window still for over a second. */
static cw_res init_res[4]; /* the wreath, the garland, the tree, the presents */
void world_init_part(cw_node level, int part) {
  static const char *const FILES[4] = { "models/wreath.glb", "models/garland.glb", "models/tree.glb", "models/presents.glb" };
  if (part == 0) {
    W.level = level;
    W.camera = cw_node_get(level, "Camera");
    if (!cw_node_valid(W.camera)) CW_FATAL("workshop: main.cwscene has no Camera");
    W.root = cw_node_new("Node3D", "Workshop");
    cw_node_add_child(level, W.root);
    models_init();
    return;
  }
  if (part <= 4) { init_res[part - 1] = load_gltf(FILES[part - 1]); return; }
  if (part == 5) { room(init_res[0], init_res[1], init_res[2], init_res[3]); return; }
  if (part < 6 + NIGHTS) { night_build(part - 6); return; }
  if (part == 6 + NIGHTS) { toys_init(); return; }
  if (part == 7 + NIGHTS) { sleigh_init(init_res[3]); return; }
  cw_node en = cw_node_new("Node3D", "Elves");
  cw_node_add_child(W.root, en);
  elves_init(en);
  for (int i = 0; i < MAXP; i++) {
    W.ring[i] = node_with(W.root, "Ring", model_seat_ring(i), (t3_vec3){ 0, 0, 0 }, 0);
    W.arrow[i] = node_with(W.root, "Arrow", model_arrow(i), (t3_vec3){ 0, 2, 0 }, 0);
    cw_node_set(W.ring[i], "visible", cw_val_bool(false));
    cw_node_set(W.arrow[i], "visible", cw_val_bool(false));
    W.cue[i] = -1;
  }
  W.night = 0;
  cw_node_set(W.nv[0].node, "visible", cw_val_bool(true));
  cw_debug_field("world.stats", g_world_stats, CW_DBG_I32, 8);
}
void world_init(cw_node level) {
  for (int p = 0; p < WORLD_INIT_PARTS; p++) world_init_part(level, p);
}

/* the warm-up (warm.c): everything the game can draw shown at once under the loading screen, so each program and
 * pipeline is made there: every night's stations, every kind of toy in the tray, built, painted (clearcoat and sheen
 * up) and wrapped, the presents in the sleigh, the elves with their hammers, the rings and the arrows. on = false puts
 * it all back as it was. */
void world_warm(bool on) {
  world_show_all_nights(on);
  for (int k = 0; k < TOY_KINDS * 2 && k < MAXI; k++) {
    tview *v = &W.tv[k];
    int kind = k % TOY_KINDS;
    tv_make_kind(v, kind);
    v->root->visible = on;
    if (!on) { v->live = false; continue; }
    for (int q = 0; q < TOY_KINDS; q++) if (v->kind_root[q]) v->kind_root[q]->visible = q == kind;
    v->kind = kind, v->serial = -1;
    v->tray->visible = true;
    v->box[kind]->visible = v->ribbon[kind]->visible = v->bow[kind]->visible = true;
    v->box[kind]->scale = (t3_vec3){ 1, 0.5f, 1 };
    mat_toy_set(TOYS[kind].fur ? v->fur_m : v->wood_m, TOYS[kind].fur, k < TOY_KINDS ? -1 : COL_RED, k < TOY_KINDS ? -1 : COL_BLUE, 0.5f);
    v->root->position = (t3_vec3){ -3.0f + 0.8f * (float)k, TOP_COUNTER, 1.5f };
  }
  for (int k = 0; k < PILE_MAX; k++) {
    W.pile[k].root->visible = on && k < TOY_KINDS;
    if (on && k < TOY_KINDS) {
      for (int q = 0; q < TOY_KINDS; q++) W.pile[k].box[q]->visible = q == k;
      W.pile[k].root->position = pile_spot(k), W.pile[k].root->scale = (t3_vec3){ 0.85f, 0.85f, 0.85f };
    }
  }
  for (int i = 0; i < MAXP; i++) {
    cw_node_set(W.ring[i], "visible", cw_val_bool(on));
    cw_node_set(W.arrow[i], "visible", cw_val_bool(on));
    cw_node_set(elves_node(i), "visible", cw_val_bool(on));
    if (on) cw_node3d_set_position(elves_node(i), (t3_vec3){ -1.5f + (float)i, 0.47f, 2.0f }), cw_node3d_set_position(W.arrow[i], (t3_vec3){ -1.5f + (float)i, 2, 1 });
  }
  elves_warm(on);
}
