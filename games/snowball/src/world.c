/* snowball: the yard in the scene, and everything moved from the simulation each frame (render side only). The
 * scene file (assets/scenes/main.cwscene) holds the camera, the sun, the cool fill, the sky and the post stack; the
 * yard, its dressing, the snowmen, the snowballs, the stars and the gifts are built here from models.c. */
#include <math.h>
#include "cartwheel/profile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/math.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/render2d.h"
#include "cartwheel/resource.h"
#include "cartwheel/scene.h"
#include "cartwheel/surface.h"
#include "mesh.h"
#include "world.h"
#include "hud.h"

#define PI_F 3.14159265f
#define PRINTS 192
#define TRAIL 7        /* puffs behind each snowball */
#define PATH 96        /* the tracked throw's path, ticks */

int32_t g_world_stats[8];
/* the throw check's measurements (debug fields, world_debug_fields): the last throw of one seat followed tick by tick */
static struct {
  int32_t track[10]; /* 0 state (0 none, 1 flying, 2 done), 1 ticks flown, 2 ticks the ball was in the frame, 3 its peak over
                      * the launch (cm), 4 its smallest radius on the screen (px of 1080), 5 how it ended (0 the snow,
                      * 1 a wall or a fir, 2 a snowman), 6 the target (-1), 7 launch height (cm), 8 the seat followed,
                      * 9 the shadow under it every tick (1) */
  int32_t path[PATH * 2]; /* its place on the screen each tick (px of 1920 x 1080) */
  int32_t hit[6];   /* the last hit on anyone: 0 victim (-1), 1 largest lean (mrad), 2 slid back (cm) over the next
                     * 40 ticks, 3 its size now (% of whole), 4 ticks since, 5 big ball (1) */
  int ball;
  float hx, hz;
} T = { .track = { 0, 0, 0, 0, 0, -1, -1, 0, 0, 0 }, .hit = { -1, 0, 0, 100, 0, 0 }, .ball = -1 };

typedef struct fort_view {
  t3_object *root, *decor;
  bool decor_top;        /* it sits on the top row (else in the front face) */
  t3_object *brick[2][8];
  int n;                 /* bricks a row */
  float h[2];            /* each row's height now (0..1), eased toward the wall's hp */
} fort_view;

static struct {
  bool ready;
  cw_node node, camera;
  t3_object *yard;
  snowman_model sm[MAXP];
  t3_object *ring[MAXP];
  float face[MAXP], hop[MAXP], glow[MAXP], flop_dir[MAXP], grin[MAXP], eye_k[MAXP];
  t3_object *ball[MAXB];
  t3_instanced_mesh *ball_shadow, *trail;
  t3_vec3 trail_at[MAXB][TRAIL];
  int trail_n[MAXB];
  float trail_t[MAXB];
  float tilt_max[MAXP]; /* the hit reaction's largest lean (radians), since the last hit */
  t3_object *star[MAXS], *star_mark[MAXS];
  t3_object *gift[MAXG][GIFT_KINDS];
  fort_view fort[MAXF];
  t3_instanced_mesh *prints;
  float print_age[PRINTS];
  t3_vec3 print_at[PRINTS];
  float print_yaw[PRINTS], print_w[PRINTS], print_l[PRINTS];
  int print_i, side[MAXP];
  float time;
  int pose;
  /* the camera: it frames the snowmen (close when they bunch, wider as they spread), smoothly, never shaking */
  bool cam_set;
  t3_vec3 cam_at;
  float cam_dist, cam_pitch;
  /* the awards: the snowmen hop onto a snow podium on the pond and cheer */
  bool awards;
  float awards_t;
  t3_object *podium[MAXP];
  float podium_x[MAXP], podium_h[MAXP];
  t3_vec3 awards_from[MAXP];
  /* the storm: 0 clear, 1 the storm's grey light (eased) */
  float storm_k;
  cw_node sky, env, fill;
} W;

#define CAM_FOV 36.0f
#define CAM_PITCH 0.68f   /* radians below level */
#define CAM_NEAR 8.2f     /* the closest it comes (the snowmen big) */
#define PODIUM_Z 3.95f  /* the awards' podium: in front of the near wall, the yard behind it */
#define CAM_FAR 13.8f     /* the widest it goes: snowmen far apart stay big enough to read; one out of the frame gets a
                           * chip at the screen's edge (hud.c) */

static t3_object *put(t3_object *o, float x, float y, float z, float yaw, float s) {
  o->position = (t3_vec3){ x, y, z };
  o->scale = (t3_vec3){ s, s, s };
  t3_object_set_rotation(o, 0, yaw, 0);
  t3_object_add(W.yard, o);
  t3_release(o);
  return o;
}

/* the tallest point of an object's meshes (its own space, scale 1): for sizing a loaded model */
static void mesh_bounds(t3_object *o, float *ymin, float *ymax) {
  if (o->type == T3_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    t3_geometry_compute_bounding_box(m->geometry);
    float lo = m->geometry->bounding_box.min.y + o->position.y, hi = m->geometry->bounding_box.max.y + o->position.y;
    if (lo < *ymin) *ymin = lo;
    if (hi > *ymax) *ymax = hi;
  }
  for (int i = 0; i < o->child_count; i++) mesh_bounds(o->children[i], ymin, ymax);
}

static void shadows(t3_object *o, bool cast, bool receive) {
  o->cast_shadow = cast, o->receive_shadow = receive;
  for (int i = 0; i < o->child_count; i++) shadows(o->children[i], cast, receive);
}

static t3_object *fir(float height, float *got) {
  cw_res r = cw_res_load("models/fir.glb", CW_RES_GLTF);
  if (!cw_res_is_ready(r)) CW_FATAL("snowball: models/fir.glb did not load");
  t3_object *t = cw_gltf_instantiate(r);
  float lo = 1e9f, hi = -1e9f;
  mesh_bounds(t, &lo, &hi);
  t3_object *g = t3_group_new();
  float k = height / (hi - lo);
  t->scale = (t3_vec3){ k, k, k };
  t->position.y = -lo * k;
  shadows(t, true, true);
  t3_object_add(g, t);
  t3_release(t);
  if (got) *got = height;
  return g;
}

static float seg_dist(float x, float z, float ax, float az, float bx, float bz) {
  float dx = bx - ax, dz = bz - az, t = cw_clampf(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz), 0, 1);
  float px = ax + dx * t - x, pz = az + dz * t - z;
  return sqrtf(px * px + pz * pz);
}

/* how trodden the snow is at (x, z), 0..1 */
static float path_amount(float x, float z) {
  float rx = x / (POND_RX + 0.95f), rz = z / (POND_RZ + 0.95f);
  float d = fabsf(sqrtf(rx * rx + rz * rz) - 1) * 2.4f;
  static const float C[4][2] = { { -5.6f, -2.8f }, { 5.6f, -2.8f }, { -5.6f, 2.8f }, { 5.6f, 2.8f } };
  for (int k = 0; k < 4; k++) {
    float ex = C[k][0] * 0.42f, ez = C[k][1] * 0.75f;
    d = fminf(d, seg_dist(x, z, C[k][0], C[k][1], ex, ez) * 1.1f);
    float sx = x - C[k][0], sz = z - C[k][1];
    d = fminf(d, fmaxf(0, sqrtf(sx * sx + sz * sz) - 0.6f));
  }
  float wob = mb_noise3(x * 0.9f, 3, z * 0.9f, 31) * 0.18f;
  float p = 1 - cw_smoothstep(0.2f, 0.95f, d + wob);
  return p * (0.75f + 0.25f * mb_noise3(x * 2.2f, 5, z * 2.2f, 41));
}

/* the cottage's windows: warm lamplight inside, glowing amber (the glass material of tools/build-cottage.py) */
static void warm_windows(t3_object *o, int *n) {
  if (o->type == T3_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    for (int k = 0; k < m->material_count; k++) {
      t3_material *mt = m->materials[k];
      if (!mt->name || strcmp(mt->name, "glass") != 0) continue;
      /* a deep amber base, so the sun cannot wash it pale, and a lamp-warm glow that keeps its colour */
      mt->color = (t3_color){ 0.06f, 0.025f, 0.0f };
      mt->emissive = (t3_color){ 1.0f, 0.4f, 0.06f };
      mt->emissive_intensity = 1.25f;
      mt->roughness = 0.6f;
      mt->version++;
      (*n)++;
    }
  }
  for (int i = 0; i < o->child_count; i++) warm_windows(o->children[i], n);
}

/* the cottage: built in Blender (tools/build-cottage.py), its floor at y = 0, its front toward the yard */
static t3_object *cottage(void) {
  cw_res r = cw_res_load("models/cottage.glb", CW_RES_GLTF);
  if (!cw_res_is_ready(r)) CW_FATAL("snowball: models/cottage.glb did not load");
  t3_object *t = cw_gltf_instantiate(r);
  shadows(t, true, true);
  int n = 0;
  warm_windows(t, &n);
  if (!n) CW_FATAL("snowball: models/cottage.glb has no glass material");
  return t;
}

