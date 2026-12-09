/* workshop: the models (models.h). Every one is built here from code at start up: rounded boxes, lathed profiles,
 * swept tubes and spheres from the mesh builder (mesh.c), with vertex colours so one draw holds several tints, and
 * procedural textures (tex.c): wood grain, the belt's rubber, wrapping paper, candy stripes. Nothing is a bare
 * primitive: tops are bevelled, legs turned, wheels have hubs, the belt has rollers and ribs. */
#include "models.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "mesh.h"
#include "tex.h"

#define PI_F 3.14159265f

const float PAINT_LIN[COL_N][3] = { { 0.78f, 0.035f, 0.03f }, { 0.03f, 0.16f, 0.78f }, { 1.0f, 0.62f, 0.02f } };
const uint32_t PAINT_HEX[COL_N] = { 0xe23a2eff, 0x2f6ff0ff, 0xffc21cff };
const float SEAT_LIN[MAXP][3] = { { 0.80f, 0.045f, 0.035f }, { 0.03f, 0.18f, 0.85f }, { 0.04f, 0.50f, 0.07f }, { 1.0f, 0.74f, 0.04f } };
const uint32_t SEAT_HEX[MAXP] = { 0xe8352aff, 0x2f74f0ff, 0x35b84aff, 0xf7c21cff };
const char *const SEAT_NAME[MAXP] = { "Red", "Blue", "Green", "Gold" };

mats MAT;
toy_kind TOYS[TOY_KINDS];
t3_geometry *TRAY_GEO;

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static void hexl(uint32_t hex, float out[3]) {
  out[0] = lin((float)((hex >> 16) & 255) / 255.0f), out[1] = lin((float)((hex >> 8) & 255) / 255.0f), out[2] = lin((float)(hex & 255) / 255.0f);
}
static void col(mb *b, uint32_t hex) { float c[3]; hexl(hex, c); mb_color(b, c[0], c[1], c[2]); }

static t3_texture *tex(uint8_t *px, int w, int h, bool srgb) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  if (srgb) t->color_space = T3_SRGB_COLOR_SPACE;
  t->wrap_s = t->wrap_t = T3_REPEAT;
  t->anisotropy = 8;
  t->generate_mipmaps = true;
  return t;
}
static t3_material *phys(float rough, float metal) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->roughness = rough, m->metalness = metal, m->vertex_colors = true;
  return m;
}

/* a builder's meshes into a group: geometry (smooth normals or the builder's), the material */
static void add(t3_object *grp, mb *b, t3_material *m, bool cast) {
  if (!b->nv) return;
  t3_geometry *g = mb_geometry(b, false);
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = true;
  t3_object_add(grp, &mesh->base);
  t3_release(mesh), t3_release(g);
  mb_free(b), mb_init(b);
}
static t3_geometry *geo(mb *b) {
  if (!b->nv) return NULL;
  t3_geometry *g = mb_geometry(b, false);
  mb_free(b), mb_init(b);
  return g;
}

/* placed shapes: a rounded box at a centre, a bevelled cylinder standing at a base, along an axis */
static void box(mb *b, float cx, float cy, float cz, float hx, float hy, float hz, float round) {
  int f = mb_rbox(b, hx, hy, hz, round, 3);
  mb_xform(b, f, 1, 1, 1, 0, 0, 0, cx, cy, cz);
}
static void boxr(mb *b, float cx, float cy, float cz, float hx, float hy, float hz, float round, float rx, float ry, float rz) {
  int f = mb_rbox(b, hx, hy, hz, round, 3);
  mb_xform(b, f, 1, 1, 1, rx, ry, rz, cx, cy, cz);
}
static void cyl(mb *b, float x, float y, float z, float r, float h, int seg) {
  int f = mb_cyl(b, r, h, r * 0.15f, seg);
  mb_xform(b, f, 1, 1, 1, 0, 0, 0, x, y, z);
}
/* a cylinder lying along x (rz = -pi/2) or z (rx = pi/2), centred at (x, y, z) */
static void cylx(mb *b, float x, float y, float z, float r, float len, int seg) {
  int f = mb_cyl(b, r, len, r * 0.18f, seg);
  mb_xform(b, f, 1, 1, 1, 0, 0, -PI_F * 0.5f, x - len * 0.5f, y, z);
}
static void cylz(mb *b, float x, float y, float z, float r, float len, int seg) {
  int f = mb_cyl(b, r, len, r * 0.18f, seg);
  mb_xform(b, f, 1, 1, 1, PI_F * 0.5f, 0, 0, x, y, z - len * 0.5f);
}
static void ball(mb *b, float x, float y, float z, float rx, float ry, float rz, int seg) {
  int f = mb_sphere(b, 1, seg);
  mb_xform(b, f, rx, ry, rz, 0, 0, 0, x, y, z);
}
static void tube(mb *b, const float *pts, int n, float r, int seg) {
  float rad[32];
  for (int i = 0; i < n && i < 32; i++) rad[i] = r;
  mb_tube(b, pts, rad, n, seg, true);
}
/* a turned leg: a lathed profile from 0 to h, radius about r */
static void leg(mb *b, float x, float z, float h, float r) {
  const float p[] = { 0, 0, r * 1.1f, 0, r * 1.2f, h * 0.05f, r * 0.85f, h * 0.12f, r * 0.75f, h * 0.45f, r * 1.05f, h * 0.55f, r * 0.8f, h * 0.65f, r * 0.9f, h * 0.95f, r, h, 0, h };
  int f = mb_lathe(b, p, 10, 12);
  mb_xform(b, f, 1, 1, 1, 0, 0, 0, x, 0, z);
}

/* ── materials ── */
t3_material *mat_toy_paint(bool fur) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->vertex_colors = true;
  if (fur) {
    m->roughness = 0.9f, m->sheen = 0.9f, m->sheen_roughness = 0.45f;
  } else {
    t3_material_set_texture(m, T3_MAP, MAT.grain);
    m->clearcoat = 0.05f, m->clearcoat_roughness = 0.3f;
  }
  mat_toy_set(m, fur, -1, -1, 0);
  return m;
}
void mat_toy_set(t3_material *m, bool fur, int from, int to, float k) {
  /* raw: pale birch, or undyed cream fur */
  static const float RAW_WOOD[3] = { 0.80f, 0.52f, 0.28f }, RAW_FUR[3] = { 0.72f, 0.52f, 0.30f };
  const float *raw = fur ? RAW_FUR : RAW_WOOD;
  const float *a = from >= 0 ? PAINT_LIN[from] : raw, *b = to >= 0 ? PAINT_LIN[to] : raw;
  float c[3];
  for (int i = 0; i < 3; i++) c[i] = a[i] + (b[i] - a[i]) * k;
  m->color = (t3_color){ c[0], c[1], c[2] };
  float pa = from >= 0 ? 1.0f : 0.0f, pb = to >= 0 ? 1.0f : 0.0f, p = pa + (pb - pa) * k; /* how painted */
  if (fur) {
    m->sheen_color = (t3_color){ 0.25f + c[0] * 0.75f, 0.25f + c[1] * 0.75f, 0.25f + c[2] * 0.75f };
  } else {
    m->roughness = 0.62f - 0.34f * p;
    m->clearcoat = 0.05f + 0.75f * p;
  }
}
t3_material *mat_paper(void) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  t3_material_set_texture(m, T3_MAP, MAT.paper);
  m->roughness = 0.45f, m->clearcoat = 0.35f, m->clearcoat_roughness = 0.3f;
  mat_paper_set(m, 0);
  return m;
}
void mat_paper_set(t3_material *m, int color) {
  const float *c = PAINT_LIN[color < 0 ? 0 : color];
  m->color = (t3_color){ c[0] * 1.5f + 0.02f, c[1] * 1.5f + 0.02f, c[2] * 1.5f + 0.02f };
}

/* ── the toys ──
 * Sizes: a toy is about 0.5 m long, chunky, standing on y = 0 about its middle, facing +x (the camera sees its side). */
