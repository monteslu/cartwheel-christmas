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
    ft->repeat = (t3_vec2){ 11, 18 };
    t3_material *fm = t3_mesh_physical_material_new(0xffffff);
    fm->roughness = 0.42f, fm->clearcoat = 0.35f, fm->clearcoat_roughness = 0.3f;
    t3_material_set_map(fm, ft), t3_release(ft);
    gb b = { 0 };
    float p[4][3] = { { VW(-2600), VW(-2), VW(-2600) }, { VW(-2600), VW(-2), VW(6200) }, { VW(2600), VW(-2), VW(6200) }, { VW(2600), VW(-2), VW(-2600) } };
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

  /* the workshop's wall on the far side: wainscot and wallpaper, windows onto a snowy night with a wreath in each, a string
   * of lights along the rail */
  {
    const float WX = 800, Z0 = -1800, Z1 = 5600, H = 1100, BAY = 900;
    t3_texture *wt = texture(bw_tex_wall(), BW_WALL_TEX, BW_WALL_TEX, true);
    wt->repeat = (t3_vec2){ (Z1 - Z0) / BAY, 1 };
    t3_material *wm = t3_mesh_standard_material_new(0xffffff);
    wm->roughness = 0.75f;
    t3_material_set_map(wm, wt), t3_release(wt);
    gb b = { 0 };
    float p[4][3] = { { VW(WX), 0, VW(Z0) }, { VW(WX), VW(H), VW(Z0) }, { VW(WX), VW(H), VW(Z1) }, { VW(WX), 0, VW(Z1) } };
    float uv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
    gb_quad(&b, p, uv);
    piece(parent, "Wall", gb_geometry(&b), wm, false, true);
    /* above the moulding, dark timber boards up to the rafters */
    {
      gb u = { 0 };
      float pu[4][3] = { { VW(WX), VW(H), VW(Z0) }, { VW(WX), VW(2000), VW(Z0) }, { VW(WX), VW(2000), VW(Z1) }, { VW(WX), VW(H), VW(Z1) } };
      float uvu[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
      gb_quad(&u, pu, uvu);
      t3_material *tm = t3_mesh_standard_material_new(0xffffff);
      tm->color = srgb(0x4a2c1a), tm->roughness = 0.8f;
      piece(parent, "WallTop", gb_geometry(&u), tm, false, true);
    }
    t3_texture *gt = texture(bw_tex_window(), BW_WINDOW_TEX_W, BW_WINDOW_TEX_H, false);
    t3_material *glass = t3_mesh_standard_material_new(0xffffff);
    glass->color = (t3_color){ 0.02f, 0.02f, 0.03f }, glass->roughness = 0.2f;
    glass->emissive = (t3_color){ 1, 1, 1 }, glass->emissive_intensity = 1.2f;
    t3_material_set_texture(glass, T3_EMISSIVE_MAP, gt), t3_release(gt);
    t3_material *frame = t3_mesh_physical_material_new(0xffffff);
    frame->color = srgb(0xf1ece0), frame->roughness = 0.45f, frame->clearcoat = 0.3f;
    t3_material *snow = t3_mesh_physical_material_new(0xffffff);
    snow->color = srgb(0xf7f9ff), snow->roughness = 0.9f, snow->sheen = 1, snow->sheen_color = (t3_color){ 0.8f, 0.85f, 1 };
    gb gl = { 0 }, fr = { 0 }, sn = { 0 };
    bulb_at at[96];
    int nb = 0;
    for (float zc = Z0 + BAY * 0.5f; zc < Z1; zc += BAY) {
      const float wy = 600, hw = 180, hh = 210;
      float q[4][3] = { { VW(WX - 2), VW(wy - hh), VW(zc + hw) }, { VW(WX - 2), VW(wy + hh), VW(zc + hw) }, { VW(WX - 2), VW(wy + hh), VW(zc - hw) }, { VW(WX - 2), VW(wy - hh), VW(zc - hw) } };
      float quv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
      gb_quad(&gl, q, quv);
      gb_box(&fr, VW(WX - 10), VW(wy + hh + 14), VW(zc), VW(10), VW(14), VW(hw + 28), 0);
      gb_box(&fr, VW(WX - 10), VW(wy - hh - 10), VW(zc), VW(14), VW(10), VW(hw + 34), 0);
      gb_box(&fr, VW(WX - 10), VW(wy), VW(zc - hw - 14), VW(10), VW(hh), VW(14), 0);
      gb_box(&fr, VW(WX - 10), VW(wy), VW(zc + hw + 14), VW(10), VW(hh), VW(14), 0);
      /* snow piled on the sill, inside the glass */
      gb_dome(&sn, VW(WX - 14), VW(wy - hh), VW(zc - 70), VW(40), 16);
      gb_dome(&sn, VW(WX - 14), VW(wy - hh), VW(zc + 40), VW(55), 16);
      cw_node w = instance(parent, "Wreath", D.wreath, P3(WX - 26, wy + 20, zc), -1.5707963f, 1.15f);
      t3_object *wo = cw_node3d_object(w);
      t3_material *needles = t3_mesh_physical_material_new(0xffffff);
      needles->color = srgb(0x2c7a3a), needles->roughness = 0.82f, needles->vertex_colors = true;
      set_mat(named(wo, "Ring"), needles), t3_release(needles);
      t3_material *red = paper(0xd01e2a);
      set_mat(named(wo, "Berries"), red), set_mat(named(wo, "Bow"), red), t3_release(red);
      for (float z = zc - BAY * 0.5f + 60; z < zc + BAY * 0.5f - 30 && nb < 96; z += 150) at[nb++] = (bulb_at){ WX - 14, 0.35f * H + 2, z, false };
    }
    piece(parent, "Windows", gb_geometry(&gl), glass, false, false);
    piece(parent, "WindowFrames", gb_geometry(&fr), frame, true, true);
    piece(parent, "Snow", gb_geometry(&sn), snow, false, true);
    lights(parent, at, nb);
  }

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
}

float dress_bumper_rise(void) { return D.rise; }
