/* The track as drawn: every piece built in code from the same path the train follows (sim_seg_point), so the wheels
 * sit on the rails: a bed of snowy ballast, wooden sleepers every half metre, two steel rails with a real profile.
 * One instanced set per kind of piece (two straights, four bends) holds every tile laid; a piece just laid drops in
 * with a bounce. Over a river the bed is a trestle bridge; inside a mountain the track is hidden and a stone portal
 * stands at each end. The cursors: a ring in each kid's colour round their tile and a see-through piece of what
 * they would lay (red where nothing can go). The cue: the tile to lay next glows gold with the piece shown. Switches:
 * a stand with a lever thrown the way the switch is set, and the way it is set lit gold on the rails. */
#include "game.h"

#define MAX_TILES (MAXW * ROWS + 16)
#define WEST_TILES 12 /* the line west of the board the train came in on */
enum { PT_BED, PT_SLEEPERS, PT_RAILS, PT_COUNT };
static t3_geometry *geo[PAIRS][PT_COUNT];
static t3_geometry *ghost_geo[PAIRS];
static t3_material *mat[PT_COUNT];
static t3_instanced_mesh *im[PAIRS][PT_COUNT];
static cw_node track_n;
static float drop_t[ROWS][MAXW];
static uint8_t shown_mask[ROWS][MAXW];
static t3_object *bridge_o[ROWS][MAXW], *portal_o[ROWS][MAXW][2], *stand_o[ROWS][MAXW];
static t3_object *lever_o[ROWS][MAXW];
static cw_res bridge_res, portal_res, stand_res;
static int32_t d_laid; /* pieces drawn (tests) */
static int shown_n[PAIRS][PT_COUNT];
static bool dirty;