static void part_set(toy_part *p, mb *paint, mb *trim, float ax, float ay, float az, float ayaw, float tx, float tz, float tyaw, float troll) {
  p->paint = geo(paint), p->trim = geo(trim);
  p->at[0] = ax, p->at[1] = ay, p->at[2] = az, p->yaw = ayaw;
  p->tray[0] = tx, p->tray[1] = 0.05f, p->tray[2] = tz, p->tray_yaw = tyaw, p->tray_roll = troll;
}
static void wheel(mb *paint, mb *trim, float r, float w) {
  /* about its own middle, its axle along z: a tyre (trim, dark), a hub (paint) and a gold cap (trim) */
  col(trim, 0x1c1a1e);
  int f = mb_cyl(trim, r, w, r * 0.3f, 20);
  mb_xform(trim, f, 1, 1, 1, PI_F * 0.5f, 0, 0, 0, 0, -w * 0.5f);
  mb_color(paint, 1, 1, 1);
  f = mb_cyl(paint, r * 0.62f, w * 1.1f, r * 0.12f, 18);
  mb_xform(paint, f, 1, 1, 1, PI_F * 0.5f, 0, 0, 0, 0, -w * 0.55f);
  col(trim, 0xf2c45a);
  f = mb_cyl(trim, r * 0.22f, w * 1.3f, r * 0.08f, 12);
  mb_xform(trim, f, 1, 1, 1, PI_F * 0.5f, 0, 0, 0, 0, -w * 0.65f);
}
static void build_train(toy_kind *k) {
  mb p, t;
  mb_init(&p), mb_init(&t);
  /* the body: a chassis plate, the boiler, the cab with a roof, a buffer beam; trim: gold bands, the smokebox door, windows */
  mb_color(&p, 1, 1, 1);
  box(&p, 0, 0.09f, 0, 0.25f, 0.03f, 0.11f, 0.4f);
  cylx(&p, 0.06f, 0.21f, 0, 0.1f, 0.3f, 24);
  box(&p, -0.15f, 0.25f, 0, 0.075f, 0.13f, 0.105f, 0.2f);
  col(&t, 0x2a1f1a);
  box(&p, -0.15f, 0.395f, 0, 0.1f, 0.018f, 0.125f, 0.5f);
  col(&t, 0xf2c45a);
  for (int i = 0; i < 3; i++) cylx(&t, -0.04f + 0.09f * (float)i, 0.21f, 0, 0.103f, 0.018f, 24);
  col(&t, 0x2a1f1a);
  cylx(&t, 0.215f, 0.21f, 0, 0.075f, 0.02f, 20);
  col(&t, 0xbfe3ff);
  box(&t, -0.15f, 0.29f, 0.104f, 0.045f, 0.045f, 0.006f, 0.4f);
  box(&t, -0.15f, 0.29f, -0.104f, 0.045f, 0.045f, 0.006f, 0.4f);
  col(&t, 0xd23a2a);
  box(&t, 0.255f, 0.08f, 0, 0.012f, 0.03f, 0.12f, 0.4f);
  part_set(&k->part[0], &p, &t, 0, 0, 0, 0, 0, 0, 0, 0);
  /* four wheels, then the chimney */
  static const float WX[4] = { 0.14f, -0.12f, 0.14f, -0.12f }, WZ[4] = { 0.125f, 0.125f, -0.125f, -0.125f };
  static const float TX[4] = { 0.2f, 0.26f, -0.24f, -0.1f }, TZ[4] = { 0.22f, -0.16f, 0.2f, -0.24f };
  for (int i = 0; i < 4; i++) {
    float r = i % 2 ? 0.07f : 0.085f;
    wheel(&p, &t, r, 0.04f);
    part_set(&k->part[1 + i], &p, &t, WX[i], r, WZ[i], 0, TX[i], TZ[i], 0.4f * (float)i, PI_F * 0.5f);
  }
  mb_color(&p, 1, 1, 1);
  const float ch[] = { 0, 0, 0.04f, 0, 0.035f, 0.07f, 0.04f, 0.1f, 0.065f, 0.15f, 0.06f, 0.17f, 0, 0.17f };
  int f = mb_lathe(&p, ch, 7, 18);
  (void)f;
  col(&t, 0xf2c45a);
  cyl(&t, 0, 0.14f, 0, 0.066f, 0.016f, 18);
  part_set(&k->part[5], &p, &t, 0.15f, 0.29f, 0, 0, -0.02f, 0.27f, 0, PI_F * 0.5f);
  /* the present: a long low box */
  k->box_h = 0.3f;
  box(&p, 0, 0.15f, 0, 0.3f, 0.15f, 0.17f, 0.08f);
  mb_uv_world(&p, 0, 1.6f);
  k->box = geo(&p);
}
static void build_teddy(toy_kind *k) {
  mb p, t;
  mb_init(&p), mb_init(&t);
  k->fur = true;
  /* the body sits; the head, the arms and the legs go on */
  mb_color(&p, 1, 1, 1);
  ball(&p, 0, 0.17f, 0, 0.12f, 0.15f, 0.11f, 22);
  col(&t, 0xf1dcc0);
  ball(&t, 0.075f, 0.16f, 0, 0.055f, 0.09f, 0.07f, 16);
  col(&t, 0xc8202a); /* a bow at the neck */
  ball(&t, 0.07f, 0.31f, 0.05f, 0.03f, 0.035f, 0.05f, 12);
  ball(&t, 0.07f, 0.31f, -0.05f, 0.03f, 0.035f, 0.05f, 12);
  ball(&t, 0.085f, 0.31f, 0, 0.025f, 0.025f, 0.025f, 10);
  part_set(&k->part[0], &p, &t, 0, 0, 0, 0, 0, 0, 0, 0);
  /* the head: round, ears, a muzzle, eyes and a nose */
  mb_color(&p, 1, 1, 1);
  ball(&p, 0, 0, 0, 0.1f, 0.095f, 0.1f, 22);
  ball(&p, -0.01f, 0.075f, 0.07f, 0.035f, 0.035f, 0.025f, 12);
  ball(&p, -0.01f, 0.075f, -0.07f, 0.035f, 0.035f, 0.025f, 12);
  col(&t, 0xf1dcc0);
  ball(&t, 0.075f, -0.02f, 0, 0.04f, 0.035f, 0.045f, 14);
  ball(&t, 0.005f, 0.075f, 0.072f, 0.02f, 0.02f, 0.012f, 10);
  ball(&t, 0.005f, 0.075f, -0.072f, 0.02f, 0.02f, 0.012f, 10);
  col(&t, 0x1a1214);
  ball(&t, 0.112f, -0.008f, 0, 0.015f, 0.012f, 0.018f, 10);
  ball(&t, 0.085f, 0.03f, 0.04f, 0.013f, 0.016f, 0.013f, 10);
  ball(&t, 0.085f, 0.03f, -0.04f, 0.013f, 0.016f, 0.013f, 10);
  part_set(&k->part[1], &p, &t, 0, 0.39f, 0, 0, 0.12f, 0.2f, 1.2f, 0.4f);
  /* arms and legs */
  for (int i = 0; i < 4; i++) {
    bool arm = i < 2;
    float side = i % 2 ? -1.0f : 1.0f;
    mb_color(&p, 1, 1, 1);
    if (arm) ball(&p, 0.03f, -0.04f, 0, 0.04f, 0.075f, 0.045f, 14);
    else ball(&p, 0.05f, 0, 0, 0.075f, 0.045f, 0.05f, 14);
    col(&t, 0xf1dcc0);
    if (!arm) ball(&t, 0.12f, 0, 0, 0.012f, 0.036f, 0.04f, 12);
    if (arm) part_set(&k->part[2 + i], &p, &t, 0.02f, 0.25f, side * 0.13f, 0, -0.2f + 0.12f * (float)i, side * 0.22f, 0.8f * side, PI_F * 0.5f);
    else part_set(&k->part[2 + i], &p, &t, 0.07f, 0.05f, side * 0.075f, 0, 0.22f - 0.12f * (float)(i - 2), side * -0.22f, 0.5f, 0);
  }
  k->box_h = 0.5f;
  mb_color(&p, 1, 1, 1);
  box(&p, 0, 0.25f, 0, 0.18f, 0.25f, 0.18f, 0.08f);
  mb_uv_world(&p, 0, 1.6f);
  k->box = geo(&p);
}
static void build_car(toy_kind *k) {
  mb p, t;
  mb_init(&p), mb_init(&t);
  /* a round little roadster: the body, the cabin, a bumper; trim: windows, lights, a grille */
  mb_color(&p, 1, 1, 1);
  box(&p, 0, 0.13f, 0, 0.25f, 0.065f, 0.12f, 0.6f);
  box(&p, -0.04f, 0.22f, 0, 0.12f, 0.06f, 0.105f, 0.7f);
  col(&t, 0xbfe3ff);
  box(&t, 0.03f, 0.225f, 0, 0.035f, 0.045f, 0.09f, 0.6f);
  box(&t, -0.05f, 0.225f, 0.104f, 0.06f, 0.04f, 0.006f, 0.5f);
  box(&t, -0.05f, 0.225f, -0.104f, 0.06f, 0.04f, 0.006f, 0.5f);
  col(&t, 0xfff2c0);
  ball(&t, 0.245f, 0.15f, 0.07f, 0.012f, 0.022f, 0.022f, 10);
  ball(&t, 0.245f, 0.15f, -0.07f, 0.012f, 0.022f, 0.022f, 10);
  col(&t, 0xd8d8d8);
  box(&t, 0.255f, 0.1f, 0, 0.014f, 0.018f, 0.11f, 0.5f);
  box(&t, -0.255f, 0.1f, 0, 0.014f, 0.018f, 0.11f, 0.5f);
  part_set(&k->part[0], &p, &t, 0, 0, 0, 0, 0, 0, 0, 0);
  static const float WX[4] = { 0.15f, -0.15f, 0.15f, -0.15f }, WZ[4] = { 0.12f, 0.12f, -0.12f, -0.12f };
  static const float TX[4] = { 0.24f, -0.26f, 0.2f, -0.2f }, TZ[4] = { 0.2f, 0.18f, -0.22f, -0.24f };
  for (int i = 0; i < 4; i++) {
    wheel(&p, &t, 0.07f, 0.045f);
    part_set(&k->part[1 + i], &p, &t, WX[i], 0.07f, WZ[i], 0, TX[i], TZ[i], 0.5f * (float)i, PI_F * 0.5f);
  }
  /* a spoiler on two posts */
  mb_color(&p, 1, 1, 1);
  box(&p, 0, 0.05f, 0, 0.03f, 0.008f, 0.11f, 0.5f);
  col(&t, 0x2a2a2e);
  box(&t, 0, 0.02f, 0.06f, 0.008f, 0.025f, 0.008f, 0.3f);
  box(&t, 0, 0.02f, -0.06f, 0.008f, 0.025f, 0.008f, 0.3f);
  part_set(&k->part[5], &p, &t, -0.22f, 0.19f, 0, 0, 0.0f, 0.27f, 0.3f, 0);
  k->box_h = 0.26f;
  mb_color(&p, 1, 1, 1);
  box(&p, 0, 0.13f, 0, 0.28f, 0.13f, 0.18f, 0.08f);
  mb_uv_world(&p, 0, 1.6f);
  k->box = geo(&p);
}
static void build_rocket(toy_kind *k) {
  mb p, t;
  mb_init(&p), mb_init(&t);
  /* standing up: a lathed body; trim: a window, gold bands, a nozzle */
  mb_color(&p, 1, 1, 1);
  const float body[] = { 0, 0.07f, 0.075f, 0.07f, 0.095f, 0.1f, 0.105f, 0.18f, 0.1f, 0.28f, 0.085f, 0.36f, 0.055f, 0.42f, 0, 0.45f };
  mb_lathe(&p, body, 8, 26);
  col(&t, 0x3a3a40);
  const float noz[] = { 0, 0.02f, 0.05f, 0.02f, 0.065f, 0.0f, 0.06f, 0.075f, 0, 0.075f };
  mb_lathe(&t, noz, 5, 18);
  col(&t, 0xf2c45a);
  { int f = mb_cyl(&t, 0.107f, 0.02f, 0.006f, 26); mb_xform(&t, f, 1, 1, 1, 0, 0, 0, 0, 0.17f, 0); }
  part_set(&k->part[0], &p, &t, 0, 0, 0, 0, 0, 0, 0, 0);
  /* three fins, a window, the nose cone */
  for (int i = 0; i < 3; i++) {
    float a = (float)i * 2 * PI_F / 3 + PI_F / 6;
    const float fin[] = { 0, 0, 0.09f, -0.02f, 0.1f, 0.06f, 0.0f, 0.15f };
    mb_color(&p, 1, 1, 1);
    int f = mb_extrude(&p, fin, 4, 0.022f, 0.006f);
    mb_xform(&p, f, 1, 1, 1, 0, -a, 0, cosf(a) * 0.085f, 0, -sinf(a) * 0.085f);
    part_set(&k->part[1 + i], &p, &t, 0, 0.05f, 0, 0, -0.2f + 0.14f * (float)i, 0.24f - 0.05f * (float)i, 0.5f, PI_F * 0.5f);
  }
  col(&t, 0xf2c45a);
  { int f = mb_cyl(&t, 0.045f, 0.02f, 0.008f, 20); mb_xform(&t, f, 1, 1, 1, 0, 0, -PI_F * 0.5f, 0, 0, 0); }
  col(&t, 0x9fd8ff);
  ball(&t, 0.018f, 0, 0, 0.012f, 0.036f, 0.036f, 14);
  part_set(&k->part[4], &p, &t, 0.095f, 0.27f, 0, 0, 0.22f, -0.22f, 0, 0);
  mb_color(&p, 1, 1, 1);
  const float nose[] = { 0, 0, 0.056f, 0, 0.05f, 0.03f, 0.03f, 0.07f, 0, 0.095f };
  mb_lathe(&p, nose, 5, 20);
  col(&t, 0xf2c45a);
  ball(&t, 0, 0.095f, 0, 0.015f, 0.015f, 0.015f, 10);
  part_set(&k->part[5], &p, &t, 0, 0.415f, 0, 0, 0.0f, -0.27f, 0, PI_F * 0.5f);
  k->box_h = 0.5f;
  mb_color(&p, 1, 1, 1);
  { int f = mb_cyl(&p, 0.17f, 0.5f, 0.03f, 32); (void)f; }
  mb_uv_world(&p, 0, 1.6f);
  k->box = geo(&p);
}
/* the present's ribbon (a band each way and a bow) for a box of half sizes (hx, h, hz) or a tube of radius hx */
static void build_ribbon(toy_kind *k, float hx, float h, float hz, bool tube_) {
  mb r;
  mb_init(&r);
  mb_color(&r, 1, 1, 1);
  if (tube_) {
    int f = mb_cyl(&r, hx + 0.006f, 0.05f, 0.01f, 32);
    mb_xform(&r, f, 1, 1, 1, 0, 0, 0, 0, h * 0.5f - 0.025f, 0);
    box(&r, 0, h + 0.003f, 0, hx * 0.98f, 0.006f, 0.025f, 0.5f);
  } else {
    box(&r, 0, h * 0.5f, 0, hx + 0.006f, h * 0.5f + 0.006f, 0.03f, 0.3f);
    box(&r, 0, h * 0.5f, 0, 0.03f, h * 0.5f + 0.006f, hz + 0.006f, 0.3f);
  }
  k->ribbon = geo(&r);
  /* a bow: two loops and two tails */
  mb_color(&r, 1, 1, 1);
  for (int s = -1; s <= 1; s += 2) {
    float pts[] = { 0, 0, 0, (float)s * 0.03f, 0.05f, 0.03f, (float)s * 0.08f, 0.06f, 0, (float)s * 0.05f, 0.03f, -0.03f, 0, 0.005f, 0 };
    float rad[5] = { 0.012f, 0.016f, 0.018f, 0.016f, 0.012f };
    int f = mb_tube(&r, pts, rad, 5, 10, true);
    mb_xform(&r, f, 1, 1, 1.6f, 0, 0, 0, 0, 0, 0);
    float tail[] = { 0, 0, 0, (float)s * 0.05f, -0.01f, 0.05f, (float)s * 0.07f, -0.02f, 0.09f };
    float tr[3] = { 0.01f, 0.01f, 0.006f };
    mb_tube(&r, tail, tr, 3, 8, true);
  }
  ball(&r, 0, 0.008f, 0, 0.022f, 0.02f, 0.022f, 12);
  k->bow = geo(&r);
}

