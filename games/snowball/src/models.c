/* snowball: the game's models, built from code with the mesh builder (mesh.c). Nothing here is a bare primitive:
 * snow is lumpy and packed (a ball pushed about by smooth noise, bluer in its dents), the carrot is lathed with
 * ridges and a bend, twigs are swept tubes with forks, hats and scarves are knitted (a generated knit texture and
 * a soft cloth sheen, matte), bricks and gifts are rounded boxes, the star a bevelled extrusion.
 *
 * Every model faces +z, stands on y = 0 and is in metres. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/resource.h"
#include "cartwheel/surface.h"
#include "mesh.h"
#include "world.h"

#define PI_F 3.14159265f

const float SEAT_LIN[MAXP][3] = { { 0.80f, 0.045f, 0.035f }, { 0.03f, 0.18f, 0.85f }, { 0.04f, 0.50f, 0.07f }, { 1.0f, 0.74f, 0.04f } };
const uint32_t SEAT_HEX[MAXP] = { 0xe8352aff, 0x2f74f0ff, 0x35b84aff, 0xf7c21cff };
const char *const SEAT_NAME[MAXP] = { "Red", "Blue", "Green", "Gold" };

static const float SNOW_SHADE[3] = { 0.62f, 0.74f, 0.98f };

static struct {
  bool ready;
  t3_texture *knit_n, *knit_c, *snow_n, *snow_c, *ice_c, *ice_n, *bark;
  t3_material *coal, *glint, *blush, *carrot, *twig, *white_knit, *gold, *ice_glass, *sparkle, *wood, *red_paint, *glass_warm, *metal_dark;
  t3_material *snow_shared, *ground, *ice, *bulb[5], *ribbon[5], *paper[5], *wire, *brick_snow;
} M;

/* ── materials ── */

/* a see-through material (the shield's ice, the rebuild's glow): standard, no vertex colours */
static t3_material *clear_mat(float r, float g, float b, float rough) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->roughness = rough;
  m->transparent = true;
  m->depth_write = false;
  return m;
}

static t3_material *phys(float r, float g, float b, float rough) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->roughness = rough;
  m->metalness = 0;
  m->vertex_colors = true;
  return m;
}

/* knit: columns of V stitches; a normal map and a soft shade between the stitches */
static void make_knit(void) {
  enum { S = 64 };
  static uint8_t nrm[S * S * 4], col[S * S * 4];
  float h[S * S];
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      /* 8 x 8 texel stitches: two slanted lobes meeting in a V */
      float u = (float)(x % 8) / 8.0f - 0.5f, v = (float)(y % 8) / 8.0f;
      float best = 0;
      for (int side = -1; side <= 1; side += 2) {
        float cx = 0.25f * (float)side, a = 0.6f * (float)side;
        float dx = u - cx, dy = v - 0.5f;
        float rx = dx * cosf(a) - dy * sinf(a), ry = dx * sinf(a) + dy * cosf(a);
        float d = (rx * rx) / (0.2f * 0.2f) + (ry * ry) / (0.42f * 0.42f);
        float lobe = d < 1 ? sqrtf(1 - d) : 0;
        if (lobe > best) best = lobe;
      }
      h[y * S + x] = best;
    }
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      float dx = h[y * S + (x + 1) % S] - h[y * S + (x + S - 1) % S], dy = h[((y + 1) % S) * S + x] - h[((y + S - 1) % S) * S + x];
      float nx = -dx * 1.6f, ny = -dy * 1.6f, nz = 1, l = sqrtf(nx * nx + ny * ny + nz * nz);
      uint8_t *p = &nrm[(y * S + x) * 4];
      p[0] = (uint8_t)(127.5f + nx / l * 127), p[1] = (uint8_t)(127.5f + ny / l * 127), p[2] = (uint8_t)(127.5f + nz / l * 127), p[3] = 255;
      float c = 0.72f + 0.28f * h[y * S + x];
      uint8_t *q = &col[(y * S + x) * 4];
      q[0] = q[1] = q[2] = (uint8_t)(c * 255), q[3] = 255;
    }
  M.knit_n = t3_texture_new(S, S, nrm);
  M.knit_c = t3_texture_new(S, S, col);
  M.knit_c->color_space = T3_SRGB_COLOR_SPACE;
  for (int k = 0; k < 2; k++) {
    t3_texture *t = k ? M.knit_c : M.knit_n;
    t->wrap_s = t->wrap_t = T3_REPEAT;
    t->flip_y = false;
    t->anisotropy = 4;
  }
}

static t3_texture *load_tex(const char *path, bool srgb, float repeat) {
  cw_res_texture_set_srgb(path, srgb);
  cw_res r = cw_res_load(path, CW_RES_TEXTURE);
  t3_texture *t = cw_res_texture(r);
  if (!t) CW_FATAL("snowball: no texture %s", path);
  t3_retain(t);
  t->wrap_s = t->wrap_t = T3_REPEAT;
  t->repeat = (t3_vec2){ repeat, repeat };
  t->anisotropy = 8;
  return t;
}

static t3_material *knit_mat(const float c[3]) {
  t3_material *m = phys(c[0], c[1], c[2], 0.96f);
  t3_material_set_texture(m, T3_MAP, M.knit_c);
  t3_material_set_texture(m, T3_NORMAL_MAP, M.knit_n);
  m->normal_scale = (t3_vec2){ 0.9f, 0.9f };
  m->sheen = 0.8f;
  m->sheen_roughness = 0.6f;
  m->sheen_color = (t3_color){ 0.45f + c[0] * 0.5f, 0.45f + c[1] * 0.5f, 0.45f + c[2] * 0.5f };
  return m;
}

static t3_material *snow_mat(void) {
  t3_material *m = phys(1, 1, 1, 0.82f);
  t3_material_set_texture(m, T3_NORMAL_MAP, M.snow_n);
  m->normal_scale = (t3_vec2){ 0.6f, 0.6f };
  m->sheen = 0.5f;
  m->sheen_roughness = 0.5f;
  m->sheen_color = (t3_color){ 0.75f, 0.85f, 1.0f };
  m->emissive = (t3_color){ 0, 0, 0 };
  if (!cw_surface_apply(m, "sparkle")) CW_FATAL("snowball: the sparkle surface did not apply");
  return m;
}

