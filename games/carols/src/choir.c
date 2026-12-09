/* The four carolers (sledrace's kids, skinned, posed in code every frame): standing in the snow before a house, facing
 * the street, each holding a lantern on a short pole up in front of them. They sway with the beat; a sung note opens
 * the mouth and lifts the chin, flares the lantern and throws sparkles of the caroler's colour; a held note keeps the
 * mouth open and the lantern bright; a miss dims the lantern for a moment. Between houses they walk; at the end they
 * cheer with their lanterns up. Presentation only. */
#include "game.h"

const caroler_def CAROLER[NP] = {
  { "Pip", "models/kids/pip.glb", 0xE33B2E },
  { "Juno", "models/kids/juno.glb", 0x2B6FE8 },
  { "Theo", "models/kids/theo.glb", 0x2FB350 },
  { "Mira", "models/kids/mira.glb", 0xF5C21B },
};
/* where each stands, across the path from the door (a gap in the middle leaves the door in view) */
static const float SPOT_X[NP] = { -2.45f, -1.25f, 1.25f, 2.45f };
static const float SPOT_Z[NP] = { 1.35f, 1.05f, 1.05f, 1.35f };
static const float SPOT_YAW[NP] = { 0.22f, 0.1f, -0.1f, -0.22f };

typedef struct {
  cw_node root;
  t3_object *kid, *lantern;
  cw_pose pose;
  int hips, spine, chest, neck, head, ua_l, la_l, ua_r, la_r, ul_l, ll_l, f_l, ul_r, ll_r, f_r;
  t3_vec3 hip_rest;
  t3_material *glass, *flame;
  cw_node light;
  float sing, flare, dim, cheer, walk_ph, walk_k, blink_t, sway, mouth;
  int blink_next;
  t3_vec3 lantern_world, head_world;
} caroler;
static caroler C[NP];
static cw_res kid_res[NP], lantern_res;
static bool cheering;

static t3_quat qeuler(float x, float y, float z) {
  float sx, cx, sy, cy, sz, cz;
  cw_sincos(x * 0.5f, &sx, &cx), cw_sincos(y * 0.5f, &sy, &cy), cw_sincos(z * 0.5f, &sz, &cz);
  return (t3_quat){ sx * cy * cz + cx * sy * sz, cx * sy * cz - sx * cy * sz, cx * cy * sz + sx * sy * cz, cx * cy * cz - sx * sy * sz };
}
static void rot(caroler *v, int b, float x, float y, float z) {
  if (b >= 0) v->pose.rot[b] = t3_quat_multiply(v->pose.rest_rot[b], qeuler(x, y, z));
}
static float ease(float cur, float want, float k) { return cur + (want - cur) * k; }
static void shadows(t3_object *o, void *u) {
  (void)u;
  o->cast_shadow = o->receive_shadow = true;
  o->frustum_culled = false; /* posed far from the bind pose: its bind bounds would cull an arm */
}
static void find_mats(t3_object *o, void *u) {
  caroler *v = u;
  if (o->type != T3_MESH) return;
  t3_mesh *m = (t3_mesh *)o;
  for (int k = 0; k < m->material_count; k++) {
    t3_material *mt = m->materials[k];
    if (!mt || !mt->name) continue;
    bool glass = !strcmp(mt->name, "LanternGlow"), flame = !strcmp(mt->name, "Flame");
    if (!glass && !flame) continue;
    t3_material *own = t3_material_clone(mt); /* each lantern its own light */
    t3_release(m->materials[k]);
    m->materials[k] = own;
    if (glass) v->glass = own;
    else v->flame = own;
  }
}