/* ── the stations ── */
static t3_object *group(void) { return t3_group_new(); }

/* a counter: a painted cabinet (green or red, cream panels, brass knobs) under an oak top */
t3_object *model_counter(int seed) {
  t3_object *g = group();
  mb w, p, m;
  mb_init(&w), mb_init(&p), mb_init(&m);
  col(&w, 0xb57a45);
  box(&w, 0, TOP_COUNTER - 0.03f, 0, 0.5f, 0.03f, 0.5f, 0.3f);
  mb_uv_world(&w, 0, 1.3f);
  add(g, &w, MAT.wood, true);
  uint32_t body = seed % 2 ? 0x1f6b3a : 0x9e2420;
  col(&p, body);
  box(&p, 0, (TOP_COUNTER - 0.06f) * 0.5f + 0.04f, 0, 0.46f, (TOP_COUNTER - 0.06f) * 0.5f - 0.04f, 0.46f, 0.12f);
  col(&p, 0xefe2c4);
  box(&p, 0, 0.42f, 0.462f, 0.36f, 0.26f, 0.012f, 0.3f);
  col(&p, body);
  box(&p, 0, 0.42f, 0.47f, 0.3f, 0.2f, 0.012f, 0.3f);
  col(&p, 0x3a2416);
  box(&p, 0, 0.03f, 0, 0.44f, 0.03f, 0.44f, 0.2f);
  add(g, &p, MAT.paint, true);
  col(&m, 0xf2c45a);
  ball(&m, 0, 0.55f, 0.49f, 0.025f, 0.025f, 0.02f, 12);
  add(g, &m, MAT.brass, false);
  return g;
}