void models_init(void) {
  if (M.ready) return;
  M.ready = true;
  make_knit();
  M.snow_n = load_tex("textures/snow_normal.png", false, 2);
  M.snow_c = load_tex("textures/snow_albedo.png", true, 1);
  M.ice_c = load_tex("textures/ice_albedo.png", true, 1);
  M.ice_n = load_tex("textures/ice_normal.png", false, 1);
  M.coal = phys(0.025f, 0.024f, 0.028f, 0.45f);
  M.coal->clearcoat = 0.3f;
  M.glint = phys(1, 1, 1, 0.3f);
  M.glint->emissive = (t3_color){ 1, 1, 1 };
  M.glint->emissive_intensity = 1.2f;
  M.blush = phys(1.0f, 0.42f, 0.48f, 0.85f);
  M.carrot = phys(0.95f, 0.26f, 0.025f, 0.55f);
  M.twig = phys(0.20f, 0.10f, 0.045f, 0.9f);
  M.white_knit = knit_mat((const float[3]){ 0.92f, 0.92f, 0.9f });
  M.gold = phys(1.0f, 0.68f, 0.18f, 0.22f);
  M.gold->metalness = 1;
  M.gold->emissive = (t3_color){ 0.5f, 0.3f, 0.02f };
  M.gold->emissive_intensity = 0.6f;
  M.ice_glass = clear_mat(0.6f, 0.85f, 1.0f, 0.05f);
  M.ice_glass->transparent = true;
  M.ice_glass->opacity = 0.55f;
  M.ice_glass->emissive = (t3_color){ 0.2f, 0.45f, 0.7f };
  M.ice_glass->emissive_intensity = 0.8f;
  M.ice_glass->depth_write = false;
  M.sparkle = clear_mat(1, 1, 1, 0.3f);
  M.sparkle->transparent = true;
  M.sparkle->opacity = 0.0f;
  M.sparkle->emissive = (t3_color){ 0.8f, 0.9f, 1.0f };
  M.sparkle->emissive_intensity = 1.5f;
  M.sparkle->depth_write = false;
  M.wood = phys(0.42f, 0.22f, 0.1f, 0.85f);
  M.red_paint = phys(0.7f, 0.05f, 0.04f, 0.45f);
  M.red_paint->clearcoat = 0.4f;
  M.glass_warm = phys(1.0f, 0.75f, 0.35f, 0.3f);
  M.glass_warm->emissive = (t3_color){ 1.0f, 0.62f, 0.25f };
  M.glass_warm->emissive_intensity = 2.2f;
  M.metal_dark = phys(0.08f, 0.09f, 0.1f, 0.4f);
  M.metal_dark->metalness = 0.8f;
  M.snow_shared = snow_mat();
  M.brick_snow = snow_mat();
  M.ground = phys(1, 1, 1, 0.9f);
  t3_material_set_texture(M.ground, T3_MAP, M.snow_c);
  t3_material_set_texture(M.ground, T3_NORMAL_MAP, M.snow_n);
  M.ground->normal_scale = (t3_vec2){ 0.67f, 0.67f };
  M.ground->sheen = 0.4f;
  M.ground->sheen_roughness = 0.5f;
  M.ground->sheen_color = (t3_color){ 0.8f, 0.88f, 1.0f };
  if (!cw_surface_apply(M.ground, "sparkle")) CW_FATAL("snowball: the sparkle surface did not apply");
  /* the pond: pale clear blue under a mirror-smooth clearcoat that takes the sky, faint cracks in the normal map */
  M.ice = phys(0.64f, 0.91f, 1.0f, 0.11f);
  t3_material_set_texture(M.ice, T3_NORMAL_MAP, M.ice_n);
  M.ice->clearcoat = 1;
  M.ice->clearcoat_roughness = 0.01f;
  M.ice->normal_scale = (t3_vec2){ 0.28f, 0.28f };
  M.ice->specular_intensity = 1;
  M.ice->ior = 1.31f;
  M.ice->env_map_intensity = 1.0f;
  M.ice->emissive = (t3_color){ 0.012f, 0.12f, 0.26f }; /* light through the ice: it never reads as dark water */
  static const float BULB[5][3] = { { 1, 0.08f, 0.05f }, { 0.1f, 0.85f, 0.15f }, { 1, 0.6f, 0.05f }, { 0.15f, 0.35f, 1 }, { 1, 0.3f, 0.7f } };
  for (int i = 0; i < 5; i++) {
    t3_material *b = phys(BULB[i][0], BULB[i][1], BULB[i][2], 0.25f);
    b->emissive = (t3_color){ BULB[i][0], BULB[i][1], BULB[i][2] };
    b->emissive_intensity = 3.0f;
    M.bulb[i] = b;
  }
  static const float PAPER[5][3] = { { 0.75f, 0.03f, 0.05f }, { 0.04f, 0.35f, 0.75f }, { 0.05f, 0.45f, 0.12f }, { 0.55f, 0.08f, 0.55f }, { 0.95f, 0.5f, 0.02f } };
  static const float RIBBON[5][3] = { { 1, 0.8f, 0.2f }, { 1, 1, 1 }, { 0.9f, 0.1f, 0.1f }, { 1, 0.85f, 0.25f }, { 0.1f, 0.5f, 0.95f } };
  for (int i = 0; i < 5; i++) {
    M.paper[i] = phys(PAPER[i][0], PAPER[i][1], PAPER[i][2], 0.5f);
    M.paper[i]->clearcoat = 0.5f;
    M.paper[i]->clearcoat_roughness = 0.2f;
    M.ribbon[i] = phys(RIBBON[i][0], RIBBON[i][1], RIBBON[i][2], 0.35f);
    M.ribbon[i]->sheen = 1;
    M.ribbon[i]->sheen_color = (t3_color){ 1, 1, 1 };
  }
  M.wire = phys(0.05f, 0.12f, 0.05f, 0.6f);
}

t3_material *models_snow_material(void) { return M.snow_shared; }
t3_material *models_ice_material(void) { return M.ice; }
t3_material *models_ground_material(void) { return M.ground; }

/* ── helpers ── */

static t3_mesh *add_mesh(t3_object *parent, mb *b, t3_material *mat, bool smooth) {
  t3_geometry *g = mb_geometry(b, smooth);
  t3_mesh *me = t3_mesh_new(g, mat);
  t3_release(g);
  me->base.cast_shadow = true;
  me->base.receive_shadow = true;
  t3_object_add(parent, &me->base);
  t3_release(me);
  mb_free(b);
  return me;
}
static t3_object *group(t3_object *parent, float x, float y, float z) {
  t3_object *g = t3_group_new();
  g->position = (t3_vec3){ x, y, z };
  if (parent) {
    t3_object_add(parent, g);
    t3_release(g);
  }
  return g;
}
static void uv_scale(mb *b, int first, float su, float sv) {
  for (int i = first; i < b->nv; i++) b->uv[i * 2] *= su, b->uv[i * 2 + 1] *= sv;
}

/* a lump of coal: small, lumpy, a little flattened */
static void coal(mb *b, float r, float x, float y, float z, int seed) {
  mb_color(b, 1, 1, 1);
  int f = mb_lumpy(b, r, 0.28f, 2.2f, seed, 12, 0, SNOW_SHADE);
  mb_xform(b, f, 1, 0.85f, 0.75f, 0, 0, 0, x, y, z);
}

/* ── the snowman ── */

/* a twig arm along +x from the shoulder: a bent branch, two small forks, a mitten at the end */
static t3_object *arm(int side, const float knit[3], t3_material *knitm, int seed) {
  t3_object *a = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  mb_color(&b, 1, 1, 1);
  float s = (float)side;
  const float pts[] = { 0, 0, 0, 0.18f * s, 0.05f, 0.02f, 0.36f * s, 0.13f, 0.0f, 0.52f * s, 0.24f, -0.03f };
  const float rad[] = { 0.03f, 0.026f, 0.022f, 0.018f };
  mb_tube(&b, pts, rad, 4, 8, true);
  const float f1[] = { 0.26f * s, 0.08f, 0.01f, 0.33f * s, 0.2f, 0.05f, 0.36f * s, 0.27f, 0.07f };
  const float r1[] = { 0.012f, 0.009f, 0.006f };
  mb_tube(&b, f1, r1, 3, 6, true);
  const float f2[] = { 0.16f * s, 0.04f, 0.02f, 0.2f * s, -0.04f, 0.08f, 0.22f * s, -0.09f, 0.1f };
  mb_tube(&b, f2, r1, 3, 6, true);
  add_mesh(a, &b, M.twig, false);
  /* the mitten: a soft flattened lump and a thumb, knitted, with a white cuff */
  mb_init(&b);
  int f = mb_lumpy(&b, 0.085f, 0.06f, 2, seed, 18, 0, SNOW_SHADE);
  mb_xform(&b, f, 1.05f, 1.25f, 0.8f, 0, 0, 0.25f * s, 0.56f * s, 0.32f, -0.03f);
  f = mb_lumpy(&b, 0.04f, 0.05f, 2, seed + 1, 12, 0, SNOW_SHADE);
  mb_xform(&b, f, 1, 1.4f, 1, 0, 0, -0.6f * s, 0.5f * s, 0.3f, 0.05f);
  uv_scale(&b, 0, 3, 3);
  add_mesh(a, &b, knitm, false);
  mb_init(&b);
  const float cuff[] = { 0.075f, -0.02f, 0.085f, 0.0f, 0.085f, 0.04f, 0.075f, 0.06f };
  f = mb_lathe(&b, cuff, 4, 16);
  uv_scale(&b, f, 6, 1);
  mb_xform(&b, f, 1, 1, 0.8f, 0, 0, -0.5f * s - PI_F * 0.5f * s, 0.5f * s, 0.22f, -0.03f);
  add_mesh(a, &b, M.white_knit, false);
  (void)knit;
  return a;
}

