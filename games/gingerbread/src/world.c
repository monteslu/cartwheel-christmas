/* The kitchen: a long butcher-block counter over cream cabinets, cream tiles with a row of holly behind it, pine green
 * paper above, a big window onto a snowy night with a wreath and a garland of lights, shelves of candy jars and cookie
 * tins, three pendant lamps, a little Christmas tree, a plate of gingerbread people and a mixing bowl at the ends; on the
 * counter the cake boards (frosted, a ribbon in each baker's colour round the drum) and the stand mixer that rattles
 * them in round three. Presentation only: the simulation knows nothing of it.
 *
 * Every prop that stands on something is noted with its gap (the grounding gate: props.placed, props.floating; GB_LIFT=1,
 * its control, lifts them all). */
#include "game.h"

#include "cartwheel/render3d.h"
#include "geo.h"
#include "tex.h"

int32_t g_props_placed, g_props_floating;
static cw_node level, kitchen, props, boards_root, board_n[BOARDS + 2], mixer, mixer_head, mixer_beater, lamps[3], bulbs_node;
static t3_material *bulb_m[4];
static float lift;

cw_node world_level(void) { return level; }

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color srgb(uint32_t h) { return (t3_color){ lin((float)((h >> 16) & 255) / 255.0f), lin((float)((h >> 8) & 255) / 255.0f), lin((float)(h & 255) / 255.0f) }; }
static t3_texture *tex(uint8_t *px, int w, int h, bool srgb_space) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  if (srgb_space) t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  t->generate_mipmaps = true;
  t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}
static t3_material *standard(uint32_t hex, float rough, float metal) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = rough, m->metalness = metal;
  return m;
}
static t3_material *enamel(uint32_t hex, float rough, float coat) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = rough, m->clearcoat = coat, m->clearcoat_roughness = 0.15f;
  return m;
}
static t3_material *glow(uint32_t hex, float k) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = srgb(hex), m->emissive = srgb(hex), m->emissive_intensity = k, m->roughness = 0.4f;
  return m;
}
static t3_material *mapped(t3_texture *a, t3_texture *n, float rough) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->roughness = rough;
  if (a) t3_material_set_map(m, a), t3_release(a);
  if (n) t3_material_set_texture(m, T3_NORMAL_MAP, n), t3_release(n);
  return m;
}

/* a node holding one mesh (the node owns it) */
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
static void quad(gb *b, float x0, float y0, float z0, float x1, float y1, float z1, float uk, bool vertical, float tx, float ty, float tz) {
  float p[4][3], uv[4][2];
  if (vertical) { /* in an x-y plane at z0 (or a y-z plane when x0 == x1) */
    if (x0 == x1) {
      float q[4][3] = { { x0, y0, z0 }, { x0, y0, z1 }, { x0, y1, z1 }, { x0, y1, z0 } };
      float t[4][2] = { { z0 * uk, y0 * uk }, { z1 * uk, y0 * uk }, { z1 * uk, y1 * uk }, { z0 * uk, y1 * uk } };
      memcpy(p, q, sizeof p), memcpy(uv, t, sizeof uv);
    } else {
      float q[4][3] = { { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 } };
      float t[4][2] = { { x0 * uk, y0 * uk }, { x1 * uk, y0 * uk }, { x1 * uk, y1 * uk }, { x0 * uk, y1 * uk } };
      memcpy(p, q, sizeof p), memcpy(uv, t, sizeof uv);
    }
  } else {
    float q[4][3] = { { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { x0, y0, z1 } };
    float t[4][2] = { { x0 * uk, z0 * uk }, { x1 * uk, z0 * uk }, { x1 * uk, z1 * uk }, { x0 * uk, z1 * uk } };
    memcpy(p, q, sizeof p), memcpy(uv, t, sizeof uv);
  }
  gb_quad_facing(b, p, uv, tx, ty, tz);
}

/* the grounding gate's note of a prop: where its foot is and the surface it stands on */
static float gaps[64];
static int ngaps;
static void count_floating(void) {
  g_props_floating = 0;
  for (int i = 0; i < ngaps; i++) g_props_floating += fabsf(gaps[i] + lift) > 0.01f;
}
static void ground(float foot, float surface) {
  g_props_placed++;
  if (ngaps < 64) gaps[ngaps++] = foot - surface;
  count_floating();
}
static cw_node gltf_prop(cw_node parent, const char *name, cw_res res, t3_vec3 at, float yaw, float scale) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  t3_object *grp = t3_group_new();
  t3_object *inst = cw_gltf_instantiate(res);
  if (!inst) CW_FATAL("gingerbread: %s did not instantiate", name);
  t3_object_add(grp, inst);
  cw_node3d_set_object(n, grp);
  t3_release(grp);
  cw_node3d_set_position(n, at);
  cw_node3d_set_rotation(n, (t3_vec3){ 0, yaw, 0 });
  cw_node3d_set_scale(n, (t3_vec3){ scale, scale, scale });
  return n;
}
static void shadows_on(t3_object *o, void *u) {
  (void)u;
  if (o->type == T3_MESH) o->cast_shadow = true, o->receive_shadow = true;
}

#define COUNTER_Z0 (-1.6f)
#define COUNTER_Z1 1.9f
#define WALL_Z (-1.65f)
#define TILE_TOP 1.8f