void choir_init(void) {
  lantern_res = cw_res_load("models/hand_lantern.glb", CW_RES_GLTF);
  for (int i = 0; i < NP; i++) {
    caroler *v = &C[i];
    kid_res[i] = cw_res_load(CAROLER[i].model, CW_RES_GLTF);
    char nm[16];
    snprintf(nm, sizeof nm, "Caroler%d", i + 1);
    v->root = cw_node_new("Node3D", nm);
    cw_node_add_child(world_level(), v->root);
    t3_object *o = cw_gltf_instantiate(kid_res[i]);
    if (!o) CW_FATAL("carols: %s did not load", CAROLER[i].model);
    t3_object_traverse(o, shadows, NULL);
    t3_object_add(cw_node3d_object(v->root), o);
    t3_release(o);
    v->kid = o;
    if (!cw_pose_bind(&v->pose, o)) CW_FATAL("carols: %s has no skeleton", CAROLER[i].model);
#define B(n) cw_pose_find(&v->pose, n)
    v->hips = B("Hips"), v->spine = B("Spine"), v->chest = B("Chest"), v->neck = B("Neck"), v->head = B("Head");
    v->ua_l = B("UpperArmL"), v->la_l = B("LowerArmL"), v->ua_r = B("UpperArmR"), v->la_r = B("LowerArmR");
    v->ul_l = B("UpperLegL"), v->ll_l = B("LowerLegL"), v->f_l = B("FootL"), v->ul_r = B("UpperLegR"), v->ll_r = B("LowerLegR"), v->f_r = B("FootR");
#undef B
    v->hip_rest = v->pose.rest_pos[v->hips];
    t3_object *l = cw_gltf_instantiate(lantern_res);
    if (!l) CW_FATAL("carols: models/hand_lantern.glb did not load");
    t3_object_traverse(l, shadows, NULL);
    t3_object_traverse(l, find_mats, v);
    t3_object_add(cw_node3d_object(v->root), l);
    t3_release(l);
    v->lantern = l;
    v->light = cw_node_new("OmniLight3D", NULL);
    cw_node_add_child(world_level(), v->light);
    cw_node_set(v->light, "color", cw_val_color(1.0f, 0.72f, 0.38f, 1));
    cw_node_set(v->light, "range", cw_val_float(4.5f));
    cw_node_set(v->light, "energy", cw_val_float(3));
    v->blink_next = 80 + 41 * i;
  }
}

void choir_hit(int p, int great, bool together) {
  if (p < 0 || p >= NP) return;
  caroler *v = &C[p];
  v->sing = 1, v->flare = great ? 1.0f : 0.7f, v->dim = 0;
  world_burst(together ? "SparkGold" : (const char *[]){ "Spark0", "Spark1", "Spark2", "Spark3" }[p], v->lantern_world);
}
void choir_miss(int p) {
  if (p < 0 || p >= NP) return;
  C[p].dim = 1;
  world_burst("Breath", C[p].head_world);
}
void choir_cheer(bool on) { cheering = on; }
t3_vec3 choir_lantern(int p) { return C[p & 3].lantern_world; }
t3_vec3 choir_head(int p) { return C[p & 3].head_world; }
float choir_glow(int p) { const caroler *v = &C[p & 3]; return 1 + 1.2f * v->flare - 0.55f * v->dim; }

static void pose(caroler *v, int i, const cn_game *g, float beat_ph, float dt) {
  for (int b = 0; b < v->pose.count; b++) v->pose.rot[b] = v->pose.rest_rot[b], v->pose.pos[b] = v->pose.rest_pos[b];
  const cn_singer *s = g->song ? &g->s[i] : NULL;
  bool holding = s && s->holding >= 0;
  float k = 1 - cw_exp(-dt * 9);
  v->mouth = ease(v->mouth, holding ? 1.0f : fminf(1, v->sing * 1.3f), 1 - cw_exp(-dt * 20));
  v->cheer = ease(v->cheer, cheering ? 1.0f : 0.0f, 1 - cw_exp(-dt * 4));
  /* the sway: side to side with the beat, a little bounce in the knees on each beat */
  float sw = sinf(beat_ph * PI) * (1 - v->walk_k), bob = 0.5f - 0.5f * cosf(beat_ph * 2 * PI);
  v->sway = ease(v->sway, sw * 0.07f, k);
  float c = v->cheer, sing = v->mouth, wk = v->walk_k, wp = v->walk_ph;
  v->pose.pos[v->hips] = (t3_vec3){ v->hip_rest.x, v->hip_rest.y - 0.012f * bob * (1 - wk) + 0.01f * fabsf(sinf(wp)) * wk, v->hip_rest.z };
  rot(v, v->hips, 0, 0, v->sway);
  rot(v, v->spine, -0.05f - 0.06f * c + 0.08f * wk, 0, -v->sway * 0.6f);
  rot(v, v->chest, -0.04f * sing, 0, 0);
  rot(v, v->neck, -0.06f * sing, 0, 0);
  rot(v, v->head, -0.18f * sing - 0.12f * c, 0, -v->sway * 0.8f + 0.06f * sinf(beat_ph * PI + (float)i));
  /* the legs: straight, knees soft with the beat; a walk swings them */
  float leg = 0.45f * sinf(wp) * wk;
  rot(v, v->ul_l, -0.04f * bob * (1 - wk) + leg, 0, 0.04f);
  rot(v, v->ul_r, -0.04f * bob * (1 - wk) - leg, 0, -0.04f);
  rot(v, v->ll_l, 0.08f * bob * (1 - wk) + 0.5f * fmaxf(0, -sinf(wp)) * wk, 0, 0);
  rot(v, v->ll_r, 0.08f * bob * (1 - wk) + 0.5f * fmaxf(0, sinf(wp)) * wk, 0, 0);
  /* the lantern arm: up in front (higher on a held note, high overhead to cheer); the other arm swings in a walk or
   * rests on the chest, up too in a cheer */
  float up = 0.08f * v->flare + 0.12f * (holding ? 1.0f : 0.0f);
  rot(v, v->ua_r, -0.35f - up * 0.5f - 1.9f * c, 0, -1.05f - up - 0.1f * c);
  rot(v, v->la_r, -0.95f + 0.65f * c, 0, 0);
  rot(v, v->ua_l, -0.35f * sinf(wp) * wk - 0.35f * (1 - wk) * (1 - c) - 0.3f * c, 0, 0.18f + 2.4f * c);
  rot(v, v->la_l, -1.0f * (1 - wk) * (1 - c) - 0.3f * c, 0, 0);
  cw_pose_flush(&v->pose);
  cw_pose_update_model(&v->pose);
}