/* the hats: a bobble hat, a top hat, earmuffs, a striped beanie (seats differ by shape as well as colour) */
static t3_object *hat(t3_object *head, int seat, t3_material *knitm, const float c[3], float hr) {
  t3_object *h = group(head, 0, hr * 0.62f, 0);
  h->name = "hat";
  mb b;
  mb_init(&b);
  int f;
  switch (seat) {
  case 0: { /* bobble hat: a knitted dome, a ribbed white turn-up, a fluffy pompom */
    const float dome[] = { hr * 1.02f, 0, hr * 1.04f, hr * 0.2f, hr * 0.98f, hr * 0.45f, hr * 0.82f, hr * 0.72f, hr * 0.55f, hr * 0.95f, hr * 0.25f, hr * 1.08f, 0.001f, hr * 1.12f };
    f = mb_lathe(&b, dome, 7, 32);
    uv_scale(&b, f, 10, 3);
    add_mesh(h, &b, knitm, false);
    mb_init(&b);
    const float band[] = { hr * 1.06f, -hr * 0.12f, hr * 1.12f, -hr * 0.06f, hr * 1.13f, hr * 0.12f, hr * 1.06f, hr * 0.2f };
    f = mb_lathe(&b, band, 4, 32);
    uv_scale(&b, f, 14, 1);
    add_mesh(h, &b, M.white_knit, false);
    mb_init(&b);
    mb_color(&b, 1, 1, 1);
    f = mb_lumpy(&b, hr * 0.32f, 0.22f, 5, 77, 20, 0, SNOW_SHADE);
    mb_xform(&b, f, 1, 1, 1, 0, 0, 0, 0, hr * 1.22f, 0);
    uv_scale(&b, f, 4, 4);
    add_mesh(h, &b, M.white_knit, false);
    break;
  }
  case 1: { /* top hat: a felt crown in the seat's colour, a curled brim, a white band */
    t3_material *felt = phys(c[0] * 0.9f, c[1] * 0.9f, c[2] * 0.9f, 0.9f);
    felt->sheen = 1, felt->sheen_roughness = 0.7f, felt->sheen_color = (t3_color){ 0.4f + c[0] * 0.4f, 0.4f + c[1] * 0.4f, 0.4f + c[2] * 0.4f };
    const float crown[] = { hr * 1.42f, hr * 0.02f, hr * 1.5f, hr * 0.06f, hr * 1.4f, hr * 0.1f, hr * 0.78f, hr * 0.1f, hr * 0.74f, hr * 0.3f,
                            hr * 0.76f, hr * 1.0f, hr * 0.8f, hr * 1.18f, hr * 0.72f, hr * 1.22f, 0.001f, hr * 1.23f };
    mb_lathe(&b, crown, 9, 36);
    add_mesh(h, &b, felt, false);
    t3_release(felt);
    mb_init(&b);
    const float band[] = { hr * 0.79f, hr * 0.12f, hr * 0.8f, hr * 0.15f, hr * 0.8f, hr * 0.36f, hr * 0.79f, hr * 0.39f };
    f = mb_lathe(&b, band, 4, 36);
    uv_scale(&b, f, 14, 1);
    add_mesh(h, &b, M.white_knit, false);
    t3_object_set_rotation(h, 0, 0, -0.12f);
    h->position.x = hr * 0.08f;
    break;
  }
  case 2: { /* earmuffs: a knitted headband over the top, two fluffy muffs */
    float pts[3 * 9], rad[9];
    for (int i = 0; i < 9; i++) {
      float a = PI_F * (float)i / 8.0f;
      pts[i * 3] = cosf(a) * hr * 1.06f, pts[i * 3 + 1] = sinf(a) * hr * 1.0f - hr * 0.55f, pts[i * 3 + 2] = -hr * 0.05f;
      rad[i] = hr * 0.11f;
    }
    f = mb_tube(&b, pts, rad, 9, 12, true);
    uv_scale(&b, f, 2, 8);
    add_mesh(h, &b, knitm, false);
    for (int s = -1; s <= 1; s += 2) {
      mb_init(&b);
      mb_color(&b, 1, 1, 1);
      f = mb_lumpy(&b, hr * 0.42f, 0.18f, 6, 40 + s, 20, 0, SNOW_SHADE);
      mb_xform(&b, f, 0.6f, 1, 1, 0, 0, 0, (float)s * hr * 1.02f, -hr * 0.62f, -hr * 0.05f);
      uv_scale(&b, f, 4, 4);
      add_mesh(h, &b, knitm, false);
    }
    break;
  }
  default: { /* a beanie: knitted, a folded brim with stripes, a little stem */
    const float dome[] = { hr * 1.03f, 0, hr * 1.04f, hr * 0.25f, hr * 0.96f, hr * 0.5f, hr * 0.74f, hr * 0.76f, hr * 0.4f, hr * 0.92f, 0.001f, hr * 0.97f };
    f = mb_lathe(&b, dome, 6, 32);
    uv_scale(&b, f, 10, 3);
    add_mesh(h, &b, knitm, false);
    for (int k = 0; k < 3; k++) {
      mb_init(&b);
      float y0 = -hr * 0.14f + (float)k * hr * 0.12f;
      const float band[] = { hr * 1.08f, y0, hr * 1.11f, y0 + hr * 0.02f, hr * 1.11f, y0 + hr * 0.1f, hr * 1.08f, y0 + hr * 0.12f };
      f = mb_lathe(&b, band, 4, 32);
      uv_scale(&b, f, 14, 1);
      add_mesh(h, &b, k == 1 ? M.white_knit : knitm, false);
    }
    mb_init(&b);
    const float stem[] = { hr * 0.08f, hr * 0.92f, hr * 0.07f, hr * 1.1f, hr * 0.09f, hr * 1.16f, 0.001f, hr * 1.18f };
    mb_lathe(&b, stem, 4, 12);
    add_mesh(h, &b, knitm, false);
    break;
  }
  }
  return h;
}