/* the ground: snow over the yard, rising into soft drifts past its edges */
static void ground(void) {
  mb b;
  mb_init(&b);
  const int NX = 176, NZ = 128;
  const float SX = 44, SZ = 34, Z0 = -19;
  for (int j = 0; j <= NZ; j++)
    for (int i = 0; i <= NX; i++) {
      float x = -SX * 0.5f + SX * (float)i / NX, z = Z0 + SZ * (float)j / NZ;
      float ox = fabsf(x) - (HX + 0.6f), oz = z < 0 ? -z - (HZ + 0.6f) : z - (HZ + 1.2f);
      float out = fmaxf(ox, oz);
      float y = out > 0 ? cw_smoothstep(0, 5, out) * 0.9f : 0;
      y += mb_noise3(x * 0.35f, 0, z * 0.35f, 3) * 0.12f * cw_smoothstep(-1, 2, out);
      float k = 1 - 0.04f * (mb_noise3(x * 0.2f, 1, z * 0.2f, 9) * 0.5f + 0.5f);
      /* trodden paths: a ring round the pond, a track from each corner to it, a worn patch where each snowman starts;
       * packed snow is a touch lower, bluer and smoother */
      float path = out > 0 ? 0 : path_amount(x, z);
      y -= path * 0.035f;
      float grain = 0.8f + 0.2f * mb_noise3(x * 6.0f, 7, z * 6.0f, 51); /* trodden: uneven, little dents */
      float r = k * (0.91f - path * 0.72f * grain), g = k * (0.96f - path * 0.43f * grain), bb = 1 - path * 0.07f * grain;
      /* drifts outside the yard catch more light on their tops */
      if (out > 0) { float lift = cw_smoothstep(0, 3, out) * 0.03f; r += lift, g += lift; }
      mb_color(&b, r, g, bb);
      /* Bend both texture axes independently so a ridge in the normal map
       * never comes back in exactly the same shape across the yard. */
      float u = x / 3.5f + 0.24f * mb_noise3(x * 0.45f, 3, z * 0.35f, 39);
      float v = z / 3.5f + 0.19f * mb_noise3(x * 0.3f, 5, z * 0.54f, 45);
      mb_vertex(&b, x, y, z, 0, 1, 0, u, v);
    }
  for (int j = 0; j < NZ; j++)
    for (int i = 0; i < NX; i++) {
      int a = j * (NX + 1) + i, c = a + NX + 1;
      mb_tri(&b, a, c, a + 1);
      mb_tri(&b, a + 1, c, c + 1);
    }
  t3_geometry *g = mb_geometry(&b, true);
  mb_free(&b);
  t3_mesh *m = t3_mesh_new(g, models_ground_material());
  m->base.receive_shadow = true;
  t3_object_add(W.yard, &m->base);
  t3_release(m), t3_release(g);
  /* the frozen pond: glossy ice in a rim of heaped snow */
  mb_init(&b);
  /* Deep blue at the centre and cloudy turquoise where snow freezes into the bank.
   * Sample the colour in yard space so the pieces of frost never tile or form spokes. */
  enum { RINGS = 32, SIDES = 112 };
  mb_color(&b, 0.15f, 0.6f, 1);
  int centre = mb_vertex(&b, 0, 0.012f, 0, 0, 1, 0, 0.5f, 0.5f);
  for (int j = 1; j <= RINGS; j++) {
    float r = (float)j / RINGS;
    for (int i = 0; i < SIDES; i++) {
      float a = (float)i / SIDES * 2 * PI_F;
      float x = r * cosf(a) * POND_RX, z = r * sinf(a) * POND_RZ;
      float cloud = mb_noise3(x * 3, 1, z * 3, 67);
      float vein = mb_noise3(x * 1.8f + cloud * 0.35f, 5, z * 0.88f, 29);
      float lace = 1 - cw_smoothstep(0, 0.09f, fabsf(vein));
      float frost = cw_smoothstep(0.36f, 1.08f, r + cloud * 0.28f);
      frost += (1 - frost) * r * (0.48f * lace + 0.16f * (cloud + 1));
      mb_color(&b, 0.15f + frost * 0.84f, 0.6f + frost * 0.4f + cloud * 0.06f, 1);
      int v = mb_vertex(&b, x, 0.012f, z, 0, 1, 0, 0.5f + 0.5f * x / POND_RX, 0.5f + 0.5f * z / POND_RX);
      int next = v + 1 - (i == SIDES - 1 ? SIDES : 0);
      if (j == 1) mb_tri(&b, centre, next, v);
      else {
        mb_tri(&b, v - SIDES, next, v);
        mb_tri(&b, v - SIDES, next - SIDES, next);
      }
    }
  }
  g = mb_geometry(&b, false);
  mb_free(&b);
  m = t3_mesh_new(g, models_ice_material());
  m->base.receive_shadow = true;
  t3_object_add(W.yard, &m->base);
  t3_release(m), t3_release(g);
  { /* the bank round the ice: a soft roll of heaped snow, lumpy */
    enum { N = 97 };
    float pts[N * 3], rad[N];
    for (int i = 0; i < N; i++) {
      float a = (float)i / (N - 1) * 2 * PI_F;
      pts[i * 3] = cosf(a) * (POND_RX + 0.08f), pts[i * 3 + 1] = 0, pts[i * 3 + 2] = sinf(a) * (POND_RZ + 0.08f);
      rad[i] = 0.2f * (1 + 0.25f * mb_noise3(cosf(a) * 3, 0, sinf(a) * 3, 17));
    }
    mb_init(&b);
    mb_color(&b, 1, 1, 1);
    int f = mb_tube(&b, pts, rad, N, 14, false);
    for (int i = f; i < b.nv; i++) {
      float *p = &b.pos[i * 3];
      p[1] = p[1] * 0.5f + 0.01f;
      if (p[1] < 0) p[1] *= 0.2f;
      float n = mb_noise3(p[0] * 4, p[1] * 4, p[2] * 4, 23);
      p[0] += n * 0.03f, p[1] += n * 0.02f, p[2] += n * 0.03f;
    }
    t3_geometry *rg = mb_geometry(&b, true);
    mb_free(&b);
    t3_mesh *rm = t3_mesh_new(rg, models_snow_material());
    rm->base.receive_shadow = rm->base.cast_shadow = true;
    t3_object_add(W.yard, &rm->base);
    t3_release(rm), t3_release(rg);
  }
}

static void forts(const sim *s) {
  for (int k = 0; k < s->nforts; k++) {
    const fort *f = &s->f[k];
    fort_view *v = &W.fort[k];
    float dx = f->x1 - f->x0, dz = f->z1 - f->z0, len = sqrtf(dx * dx + dz * dz), yaw = -atan2f(dz, dx);
    v->root = t3_group_new();
    v->root->position = (t3_vec3){ (f->x0 + f->x1) * 0.5f, 0, (f->z0 + f->z1) * 0.5f };
    t3_object_set_rotation(v->root, 0, yaw, 0);
    t3_object_add(W.yard, v->root);
    t3_release(v->root);
    t3_object *pile = model_snow_pile(len + 0.5f, 0.22f, 40 + k * 7);
    t3_object_add(v->root, pile);
    t3_release(pile);
    v->n = (int)(len / 0.46f) + 1;
    if (v->n > 8) v->n = 8;
    float bw = (len + 0.3f) / (float)v->n;
    for (int row = 0; row < 2; row++)
      for (int i = 0; i < v->n; i++) {
        float x = -len * 0.5f - 0.15f + bw * ((float)i + 0.5f) + (row ? bw * 0.5f * ((i & 1) ? 1 : -1) * 0.0f : 0);
        if (row == 1) x += (i == v->n - 1) ? -bw * 0.25f : bw * 0.25f;
        t3_object *br = model_brick(bw * 0.47f, 0.17f, 0.3f, 1000 + k * 31 + row * 13 + i);
        br->position = (t3_vec3){ x, 0.17f + (float)row * 0.33f, 0 };
        t3_object_set_rotation(br, 0, 0.05f * sinf((float)(i * 7 + row * 3 + k)), 0.03f * cosf((float)(i * 5 + k)));
        t3_object_add(v->root, br);
        t3_release(br);
        v->brick[row][i] = br;
      }
    v->h[0] = v->h[1] = 1;
    /* a bit of character for each wall: pennants, a lookout, snowballs ready, lights, a face in the near wall */
    static const int DECOR[MAXF] = { 0, 4, 3, 0, 2, 1, 2, 3 };
    int kind = DECOR[k % MAXF];
    v->decor = model_fort_decor(kind, len, k * 3 + 1);
    v->decor_top = kind != 1;
    v->decor->position = v->decor_top ? (t3_vec3){ kind == 2 ? 0 : (k & 1 ? 0.22f : -0.22f) * len, 0.67f, 0 } : (t3_vec3){ 0, 0.36f, 0.31f };
    if (kind == 0) t3_object_set_rotation(v->decor, 0, k & 1 ? 2.6f : 0.4f, 0);
    t3_object_add(v->root, v->decor);
    t3_release(v->decor);
  }
}

