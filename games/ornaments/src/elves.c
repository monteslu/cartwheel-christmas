/* Each tree's elf, standing at its foot in its seat's colours (the elfbowl game's sculpted elf, assets/models/elf.glb):
 * it holds the next ornament out in front of it, tosses it up to the hook when the last one drops, claps at a pop,
 * jumps with its arms up at a chain, winces at a bonk and dances when its tree is lit. Springs on its arms, legs and
 * hat tip, a breath and a blink, eyes and mouth swapped for the mood. Presentation only. */
#include "game.h"

#define ELF_SCALE 0.46f
#define ELF_MID (0.6667f * ELF_SCALE) /* the model's origin is its middle */

enum { EYES_OPEN, EYES_WIDE, EYES_HAPPY, EYES_SHUT, EYES_DIZZY, EYES_N };
enum { MOUTH_SMILE, MOUTH_OPEN, MOUTH_O, MOUTH_N };
static const char *const EYE_NODES[EYES_N] = { "EyesOpen", "EyesWide", "EyesHappy", "EyesShut", "EyesDizzy" };
static const char *const MOUTH_NODES[MOUTH_N] = { "MouthSmile", "MouthOpen", "MouthO" };

typedef struct spring { float x, v; } spring;
static void spring_step(spring *s, float target, float k, float damp, float dt) {
  float a = k * (target - s->x) - damp * s->v;
  s->v += a * dt, s->x += s->v * dt;
}

typedef struct elf {
  cw_node node;
  t3_object *inst, *arm[2], *leg[2], *tip, *brows, *eyes[EYES_N], *shine, *wide_shine, *mouth[MOUTH_N];
  spring arm_up[2], arm_fwd[2], leg_fwd[2], tip_x, squash, brow, hop;
  float x, z, yaw, seed, t, blink_t;
  float toss_t, cheer_t, bonk_t;
  int cheer;            /* the last cheer: 1 pop, 2 chain, 3 lit */
  bool dancing;
} elf;

static struct {
  cw_res res;
  elf E[ORN_SEATS];
  t3_material *fur, *leather, *tights, *gold, *eye, *shine, *mouth;
  float raise;
  bool party;
  int trees;
} L;

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color srgb(uint32_t hex) { return (t3_color){ lin((float)((hex >> 16) & 255) / 255.0f), lin((float)((hex >> 8) & 255) / 255.0f), lin((float)(hex & 255) / 255.0f) }; }
static t3_material *felt(uint32_t hex) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  t3_color c = srgb(hex);
  m->color = c, m->roughness = 0.92f, m->metalness = 0, m->sheen = 0.5f, m->sheen_roughness = 0.5f;
  m->sheen_color = (t3_color){ 0.1f + c.r * 0.9f, 0.1f + c.g * 0.9f, 0.1f + c.b * 0.9f };
  return m;
}
static t3_material *plain(uint32_t hex, float rough, float metal, bool vcol) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = rough, m->metalness = metal, m->vertex_colors = vcol;
  return m;
}
static void set_material(t3_object *o, t3_material *m, const char *what) {
  if (!o || o->type != T3_MESH) CW_FATAL("ornaments: elf.glb's %s is not a mesh", what);
  t3_mesh *mesh = (t3_mesh *)o;
  for (int i = 0; i < mesh->material_count; i++) t3_retain(m), t3_release(mesh->materials[i]), mesh->materials[i] = m;
  o->cast_shadow = true, o->receive_shadow = true;
}
static t3_object *part(elf *e, const char *name) {
  t3_object *o = t3_object_get_by_name(e->inst, name);
  if (!o) CW_FATAL("ornaments: elf.glb has no %s", name);
  return o;
}
static t3_quat qaxis(float x, float y, float z, float a) { return t3_quat_from_axis_angle((t3_vec3){ x, y, z }, a); }
static t3_quat qmul(t3_quat a, t3_quat b) { return t3_quat_multiply(a, b); }

