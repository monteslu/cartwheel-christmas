/* The four kids who lay the track: each runs to their cursor's tile (beside it, on the snow, never in the river or on
 * the piece) holding a crate of track over their head, swings it down to lay a piece, and cheers when the train pulls
 * in. Skinned kids posed in code every frame (a run cycle from the distance covered, arms up under the crate, a
 * crouch to lay, a hop to cheer) with faces that grin and blink. Presentation only. */
#include "game.h"

#include "cartwheel/anim.h"
#include "cartwheel/ik.h"
#include "cartwheel/morph.h"

const kid_def KIDS[SEATS] = {
  { "Pip", "models/kids/pip.glb", 0xe33b2e },
  { "Juno", "models/kids/juno.glb", 0x2b6fe8 },
  { "Theo", "models/kids/theo.glb", 0x2fb350 },
  { "Mira", "models/kids/mira.glb", 0xf5c21b },
};

#define KID_SCALE 1.9f /* the kids larger than life beside the toy-sized train, so they read from the play camera high above */
typedef struct {
  cw_node root;
  t3_object *kid, *crate;
  cw_pose pose;
  int hips, spine, chest, neck, head, ua_l, la_l, ua_r, la_r, ul_l, ll_l, f_l, ul_r, ll_r, f_r;
  t3_vec3 hip_rest;
  t3_vec3 p;            /* where they stand */
  float yaw, phase, speed, lay_t, cheer, carry, grin, blink_t;
  int blink_next;
  bool on, settled; /* settled: at the spot it runs to */
} kid_vis;
static kid_vis K[SEATS];
static cw_res kid_res[SEATS], crate_res;
static bool cheering;
t3_vec3 kid_pos(int i) { return K[i].p; }
bool kid_settled(int i) { return K[i].settled; }
void kids_cheer(bool on) { cheering = on; }
void kids_place(int i) { if (i >= 0 && i < SEATS) K[i].lay_t = 0.0001f; }

static t3_quat qeuler(float x, float y, float z) {
  float sx, cx, sy, cy, sz, cz;
  cw_sincos(x * 0.5f, &sx, &cx), cw_sincos(y * 0.5f, &sy, &cy), cw_sincos(z * 0.5f, &sz, &cz);
  return (t3_quat){ sx * cy * cz + cx * sy * sz, cx * sy * cz - sx * cy * sz, cx * cy * sz + sx * sy * cz, cx * cy * cz - sx * sy * sz };
}
static void rot(kid_vis *v, int b, float x, float y, float z) {
  if (b < 0) return;
  v->pose.rot[b] = t3_quat_multiply(v->pose.rest_rot[b], qeuler(x, y, z));
}
static void shadows(t3_object *o) {
  o->cast_shadow = true, o->receive_shadow = true;
  o->frustum_culled = false; /* (posed far from the bind pose) */
  for (int k = 0; k < o->child_count; k++) shadows(o->children[k]);
}

void kids_init(void) {
  for (int i = 0; i < SEATS; i++) kid_res[i] = cw_res_load(KIDS[i].model, CW_RES_GLTF);
  crate_res = cw_res_load("models/crate.glb", CW_RES_GLTF);
  for (int i = 0; i < SEATS; i++) {
    kid_vis *v = &K[i];
    char nm[16];
    snprintf(nm, sizeof nm, "Kid%d", i + 1);
    v->root = cw_node_new("Node3D", nm);
    cw_node_add_child(world_level(), v->root);
    t3_object *o = cw_gltf_instantiate(kid_res[i]);
    if (!o) CW_FATAL("train: %s did not load", KIDS[i].model);
    shadows(o);
    t3_object_add(cw_node3d_object(v->root), o);
    t3_release(o);
    v->kid = o;
    if (!cw_pose_bind(&v->pose, o)) CW_FATAL("train: %s has no skeleton", KIDS[i].model);
#define B(n) cw_pose_find(&v->pose, n)
    v->hips = B("Hips"), v->spine = B("Spine"), v->chest = B("Chest"), v->neck = B("Neck"), v->head = B("Head");
    v->ua_l = B("UpperArmL"), v->la_l = B("LowerArmL"), v->ua_r = B("UpperArmR"), v->la_r = B("LowerArmR");
    v->ul_l = B("UpperLegL"), v->ll_l = B("LowerLegL"), v->f_l = B("FootL"), v->ul_r = B("UpperLegR"), v->ll_r = B("LowerLegR"), v->f_r = B("FootR");
#undef B
    v->hip_rest = v->pose.rest_pos[v->hips];
    t3_object *c = cw_gltf_instantiate(crate_res);
    if (!c) CW_FATAL("train: the crate did not load");
    shadows(c);
    c->scale = (t3_vec3){ 0.42f, 0.42f, 0.42f };
    t3_object_add(cw_node3d_object(v->root), c);
    t3_release(c);
    v->crate = c;
    v->blink_next = 80 + i * 41;
  }
}