static void lamp_light(float x, float z) {
  cw_node lamp = cw_node_new("OmniLight3D", "Lamp");
  cw_node_add_child(W.node, lamp);
  cw_node3d_set_position(lamp, (t3_vec3){ x, 2.75f, z });
  cw_node_set(lamp, "color", cw_val_color(1, 0.72f, 0.4f, 1));
  cw_node_set(lamp, "energy", cw_val_float(14));
  cw_node_set(lamp, "range", cw_val_float(7));
}

static void dressing(const sim *s) {
  /* the back: a picket fence either side of the big decorated fir, lights along it, the cottage, firs behind */
  const float BZ = -HZ - 1.0f, SX = HX + 1.3f;
  for (int k = -1; k <= 1; k += 2) put(model_fence(7.2f, 4), (float)k * 5.7f, 0, BZ, 0, 1);
  for (int k = -1; k <= 1; k += 2) put(model_fence(11.2f, 6), (float)k * SX, 0, -0.1f, PI_F * 0.5f, 1);
  const float lights_l[] = { -SX - 0.1f, 1.2f, BZ - 0.05f, -7.0f, 1.25f, BZ - 0.05f, -5.0f, 1.25f, BZ - 0.05f, -3.6f, 1.25f, BZ - 0.05f, -2.1f, 1.25f, BZ - 0.05f };
  put(model_light_string(lights_l, 5, 30, 0), 0, 0, 0, 0, 1);
  const float lights_r[] = { 2.1f, 1.25f, BZ - 0.05f, 3.6f, 1.25f, BZ - 0.05f, 5.0f, 1.25f, BZ - 0.05f, 7.0f, 1.25f, BZ - 0.05f, SX + 0.1f, 1.2f, BZ - 0.05f };
  put(model_light_string(lights_r, 5, 30, 2), 0, 0, 0, 0, 1);
  for (int k = -1; k <= 1; k += 2) { /* down the side fences */
    float x = (float)k * (SX + 0.06f);
    const float side[] = { x, 1.2f, BZ, x, 1.25f, BZ + 2.7f, x, 1.25f, BZ + 5.4f, x, 1.25f, BZ + 8.1f, x, 1.2f, 5.2f };
    put(model_light_string(side, 5, 34, k > 0 ? 1 : 3), 0, 0, 0, 0, 1);
  }
  put(cottage(), -7.2f, 0.02f, BZ - 3.4f, 0.18f, 1);
  float th;
  put(fir(5.4f, &th), 0, 0.05f, BZ - 1.5f, 0, 1);
  put(model_tree_decor(th, 3), 0, 0.05f, BZ - 1.5f, 0, 1);
  put(model_present_pile(1), 1.6f, 0.02f, BZ - 0.9f, -0.4f, 0.75f);
  put(model_present_pile(3), -1.45f, 0.02f, BZ - 1.1f, 0.5f, 0.6f);
  static const float FIRS[][4] = { { 4.0f, -3.6f, 6.5f, 1 }, { 6.6f, -4.8f, 7.5f, 2 }, { 9.4f, -3.2f, 6.0f, 3 }, { 12.2f, -5.2f, 8.0f, 4 }, { -11.4f, -2.6f, 6.2f, 5 },
                                    { -3.8f, -5.2f, 7.0f, 6 }, { 13.4f, 0.8f, 7.0f, 7 }, { -13.6f, 1.8f, 7.5f, 8 }, { 12.8f, 6.0f, 6.0f, 9 }, { -12.6f, 6.8f, 6.5f, 10 },
                                    { 11.0f, 9.0f, 5.5f, 11 }, { -10.8f, 9.6f, 5.0f, 12 } };
  for (size_t i = 0; i < sizeof FIRS / sizeof FIRS[0]; i++) put(fir(FIRS[i][2], NULL), FIRS[i][0], 0.3f, BZ + FIRS[i][1], FIRS[i][3], 1);
  /* lamps at the back, glowing warm */
  for (int k = -1; k <= 1; k += 2) {
    put(model_lamp(), (float)k * 2.9f, 0, BZ + 0.3f, 0, 1);
    lamp_light((float)k * 2.9f, BZ + 0.3f);
  }
  /* the corners: a sled and presents at the back, little lit firs at the front */
  put(model_sled(), 7.4f, 0.02f, BZ + 0.55f, 0.6f, 1.1f);
  put(model_present_pile(2), -7.5f, 0.02f, BZ + 0.6f, 0.3f, 0.55f);
  for (int k = -1; k <= 1; k += 2) {
    float x = (float)k * (SX - 0.6f), z = HZ + 0.9f, h;
    put(fir(2.6f, &h), x, 0.04f, z, (float)k, 1);
    put(model_tree_decor(h, 5 + k), x, 0.04f, z, (float)k, 1);
    put(model_yard_fir_skirt(0.8f, 7 + k), x, 0.02f, z, 0, 1);
  }
  /* the front edge: candy canes in a soft drift */
  for (int k = 0; k < 9; k++) {
    float x = -6.4f + (float)k * 1.6f;
    float lean = mb_noise3(x, 7, 2, 20);
    put(model_candy_cane(0.85f + 0.18f * lean, k), x, 0.0f, HZ + 0.75f + 0.2f * lean,
        ((k & 1) ? 0.4f : PI_F - 0.4f) + 0.42f * lean, 1);
  }
  for (int k = -1; k <= 1; k += 2) put(model_snow_drift(7.5f, 0.26f, 0.7f, 200 + k), (float)k * 3.8f, 0, HZ + 1.25f, 0, 1);
  /* the little firs inside the yard: cover, with a skirt of snow and baubles */
  for (int k = 0; k < s->ntrees; k++) {
    const tree *t = &s->t[k];
    float h;
    put(fir(2.5f, &h), t->x, 0.02f, t->z, (float)k * 1.7f + 0.3f, 1);
    put(model_tree_decor(h, 11 + k), t->x, 0.02f, t->z, (float)k * 1.7f + 0.3f, 1);
    put(model_yard_fir_skirt(t->r + 0.25f, 21 + k), t->x, 0.01f, t->z, 0, 1);
  }
}

/* The yard is built in four steps, one a frame under the loading screen (the app's warm-up), in the order one go
 * would build it: the models' textures and materials, the ground and the forts, the dressing, then the snowmen and
 * everything that moves. */
static void world_init_begin(cw_node root);
static void world_init_end(void);
static sim init_sim; /* the forts' and the dressing's layout (a round's start) */
static int init_step;
bool world_init_step(cw_node root) {
  CW_PROFILE_SCOPE("snowball.world_init");
  switch (init_step++) {
  case 0:
    world_init_begin(root);
    return false;
  case 1:
    ground();
    sim_init(&init_sim, MAXP, 1);
    forts(&init_sim);
    return false;
  case 2:
    dressing(&init_sim);
    return false;
  default:
    world_init_end();
    return true;
  }
}

static void world_init_begin(cw_node root) {
  memset(&W, 0, sizeof W);
  models_init();
  W.camera = cw_node_get(root, "Camera");
  if (!cw_node_valid(W.camera)) CW_FATAL("snowball: the scene has no Camera");
  cw_node_set(W.camera, "fov", cw_val_float(CAM_FOV));
  W.sky = cw_node_get(root, "Sky"), W.env = cw_node_get(root, "Env"), W.fill = cw_node_get(root, "Fill");
  if (!cw_node_valid(W.sky) || !cw_node_valid(W.env) || !cw_node_valid(W.fill)) CW_FATAL("snowball: the scene lacks Sky, Env or Fill");
  W.node = cw_node_new("Node3D", "Yard");
  cw_node_add_child(root, W.node);
  W.yard = t3_group_new();
  cw_node3d_set_object(W.node, W.yard);
  t3_release(W.yard);
}