static void build_elf(elf *e, cw_node parent, int seat) {
  const seat_def *S = &SEATS[seat];
  char nm[16];
  snprintf(nm, sizeof nm, "Elf%d", seat);
  e->node = cw_node_new("Node3D", nm);
  cw_node_add_child(parent, e->node);
  t3_object *grp = t3_group_new();
  e->inst = cw_gltf_instantiate(L.res);
  if (!e->inst) CW_FATAL("ornaments: elf.glb did not instantiate");
  t3_object_add(grp, e->inst);
  cw_node3d_set_object(e->node, grp);
  t3_release(grp);
  static const uint32_t SKIN[4] = { 0xf5d0b5, 0xc98a5e, 0xe7b08a, 0x8d5a3b }, HAIR[4] = { 0x8a3b12, 0x1c1410, 0xe8b84a, 0x3a2416 };
  t3_material *tunic = felt(S->tunic), *hat = felt(S->hat), *collar = felt(S->hat), *mitten = felt(S->hat);
  t3_material *skin = t3_mesh_physical_material_new(0xffffff);
  skin->color = srgb(SKIN[seat]), skin->roughness = 0.55f, skin->vertex_colors = true;
  skin->sheen = 0.25f, skin->sheen_color = (t3_color){ 0.9f, 0.55f, 0.45f }, skin->sheen_roughness = 0.6f;
  t3_material *hair = plain(HAIR[seat], 0.62f, 0, false);
  set_material(part(e, "Tunic"), tunic, "Tunic");
  set_material(part(e, "Hat"), hat, "Hat");
  set_material(part(e, "HatTipMesh"), hat, "HatTipMesh");
  set_material(part(e, "Collar"), collar, "Collar");
  set_material(part(e, "MittenL"), mitten, "MittenL");
  set_material(part(e, "MittenR"), mitten, "MittenR");
  set_material(part(e, "SleeveL"), tunic, "SleeveL");
  set_material(part(e, "SleeveR"), tunic, "SleeveR");
  set_material(part(e, "Skin"), skin, "Skin");
  set_material(part(e, "Hair"), hair, "Hair");
  set_material(part(e, "HairTop"), hair, "HairTop");
  part(e, "HairTop")->visible = false;
  set_material(part(e, "BrowsMesh"), hair, "BrowsMesh");
  t3_release(tunic), t3_release(hat), t3_release(collar), t3_release(mitten), t3_release(skin), t3_release(hair);
  set_material(part(e, "Brim"), L.fur, "Brim");
  set_material(part(e, "CuffL"), L.fur, "CuffL");
  set_material(part(e, "CuffR"), L.fur, "CuffR");
  set_material(part(e, "BootL"), L.leather, "BootL");
  set_material(part(e, "BootR"), L.leather, "BootR");
  set_material(part(e, "Belt"), L.leather, "Belt");
  set_material(part(e, "StockingL"), L.tights, "StockingL");
  set_material(part(e, "StockingR"), L.tights, "StockingR");
  set_material(part(e, "Buckle"), L.gold, "Buckle");
  set_material(part(e, "Button"), L.gold, "Button");
  set_material(part(e, "Bell"), L.gold, "Bell");
  set_material(part(e, "Star"), L.gold, "Star");
  part(e, "Star")->visible = false;
  for (int k = 0; k < EYES_N; k++) set_material(e->eyes[k] = part(e, EYE_NODES[k]), L.eye, EYE_NODES[k]), e->eyes[k]->cast_shadow = false;
  set_material(e->shine = part(e, "EyesShine"), L.shine, "EyesShine");
  set_material(e->wide_shine = part(e, "EyesWideShine"), L.shine, "EyesWideShine");
  e->shine->cast_shadow = e->wide_shine->cast_shadow = false;
  for (int k = 0; k < MOUTH_N; k++) set_material(e->mouth[k] = part(e, MOUTH_NODES[k]), L.mouth, MOUTH_NODES[k]), e->mouth[k]->cast_shadow = false;
  e->arm[0] = part(e, "ArmL"), e->arm[1] = part(e, "ArmR");
  e->leg[0] = part(e, "LegL"), e->leg[1] = part(e, "LegR");
  e->tip = part(e, "HatTip"), e->brows = part(e, "Brows");
  e->seed = (float)seat * 0.37f + 0.11f;
  e->blink_t = 1 + e->seed * 3;
  e->toss_t = e->cheer_t = e->bonk_t = 99;
  cw_node3d_set_scale(e->node, (t3_vec3){ ELF_SCALE, ELF_SCALE, ELF_SCALE });
}