static void build_room(void) {
  uint8_t *a, *n;
  /* the counter top and its front edge */
  {
    gt_counter(&a, &n);
    t3_texture *ta = tex(a, GT_COUNTER, GT_COUNTER, true), *tn = tex(n, GT_COUNTER, GT_COUNTER, false);
    t3_material *m = mapped(ta, tn, 0.55f);
    gb b = { 0 };
    quad(&b, -24, 0 + lift * 0, COUNTER_Z0, 24, 0, COUNTER_Z1, 0.25f, false, 0, 50, 0);
    quad(&b, -24, -0.09f, COUNTER_Z1, 24, 0, COUNTER_Z1, 0.25f, true, 0, 0, 50);
    piece(kitchen, "Counter", gb_geometry(&b), m, false, true);
    /* the floor: the same wood, darker and wider boards */
    gt_counter(&a, &n);
    t3_texture *fa = tex(a, GT_COUNTER, GT_COUNTER, true), *fn = tex(n, GT_COUNTER, GT_COUNTER, false);
    t3_material *fm = mapped(fa, fn, 0.6f);
    fm->color = (t3_color){ 0.42f, 0.3f, 0.24f };
    gb f = { 0 };
    quad(&f, -26, -1.6f, COUNTER_Z1 - 0.1f, 26, -1.6f, 9, 0.12f, false, 0, 50, 0);
    piece(kitchen, "Floor", gb_geometry(&f), fm, false, true);
  }
  /* the cabinets under it: doors with brass knobs, a dark toe kick */
  {
    gt_cabinet(&a, &n);
    t3_texture *ta = tex(a, GT_CABINET, GT_CABINET, true), *tn = tex(n, GT_CABINET, GT_CABINET, false);
    ta->wrap_s = ta->wrap_t = tn->wrap_s = tn->wrap_t = T3_CLAMP_TO_EDGE;
    t3_material *m = mapped(ta, tn, 0.6f);
    gb b = { 0 }, k = { 0 }, frame = { 0 };
    for (int d = -19; d < 19; d++) {
      float x0 = (float)d * 1.25f + 0.03f, x1 = x0 + 1.19f;
      float p[4][3] = { { x0, -1.45f, COUNTER_Z1 - 0.06f }, { x1, -1.45f, COUNTER_Z1 - 0.06f }, { x1, -0.15f, COUNTER_Z1 - 0.06f }, { x0, -0.15f, COUNTER_Z1 - 0.06f } };
      float uv[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };
      gb_quad_facing(&b, p, uv, (x0 + x1) * 0.5f, -0.8f, 50);
      gb_ellipsoid(&k, d % 2 ? x0 + 0.12f : x1 - 0.12f, -0.4f, COUNTER_Z1 - 0.03f, 0.035f, 0.035f, 0.035f, 10);
    }
    quad(&frame, -24, -1.6f, COUNTER_Z1 - 0.07f, 24, -0.09f, COUNTER_Z1 - 0.07f, 1, true, 0, 0, 50);
    piece(kitchen, "Cabinets", gb_geometry(&b), m, false, true);
    piece(kitchen, "Knobs", gb_geometry(&k), standard(0xd9a441, 0.3f, 1), false, true);
    piece(kitchen, "CabinetFrame", gb_geometry(&frame), standard(0x8a7a66, 0.7f, 0), false, true);
  }
  /* the tiles behind the counter, the rail over them, the paper above */
  {
    gt_tiles(&a, &n);
    t3_texture *ta = tex(a, GT_TILES, GT_TILES, true), *tn = tex(n, GT_TILES, GT_TILES, false);
    t3_material *m = mapped(ta, tn, 0.25f);
    gb b = { 0 };
    quad(&b, -24, 0, WALL_Z, 24, TILE_TOP, WALL_Z, 0.5f, true, 0, 1, 50);
    piece(kitchen, "Tiles", gb_geometry(&b), m, false, true);
    t3_texture *wp = tex(gt_wallpaper(), GT_WALLPAPER, GT_WALLPAPER, true);
    gb w = { 0 };
    float wx[5] = { -24, -2.5f, 2.5f, 24 };
    quad(&w, wx[0], TILE_TOP, WALL_Z, wx[1], 14, WALL_Z, 0.45f, true, 0, 5, 50);
    quad(&w, wx[2], TILE_TOP, WALL_Z, wx[3], 14, WALL_Z, 0.45f, true, 0, 5, 50);
    quad(&w, wx[1], TILE_TOP, WALL_Z, wx[2], 2.4f, WALL_Z, 0.45f, true, 0, 5, 50);
    quad(&w, wx[1], 6.8f, WALL_Z, wx[2], 14, WALL_Z, 0.45f, true, 0, 5, 50);
    piece(kitchen, "Paper", gb_geometry(&w), mapped(wp, NULL, 0.85f), false, true);
    gb r = { 0 };
    gb_box(&r, 0, TILE_TOP + 0.04f, WALL_Z + 0.04f, 24, 0.05f, 0.05f, 0);
    gb_box(&r, 0, 13.6f, WALL_Z + 0.08f, 24, 0.2f, 0.1f, 0);
    piece(kitchen, "Rail", gb_geometry(&r), standard(0xf1e6d0, 0.5f, 0), true, true);
  }
  /* the window: the night outside, a white frame with a cross, a deep sill */
  {
    t3_texture *v = tex(gt_window_view(), GT_VIEW_W, GT_VIEW_H, true);
    v->wrap_s = v->wrap_t = T3_CLAMP_TO_EDGE;
    t3_material *vm = t3_mesh_basic_material_new(0xffffff);
    vm->color = (t3_color){ 0.75f, 0.78f, 0.9f };
    t3_material_set_map(vm, v), t3_release(v);
    gb b = { 0 };
    float p[4][3] = { { -2.5f, 2.4f, WALL_Z - 0.4f }, { 2.5f, 2.4f, WALL_Z - 0.4f }, { 2.5f, 6.8f, WALL_Z - 0.4f }, { -2.5f, 6.8f, WALL_Z - 0.4f } };
    float uv[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };
    gb_quad_facing(&b, p, uv, 0, 4.6f, 50);
    piece(kitchen, "View", gb_geometry(&b), vm, false, false);
    gb f = { 0 };
    gb_box(&f, -2.55f, 4.6f, WALL_Z - 0.18f, 0.08f, 2.3f, 0.24f, 0);
    gb_box(&f, 2.55f, 4.6f, WALL_Z - 0.18f, 0.08f, 2.3f, 0.24f, 0);
    gb_box(&f, 0, 6.85f, WALL_Z - 0.18f, 2.63f, 0.08f, 0.24f, 0);
    gb_box(&f, 0, 4.6f, WALL_Z - 0.35f, 0.05f, 2.2f, 0.04f, 0);
    gb_box(&f, 0, 4.9f, WALL_Z - 0.35f, 2.5f, 0.04f, 0.04f, 0);
    gb_box(&f, 0, 2.34f, WALL_Z - 0.1f, 2.75f, 0.07f, 0.36f, 0); /* the sill */
    /* the reveal: the wall's thickness round the glass */
    quad(&f, -2.5f, 2.4f, WALL_Z - 0.4f, -2.5f, 6.8f, WALL_Z, 1, true, 0, 4.6f, 0);
    quad(&f, 2.5f, 2.4f, WALL_Z - 0.4f, 2.5f, 6.8f, WALL_Z, 1, true, 0, 4.6f, 0);
    piece(kitchen, "WindowFrame", gb_geometry(&f), standard(0xf3eee4, 0.45f, 0), true, true);
  }
  /* the shelves either side of the window, on brackets */
  {
    gb b = { 0 };
    for (int s = -1; s <= 1; s += 2) {
      for (int k = 0; k < 2; k++) {
        float y = 4.0f + (float)k * 1.7f, cx = (float)s * 8.0f;
        gb_box(&b, cx, y, WALL_Z + 0.28f, 3.0f, 0.05f, 0.28f, 0);
        for (int q = -1; q <= 1; q += 2) gb_box(&b, cx + (float)q * 2.4f, y - 0.2f, WALL_Z + 0.14f, 0.04f, 0.16f, 0.14f, 0);
      }
    }
    piece(kitchen, "Shelves", gb_geometry(&b), standard(0x7a4a2a, 0.6f, 0), true, true);
  }
}