static void world_init_end(void) {
  for (int i = 0; i < MAXP; i++) {
    model_snowman(&W.sm[i], i);
    t3_object_add(W.yard, W.sm[i].root);
    t3_release(W.sm[i].root);
    W.ring[i] = put(model_seat_ring(i), 0, 0, 0, 0, 1);
    W.ring[i]->cast_shadow = false;
  }
  for (int i = 0; i < MAXB; i++) {
    W.ball[i] = put(model_snowball(0.17f, 500 + i), 0, -5, 0, 0, 1);
    W.ball[i]->visible = false;
  }
  /* each snowball's shadow on the snow and its trail of powder: instanced, one draw each */
  {
    t3_mat4 zero;
    memset(&zero, 0, sizeof zero);
    t3_object *sh = model_ball_shadow(), *pf = model_trail_puff();
    t3_mesh *sm = (t3_mesh *)sh->children[0], *pm = (t3_mesh *)pf->children[0];
    W.ball_shadow = t3_instanced_mesh_new(sm->geometry, sm->materials[0], MAXB);
    W.trail = t3_instanced_mesh_new(pm->geometry, pm->materials[0], MAXB * TRAIL);
    t3_instanced_mesh *im[2] = { W.ball_shadow, W.trail };
    for (int k = 0; k < 2; k++) {
      im[k]->mesh.base.frustum_culled = false;
      im[k]->mesh.base.cast_shadow = false;
      im[k]->mesh.base.receive_shadow = false;
      int n = k ? MAXB * TRAIL : MAXB;
      for (int i = 0; i < n; i++) t3_instanced_mesh_set_matrix_at(im[k], i, &zero);
      t3_object_add(W.yard, &im[k]->mesh.base);
      t3_release(im[k]);
    }
    t3_release(sh), t3_release(pf);
  }
  for (int i = 0; i < MAXS; i++) {
    W.star[i] = put(model_star(), 0, -5, 0, 0, 1);
    W.star[i]->visible = false;
    W.star_mark[i] = put(model_seat_ring(3), 0, 0, 0, 0, 1);
    W.star_mark[i]->visible = false;
  }
  for (int i = 0; i < MAXG; i++)
    for (int k = 0; k < GIFT_KINDS; k++) {
      W.gift[i][k] = put(model_gift(k), 0, -5, 0, 0, 1);
      W.gift[i][k]->visible = false;
    }
  /* the awards' podium: a block of packed snow for each snowman (its height set by its place), a gold star on the first */
  for (int i = 0; i < MAXP; i++) {
    W.podium[i] = put(t3_group_new(), 0, 0, 0, 0, 1);
    t3_object *block = model_brick(0.66f, 0.5f, 0.58f, 3100 + i * 7);
    t3_object_add(W.podium[i], block);
    t3_release(block);
    t3_object *star = model_star();
    star->scale = (t3_vec3){ 1.1f, 1.1f, 1.1f };
    t3_object_add(W.podium[i], star);
    t3_release(star);
    W.podium[i]->visible = false;
  }
  /* footprints: soft blue dents in the snow, fading */
  t3_object *disc = model_footprint_disc();
  t3_mesh *dm = (t3_mesh *)disc->children[0];
  W.prints = t3_instanced_mesh_new(dm->geometry, dm->materials[0], PRINTS);
  W.prints->mesh.base.receive_shadow = true;
  W.prints->mesh.base.frustum_culled = false;
  t3_mat4 zero;
  memset(&zero, 0, sizeof zero);
  for (int i = 0; i < PRINTS; i++) t3_instanced_mesh_set_matrix_at(W.prints, i, &zero), W.print_age[i] = 1e9f;
  t3_object_add(W.yard, &W.prints->mesh.base);
  t3_release(W.prints);
  t3_release(disc);
  W.ready = true;
}

void world_reset(const sim *s) {
  for (int i = 0; i < MAXP; i++) {
    W.face[i] = s->p[i].face;
    W.glow[i] = 0;
    W.flop_dir[i] = 0;
  }
  for (int i = 0; i < PRINTS; i++) W.print_age[i] = 1e9f;
}

void world_cover_pose(int pose) { W.pose = pose; }

/* the awards: rank the snowmen (most stars in the middle, then left, right, far right), set their blocks */
void world_set_awards(const sim *s, bool on) {
  if (on == W.awards) return;
  W.awards = on;
  W.awards_t = 0;
  if (!on) {
    for (int i = 0; i < MAXP; i++) W.podium[i]->visible = false;
    return;
  }
  int order[MAXP], n = 0;
  for (int i = 0; i < s->players; i++) order[n++] = i;
  for (int a = 0; a < n; a++) /* most stars first; seats in order among equals */
    for (int b = a + 1; b < n; b++)
      if (s->p[order[b]].stars > s->p[order[a]].stars) { int t = order[a]; order[a] = order[b]; order[b] = t; }
  static const float SLOT[MAXP] = { 0, -1.5f, 1.5f, 3.0f };
  static const float HEIGHT[MAXP + 1] = { 0, 0.8f, 0.55f, 0.35f, 0.18f };
  for (int k = 0; k < n; k++) {
    int i = order[k], place = sim_place(s, i);
    W.podium_x[i] = SLOT[k] - (n == 4 ? 0.75f : n == 3 ? 0 : n == 2 ? -0.75f : 0);
    W.podium_h[i] = HEIGHT[place < 1 ? 1 : place > MAXP ? MAXP : place];
    W.awards_from[i] = W.sm[i].root->position;
    t3_object *pd = W.podium[i];
    pd->visible = true;
    pd->position = (t3_vec3){ W.podium_x[i], 0, PODIUM_Z };
    t3_object *block = pd->children[0];
    block->scale = (t3_vec3){ 1, W.podium_h[i], 1 };
    block->position.y = W.podium_h[i] * 0.5f;
    t3_object *star = pd->children[1];
    star->visible = place == 1;
    star->position = (t3_vec3){ 0, W.podium_h[i] * 0.5f, 0.6f };
  }
}

bool world_awards_slot(int who, cw_vec2 canvas, cw_vec2 *out) {
  if (!W.awards || who < 0 || who >= MAXP || !W.podium[who]->visible) return false;
  return world_point_on_screen((t3_vec3){ W.podium_x[who], 0, PODIUM_Z + 0.6f }, canvas, out);
}

bool world_awards_on(void) { return W.awards; }

/* confetti over the podium: a burst over a snowman about every 0.6 s for the first few seconds, the winners first */
bool world_awards_burst(const sim *s, float dt, t3_vec3 *at) {
  static float next;
  static int k;
  if (!W.awards) { next = 1.1f, k = 0; return false; }
  if (W.awards_t < next || W.awards_t > 7) return false;
  next = W.awards_t + 0.6f;
  int who = k++ % (s->players > 0 ? s->players : 1);
  if (k % 2 == 0) for (int i = 0; i < s->players; i++) if (sim_place(s, i) == 1) who = i;
  *at = (t3_vec3){ W.podium_x[who], W.podium_h[who] + 2.6f, PODIUM_Z };
  (void)dt;
  return true;
}

static void print_at(float x, float z, float yaw, float w, float l) {
  int i = W.print_i++ % PRINTS;
  W.print_at[i] = (t3_vec3){ x, 0.02f, z };
  W.print_yaw[i] = yaw, W.print_w[i] = w, W.print_l[i] = l, W.print_age[i] = 0;
}

/* the throw check: follow seat SNOWBALL_TRACK's (default 0) last throw, and the last hit on anyone */
static void track_throw(const sim *s) {
  static int seat = -2;
  if (seat == -2) { const char *v = cw_test_env("SNOWBALL_TRACK"); seat = v && *v ? atoi(v) : 0; }
  T.track[8] = seat;
  cw_vec2 cv = { 1920, 1080 }, sp, sr;
  for (int e = 0; e < s->ev_n; e++) {
    const sb_event *v = &s->ev[e];
    if (v->kind == EV_THROW && v->a == seat)
      for (int k = 0; k < MAXB; k++)
        if (s->b[k].live && s->b[k].owner == seat && s->b[k].age == 1) {
          T.ball = k;
          memset(T.path, 0xff, sizeof T.path);
          T.track[0] = 1, T.track[1] = 0, T.track[2] = 0, T.track[3] = 0, T.track[4] = 9999, T.track[5] = -1;
          T.track[6] = s->b[k].target, T.track[7] = (int32_t)(s->b[k].y * 100), T.track[9] = 1;
          break;
        }
    if (v->kind == EV_HIT) {
      T.hit[0] = v->a, T.hit[1] = 0, T.hit[2] = 0, T.hit[4] = 0, T.hx = s->p[v->a].x, T.hz = s->p[v->a].z;
      T.hit[5] = s->p[v->a].knock > 0;
      if (T.track[0] == 1 && T.ball >= 0 && !s->b[T.ball].live && v->b == seat) T.track[5] = 2;
    }
    if (v->kind == EV_SPLAT && T.track[0] == 1 && T.ball >= 0 && !s->b[T.ball].live && v->b == seat && T.track[5] < 0) T.track[5] = v->a;
  }
  if (T.track[0] == 1 && T.ball >= 0) {
    const ball *b = &s->b[T.ball];
    if (!b->live || b->owner != seat) { T.track[0] = 2; if (T.track[5] < 0) T.track[5] = 0; }
    else {
      int t = T.track[1]++;
      int peak = (int32_t)(b->y * 100) - T.track[7];
      if (peak > T.track[3]) T.track[3] = peak;
      t3_vec3 at = { b->x, b->giant ? 0.8f : b->y, b->z };
      bool on = world_point_on_screen(at, cv, &sp) && sp.x >= 0 && sp.y >= 0 && sp.x < cv.x && sp.y < cv.y;
      float sc = b->giant ? 4.7f : s->old_throw ? (b->big ? 1.75f : 1.0f) : b->big ? 2.3f : 1.45f;
      world_point_on_screen((t3_vec3){ at.x + 0.17f * sc, at.y, at.z }, cv, &sr);
      int rpx = (int)fabsf(sr.x - sp.x);
      if (on) T.track[2]++;
      if (rpx < T.track[4]) T.track[4] = rpx;
      if (s->old_throw || b->giant) T.track[9] = 0;
      if (t < PATH) T.path[t * 2] = (int32_t)sp.x, T.path[t * 2 + 1] = (int32_t)sp.y;
    }
  }
  if (T.hit[0] >= 0) {
    const snowman *q = &s->p[T.hit[0]];
    if (T.hit[4] < 40) T.hit[2] = (int32_t)(sqrtf((q->x - T.hx) * (q->x - T.hx) + (q->z - T.hz) * (q->z - T.hz)) * 100);
    T.hit[4]++;
    T.hit[1] = (int32_t)(W.tilt_max[T.hit[0]] * 1000);
    T.hit[3] = (int32_t)(100 - (s->old_throw ? 6 : 10) * q->hits_taken);
  }
}

