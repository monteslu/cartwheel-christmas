/* The gingerbread pieces as drawn: every piece of every board, one instanced mesh per kind and part (the gingerbread,
 * its piped icing, its candy-glass windows), so the whole kitchen's pieces are a couple of dozen draws however many
 * there are. Shapes match the simulation's outlines (sim.c's PIECE), in the board's plane (x, y), z their depth.
 *
 *   wall     a gingerbread side wall seen end on: piped edges, a piped window with glowing candy glass on each side
 *   slab     a floor: piped edges, a scalloped drip of icing along its front and back
 *   roof     a gabled roof: gingerbread gables, shingled slopes (gingerbread and pastel wafers), a piped ridge,
 *            dripping eaves, a round window in each gable
 *   brick    a block piped as bricks
 *   gumdrop  a sugared dome in one of five colours; mint a peppermint disc; cane a striped candy cane; icing a bag
 *
 * Over a person's steered piece: its ghost where it would land and a dotted line down to it. Between two upright walls
 * under a slab, a back wall with a door or a window (a storey of the house). Iced pieces show a bead of icing where
 * they sit. Presentation only. */
#include "game.h"

#include "cartwheel/render3d.h"
#include "geo.h"
#include "tex.h"

extern int sim_test_place(sim_game *g, int b, int kind, float x, float y, float a);

#define CAP (BOARDS * MAX_PIECES)
enum { PART_BODY, PART_ICING, PART_GLASS, PART_SLOPE, PART_N };
typedef struct {
  t3_instanced_mesh *m[PART_N];
  int n;
} kind_draw;
static kind_draw K[PK_COUNT];
static t3_instanced_mesh *ghost[PK_COUNT], *dots, *seam, *panel[2];
static int ghost_n[PK_COUNT], dots_n, seam_n, panel_n[2];
static cw_node root;
static t3_material *m_ginger, *m_icing, *m_glass, *m_shingle, *m_gum, *m_mint, *m_cane, *m_bag, *m_steel, *m_ghost, *m_dot, *m_panel;
static const uint32_t GUM_COLORS[5] = { 0xe8233a, 0x2fb24a, 0xf6c21d, 0x8e3fd0, 0xff7a1a };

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

/* ── shapes ────────────────────────────────────────────────────────────── */


static void pipe_rect(gb *b, float x0, float y0, float x1, float y1, float z, float r) {
  float p[4][3] = { { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z } };
  gb_pipe(b, p, 4, r, 0.12f, true);
}
/* a scalloped drip along x at height y (the icing hanging off an edge) */
static void drip(gb *b, float x0, float x1, float y, float z, float r, float depth) {
  int n = (int)((x1 - x0) / 0.02f) + 2;
  float (*p)[3] = malloc(sizeof *p * (size_t)n);
  for (int i = 0; i < n; i++) {
    float x = x0 + (x1 - x0) * (float)i / (float)(n - 1);
    float s = fabsf(sinf((x - x0) / 0.16f * 3.14159265f));
    p[i][0] = x, p[i][1] = y - depth * powf(s, 3.0f), p[i][2] = z;
  }
  gb_pipe(b, (const float (*)[3])p, n, r, 0.05f, false);
  free(p);
}

static t3_instanced_mesh *inst(t3_geometry *g, t3_material *m, bool cast) {
  t3_instanced_mesh *im = t3_instanced_mesh_new(g, m, CAP);
  im->mesh.base.cast_shadow = cast, im->mesh.base.receive_shadow = true;
  im->mesh.base.frustum_culled = false;
  im->count = 0;
  t3_object *grp = cw_node3d_object(root);
  t3_object_add(grp, (t3_object *)im);
  t3_release(g);
  return im;
}