/* the hammer bench: a thick butcher block on turned legs, a vise, a jar of nails, a shelf with a tool box */
t3_object *model_bench(int seed) {
  (void)seed;
  t3_object *g = group();
  mb w, p, m;
  mb_init(&w), mb_init(&p), mb_init(&m);
  col(&w, 0xc89058);
  for (int i = 0; i < 6; i++) box(&w, -0.42f + 0.168f * (float)i, TOP_BENCH - 0.045f, 0, 0.082f, 0.045f, 0.49f, 0.25f);
  col(&w, 0x8a5a30);
  for (int i = 0; i < 4; i++) leg(&w, i % 2 ? 0.38f : -0.38f, i / 2 ? 0.38f : -0.38f, TOP_BENCH - 0.09f, 0.045f);
  col(&w, 0xa06a38);
  box(&w, 0, 0.2f, 0, 0.4f, 0.02f, 0.4f, 0.3f);
  mb_uv_world(&w, 0, 1.4f);
  add(g, &w, MAT.wood, true);
  /* the tool box on the shelf: red, a handle */
  col(&p, 0xb02a22);
  box(&p, 0.1f, 0.3f, 0.05f, 0.18f, 0.08f, 0.1f, 0.2f);
  col(&p, 0x2a2a2e);
  box(&p, 0.1f, 0.4f, 0.05f, 0.1f, 0.012f, 0.015f, 0.5f);
  add(g, &p, MAT.paint, true);
  /* the vise on the front right corner, a jar of nails at the back */
  col(&m, 0x6f8fb0);
  box(&m, 0.33f, TOP_BENCH + 0.04f, 0.42f, 0.07f, 0.04f, 0.04f, 0.3f);
  box(&m, 0.33f, TOP_BENCH + 0.04f, 0.49f, 0.07f, 0.04f, 0.015f, 0.3f);
  col(&m, 0xc0c4c8);
  cylz(&m, 0.33f, TOP_BENCH + 0.03f, 0.58f, 0.012f, 0.1f, 10);
  cylx(&m, 0.33f, TOP_BENCH + 0.03f, 0.63f, 0.01f, 0.14f, 8);
  col(&m, 0xb8b8b8);
  for (int i = 0; i < 9; i++) {
    float a = (float)i * 2.3f, r = 0.025f * (float)(i % 3) / 2.0f;
    box(&m, -0.36f + cosf(a) * r, TOP_BENCH + 0.07f, -0.36f + sinf(a) * r, 0.004f, 0.03f, 0.004f, 0.3f);
  }
  add(g, &m, MAT.metal, true);
  mb_color(&p, 0.75f, 0.85f, 0.9f);
  cyl(&p, -0.36f, TOP_BENCH, -0.36f, 0.05f, 0.1f, 16);
  add(g, &p, MAT.glass, false);
  return g;
}

/* the wrap table: a cloth-covered table, a roll of paper on a spindle at the back, ribbon spools and a tape roll */
t3_object *model_wrap(int seed) {
  t3_object *g = group();
  mb w, c, p, m;
  mb_init(&w), mb_init(&c), mb_init(&p), mb_init(&m);
  col(&w, 0x9a6238);
  for (int i = 0; i < 4; i++) leg(&w, i % 2 ? 0.4f : -0.4f, i / 2 ? 0.4f : -0.4f, TOP_WRAP - 0.05f, 0.035f);
  mb_uv_world(&w, 0, 1.4f);
  add(g, &w, MAT.wood, true);
  /* the cloth: a white top with a red hem hanging down the sides */
  col(&c, 0xf4efe6);
  box(&c, 0, TOP_WRAP - 0.025f, 0, 0.5f, 0.025f, 0.5f, 0.4f);
  col(&c, seed % 2 ? 0x1d7a3e : 0xb8232c);
  box(&c, 0, TOP_WRAP - 0.09f, 0.5f, 0.5f, 0.06f, 0.012f, 0.3f);
  box(&c, 0.5f, TOP_WRAP - 0.09f, 0, 0.012f, 0.06f, 0.5f, 0.3f);
  box(&c, -0.5f, TOP_WRAP - 0.09f, 0, 0.012f, 0.06f, 0.5f, 0.3f);
  add(g, &c, MAT.cloth, true);
  /* the roll of paper on its spindle at the back, a sheet unrolled toward the front */
  col(&p, seed % 2 ? 0xc0262e : 0x1f7a44);
  cylx(&p, 0, TOP_WRAP + 0.08f, -0.38f, 0.07f, 0.8f, 24);
  add(g, &p, MAT.paint, true);
  col(&m, 0xf2c45a);
  cyl(&m, -0.44f, TOP_WRAP, -0.38f, 0.015f, 0.16f, 8);
  cyl(&m, 0.44f, TOP_WRAP, -0.38f, 0.015f, 0.16f, 8);
  /* ribbon spools: gold, white, green */
  static const uint32_t SP[3] = { 0xf2c45a, 0xf4f4f4, 0x2a9a4a };
  for (int i = 0; i < 3; i++) {
    col(&m, SP[i]);
    int f = mb_cyl(&m, 0.04f, 0.035f, 0.008f, 16);
    mb_xform(&m, f, 1, 1, 1, 0, 0, 0, 0.36f, TOP_WRAP + 0.035f * (float)i, 0.3f);
  }
  col(&m, 0xc8c8c8);
  int f = mb_cyl(&m, 0.035f, 0.03f, 0.006f, 16);
  mb_xform(&m, f, 1, 1, 1, PI_F * 0.5f, 0, 0, -0.36f, TOP_WRAP + 0.035f, 0.3f);
  add(g, &m, MAT.brass, false);
  return g;
}

/* a shelf against the wall: three boards of toys (blocks, a drum, a top, a ball, a teddy) */
t3_object *model_shelf(int seed) {
  t3_object *g = group();
  mb w, p;
  mb_init(&w), mb_init(&p);
  col(&w, 0x7a4a28);
  box(&w, -0.46f, 0.9f, 0, 0.035f, 0.9f, 0.4f, 0.3f);
  box(&w, 0.46f, 0.9f, 0, 0.035f, 0.9f, 0.4f, 0.3f);
  box(&w, 0, 0.9f, -0.38f, 0.46f, 0.9f, 0.02f, 0.3f);
  for (int i = 0; i < 4; i++) box(&w, 0, 0.06f + 0.55f * (float)i, 0, 0.46f, 0.025f, 0.4f, 0.3f);
  mb_uv_world(&w, 0, 1.4f);
  add(g, &w, MAT.wood, true);
  static const uint32_t C[6] = { 0xd23a2a, 0x2f6ff0, 0xffc21c, 0x2a9a4a, 0x8a3ac8, 0xf08a2a };
  for (int s = 0; s < 3; s++) {
    float y = 0.085f + 0.55f * (float)s;
    int k = (seed * 3 + s) % 4;
    if (k == 0) for (int i = 0; i < 3; i++) { col(&p, C[(seed + i + s) % 6]); boxr(&p, -0.22f + 0.2f * (float)i, y + 0.08f, 0.05f, 0.08f, 0.08f, 0.08f, 0.15f, 0, 0.3f * (float)i, 0); }
    if (k == 1) { col(&p, C[(seed + s) % 6]); cyl(&p, -0.15f, y, 0, 0.14f, 0.2f, 24); col(&p, 0xf4f0e8); cyl(&p, -0.15f, y + 0.2f, 0, 0.13f, 0.01f, 24); col(&p, C[(seed + s + 2) % 6]); ball(&p, 0.22f, y + 0.12f, 0.05f, 0.12f, 0.12f, 0.12f, 20); }
    if (k == 2) { col(&p, C[(seed + s + 1) % 6]); const float tp[] = { 0.005f, 0, 0.06f, 0.04f, 0.14f, 0.12f, 0.12f, 0.17f, 0.03f, 0.2f, 0.015f, 0.28f, 0, 0.29f }; int f = mb_lathe(&p, tp, 7, 22); mb_xform(&p, f, 1, 1, 1, 0, 0, 0, 0.1f, y, 0); col(&p, C[(seed + s + 3) % 6]); for (int i = 0; i < 2; i++) boxr(&p, -0.25f, y + 0.08f + 0.16f * (float)i, 0.05f, 0.08f, 0.08f, 0.08f, 0.15f, 0, 0.5f * (float)i, 0); }
    if (k == 3) { col(&p, 0xa0682c); ball(&p, 0, y + 0.13f, 0, 0.11f, 0.13f, 0.1f, 18); ball(&p, 0, y + 0.3f, 0, 0.09f, 0.085f, 0.09f, 18); ball(&p, 0, y + 0.37f, 0.06f, 0.03f, 0.03f, 0.02f, 10); ball(&p, 0, y + 0.37f, -0.06f, 0.03f, 0.03f, 0.02f, 10); col(&p, 0xc8202a); ball(&p, 0.06f, y + 0.22f, 0, 0.03f, 0.03f, 0.06f, 10); col(&p, C[(seed + s) % 6]); boxr(&p, 0.28f, y + 0.08f, 0.05f, 0.08f, 0.08f, 0.08f, 0.15f, 0, 0.4f, 0); }
  }
  add(g, &p, MAT.paint, true);
  return g;
}