void world_debug_fields(void) {
  cw_debug_field("throw.track", T.track, CW_DBG_I32, 10);
  cw_debug_field("throw.path", T.path, CW_DBG_I32, PATH * 2);
  cw_debug_field("hit.react", T.hit, CW_DBG_I32, 6);
}

void world_events(const sim *s) {
  track_throw(s);
  for (int e = 0; e < s->ev_n; e++) {
    const sb_event *v = &s->ev[e];
    if (v->kind == EV_STEP) {
      const snowman *p = &s->p[v->a];
      float side = (W.side[v->a] ^= 1) ? 0.18f : -0.18f, c = cosf(p->face), sn = sinf(p->face);
      print_at(v->x - sn * side, v->z + c * side, -p->face, 0.2f, 0.3f);
    } else if (v->kind == EV_FLOP) print_at(v->x, v->z, 0, 1.3f, 1.3f), W.flop_dir[v->a] = (float)(s->tick % 628) / 100.0f;
    else if (v->kind == EV_SPLAT && !v->a) print_at(v->x, v->z, (float)(s->tick % 7), s->old_throw ? 0.35f : 0.6f, s->old_throw ? 0.35f : 0.55f);
    /* a big grin for a hit, a star, a gift, a wall packed up */
    if (v->kind == EV_HIT && v->b >= 0 && v->b < MAXP) W.grin[v->b] = 1.4f;
    if ((v->kind == EV_STAR_PICK || v->kind == EV_GIFT_OPEN || v->kind == EV_BUILD) && v->a >= 0 && v->a < MAXP) W.grin[v->a] = 1.4f;
  }
  for (int i = 0; i < s->players; i++) /* a slide leaves a long smooth trail */
    if (s->p[i].slide && s->tick % 3 == 0) print_at(s->p[i].x, s->p[i].z, -atan2f(s->p[i].vz, s->p[i].vx), 0.55f, 0.5f);
}

static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float wrap(float a) {
  while (a > PI_F) a -= 2 * PI_F;
  while (a < -PI_F) a += 2 * PI_F;
  return a;
}
static float ease_out_back(float t) { float c = 1.7f; t -= 1; return 1 + (c + 1) * t * t * t + c * t * t; }

/* test switch (art and the grounding check): every snowman wears the crown */
static bool all_crowns(void) {
  const char *v = cw_test_env("SNOWBALL_ALL_CROWNS");
  return v && *v && strcmp(v, "0") != 0;
}