void model_snowman(snowman_model *sm, int seat) {
  memset(sm, 0, sizeof *sm);
  const float *c = SEAT_LIN[seat];
  t3_material *knitm = knit_mat(c);
  sm->snow = snow_mat();
  sm->root = group(NULL, 0, 0, 0);
  sm->body = group(sm->root, 0, 0, 0);
  /* three balls of packed snow, each with its own lumps; the bottom one sits a little into the snow */
  static const float R[3] = { 0.5f, 0.37f, 0.31f }, Y[3] = { 0.44f, 1.08f, 1.58f };
  for (int k = 0; k < 3; k++) {
    sm->ball[k] = group(sm->body, 0, Y[k], 0);
    mb b;
    mb_init(&b);
    mb_color(&b, 1, 1, 1);
    int f = mb_lumpy(&b, R[k], 0.055f, 2.4f, seat * 11 + k * 3 + 1, 48, 1.4f, SNOW_SHADE);
    if (k == 0) mb_xform(&b, f, 1, 0.92f, 1, 0, 0, 0, 0, 0, 0);
    uv_scale(&b, f, 3, 2);
    add_mesh(sm->ball[k], &b, sm->snow, false);
  }
  /* buttons of coal down the middle ball */
  mb b;
  mb_init(&b);
  for (int k = 0; k < 3; k++) {
    float a = 0.35f - (float)k * 0.35f;
    coal(&b, 0.045f, 0, sinf(a) * 0.36f, cosf(a) * 0.36f, 300 + k);
  }
  add_mesh(sm->ball[1], &b, M.coal, false);
  /* the face: coal eyes with a glint of their lacquer (each in its own group, so it can open wide), and three
   * mouths of coal: the smile, a round "oh!" when a snowball lands, and a big grin after */
  t3_object *head = sm->ball[2];
  float hr = R[2];
  for (int s = -1; s <= 1; s += 2) {
    t3_object *eg = group(head, (float)s * hr * 0.37f, hr * 0.24f, hr * 0.9f);
    sm->eye[s > 0] = eg;
    mb_init(&b);
    coal(&b, 0.052f, 0, 0, 0, 400 + s);
    add_mesh(eg, &b, M.coal, false);
    mb_init(&b);
    coal(&b, 0.016f, 0.012f, hr * 0.06f, hr * 0.16f, 420 + s);
    add_mesh(eg, &b, M.glint, false);
  }
  for (int m = 0; m < 3; m++) {
    t3_object *mg = group(head, 0, 0, 0);
    sm->mouth[m] = mg;
    mb_init(&b);
    if (m == 1) { /* oh!: a small ring of coals */
      for (int k = 0; k < 7; k++) {
        float a = (float)k / 7 * 2 * PI_F;
        float mx = cosf(a) * hr * 0.12f, my = -hr * 0.3f + sinf(a) * hr * 0.14f, mz = sqrtf(hr * hr - mx * mx - my * my) * 0.98f;
        coal(&b, 0.026f, mx, my, mz, 520 + k);
      }
    } else { /* the smile (five coals), the grin (seven, wider and deeper) */
      int n = m ? 7 : 5;
      float span = m ? 0.21f : 0.31f, w = m ? 0.6f : 0.5f, deep = m ? 0.62f : 0.4f;
      for (int k = 0; k < n; k++) {
        float a = -span * (float)(n - 1) * 0.5f + (float)k * span;
        float mx = sinf(a) * hr * w, my = -hr * (m ? 0.36f : 0.3f) + (1 - cosf(a)) * hr * deep, mz = sqrtf(hr * hr - mx * mx - my * my) * 0.98f;
        coal(&b, m ? 0.028f : 0.03f, mx, my, mz, 500 + k + m * 10);
      }
    }
    add_mesh(mg, &b, M.coal, false);
    mg->visible = m == 0;
  }
  mb_init(&b);
  for (int s = -1; s <= 1; s += 2) {
    int f = mb_lumpy(&b, 0.05f, 0.05f, 2, 430 + s, 14, 0, SNOW_SHADE);
    float a = (float)s * 0.62f;
    mb_xform(&b, f, 1.1f, 0.7f, 0.35f, 0, a, 0, sinf(a) * hr * 0.93f, -hr * 0.05f, cosf(a) * hr * 0.93f);
  }
  add_mesh(head, &b, M.blush, false);
  mb_init(&b);
  float prof[2 * 12];
  for (int i = 0; i < 12; i++) {
    float t = (float)i / 11.0f;
    prof[i * 2] = 0.055f * (1 - t) * (1 - t * 0.15f) + 0.003f;
    prof[i * 2 + 1] = t * 0.3f;
  }
  int f = mb_lathe(&b, prof, 12, 18);
  for (int i = f; i < b.nv; i++) { /* ridges round the carrot, a darker tip, a downward bend */
    float y = b.pos[i * 3 + 1], ridge = 0.5f + 0.5f * sinf(y * 110.0f);
    b.pos[i * 3] *= 1 + 0.06f * ridge, b.pos[i * 3 + 2] *= 1 + 0.06f * ridge;
    float k = 0.82f + 0.18f * ridge - y * 0.5f;
    b.col[i * 3] = k, b.col[i * 3 + 1] = k * 0.92f, b.col[i * 3 + 2] = k;
    b.pos[i * 3] += y * y * 0.0f;
    b.pos[i * 3 + 2] -= y * y * 0.6f;
  }
  mb_xform(&b, f, 1, 1, 1, PI_F * 0.5f, 0, 0, 0, hr * 0.05f, hr * 0.85f);
  add_mesh(head, &b, M.carrot, false);
  t3_object *hat_g = hat(head, seat, knitm, c, hr);
  /* the scarf: a knitted roll round the neck and a tail hanging down the front with a fringe */
  mb_init(&b);
  float pts[3 * 25], rad[25];
  for (int i = 0; i < 25; i++) {
    float a = (float)i / 24.0f * 2 * PI_F;
    float w = 1 + 0.06f * sinf(a * 5);
    pts[i * 3] = cosf(a) * 0.3f * w, pts[i * 3 + 1] = 0.26f + 0.025f * sinf(a * 3), pts[i * 3 + 2] = sinf(a) * 0.3f * w;
    rad[i] = 0.075f;
  }
  f = mb_tube(&b, pts, rad, 25, 12, false);
  uv_scale(&b, f, 2, 10);
  add_mesh(sm->ball[1], &b, knitm, false);
  sm->scarf_tail = group(sm->ball[1], 0.16f, 0.24f, 0.24f);
  mb_init(&b);
  const float tail[] = { 0, 0, 0, 0.03f, -0.12f, 0.08f, 0.05f, -0.26f, 0.12f, 0.06f, -0.4f, 0.13f };
  const float trad[] = { 0.06f, 0.058f, 0.056f, 0.054f };
  f = mb_tube(&b, tail, trad, 4, 10, true);
  mb_xform(&b, f, 1, 1, 0.45f, 0, 0, 0, 0, 0, 0);
  uv_scale(&b, f, 2, 4);
  add_mesh(sm->scarf_tail, &b, knitm, false);
  mb_init(&b);
  for (int k = 0; k < 5; k++) {
    float x = 0.06f + ((float)k - 2) * 0.022f;
    const float fr[] = { x, -0.4f, 0.13f, x + 0.004f, -0.47f, 0.135f };
    const float frr[] = { 0.008f, 0.006f };
    mb_tube(&b, fr, frr, 2, 5, true);
  }
  add_mesh(sm->scarf_tail, &b, knitm, false);
  /* arms from the middle ball's sides */
  for (int s = 0; s < 2; s++) {
    sm->arm[s] = arm(s ? 1 : -1, c, knitm, seat * 5 + s);
    sm->arm[s]->position = (t3_vec3){ (s ? 1.0f : -1.0f) * 0.3f, 0.04f, 0 };
    t3_object_add(sm->ball[1], sm->arm[s]);
    t3_release(sm->arm[s]);
  }
  /* the snowball in the right mitten */
  sm->hand_ball = model_snowball(0.11f, seat + 90);
  sm->hand_ball->position = (t3_vec3){ 0.56f, 0.44f, 0.06f };
  t3_object_add(sm->arm[1], sm->hand_ball);
  t3_release(sm->hand_ball);
  /* the leader's crown on top of the hat */
  /* the crown sits on the top of each hat (it tips with a tipped hat) */
  static const float CROWN_ON[MAXP] = { 0.98f, 1.21f, 0.3f, 0.88f };
  sm->crown_y = hr * CROWN_ON[seat];
  sm->crown = group(hat_g, 0, sm->crown_y, 0);
  mb_init(&b);
  float cr[2 * 6] = { 0.13f, 0, 0.14f, 0.02f, 0.14f, 0.07f, 0.12f, 0.08f, 0.12f, 0.02f, 0.11f, 0.0f };
  f = mb_lathe(&b, cr, 6, 40);
  add_mesh(sm->crown, &b, M.gold, false);
  mb_init(&b);
  for (int k = 0; k < 5; k++) {
    float a = (float)k / 5 * 2 * PI_F;
    const float sp[] = { cosf(a) * 0.13f, 0.06f, sinf(a) * 0.13f, cosf(a) * 0.135f, 0.16f, sinf(a) * 0.135f };
    const float spr[] = { 0.03f, 0.006f };
    mb_tube(&b, sp, spr, 2, 8, true);
    coal(&b, 0.022f, cosf(a) * 0.137f, 0.17f, sinf(a) * 0.137f, 600 + k);
  }
  add_mesh(sm->crown, &b, M.gold, false);
  sm->crown->visible = false;
  /* the snow shield: a ring of ice crystals */
  sm->shield = group(sm->root, 0, 0.9f, 0);
  mb_init(&b);
  for (int k = 0; k < 8; k++) {
    float a = (float)k / 8 * 2 * PI_F;
    const float ice[] = { 0.0f, -0.16f, 0.05f, 0.0f, 0.06f, 0.16f, 0.0f, 0.0f, 0.0f, 0.0f };
    (void)ice;
    int g = mb_lathe(&b, (const float[]){ 0.001f, -0.18f, 0.07f, -0.05f, 0.08f, 0.06f, 0.001f, 0.2f }, 4, 6);
    mb_xform(&b, g, 1, 1, 1, 0.2f * sinf(a * 3), a, 0.15f, cosf(a) * 0.78f, 0.1f * sinf(a * 2), sinf(a) * 0.78f);
  }
  add_mesh(sm->shield, &b, M.ice_glass, false);
  sm->shield->visible = false;
  /* the rebuild sparkle: a soft glowing shell round the snowman */
  sm->sparkle = group(sm->root, 0, 0, 0);
  mb_init(&b);
  f = mb_lumpy(&b, 0.85f, 0.05f, 3, 9, 32, 0, SNOW_SHADE);
  mb_xform(&b, f, 1, 1.15f, 1, 0, 0, 0, 0, 1.0f, 0);
  sm->glow = clear_mat(1, 1, 1, 0.4f);
  sm->glow->transparent = true;
  sm->glow->opacity = 0;
  sm->glow->emissive = (t3_color){ 0.85f, 0.95f, 1.0f };
  sm->glow->emissive_intensity = 1.2f;
  sm->glow->depth_write = false;
  t3_mesh *gm = add_mesh(sm->sparkle, &b, sm->glow, false);
  gm->base.cast_shadow = false;
  sm->sparkle->visible = false;
  t3_release(knitm);
}