/* a paint booth: an open cabinet on wheels (it rides the rail), its colour in a big splash on the hood and on the
 * pots, a turntable inside, a spray head over it */
t3_object *model_booth(int color) {
  t3_object *g = group();
  mb p, m, w;
  mb_init(&p), mb_init(&m), mb_init(&w);
  uint32_t c = PAINT_HEX[color] >> 8;
  /* the cabinet: cream sides and back, the colour on the hood and on the base */
  col(&p, 0xf2ead8);
  box(&p, -0.44f, 1.0f, -0.05f, 0.04f, 0.9f, 0.42f, 0.25f);
  box(&p, 0.44f, 1.0f, -0.05f, 0.04f, 0.9f, 0.42f, 0.25f);
  box(&p, 0, 1.0f, -0.44f, 0.44f, 0.9f, 0.03f, 0.25f);
  col(&p, c);
  box(&p, 0, 1.86f, 0, 0.5f, 0.1f, 0.48f, 0.3f);   /* the hood */
  box(&p, 0, 0.16f, -0.02f, 0.48f, 0.08f, 0.46f, 0.3f); /* the base */
  box(&p, 0, 1.0f, -0.405f, 0.36f, 0.62f, 0.01f, 0.2f); /* a panel of the colour on the back wall */
  /* a splash of the colour on the hood's front: a blob with drips */
  ball(&p, 0, 1.86f, 0.48f, 0.26f, 0.08f, 0.02f, 18);
  for (int i = 0; i < 4; i++) {
    float x = -0.2f + 0.13f * (float)i, h = 0.06f + 0.05f * (float)((i * 7) % 3);
    box(&p, x, 1.78f - h * 0.5f, 0.49f, 0.02f, h * 0.5f + 0.01f, 0.01f, 0.9f);
    ball(&p, x, 1.77f - h, 0.49f, 0.027f, 0.03f, 0.014f, 10);
  }
  col(&p, 0xf2ead8);
  /* the turntable: a cream disc on the base */
  cyl(&p, 0, 0.24f, 0, 0.32f, 0.04f, 32);
  add(g, &p, MAT.paint, true);
  /* chrome: the spray head on its arm, the wheels on the rail, the trim of the posts */
  col(&m, 0xc8ccd0);
  cyl(&m, 0, 1.4f, -0.15f, 0.03f, 0.36f, 12);
  ball(&m, 0, 1.4f, -0.12f, 0.07f, 0.05f, 0.07f, 14);
  boxr(&m, 0, 1.35f, -0.05f, 0.035f, 0.06f, 0.035f, 0.4f, -0.6f, 0, 0);
  col(&m, 0x3a3a40);
  for (int i = 0; i < 4; i++) cylz(&m, i % 2 ? 0.34f : -0.34f, 0.07f, i / 2 ? 0.3f : -0.3f, 0.06f, 0.06f, 16);
  add(g, &m, MAT.metal, true);
  /* pots of the colour on the base's corners */
  col(&w, c);
  for (int i = 0; i < 2; i++) {
    float x = i ? 0.33f : -0.33f;
    cyl(&w, x, 0.24f, 0.33f, 0.07f, 0.12f, 18);
  }
  add(g, &w, MAT.paint_pot[color], true);
  return g;
}

/* the paint shop's rail: two steel rails on wooden sleepers, along +x for ncells, one cell deep about z = 0 */
t3_object *model_rail(int ncells) {
  t3_object *g = group();
  mb w, m;
  mb_init(&w), mb_init(&m);
  col(&w, 0x6a4024);
  for (int i = 0; i < ncells * 3; i++) box(&w, ((float)i + 0.5f) / 3.0f, 0.02f, 0, 0.06f, 0.02f, 0.46f, 0.3f);
  mb_uv_world(&w, 0, 1.6f);
  add(g, &w, MAT.wood, true);
  col(&m, 0x8a9098);
  box(&m, (float)ncells * 0.5f, 0.05f, 0.3f, (float)ncells * 0.5f, 0.015f, 0.02f, 0.4f);
  box(&m, (float)ncells * 0.5f, 0.05f, -0.3f, (float)ncells * 0.5f, 0.015f, 0.02f, 0.4f);
  add(g, &m, MAT.metal, true);
  return g;
}

/* a belt run: a green steel frame on legs, lips along both sides, rollers at the ends, the rubber on top (its own
 * material: the chevrons scroll with the toys, v along the run). World placed. */
t3_object *model_belt(const sim *s, int bi, t3_material **belt_mat) {
  const belt *b = &s->b[bi];
  t3_object *g = group();
  mb f, r, m;
  mb_init(&f), mb_init(&r), mb_init(&m);
  float vrun = 0;
  for (int k = 0; k < b->n; k++) {
    float x = cell_x(b->cell[k]), z = cell_z(b->cell[k]);
    /* the way the belt runs through this cell */
    int a = k > 0 ? b->cell[k - 1] : b->cell[k], c = k < b->n - 1 ? b->cell[k + 1] : b->cell[k];
    float dx = cell_x(c) - cell_x(a), dz = cell_z(c) - cell_z(a);
    bool along_x = fabsf(dx) >= fabsf(dz);
    float sx = along_x ? 0.5f : 0.4f, sz = along_x ? 0.4f : 0.5f;
    /* the frame: a box under the rubber, side lips */
    col(&f, 0x2f6a4a);
    box(&f, x, TOP_BELT - 0.08f, z, sx, 0.07f, sz, 0.15f);
    col(&f, 0xf2c45a);
    if (along_x) box(&f, x, TOP_BELT + 0.03f, z + 0.43f, 0.5f, 0.035f, 0.03f, 0.4f), box(&f, x, TOP_BELT + 0.03f, z - 0.43f, 0.5f, 0.035f, 0.03f, 0.4f);
    else box(&f, x + 0.43f, TOP_BELT + 0.03f, z, 0.03f, 0.035f, 0.5f, 0.4f), box(&f, x - 0.43f, TOP_BELT + 0.03f, z, 0.03f, 0.035f, 0.5f, 0.4f);
    col(&f, 0x2f6a4a);
    for (int l = 0; l < 2; l++) {
      float lx = along_x ? x : x + (l ? 0.3f : -0.3f), lz = along_x ? z + (l ? 0.3f : -0.3f) : z;
      box(&f, lx, (TOP_BELT - 0.15f) * 0.5f, lz, 0.05f, (TOP_BELT - 0.15f) * 0.5f, 0.05f, 0.2f);
    }
    /* the rubber: a slab, v from where the run is */
    col(&r, 0xffffff);
    int first = r.nv;
    box(&r, x, TOP_BELT - 0.01f, z, along_x ? 0.5f : 0.38f, 0.012f, along_x ? 0.38f : 0.5f, 0.2f);
    for (int i = first; i < r.nv; i++) {
      float px = r.pos[i * 3] - x, pz = r.pos[i * 3 + 2] - z;
      float across = along_x ? pz : px, alongv = along_x ? px * (dx >= 0 ? 1 : -1) : pz * (dz >= 0 ? 1 : -1);
      r.uv[i * 2] = across / 0.76f + 0.5f, r.uv[i * 2 + 1] = vrun + alongv + 0.5f;
    }
    vrun += 1;
    /* a roller at each end of the run */
    col(&m, 0xb8bcc2);
    if (k == 0 || k == b->n - 1) {
      float ex = x + (k == 0 ? -1 : 1) * (along_x ? (dx >= 0 ? 0.48f : -0.48f) : 0), ez = z + (k == 0 ? -1 : 1) * (along_x ? 0 : (dz >= 0 ? 0.48f : -0.48f));
      if (along_x) cylz(&m, ex, TOP_BELT - 0.04f, ez, 0.05f, 0.8f, 16);
      else cylx(&m, ex, TOP_BELT - 0.04f, ez, 0.05f, 0.8f, 16);
    }
    /* bolts on the frame */
    for (int q = 0; q < 2; q++) {
      float bx = along_x ? x + (q ? 0.3f : -0.3f) : x + 0.41f, bz = along_x ? z + 0.41f : z + (q ? 0.3f : -0.3f);
      ball(&m, bx, TOP_BELT - 0.08f, bz, 0.015f, 0.015f, 0.015f, 8);
    }
  }
  mb_uv_world(&f, 0, 1.0f);
  add(g, &f, MAT.paint, true);
  add(g, &m, MAT.metal, true);
  t3_material *bm = t3_mesh_physical_material_new(0xffffff);
  bm->vertex_colors = true, bm->roughness = 0.82f;
  t3_texture *bt = tex(ws_tex_belt(), WS_BELT_TEX_W, WS_BELT_TEX_H, true); /* its own: its offset scrolls */
  t3_material_set_texture(bm, T3_MAP, bt);
  t3_release(bt);
  add(g, &r, bm, false);
  *belt_mat = bm;
  return g;
}