/* ── building a piece's meshes ── */
typedef struct { float *p, *n, *c, *uv; uint32_t *i; int nv, ni, cv, ci; } mb;
static void mb_grow(mb *b, int nv, int ni) {
  if (b->nv + nv > b->cv) {
    b->cv = (b->nv + nv) * 2;
    b->p = cw_realloc(b->p, sizeof(float) * 3 * (size_t)b->cv, CW_MEM_GAME);
    b->n = cw_realloc(b->n, sizeof(float) * 3 * (size_t)b->cv, CW_MEM_GAME);
    b->c = cw_realloc(b->c, sizeof(float) * 3 * (size_t)b->cv, CW_MEM_GAME);
    b->uv = cw_realloc(b->uv, sizeof(float) * 2 * (size_t)b->cv, CW_MEM_GAME);
  }
  if (b->ni + ni > b->ci) {
    b->ci = (b->ni + ni) * 2;
    b->i = cw_realloc(b->i, sizeof(uint32_t) * (size_t)b->ci, CW_MEM_GAME);
  }
}
static int mb_v(mb *b, float x, float y, float z, float nx, float ny, float nz, float r, float g, float bl) {
  mb_grow(b, 1, 0);
  int k = b->nv++;
  b->p[k * 3] = x, b->p[k * 3 + 1] = y, b->p[k * 3 + 2] = z;
  b->n[k * 3] = nx, b->n[k * 3 + 1] = ny, b->n[k * 3 + 2] = nz;
  b->c[k * 3] = r, b->c[k * 3 + 1] = g, b->c[k * 3 + 2] = bl;
  b->uv[k * 2] = x * 0.6f, b->uv[k * 2 + 1] = z * 0.6f;
  return k;
}
/* a quad wound the other way (the path's strips are built left to right along the way: their front faces up) */
static void mb_qr(mb *b, int a, int c, int d, int e);
static void mb_q(mb *b, int a, int c, int d, int e) {
  mb_grow(b, 0, 6);
  b->i[b->ni++] = (uint32_t)a, b->i[b->ni++] = (uint32_t)c, b->i[b->ni++] = (uint32_t)d;
  b->i[b->ni++] = (uint32_t)a, b->i[b->ni++] = (uint32_t)d, b->i[b->ni++] = (uint32_t)e;
}
static void mb_qr(mb *b, int a, int c, int d, int e) { mb_q(b, a, e, d, c); }
static t3_geometry *mb_geo(mb *b) {
  t3_geometry *g = t3_geometry_new();
  t3_attribute *a = t3_attribute_new(T3_FLOAT32, b->p, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, a), t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->n, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, a), t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->c, b->nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, a), t3_release(a);
  a = t3_attribute_new(T3_FLOAT32, b->uv, b->nv, 2);
  t3_geometry_set_attribute(g, T3_ATTR_UV, a), t3_release(a);
  a = t3_attribute_new(T3_UINT32, b->i, b->ni, 1);
  t3_geometry_set_index(g, a), t3_release(a);
  t3_geometry_compute_bounding_box(g);
  t3_geometry_compute_bounding_sphere(g);
  cw_free(b->p), cw_free(b->n), cw_free(b->c), cw_free(b->uv), cw_free(b->i);
  memset(b, 0, sizeof *b);
  return g;
}
/* a box (centre, half sizes) turned by yaw about y, with its own colour */
static void mb_box(mb *b, float cx, float cy, float cz, float hx, float hy, float hz, float yaw, float r, float g, float bl) {
  float cs = cw_cos(yaw), sn = cw_sin(yaw);
  static const float F[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
  for (int f = 0; f < 6; f++) {
    if (f == 3) continue; /* (the underside is never seen) */
    float n[3] = { F[f][0], F[f][1], F[f][2] };
    /* two axes across the face */
    float u[3], v[3];
    if (n[0] != 0) u[0] = 0, u[1] = 1, u[2] = 0, v[0] = 0, v[1] = 0, v[2] = 1;
    else if (n[1] != 0) u[0] = 1, u[1] = 0, u[2] = 0, v[0] = 0, v[1] = 0, v[2] = 1;
    else u[0] = 1, u[1] = 0, u[2] = 0, v[0] = 0, v[1] = 1, v[2] = 0;
    int idx[4];
    static const float S[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    float shade = f == 2 ? 1.0f : 0.86f;
    for (int k = 0; k < 4; k++) {
      float lx = (n[0] + u[0] * S[k][0] + v[0] * S[k][1]) * hx, ly = (n[1] + u[1] * S[k][0] + v[1] * S[k][1]) * hy, lz = (n[2] + u[2] * S[k][0] + v[2] * S[k][1]) * hz;
      float wx = lx * cs - lz * sn, wz = lx * sn + lz * cs;
      float nx = n[0] * cs - n[2] * sn, nz = n[0] * sn + n[2] * cs;
      idx[k] = mb_v(b, cx + wx, cy + ly, cz + wz, nx, n[1], nz, r * shade, g * shade, bl * shade);
    }
    /* wind the face to face out */
    float ax = b->p[idx[1] * 3] - b->p[idx[0] * 3], ay = b->p[idx[1] * 3 + 1] - b->p[idx[0] * 3 + 1], az = b->p[idx[1] * 3 + 2] - b->p[idx[0] * 3 + 2];
    float bx = b->p[idx[2] * 3] - b->p[idx[0] * 3], by = b->p[idx[2] * 3 + 1] - b->p[idx[0] * 3 + 1], bz = b->p[idx[2] * 3 + 2] - b->p[idx[0] * 3 + 2];
    float cx2 = ay * bz - az * by, cy2 = az * bx - ax * bz, cz2 = ax * by - ay * bx;
    float nxw = n[0] * cs - n[2] * sn, nzw = n[0] * sn + n[2] * cs;
    if (cx2 * nxw + cy2 * n[1] + cz2 * nzw > 0) mb_q(b, idx[0], idx[1], idx[2], idx[3]);
    else mb_q(b, idx[0], idx[3], idx[2], idx[1]);
  }
}
static float hashf(int a, int b) {
  uint32_t h = (uint32_t)a * 2654435761u ^ (uint32_t)b * 40503u;
  h = (h ^ (h >> 15)) * 2246822519u;
  return (float)((h ^ (h >> 13)) & 0xffff) / 65535.0f;
}

/* a point along a pair's path in the tile's own frame (centre at 0) */
static void path_at(int p, float d, float *x, float *z, float *h) {
  sim_seg s = { 0, 0, PAIR_SIDES[p][0], PAIR_SIDES[p][1] };
  sim_seg_point(&s, d, x, z, h);
  *x -= TILE * 0.5f, *z -= TILE * 0.5f;
}

#define BED_Y 0.14f
#define SLEEPER_TOP 0.24f
static void build_piece(int p) {
  sim_seg s = { 0, 0, PAIR_SIDES[p][0], PAIR_SIDES[p][1] };
  float len = sim_seg_len(&s);
  int steps = (PAIR_SIDES[p][0] + 2) % 4 == PAIR_SIDES[p][1] ? 4 : 14;
  /* the bed: a low ridge of snowy gravel with sloped shoulders */
  mb b = { 0 };
  static const float PROF[5][2] = { { -1.35f, -0.04f }, { -0.95f, BED_Y }, { 0, BED_Y + 0.01f }, { 0.95f, BED_Y }, { 1.35f, -0.04f } };
  int rows[64][5];
  for (int k = 0; k <= steps; k++) {
    float x, z, h;
    path_at(p, len * (float)k / (float)steps, &x, &z, &h);
    float rx = -cw_sin(h), rz = cw_cos(h); /* to the right of the way */
    for (int j = 0; j < 5; j++) {
      float o = PROF[j][0], y = PROF[j][1];
      float n = hashf(k * 7 + j, p);
      float shade = 0.5f + 0.1f * n, snow = j == 0 || j == 4 ? 0.85f : 0.25f + 0.15f * n;
      float r = shade * (1 - snow) + 0.92f * snow, g = shade * 0.98f * (1 - snow) + 0.95f * snow, bl = shade * 0.95f * (1 - snow) + 1.0f * snow;
      float ny = j == 2 ? 1 : 0.8f, ns = j < 2 ? -0.6f : j > 2 ? 0.6f : 0;
      rows[k][j] = mb_v(&b, x + rx * o, y, z + rz * o, rx * ns, ny, rz * ns, r, g, bl);
    }
  }
  for (int k = 0; k < steps; k++)
    for (int j = 0; j < 4; j++) mb_qr(&b, rows[k][j], rows[k + 1][j], rows[k + 1][j + 1], rows[k][j + 1]);
  geo[p][PT_BED] = mb_geo(&b);
  /* the sleepers: every half metre, each its own shade of weathered wood */
  int n = (int)(len / 0.5f);
  for (int k = 0; k < n; k++) {
    float x, z, h, d = (len / (float)n) * ((float)k + 0.5f);
    path_at(p, d, &x, &z, &h);
    float w = hashf(k, p * 3 + 1);
    mb_box(&b, x, SLEEPER_TOP - 0.05f, z, 0.11f, 0.05f, 0.75f, -h + 1.5708f * 0 + (float)(w - 0.5f) * 0.04f, 0.42f + 0.1f * w, 0.27f + 0.06f * w, 0.16f + 0.04f * w);
  }
  geo[p][PT_SLEEPERS] = mb_geo(&b);
  /* the rails: a foot, a web and a head, swept along the path at half a metre each side */
  static const float RP[8][2] = { { -0.06f, 0 }, { 0.06f, 0 }, { 0.06f, 0.014f }, { 0.016f, 0.02f }, { 0.016f, 0.05f }, { 0.034f, 0.055f }, { 0.034f, 0.08f }, { -0.034f, 0.08f } };
  /* (mirrored to close the profile: x < 0 half) */
  float prof[14][2];
  int np = 0;
  for (int j = 0; j < 8; j++) prof[np][0] = RP[j][0], prof[np][1] = RP[j][1], np++;
  prof[np][0] = -0.034f, prof[np][1] = 0.055f, np++;
  prof[np][0] = -0.016f, prof[np][1] = 0.05f, np++;
  prof[np][0] = -0.016f, prof[np][1] = 0.02f, np++;
  prof[np][0] = -0.06f, prof[np][1] = 0.014f, np++;
  for (int side = -1; side <= 1; side += 2) {
    int ring[64][14];
    for (int k = 0; k <= steps; k++) {
      float x, z, h;
      path_at(p, len * (float)k / (float)steps, &x, &z, &h);
      float rx = -cw_sin(h), rz = cw_cos(h);
      float cx = x + rx * 0.5f * (float)side, cz = z + rz * 0.5f * (float)side;
      for (int j = 0; j < np; j++) {
        float o = prof[j][0], y = SLEEPER_TOP + prof[j][1];
        /* the normal: outward from the profile's middle, the top up */
        float nx = prof[j][0], ny = prof[j][1] - 0.04f, l = sqrtf(nx * nx + ny * ny);
        nx /= l, ny /= l;
        float top = prof[j][1] > 0.075f ? 1.0f : 0.0f;
        float c = 0.55f + 0.35f * top;
        ring[k][j] = mb_v(&b, cx + rx * o, y, cz + rz * o, rx * nx, ny, rz * nx, c, c * 0.97f, c * 0.95f);
      }
    }
    for (int k = 0; k < steps; k++)
      for (int j = 0; j < np; j++) {
        int j2 = (j + 1) % np;
        mb_qr(&b, ring[k][j], ring[k][j2], ring[k + 1][j2], ring[k + 1][j]);
      }
  }
  geo[p][PT_RAILS] = mb_geo(&b);
  /* the ghost: a flat ribbon of the sleepers' width with the two rails as raised lines (a see-through shape) */
  for (int k = 0; k <= steps; k++) {
    float x, z, h;
    path_at(p, len * (float)k / (float)steps, &x, &z, &h);
    float rx = -cw_sin(h), rz = cw_cos(h);
    mb_v(&b, x - rx * 0.8f, 0.3f, z - rz * 0.8f, 0, 1, 0, 1, 1, 1);
    mb_v(&b, x + rx * 0.8f, 0.3f, z + rz * 0.8f, 0, 1, 0, 1, 1, 1);
  }
  for (int k = 0; k < steps; k++) mb_qr(&b, k * 2, k * 2 + 2, k * 2 + 3, k * 2 + 1);
  ghost_geo[p] = mb_geo(&b);
}

/* the ghost and ring materials of each seat, the cue's, and a red one for "nothing can go here" */
static t3_material *m_ghost[SEATS + 2], *m_ring[SEATS + 2], *m_xray[SEATS + 2];
static t3_mesh *ghost[SEATS + 1], *ring_o[SEATS + 1], *ghost_x[SEATS + 1];
static t3_geometry *ring_geo, *arrow_geo;
static t3_mesh *sw_glow[ROWS][MAXW];

/* swap a mesh's geometry or material, keeping the references right */
static void set_geo(t3_mesh *m, t3_geometry *g) {
  if (m->geometry == g) return;
  t3_retain(g);
  t3_release(m->geometry);
  m->geometry = g;
}
static void set_mat(t3_mesh *m, t3_material *x) {
  if (m->materials[0] == x) return;
  t3_retain(x);
  t3_release(m->materials[0]);
  m->materials[0] = x;
}
static t3_material *glow_mat(uint32_t col, float opacity, bool xray) {
  t3_material *m = t3_mesh_basic_material_new(col);
  m->transparent = true, m->opacity = opacity, m->depth_write = false;
  if (xray) m->depth_test = false;
  return m;
}

/* a rounded square frame round a tile, flat, a hand over the snow */
static t3_geometry *ring_geometry(void) {
  mb b = { 0 };
  int N = 48;
  float R0 = TILE * 0.5f - 0.32f, R1 = TILE * 0.5f - 0.08f;
  for (int k = 0; k <= N; k++) {
    float a = 6.2831853f * (float)k / (float)N;
    /* a superellipse: a square with round corners */
    float c = cw_cos(a), s = cw_sin(a);
    float e = powf(powf(fabsf(c), 6) + powf(fabsf(s), 6), -1.0f / 6.0f);
    mb_v(&b, c * e * R0, 0, s * e * R0, 0, 1, 0, 1, 1, 1);
    mb_v(&b, c * e * R1, 0, s * e * R1, 0, 1, 0, 1, 1, 1);
  }
  for (int k = 0; k < N; k++) mb_qr(&b, k * 2, k * 2 + 1, k * 2 + 3, k * 2 + 2);
  return mb_geo(&b);
}

void track_init(void) {
  t3_material *bed = t3_mesh_standard_material_new(0xffffff);
  bed->vertex_colors = true, bed->roughness = 0.95f;
  cw_res_texture_set_srgb("textures/snow_c.png", true);
  t3_texture *st = cw_res_texture(cw_res_load("textures/snow_c.png", CW_RES_TEXTURE));
  if (st) t3_material_set_map(bed, st);
  t3_material *wood = t3_mesh_standard_material_new(0xffffff);
  wood->vertex_colors = true, wood->roughness = 0.85f;
  t3_material *steel = t3_mesh_standard_material_new(0xffffff);
  steel->vertex_colors = true, steel->roughness = 0.32f, steel->metalness = 0.85f;
  mat[PT_BED] = bed, mat[PT_SLEEPERS] = wood, mat[PT_RAILS] = steel;
  for (int p = 0; p < PAIRS; p++) build_piece(p);
  ring_geo = ring_geometry();
  for (int i = 0; i < SEATS + 2; i++) {
    uint32_t col = i < SEATS ? KIDS[i].color : i == SEATS ? 0xffd45a : 0xff4040;
    m_ghost[i] = glow_mat(col, i == SEATS ? 0.6f : 0.62f, false);
    m_xray[i] = glow_mat(col, 0.45f, true);
    m_ring[i] = glow_mat(col, 0.85f, false);
  }
  track_n = cw_node_new("Node3D", "Track");
  cw_node_add_child(world_level(), track_n);
  bridge_res = cw_res_load("models/bridge.glb", CW_RES_GLTF);
  portal_res = cw_res_load("models/portal.glb", CW_RES_GLTF);
  stand_res = cw_res_load("models/switchstand.glb", CW_RES_GLTF);
  cw_debug_i32("track.laid", &d_laid);
  (void)arrow_geo;
}

static void shadows(t3_object *o, bool cast) {
  o->cast_shadow = cast, o->receive_shadow = true;
  for (int k = 0; k < o->child_count; k++) shadows(o->children[k], cast);
}
static t3_object *place(cw_res res, float x, float y, float z, float yaw) {
  t3_object *o = cw_gltf_instantiate(res);
  if (!o) CW_FATAL("train: a track model did not load");
  t3_object_set_position(o, x, y, z);
  t3_object_set_rotation(o, 0, yaw, 0);
  shadows(o, true);
  t3_object_add(cw_node3d_object(track_n), o);
  t3_release(o);
  return o;
}
static t3_object *find_child(t3_object *o, const char *name) {
  if (o->name && !strcmp(o->name, name)) return o;
  for (int k = 0; k < o->child_count; k++) {
    t3_object *f = find_child(o->children[k], name);
    if (f) return f;
  }
  return NULL;
}

static const sim_game *G_;
void track_build(const sim_game *G) {
  G_ = G;
  /* a fresh set under the board's node (freed with it) */
  if (cw_node_valid(track_n)) cw_node_free(track_n);
  track_n = cw_node_new("Node3D", "Track");
  cw_node_add_child(world_board(), track_n);
  memset(drop_t, 0, sizeof drop_t), memset(shown_mask, 0, sizeof shown_mask);
  memset(bridge_o, 0, sizeof bridge_o), memset(portal_o, 0, sizeof portal_o), memset(stand_o, 0, sizeof stand_o), memset(lever_o, 0, sizeof lever_o);
  memset(sw_glow, 0, sizeof sw_glow);
  for (int p = 0; p < PAIRS; p++)
    for (int k = 0; k < PT_COUNT; k++) {
      im[p][k] = t3_instanced_mesh_new(geo[p][k], mat[k], MAX_TILES);
      shown_n[p][k] = MAX_TILES; /* (fold every instance at the first fill) */
      t3_sphere bs = { { (float)G->L.w * TILE * 0.5f - 20, 0, (float)ROWS * TILE * 0.5f }, (float)G->L.w * TILE + 60 };
      t3_instanced_mesh_set_bounding_sphere(im[p][k], &bs);
      dirty = true;
      im[p][k]->mesh.base.receive_shadow = true;
      im[p][k]->mesh.base.cast_shadow = k != PT_BED;
      im[p][k]->mesh.base.frustum_culled = false;
      t3_object_add(cw_node3d_object(track_n), &im[p][k]->mesh.base);
      t3_release(&im[p][k]->mesh.base);
    }
  for (int i = 0; i <= SEATS; i++) {
    ghost[i] = t3_mesh_new(ghost_geo[0], m_ghost[i]);
    ghost_x[i] = t3_mesh_new(ghost_geo[0], m_xray[i]);
    ring_o[i] = t3_mesh_new(ring_geo, m_ring[i]);
    t3_mesh *ms[3] = { ghost[i], ghost_x[i], ring_o[i] };
    for (int k = 0; k < 3; k++) {
      ms[k]->base.visible = false, ms[k]->base.cast_shadow = false, ms[k]->base.frustum_culled = false;
      ms[k]->base.render_order = 10 + i;
      t3_object_add(cw_node3d_object(track_n), &ms[k]->base);
      t3_release(&ms[k]->base);
    }
  }
  /* the switch stands, the switches' glow */
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < G->L.w; c++) {
      const sim_tile *t = &G->L.t[r][c];
      if (!sim_is_switch(t)) continue;
      t3_vec3 p = tile_pos(c, r);
      /* beside the track on the side away from the bend */
      bool bend_n = (t->mask & (1 << P_NW | 1 << P_EN)) != 0;
      float sz = bend_n ? 1.45f : -1.45f;
      stand_o[r][c] = place(stand_res, p.x, world_ground(p.x, p.z + sz), p.z + sz, bend_n ? 0 : 3.14159f);
      lever_o[r][c] = find_child(stand_o[r][c], "lever");
      sw_glow[r][c] = t3_mesh_new(ghost_geo[0], m_ghost[SEATS]);
      sw_glow[r][c]->base.cast_shadow = false, sw_glow[r][c]->base.frustum_culled = false, sw_glow[r][c]->base.render_order = 5;
      t3_object_set_position(&sw_glow[r][c]->base, p.x, 0.04f, p.z);
      t3_object_add(cw_node3d_object(track_n), &sw_glow[r][c]->base);
      t3_release(&sw_glow[r][c]->base);
    }
}

void track_drop(int c, int r) {
  if (c >= 0 && c < MAXW && r >= 0 && r < ROWS) drop_t[r][c] = 0.0001f;
}

/* the instances: every laid piece of every kind, where it is now (a dropping piece falls and bounces) */
static void fill(const sim_game *G) {
  int n[PAIRS][PT_COUNT];
  memset(n, 0, sizeof n);
  t3_mat4 m;
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < G->L.w; c++) {
      const sim_tile *t = &G->L.t[r][c];
      if (!t->mask) continue;
      float y = 0;
      float dt = drop_t[r][c];
      if (dt > 0) { /* falls from a metre and a half, lands, a little bounce */
        float k = dt / 0.42f;
        y = k < 0.6f ? 1.5f * (1 - (k / 0.6f) * (k / 0.6f)) : 0.18f * cw_sin((k - 0.6f) / 0.4f * 3.14159f);
      }
      bool river = t->terrain == T_RIVER, mount = t->terrain == T_MOUNT;
      for (int p = 0; p < PAIRS; p++) {
        if (!(t->mask & (1 << p))) continue;
        for (int k = 0; k < PT_COUNT; k++) {
          if (mount) continue;
          if (k == PT_BED && river) continue;
          t3_vec3 at = tile_pos(c, r);
          at.y = y + (k == PT_BED ? 0.002f * (float)p : 0);
          t3_mat4_compose(&m, at, (t3_quat){ 0, 0, 0, 1 }, (t3_vec3){ 1, 1, 1 });
          if (n[p][k] < MAX_TILES) t3_instanced_mesh_set_matrix_at(im[p][k], n[p][k]++, &m);
        }
      }
    }
  /* the sidings at the stations, where the toy wagons wait (short, on the south side of the platform's track) */
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < G->L.w; c++) {
      if (G->L.t[r][c].terrain != T_STATION) continue;
      for (int q = PT_SLEEPERS; q <= PT_RAILS; q++) {
        t3_vec3 at = tile_pos(c, r);
        at.y = 0, at.z += 2.1f;
        t3_mat4_compose(&m, at, (t3_quat){ 0, 0, 0, 1 }, (t3_vec3){ 0.8f, 1, 0.85f });
        if (n[P_EW][q] < MAX_TILES) t3_instanced_mesh_set_matrix_at(im[P_EW][q], n[P_EW][q]++, &m);
      }
    }
  /* the line in from the west */
  for (int k = 0; k < WEST_TILES; k++)
    for (int q = 0; q < PT_COUNT; q++) {
      t3_vec3 at = tile_pos(-1 - k, G->L.start_r);
      at.y = 0;
      t3_mat4_compose(&m, at, (t3_quat){ 0, 0, 0, 1 }, (t3_vec3){ 1, 1, 1 });
      if (n[P_EW][q] < MAX_TILES) t3_instanced_mesh_set_matrix_at(im[P_EW][q], n[P_EW][q]++, &m);
    }
  /* (the rest of each set folded to nothing: every instance is drawn, the unused ones with no size) */
  t3_mat4 zero;
  t3_mat4_compose(&zero, (t3_vec3){ 0, -50, 0 }, (t3_quat){ 0, 0, 0, 1 }, (t3_vec3){ 0, 0, 0 });
  d_laid = 0;
  for (int p = 0; p < PAIRS; p++) {
    for (int k = 0; k < PT_COUNT; k++) {
      for (int i = n[p][k]; i < shown_n[p][k]; i++) t3_instanced_mesh_set_matrix_at(im[p][k], i, &zero);
      shown_n[p][k] = n[p][k];
      im[p][k]->instance_matrix->version++;
    }
    d_laid += n[p][PT_RAILS];
  }
}