/* ── small things ── */

t3_object *model_snowball(float r, int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  int f = mb_lumpy(&b, r, 0.12f, 2.6f, seed, 20, 1.2f, SNOW_SHADE);
  uv_scale(&b, f, 1, 1);
  add_mesh(g, &b, M.snow_shared, false);
  return g;
}

/* the packed-snow blocks, built in Blender (tools/build-blocks.py): four bricks for the walls and the podium's block.
 * Each glTF mesh is copied into a geometry of the same layout as the game's own models (positions, normals, uvs,
 * rgb colours) and drawn with the game's snow material, so the blocks glint like the rest of the snow. */
static const char *const BLOCK_NAME[5] = { "brick0", "brick1", "brick2", "brick3", "podium" };
static const float BLOCK_HALF[5][3] = { { 0.23f, 0.17f, 0.3f }, { 0.23f, 0.17f, 0.3f }, { 0.23f, 0.17f, 0.3f }, { 0.23f, 0.17f, 0.3f }, { 0.66f, 0.5f, 0.58f } };
static t3_geometry *BLOCK[5];

static float attr_at(const t3_attribute *a, int i, int c) {
  int k = i * a->item_size + c;
  switch (a->type) {
  case T3_FLOAT32: return ((const float *)a->array)[k];
  case T3_UINT16: return a->normalized ? (float)((const uint16_t *)a->array)[k] / 65535.0f : (float)((const uint16_t *)a->array)[k];
  default: return (float)((const uint32_t *)a->array)[k];
  }
}

static t3_mesh *first_mesh(t3_object *o) {
  if (o->type == T3_MESH) return (t3_mesh *)o;
  for (int i = 0; i < o->child_count; i++) {
    t3_mesh *m = first_mesh(o->children[i]);
    if (m) return m;
  }
  return NULL;
}

static void load_blocks(void) {
  cw_res r = cw_res_load("models/blocks.glb", CW_RES_GLTF);
  if (!cw_res_is_ready(r)) CW_FATAL("snowball: models/blocks.glb did not load");
  t3_object *t = cw_gltf_instantiate(r);
  for (int k = 0; k < 5; k++) {
    t3_object *o = t3_object_get_by_name(t, BLOCK_NAME[k]);
    t3_mesh *me = o ? first_mesh(o) : NULL;
    if (!me) CW_FATAL("snowball: models/blocks.glb has no mesh %s", BLOCK_NAME[k]);
    t3_geometry *g = me->geometry;
    t3_attribute *P = g->attributes[T3_ATTR_POSITION], *N = g->attributes[T3_ATTR_NORMAL], *U = g->attributes[T3_ATTR_UV], *C = g->attributes[T3_ATTR_COLOR];
    if (!P || !N || !U || !C || !g->index) CW_FATAL("snowball: block %s wants positions, normals, uvs, colours and an index", BLOCK_NAME[k]);
    mb b;
    mb_init(&b);
    for (int i = 0; i < P->count; i++) {
      mb_color(&b, attr_at(C, i, 0), attr_at(C, i, 1), attr_at(C, i, 2));
      mb_vertex(&b, attr_at(P, i, 0), attr_at(P, i, 1), attr_at(P, i, 2), attr_at(N, i, 0), attr_at(N, i, 1), attr_at(N, i, 2), attr_at(U, i, 0), attr_at(U, i, 1));
    }
    for (int i = 0; i + 2 < g->index->count; i += 3) mb_tri(&b, (int)attr_at(g->index, i, 0), (int)attr_at(g->index, i + 1, 0), (int)attr_at(g->index, i + 2, 0));
    BLOCK[k] = mb_geometry(&b, false);
    mb_free(&b);
  }
  t3_release(t);
}

/* a packed-snow block of these half sizes: a brick (one of four, by seed), or the podium's block for a big one */
t3_object *model_brick(float hx, float hy, float hz, int seed) {
  if (!BLOCK[0]) load_blocks();
  int k = hy > 0.3f ? 4 : (int)((unsigned)seed * 2654435761u >> 30);
  t3_object *g = group(NULL, 0, 0, 0);
  t3_mesh *me = t3_mesh_new(BLOCK[k], M.brick_snow);
  me->base.scale = (t3_vec3){ hx / BLOCK_HALF[k][0], hy / BLOCK_HALF[k][1], hz / BLOCK_HALF[k][2] };
  if (seed & 1) t3_object_set_rotation(&me->base, 0, PI_F, 0); /* turned round: the other face toward the yard */
  me->base.cast_shadow = me->base.receive_shadow = true;
  t3_object_add(g, &me->base);
  t3_release(me);
  return g;
}

t3_object *model_snow_pile(float len, float height, int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  mb_color(&b, 1, 1, 1);
  for (int k = 0; k < 5; k++) {
    float x = ((float)k / 4.0f - 0.5f) * len * 0.85f;
    int f = mb_lumpy(&b, 1, 0.12f, 2.2f, seed + k, 20, 1, SNOW_SHADE);
    mb_xform(&b, f, len * 0.18f, height, 0.32f, 0, 0, 0, x, 0, 0);
  }
  add_mesh(g, &b, M.brick_snow, false);
  return g;
}

t3_object *model_seat_ring(int seat) {
  t3_object *g = group(NULL, 0, 0, 0);
  t3_geometry *ring = t3_ring_geometry_new(0.62f, 0.74f, 48, 1);
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = lin3(SEAT_LIN[seat]);
  m->emissive = lin3(SEAT_LIN[seat]);
  m->emissive_intensity = 0.35f;
  m->roughness = 0.8f;
  m->transparent = true;
  m->opacity = 0.85f;
  m->depth_write = false;
  t3_mesh *me = t3_mesh_new(ring, m);
  t3_object_set_rotation(&me->base, -PI_F * 0.5f, 0, 0);
  me->base.position.y = 0.025f;
  me->base.receive_shadow = true;
  t3_object_add(g, &me->base);
  t3_release(me), t3_release(ring), t3_release(m);
  return g;
}