/* a chute: a candy-striped pipe from the ceiling curving down over the drop cell, a brass funnel mouth with a flap;
 * the bang box under it on the floor: a crate with a gear, a lever and a lamp */
t3_object *model_chute(float drop_x, float drop_z, float box_x, float box_z, t3_object **lamp, t3_object **flap) {
  t3_object *g = group();
  mb c, m, w, l;
  mb_init(&c), mb_init(&m), mb_init(&w), mb_init(&l);
  /* the pipe: from high up behind, down and over to the mouth above the drop cell */
  float back = -0.9f;
  float pts[] = { drop_x, 4.2f, drop_z + back, drop_x, 3.0f, drop_z + back, drop_x, 2.4f, drop_z + back * 0.6f, drop_x, 2.05f, drop_z + back * 0.15f, drop_x, 1.78f, drop_z };
  float rad[5] = { 0.17f, 0.17f, 0.17f, 0.17f, 0.17f };
  int f = mb_tube(&c, pts, rad, 5, 28, false);
  for (int i = f; i < c.nv; i++) c.uv[i * 2] *= 2, c.uv[i * 2 + 1] *= 5;
  mb_color(&c, 1, 1, 1);
  add(g, &c, MAT.candy, true);
  /* the funnel mouth and two bands */
  col(&m, 0xf2c45a);
  const float mouth[] = { 0.15f, 0, 0.25f, 0.0f, 0.26f, 0.03f, 0.2f, 0.1f, 0.18f, 0.22f };
  f = mb_lathe(&m, mouth, 5, 28);
  mb_xform(&m, f, 1, -1, 1, 0, 0, 0, drop_x, 1.78f, drop_z);
  f = mb_cyl(&m, 0.185f, 0.06f, 0.01f, 28);
  mb_xform(&m, f, 1, 1, 1, 0, 0, 0, drop_x, 2.3f, drop_z + back * 0.45f);
  add(g, &m, MAT.brass, true);
  /* the bang box: a crate, a big gear on its side, a lever on top */
  col(&w, 0xb07a44);
  box(&w, box_x, 0.4f, box_z, 0.44f, 0.4f, 0.44f, 0.08f);
  col(&w, 0x7a4a28);
  for (int i = 0; i < 3; i++) box(&w, box_x, 0.12f + 0.28f * (float)i, box_z + 0.445f, 0.42f, 0.035f, 0.01f, 0.3f);
  box(&w, box_x - 0.3f, 0.4f, box_z + 0.45f, 0.035f, 0.38f, 0.012f, 0.3f);
  mb_uv_world(&w, 0, 1.4f);
  add(g, &w, MAT.wood, true);
  col(&m, 0xc8a040);
  for (int t = 0; t < 10; t++) {
    float a = (float)t / 10 * 2 * PI_F;
    boxr(&m, box_x + 0.12f + cosf(a) * 0.15f, 0.45f + sinf(a) * 0.15f, box_z + 0.46f, 0.03f, 0.025f, 0.02f, 0.2f, 0, 0, a);
  }
  f = mb_cyl(&m, 0.15f, 0.03f, 0.01f, 24);
  mb_xform(&m, f, 1, 1, 1, PI_F * 0.5f, 0, 0, box_x + 0.12f, 0.45f, box_z + 0.45f);
  col(&m, 0x5a5a60);
  cyl(&m, box_x + 0.25f, 0.8f, box_z - 0.1f, 0.025f, 0.3f, 10);
  col(&m, 0xc8202a);
  ball(&m, box_x + 0.25f, 1.12f, box_z - 0.1f, 0.06f, 0.06f, 0.06f, 14);
  add(g, &m, MAT.metal, true);
  /* the lamp: a glass dome on the box (lit while the chute is jammed) */
  mb_color(&l, 1, 1, 1);
  ball(&l, box_x - 0.2f, 0.82f, box_z + 0.1f, 0.09f, 0.1f, 0.09f, 16);
  t3_object *lg = group();
  t3_material *lm = t3_mesh_standard_material_new(0xffffff);
  lm->color = (t3_color){ 0.9f, 0.25f, 0.1f }, lm->roughness = 0.2f, lm->emissive = (t3_color){ 1, 0.18f, 0.05f }, lm->emissive_intensity = 0.05f;
  lm->vertex_colors = true;
  add(lg, &l, lm, false);
  t3_release(lm);
  t3_object_add(g, lg);
  t3_release(lg);
  *lamp = lg;
  /* the flap at the mouth: a brass disc that swings open as a tray drops */
  t3_object *fg = group();
  col(&m, 0xd8b050);
  f = mb_cyl(&m, 0.15f, 0.02f, 0.006f, 24);
  mb_xform(&m, f, 1, 1, 1, 0, 0, 0, 0, -0.01f, 0.2f);
  add(fg, &m, MAT.brass, false);
  fg->position = (t3_vec3){ drop_x, 1.78f, drop_z - 0.2f };
  t3_object_add(g, fg);
  t3_release(fg);
  *flap = fg;
  return g;
}

/* Santa's sleigh: a red lacquered body with a curled front and gold scrollwork, a green velvet seat, gold runners that
 * curl up at the front. About its middle, running along z (the front toward -z), the open side toward -x. */