/* where a kid stands for their cursor's tile: a corner of it on the snow (never in the water, never up a face) */
static t3_vec3 stand_at(const sim_game *G, int i) {
  const sim_seat *s = &G->s[i];
  if (cheering && G->state == RS_WON) { /* in a row on the snow in front of the train at the station, facing the camera */
    int gr = 0;
    for (int r = 0; r < ROWS; r++)
      if (G->L.t[r][G->L.w - 1].terrain == T_GOAL) gr = r;
    t3_vec3 g = tile_pos(G->L.w - 2, gr);
    float x = g.x - 2.0f + ((float)i - 1.5f) * 2.4f, z = g.z + 3.0f + (float)(i % 2) * 0.6f;
    return (t3_vec3){ x, world_ground(x, z), z };
  }
  t3_vec3 c = tile_pos(s->c, s->r);
  static const float OFF[8][2] = { { -1.5f, 1.4f }, { 1.5f, 1.4f }, { -1.5f, -1.2f }, { 1.5f, -1.2f }, { -2.4f, 0.4f }, { 2.4f, 0.4f }, { 0, 2.2f }, { -2.2f, 2.2f } };
  int start = i % 2; /* (two kids on one tile stand on different corners) */
  for (int k = 0; k < 8; k++) {
    const float *o = OFF[(k + start) % 8];
    float x = c.x + o[0], z = c.z + o[1], g = world_ground(x, z);
    if (g > -0.15f && g < 0.6f) return (t3_vec3){ x, g, z };
  }
  float x = c.x + OFF[start][0], z = c.z + OFF[start][1];
  return (t3_vec3){ x, world_ground(x, z), z };
}

void kids_reset(const sim_game *G) {
  for (int i = 0; i < SEATS; i++) {
    kid_vis *v = &K[i];
    v->p = stand_at(G, i);
    v->yaw = 0, v->phase = 0, v->speed = 0, v->lay_t = 0, v->cheer = 0, v->carry = 1;
    cheering = false;
  }
}

/* on screen, with a margin of a kid's width */
static bool in_view(t3_vec3 p) {
  cw_vec2 s, cv = cw_r2d_canvas_size();
  if (!view_project(p, &s)) return false;
  float m = cv.y * 0.2f; /* (a kid's height at the end camera) */
  return s.x > -m && s.x < cv.x + m && s.y > -m && s.y < cv.y + m;
}

static float wrap_pi(float a) {
  while (a > 3.14159265f) a -= 6.2831853f;
  while (a < -3.14159265f) a += 6.2831853f;
  return a;
}