t3_object *model_gift(int kind) {
  t3_object *g = group(NULL, 0, 0, 0);
  int k = kind % 5;
  float hs = 0.3f;
  mb b;
  mb_init(&b);
  int f = mb_rbox(&b, hs, hs * 0.9f, hs, 0.12f, 5);
  mb_xform(&b, f, 1, 1, 1, 0, 0, 0, 0, hs * 0.9f, 0);
  add_mesh(g, &b, M.paper[k], true);
  /* ribbons round both ways, and a bow of two loops and tails */
  mb_init(&b);
  f = mb_rbox(&b, hs * 1.02f, hs * 0.92f, hs * 0.16f, 0.2f, 3);
  mb_xform(&b, f, 1, 1, 1, 0, 0, 0, 0, hs * 0.9f, 0);
  f = mb_rbox(&b, hs * 0.16f, hs * 0.92f, hs * 1.02f, 0.2f, 3);
  mb_xform(&b, f, 1, 1, 1, 0, 0, 0, 0, hs * 0.9f, 0);
  for (int s = -1; s <= 1; s += 2) {
    float pts[3 * 13], rad[13];
    for (int i = 0; i < 13; i++) {
      float a = (float)i / 12.0f * 2 * PI_F;
      pts[i * 3] = (float)s * (0.11f + 0.1f * cosf(a)) , pts[i * 3 + 1] = hs * 1.86f + 0.07f * sinf(a) + 0.04f, pts[i * 3 + 2] = 0.02f * sinf(a);
      rad[i] = 0.022f;
    }
    f = mb_tube(&b, pts, rad, 13, 8, false);
    mb_xform(&b, f, 1, 1, 1, 0, (float)s * 0.3f, (float)s * 0.25f, 0, 0, 0);
  }
  coal(&b, 0.045f, 0, hs * 1.86f, 0, 9);
  add_mesh(g, &b, M.ribbon[k], false);
  return g;
}

t3_object *model_star(void) {
  t3_object *g = group(NULL, 0, 0, 0);
  float xy[20];
  for (int i = 0; i < 10; i++) {
    float a = PI_F * 0.5f + (float)i / 10.0f * 2 * PI_F, r = i & 1 ? 0.16f : 0.38f;
    xy[i * 2] = cosf(a) * r, xy[i * 2 + 1] = sinf(a) * r;
  }
  mb b;
  mb_init(&b);
  mb_extrude(&b, xy, 10, 0.14f, 0.05f);
  add_mesh(g, &b, M.gold, false);
  return g;
}

/* ── the yard's dressing ── */

t3_object *model_fence(float len, int posts) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  /* pickets with pointed tops, two rails */
  int pickets = (int)(len / 0.22f);
  for (int i = 0; i <= pickets; i++) {
    float x = -len * 0.5f + (float)i * len / (float)pickets;
    float k = 0.9f + 0.1f * mb_noise3(x * 3, 0, 0, 5);
    mb_color(&b, k, k * 0.97f, k * 0.93f);
    int f = mb_rbox(&b, 0.05f, 0.5f, 0.02f, 0.3f, 2);
    for (int v = f; v < b.nv; v++)
      if (b.pos[v * 3 + 1] > 0.4f) b.pos[v * 3 + 1] += 0.08f * (1 - fabsf(b.pos[v * 3]) / 0.05f);
    mb_xform(&b, f, 1, 1, 1, 0, 0, 0, x, 0.5f, 0);
  }
  mb_color(&b, 0.85f, 0.83f, 0.8f);
  for (int r = 0; r < 2; r++) {
    int f = mb_rbox(&b, len * 0.5f, 0.04f, 0.025f, 0.3f, 2);
    mb_xform(&b, f, 1, 1, 1, 0, 0, 0, 0, 0.3f + (float)r * 0.42f, -0.045f);
  }
  for (int p = 0; p < posts; p++) {
    float x = -len * 0.5f + (float)p * len / (float)(posts - 1);
    int f = mb_rbox(&b, 0.07f, 0.6f, 0.07f, 0.3f, 2);
    mb_xform(&b, f, 1, 1, 1, 0, 0, 0, x, 0.6f, -0.07f);
  }
  t3_material *paint = phys(0.95f, 0.95f, 0.92f, 0.6f);
  add_mesh(g, &b, paint, false);
  t3_release(paint);
  /* snow along the top rail and in little caps on the posts */
  mb_init(&b);
  mb_color(&b, 1, 1, 1);
  int segs = (int)(len / 0.8f) + 1;
  for (int k = 0; k < segs; k++) {
    float x = -len * 0.5f + ((float)k + 0.5f) * len / (float)segs;
    int f = mb_lumpy(&b, 1, 0.15f, 2, 700 + k, 16, 1, SNOW_SHADE);
    mb_xform(&b, f, len / (float)segs * 0.62f, 0.055f, 0.06f, 0, 0, 0, x, 0.77f, -0.045f);
  }
  for (int p = 0; p < posts; p++) {
    float x = -len * 0.5f + (float)p * len / (float)(posts - 1);
    int f = mb_lumpy(&b, 0.1f, 0.15f, 3, 800 + p, 14, 1, SNOW_SHADE);
    mb_xform(&b, f, 1, 0.6f, 1, 0, 0, 0, x, 1.22f, -0.07f);
  }
  add_mesh(g, &b, M.brick_snow, false);
  return g;
}

t3_object *model_lamp(void) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  const float post[] = { 0.16f, 0, 0.17f, 0.08f, 0.1f, 0.14f, 0.07f, 0.3f, 0.055f, 1.0f, 0.05f, 2.4f, 0.07f, 2.5f, 0.07f, 2.56f, 0.001f, 2.57f };
  mb_lathe(&b, post, 9, 16);
  const float cap[] = { 0.001f, 3.05f, 0.26f, 2.96f, 0.24f, 2.93f, 0.14f, 2.95f, 0.001f, 3.25f };
  mb_lathe(&b, cap, 5, 4);
  for (int k = 0; k < 4; k++) {
    float a = (float)k * PI_F * 0.5f + PI_F * 0.25f;
    const float bar[] = { cosf(a) * 0.17f, 2.55f, sinf(a) * 0.17f, cosf(a) * 0.2f, 2.95f, sinf(a) * 0.2f };
    const float br[] = { 0.015f, 0.015f };
    mb_tube(&b, bar, br, 2, 6, true);
  }
  add_mesh(g, &b, M.metal_dark, false);
  mb_init(&b);
  const float glass[] = { 0.001f, 2.56f, 0.16f, 2.58f, 0.19f, 2.92f, 0.001f, 2.94f };
  mb_lathe(&b, glass, 4, 4);
  add_mesh(g, &b, M.glass_warm, false);
  mb_init(&b);
  mb_color(&b, 1, 1, 1);
  int f = mb_lumpy(&b, 0.24f, 0.15f, 3, 51, 16, 1, SNOW_SHADE);
  mb_xform(&b, f, 1, 0.35f, 1, 0, PI_F * 0.25f, 0, 0, 3.1f, 0);
  add_mesh(g, &b, M.brick_snow, false);
  return g;
}

t3_object *model_sled(void) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  for (int k = 0; k < 5; k++) {
    int f = mb_rbox(&b, 0.09f, 0.018f, 0.6f, 0.4f, 2);
    mb_xform(&b, f, 1, 1, 1, 0, 0, 0, -0.24f + (float)k * 0.12f, 0.22f, 0);
  }
  add_mesh(g, &b, M.red_paint, true);
  mb_init(&b);
  for (int s = -1; s <= 1; s += 2) {
    float pts[3 * 10], rad[10];
    for (int i = 0; i < 10; i++) {
      float t = (float)i / 9.0f, z = -0.65f + t * 1.3f, y = 0.03f;
      if (t > 0.75f) { float u = (t - 0.75f) / 0.25f; y += sinf(u * PI_F * 0.9f) * 0.28f, z -= u * u * 0.18f; }
      pts[i * 3] = (float)s * 0.27f, pts[i * 3 + 1] = y, pts[i * 3 + 2] = z;
      rad[i] = 0.022f;
    }
    mb_tube(&b, pts, rad, 10, 8, true);
    for (int k = 0; k < 3; k++) {
      float z = -0.45f + (float)k * 0.4f;
      const float st[] = { (float)s * 0.27f, 0.03f, z, (float)s * 0.24f, 0.21f, z };
      const float sr[] = { 0.018f, 0.018f };
      mb_tube(&b, st, sr, 2, 6, true);
    }
  }
  add_mesh(g, &b, M.metal_dark, false);
  return g;
}