/* jars of candy and cookie tins on the shelves */
static void build_shelf_things(void) {
  static const uint32_t CANDY[6] = { 0xe8233a, 0x2fb24a, 0xf6c21d, 0xffffff, 0x8e3fd0, 0xff7a1a };
  gb glass = { 0 }, lid = { 0 }, tin[3] = { { 0 } }, band = { 0 };
  gb balls[6] = { { 0 } };
  int jar = 0;
  for (int s = -1; s <= 1; s += 2)
    for (int k = 0; k < 2; k++) {
      float y = 4.05f + (float)k * 1.7f, cx = (float)s * 8.0f;
      for (int i = 0; i < 5; i++) {
        float x = cx - 2.2f + (float)i * 1.1f + 0.1f * (float)((i * 7 + k * 3) % 3), z = WALL_Z + 0.28f;
        if ((i + k + (s > 0)) % 2 == 0) {
          /* a glass jar of gumballs */
          float h = 0.55f + 0.1f * (float)(i % 2), r = 0.2f;
          float prof[6][2] = { { 0.0f, 0 }, { r, 0.0f }, { r, h * 0.85f }, { r * 0.8f, h * 0.95f }, { r * 0.75f, h }, { 0.0f, h } };
          gb_lathe(&glass, x, y, z, prof, 6, 20);
          gb_cyl(&lid, x, y + h, z, y + h + 0.06f, r * 0.82f, 20, true);
          for (int q = 0; q < 40; q++) {
            float t = (float)q / 40, a = (float)q * 2.4f, rr = 0.13f * sqrtf(fmodf((float)q * 0.618f, 1));
            int c = (q * 7 + jar) % 6;
            gb_ellipsoid(&balls[c], x + cosf(a) * rr, y + 0.06f + t * h * 0.72f, z + sinf(a) * rr, 0.05f, 0.05f, 0.05f, 8);
          }
          jar++;
          ground(y, y);
        } else {
          /* a cookie tin */
          int c = (i + k) % 3;
          gb_cyl(&tin[c], x, y, z, y + 0.32f, 0.26f, 24, true);
          gb_cyl(&band, x, y + 0.27f, z, y + 0.36f, 0.27f, 24, true);
          ground(y, y);
        }
      }
    }
  t3_material *gm = t3_mesh_physical_material_new(0xffffff);
  gm->color = (t3_color){ 0.9f, 0.95f, 1.0f }, gm->roughness = 0.05f, gm->transparent = true, gm->opacity = 0.28f, gm->depth_write = false;
  piece(props, "JarGlass", gb_geometry(&glass), gm, false, false);
  piece(props, "JarLids", gb_geometry(&lid), standard(0xc7a04a, 0.35f, 1), true, true);
  for (int c = 0; c < 6; c++) piece(props, "Gumballs", gb_geometry(&balls[c]), enamel(CANDY[c], 0.3f, 0.6f), false, true);
  static const uint32_t TIN[3] = { 0xb5202a, 0x1e6e3a, 0x1f4f9a };
  for (int c = 0; c < 3; c++) piece(props, "Tin", gb_geometry(&tin[c]), enamel(TIN[c], 0.35f, 0.5f), true, true);
  piece(props, "TinBands", gb_geometry(&band), standard(0xd9a441, 0.3f, 1), true, true);
}