t3_object *model_sleigh(void) {
  t3_object *g = group();
  mb p, m, c;
  mb_init(&p), mb_init(&m), mb_init(&c);
  col(&p, 0xb3121c);
  /* the body: a floor, two side walls with a curled front, a back */
  box(&p, 0, 0.42f, 0, 0.62f, 0.05f, 1.6f, 0.3f);
  /* the sides: a low wall each side, higher at the back, a rounded top edge */
  for (int s = -1; s <= 1; s += 2) {
    float x = (float)s * 0.6f;
    box(&p, x, 0.74f, 0.1f, 0.05f, 0.32f, 1.5f, 0.4f);
    box(&p, x, 1.02f, 1.05f, 0.05f, 0.2f, 0.55f, 0.5f);
  }
  box(&p, 0, 0.84f, 1.55f, 0.62f, 0.42f, 0.05f, 0.3f);
  /* the prow: panels on an arc curling up and back over the front, like a wave */
  for (int k = 0; k < 9; k++) {
    float a0 = (float)k / 9 * 3.6f, a1 = (float)(k + 1) / 9 * 3.6f, am = (a0 + a1) * 0.5f;
    float r = 0.42f - 0.02f * (float)k;
    float cy = 0.85f, cz = -1.38f;
    float y = cy - cosf(am) * r, z = cz - sinf(am) * r;
    boxr(&p, 0, y, z, 0.64f, 0.05f, r * (a1 - a0) * 0.55f + 0.01f, 0.4f, -am, 0, 0);
  }
  box(&p, 0, 0.64f, -1.4f, 0.64f, 0.22f, 0.05f, 0.3f);
  add(g, &p, MAT.paint, true);
  /* the seat: green velvet cushions at the back */
  col(&c, 0x1d6a3a);
  box(&c, 0, 0.58f, 1.2f, 0.55f, 0.12f, 0.28f, 0.5f);
  box(&c, 0, 0.92f, 1.42f, 0.55f, 0.28f, 0.08f, 0.5f);
  add(g, &c, MAT.cloth, true);
  /* gold: the runners (tubes curling up at the front), the struts, the scrollwork along the sides' tops */
  col(&m, 0xf2c45a);
  for (int s = -1; s <= 1; s += 2) {
    float x = (float)s * 0.5f;
    float run[] = { x, 0.06f, 1.75f, x, 0.04f, 1.2f, x, 0.04f, -1.3f, x, 0.08f, -1.75f, x, 0.3f, -2.05f, x, 0.62f, -2.1f, x, 0.75f, -1.95f, x, 0.66f, -1.82f };
    tube(&m, run, 8, 0.045f, 12);
    for (int k = 0; k < 3; k++) cyl(&m, x, 0.05f, -1.0f + 1.0f * (float)k, 0.03f, 0.38f, 10);
    float top[] = { (float)s * 0.66f, 1.16f, -0.5f, (float)s * 0.66f, 1.16f, 0.6f, (float)s * 0.66f, 1.16f, 1.3f };
    tube(&m, top, 3, 0.03f, 10);
    for (int k = 0; k < 5; k++) {
      float z = -0.9f + 0.45f * (float)k;
      float sc[] = { (float)s * 0.665f, 1.05f, z - 0.1f, (float)s * 0.67f, 0.92f, z, (float)s * 0.665f, 1.05f, z + 0.1f };
      tube(&m, sc, 3, 0.018f, 8);
      ball(&m, (float)s * 0.67f, 0.9f, z, 0.03f, 0.03f, 0.03f, 10);
    }
  }
  add(g, &m, MAT.brass, true);
  return g;
}

/* the loading dock in front of the sleigh: oak planks on a low frame, a candy-cane post at each end */
t3_object *model_dock(int ncells) {
  t3_object *g = group();
  mb w, c;
  mb_init(&w), mb_init(&c);
  col(&w, 0xb88550);
  float len = (float)ncells;
  for (int i = 0; i < 6; i++) box(&w, -0.4f + 0.16f * (float)i, 0.2f, len * 0.5f, 0.075f, 0.03f, len * 0.5f - 0.02f, 0.25f);
  col(&w, 0x6a4024);
  box(&w, 0, 0.09f, len * 0.5f, 0.48f, 0.09f, len * 0.5f, 0.2f);
  mb_uv_world(&w, 0, 1.4f);
  add(g, &w, MAT.wood, true);
  mb_color(&c, 1, 1, 1);
  for (int e = 0; e < 2; e++) {
    float z = e ? len - 0.12f : 0.12f;
    float cane[] = { -0.4f, 0.0f, z, -0.4f, 0.9f, z, -0.4f, 1.05f, z + (e ? 0.06f : -0.06f), -0.4f, 1.0f, z + (e ? 0.15f : -0.15f) };
    float rr[4] = { 0.05f, 0.05f, 0.05f, 0.05f };
    int f = mb_tube(&c, cane, rr, 4, 16, true);
    for (int i = f; i < c.nv; i++) c.uv[i * 2 + 1] *= 4;
  }
  add(g, &c, MAT.candy, true);
  return g;
}

/* a reindeer standing in the snow outside the door: brown felt-smooth body, cream belly, antlers, a red harness and a
 * bell. Built of rounded parts, facing -z. */
t3_object *model_reindeer(void) {
  t3_object *g = group();
  mb b, h, m;
  mb_init(&b), mb_init(&h), mb_init(&m);
  col(&b, 0x7a4a28);
  ball(&b, 0, 1.0f, 0, 0.28f, 0.3f, 0.55f, 24);           /* the body */
  for (int i = 0; i < 4; i++) {                           /* legs */
    float x = i % 2 ? 0.16f : -0.16f, z = i / 2 ? 0.36f : -0.36f;
    float lp[] = { x, 0.95f, z, x, 0.55f, z + 0.02f, x, 0.08f, z };
    float lr[3] = { 0.075f, 0.055f, 0.045f };
    mb_tube(&b, lp, lr, 3, 12, true);
  }
  float neck[] = { 0, 1.1f, -0.4f, 0, 1.4f, -0.6f, 0, 1.6f, -0.68f };
  float nr[3] = { 0.16f, 0.12f, 0.1f };
  mb_tube(&b, neck, nr, 3, 16, true);
  ball(&b, 0, 1.65f, -0.76f, 0.13f, 0.13f, 0.18f, 20);    /* the head */
  ball(&b, 0, 1.62f, -0.9f, 0.08f, 0.08f, 0.09f, 16);     /* the muzzle */
  for (int s = -1; s <= 1; s += 2) ball(&b, (float)s * 0.13f, 1.78f, -0.7f, 0.04f, 0.08f, 0.025f, 12); /* ears */
  ball(&b, 0, 1.08f, 0.55f, 0.06f, 0.1f, 0.05f, 12);      /* the tail */
  add(g, &b, MAT.cloth, true);
  col(&h, 0xf1dcc0);
  ball(&h, 0, 0.86f, 0, 0.2f, 0.12f, 0.42f, 18);          /* the belly */
  col(&h, 0x2a1a14);
  for (int i = 0; i < 4; i++) ball(&h, i % 2 ? 0.16f : -0.16f, 0.07f, i / 2 ? 0.36f : -0.36f, 0.055f, 0.06f, 0.06f, 10); /* hooves */
  ball(&h, 0.07f, 1.7f, -0.86f, 0.018f, 0.022f, 0.018f, 8);
  ball(&h, -0.07f, 1.7f, -0.86f, 0.018f, 0.022f, 0.018f, 8);
  col(&h, 0xc8202a);
  ball(&h, 0, 1.63f, -0.99f, 0.04f, 0.04f, 0.04f, 12);    /* a red nose, for luck */
  add(g, &h, MAT.paint, true);
  /* antlers: branching tubes */
  col(&m, 0xd8c8a8);
  for (int s = -1; s <= 1; s += 2) {
    float a[] = { (float)s * 0.06f, 1.75f, -0.72f, (float)s * 0.16f, 1.95f, -0.7f, (float)s * 0.22f, 2.12f, -0.62f };
    float ar[3] = { 0.025f, 0.02f, 0.012f };
    mb_tube(&m, a, ar, 3, 8, true);
    float t1[] = { (float)s * 0.15f, 1.93f, -0.7f, (float)s * 0.12f, 2.05f, -0.82f };
    float tr[2] = { 0.016f, 0.01f };
    mb_tube(&m, t1, tr, 2, 8, true);
    float t2[] = { (float)s * 0.2f, 2.06f, -0.64f, (float)s * 0.3f, 2.14f, -0.7f };
    mb_tube(&m, t2, tr, 2, 8, true);
  }
  add(g, &m, MAT.paint, true);
  /* the harness: a red collar with a gold bell */
  col(&h, 0xa8121c);
  float col_[] = { 0, 1.35f, -0.48f, 0.13f, 1.3f, -0.55f, 0, 1.25f, -0.62f, -0.13f, 1.3f, -0.55f, 0, 1.35f, -0.48f };
  float cr[5] = { 0.035f, 0.035f, 0.035f, 0.035f, 0.035f };
  mb_tube(&h, col_, cr, 5, 10, false);
  add(g, &h, MAT.cloth, true);
  col(&m, 0xf2c45a);
  ball(&m, 0, 1.18f, -0.62f, 0.05f, 0.05f, 0.05f, 14);
  add(g, &m, MAT.brass, true);
  return g;
}

/* the hammer an elf works with: a turned handle and a steel head (about the grip, the head toward +y) */
t3_object *model_hammer(void) {
  t3_object *g = group();
  mb w, m;
  mb_init(&w), mb_init(&m);
  col(&w, 0xb07840);
  const float h[] = { 0, -0.04f, 0.016f, -0.04f, 0.02f, -0.02f, 0.016f, 0.1f, 0.013f, 0.2f, 0, 0.2f };
  mb_lathe(&w, h, 6, 10);
  add(g, &w, MAT.wood, true);
  col(&m, 0x6a7078);
  cylx(&m, 0, 0.21f, 0, 0.032f, 0.15f, 14);
  add(g, &m, MAT.metal, true);
  return g;
}