/* a string of bulbs along a sagging wire through n points */
t3_object *model_light_string(const float *pts, int n, int bulbs, int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  int steps = (n - 1) * 12 + 1;
  float *w = malloc(sizeof(float) * 3 * (size_t)steps), *wr = malloc(sizeof(float) * (size_t)steps);
  for (int i = 0; i < steps; i++) {
    int seg = i / 12;
    if (seg >= n - 1) seg = n - 2;
    float t = (float)(i - seg * 12) / 12.0f;
    const float *a = &pts[seg * 3], *c = &pts[seg * 3 + 3];
    w[i * 3] = a[0] + (c[0] - a[0]) * t, w[i * 3 + 1] = a[1] + (c[1] - a[1]) * t - sinf(t * PI_F) * 0.22f, w[i * 3 + 2] = a[2] + (c[2] - a[2]) * t;
    wr[i] = 0.012f;
  }
  mb b;
  mb_init(&b);
  mb_tube(&b, w, wr, steps, 5, false);
  add_mesh(g, &b, M.wire, false);
  mb bb[5];
  for (int k = 0; k < 5; k++) mb_init(&bb[k]);
  for (int k = 0; k < bulbs; k++) {
    float t = ((float)k + 0.5f) / (float)bulbs * (float)(steps - 1);
    int i = (int)t;
    int c = (k + seed) % 5;
    const float prof[] = { 0.001f, 0, 0.03f, 0.02f, 0.04f, 0.06f, 0.028f, 0.1f, 0.001f, 0.12f };
    int f = mb_lathe(&bb[c], prof, 5, 10);
    mb_xform(&bb[c], f, 1, -1, 1, 0.3f * sinf((float)k), 0, 0.3f * cosf((float)k * 1.7f), w[i * 3], w[i * 3 + 1] - 0.01f, w[i * 3 + 2]);
  }
  for (int k = 0; k < 5; k++)
    if (bb[k].nv) {
      t3_mesh *me = add_mesh(g, &bb[k], M.bulb[k], false);
      me->base.cast_shadow = false;
    } else mb_free(&bb[k]);
  free(w), free(wr);
  return g;
}

/* ornaments for a fir of `height`: glossy baubles in rings round its cone and a gold star on top */
t3_object *model_tree_decor(float height, int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  static const float BAUBLE[4][3] = { { 0.8f, 0.03f, 0.03f }, { 0.9f, 0.6f, 0.05f }, { 0.05f, 0.25f, 0.85f }, { 0.75f, 0.75f, 0.78f } };
  for (int c = 0; c < 4; c++) {
    mb b;
    mb_init(&b);
    for (int k = 0; k < 26; k++) {
      if (k % 4 != c) continue;
      float t = 0.15f + 0.75f * (float)k / 26.0f, a = (float)k * 2.39996f + (float)seed;
      float r = (1 - t) * height * 0.33f + 0.15f;
      int f = mb_lumpy(&b, 0.085f * fmaxf(0.7f, fminf(1, height / 5.4f)), 0.0f, 1, k, 14, 0, SNOW_SHADE);
      mb_xform(&b, f, 1, 1, 1, 0, 0, 0, cosf(a) * r, t * height, sinf(a) * r);
    }
    t3_material *m = phys(BAUBLE[c][0], BAUBLE[c][1], BAUBLE[c][2], 0.12f);
    m->metalness = c == 3 ? 1.0f : 0.3f;
    m->clearcoat = 1;
    add_mesh(g, &b, m, false);
    t3_release(m);
  }
  t3_object *star = model_star();
  star->position = (t3_vec3){ 0, height + 0.25f, 0 };
  float ss = 1.3f * fmaxf(0.45f, fminf(1, height / 5.4f));
  star->scale = (t3_vec3){ ss, ss, ss };
  star->position.y = height + 0.25f * ss / 1.3f;
  t3_object_add(g, star);
  t3_release(star);
  return g;
}

t3_object *model_present_pile(int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  static const float P[5][4] = { { 0, 0, 0, 1.2f }, { 0.75f, 0.1f, 0.6f, 0.9f }, { -0.65f, 0.2f, 0.35f, 0.8f }, { 0.25f, 0.5f, -0.5f, 1.0f }, { -0.2f, 1.4f, 0.75f, 0.7f } };
  for (int k = 0; k < 5; k++) {
    t3_object *p = model_gift(k + seed);
    p->position = (t3_vec3){ P[k][0], 0, P[k][2] };
    t3_object_set_rotation(p, 0, P[k][1], 0);
    p->scale = (t3_vec3){ P[k][3], P[k][3], P[k][3] };
    t3_object_add(g, p);
    t3_release(p);
  }
  return g;
}

t3_object *model_snow_drift(float len, float height, float depth, int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  mb_color(&b, 1, 1, 1);
  int n = (int)(len / 1.2f) + 2;
  for (int k = 0; k < n; k++) {
    float x = ((float)k / (float)(n - 1) - 0.5f) * len;
    float h = height * (0.7f + 0.3f * mb_noise3((float)k * 0.7f, 0, 0, seed));
    int f = mb_lumpy(&b, 1, 0.1f, 1.6f, seed + k, 24, 1, SNOW_SHADE);
    mb_xform(&b, f, len / (float)n * 1.1f, h, depth, 0, 0, 0, x, 0, 0);
  }
  uv_scale(&b, 0, 2, 2);
  add_mesh(g, &b, M.brick_snow, false);
  return g;
}

t3_object *model_footprint_disc(void) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  int c = mb_vertex(&b, 0, 0, 0, 0, 1, 0, 0.5f, 0.5f);
  for (int i = 0; i <= 16; i++) {
    float a = (float)i / 16 * 2 * PI_F;
    mb_vertex(&b, cosf(a) * 0.5f, 0, sinf(a) * 0.5f, 0, 1, 0, 0, 0);
  }
  for (int i = 0; i < 16; i++) mb_tri(&b, c, c + 2 + i, c + 1 + i);
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ 0.55f, 0.66f, 0.92f };
  m->roughness = 1;
  m->transparent = true;
  m->opacity = 0.35f;
  m->depth_write = false;
  t3_geometry *geo = mb_geometry(&b, false);
  mb_free(&b);
  t3_mesh *me = t3_mesh_new(geo, m);
  t3_object_add(g, &me->base);
  t3_release(me), t3_release(geo), t3_release(m);
  return g;
}

/* a candy cane stuck in the snow: a red and white striped stick with a hook, the yard's front edge */
t3_object *model_candy_cane(float height, int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  enum { N = 40 };
  float pts[N * 3], rad[N];
  float hook = height * 0.16f;
  for (int i = 0; i < N; i++) {
    float t = (float)i / (N - 1);
    if (t < 0.7f) pts[i * 3] = 0, pts[i * 3 + 1] = t / 0.7f * (height - hook), pts[i * 3 + 2] = 0;
    else {
      float a = (t - 0.7f) / 0.3f * PI_F * 1.05f;
      pts[i * 3] = hook - cosf(a) * hook, pts[i * 3 + 1] = height - hook + sinf(a) * hook, pts[i * 3 + 2] = 0;
    }
    rad[i] = height * 0.045f;
  }
  mb b;
  mb_init(&b);
  int f = mb_tube(&b, pts, rad, N, 14, true);
  /* stripes: colour each vertex by a spiral down the cane */
  for (int i = f; i < b.nv; i++) {
    float *p = &b.pos[i * 3];
    float along = p[1] + p[0] * 0.8f, ang = atan2f(p[2], p[0] - (p[1] > height - hook ? 0 : 0));
    float stripe = sinf(along / height * 2 * PI_F * 5 + ang + (float)seed);
    bool red = stripe > 0.15f;
    b.col[i * 3] = red ? 0.85f : 1, b.col[i * 3 + 1] = red ? 0.04f : 0.97f, b.col[i * 3 + 2] = red ? 0.05f : 0.95f;
  }
  t3_material *m = phys(1, 1, 1, 0.25f);
  m->clearcoat = 0.8f;
  m->clearcoat_roughness = 0.15f;
  add_mesh(g, &b, m, true);
  t3_release(m);
  /* a little heap of snow round its foot */
  mb_init(&b);
  mb_color(&b, 1, 1, 1);
  f = mb_lumpy(&b, 1, 0.15f, 2, 950 + seed, 16, 1, SNOW_SHADE);
  mb_xform(&b, f, height * 0.16f, height * 0.05f, height * 0.16f, 0, 0, 0, 0, 0, 0);
  add_mesh(g, &b, M.brick_snow, false);
  return g;
}