static void snowman_pose(int i, const sim *s, const sim *prev, float alpha, float dt) {
  const snowman *p = &s->p[i], *q = &prev->p[i];
  snowman_model *m = &W.sm[i];
  bool on = p->on;
  m->root->visible = on;
  W.ring[i]->visible = on;
  if (!on) return;
  float x = lerpf(q->x, p->x, alpha), z = lerpf(q->z, p->z, alpha), y = 0;
  float want_face = p->face;
  float cheer = 0; /* the awards: 0..1 how far onto the podium */
  if (W.awards) {
    /* a hop from where the round ended onto this snowman's block, one after another, then face the camera */
    float t = cw_clampf((W.awards_t - 0.15f * (float)i) / 0.9f, 0, 1), e = t * t * (3 - 2 * t);
    t3_vec3 a = W.awards_from[i];
    x = lerpf(a.x, W.podium_x[i], e), z = lerpf(a.z, PODIUM_Z, e);
    y = W.podium_h[i] * e + sinf(t * PI_F) * 1.4f;
    want_face = PI_F * 0.5f;
    cheer = t;
  }
  float d = wrap(want_face - W.face[i]);
  W.face[i] = wrap(W.face[i] + d * fminf(1, dt * 14));
  m->root->position = (t3_vec3){ x, y, z };
  W.ring[i]->position = (t3_vec3){ x, y, z };
  W.ring[i]->visible = !W.awards;
  float speed = sqrtf(p->vx * p->vx + p->vz * p->vz);
  bool sliding = p->slide > 0, flopped = p->flop > 0;
  W.hop[i] += dt * speed * 2.4f;
  float hop = fabsf(sinf(W.hop[i] * PI_F)) * fminf(1, speed / 3.5f) * (sliding || sim_on_ice(x, z) ? 0 : 1);
  bool old = s->old_throw;
  float t_hit = (float)p->wobble / 60.0f, wob_x, wob_z;
  if (old) {
    float amp = expf(-t_hit * 5) * 0.32f;
    wob_z = amp * sinf(t_hit * 22), wob_x = amp * 0.6f * cosf(t_hit * 19);
  } else {
    /* a hit: the snowman rocks away from the ball (its first swing the way the ball flew), wobbles back and settles;
     * a big ball's knock-back leans it right over while it slides */
    float knock = (float)p->knock / (float)KNOCK_TICKS;
    float amp = expf(-t_hit * 4.2f) * 0.42f * cosf(t_hit * 15) + knock * 0.3f;
    float c = cosf(W.face[i]), sn = sinf(W.face[i]);
    float fwd = p->hdx * c + p->hdz * sn, side = p->hdx * sn - p->hdz * c;
    wob_x = amp * fwd, wob_z = -amp * side;
  }
  {
    float tilt = sqrtf(wob_x * wob_x + wob_z * wob_z);
    if (p->wobble < 2) W.tilt_max[i] = 0;
    if (tilt > W.tilt_max[i]) W.tilt_max[i] = tilt;
  }
  float lean = sliding ? 0.42f : fminf(speed / 4.4f, 1) * 0.1f;
  float squash = 1 - 0.07f * (1 - hop) * fminf(1, speed / 3.0f) - (p->charge > 0 ? 0.04f : 0);
  /* the throw: a stretch up then a squash */
  float th = (float)p->throw_anim / 60.0f;
  if (th < 0.25f) squash += 0.08f * sinf(th / 0.25f * PI_F);
  /* the wind-up and the follow-through: the body turns away from the throw and leans back while the arm goes back,
   * then whips round past square and leans in after the ball, settling over a third of a second */
  float twist = 0;
  if (!old && !flopped) {
    float wtot = p->wind_big ? (float)WINDUP_BIG : (float)WINDUP_TAP;
    if (p->windup > 0 || p->charge > 0) {
      float w = p->windup > 0 ? 1 - (float)p->windup / (wtot + 1) : fminf(1, (float)p->charge / 8.0f);
      twist = 0.55f * cw_smoothstep(0, 1, w), lean -= 0.14f * w;
    } else if (th < 0.45f) {
      float a = cw_smoothstep(0, 0.07f, th), back = cw_smoothstep(0.16f, 0.45f, th);
      twist = lerpf(0.55f, -0.45f, a) * (1 - back);
      lean += 0.2f * a * (1 - back);
    }
  }
  t3_object_set_rotation(m->root, 0, atan2f(cosf(W.face[i]), sinf(W.face[i])), 0);
  m->body->position.y = hop * 0.09f;
  m->body->scale = (t3_vec3){ 1 + (1 - squash) * 0.6f, squash, 1 + (1 - squash) * 0.6f };
  t3_object_set_rotation(m->body, lean + wob_x, twist, wob_z);
  /* snow knocked off with each hit: a hit takes a good chunk (the snowman is smaller till it rebuilds) */
  float lost = W.awards ? 1 : 1 - (old ? 0.06f : 0.1f) * (float)p->hits_taken;
  static const float Y[3] = { 0.44f, 1.08f, 1.58f };
  float sp[3] = { 1, 1, 1 };
  for (int k = 0; k < 3; k++) {
    m->ball[k]->scale = (t3_vec3){ lost, lost, lost };
    m->ball[k]->position = (t3_vec3){ 0, Y[k] * lost - (k == 2 ? (1 - lost) * 0.3f : 0), 0 };
    t3_object_set_rotation(m->ball[k], 0, 0, 0);
  }
  (void)sp;
  /* flopped: the three balls tumble apart onto the snow, then fly back together */
  if (flopped) {
    float e = (float)(120 - p->flop) / 60.0f, back = cw_smoothstep(1.45f, 2.0f, e), out = cw_smoothstep(0, 0.3f, e) * (1 - back);
    float dir = W.flop_dir[i] + (float)i;
    static const float R[3] = { 0.5f, 0.37f, 0.31f };
    for (int k = 1; k < 3; k++) {
      float dist = (k == 1 ? 0.75f : 1.45f) * out, a = dir + (k == 1 ? 0 : 0.7f);
      float rest = R[k] * lost;
      float y = lerpf(Y[k], rest, out) + sinf(back * PI_F) * 0.8f;
      m->ball[k]->position = (t3_vec3){ cosf(a) * dist, y, sinf(a) * dist };
      t3_object_set_rotation(m->ball[k], out * 2.4f * (k == 1 ? 1 : -1), 0, out * 1.6f);
    }
    m->ball[0]->scale.y = lost * (1 - 0.15f * out);
    t3_object_set_rotation(m->body, 0, 0, 0);
    m->body->position.y = 0;
    m->body->scale = (t3_vec3){ 1, 1, 1 };
  }
  /* arms: an idle sway, the right one winding back while charging and swinging through on a throw */
  float sway = sinf(W.time * 2.2f + (float)i) * 0.08f;
  float charge = fminf(1, (float)p->charge / (float)sim_charge_ticks_big());
  float swing = 0;
  if (p->charge > 0) swing = -1.4f * fminf(1, (float)p->charge / 8.0f) - 0.2f * charge;
  else if (!old && p->windup > 0) swing = -1.7f * cw_smoothstep(0, 1, 1 - (float)p->windup / ((p->wind_big ? (float)WINDUP_BIG : (float)WINDUP_TAP) + 1)) - (p->wind_big ? 0.2f : 0);
  else if (!old && th < 0.45f) swing = lerpf(-1.7f, 1.35f, cw_smoothstep(0, 0.07f, th)) * (1 - cw_smoothstep(0.2f, 0.45f, th));
  else if (th < 0.22f) swing = lerpf(-1.4f, 1.0f, cw_smoothstep(0, 0.1f, th)) * (1 - cw_smoothstep(0.12f, 0.22f, th));
  float flail = flopped ? 0 : expf(-t_hit * 6) * sinf(t_hit * 30) * 0.6f;
  t3_object_set_rotation(m->arm[0], sway - flail * 0.5f, 0, -0.15f + flail);
  t3_object_set_rotation(m->arm[1], swing * 0.9f - sway, swing * 0.35f, 0.15f - flail);
  if (sliding) t3_object_set_rotation(m->arm[0], 0, 0, 0.9f), t3_object_set_rotation(m->arm[1], 0, 0, -0.9f);
  /* packing a wall: both mittens pat the snow */
  if (p->build > 0 || p->build_anim < 14) {
    float pat = sinf(W.time * 18 + (float)i) * 0.25f;
    t3_object_set_rotation(m->arm[0], -0.9f + pat, 0, 0.35f);
    t3_object_set_rotation(m->arm[1], -0.9f - pat, 0, -0.35f);
  }
  if (W.awards && cheer >= 1) { /* cheering: both arms up and waving; the winner bounces */
    int place = sim_place(s, i);
    float wave = sinf(W.time * (place == 1 ? 9.0f : 5.0f) + (float)i * 1.3f) * (place == 1 ? 0.35f : 0.2f);
    t3_object_set_rotation(m->arm[0], 0, 0, -0.95f + wave);
    t3_object_set_rotation(m->arm[1], 0, 0, 0.95f + wave);
    if (place == 1) m->body->position.y = fabsf(sinf(W.time * 5.5f + (float)i)) * 0.16f;
    t3_object_set_rotation(m->body, 0, 0, sinf(W.time * 3 + (float)i) * 0.05f);
  }
  bool holding = !flopped && !W.awards && (((p->ammo > 0 || p->gift == GIFT_CANNON) && th > 0.12f) || p->windup > 0);
  m->hand_ball->visible = holding;
  float hb = p->gift == GIFT_GIANT ? 2.0f : old ? 1 + charge * 0.9f : 1.6f + charge * 1.1f + (p->windup > 0 && p->wind_big ? 1.1f : 0);
  m->hand_ball->scale = (t3_vec3){ hb, hb, hb };
  m->scarf_tail->rotation.x = 0;
  t3_object_set_rotation(m->scarf_tail, -fminf(speed / 4.4f, 1) * 0.5f - (sliding ? 0.6f : 0) + sinf(W.time * 3 + (float)i) * 0.05f, 0, 0);
  /* the crown, the ice shield, the rebuild shimmer, the soft glow of a hit (swells over 3 ticks, fades over 15) */
  m->crown->visible = W.awards ? sim_place(s, i) == 1 : (s->leader == i || all_crowns()) && !flopped;
  /* the face: "oh!" with wide eyes when a snowball lands (and lying in a heap), a big grin after it and for a hit,
   * a star or a gift; the smile the rest of the time */
  {
    int mouth = 0;
    float wide = 0;
    if (flopped && p->flop > 40) mouth = 1, wide = 1;
    else if (p->wobble < 26 && !W.awards) mouth = 1, wide = 1;
    else if (W.grin[i] > 0 || (p->wobble < 100 && !W.awards) || (W.awards && cheer >= 1 && sim_place(s, i) <= 2) || flopped) mouth = 2;
    W.grin[i] = fmaxf(0, W.grin[i] - dt);
    W.eye_k[i] += (wide - W.eye_k[i]) * fminf(1, dt * 16);
    for (int k = 0; k < 3; k++) m->mouth[k]->visible = k == mouth;
    float ek = 1 + 0.45f * W.eye_k[i];
    for (int k = 0; k < 2; k++) m->eye[k]->scale = (t3_vec3){ ek, ek, ek };
  }
  m->crown->position.y = m->crown_y;
  m->shield->visible = p->ice_shield && !flopped;
  t3_object_set_rotation(m->shield, 0, W.time * 1.6f, 0);
  m->sparkle->visible = p->shield > 0;
  m->glow->opacity = p->shield > 0 ? (0.07f + 0.03f * sinf(W.time * 5)) * fminf(1, (float)p->shield / 20.0f) : 0;
  float g = p->wobble < 3 ? (float)p->wobble / 3.0f : p->wobble < 18 ? 1 - (float)(p->wobble - 3) / 15.0f : 0;
  W.glow[i] = g * 0.35f;
  m->snow->emissive = (t3_color){ W.glow[i] * 0.9f, W.glow[i] * 0.95f, W.glow[i] };
  if (W.glow[i] > (float)g_fx_flash_max / 100.0f) g_fx_flash_max = (int32_t)(W.glow[i] * 100);
}

/* the storm: the light greys and softens, the sky hazes over and a light fog comes in, eased over a few seconds
 * (no flash); it clears the same way when a new round starts */
static void storm_light(const sim *s, float dt) {
  float want = s->storm && !W.awards ? 1.0f : 0.0f, was = W.storm_k;
  W.storm_k += cw_clampf(want - W.storm_k, -dt * (W.awards ? 1.0f : 0.4f), dt * 0.3f);
  if (fabsf(W.storm_k - was) < 1e-5f && W.cam_set) return;
  float k = W.storm_k * W.storm_k * (3 - 2 * W.storm_k);
  cw_node_set(W.sky, "sun_energy", cw_val_float(lerpf(5.5f, 2.2f, k)));
  cw_node_set(W.sky, "mie", cw_val_float(lerpf(0.8f, 4.0f, k)));
  cw_node_set(W.sky, "rayleigh", cw_val_float(lerpf(1.0f, 0.55f, k)));
  cw_node_set(W.sky, "sky_energy", cw_val_float(lerpf(1.0f, 0.8f, k)));
  cw_node_set(W.fill, "energy", cw_val_float(lerpf(0.9f, 1.6f, k)));
  cw_node_set(W.env, "hemi_energy", cw_val_float(lerpf(0.55f, 0.85f, k)));
  /* a light fog: the storm's mood is its grey light and its snow; every snowman and its ring stay readable at the far
   * side of the yard (the rings glow a little brighter in the storm) */
  cw_node_set(W.env, "fog_density", cw_val_float(lerpf(0.0f, 0.016f, k)));
  for (int i = 0; i < MAXP; i++) {
    t3_object *g = W.ring[i];
    if (!g || g->child_count < 1 || g->children[0]->type != T3_MESH) continue;
    t3_material *m = ((t3_mesh *)g->children[0])->materials[0];
    m->emissive_intensity = lerpf(0.35f, 0.9f, k);
    m->opacity = lerpf(0.85f, 0.97f, k);
    m->version++;
  }
  cw_node_set(W.env, "fog_color", cw_val_color(lerpf(0.75f, 0.66f, k), lerpf(0.82f, 0.72f, k), 0.92f, 1));
}