void elves_init(cw_node parent) {
  L.res = cw_res_load("models/elf.glb", CW_RES_GLTF);
  if (cw_res_get_state(L.res) != CW_RES_STATE_READY) CW_FATAL("ornaments: elf.glb did not load");
  L.fur = felt(0xf4f1ea);
  L.leather = plain(0x3a2416, 0.55f, 0, false);
  L.tights = plain(0xffffff, 0.8f, 0, true);
  L.gold = plain(0xf2c45a, 0.3f, 1, false);
  L.eye = plain(0x1a1210, 0.3f, 0, false);
  L.shine = t3_mesh_basic_material_new(0xffffff);
  L.mouth = plain(0xffffff, 0.5f, 0, true);
  for (int i = 0; i < ORN_SEATS; i++) build_elf(&L.E[i], parent, i);
}

void elves_layout(int trees, const float *tree_x) {
  L.trees = trees;
  for (int i = 0; i < ORN_SEATS; i++) {
    elf *e = &L.E[i];
    e->x = tree_x[i] + 0.95f, e->z = 1.12f, e->yaw = -0.35f;
    cw_node_set(e->node, "visible", cw_val_bool(i < trees));
  }
}
void elves_set_raise(float m) { L.raise = m; }
cw_node elves_node(int tree) { return L.E[tree].node; }
/* where its soles are (the grounding check), and how high it is hopping now */
float elves_sole_y(int tree) { return cw_node3d_global_position(L.E[tree].node).y - ELF_MID; }
float elves_hop(int tree) { return L.E[tree].hop.x > 0 ? L.E[tree].hop.x : 0; }

/* where it holds the next ornament: out in front of its chest */
t3_vec3 elves_hands(int tree) {
  const elf *e = &L.E[tree];
  float hop = e->hop.x;
  return (t3_vec3){ e->x + sinf(e->yaw) * 0.03f, 0.84f + hop + L.raise, e->z + cosf(e->yaw) * 0.03f };
}

void elves_toss(int tree) { L.E[tree].toss_t = 0; }
void elves_cheer(int tree, int how) {
  elf *e = &L.E[tree];
  if (how < 0) { e->bonk_t = 0; return; }
  if (how >= e->cheer || e->cheer_t > 0.6f) e->cheer = how, e->cheer_t = 0;
  if (how == 3) e->dancing = true;
}
void elves_party(bool on) { L.party = on; }

/* the warm-up (warm.c): every face part (every eye, shine and mouth) drawn both ways three.c can draw it, so each is
 * drawn at every graphics rung under the loading screen. three.c draws a part shown on several elves as one instanced
 * draw and a part shown on one elf alone as a plain draw: a program each. So with four trees laid out every part shows
 * on every elf, and with two on elf 0 alone. (The title's elves dance with happy shut eyes, and the open eyes' shine,
 * an unlit part, was first drawn alone in play, building a pipeline there at a rung the title never showed.) The next
 * elves_sync puts the faces back. */
void elves_warm(int trees) {
  for (int i = 0; i < ORN_SEATS; i++) {
    elf *e = &L.E[i];
    bool on = trees >= 4 || i == 0;
    for (int k = 0; k < EYES_N; k++) e->eyes[k]->visible = on;
    for (int k = 0; k < MOUTH_N; k++) e->mouth[k]->visible = on;
    e->shine->visible = e->wide_shine->visible = on;
  }
}

static void face(elf *e, int eyes, int mouth) {
  for (int k = 0; k < EYES_N; k++) e->eyes[k]->visible = k == eyes;
  e->shine->visible = eyes == EYES_OPEN;
  e->wide_shine->visible = eyes == EYES_WIDE;
  for (int k = 0; k < MOUTH_N; k++) e->mouth[k]->visible = k == mouth;
}