void kids_draw(const sim_game *G, float dt) {
  for (int i = 0; i < SEATS; i++) {
    kid_vis *v = &K[i];
    v->on = i < G->seats || G->cpu_seat[i];
    cw_node_set(v->root, "visible", cw_val_bool(v->on));
    if (!v->on) continue;
    /* run to the tile: quick, easing in at the end */
    t3_vec3 want = stand_at(G, i);
    float dx = want.x - v->p.x, dz = want.z - v->p.z, d = sqrtf(dx * dx + dz * dz);
    if (cheering && d > 3.0f && !in_view(v->p)) { /* a kid left far behind (an idle seat) joins the lineup out of sight */
      v->p = want, v->speed = 0, dx = dz = d = 0;
    }
    v->settled = d < 0.6f;
    float sp = fminf(cheering ? 15.0f : 7.5f, d * 6.0f); /* to the lineup at a dash */
    v->speed = easef(v->speed, d > 0.05f ? sp : 0, fminf(1, dt * 10));
    if (d > 0.01f) {
      float step = fminf(d, v->speed * dt);
      v->p.x += dx / d * step, v->p.z += dz / d * step;
    }
    v->p.y = world_ground(v->p.x, v->p.z);
    /* facing: where they run, else toward their tile */
    t3_vec3 tc = tile_pos(G->s[i].c, G->s[i].r);
    float face = d > 0.3f ? atan2f(dx, dz) : atan2f(tc.x - v->p.x, tc.z - v->p.z);
    if (cheering && d < 1.5f) face = 0; /* in the lineup: toward the camera */
    v->yaw += wrap_pi(face - v->yaw) * fminf(1, dt * 9);
    v->phase += v->speed * dt * 2.2f;
    cw_node3d_set_position(v->root, v->p);
    cw_node_set(v->root, "scale", cw_val_vec3(KID_SCALE, KID_SCALE, KID_SCALE));
    cw_node3d_set_quaternion(v->root, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, v->yaw));
    /* the pose */
    float run = clampf(v->speed / 4.0f, 0, 1);
    if (v->lay_t > 0) { v->lay_t += dt; if (v->lay_t > 0.45f) v->lay_t = 0; }
    float lay = v->lay_t > 0 ? cw_sin(v->lay_t / 0.45f * 3.14159f) : 0;
    v->cheer = easef(v->cheer, cheering && d < 1.5f ? 1.0f : 0.0f, fminf(1, dt * 4)); /* the cheer once in the lineup, not on the way */
    float carry_want = G->supply > 0 && !cheering ? 1.0f : 0.0f;
    v->carry = easef(v->carry, carry_want, fminf(1, dt * 6));
    float c = v->cheer, ca = v->carry * (1 - lay) * (1 - c);
    for (int b = 0; b < v->pose.count; b++) v->pose.rot[b] = v->pose.rest_rot[b], v->pose.pos[b] = v->pose.rest_pos[b];
    float s = cw_sin(v->phase), s2 = cw_sin(v->phase * 2);
    float hop = c > 0.5f ? fmaxf(0, cw_sin(G->ticks * 0.11f + (float)i * 1.7f)) * 0.18f * c : 0;
    v->pose.pos[v->hips] = (t3_vec3){ v->hip_rest.x, v->hip_rest.y - 0.03f * run * fabsf(s2) - 0.16f * lay + hop, v->hip_rest.z };
    rot(v, v->spine, 0.12f * run + 0.35f * lay - 0.06f * c, 0, 0);
    rot(v, v->chest, 0.05f * run, 0.12f * s * run, 0);
    rot(v, v->head, -0.1f * run - 0.25f * lay * 0 - 0.18f * c, 0, 0);
    /* legs: the run's stride; a crouch to lay */
    rot(v, v->ul_l, -0.75f * s * run - 0.7f * lay, 0, 0.04f);
    rot(v, v->ul_r, 0.75f * s * run - 0.7f * lay, 0, -0.04f);
    rot(v, v->ll_l, (0.9f * fmaxf(0, s) + 0.2f) * run + 1.0f * lay, 0, 0);
    rot(v, v->ll_r, (0.9f * fmaxf(0, -s) + 0.2f) * run + 1.0f * lay, 0, 0);
    rot(v, v->f_l, -0.3f * lay, 0, 0), rot(v, v->f_r, -0.3f * lay, 0, 0);
    /* arms: up under the crate; swung forward and down to lay; pumping when running empty-handed; up to cheer */
    float pump = 0.6f * s * run * (1 - ca) * (1 - c);
    float up = 2.75f * ca + 2.5f * c;
    float wave = c * 0.3f * cw_sin(G->ticks * 0.15f + (float)i);
    rot(v, v->ua_l, -0.25f * ca - 1.2f * lay + pump, 0, up + 0.15f * (1 - ca) + wave);
    rot(v, v->ua_r, -0.25f * ca - 1.2f * lay - pump, 0, -up - 0.15f * (1 - ca) - wave);
    rot(v, v->la_l, -0.55f * ca - 0.3f * lay - 0.4f * (1 - ca) * run, 0, 0);
    rot(v, v->la_r, -0.55f * ca - 0.3f * lay - 0.4f * (1 - ca) * run, 0, 0);
    cw_pose_flush(&v->pose);
    /* the crate overhead (gone when the supply is out; lowered when laying) */
    if (v->crate) {
      v->crate->visible = v->carry > 0.05f && !cheering;
      float k = v->carry;
      t3_object_set_position(v->crate, 0, (1.42f + 0.02f * fabsf(s2) * run) * (1 - lay) + 0.35f * lay - 0.03f * run * fabsf(s2), 0.08f + 0.55f * lay);
      v->crate->scale = (t3_vec3){ 0.42f * k, 0.42f * k, 0.42f * k };
      t3_object_set_rotation(v->crate, 0.5f * lay, 0, 0);
    }
    /* the face: a grin, joy to cheer, a blink now and then */
    v->grin = easef(v->grin, 0.55f + 0.3f * lay, fminf(1, dt * 6));
    float blink = 0;
    if (--v->blink_next <= 0) v->blink_t = 0, v->blink_next = 140 + (i * 53 + G->ticks) % 170;
    if (v->blink_t < 11) { blink = v->blink_t < 4 ? (v->blink_t + 1) / 4.0f : 1 - (v->blink_t - 4) / 7.0f; v->blink_t += 1; }
    cw_morph_set(v->kid, "grin", v->grin * (1 - c));
    cw_morph_set(v->kid, "bliss", c * 0.9f);
    cw_morph_set(v->kid, "blink", c > 0.5f ? 0 : clampf(blink, 0, 1));
  }
}