static float glow_t;
static flash_meter fm_cue;
int32_t g_cue_shown;
void track_tick(const sim_game *G, float dt) {
  static bool inited;
  if (!inited) inited = true, flash_init(&fm_cue, "cue");
  G_ = G;
  glow_t += dt;
  bool moving = false;
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < G->L.w; c++) {
      if (drop_t[r][c] > 0) {
        drop_t[r][c] += dt;
        moving = true;
        if (drop_t[r][c] > 0.42f) drop_t[r][c] = 0;
      }
      const sim_tile *t = &G->L.t[r][c];
      if (t->mask != shown_mask[r][c]) {
        moving = true;
        shown_mask[r][c] = t->mask;
        t3_vec3 p = tile_pos(c, r);
        /* a bridge over the river */
        if (t->terrain == T_RIVER) {
          if (t->mask && !bridge_o[r][c]) bridge_o[r][c] = place(bridge_res, p.x, 0, p.z, 0);
          if (!t->mask && bridge_o[r][c]) t3_object_remove(cw_node3d_object(track_n), bridge_o[r][c]), bridge_o[r][c] = NULL;
        }
        /* a portal where a tunnel comes out of the mountain's face */
        if (t->terrain == T_MOUNT)
          for (int e = 0; e < 2; e++) {
            int nc = c + (e ? 1 : -1);
            bool face = nc < 0 || nc >= G->L.w || G->L.t[r][nc].terrain != T_MOUNT;
            if (!face) continue;
            if (t->mask && !portal_o[r][c][e]) {
              float x = p.x + (e ? 1 : -1) * (TILE * 0.5f + 0.3f); /* (its face just outside the mountain, the rock rising behind it) */
              portal_o[r][c][e] = place(portal_res, x, -0.02f, p.z, e ? 1.5708f : -1.5708f);
            }
            if (!t->mask && portal_o[r][c][e]) t3_object_remove(cw_node3d_object(track_n), portal_o[r][c][e]), portal_o[r][c][e] = NULL;
          }
      }
      /* a switch: its lever thrown, the way it is set lit on the rails (a slow swell) */
      if (sim_is_switch(t) && sw_glow[r][c]) {
        int p = sim_pair_of_state(t);
        set_geo(sw_glow[r][c], ghost_geo[p]);
        sw_glow[r][c]->base.visible = true;
        if (lever_o[r][c]) {
          float want = t->state ? 0.6f : -0.6f;
          float cur = lever_o[r][c]->rotation.x;
          t3_object_set_rotation(lever_o[r][c], cur + (want - cur) * fminf(1, dt * 10), 0, 0);
        }
      }
    }
  if (moving || dirty) fill(G), dirty = false;
  /* the cursors: each kid's ring and the piece they would lay */
  bool play = G->state == RS_LOOK || G->state == RS_RUN;
  for (int i = 0; i < SEATS; i++) {
    const sim_seat *s = &G->s[i];
    bool on = play && (i < G->seats || G->cpu_seat[i]);
    ring_o[i]->base.visible = on;
    ghost[i]->base.visible = ghost_x[i]->base.visible = false;
    if (!on) continue;
    t3_vec3 p = tile_pos(s->c, s->r);
    float gy = fmaxf(0.0f, world_ground(p.x, p.z));
    const sim_tile *t = &G->L.t[s->r][s->c];
    bool mount = t->terrain == T_MOUNT;
    t3_object_set_position(&ring_o[i]->base, p.x, (mount ? gy : 0) + 0.06f + 0.01f * (float)i, p.z);
    float sw = 1 + 0.03f * cw_sin(glow_t * 3 + (float)i);
    ring_o[i]->base.scale = (t3_vec3){ sw, 1, sw };
    int sh[PAIRS], n = sim_shapes(G, s->c, s->r, sh);
    if (n > 0 && G->supply > 0) {
      t3_mesh *gm = mount ? ghost_x[i] : ghost[i];
      set_geo(gm, ghost_geo[sh[s->shape % n]]);
      gm->base.visible = true;
      t3_object_set_position(&gm->base, p.x, (mount ? gy : 0) + 0.02f, p.z);
    }
  }
  /* the cue: the next tile to lay (gold), a switch to throw (its stand lit), a piece in the way (red) */
  t3_mesh *cg = ghost[SEATS], *cr = ring_o[SEATS], *cx = ghost_x[SEATS];
  cg->base.visible = cr->base.visible = cx->base.visible = false;
  g_cue_shown = 0;
  float swell = flash_feed(&fm_cue, 0.5f + 0.5f * cw_sin(glow_t * 2.6f));
  if (play && G->cue_c >= 0) {
    t3_vec3 p = tile_pos(G->cue_c, G->cue_r);
    const sim_tile *t = &G->L.t[G->cue_r][G->cue_c];
    bool mount = t->terrain == T_MOUNT;
    float gy = mount ? fmaxf(0.0f, world_ground(p.x, p.z)) : 0;
    cr->base.visible = true, g_cue_shown = 1;
    set_mat(cr, m_ring[G->cue_pair == -2 ? SEATS + 1 : SEATS]);
    t3_object_set_position(&cr->base, p.x, gy + 0.05f, p.z);
    float sc = 0.86f + 0.06f * swell;
    cr->base.scale = (t3_vec3){ sc, 1, sc };
    m_ring[SEATS]->opacity = 0.55f + 0.35f * swell;
    if (G->cue_pair >= 0) {
      t3_mesh *gm = mount ? cx : cg;
      set_geo(gm, ghost_geo[G->cue_pair]);
      gm->base.visible = true;
      t3_object_set_position(&gm->base, p.x, gy + 0.03f, p.z);
      m_ghost[SEATS]->opacity = 0.3f + 0.3f * swell;
    }
  }
}

void track_warm(bool on) {
  /* the warm-up draws every ghost and ring at once */
  for (int i = 0; i <= SEATS; i++) {
    if (!ghost[i]) continue;
    ghost[i]->base.visible = ghost_x[i]->base.visible = ring_o[i]->base.visible = on;
  }
}
