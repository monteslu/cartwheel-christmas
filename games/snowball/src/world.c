/* snowball: the yard in the scene, and everything moved from the simulation each frame (render side only). The
 * scene file (assets/scenes/main.cwscene) holds the camera, the sun, the cool fill, the sky and the post stack; the
 * yard, its dressing, the snowmen, the snowballs, the stars and the gifts are built here from models.c. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/math.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/scene.h"
#include "cartwheel/surface.h"
#include "mesh.h"
#include "world.h"

#define PI_F 3.14159265f
#define PRINTS 192

int32_t g_world_stats[8];

typedef struct fort_view {
  t3_object *root;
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
  float face[MAXP], hop[MAXP], glow[MAXP], flop_dir[MAXP];
  t3_object *ball[MAXB];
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
} W;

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

/* the ground: snow over the yard, rising into soft drifts past its edges */
static void ground(void) {
  mb b;
  mb_init(&b);
  const int NX = 88, NZ = 60;
  const float SX = 44, SZ = 34, Z0 = -19;
  for (int j = 0; j <= NZ; j++)
    for (int i = 0; i <= NX; i++) {
      float x = -SX * 0.5f + SX * (float)i / NX, z = Z0 + SZ * (float)j / NZ;
      float ox = fabsf(x) - (HX + 0.6f), oz = z < 0 ? -z - (HZ + 0.6f) : z - (HZ + 1.2f);
      float out = fmaxf(ox, oz);
      float y = out > 0 ? cw_smoothstep(0, 5, out) * 0.9f : 0;
      y += mb_noise3(x * 0.35f, 0, z * 0.35f, 3) * 0.12f * cw_smoothstep(-1, 2, out);
      float k = 1 - 0.04f * (mb_noise3(x * 0.2f, 1, z * 0.2f, 9) * 0.5f + 0.5f);
      mb_color(&b, k * 0.97f, k * 0.985f, 1);
      mb_vertex(&b, x, y, z, 0, 1, 0, x / 3.5f, z / 3.5f);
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
  int c = mb_vertex(&b, 0, 0.012f, 0, 0, 1, 0, 0.5f, 0.5f);
  for (int i = 0; i <= 64; i++) {
    float a = (float)i / 64 * 2 * PI_F;
    mb_vertex(&b, cosf(a) * POND_RX, 0.012f, sinf(a) * POND_RZ, 0, 1, 0, 0.5f + cosf(a) * 0.5f, 0.5f + sinf(a) * 0.5f * POND_RZ / POND_RX);
  }
  for (int i = 0; i < 64; i++) mb_tri(&b, c, c + 2 + i, c + 1 + i);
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
  }
}

static void dressing(void) {
  /* the back: a picket fence, a string of lights along it, the cottage, the big decorated fir, firs behind */
  const float BZ = -HZ - 1.0f;
  for (int s = -1; s <= 1; s += 2) {
    t3_object *f = model_fence(8.6f, 5);
    put(f, (float)s * 6.9f, 0, BZ, 0, 1);
  }
  for (int s = -1; s <= 1; s += 2) {
    t3_object *f = model_fence(13.0f, 7);
    put(f, (float)s * (HX + 1.3f), 0, -0.2f, PI_F * 0.5f, 1);
  }
  const float lights_l[] = { -11.2f, 1.2f, BZ - 0.05f, -9.0f, 1.25f, BZ - 0.05f, -6.8f, 1.25f, BZ - 0.05f, -4.6f, 1.25f, BZ - 0.05f, -2.6f, 1.25f, BZ - 0.05f };
  put(model_light_string(lights_l, 5, 30, 0), 0, 0, 0, 0, 1);
  const float lights_r[] = { 2.6f, 1.25f, BZ - 0.05f, 4.6f, 1.25f, BZ - 0.05f, 6.8f, 1.25f, BZ - 0.05f, 9.0f, 1.25f, BZ - 0.05f, 11.2f, 1.2f, BZ - 0.05f };
  put(model_light_string(lights_r, 5, 30, 2), 0, 0, 0, 0, 1);
  put(model_cottage(), -8.2f, 0.1f, BZ - 3.6f, 0.15f, 1);
  float th;
  put(fir(5.4f, &th), 0, 0.05f, BZ - 1.6f, 0, 1);
  put(model_tree_decor(th, 3), 0, 0.05f, BZ - 1.6f, 0, 1);
  put(model_present_pile(1), 1.7f, 0.02f, BZ - 1.1f, -0.4f, 0.75f);
  put(model_present_pile(3), -1.5f, 0.02f, BZ - 1.3f, 0.5f, 0.6f);
  static const float FIRS[][4] = { { 4.6f, -4.0f, 6.5f, 1 }, { 7.4f, -5.2f, 7.5f, 2 }, { 10.6f, -3.6f, 6.0f, 3 }, { 13.4f, -5.6f, 8.0f, 4 }, { -12.6f, -3.0f, 6.2f, 5 },
                                    { -4.4f, -5.6f, 7.0f, 6 }, { 15.2f, 0.5f, 7.0f, 7 }, { -15.4f, 1.5f, 7.5f, 8 }, { 14.6f, 6.0f, 6.0f, 9 }, { -14.4f, 7.0f, 6.5f, 10 } };
  for (size_t i = 0; i < sizeof FIRS / sizeof FIRS[0]; i++) put(fir(FIRS[i][2], NULL), FIRS[i][0], 0.3f, BZ + FIRS[i][1], FIRS[i][3], 1);
  /* lamps at the back corners, the sled, drifts along the front */
  for (int s = -1; s <= 1; s += 2) {
    put(model_lamp(), (float)s * 3.0f, 0, BZ + 0.25f, 0, 1);
    cw_node lamp = cw_node_new("OmniLight3D", "Lamp");
    cw_node_add_child(W.node, lamp);
    cw_node3d_set_position(lamp, (t3_vec3){ (float)s * 3.0f, 2.75f, BZ + 0.25f });
    cw_node_set(lamp, "color", cw_val_color(1, 0.72f, 0.4f, 1));
    cw_node_set(lamp, "energy", cw_val_float(9));
    cw_node_set(lamp, "range", cw_val_float(7));
  }
  put(model_sled(), 9.3f, 0.02f, BZ + 0.6f, 0.6f, 1.1f);
  for (int s = -1; s <= 1; s += 2) put(model_snow_drift(8, 0.3f, 0.8f, 200 + s), (float)s * 6.0f, 0, HZ + 2.6f, 0, 1);
}