/* three enamel pendant lamps hanging over the counter, warm bulbs in them */
static void build_lamps(void) {
  for (int k = 0; k < 3; k++) {
    float x = ((float)k - 1) * 6.5f;
    char nm[16];
    snprintf(nm, sizeof nm, "Lamp%d", k);
    lamps[k] = cw_node_new("Node3D", nm);
    cw_node_add_child(kitchen, lamps[k]);
    cw_node3d_set_position(lamps[k], (t3_vec3){ x, 10.2f, 0.2f });
    gb shade = { 0 }, inner = { 0 }, cord = { 0 }, bulb = { 0 };
    float prof[7][2] = { { 0.07f, 0.55f }, { 0.12f, 0.5f }, { 0.2f, 0.38f }, { 0.36f, 0.2f }, { 0.55f, 0.04f }, { 0.6f, 0.0f }, { 0.58f, -0.02f } };
    gb_lathe(&shade, 0, 0, 0, prof, 7, 32);
    float in[5][2] = { { 0.56f, -0.01f }, { 0.5f, 0.03f }, { 0.33f, 0.18f }, { 0.18f, 0.34f }, { 0.08f, 0.46f } };
    gb_lathe(&inner, 0, 0, 0, in, 5, 32);
    gb_cyl(&cord, 0, 0.5f, 0, 6, 0.015f, 8, false);
    gb_ellipsoid(&bulb, 0, 0.12f, 0, 0.12f, 0.15f, 0.12f, 16);
    t3_object *o = cw_node3d_object(lamps[k]);
    (void)o;
    piece(lamps[k], "Shade", gb_geometry(&shade), enamel(0x2f6b4f, 0.35f, 0.6f), false, false);
    piece(lamps[k], "ShadeIn", gb_geometry(&inner), standard(0xfff1d6, 0.5f, 0), false, false);
    piece(lamps[k], "Cord", gb_geometry(&cord), standard(0x222222, 0.6f, 0), false, false);
    piece(lamps[k], "Bulb", gb_geometry(&bulb), glow(0xffd89a, 6.0f), false, false);
    cw_node l = cw_node_new("OmniLight3D", "LampLight");
    cw_node_add_child(lamps[k], l);
    cw_node3d_set_position(l, (t3_vec3){ 0, -0.3f, 0 });
    cw_node_set(l, "color", cw_val_color(1.0f, 0.78f, 0.52f, 1));
    cw_node_set(l, "energy", cw_val_float(26));
    cw_node_set(l, "range", cw_val_float(14));
    cw_node_set(l, "decay", cw_val_float(2));
  }
}

/* a garland of lights along the window's top and a string of bulbs across the wall over the shelves */
static void build_lights(cw_res garland, cw_res wreath) {
  cw_node g = gltf_prop(kitchen, "Garland", garland, (t3_vec3){ 0, 7.05f, WALL_Z + 0.2f }, 0, 0.78f);
  t3_object_traverse(cw_node3d_object(g), shadows_on, NULL);
  cw_node w = gltf_prop(kitchen, "Wreath", wreath, (t3_vec3){ 0, 8.3f, WALL_Z + 0.15f }, 0, 0.9f);
  t3_object_traverse(cw_node3d_object(w), shadows_on, NULL);
  /* the bulbs: four colours, gently swelling and fading in turn (never a blink) */
  static const uint32_t BC[4] = { 0xff4a3a, 0x3adf6a, 0xffc93a, 0x4a9aff };
  gb b[4] = { { 0 } }, wire = { 0 };
  bulbs_node = cw_node_new("Node3D", "Bulbs");
  cw_node_add_child(kitchen, bulbs_node);
  for (int s = -1; s <= 1; s += 2) {
    float pts[40][3];
    int n = 0;
    for (int k = 0; k < 40; k++) {
      float t = (float)k / 39, x = (float)s * (3.0f + t * 10.5f);
      float sag = 0.45f * sinf(fmodf(t * 3, 1) * 3.14159f);
      pts[n][0] = x, pts[n][1] = 9.4f - sag, pts[n][2] = WALL_Z + 0.08f, n++;
    }
    gb_tube(&wire, (const float (*)[3])pts, n, 0.012f, 6);
    for (int k = 1; k < 39; k += 2) {
      int c = (k / 2 + (s > 0 ? 1 : 0)) % 4;
      gb_ellipsoid(&b[c], pts[k][0], pts[k][1] - 0.08f, pts[k][2] + 0.03f, 0.05f, 0.08f, 0.05f, 10);
    }
  }
  piece(bulbs_node, "Wire", gb_geometry(&wire), standard(0x1e3a22, 0.6f, 0), false, false);
  for (int c = 0; c < 4; c++) {
    bulb_m[c] = glow(BC[c], 4.0f);
    t3_retain(bulb_m[c]);
    piece(bulbs_node, "BulbSet", gb_geometry(&b[c]), bulb_m[c], false, false);
  }
}