/* a wall's bit of character, set on its top: 0 a pennant on a twig, 1 a face of coal and a carrot pressed into the
 * snow, 2 a little string of lights along it, 3 a heap of ready snowballs on top, 4 a tiny snowman lookout */
t3_object *model_fort_decor(int kind, float len, int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  switch (kind % 5) {
  case 0: { /* the pennant: a twig pole and a red triangle with a white stripe */
    mb_init(&b);
    mb_color(&b, 1, 1, 1);
    const float pole[] = { 0, 0, 0, 0.01f, 0.4f, 0, 0, 0.8f, 0.01f };
    const float pr[] = { 0.018f, 0.015f, 0.012f };
    mb_tube(&b, pole, pr, 3, 6, true);
    add_mesh(g, &b, M.twig, false);
    mb_init(&b);
    const float tri[] = { 0, 0.79f, 0, 0, 0.55f, 0, 0.42f, 0.67f, 0 };
    int f = mb_extrude(&b, (const float[]){ 0, 0.12f, 0, -0.12f, 0.42f, 0 }, 3, 0.015f, 0.004f);
    (void)tri;
    mb_xform(&b, f, 1, 1, 1, 0, 0, 0, 0.0f, 0.67f, 0);
    add_mesh(g, &b, M.paper[(seed & 1) ? 2 : 0], false);
    break;
  }
  case 1: { /* a face in the front of the wall */
    mb_init(&b);
    for (int s = -1; s <= 1; s += 2) coal(&b, 0.045f, (float)s * 0.13f, 0.08f, 0.0f, 1200 + s + seed);
    for (int k = 0; k < 5; k++) {
      float a = -0.6f + (float)k * 0.3f;
      coal(&b, 0.028f, sinf(a) * 0.17f, -0.1f + (1 - cosf(a)) * 0.16f, 0, 1210 + k + seed);
    }
    add_mesh(g, &b, M.coal, false);
    mb_init(&b);
    const float prof[] = { 0.04f, 0, 0.03f, 0.08f, 0.012f, 0.17f, 0.002f, 0.2f };
    int f = mb_lathe(&b, prof, 4, 12);
    mb_xform(&b, f, 1, 1, 1, PI_F * 0.5f, 0, 0, 0, 0, 0);
    add_mesh(g, &b, M.carrot, false);
    break;
  }
  case 2: { /* lights along the top */
    float pts[3 * 4];
    for (int k = 0; k < 4; k++) pts[k * 3] = -len * 0.48f + (float)k * len * 0.32f, pts[k * 3 + 1] = 0.06f, pts[k * 3 + 2] = 0;
    t3_object *l = model_light_string(pts, 4, (int)(len * 7), seed);
    t3_object_add(g, l);
    t3_release(l);
    break;
  }
  case 3: { /* a heap of snowballs */
    static const float P[6][3] = { { -0.12f, 0.1f, 0 }, { 0.12f, 0.1f, 0.02f }, { 0, 0.1f, 0.17f }, { 0.0f, 0.1f, -0.15f }, { -0.02f, 0.27f, 0.02f }, { 0.14f, 0.24f, -0.1f } };
    for (int k = 0; k < 6; k++) {
      t3_object *sb = model_snowball(0.1f, 1300 + seed * 7 + k);
      sb->position = (t3_vec3){ P[k][0], P[k][1], P[k][2] };
      t3_object_add(g, sb);
      t3_release(sb);
    }
    break;
  }
  default: { /* a tiny snowman lookout with a red bobble */
    mb_init(&b);
    mb_color(&b, 1, 1, 1);
    int f = mb_lumpy(&b, 0.15f, 0.06f, 2.4f, 1400 + seed, 24, 1.2f, SNOW_SHADE);
    mb_xform(&b, f, 1, 0.92f, 1, 0, 0, 0, 0, 0.13f, 0);
    f = mb_lumpy(&b, 0.11f, 0.06f, 2.4f, 1401 + seed, 24, 1.2f, SNOW_SHADE);
    mb_xform(&b, f, 1, 1, 1, 0, 0, 0, 0, 0.36f, 0);
    add_mesh(g, &b, M.brick_snow, false);
    mb_init(&b);
    for (int s = -1; s <= 1; s += 2) coal(&b, 0.018f, (float)s * 0.04f, 0.39f, 0.095f, 1410 + s);
    add_mesh(g, &b, M.coal, false);
    mb_init(&b);
    const float prof[] = { 0.018f, 0, 0.008f, 0.06f, 0.001f, 0.08f };
    f = mb_lathe(&b, prof, 3, 10);
    mb_xform(&b, f, 1, 1, 1, PI_F * 0.5f, 0, 0, 0, 0.36f, 0.1f);
    add_mesh(g, &b, M.carrot, false);
    mb_init(&b);
    mb_color(&b, 1, 1, 1);
    f = mb_lumpy(&b, 0.045f, 0.2f, 4, 1420 + seed, 12, 0, SNOW_SHADE);
    mb_xform(&b, f, 1, 1, 1, 0, 0, 0, 0, 0.5f, 0);
    add_mesh(g, &b, M.paper[0], false);
    break;
  }
  }
  return g;
}

/* a little decorated fir for inside the yard: a snow heap round its foot, ribbon-red baubles and a star */
t3_object *model_yard_fir_skirt(float radius, int seed) {
  t3_object *g = group(NULL, 0, 0, 0);
  mb b;
  mb_init(&b);
  mb_color(&b, 1, 1, 1);
  for (int k = 0; k < 6; k++) {
    float a = (float)k / 6 * 2 * PI_F + (float)seed;
    int f = mb_lumpy(&b, 1, 0.14f, 2, 1500 + seed * 9 + k, 18, 1, SNOW_SHADE);
    mb_xform(&b, f, radius * 0.55f, 0.16f, radius * 0.5f, 0, a, 0, cosf(a) * radius * 0.55f, 0, sinf(a) * radius * 0.55f);
  }
  add_mesh(g, &b, M.brick_snow, false);
  return g;
}

/* the snowball's soft shadow on the snow straight under it (it says how high the ball is), and the puffs of powder it
 * trails: unit size, scaled per instance (world.c draws them instanced) */
static t3_object *soft_mesh(mb *b, t3_material *m) {
  t3_object *g = group(NULL, 0, 0, 0);
  t3_geometry *geo = mb_geometry(b, false);
  mb_free(b);
  t3_mesh *me = t3_mesh_new(geo, m);
  t3_object_add(g, &me->base);
  t3_release(me), t3_release(geo), t3_release(m);
  return g;
}
t3_object *model_ball_shadow(void) {
  mb b;
  mb_init(&b);
  b.r = b.g = b.b = 1;
  int c = mb_vertex(&b, 0, 0, 0, 0, 1, 0, 0.5f, 0.5f);
  for (int i = 0; i <= 20; i++) {
    float a = (float)i / 20 * 2 * PI_F;
    mb_vertex(&b, cosf(a) * 0.5f, 0, sinf(a) * 0.5f, 0, 1, 0, 0, 0);
  }
  for (int i = 0; i < 20; i++) mb_tri(&b, c, c + 2 + i, c + 1 + i);
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->color = (t3_color){ 0.12f, 0.16f, 0.3f };
  m->transparent = true;
  m->opacity = 0.42f;
  m->depth_write = false;
  return soft_mesh(&b, m);
}
t3_object *model_trail_puff(void) {
  mb b;
  mb_init(&b);
  b.r = b.g = b.b = 1;
  mb_lumpy(&b, 0.5f, 0.1f, 2, 811, 12, 0, SNOW_SHADE);
  t3_material *m = clear_mat(0.93f, 0.96f, 1.0f, 1);
  m->opacity = 0.55f;
  return soft_mesh(&b, m);
}