void world_init(cw_node root) {
  memset(&W, 0, sizeof W);
  models_init();
  W.camera = cw_node_get(root, "Camera");
  if (!cw_node_valid(W.camera)) CW_FATAL("snowball: the scene has no Camera");
  cw_node3d_look_at(W.camera, (t3_vec3){ 0, 0, -1.1f }, (t3_vec3){ 0, 1, 0 });
  W.node = cw_node_new("Node3D", "Yard");
  cw_node_add_child(root, W.node);
  W.yard = t3_group_new();
  cw_node3d_set_object(W.node, W.yard);
  t3_release(W.yard);
  ground();
  sim tmp;
  sim_init(&tmp, MAXP, 1);
  forts(&tmp);
  dressing();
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

static void print_at(float x, float z, float yaw, float w, float l) {
  int i = W.print_i++ % PRINTS;
  W.print_at[i] = (t3_vec3){ x, 0.02f, z };
  W.print_yaw[i] = yaw, W.print_w[i] = w, W.print_l[i] = l, W.print_age[i] = 0;
}

void world_events(const sim *s) {
  for (int e = 0; e < s->ev_n; e++) {
    const sb_event *v = &s->ev[e];
    if (v->kind == EV_STEP) {
      const snowman *p = &s->p[v->a];
      float side = (W.side[v->a] ^= 1) ? 0.18f : -0.18f, c = cosf(p->face), sn = sinf(p->face);
      print_at(v->x - sn * side, v->z + c * side, -p->face, 0.2f, 0.3f);
    } else if (v->kind == EV_FLOP) print_at(v->x, v->z, 0, 1.3f, 1.3f), W.flop_dir[v->a] = (float)(s->tick % 628) / 100.0f;
    else if (v->kind == EV_SPLAT && !v->a) print_at(v->x, v->z, (float)(s->tick % 7), 0.35f, 0.35f);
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
  float x = lerpf(q->x, p->x, alpha), z = lerpf(q->z, p->z, alpha);
  float d = wrap(p->face - W.face[i]);
  W.face[i] = wrap(W.face[i] + d * fminf(1, dt * 14));
  m->root->position = (t3_vec3){ x, 0, z };
  W.ring[i]->position = (t3_vec3){ x, 0, z };
  float speed = sqrtf(p->vx * p->vx + p->vz * p->vz);
  bool sliding = p->slide > 0, flopped = p->flop > 0;
  W.hop[i] += dt * speed * 2.4f;
  float hop = fabsf(sinf(W.hop[i] * PI_F)) * fminf(1, speed / 3.5f) * (sliding || sim_on_ice(x, z) ? 0 : 1);
  float t_hit = (float)p->wobble / 60.0f, amp = expf(-t_hit * 5) * 0.32f;
  float wob_z = amp * sinf(t_hit * 22), wob_x = amp * 0.6f * cosf(t_hit * 19);
  float lean = sliding ? 0.42f : fminf(speed / 4.4f, 1) * 0.1f;
  float squash = 1 - 0.07f * (1 - hop) * fminf(1, speed / 3.0f) - (p->charge > 0 ? 0.04f : 0);
  /* the throw: a stretch up then a squash */
  float th = (float)p->throw_anim / 60.0f;
  if (th < 0.25f) squash += 0.08f * sinf(th / 0.25f * PI_F);
  t3_object_set_rotation(m->root, 0, atan2f(cosf(W.face[i]), sinf(W.face[i])), 0);
  m->body->position.y = hop * 0.09f;
  m->body->scale = (t3_vec3){ 1 + (1 - squash) * 0.6f, squash, 1 + (1 - squash) * 0.6f };
  t3_object_set_rotation(m->body, lean + wob_x, 0, wob_z);
  /* a little snow knocked off with each hit */
  float lost = 1 - 0.06f * (float)p->hits_taken;
  static const float Y[3] = { 0.44f, 1.08f, 1.58f };
  float sp[3] = { 1, 1, 1 };
  for (int k = 0; k < 3; k++) {
    m->ball[k]->scale = (t3_vec3){ lost, lost, lost };
    m->ball[k]->position = (t3_vec3){ 0, Y[k] * (k ? lost : 1) - (k == 2 ? (1 - lost) * 0.3f : 0), 0 };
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
  else if (th < 0.22f) swing = lerpf(-1.4f, 1.0f, cw_smoothstep(0, 0.1f, th)) * (1 - cw_smoothstep(0.12f, 0.22f, th));
  float flail = flopped ? 0 : expf(-t_hit * 6) * sinf(t_hit * 30) * 0.6f;
  t3_object_set_rotation(m->arm[0], sway - flail * 0.5f, 0, -0.15f + flail);
  t3_object_set_rotation(m->arm[1], swing * 0.9f - sway, swing * 0.35f, 0.15f - flail);
  if (sliding) t3_object_set_rotation(m->arm[0], 0, 0, 0.9f), t3_object_set_rotation(m->arm[1], 0, 0, -0.9f);
  bool holding = !flopped && (p->ammo > 0 || p->gift == GIFT_CANNON) && th > 0.12f;
  m->hand_ball->visible = holding;
  float hb = p->gift == GIFT_GIANT ? 2.0f : 1 + charge * 0.9f;
  m->hand_ball->scale = (t3_vec3){ hb, hb, hb };
  m->scarf_tail->rotation.x = 0;
  t3_object_set_rotation(m->scarf_tail, -fminf(speed / 4.4f, 1) * 0.5f - (sliding ? 0.6f : 0) + sinf(W.time * 3 + (float)i) * 0.05f, 0, 0);
  /* the crown, the ice shield, the rebuild shimmer, the soft glow of a hit (swells over 3 ticks, fades over 15) */
  m->crown->visible = (s->leader == i || all_crowns()) && !flopped;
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

void world_update(const sim *s, const sim *prev, float alpha, float dt) {
  if (!W.ready) return;
  W.time += dt;
  { /* the snow's glints: their clock and the way to the sun */
    cw_surface_set_global("sparkle", "time", &W.time, 1);
    cw_node sun = cw_node_get(cw_node_parent(W.node), "Sun");
    if (cw_node_valid(sun)) {
      const t3_mat4 *m = cw_node3d_global_transform(sun);
      float d[4] = { m->e[8], m->e[9], m->e[10], 2.4f };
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
    o->visible = b->live;
    if (!b->live) continue;
    balls++;
    bool same = pb->live && pb->owner == b->owner && pb->age < b->age;
    float x = same ? lerpf(pb->x, b->x, alpha) : b->x, z = same ? lerpf(pb->z, b->z, alpha) : b->z, y = same ? lerpf(pb->y, b->y, alpha) : b->y;
    float sc = b->giant ? 4.7f : b->big ? 1.75f : 1.0f;
    if (b->giant) y = 0.8f;
    o->position = (t3_vec3){ x, y, z };
    o->scale = (t3_vec3){ sc, sc, sc };
    float roll = (float)b->age * (b->giant ? 0.09f : 0.25f);
    t3_object_set_rotation(o, roll, atan2f(b->vx, b->vz), 0);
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
}

bool world_point_on_screen(t3_vec3 p, cw_vec2 canvas, cw_vec2 *out) {
  float depth;
  *out = cw_camera3d_world_to_screen(W.camera, (cw_rect){ 0, 0, canvas.x, canvas.y }, p, &depth);
  return depth > 0 && out->x > -50 && out->y > -50 && out->x < canvas.x + 50 && out->y < canvas.y + 50;
}

bool world_head_on_screen(int who, cw_vec2 canvas, cw_vec2 *out) {
  if (who < 0 || who >= MAXP || !W.sm[who].root->visible) return false;
  t3_vec3 p = W.sm[who].root->position;
  p.y += 2.15f;
  return world_point_on_screen(p, canvas, out);
}

bool world_feet_on_screen(int who, cw_vec2 canvas, cw_vec2 *out) {
  if (who < 0 || who >= MAXP || !W.sm[who].root->visible) return false;
  return world_point_on_screen(W.sm[who].root->position, canvas, out);
}