/* a paper lantern hanging from the beams, lit from inside (a warm glow) */
t3_object *model_lantern(void) {
  t3_object *g = group();
  mb p, m;
  mb_init(&p), mb_init(&m);
  const float P[] = { 0.06f, 0, 0.14f, 0.03f, 0.18f, 0.1f, 0.19f, 0.18f, 0.18f, 0.26f, 0.14f, 0.33f, 0.06f, 0.36f };
  mb_color(&p, 1, 1, 1);
  mb_lathe(&p, P, 7, 24);
  add(g, &p, MAT.glow_warm, false);
  col(&m, 0xf2c45a);
  cyl(&m, 0, -0.03f, 0, 0.07f, 0.04f, 16);
  cyl(&m, 0, 0.35f, 0, 0.07f, 0.04f, 16);
  cyl(&m, 0, 0.39f, 0, 0.008f, 3.0f, 6);
  add(g, &m, MAT.brass, false);
  return g;
}

/* a person's ring on the floor round their elf, in the seat's colour */
t3_object *model_seat_ring(int seat) {
  t3_object *g = group();
  t3_geometry *rg = t3_ring_geometry_new(0.34f, 0.45f, 48, 1);
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ SEAT_LIN[seat][0], SEAT_LIN[seat][1], SEAT_LIN[seat][2] };
  m->emissive = m->color, m->emissive_intensity = 0.6f, m->roughness = 0.5f;
  m->transparent = true, m->opacity = 0.92f, m->depth_write = false;
  t3_mesh *mesh = t3_mesh_new(rg, m);
  mesh->base.rotation.x = -PI_F * 0.5f;
  t3_object_rotation_changed(&mesh->base);
  mesh->base.position.y = 0.012f;
  mesh->base.cast_shadow = false;
  t3_object_add(g, &mesh->base);
  t3_release(mesh), t3_release(rg), t3_release(m);
  /* a white rim round it: it reads on any rug */
  t3_geometry *wg = t3_ring_geometry_new(0.45f, 0.51f, 48, 1);
  t3_material *wm = t3_mesh_standard_material_new(0xffffff);
  wm->color = (t3_color){ 1, 1, 1 }, wm->emissive = wm->color, wm->emissive_intensity = 0.5f, wm->roughness = 0.5f;
  wm->transparent = true, wm->opacity = 0.92f, wm->depth_write = false;
  t3_mesh *wmesh = t3_mesh_new(wg, wm);
  wmesh->base.rotation.x = -PI_F * 0.5f, wmesh->base.position.y = 0.012f, wmesh->base.cast_shadow = false;
  t3_object_rotation_changed(&wmesh->base);
  t3_object_add(g, &wmesh->base);
  t3_release(wmesh), t3_release(wg), t3_release(wm);
  return g;
}

/* the cue arrow over where a person's toy goes next: a fat arrow pointing down, the seat's colour with a gold rim */
t3_object *model_arrow(int seat) {
  t3_object *g = group();
  mb a;
  mb_init(&a);
  mb_color(&a, 1, 1, 1);
  const float shape[] = { 0, -0.2f, 0.2f, 0.02f, 0.08f, 0.02f, 0.08f, 0.22f, -0.08f, 0.22f, -0.08f, 0.02f, -0.2f, 0.02f };
  /* the outline is concave at the shoulders: extrude as a fan about its middle works for this star-shaped outline */
  int f = mb_extrude(&a, shape, 7, 0.08f, 0.02f);
  mb_xform(&a, f, 2.3f, 2.3f, 1.5f, 0, 0, 0, 0, 0.2f, 0); /* big: a child finds it across the room */
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = (t3_color){ SEAT_LIN[seat][0], SEAT_LIN[seat][1], SEAT_LIN[seat][2] };
  m->emissive = m->color, m->emissive_intensity = 0.55f, m->roughness = 0.35f, m->clearcoat = 0.6f, m->vertex_colors = true;
  add(g, &a, m, false);
  t3_release(m);
  return g;
}

void models_init(void) {
  static bool ready;
  if (ready) return;
  ready = true;
  MAT.grain = tex(ws_tex_grain(), WS_GRAIN_TEX, WS_GRAIN_TEX, true);
  MAT.paper = tex(ws_tex_paper(), WS_PAPER_TEX, WS_PAPER_TEX, true);
  MAT.candy_tex = tex(bw_tex_candy(), BW_CANDY_TEX, BW_CANDY_TEX, true);
  MAT.wood = phys(0.62f, 0);
  t3_material_set_texture(MAT.wood, T3_MAP, MAT.grain);
  MAT.wood->clearcoat = 0.15f, MAT.wood->clearcoat_roughness = 0.5f;
  MAT.paint = phys(0.42f, 0);
  MAT.paint->clearcoat = 0.35f, MAT.paint->clearcoat_roughness = 0.35f;
  MAT.metal = phys(0.32f, 0.85f);
  MAT.brass = phys(0.28f, 1.0f);
  MAT.rubber = phys(0.9f, 0);
  MAT.cloth = phys(0.95f, 0);
  MAT.cloth->sheen = 0.6f, MAT.cloth->sheen_roughness = 0.5f, MAT.cloth->sheen_color = (t3_color){ 0.6f, 0.6f, 0.6f };
  MAT.glass = phys(0.08f, 0);
  MAT.glass->transparent = true, MAT.glass->opacity = 0.45f, MAT.glass->depth_write = false;
  MAT.glow_warm = phys(0.5f, 0);
  MAT.glow_warm->color = (t3_color){ 1, 0.55f, 0.25f };
  MAT.glow_warm->emissive = (t3_color){ 1, 0.5f, 0.18f }, MAT.glow_warm->emissive_intensity = 2.2f;
  MAT.candy = phys(0.35f, 0);
  t3_material_set_texture(MAT.candy, T3_MAP, MAT.candy_tex);
  MAT.candy->clearcoat = 0.6f, MAT.candy->clearcoat_roughness = 0.15f;
  MAT.trim = phys(0.4f, 0);
  MAT.trim->clearcoat = 0.4f, MAT.trim->clearcoat_roughness = 0.3f;
  MAT.fur_trim = phys(0.9f, 0);
  MAT.fur_trim->sheen = 0.6f, MAT.fur_trim->sheen_roughness = 0.5f, MAT.fur_trim->sheen_color = (t3_color){ 0.8f, 0.75f, 0.7f };
  MAT.ribbon = t3_mesh_physical_material_new(0xffffff);
  MAT.ribbon->vertex_colors = true, MAT.ribbon->color = (t3_color){ 0.98f, 0.95f, 0.88f }, MAT.ribbon->roughness = 0.3f;
  MAT.ribbon->sheen = 0.8f, MAT.ribbon->sheen_roughness = 0.25f, MAT.ribbon->sheen_color = (t3_color){ 1, 0.9f, 0.6f };
  for (int c = 0; c < COL_N; c++) {
    MAT.paint_pot[c] = phys(0.2f, 0);
    MAT.paint_pot[c]->clearcoat = 0.9f, MAT.paint_pot[c]->clearcoat_roughness = 0.05f;
  }
  build_train(&TOYS[TOY_TRAIN]);
  build_teddy(&TOYS[TOY_TEDDY]);
  build_car(&TOYS[TOY_CAR]);
  build_rocket(&TOYS[TOY_ROCKET]);
  build_ribbon(&TOYS[TOY_TRAIN], 0.3f, 0.3f, 0.17f, false);
  build_ribbon(&TOYS[TOY_TEDDY], 0.18f, 0.5f, 0.18f, false);
  build_ribbon(&TOYS[TOY_CAR], 0.28f, 0.26f, 0.18f, false);
  build_ribbon(&TOYS[TOY_ROCKET], 0.17f, 0.5f, 0.17f, true);
  /* the tray loose parts sit in: a shallow wooden crate */
  mb t;
  mb_init(&t);
  col(&t, 0xc8925a);
  box(&t, 0, 0.012f, 0, 0.34f, 0.012f, 0.3f, 0.3f);
  box(&t, 0, 0.05f, 0.29f, 0.34f, 0.05f, 0.012f, 0.3f);
  box(&t, 0, 0.05f, -0.29f, 0.34f, 0.05f, 0.012f, 0.3f);
  box(&t, 0.33f, 0.05f, 0, 0.012f, 0.05f, 0.3f, 0.3f);
  box(&t, -0.33f, 0.05f, 0, 0.012f, 0.05f, 0.3f, 0.3f);
  mb_uv_world(&t, 0, 2);
  TRAY_GEO = geo(&t);
}