/* a gingerbread person (outline), for the plate on the counter */
static t3_shape *ginger_person(float s) {
  t3_shape *sh = t3_shape_new(NULL, 0);
  t3_path_move_to(sh, -0.08f * s, -0.5f * s);
  t3_path_line_to(sh, -0.3f * s, -0.5f * s);
  t3_path_quadratic_curve_to(sh, -0.38f * s, -0.45f * s, -0.3f * s, -0.36f * s);
  t3_path_line_to(sh, -0.2f * s, -0.02f * s);
  t3_path_line_to(sh, -0.42f * s, 0.06f * s);
  t3_path_quadratic_curve_to(sh, -0.5f * s, 0.16f * s, -0.4f * s, 0.22f * s);
  t3_path_line_to(sh, -0.16f * s, 0.2f * s);
  t3_path_absarc(sh, 0, 0.36f * s, 0.2f * s, -2.4f, 2.4f + 3.14159f * 0, true);
  t3_path_line_to(sh, 0.16f * s, 0.2f * s);
  t3_path_line_to(sh, 0.4f * s, 0.22f * s);
  t3_path_quadratic_curve_to(sh, 0.5f * s, 0.16f * s, 0.42f * s, 0.06f * s);
  t3_path_line_to(sh, 0.2f * s, -0.02f * s);
  t3_path_line_to(sh, 0.3f * s, -0.36f * s);
  t3_path_quadratic_curve_to(sh, 0.38f * s, -0.45f * s, 0.3f * s, -0.5f * s);
  t3_path_line_to(sh, 0.08f * s, -0.5f * s);
  t3_path_line_to(sh, 0, -0.3f * s);
  t3_path_close_path(sh);
  return sh;
}

/* the ends of the counter: a plate of gingerbread people, a mixing bowl with a spoon, a rolling pin, presents, the tree */
static void build_counter_things(cw_res tree, cw_res presents) {
  /* the plate */
  {
    gb plate = { 0 };
    float prof[6][2] = { { 0.0f, 0.0f }, { 0.42f, 0.0f }, { 0.5f, 0.03f }, { 0.62f, 0.07f }, { 0.64f, 0.08f }, { 0.0f, 0.02f } };
    gb_lathe(&plate, -9.4f, 0, 1.0f, prof, 6, 32);
    piece(props, "Plate", gb_geometry(&plate), enamel(0xf4f1ea, 0.2f, 0.6f), true, true);
    ground(0, 0);
    t3_extrude_options eo = t3_extrude_options_default();
    eo.depth = 0.05f, eo.bevel_thickness = 0.02f, eo.bevel_size = 0.02f, eo.bevel_segments = 2;
    t3_shape *sh = ginger_person(0.8f);
    const t3_shape *shs[1] = { sh };
    uint8_t *a, *n;
    gt_ginger(&a, &n);
    t3_texture *ta = tex(a, GT_GINGER, GT_GINGER, true), *tn = tex(n, GT_GINGER, GT_GINGER, false);
    t3_material *cm = mapped(ta, tn, 0.75f);
    for (int k = 0; k < 4; k++) {
      t3_geometry *g = t3_extrude_geometry_new(shs, 1, &eo);
      t3_geometry_rotate_x(g, -1.5707964f);
      float ang = (float)k * 1.6f + 0.3f, r = k == 3 ? 0 : 0.25f;
      t3_geometry_rotate_y(g, ang);
      t3_geometry_translate(g, -9.4f + cosf(ang) * r, 0.03f + 0.03f * (float)(k == 3) + 0.02f, 1.0f + sinf(ang) * r);
      t3_retain(cm);
      piece(props, "Cookie", g, cm, true, true);
    }
    t3_release(cm), t3_release(sh);
  }
  /* the mixing bowl, a wooden spoon in it */
  {
    gb bowl = { 0 }, spoon = { 0 }, dough = { 0 };
    float prof[8][2] = { { 0.0f, 0.0f }, { 0.25f, 0.0f }, { 0.42f, 0.12f }, { 0.55f, 0.32f }, { 0.6f, 0.48f }, { 0.56f, 0.48f }, { 0.5f, 0.33f }, { 0.0f, 0.1f } };
    gb_lathe(&bowl, -10.6f, 0, -0.4f, prof, 8, 40);
    gb_ellipsoid(&dough, -10.6f, 0.26f, -0.4f, 0.44f, 0.12f, 0.44f, 20);
    float sp[2][3] = { { -10.75f, 0.25f, -0.4f }, { -11.1f, 1.1f, -0.15f } };
    gb_tube(&spoon, (const float (*)[3])sp, 2, 0.03f, 10);
    gb_ellipsoid(&spoon, -10.72f, 0.24f, -0.41f, 0.09f, 0.04f, 0.12f, 12);
    piece(props, "Bowl", gb_geometry(&bowl), enamel(0x3d7fb8, 0.25f, 0.7f), true, true);
    piece(props, "Dough", gb_geometry(&dough), standard(0xc48a4e, 0.8f, 0), false, true);
    piece(props, "Spoon", gb_geometry(&spoon), standard(0xc09060, 0.6f, 0), true, true);
    ground(0, 0);
    /* a rolling pin */
    gb pin = { 0 };
    float pp[2][3] = { { -10.9f, 0.09f, 1.4f }, { -9.7f, 0.09f, 1.6f } };
    gb_tube(&pin, (const float (*)[3])pp, 2, 0.09f, 20);
    float h1[2][3] = { { -11.25f, 0.09f, 1.34f }, { -10.9f, 0.09f, 1.4f } }, h2[2][3] = { { -9.7f, 0.09f, 1.6f }, { -9.35f, 0.09f, 1.66f } };
    gb_tube(&pin, (const float (*)[3])h1, 2, 0.04f, 10);
    gb_tube(&pin, (const float (*)[3])h2, 2, 0.04f, 10);
    piece(props, "RollingPin", gb_geometry(&pin), standard(0xd8b07a, 0.55f, 0), true, true);
    ground(0.0f, 0);
  }
  /* presents and the little tree at the other end */
  {
    cw_node p = gltf_prop(props, "Presents", presents, (t3_vec3){ 9.6f, 0, 1.0f }, -0.4f, 0.8f);
    t3_object_traverse(cw_node3d_object(p), shadows_on, NULL);
    ground(-0.01f * 0.8f, 0);
    cw_node t = gltf_prop(props, "Tree", tree, (t3_vec3){ 11.2f, 0, -0.5f }, 0.3f, 0.42f);
    t3_object_traverse(cw_node3d_object(t), shadows_on, NULL);
    ground(0, 0);
  }
}