static void build_wall(void) {
  const piece_def *d = &PIECE[PK_WALL];
  float hz = d->depth * 0.5f;
  gb body = { 0 }, ice = { 0 }, glass = { 0 };
  gb_rbox(&body, d->hw, d->hh, hz, 0.035f, 1.0f);
  float r = 0.022f;
  /* piped edges round the front and the back faces */
  for (int s = -1; s <= 1; s += 2) pipe_rect(&ice, -d->hw + 0.03f, -d->hh + 0.03f, d->hw - 0.03f, d->hh - 0.03f, (float)s * (hz + 0.004f), r);
  /* a window on each side face: a piped frame with a cross, candy glass glowing in it, a sill */
  for (int s = -1; s <= 1; s += 2) {
    float x = (float)s * (d->hw + 0.006f);
    float wy0 = -0.05f, wy1 = 0.38f, wz = 0.2f;
    float fr[4][3] = { { x, wy0, -wz }, { x, wy0, wz }, { x, wy1, wz }, { x, wy1, -wz } };
    gb_pipe(&ice, fr, 4, r, 0.12f, true);
    float cr1[2][3] = { { x, wy0, 0 }, { x, wy1, 0 } }, cr2[2][3] = { { x, (wy0 + wy1) * 0.5f, -wz }, { x, (wy0 + wy1) * 0.5f, wz } };
    gb_pipe(&ice, cr1, 2, r * 0.8f, 0.1f, false);
    gb_pipe(&ice, cr2, 2, r * 0.8f, 0.1f, false);
    float sill[2][3] = { { x + (float)s * 0.01f, wy0 - 0.04f, -wz - 0.05f }, { x + (float)s * 0.01f, wy0 - 0.04f, wz + 0.05f } };
    gb_pipe(&ice, sill, 2, r * 1.3f, 0.15f, false);
    float gq[4][3] = { { x - (float)s * 0.004f, wy0, -wz }, { x - (float)s * 0.004f, wy0, wz }, { x - (float)s * 0.004f, wy1, wz }, { x - (float)s * 0.004f, wy1, -wz } };
    float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    gb_quad_facing(&glass, gq, uv, x + (float)s * 5, 0, 0);
    /* a row of icing dots under the eaves of the wall's top */
    for (int k = -3; k <= 3; k++) gb_ellipsoid(&ice, x, d->hh - 0.12f, (float)k * 0.12f, 0.025f, 0.025f, 0.025f, 6);
  }
  /* a column of dots down the front face */
  for (int s = -1; s <= 1; s += 2)
    for (int k = 0; k < 5; k++) gb_ellipsoid(&ice, 0, -0.42f + (float)k * 0.21f, (float)s * (hz + 0.01f), 0.03f, 0.03f, 0.02f, 6);
  K[PK_WALL].m[PART_BODY] = inst(gb_geometry(&body), m_ginger, true);
  K[PK_WALL].m[PART_ICING] = inst(gb_geometry(&ice), m_icing, true);
  K[PK_WALL].m[PART_GLASS] = inst(gb_geometry(&glass), m_glass, false);
}

static void build_slab(void) {
  const piece_def *d = &PIECE[PK_SLAB];
  float hz = d->depth * 0.5f;
  gb body = { 0 }, ice = { 0 };
  gb_rbox(&body, d->hw, d->hh, hz, 0.035f, 1.0f);
  for (int s = -1; s <= 1; s += 2) {
    float z = (float)s * (hz + 0.006f);
    drip(&ice, -d->hw + 0.03f, d->hw - 0.03f, -d->hh + 0.06f, z, 0.024f, 0.07f);
    float top[2][3] = { { -d->hw + 0.03f, d->hh - 0.03f, z }, { d->hw - 0.03f, d->hh - 0.03f, z } };
    gb_pipe(&ice, top, 2, 0.02f, 0.12f, false);
    /* dots along the middle of each face */
    for (int k = -6; k <= 6; k++) gb_ellipsoid(&ice, (float)k * 0.17f, 0.01f, z, 0.026f, 0.026f, 0.018f, 6);
  }
  K[PK_SLAB].m[PART_BODY] = inst(gb_geometry(&body), m_ginger, true);
  K[PK_SLAB].m[PART_ICING] = inst(gb_geometry(&ice), m_icing, true);
}