void choir_tick(const cn_game *g, float ms, float dt) {
  int walking = 0;
  float cx = world_choir_x(g, ms, &walking);
  float beat_ms = g->song ? 60000.0f / (float)g->song->bpm : 500;
  float beat_ph = fmodf(fmaxf(0, ms) / beat_ms, 2.0f);
  for (int i = 0; i < NP; i++) {
    caroler *v = &C[i];
    v->walk_k = ease(v->walk_k, walking ? 1.0f : 0.0f, 1 - cw_exp(-dt * 6));
    v->walk_ph += dt * 9.0f * v->walk_k;
    v->sing = fmaxf(0, v->sing - dt * 3.0f);
    v->flare = fmaxf(0, v->flare - dt * 2.2f);
    v->dim = fmaxf(0, v->dim - dt * 1.6f);
    /* stand at the spot, turned a little toward the door; on the walk, turned along the street */
    float yaw = SPOT_YAW[i] * (1 - v->walk_k) + 1.2f * v->walk_k;
    t3_vec3 p = { cx + SPOT_X[i], 0, SPOT_Z[i] };
    cw_node3d_set_position(v->root, p);
    cw_node3d_set_quaternion(v->root, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, yaw));
    pose(v, i, g, beat_ph, dt);
    /* the face: singing is bliss (the eyes smile shut, the mouth opens) with a little of the open O, a grin between
     * notes, bliss in a cheer */
    if (--v->blink_next <= 0) v->blink_t = 0, v->blink_next = 140 + (i * 61) % 170;
    float blink = 0;
    if (v->blink_t < 11) { blink = v->blink_t < 4 ? (v->blink_t + 1) / 4.0f : 1 - (v->blink_t - 4) / 7.0f; v->blink_t += 1; }
    cw_morph_set(v->kid, "fear", 0.25f * v->mouth * (1 - v->cheer));
    cw_morph_set(v->kid, "grin", 0.55f * (1 - v->mouth) * (1 - v->cheer));
    cw_morph_set(v->kid, "bliss", fmaxf(0.75f * v->mouth, 0.9f * v->cheer));
    cw_morph_set(v->kid, "blink", v->cheer > 0.5f || v->mouth > 0.3f ? 0 : fminf(1, fmaxf(0, blink)));
    /* the lantern in the right hand, upright, swinging a little */
    t3_vec3 hand = cw_pose_model_position(&v->pose, cw_pose_find(&v->pose, "HandR"));
    t3_object_set_position(v->lantern, hand.x, hand.y - 0.04f, hand.z + 0.02f);
    t3_object_set_rotation(v->lantern, 0.12f + 0.05f * sinf(beat_ph * PI), 0.0f, v->sway * 1.5f);
    v->lantern->matrix_world_needs_update = true;
    t3_object_update_matrix_world(cw_node3d_object(v->root), true);
    t3_vec3 lg = t3_vec3_apply_mat4((t3_vec3){ 0, 0.47f, 0.16f }, &v->lantern->matrix_world);
    v->lantern_world = lg;
    t3_vec3 hd = cw_pose_model_position(&v->pose, v->head);
    t3_object *ko = cw_node3d_object(v->root);
    v->head_world = t3_vec3_apply_mat4((t3_vec3){ hd.x, hd.y + 0.15f, hd.z + 0.18f }, &ko->matrix_world);
    float glow = choir_glow(i);
    if (v->glass) v->glass->emissive_intensity = 2.0f * glow, v->glass->version++;
    if (v->flame) v->flame->emissive_intensity = 4.0f * glow, v->flame->version++;
    cw_node3d_set_position(v->light, lg);
    cw_node_set(v->light, "energy", cw_val_float(2.2f * glow));
  }
}