/* the stand mixer: an enamel body, a steel bowl with a beater in it; its head hums and the beater whirls in round three */
static void build_mixer(void) {
  mixer = cw_node_new("Node3D", "Mixer");
  cw_node_add_child(props, mixer);
  gb body = { 0 }, steel = { 0 }, head = { 0 }, beat = { 0 }, trim = { 0 };
  gb_rbox(&body, 0.28f, 0.06f, 0.2f, 0.05f, 1);
  for (int v = 0; v < body.nv; v++) body.pos[v * 3 + 1] += 0.06f;
  gb box2 = { 0 };
  gb_rbox(&box2, 0.1f, 0.3f, 0.12f, 0.06f, 1);
  for (int v = 0; v < box2.nv; v++) body.nv += 0;
  /* the column at the back (appended to the body) */
  {
    t3_geometry *g1 = gb_geometry(&box2);
    t3_geometry_translate(g1, -0.18f, 0.4f, 0);
    piece(mixer, "Column", g1, enamel(0xd9433f, 0.25f, 0.8f), true, true);
  }
  float bowl[7][2] = { { 0.0f, 0.12f }, { 0.12f, 0.12f }, { 0.2f, 0.18f }, { 0.25f, 0.3f }, { 0.26f, 0.42f }, { 0.24f, 0.42f }, { 0.0f, 0.2f } };
  gb_lathe(&steel, 0.07f, 0, 0, bowl, 7, 32);
  gb_ellipsoid(&head, 0, 0, 0, 0.36f, 0.14f, 0.15f, 24);
  gb_band(&trim, -0.05f, -0.02f, 0, 0.02f, 0.13f, 0.155f, 24);
  float bp[3][3] = { { 0, -0.02f, 0 }, { 0, -0.3f, 0 }, { 0, -0.36f, 0 } };
  gb_tube(&beat, (const float (*)[3])bp, 3, 0.012f, 8);
  for (int k = 0; k < 4; k++) {
    float a = (float)k * 0.785f, loop[5][3] = { { 0, -0.12f, 0 }, { cosf(a) * 0.08f, -0.2f, sinf(a) * 0.08f }, { cosf(a) * 0.1f, -0.32f, sinf(a) * 0.1f }, { cosf(a) * 0.04f, -0.37f, sinf(a) * 0.04f }, { 0, -0.36f, 0 } };
    gb_tube(&beat, (const float (*)[3])loop, 5, 0.008f, 6);
  }
  piece(mixer, "Base", gb_geometry(&body), enamel(0xd9433f, 0.25f, 0.8f), true, true);
  piece(mixer, "MixBowl", gb_geometry(&steel), standard(0xdfe3e8, 0.18f, 1), true, true);
  mixer_head = cw_node_new("Node3D", "Head");
  cw_node_add_child(mixer, mixer_head);
  cw_node3d_set_position(mixer_head, (t3_vec3){ -0.02f, 0.78f, 0 });
  piece(mixer_head, "HeadBody", gb_geometry(&head), enamel(0xd9433f, 0.25f, 0.8f), true, true);
  piece(mixer_head, "HeadTrim", gb_geometry(&trim), standard(0xdfe3e8, 0.2f, 1), false, true);
  mixer_beater = cw_node_new("Node3D", "Beater");
  cw_node_add_child(mixer_head, mixer_beater);
  cw_node3d_set_position(mixer_beater, (t3_vec3){ 0.09f, -0.12f, 0 });
  piece(mixer_beater, "BeaterWire", gb_geometry(&beat), standard(0xdfe3e8, 0.2f, 1), true, true);
}