static void build_roof(void) {
  const piece_def *d = &PIECE[PK_ROOF];
  float hz = d->depth * 0.5f, x0 = d->pts[0][0], y0 = d->pts[0][1], x1 = d->pts[1][0], ay = d->pts[2][1];
  gb body = { 0 }, slope = { 0 }, ice = { 0 }, glass = { 0 };
  float th = 0.06f; /* the slopes' thickness over the gables */
  /* the gables (front and back) and the floor of the roof */
  for (int s = -1; s <= 1; s += 2) {
    float z = (float)s * (hz - 0.06f);
    float tri[4][3] = { { x0 + 0.1f, y0, z }, { x1 - 0.1f, y0, z }, { 0, ay - 0.06f, z }, { 0, ay - 0.06f, z } };
    float uv[4][2] = { { x0, y0 }, { x1, y0 }, { 0, ay }, { 0, ay } };
    gb_quad_facing(&body, tri, uv, 0, 0, (float)s * 50);
    /* a round window in the gable */
    float cy = y0 + (ay - y0) * 0.38f;
    float ring[24][3];
    for (int k = 0; k < 24; k++) ring[k][0] = 0.17f * cosf((float)k / 24 * 6.2831853f), ring[k][1] = cy + 0.17f * sinf((float)k / 24 * 6.2831853f), ring[k][2] = z + (float)s * 0.01f;
    gb_pipe(&ice, ring, 24, 0.024f, 0.12f, true);
    float cr1[2][3] = { { -0.17f, cy, z + (float)s * 0.01f }, { 0.17f, cy, z + (float)s * 0.01f } }, cr2[2][3] = { { 0, cy - 0.17f, z + (float)s * 0.01f }, { 0, cy + 0.17f, z + (float)s * 0.01f } };
    gb_pipe(&ice, cr1, 2, 0.018f, 0.1f, false), gb_pipe(&ice, cr2, 2, 0.018f, 0.1f, false);
    float gq[4][3] = { { -0.17f, cy - 0.17f, z + (float)s * 0.004f }, { 0.17f, cy - 0.17f, z + (float)s * 0.004f }, { 0.17f, cy + 0.17f, z + (float)s * 0.004f }, { -0.17f, cy + 0.17f, z + (float)s * 0.004f } };
    float guv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    gb_quad_facing(&glass, gq, guv, 0, cy, (float)s * 50);
    /* piping up the gable's two edges, just under the slopes */
    float e1[2][3] = { { x0 + 0.12f, y0 + 0.04f, z + (float)s * 0.02f }, { 0, ay - 0.08f, z + (float)s * 0.02f } }, e2[2][3] = { { x1 - 0.12f, y0 + 0.04f, z + (float)s * 0.02f }, { 0, ay - 0.08f, z + (float)s * 0.02f } };
    gb_pipe(&ice, e1, 2, 0.022f, 0.14f, false), gb_pipe(&ice, e2, 2, 0.022f, 0.14f, false);
  }
  {
    float fl[4][3] = { { x0 + 0.1f, y0, -hz + 0.06f }, { x1 - 0.1f, y0, -hz + 0.06f }, { x1 - 0.1f, y0, hz - 0.06f }, { x0 + 0.1f, y0, hz - 0.06f } };
    float uv[4][2] = { { x0, -hz }, { x1, -hz }, { x1, hz }, { x0, hz } };
    gb_quad_facing(&body, fl, uv, 0, -50, 0);
  }
  /* the two slopes: a shingled top and a thin gingerbread edge, overhanging the gables a little */
  for (int s = -1; s <= 1; s += 2) {
    float ex = s < 0 ? x0 : x1;
    float len = sqrtf(ex * ex + (ay - y0) * (ay - y0)), nx = (ay - y0) / len * (float)s, ny = fabsf(ex) / len;
    float top[4][3] = { { ex + nx * th, y0 + ny * th, -hz }, { ex + nx * th, y0 + ny * th, hz }, { nx * th, ay + ny * th, hz }, { nx * th, ay + ny * th, -hz } };
    float uv[4][2] = { { 0, 0 }, { d->depth / 1.25f * 2, 0 }, { d->depth / 1.25f * 2, len / 1.4f * 1.2f }, { 0, len / 1.4f * 1.2f } };
    gb_quad_facing(&slope, top, uv, nx * 50, ay + ny * 50, 0);
    float under[4][3] = { { ex, y0, -hz }, { ex, y0, hz }, { 0, ay, hz }, { 0, ay, -hz } };
    float uv2[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    gb_quad_facing(&body, under, uv2, -nx * 50, ay - ny * 50 - 50, 0);
    /* the slope's edges: front, back and the eave */
    for (int e = -1; e <= 1; e += 2) {
      float q[4][3] = { { ex, y0, (float)e * hz }, { ex + nx * th, y0 + ny * th, (float)e * hz }, { nx * th, ay + ny * th, (float)e * hz }, { 0, ay, (float)e * hz } };
      gb_quad_facing(&body, q, uv2, 0, 0, (float)e * 50);
    }
    float eave[4][3] = { { ex, y0, -hz }, { ex, y0, hz }, { ex + nx * th, y0 + ny * th, hz }, { ex + nx * th, y0 + ny * th, -hz } };
    gb_quad_facing(&body, eave, uv2, ex * 50, y0, 0);
    /* icing dripping off the eave (along z), and piped along the slope's front and back edges */
    {
      int n = 60;
      float (*p)[3] = malloc(sizeof *p * (size_t)n);
      for (int i = 0; i < n; i++) {
        float z = -hz + 0.03f + (2 * hz - 0.06f) * (float)i / (float)(n - 1), sd = fabsf(sinf(z / 0.15f * 3.14159265f));
        p[i][0] = ex + nx * th * 0.5f, p[i][1] = y0 + ny * th * 0.5f - 0.06f * sd * sd * sd, p[i][2] = z;
      }
      gb_pipe(&ice, (const float (*)[3])p, n, 0.026f, 0.05f, false);
      free(p);
    }
    for (int e = -1; e <= 1; e += 2) {
      float edge[2][3] = { { ex + nx * th, y0 + ny * th + 0.01f, (float)e * (hz - 0.02f) }, { nx * th, ay + ny * th + 0.01f, (float)e * (hz - 0.02f) } };
      gb_pipe(&ice, edge, 2, 0.024f, 0.14f, false);
    }
  }
  /* the ridge: a fat bead along the top, gumdrop-coloured dots on it */
  {
    float ridge[2][3] = { { 0, ay + th + 0.01f, -hz }, { 0, ay + th + 0.01f, hz } };
    gb_pipe(&ice, ridge, 2, 0.04f, 0.18f, false);
  }
  K[PK_ROOF].m[PART_BODY] = inst(gb_geometry(&body), m_ginger, true);
  K[PK_ROOF].m[PART_SLOPE] = inst(gb_geometry(&slope), m_shingle, true);
  K[PK_ROOF].m[PART_ICING] = inst(gb_geometry(&ice), m_icing, true);
  K[PK_ROOF].m[PART_GLASS] = inst(gb_geometry(&glass), m_glass, false);
}

static void build_brick(void) {
  const piece_def *d = &PIECE[PK_BRICK];
  float hz = d->depth * 0.5f;
  gb body = { 0 }, ice = { 0 };
  gb_rbox(&body, d->hw, d->hh, hz, 0.04f, 1.0f);
  for (int s = -1; s <= 1; s += 2) {
    float z = (float)s * (hz + 0.006f);
    pipe_rect(&ice, -d->hw + 0.035f, -d->hh + 0.035f, d->hw - 0.035f, d->hh - 0.035f, z, 0.02f);
    for (int row = 1; row < 3; row++) {
      float y = -d->hh + (float)row * d->hh * 2 / 3;
      float l[2][3] = { { -d->hw + 0.05f, y, z }, { d->hw - 0.05f, y, z } };
      gb_pipe(&ice, l, 2, 0.016f, 0.1f, false);
    }
    for (int row = 0; row < 3; row++) {
      float ya = -d->hh + (float)row * d->hh * 2 / 3 + 0.03f, yb = ya + d->hh * 2 / 3 - 0.06f, x = row % 2 ? 0.0f : d->hw * 0.5f * (row ? 1 : -1);
      float l[2][3] = { { x, ya, z }, { x, yb, z } };
      gb_pipe(&ice, l, 2, 0.016f, 0.1f, false);
    }
  }
  K[PK_BRICK].m[PART_BODY] = inst(gb_geometry(&body), m_ginger, true);
  K[PK_BRICK].m[PART_ICING] = inst(gb_geometry(&ice), m_icing, true);
}

static void build_candy(void) {
  /* the gumdrop: a dome, a little wider than tall, its base flat at the outline's foot */
  {
    gb b = { 0 };
    float prof[10][2];
    for (int k = 0; k < 10; k++) {
      float t = (float)k / 9.0f, a = t * 1.5707964f;
      prof[k][0] = 0.22f * cosf(a) * (1 - 0.06f * sinf(t * 3.1416f)), prof[k][1] = -0.09f + 0.24f * sinf(a);
    }
    prof[9][0] = 0.0f;
    gb_lathe(&b, 0, 0, 0, prof, 10, 24);
    float base[3][2] = { { 0.0f, -0.09f }, { 0.215f, -0.09f }, { 0.22f, -0.085f } };
    (void)base;
    K[PK_GUMDROP].m[PART_BODY] = inst(gb_geometry(&b), m_gum, true);
  }
  /* the peppermint: a disc on its edge, its swirled faces toward the camera */
  {
    t3_geometry *g = t3_cylinder_geometry_new(0.2f, 0.2f, PIECE[PK_MINT].depth, 32, 1, false);
    t3_geometry_rotate_x(g, 1.5707964f);
    K[PK_MINT].m[PART_BODY] = inst(g, m_mint, true);
  }
  /* the candy cane: the shaft along y, the hook curling over at the top */
  {
    gb b = { 0 };
    const piece_def *d = &PIECE[PK_CANE];
    float p[24][3];
    int n = 0;
    for (int k = 0; k <= 6; k++) p[n][0] = 0, p[n][1] = -d->hh + (2 * d->hh) * (float)k / 6, p[n][2] = 0, n++;
    for (int k = 1; k <= 12; k++) {
      float a = 3.14159265f * (float)k / 12;
      p[n][0] = 0.13f - 0.13f * cosf(a), p[n][1] = d->hh + 0.13f * sinf(a), p[n][2] = 0, n++;
    }
    p[n][0] = 0.26f, p[n][1] = d->hh - 0.1f, p[n][2] = 0, n++;
    int base = b.nv;
    gb_tube(&b, (const float (*)[3])p, n, d->hw, 16);
    float acc = 0;
    for (int i = 0; i < n; i++) {
      if (i) acc += sqrtf((p[i][0] - p[i - 1][0]) * (p[i][0] - p[i - 1][0]) + (p[i][1] - p[i - 1][1]) * (p[i][1] - p[i - 1][1]));
      for (int k = 0; k <= 16; k++) b.uv[(base + i * 17 + k) * 2 + 1] = acc * 1.4f;
    }
    gb_ellipsoid(&b, 0, -d->hh, 0, d->hw, d->hw, d->hw, 12);
    gb_ellipsoid(&b, p[n - 1][0], p[n - 1][1], 0, d->hw, d->hw, d->hw, 12);
    K[PK_CANE].m[PART_BODY] = inst(gb_geometry(&b), m_cane, true);
  }
  /* the piping bag: a cloth cone, a steel nozzle, a twist at the top, a curl of icing at the tip */
  {
    gb b = { 0 }, s = { 0 }, ice = { 0 };
    float prof[9][2] = { { 0.03f, -0.16f }, { 0.07f, -0.1f }, { 0.12f, -0.02f }, { 0.16f, 0.06f }, { 0.17f, 0.12f }, { 0.15f, 0.17f }, { 0.07f, 0.2f }, { 0.05f, 0.25f }, { 0.0f, 0.27f } };
    gb_lathe(&b, 0, 0, 0, prof, 9, 20);
    float nz[3][2] = { { 0.0f, -0.24f }, { 0.025f, -0.21f }, { 0.04f, -0.15f } };
    gb_lathe(&s, 0, 0, 0, nz, 3, 12);
    float curl[10][3];
    for (int k = 0; k < 10; k++) curl[k][0] = 0.04f * cosf((float)k * 0.9f), curl[k][1] = -0.25f - 0.012f * (float)k, curl[k][2] = 0.04f * sinf((float)k * 0.9f);
    gb_pipe(&ice, curl, 10, 0.02f, 0.1f, false);
    K[PK_ICING].m[PART_BODY] = inst(gb_geometry(&b), m_bag, true);
    K[PK_ICING].m[PART_GLASS] = inst(gb_geometry(&s), m_steel, true);
    K[PK_ICING].m[PART_ICING] = inst(gb_geometry(&ice), m_icing, true);
  }
}

static void build_extras(void) {
  /* the ghosts: each kind's body, see-through */
  for (int k = 0; k < PK_COUNT; k++) {
    t3_geometry *g = K[k].m[PART_BODY]->mesh.geometry;
    t3_retain(g);
    ghost[k] = inst(g, m_ghost, false);
    ghost[k]->mesh.base.receive_shadow = false;
  }
  /* the dotted drop line */
  {
    gb b = { 0 };
    gb_ellipsoid(&b, 0, 0, 0, 0.035f, 0.035f, 0.035f, 8);
    dots = inst(gb_geometry(&b), m_dot, false);
    dots->mesh.base.receive_shadow = false;
  }
  /* the bead of icing an iced piece sits in: along x (-0.5..0.5) at the front and the back (z +-0.5) */
  {
    gb b = { 0 };
    for (int s = -1; s <= 1; s += 2) {
      float l[2][3] = { { -0.5f, 0, (float)s * 0.5f }, { 0.5f, 0, (float)s * 0.5f } };
      gb_pipe(&b, l, 2, 0.03f, 0.2f, false);
    }
    seam = inst(gb_geometry(&b), m_icing, false);
  }
  /* a storey's back wall: a unit quad (x -0.5..0.5, y 0..1), the door half or the window half of the panel picture */
  for (int v = 0; v < 2; v++) {
    gb b = { 0 };
    float q[4][3] = { { -0.5f, 0, 0 }, { 0.5f, 0, 0 }, { 0.5f, 1, 0 }, { -0.5f, 1, 0 } };
    float uv[4][2] = { { v * 0.5f, 0 }, { v * 0.5f + 0.5f, 0 }, { v * 0.5f + 0.5f, 1 }, { v * 0.5f, 1 } };
    gb_quad_facing(&b, q, uv, 0, 0.5f, 50);
    panel[v] = inst(gb_geometry(&b), m_panel, true);
  }
}

void pieces_init(void) {
  root = cw_node_new("Node3D", "Pieces");
  cw_node_add_child(world_level(), root);
  t3_object *grp = t3_group_new();
  cw_node3d_set_object(root, grp);
  t3_release(grp);
  uint8_t *a, *n;
  gt_ginger(&a, &n);
  t3_texture *ginger = tex(a, GT_GINGER, GT_GINGER, true), *ginger_n = tex(n, GT_GINGER, GT_GINGER, false);
  ginger->repeat = ginger_n->repeat = (t3_vec2){ 1.6f, 1.6f };
  m_ginger = t3_mesh_standard_material_new(0xffffff);
  m_ginger->roughness = 0.78f, m_ginger->metalness = 0;
  t3_material_set_map(m_ginger, ginger);
  t3_material_set_texture(m_ginger, T3_NORMAL_MAP, ginger_n);
  m_ginger->normal_scale = (t3_vec2){ 0.9f, 0.9f };
  t3_release(ginger), t3_release(ginger_n);
  /* royal icing: bright, a soft sheen, a satin highlight */
  m_icing = t3_mesh_physical_material_new(0xffffff);
  m_icing->color = srgb(0xfbf8f2), m_icing->roughness = 0.42f, m_icing->clearcoat = 0.25f, m_icing->clearcoat_roughness = 0.35f;
  m_glass = t3_mesh_standard_material_new(0xffffff);
  m_glass->color = srgb(0xffb64a), m_glass->roughness = 0.3f;
  m_glass->emissive = srgb(0xff9a2a), m_glass->emissive_intensity = 1.6f;
  gt_shingles(&a, &n);
  t3_texture *sh = tex(a, GT_SHINGLE, GT_SHINGLE, true), *sh_n = tex(n, GT_SHINGLE, GT_SHINGLE, false);
  m_shingle = t3_mesh_standard_material_new(0xffffff);
  m_shingle->roughness = 0.6f;
  t3_material_set_map(m_shingle, sh);
  t3_material_set_texture(m_shingle, T3_NORMAL_MAP, sh_n);
  t3_release(sh), t3_release(sh_n);
  /* sugared gumdrops: a frosted body, a soft glaze over it; the colour is each one's own */
  m_gum = t3_mesh_physical_material_new(0xffffff);
  m_gum->roughness = 0.62f, m_gum->clearcoat = 0.35f, m_gum->clearcoat_roughness = 0.5f, m_gum->sheen = 0.6f, m_gum->sheen_roughness = 0.4f;
  m_gum->sheen_color = (t3_color){ 1, 1, 1 };
  m_mint = t3_mesh_physical_material_new(0xffffff);
  m_mint->roughness = 0.3f, m_mint->clearcoat = 0.8f, m_mint->clearcoat_roughness = 0.12f;
  t3_texture *mt = tex(gt_mint(), GT_MINT, GT_MINT, true);
  mt->wrap_s = mt->wrap_t = T3_CLAMP_TO_EDGE;
  t3_material_set_map(m_mint, mt), t3_release(mt);
  m_cane = t3_mesh_physical_material_new(0xffffff);
  m_cane->roughness = 0.28f, m_cane->clearcoat = 0.8f, m_cane->clearcoat_roughness = 0.1f;
  t3_texture *ct = tex(gt_cane(), GT_CANE_W, GT_CANE_H, true);
  t3_material_set_map(m_cane, ct), t3_release(ct);
  m_bag = t3_mesh_standard_material_new(0xffffff);
  m_bag->roughness = 0.95f;
  t3_texture *bt = tex(gt_bag(), GT_BAG, GT_BAG, true);
  t3_material_set_map(m_bag, bt), t3_release(bt);
  m_steel = t3_mesh_standard_material_new(0xffffff);
  m_steel->color = srgb(0xd8dce2), m_steel->roughness = 0.25f, m_steel->metalness = 1;
  m_ghost = t3_mesh_standard_material_new(0xffffff);
  m_ghost->color = srgb(0xfff4e0), m_ghost->roughness = 0.8f, m_ghost->transparent = true, m_ghost->opacity = 0.32f, m_ghost->depth_write = false;
  m_ghost->emissive = srgb(0xffe8c0), m_ghost->emissive_intensity = 0.35f;
  m_dot = t3_mesh_basic_material_new(0xffffff);
  m_dot->color = srgb(0xfff2d0), m_dot->transparent = true, m_dot->opacity = 0.8f;
  gt_panel(&a, &n);
  t3_texture *pt = tex(a, GT_PANEL_W, GT_PANEL_H, true), *pn = tex(n, GT_PANEL_W, GT_PANEL_H, false);
  pt->wrap_s = pt->wrap_t = pn->wrap_s = pn->wrap_t = T3_CLAMP_TO_EDGE;
  m_panel = t3_mesh_standard_material_new(0xffffff);
  m_panel->roughness = 0.8f;
  t3_material_set_map(m_panel, pt), t3_material_set_texture(m_panel, T3_NORMAL_MAP, pn);
  t3_release(pt), t3_release(pn);
  build_wall();
  build_slab();
  build_roof();
  build_brick();
  build_candy();
  build_extras();
}

/* ── each frame ────────────────────────────────────────────────────────── */

static void put(t3_instanced_mesh *im, int *n, t3_vec3 at, float a, t3_vec3 scale) {
  if (!im || *n >= CAP) return;
  t3_mat4 m;
  float c = cosf(a), s = sinf(a);
  m.e[0] = c * scale.x, m.e[1] = s * scale.x, m.e[2] = 0, m.e[3] = 0;
  m.e[4] = -s * scale.y, m.e[5] = c * scale.y, m.e[6] = 0, m.e[7] = 0;
  m.e[8] = 0, m.e[9] = 0, m.e[10] = scale.z, m.e[11] = 0;
  m.e[12] = at.x, m.e[13] = at.y, m.e[14] = at.z, m.e[15] = 1;
  t3_instanced_mesh_set_matrix_at(im, (*n)++, &m);
}
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }

/* per slot: the last piece seen there (for the crumbs when it goes, the puff when it lands) */
static uint32_t seen_id[BOARDS][MAX_PIECES];
static bool seen_crumbled[BOARDS][MAX_PIECES], seen_landed[BOARDS][MAX_PIECES];
void pieces_clear(void) {
  memset(seen_id, 0, sizeof seen_id);
  memset(seen_crumbled, 0, sizeof seen_crumbled);
  memset(seen_landed, 0, sizeof seen_landed);
}

static bool warming;
void pieces_warm(bool on) { warming = on; }

void pieces_draw(const sim_game *g, float alpha, float dt) {
  (void)dt;
  int cnt[PK_COUNT][PART_N];
  memset(cnt, 0, sizeof cnt);
  memset(ghost_n, 0, sizeof ghost_n);
  dots_n = seam_n = panel_n[0] = panel_n[1] = 0;
  if (alpha < 0) alpha = 1;
  for (int b = 0; b < g->boards; b++) {
    const sim_board *bd = &g->b[b];
    float bx = board_x(g, b) + bd->plate_x;
    for (int i = 0; i < bd->n; i++) {
      const sim_piece *p = &bd->p[i];
      if (p->state == P_FREE) continue;
      float x = lerpf(p->px, p->x, alpha), y = lerpf(p->py, p->y, alpha), a = lerpf(p->pa, p->a, alpha);
      if (p->state == P_FALLING) x = lerpf(p->px, p->x, alpha), y = lerpf(p->py, p->y, alpha), a = p->a;
      t3_vec3 at = { bx + x, BOARD_TOP + y, 0 };
      float sc = 1;
      if (p->state == P_OFF && p->off_t > 1.0f) sc = fmaxf(0.01f, 1 - (p->off_t - 1.0f) / 0.4f);
      /* the gone piece crumbles: crumbs where it was */
      if (seen_id[b][i] != p->id) seen_id[b][i] = p->id, seen_crumbled[b][i] = false, seen_landed[b][i] = false;
      if (p->state == P_OFF && p->off_t > 1.05f && !seen_crumbled[b][i]) seen_crumbled[b][i] = true, fx_burst(FXB_CRUMBS, at);
      if (p->state == P_LIVE && !seen_landed[b][i]) {
        seen_landed[b][i] = true;
        if (p->age < 0.2f) fx_burst(PK_CANDY(p->kind) ? FXB_SPARKLE : FXB_CRUMBS, (t3_vec3){ at.x, at.y - 0.3f, at.z + 0.3f });
      }
      t3_vec3 s3 = { sc, sc, sc };
      for (int part = 0; part < PART_N; part++)
        if (K[p->kind].m[part]) {
          if (p->kind == PK_GUMDROP && part == PART_BODY)
            t3_instanced_mesh_set_color_at(K[p->kind].m[part], cnt[p->kind][part], srgb(GUM_COLORS[(p->variant + (int)(p->id % 5)) % 5]));
          put(K[p->kind].m[part], &cnt[p->kind][part], at, a, s3);
        }
      /* iced: a bead of icing along the bottom of the piece, front and back */
      if (p->iced && p->state == P_LIVE && !PK_CANDY(p->kind)) {
        const piece_def *d = &PIECE[p->kind];
        float w = d->shape == 0 ? (fabsf(fmodf(fabsf(a), 3.1415927f) - 1.5707964f) < 0.6f ? d->hh : d->hw) * 2 : 2.4f;
        float hb = d->shape == 0 ? (fabsf(fmodf(fabsf(a), 3.1415927f) - 1.5707964f) < 0.6f ? d->hw : d->hh) : 0.33f;
        put(seam, &seam_n, (t3_vec3){ at.x + sinf(a) * hb, at.y - cosf(a) * hb, 0 }, a, (t3_vec3){ w, 1, d->depth + 0.02f });
      }
    }
    /* storeys: a slab lying on two upright walls gets a back wall between them */
    for (int i = 0; i < bd->n; i++) {
      const sim_piece *s = &bd->p[i];
      if (s->state != P_LIVE || s->kind != PK_SLAB || !s->on_house) continue;
      float sa = fmodf(fabsf(s->a), 3.1415927f);
      if (sa > 0.2f && sa < 3.1415927f - 0.2f) continue;
      float bottom = s->y - PIECE[PK_SLAB].hh;
      int L = -1, R = -1;
      for (int j = 0; j < bd->n; j++) {
        const sim_piece *w = &bd->p[j];
        if (w->state != P_LIVE || w->kind != PK_WALL) continue;
        float wa = fmodf(fabsf(w->a), 3.1415927f);
        if (wa > 0.2f && wa < 3.1415927f - 0.2f) continue;
        if (fabsf(w->y + PIECE[PK_WALL].hh - bottom) > 0.12f || fabsf(w->x - s->x) > PIECE[PK_SLAB].hw + 0.05f) continue;
        if (L < 0 || w->x < bd->p[L].x) L = j;
        if (R < 0 || w->x > bd->p[R].x) R = j;
      }
      if (L < 0 || R < 0 || bd->p[R].x - bd->p[L].x < 0.7f) continue;
      float x0 = lerpf(bd->p[L].px, bd->p[L].x, alpha) + PIECE[PK_WALL].hw, x1 = lerpf(bd->p[R].px, bd->p[R].x, alpha) - PIECE[PK_WALL].hw;
      float y0 = lerpf(s->py, s->y, alpha) - PIECE[PK_SLAB].hh;
      int v = (int)(s->id % 2);
      put(panel[v], &panel_n[v], (t3_vec3){ bx + (x0 + x1) * 0.5f, BOARD_TOP + y0 - PIECE[PK_WALL].hh * 2, -PIECE[PK_WALL].depth * 0.5f + 0.08f }, 0,
          (t3_vec3){ x1 - x0 + 0.02f, PIECE[PK_WALL].hh * 2, 1 });
    }
  }
  /* the ghost and the drop line of each person's piece (not in the art's clean frames, GB_NO_HUD) */
  static int no_hud = -1;
  if (no_hud < 0) { const char *e = cw_test_env("GB_NO_HUD"); no_hud = e && atoi(e) ? 1 : 0; }
  if (g->state == R_PLAY && !no_hud)
    for (int s = 0; s < g->seats; s++) {
      const sim_seat *st = &g->s[s];
      if (!st->human || st->piece < 0) continue;
      const sim_board *bd = &g->b[st->board];
      const sim_piece *p = &bd->p[st->piece];
      float ly = sim_drop_y(g, s);
      if (ly < -5) continue;
      float bx = board_x(g, st->board) + bd->plate_x, x = lerpf(p->px, p->x, alpha), y = lerpf(p->py, p->y, alpha);
      put(ghost[p->kind], &ghost_n[p->kind], (t3_vec3){ bx + p->x, BOARD_TOP + ly, 0 }, p->a, (t3_vec3){ 1, 1, 1 });
      for (float yy = y - 0.4f; yy > ly + 0.3f; yy -= 0.22f) put(dots, &dots_n, (t3_vec3){ bx + x, BOARD_TOP + yy, PIECE[p->kind].depth * 0.5f + 0.1f }, 0, (t3_vec3){ 1, 1, 1 });
    }
  if (warming) {
    /* the warm-up draws one of everything */
    for (int k = 0; k < PK_COUNT; k++) {
      if (!ghost_n[k]) put(ghost[k], &ghost_n[k], (t3_vec3){ (float)k - 4, 3, 0 }, 0, (t3_vec3){ 1, 1, 1 });
      for (int part = 0; part < PART_N; part++)
        if (K[k].m[part] && !cnt[k][part]) {
          if (k == PK_GUMDROP && part == PART_BODY) t3_instanced_mesh_set_color_at(K[k].m[part], 0, srgb(GUM_COLORS[0])); /* its colour attribute, as in play */
          put(K[k].m[part], &cnt[k][part], (t3_vec3){ (float)k - 4, 2, 0 }, 0, (t3_vec3){ 1, 1, 1 });
        }
    }
    if (!dots_n) put(dots, &dots_n, (t3_vec3){ 0, 4, 0 }, 0, (t3_vec3){ 1, 1, 1 });
    if (!seam_n) put(seam, &seam_n, (t3_vec3){ 0, 2, 0 }, 0, (t3_vec3){ 1, 1, 1 });
    for (int v = 0; v < 2; v++)
      if (!panel_n[v]) put(panel[v], &panel_n[v], (t3_vec3){ (float)v, 1, -1 }, 0, (t3_vec3){ 1, 1, 1 });
  }
  for (int k = 0; k < PK_COUNT; k++) {
    for (int part = 0; part < PART_N; part++)
      if (K[k].m[part]) {
        K[k].m[part]->count = cnt[k][part];
        if (K[k].m[part]->instance_matrix) K[k].m[part]->instance_matrix->version++;
        if (K[k].m[part]->instance_color) K[k].m[part]->instance_color->version++;
      }
    ghost[k]->count = ghost_n[k];
    if (ghost[k]->instance_matrix) ghost[k]->instance_matrix->version++;
  }
  t3_instanced_mesh *rest[4] = { dots, seam, panel[0], panel[1] };
  int rn[4] = { dots_n, seam_n, panel_n[0], panel_n[1] };
  for (int k = 0; k < 4; k++) {
    rest[k]->count = rn[k];
    if (rest[k]->instance_matrix) rest[k]->instance_matrix->version++;
  }
}