/* the camera: framing the snowmen. It fits the box round them (room for the hats and tags above, the cards below),
 * comes no closer than CAM_NEAR and goes no wider than the whole yard, eases out quickly and in slowly, and keeps
 * its tilt. The awards: low and close on the podium, the sky behind. */
static void camera_update(const sim *s, float dt) {
  cw_vec2 cs = cw_r2d_canvas_size();
  float aspect = cs.y > 0 ? cs.x / cs.y : 16.0f / 9.0f, th = tanf(CAM_FOV * 0.5f * PI_F / 180.0f);
  t3_vec3 at;
  float dist, pitch;
  if (W.awards) {
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < s->players; i++) lo = fminf(lo, W.podium_x[i]), hi = fmaxf(hi, W.podium_x[i]);
    at = (t3_vec3){ (lo + hi) * 0.5f, 1.7f, PODIUM_Z };
    dist = fmaxf(8.0f, ((hi - lo) * 0.5f + 1.6f) / (th * aspect));
    pitch = 0.13f;
  } else {
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    int n = 0;
    for (int i = 0; i < s->players; i++) {
      if (!s->p[i].on) continue;
      t3_vec3 p = W.sm[i].root->position;
      x0 = fminf(x0, p.x), x1 = fmaxf(x1, p.x), z0 = fminf(z0, p.z), z1 = fmaxf(z1, p.z);
      n++;
    }
    if (!n) x0 = -HX, x1 = HX, z0 = -HZ, z1 = HZ;
    at = (t3_vec3){ (x0 + x1) * 0.5f, 0.7f, (z0 + z1) * 0.5f + 0.2f };
    { /* people first: when the snowmen are too far apart for the widest view, the centre moves toward the people's own
       * snowmen so they stay in the frame (a computer snowman out of it gets the edge chip) */
      float hx0 = 1e9f, hx1 = -1e9f, hz0 = 1e9f, hz1 = -1e9f;
      for (int i = 0; i < s->players; i++) {
        if (!s->p[i].on || !G.human[i]) continue;
        t3_vec3 p = W.sm[i].root->position;
        hx0 = fminf(hx0, p.x), hx1 = fmaxf(hx1, p.x), hz0 = fminf(hz0, p.z), hz1 = fmaxf(hz1, p.z);
      }
      if (hx0 <= hx1) {
        float hw = 5.3f, hd = 2.9f; /* about the half width and half depth of the yard the widest view shows */
        if (hx1 - hx0 < 2 * hw) at.x = cw_clampf(at.x, hx1 - hw, hx0 + hw);
        if (hz1 - hz0 < 2 * hd) at.z = cw_clampf(at.z, hz1 - hd + 0.2f, hz0 + hd + 0.2f);
      }
    }
    /* keep the view on the yard: the centre stays inside the yard's middle */
    at.x = cw_clampf(at.x, -HX * 0.45f, HX * 0.45f), at.z = cw_clampf(at.z, -HZ * 0.4f, HZ * 0.35f);
    /* the nearest distance at which every snowman, feet to tag, is inside the frame (the cards at the foot kept clear) */
    float far = CAM_FAR;
    { /* test switch (the framing check's control): SNOWBALL_CAM_FAR=<m>, another widest view */
      const char *v = cw_test_env("SNOWBALL_CAM_FAR");
      if (v && *v) far = (float)atof(v);
      if (!(far >= CAM_NEAR)) CW_FATAL("SNOWBALL_CAM_FAR=%s: want metres, at least %.1f", v, (double)CAM_NEAR);
    }
    float sp = sinf(CAM_PITCH), cp = cosf(CAM_PITCH), lo = CAM_NEAR, hi = far;
    float ytop = s->state == ST_COUNT && s->hold ? 0.5f : 0.84f; /* the ready card's how-to sits at the top: leave it room */
    for (int it = 0; it < 14; it++) {
      float d = (lo + hi) * 0.5f;
      t3_vec3 eye = { at.x, at.y + sp * d, at.z + cp * d };
      bool fits = true;
      for (int i = 0; i < s->players && fits; i++) {
        if (!s->p[i].on) continue;
        t3_vec3 p = W.sm[i].root->position;
        for (int k = 0; k < 2 && fits; k++) {
          float rx = p.x - eye.x, ry = (k ? 2.75f : -0.1f) - eye.y, rz = p.z + (k ? 0 : 0.7f) - eye.z;
          float zc = -(ry * sp + rz * cp), xn = (fabsf(rx) + 0.75f) / (zc * th * aspect), yn = (ry * cp - rz * sp) / (zc * th); /* its arms too */
          if (zc < 0.5f || fabsf(xn) > 0.84f || yn > ytop || yn < -0.7f) fits = false;
        }
      }
      if (fits) hi = d; else lo = d;
    }
    dist = hi;
    pitch = CAM_PITCH;
  }
  if (!W.cam_set) W.cam_at = at, W.cam_dist = dist, W.cam_pitch = pitch, W.cam_set = true;
  float out = dist > W.cam_dist ? 4.0f : 0.9f;
  float ka = 1 - expf(-dt * (W.awards ? 1.6f : 3.0f)), kd = 1 - expf(-dt * (W.awards ? 1.6f : out)), kp = 1 - expf(-dt * 1.6f);
  W.cam_at.x += (at.x - W.cam_at.x) * ka, W.cam_at.y += (at.y - W.cam_at.y) * ka, W.cam_at.z += (at.z - W.cam_at.z) * ka;
  W.cam_dist += (dist - W.cam_dist) * kd;
  W.cam_pitch += (pitch - W.cam_pitch) * kp;
  t3_vec3 eye = { W.cam_at.x, W.cam_at.y + sinf(W.cam_pitch) * W.cam_dist, W.cam_at.z + cosf(W.cam_pitch) * W.cam_dist };
  cw_node3d_set_position(W.camera, eye);
  cw_node3d_look_at(W.camera, W.cam_at, (t3_vec3){ 0, 1, 0 });
  g_world_stats[6] = (int32_t)(W.cam_dist * 100);
}