/* the cake boards: a drum with a ribbon in the baker's colour, a gold lip, frosting on top with a piped border */
static t3_material *ribbon_m[SEATS + 1], *gold_m, *frost_m, *pipe_m;
static void build_board(int slot, float half_w, uint32_t ribbon) {
  char nm[16];
  snprintf(nm, sizeof nm, "Board%d", slot);
  cw_node n = board_n[slot] = cw_node_new("Node3D", nm);
  cw_node_add_child(boards_root, n);
  float hw = half_w + 0.05f, hd = 0.92f, r = 0.45f;
  gb drum = { 0 }, lip = { 0 }, top = { 0 }, ice = { 0 };
  /* a rounded rectangle round the board (x hw, z hd), as a loop of points */
  float pts[64][3];
  int np = 0;
  for (int c = 0; c < 4; c++) {
    float cx = (c == 0 || c == 3) ? hw - r : -hw + r, cz = (c < 2) ? hd - r : -hd + r;
    for (int k = 0; k < 16; k++) {
      float a = ((float)c + (float)k / 15) * 1.5707964f;
      pts[np][0] = cx + cosf(a) * r, pts[np][1] = 0, pts[np][2] = cz + sinf(a) * r, np++;
    }
  }
  /* the drum's side and the lip's: walls round the loop; the frosting a fan over it */
  for (int i = 0; i < np; i++) {
    int j = (i + 1) % np;
    float q[4][3] = { { pts[i][0], 0, pts[i][2] }, { pts[j][0], 0, pts[j][2] }, { pts[j][0], 0.07f, pts[j][2] }, { pts[i][0], 0.07f, pts[i][2] } };
    float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    float mx = (pts[i][0] + pts[j][0]) * 0.5f, mz = (pts[i][2] + pts[j][2]) * 0.5f;
    gb_quad_facing(&drum, q, uv, mx * 3, 0.035f, mz * 3);
    float l[4][3] = { { pts[i][0] * 1.01f, 0.07f, pts[i][2] * 1.01f }, { pts[j][0] * 1.01f, 0.07f, pts[j][2] * 1.01f }, { pts[j][0] * 1.01f, 0.088f, pts[j][2] * 1.01f }, { pts[i][0] * 1.01f, 0.088f, pts[i][2] * 1.01f } };
    gb_quad_facing(&lip, l, uv, mx * 3, 0.08f, mz * 3);
    float rim[4][3] = { { pts[i][0] * 1.01f, 0.088f, pts[i][2] * 1.01f }, { pts[j][0] * 1.01f, 0.088f, pts[j][2] * 1.01f }, { pts[j][0], BOARD_TOP - 0.002f, pts[j][2] }, { pts[i][0], BOARD_TOP - 0.002f, pts[i][2] } };
    gb_quad_facing(&lip, rim, uv, mx * 3, 1, mz * 3);
  }
  float loop[64][3];
  /* over the simulation's lip (sim.c): its ends at half_w - 0.03, as high */
  float f = (half_w - 0.03f) / hw;
  for (int i = 0; i < np; i++) loop[i][0] = pts[i][0] * f, loop[i][1] = BOARD_TOP + 0.018f, loop[i][2] = pts[i][2] * 0.97f;
  gb_pipe(&ice, (const float (*)[3])loop, np, 0.042f, 0.25f, true);
  t3_retain(ribbon_m[slot < BOARDS ? slot : SEATS]), t3_retain(gold_m), t3_retain(frost_m), t3_retain(pipe_m);
  (void)ribbon;
  piece(n, "Drum", gb_geometry(&drum), ribbon_m[slot < BOARDS ? slot : SEATS], false, true);
  piece(n, "Lip", gb_geometry(&lip), gold_m, false, true);
  gb_free(&top);
  {
    t3_vec2 sp[64];
    for (int i = 0; i < np; i++) sp[i] = (t3_vec2){ pts[i][0], -pts[i][2] };
    t3_shape *sh = t3_shape_new(sp, np);
    t3_geometry *g = t3_shape_geometry_new(sh, 1);
    t3_release(sh);
    t3_geometry_rotate_x(g, -1.5707964f);
    t3_geometry_translate(g, 0, BOARD_TOP - 0.002f, 0);
    piece(n, "Frosting", g, frost_m, false, true);
  }
  piece(n, "Border", gb_geometry(&ice), pipe_m, false, true);
  cw_node_set(n, "visible", cw_val_bool(false));
}