void elves_sync(const orn_night *n, float dt) {
  if (dt > 0.1f) dt = 0.1f;
  for (int i = 0; i < L.trees; i++) {
    elf *e = &L.E[i];
    bool lit = i < n->trees && n->t[i].done;
    if (!lit && !L.party) e->dancing = false;
    e->t += dt, e->toss_t += dt, e->cheer_t += dt, e->bonk_t += dt, e->blink_t -= dt;
    /* what the arms want: holding the next ornament out in front; flung up in a toss; up at a cheer; waving in a dance */
    float up[2] = { 2.75f, 2.75f }, fwd[2] = { 0.25f, 0.25f }, hop = 0; /* holding the next one up over its head */
    int eyes = EYES_OPEN, mouth = MOUTH_SMILE;
    if (e->toss_t < 0.35f) {
      float k = e->toss_t / 0.35f;
      up[0] = up[1] = 2.75f - 0.6f * sinf(k * 3.14159f), fwd[0] = fwd[1] = 0.25f + 0.9f * sinf(k * 3.14159f);
      mouth = MOUTH_OPEN;
    }
    if (e->cheer_t < (e->cheer >= 2 ? 1.1f : 0.6f)) {
      float k = e->cheer_t;
      if (e->cheer == 1) { /* a clap: both hands meet in front, twice */
        fwd[0] = fwd[1] = 1.4f, up[0] = up[1] = -0.15f + 0.35f * fabsf(sinf(k * 16));
        eyes = EYES_HAPPY, mouth = MOUTH_OPEN;
      } else { /* a jump with both arms up */
        up[0] = up[1] = 2.6f, fwd[0] = fwd[1] = 0.4f;
        hop = fabsf(sinf(k * 6.0f)) * 0.09f * (1 - k / 1.1f);
        eyes = EYES_HAPPY, mouth = MOUTH_OPEN;
      }
    }
    if (e->bonk_t < 0.5f) eyes = EYES_SHUT, mouth = MOUTH_O, up[0] = up[1] = 0.6f, fwd[0] = fwd[1] = 0.6f;
    if (e->dancing || L.party) {
      float k = e->t * 5.5f + e->seed * 4;
      up[0] = 2.2f + 0.5f * sinf(k), up[1] = 2.2f + 0.5f * sinf(k + 3.14159f), fwd[0] = fwd[1] = 0.5f;
      hop = fabsf(sinf(k)) * 0.06f;
      eyes = EYES_HAPPY, mouth = MOUTH_OPEN;
    }
    if (e->blink_t < 0) {
      if (eyes == EYES_OPEN) eyes = EYES_SHUT;
      if (e->blink_t < -0.12f) e->blink_t = 2.5f + 2.0f * fabsf(sinf(e->t * 3.7f + e->seed * 11));
    }
    face(e, eyes, mouth);
    for (int k = 0; k < 2; k++) {
      spring_step(&e->arm_up[k], up[k], 120, 12, dt), spring_step(&e->arm_fwd[k], fwd[k], 120, 12, dt);
      spring_step(&e->leg_fwd[k], hop > 0.02f ? (k ? 0.4f : -0.3f) : 0, 90, 10, dt);
    }
    spring_step(&e->hop, hop, 260, 18, dt);
    spring_step(&e->squash, hop > 0.01f ? -0.05f : 0.02f * sinf(e->t * 2.2f + e->seed), 150, 10, dt);
    spring_step(&e->tip_x, -e->hop.v * 0.25f + 0.1f * sinf(e->t * 1.3f + e->seed), 80, 5, dt);
    for (int k = 0; k < 2; k++) {
      float side = k == 0 ? -1.0f : 1.0f;
      e->arm[k]->quaternion = qmul(qaxis(0, 0, 1, side * e->arm_up[k].x), qaxis(1, 0, 0, -e->arm_fwd[k].x));
      e->leg[k]->quaternion = qmul(qaxis(0, 0, 1, 0), qaxis(1, 0, 0, -e->leg_fwd[k].x));
    }
    e->tip->quaternion = qaxis(1, 0, 0, e->tip_x.x);
    float sy = 1 + e->squash.x, sxz = 1 - e->squash.x * 0.5f;
    e->inst->scale = (t3_vec3){ sxz, sy, sxz };
    e->inst->position = (t3_vec3){ 0, 0.6667f * (sy - 1), 0 };
    cw_node3d_set_position(e->node, (t3_vec3){ e->x, ELF_MID + e->hop.x + L.raise, e->z });
    cw_node3d_set_quaternion(e->node, qaxis(0, 1, 0, e->yaw + 0.08f * sinf(e->t * 0.9f + e->seed * 5)));
  }
}