void world_update(const sim *s, const sim *prev, float alpha, float dt) {
  if (!W.ready) return;
  W.time += dt;
  { /* the snow's glints: their clock and the way to the sun */
    cw_surface_set_global("sparkle", "time", &W.time, 1);
    cw_node sun = cw_node_get(cw_node_parent(W.node), "Sun");
    if (cw_node_valid(sun)) {
      const t3_mat4 *m = cw_node3d_global_transform(sun);
      float d[4] = { m->e[8], m->e[9], m->e[10], 9.0f };
      cw_surface_set_global("sparkle", "sun", d, 4);
    }
  }
  int drawn = 0;
  for (int i = 0; i < MAXP; i++) {
    if (i >= s->players) { W.sm[i].root->visible = false, W.ring[i]->visible = false; continue; }
    snowman_pose(i, s, prev, alpha, dt);
    drawn++;
  }
  g_world_stats[0] = drawn;
  int balls = 0;
  for (int k = 0; k < MAXB; k++) {
    const ball *b = &s->b[k], *pb = &prev->b[k];
    t3_object *o = W.ball[k];
    bool old = s->old_throw;
    o->visible = b->live && !W.awards;
    t3_mat4 zero;
    memset(&zero, 0, sizeof zero);
    if (!o->visible) {
      t3_instanced_mesh_set_matrix_at(W.ball_shadow, k, &zero);
      for (int t = 0; t < TRAIL; t++) t3_instanced_mesh_set_matrix_at(W.trail, k * TRAIL + t, &zero);
      W.trail_n[k] = 0;
      continue;
    }
    balls++;
    bool same = pb->live && pb->owner == b->owner && pb->age < b->age;
    float x = same ? lerpf(pb->x, b->x, alpha) : b->x, z = same ? lerpf(pb->z, b->z, alpha) : b->z, y = same ? lerpf(pb->y, b->y, alpha) : b->y;
    /* a snowball a child can follow across the yard: a fist-sized ball (a big one twice that), its shadow on the snow
     * under it and a short trail of powder behind (0.6.0's: a small ball, no shadow, no trail) */
    float sc = b->giant ? 4.7f : old ? (b->big ? 1.75f : 1.0f) : b->big ? 2.3f : 1.45f;
    if (b->giant) y = 0.8f;
    o->position = (t3_vec3){ x, y, z };
    o->scale = (t3_vec3){ sc, sc, sc };
    float roll = (float)b->age * (b->giant ? 0.09f : 0.25f);
    t3_object_set_rotation(o, roll, atan2f(b->vx, b->vz), 0);
    if (old || b->giant) {
      t3_instanced_mesh_set_matrix_at(W.ball_shadow, k, &zero);
      for (int t = 0; t < TRAIL; t++) t3_instanced_mesh_set_matrix_at(W.trail, k * TRAIL + t, &zero);
      continue;
    }
    float r = 0.17f * sc, hk = cw_clampf(1 - (y - 0.2f) / 3.5f, 0.45f, 1); /* higher: a wider, fainter shadow */
    float ds = r * 2.4f * (1.5f - 0.5f * hk);
    t3_mat4 m;
    t3_mat4_compose(&m, (t3_vec3){ x, 0.025f, z }, (t3_quat){ 0, 0, 0, 1 }, (t3_vec3){ ds * hk + 0.05f, 1, ds * hk + 0.05f });
    t3_instanced_mesh_set_matrix_at(W.ball_shadow, k, &m);
    /* the trail: a puff dropped every 1/60 s, each shrinking as it falls behind */
    if (!same) W.trail_n[k] = 0, W.trail_t[k] = 0;
    W.trail_t[k] += dt;
    if (W.trail_n[k] == 0 || W.trail_t[k] >= 1.0f / 60.0f) {
      W.trail_t[k] = 0;
      for (int t = TRAIL - 1; t > 0; t--) W.trail_at[k][t] = W.trail_at[k][t - 1];
      W.trail_at[k][0] = (t3_vec3){ x, y, z };
      if (W.trail_n[k] < TRAIL) W.trail_n[k]++;
    }
    for (int t = 0; t < TRAIL; t++) {
      if (t >= W.trail_n[k] || t == 0) { t3_instanced_mesh_set_matrix_at(W.trail, k * TRAIL + t, &zero); continue; }
      float ps = r * 1.7f * (1 - (float)t / TRAIL);
      t3_mat4_compose(&m, W.trail_at[k][t], (t3_quat){ 0, 0, 0, 1 }, (t3_vec3){ ps, ps, ps });
      t3_instanced_mesh_set_matrix_at(W.trail, k * TRAIL + t, &m);
    }
  }
  g_world_stats[1] = balls;
  int stars = 0;
  for (int k = 0; k < MAXS; k++) {
    const star *st = &s->s[k];
    W.star[k]->visible = W.star_mark[k]->visible = st->live;
    if (!st->live) continue;
    stars++;
    float fade = st->age > 780 ? 1 - (float)(st->age - 780) / 120.0f : 1;
    float bob = st->y <= 0 ? 0.4f + sinf(W.time * 3 + (float)k) * 0.03f : st->y + 0.4f;
    W.star[k]->position = (t3_vec3){ st->x, bob, st->z };
    float sc = 1.1f * fade;
    W.star[k]->scale = (t3_vec3){ sc, sc, sc };
    t3_object_set_rotation(W.star[k], 0, W.time * 2.2f + (float)k, 0);
    float mk = st->y > 0 ? 0.6f + st->y * 0.12f : 0.9f + 0.05f * sinf(W.time * 4);
    W.star_mark[k]->position = (t3_vec3){ st->x, 0.01f, st->z };
    W.star_mark[k]->scale = (t3_vec3){ mk * fade, 1, mk * fade };
  }
  g_world_stats[2] = stars;
  int gifts = 0;
  for (int k = 0; k < MAXG; k++) {
    const gift *gf = &s->g[k];
    for (int kind = 0; kind < GIFT_KINDS; kind++) {
      t3_object *o = W.gift[k][kind];
      o->visible = gf->live && gf->kind == kind;
      if (!o->visible) continue;
      gifts++;
      float t = fminf(1, (float)gf->age / 20.0f), sc = gf->age < 20 ? ease_out_back(t) : 1;
      if (gf->age > 840) sc = 1 - (float)(gf->age - 840) / 60.0f;
      float wig = sinf(W.time * 7 + (float)k) * 0.06f * (0.5f + 0.5f * sinf(W.time * 1.3f));
      o->position = (t3_vec3){ gf->x, 0, gf->z };
      o->scale = (t3_vec3){ sc, sc, sc };
      t3_object_set_rotation(o, 0, 0.4f + (float)k, wig);
    }
  }
  g_world_stats[3] = gifts;
  /* the walls: each row eased toward what the wall's hp shows */
  for (int k = 0; k < s->nforts; k++) {
    fort_view *v = &W.fort[k];
    int hp = s->f[k].hp;
    float want[2] = { hp >= 2 ? 1 : hp == 1 ? 0.55f : 0, hp >= 4 ? 1 : hp == 3 ? 0.55f : 0 };
    for (int row = 0; row < 2; row++) {
      v->h[row] += (want[row] - v->h[row]) * fminf(1, dt * 10);
      for (int i = 0; i < v->n; i++) {
        t3_object *br = v->brick[row][i];
        float h = v->h[row];
        br->visible = h > 0.03f;
        br->scale = (t3_vec3){ 1, h, 1 };
        br->position.y = 0.17f * h + (float)row * 0.33f * v->h[0];
      }
    }
    if (v->decor) {
      v->decor->visible = v->h[1] > 0.7f && v->h[0] > 0.9f;
      if (v->decor_top) v->decor->position.y = 0.34f * v->h[0] + 0.33f * v->h[1];
    }
  }
  /* footprints: fade by shrinking over their last seconds */
  int shown = 0;
  for (int i = 0; i < PRINTS; i++) {
    W.print_age[i] += dt;
    float a = W.print_age[i];
    t3_mat4 mtx;
    if (a > 9) { memset(&mtx, 0, sizeof mtx); t3_instanced_mesh_set_matrix_at(W.prints, i, &mtx); continue; }
    float k = a < 6 ? 1 : 1 - (a - 6) / 3;
    shown++;
    t3_quat qq;
    float h = W.print_yaw[i] * 0.5f;
    qq = (t3_quat){ 0, sinf(h), 0, cosf(h) };
    t3_mat4_compose(&mtx, W.print_at[i], qq, (t3_vec3){ W.print_l[i] * k, 1, W.print_w[i] * k });
    t3_instanced_mesh_set_matrix_at(W.prints, i, &mtx);
  }
  g_world_stats[4] = shown;
  if (W.awards) W.awards_t += dt;
  /* during the awards the stars, gifts and snowballs are put away */
  if (W.awards) {
    for (int k = 0; k < MAXS; k++) W.star[k]->visible = W.star_mark[k]->visible = false;
    for (int k = 0; k < MAXG; k++)
      for (int kind = 0; kind < GIFT_KINDS; kind++) W.gift[k][kind]->visible = false;
  }
  storm_light(s, dt);
  camera_update(s, dt);
}

bool world_point_on_screen(t3_vec3 p, cw_vec2 canvas, cw_vec2 *out) {
  float depth;
  *out = cw_camera3d_world_to_screen(W.camera, (cw_rect){ 0, 0, canvas.x, canvas.y }, p, &depth);
  return depth > 0 && out->x > -50 && out->y > -50 && out->x < canvas.x + 50 && out->y < canvas.y + 50;
}

bool world_head_on_screen(int who, cw_vec2 canvas, cw_vec2 *out) {
  if (who < 0 || who >= MAXP || !W.sm[who].root->visible) return false;
  t3_vec3 p = W.sm[who].root->position;
  /* over the hat; lower while the snowman lies in a heap (its head is on the snow) */
  float lie = W.sm[who].ball[2]->position.y < 1.0f ? 1.1f : 2.15f;
  p.y += lie;
  return world_point_on_screen(p, canvas, out);
}

bool world_feet_on_screen(int who, cw_vec2 canvas, cw_vec2 *out) {
  if (who < 0 || who >= MAXP || !W.sm[who].root->visible) return false;
  return world_point_on_screen(W.sm[who].root->position, canvas, out);
}

bool world_snowman_screen(int who, cw_vec2 canvas, cw_vec2 *feet, cw_vec2 *top) {
  if (who < 0 || who >= MAXP || !W.sm[who].root->visible) return false;
  t3_vec3 p = W.sm[who].root->position;
  float d0, d1;
  *feet = cw_camera3d_world_to_screen(W.camera, (cw_rect){ 0, 0, canvas.x, canvas.y }, p, &d0);
  p.y += W.sm[who].ball[2]->position.y < 1.0f ? 1.1f : 2.15f;
  *top = cw_camera3d_world_to_screen(W.camera, (cw_rect){ 0, 0, canvas.x, canvas.y }, p, &d1);
  return d0 > 0 && d1 > 0;
}