void world_init(void) {
  level = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Level");
  if (!cw_node_valid(level)) CW_FATAL("gingerbread: main.cwscene has no Level");
  const char *l = cw_test_env("GB_LIFT");
  lift = l && atoi(l) ? 0.2f : 0;
  kitchen = cw_node_new("Node3D", "Kitchen");
  cw_node_add_child(level, kitchen);
  props = cw_node_new("Node3D", "Props");
  cw_node_add_child(level, props);
  cw_node3d_set_position(props, (t3_vec3){ 0, lift, 0 });
  cw_res tree = cw_res_load("models/tree.glb", CW_RES_GLTF), presents = cw_res_load("models/presents.glb", CW_RES_GLTF);
  cw_res garland = cw_res_load("models/garland.glb", CW_RES_GLTF), wreath = cw_res_load("models/wreath.glb", CW_RES_GLTF);
  if (cw_res_get_state(tree) != CW_RES_STATE_READY || cw_res_get_state(presents) != CW_RES_STATE_READY || cw_res_get_state(garland) != CW_RES_STATE_READY ||
      cw_res_get_state(wreath) != CW_RES_STATE_READY)
    CW_FATAL("gingerbread: a kitchen model did not load");
  build_room();
  build_shelf_things();
  build_lamps();
  build_lights(garland, wreath);
  build_counter_things(tree, presents);
  build_mixer();
  /* the window's cool light from behind the houses */
  {
    cw_node s = cw_node_new("SpotLight3D", "WindowLight");
    cw_node_add_child(kitchen, s);
    cw_node3d_set_position(s, (t3_vec3){ 0, 6, -4 });
    cw_node3d_look_at(s, (t3_vec3){ 0, 1.5f, 1 }, (t3_vec3){ 0, 1, 0 });
    cw_node_set(s, "color", cw_val_color(0.55f, 0.68f, 1.0f, 1));
    cw_node_set(s, "energy", cw_val_float(60));
    cw_node_set(s, "angle", cw_val_float(1.0f));
    cw_node_set(s, "penumbra", cw_val_float(0.8f));
    cw_node_set(s, "range", cw_val_float(30));
    cw_node_set(s, "decay", cw_val_float(2));
  }
  boards_root = cw_node_new("Node3D", "Boards");
  cw_node_add_child(level, boards_root);
  uint8_t *a, *n;
  gt_frosting(&a, &n);
  {
    t3_texture *fa = tex(a, GT_FROST, GT_FROST, true), *fn = tex(n, GT_FROST, GT_FROST, false);
    fa->repeat = fn->repeat = (t3_vec2){ 0.7f, 0.7f };
    frost_m = mapped(fa, fn, 0.55f);
  }
  gold_m = standard(0xd9b04a, 0.3f, 1);
  pipe_m = t3_mesh_physical_material_new(0xffffff);
  pipe_m->color = srgb(0xfbf8f2), pipe_m->roughness = 0.42f, pipe_m->clearcoat = 0.25f, pipe_m->clearcoat_roughness = 0.35f;
  for (int s = 0; s < SEATS; s++) {
    ribbon_m[s] = t3_mesh_physical_material_new(0xffffff);
    ribbon_m[s]->color = srgb(BAKERS[s].color), ribbon_m[s]->roughness = 0.45f, ribbon_m[s]->sheen = 0.8f, ribbon_m[s]->sheen_roughness = 0.3f;
    ribbon_m[s]->sheen_color = (t3_color){ 1, 1, 1 };
  }
  ribbon_m[SEATS] = t3_mesh_physical_material_new(0xffffff);
  ribbon_m[SEATS]->color = srgb(0xc8202c), ribbon_m[SEATS]->roughness = 0.45f, ribbon_m[SEATS]->sheen = 0.8f, ribbon_m[SEATS]->sheen_roughness = 0.3f;
  ribbon_m[SEATS]->sheen_color = (t3_color){ 1, 1, 1 };
  for (int b = 0; b < BOARDS; b++) build_board(b, 1.5f, BAKERS[b].color);
  build_board(BOARDS, 2.6f, 0xc8202c);
  build_board(BOARDS + 1, 3.4f, 0xc8202c);
  /* the boards and the mixer stand on the counter */
  ground(0, 0);
  ground(0, 0);
}

/* which boards show, where, and the mixer's place, for a round's layout */
static int layout_boards = -1, layout_mode = -1;
static float layout_half = 0;
void world_boards(const sim_game *g) {
  int show = g->mode == MODE_TOGETHER ? (g->b[0].half_w > 3 ? BOARDS + 1 : BOARDS) : -1;
  for (int k = 0; k < BOARDS + 2; k++) {
    bool on = show >= 0 ? k == show : k < g->boards;
    cw_node_set(board_n[k], "visible", cw_val_bool(on));
    if (on) cw_node3d_set_position(board_n[k], (t3_vec3){ show >= 0 ? 0 : board_x(g, k), 0, 0 });
  }
  float mx = g->mode == MODE_TOGETHER ? g->b[0].half_w + 1.6f : (g->boards % 2 == 0 ? 0 : board_x(g, 0) - 2.2f);
  cw_node3d_set_position(mixer, (t3_vec3){ mx, 0, -1.05f });
  layout_boards = g->boards, layout_mode = g->mode, layout_half = g->b[0].half_w;
}

static float t_now, bulb_phase;
void world_tick(const sim_game *g, float dt) {
  /* GB_LIFT (the grounding gate's control) arrives with frame 2, after the kitchen is built: every prop lifted then */
  static bool lift_read;
  if (!lift_read && cw_frame_index() >= 3) {
    const char *l = cw_test_env("GB_LIFT");
    lift_read = true;
    if (l && atoi(l)) lift = 0.2f, cw_node3d_set_position(props, (t3_vec3){ 0, lift, 0 }), count_floating();
  }
  t_now += dt;
  if (g->boards != layout_boards || g->mode != layout_mode || g->b[0].half_w != layout_half) world_boards(g);
  /* the boards follow the mixer's rattle */
  for (int k = 0; k < BOARDS + 2; k++) {
    if (!cw_node_visible_in_tree(board_n[k])) continue;
    int b = k < BOARDS ? k : 0;
    t3_vec3 p = cw_node3d_position(board_n[k]);
    p.x = (k < BOARDS ? board_x(g, b) : 0) + g->b[b].plate_x;
    p.y = lift;
    cw_node3d_set_position(board_n[k], p);
  }
  /* the mixer: still, then humming (a small wobble of its head), then shaking with the beater a blur */
  static float beater_a;
  float hum = g->mixer_on == 1 ? 0.3f : g->mixer_on == 2 ? 1.0f : 0.0f;
  beater_a += dt * (g->mixer_on == 2 ? 40.0f : g->mixer_on == 1 ? 8.0f : 0.0f);
  cw_node3d_set_rotation(mixer_beater, (t3_vec3){ 0, beater_a, 0 });
  cw_node3d_set_rotation(mixer_head, (t3_vec3){ hum * 0.03f * sinf(t_now * 47), 0, hum * 0.04f * sinf(t_now * 61) });
  /* the bulbs: each colour swells and fades slowly in turn */
  bulb_phase += dt * 0.6f;
  for (int c = 0; c < 4; c++) bulb_m[c]->emissive_intensity = 2.6f + 1.4f * (0.5f + 0.5f * sinf(bulb_phase + (float)c * 1.5708f));
}

void world_lod_shadows(int on) { (void)on; }
