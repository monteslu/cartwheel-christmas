/* The elves: a baker beside each board in the seat's colours, three judges who come out at the end of a round, and
 * everyone on the cake podium at the end of a game. The model is elfbowl's sculpted elf (assets/models/elf.glb, made by
 * games/elfbowl/tools/elf/make-elf.mjs, same author, MIT), posed every frame here:
 *
 *   a baker   watches its piece come down, leaning toward it and pointing; turns its head to the house; claps and hops
 *             when a roof or the icing goes on; gasps (eyes wide, mouth an O, hands up) when a piece falls off; wobbles
 *             with the mixer
 *   a judge   hops out in front of the house it judges and holds up its card (height, candy, style) as the stars fill
 *   the podium every elf on the cake tiers, the winner's jumping highest
 *
 * Render only. */
#include "game.h"

enum { EYES_OPEN, EYES_WIDE, EYES_HAPPY, EYES_SHUT, EYES_DIZZY, EYES_N };
enum { MOUTH_SMILE, MOUTH_OPEN, MOUTH_O, MOUTH_N };
static const char *const EYE_NODES[EYES_N] = { "EyesOpen", "EyesWide", "EyesHappy", "EyesShut", "EyesDizzy" };
static const char *const MOUTH_NODES[MOUTH_N] = { "MouthSmile", "MouthOpen", "MouthO" };
#define ELF_SCALE 0.95f
#define ELF_MID (0.6667f * ELF_SCALE) /* the model's origin over its soles */

typedef struct spring { float x, v; } spring;
static void spring_step(spring *s, float target, float k, float damp, float dt) {
  float a = k * (target - s->x) - damp * s->v;
  s->v += a * dt, s->x += s->v * dt;
}

typedef struct elf {
  cw_node node;
  t3_object *inst, *arm[2], *leg[2], *tip, *brows, *eyes[EYES_N], *shine, *wide_shine, *mouth[MOUTH_N], *star, *hair_top;
  float seed, yaw, blink_t, cheer_t, cheer_k, gasp_t, hop_v, hop_y, t;
  spring arm_up[2], arm_fwd[2], leg_fwd[2], tip_x, tip_z, squash, brow, lean, turn;
  t3_vec3 at;
  bool shown;
} elf;

/* how far apart the judges stand (metres) so their cards, drawn a fixed size on the screen, sit side by side and never
 * over each other: the HUD works it out from the judges' camera each frame */
float elves_judge_gap;
float judge_gap(const sim_game *g) { return fmaxf(g->mode == MODE_TOGETHER ? 1.2f : 0.95f, elves_judge_gap); }
float judge_x(const sim_game *g, int b, int k) { return board_x(g, b) + g->b[b].half_w + 0.55f + ((float)k + 0.5f) * judge_gap(g); }

static struct {
  cw_node root;
  cw_res res;
  elf baker[SEATS], judge[3], card_node[3];
  cw_node cards[3];
  t3_material *fur, *leather, *tights, *gold, *eye, *shine, *mouth;
  cw_node podium;
  bool on_podium;
  int place[SEATS];
  float t, judge_t;
  int judge_board;
} E;

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color srgb(uint32_t h) { return (t3_color){ lin((float)((h >> 16) & 255) / 255.0f), lin((float)((h >> 8) & 255) / 255.0f), lin((float)(h & 255) / 255.0f) }; }
static float hash01(float x) { float s = sinf(x * 127.1f) * 43758.5453f; return s - floorf(s); }

/* felt: matte cloth with a soft sheen at grazing angles */
static t3_material *felt(uint32_t hex) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = 0.92f, m->metalness = 0;
  m->sheen = 0.5f, m->sheen_roughness = 0.5f;
  t3_color c = srgb(hex);
  m->sheen_color = (t3_color){ 0.1f + c.r * 0.9f, 0.1f + c.g * 0.9f, 0.1f + c.b * 0.9f };
  return m;
}
static t3_material *plain(uint32_t hex, float rough, float metal, bool vcol) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = rough, m->metalness = metal, m->vertex_colors = vcol;
  return m;
}
static t3_material *coated(uint32_t hex, float rough, float coat, float coat_rough) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = srgb(hex), m->roughness = rough, m->metalness = 0, m->clearcoat = coat, m->clearcoat_roughness = coat_rough;
  return m;
}

static void set_material(t3_object *o, t3_material *m, const char *what) {
  if (!o || o->type != T3_MESH) CW_FATAL("gingerbread: elf.glb's %s is not a mesh", what);
  t3_mesh *mesh = (t3_mesh *)o;
  for (int i = 0; i < mesh->material_count; i++) {
    t3_retain(m);
    t3_release(mesh->materials[i]);
    mesh->materials[i] = m;
  }
  o->cast_shadow = true, o->receive_shadow = true;
}
static t3_object *part(elf *e, const char *name) {
  t3_object *o = t3_object_get_by_name(e->inst, name);
  if (!o) CW_FATAL("gingerbread: elf.glb has no %s", name);
  return o;
}

typedef struct { uint32_t tunic, hat, collar, mitten, skin, hair; } look;
static void build_elf(elf *e, const char *name, look L, float seed) {
  e->node = cw_node_new("Node3D", name);
  cw_node_add_child(E.root, e->node);
  t3_object *grp = t3_group_new();
  e->inst = cw_gltf_instantiate(E.res);
  if (!e->inst) CW_FATAL("gingerbread: elf.glb did not instantiate");
  t3_object_add(grp, e->inst);
  cw_node3d_set_object(e->node, grp);
  t3_release(grp);
  t3_material *tunic = felt(L.tunic), *hat = felt(L.hat), *collar = felt(L.collar), *mitten = felt(L.mitten);
  t3_material *skin = t3_mesh_physical_material_new(0xffffff);
  skin->color = srgb(L.skin), skin->roughness = 0.55f, skin->vertex_colors = true;
  skin->sheen = 0.25f, skin->sheen_color = (t3_color){ 0.9f, 0.55f, 0.45f }, skin->sheen_roughness = 0.6f;
  t3_material *hair = plain(L.hair, 0.62f, 0, false);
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
  set_material(e->hair_top = part(e, "HairTop"), hair, "HairTop");
  e->hair_top->visible = false;
  set_material(part(e, "BrowsMesh"), hair, "BrowsMesh");
  t3_release(tunic), t3_release(hat), t3_release(collar), t3_release(mitten), t3_release(skin), t3_release(hair);
  set_material(part(e, "Brim"), E.fur, "Brim");
  set_material(part(e, "CuffL"), E.fur, "CuffL");
  set_material(part(e, "CuffR"), E.fur, "CuffR");
  set_material(part(e, "BootL"), E.leather, "BootL");
  set_material(part(e, "BootR"), E.leather, "BootR");
  set_material(part(e, "Belt"), E.leather, "Belt");
  set_material(part(e, "StockingL"), E.tights, "StockingL");
  set_material(part(e, "StockingR"), E.tights, "StockingR");
  set_material(part(e, "Buckle"), E.gold, "Buckle");
  set_material(part(e, "Button"), E.gold, "Button");
  set_material(part(e, "Bell"), E.gold, "Bell");
  set_material(part(e, "Star"), E.gold, "Star");
  for (int k = 0; k < EYES_N; k++) set_material(e->eyes[k] = part(e, EYE_NODES[k]), E.eye, EYE_NODES[k]);
  set_material(e->shine = part(e, "EyesShine"), E.shine, "EyesShine");
  set_material(e->wide_shine = part(e, "EyesWideShine"), E.shine, "EyesWideShine");
  for (int k = 0; k < MOUTH_N; k++) set_material(e->mouth[k] = part(e, MOUTH_NODES[k]), E.mouth, MOUTH_NODES[k]);
  for (int k = 0; k < EYES_N; k++) e->eyes[k]->cast_shadow = false;
  for (int k = 0; k < MOUTH_N; k++) e->mouth[k]->cast_shadow = false;
  e->shine->cast_shadow = e->wide_shine->cast_shadow = false;
  e->arm[0] = part(e, "ArmL"), e->arm[1] = part(e, "ArmR");
  e->leg[0] = part(e, "LegL"), e->leg[1] = part(e, "LegR");
  e->tip = part(e, "HatTip"), e->brows = part(e, "Brows");
  e->star = part(e, "Star");
  e->star->visible = false;
  e->seed = seed, e->blink_t = 1 + seed * 3;
  cw_node3d_set_scale(e->node, (t3_vec3){ ELF_SCALE, ELF_SCALE, ELF_SCALE });
}

static void face(elf *e, int eyes, int mouth) {
  for (int k = 0; k < EYES_N; k++) e->eyes[k]->visible = k == eyes;
  e->shine->visible = eyes == EYES_OPEN;
  e->wide_shine->visible = eyes == EYES_WIDE;
  for (int k = 0; k < MOUTH_N; k++) e->mouth[k]->visible = k == mouth;
}
static t3_quat qaxis(float x, float y, float z, float a) { return t3_quat_from_axis_angle((t3_vec3){ x, y, z }, a); }
static t3_quat qmul(t3_quat a, t3_quat b) { return t3_quat_multiply(a, b); }

/* the cards the judges hold: a cream board in a gold frame on a stick (the HUD draws its picture and stars over it) */
static cw_node make_card(const char *name) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(E.root, n);
  t3_object *grp = t3_group_new();
  t3_geometry *board = t3_box_geometry_new(0.62f, 0.46f, 0.03f, 1, 1, 1);
  t3_geometry_translate(board, 0, 0.62f, 0);
  t3_mesh *mb = t3_mesh_new(board, plain(0xfbf3df, 0.7f, 0, false));
  t3_geometry *frame = t3_box_geometry_new(0.68f, 0.52f, 0.02f, 1, 1, 1);
  t3_geometry_translate(frame, 0, 0.62f, -0.015f);
  t3_mesh *mf = t3_mesh_new(frame, plain(0xd9a441, 0.3f, 1, false));
  t3_geometry *stick = t3_cylinder_geometry_new(0.018f, 0.018f, 0.5f, 8, 1, false);
  t3_geometry_translate(stick, 0, 0.2f, -0.03f);
  t3_mesh *ms = t3_mesh_new(stick, plain(0xb07840, 0.6f, 0, false));
  t3_mesh *all[3] = { mb, mf, ms };
  for (int k = 0; k < 3; k++) {
    all[k]->base.cast_shadow = true, all[k]->base.receive_shadow = true;
    t3_object_add(grp, all[k]);
    t3_release(all[k]);
  }
  t3_release(board), t3_release(frame), t3_release(stick);
  cw_node3d_set_object(n, grp);
  t3_release(grp);
  cw_node_set(n, "visible", cw_val_bool(false));
  return n;
}

/* the podium: three iced cake tiers on the counter's front, first in the middle */
static float podium_top[4];
static void make_podium(void) {
  E.podium = cw_node_new("Node3D", "Podium");
  cw_node_add_child(E.root, E.podium);
  t3_object *grp = t3_group_new();
  static const float H[3] = { 0.75f, 0.55f, 0.4f }, X[3] = { 0, -1.25f, 1.25f };
  static const uint32_t C[3] = { 0xf2c43a, 0xd8dee8, 0xe08a48 };
  for (int k = 0; k < 3; k++) {
    t3_geometry *g = t3_cylinder_geometry_new(0.55f, 0.58f, H[k], 40, 1, false);
    t3_geometry_translate(g, X[k], H[k] * 0.5f, 0);
    t3_material *m = t3_mesh_physical_material_new(0xffffff);
    m->color = srgb(C[k]), m->roughness = 0.5f, m->sheen = 0.5f, m->sheen_color = (t3_color){ 1, 1, 1 };
    t3_mesh *mm = t3_mesh_new(g, m);
    mm->base.cast_shadow = mm->base.receive_shadow = true;
    t3_object_add(grp, mm);
    t3_release(mm), t3_release(g), t3_release(m);
    /* a drip of white icing round the top edge */
    t3_geometry *d = t3_torus_geometry_new(0.55f, 0.04f, 10, 48, 6.2831853f);
    t3_geometry_rotate_x(d, 1.5707964f);
    t3_geometry_translate(d, X[k], H[k] - 0.01f, 0);
    t3_mesh *dm = t3_mesh_new(d, plain(0xfbf8f2, 0.45f, 0, false));
    dm->base.cast_shadow = true, dm->base.receive_shadow = true;
    t3_object_add(grp, dm);
    t3_release(dm), t3_release(d);
    podium_top[k + 1] = H[k];
  }
  cw_node3d_set_object(E.podium, grp);
  t3_release(grp);
  cw_node3d_set_position(E.podium, (t3_vec3){ 0, 0, 1.0f });
  cw_node_set(E.podium, "visible", cw_val_bool(false));
}

void elves_init(void) {
  memset(&E, 0, sizeof E);
  E.root = cw_node_new("Node3D", "Elves");
  cw_node_add_child(world_level(), E.root);
  E.res = cw_res_load("models/elf.glb", CW_RES_GLTF);
  if (cw_res_get_state(E.res) != CW_RES_STATE_READY) CW_FATAL("gingerbread: models/elf.glb did not load");
  E.fur = t3_mesh_physical_material_new(0xffffff);
  E.fur->color = srgb(0xf4f1ea), E.fur->roughness = 1, E.fur->sheen = 1, E.fur->sheen_color = (t3_color){ 1, 1, 1 }, E.fur->sheen_roughness = 0.35f;
  E.leather = coated(0x5a2e16, 0.42f, 0.5f, 0.3f);
  E.tights = plain(0xffffff, 0.85f, 0, true);
  E.gold = plain(0xf2c45a, 0.26f, 1, false);
  E.eye = coated(0x0b080a, 0.2f, 1, 0.04f);
  E.shine = plain(0xffffff, 0.4f, 0, false);
  E.shine->emissive = (t3_color){ 1, 1, 1 }, E.shine->emissive_intensity = 0.8f;
  E.mouth = plain(0xffffff, 0.45f, 0, true);
  static const uint32_t SKIN[SEATS] = { 0xf5d0b5, 0xc98a5e, 0xe7b08a, 0x8d5a3b }, HAIR[SEATS] = { 0x8a3b12, 0x1c1410, 0xe8b84a, 0x1c1410 };
  for (int s = 0; s < SEATS; s++) {
    char n[16];
    snprintf(n, sizeof n, "Baker%d", s);
    look L = { BAKERS[s].color, BAKERS[s].hat, 0xf7f0e6, BAKERS[s].hat, SKIN[s], HAIR[s] };
    build_elf(&E.baker[s], n, L, hash01((float)s + 0.37f));
  }
  /* the judges: chef's whites and gold */
  static const look J[3] = { { 0xf4f1ea, 0xd0141f, 0xd9a441, 0xf4f1ea, 0xf0c3a2, 0xdcdcdc }, { 0xf4f1ea, 0x1e9a3a, 0xd9a441, 0xf4f1ea, 0x9c6644, 0x1c1410 },
                             { 0xf4f1ea, 0x2a6fd8, 0xd9a441, 0xf4f1ea, 0xe7b08a, 0xc4561c } };
  for (int k = 0; k < 3; k++) {
    char n[16];
    snprintf(n, sizeof n, "Judge%d", k);
    build_elf(&E.judge[k], n, J[k], hash01((float)k * 2.1f + 5));
    cw_node_set(E.judge[k].node, "visible", cw_val_bool(false));
    snprintf(n, sizeof n, "Card%d", k);
    E.cards[k] = make_card(n);
  }
  make_podium();
}

/* where each baker stands: beside its board, on the counter's front */
static t3_vec3 baker_spot(const sim_game *g, int s, float *yaw) {
  if (g->mode == MODE_TOGETHER) {
    float hw = g->b[0].half_w + 0.75f, side = s % 2 ? 1.0f : -1.0f;
    *yaw = -side * 0.5f;
    return (t3_vec3){ side * (hw + 0.85f * (float)(s / 2)), 0, 0.95f - 0.25f * (float)(s / 2) };
  }
  *yaw = -0.45f;
  return (t3_vec3){ board_x(g, g->s[s].board) + 2.15f, 0, 0.95f };
}

void elves_place(const sim_game *g) {
  for (int s = 0; s < SEATS; s++) {
    elf *e = &E.baker[s];
    bool on = s < g->seats;
    cw_node_set(e->node, "visible", cw_val_bool(on));
    if (!on) continue;
    float yaw;
    e->at = baker_spot(g, s, &yaw);
    e->yaw = yaw;
  }
}

void elves_cheer(int s, float k) {
  if (s < 0 || s >= SEATS) return;
  E.baker[s].cheer_t = 1.2f, E.baker[s].cheer_k = k;
  if (E.baker[s].hop_y <= 0.001f) E.baker[s].hop_v = 1.6f + 1.2f * k;
}
void elves_gasp(int s) {
  if (s < 0 || s >= SEATS) return;
  E.baker[s].gasp_t = 1.4f;
  if (E.baker[s].hop_y <= 0.001f) E.baker[s].hop_v = 1.2f;
}

/* one elf posed: arms (up, forward), legs, the hat tip, the brows, a squash, the body's lean and turn */
static void pose(elf *e, float dt, t3_vec3 pos, float yaw, float up_t[2], float fwd_t[2], float lean_t, float turn_t, float squash_t, float brow_t, int eyes, int mouth) {
  for (int k = 0; k < 2; k++) spring_step(&e->arm_up[k], up_t[k], 120, 12, dt), spring_step(&e->arm_fwd[k], fwd_t[k], 120, 12, dt);
  spring_step(&e->lean, lean_t, 60, 9, dt), spring_step(&e->turn, turn_t, 40, 9, dt);
  spring_step(&e->squash, squash_t, 160, 10, dt), spring_step(&e->brow, brow_t, 160, 14, dt);
  spring_step(&e->tip_x, -e->lean.v * 0.05f + e->hop_v * 0.08f, 90, 5, dt), spring_step(&e->tip_z, e->lean.x * 0.6f, 90, 5, dt);
  e->tip->quaternion = qmul(qaxis(1, 0, 0, e->tip_x.x), qaxis(0, 0, 1, e->tip_z.x));
  for (int k = 0; k < 2; k++) {
    float side = k == 0 ? -1.0f : 1.0f;
    e->arm[k]->quaternion = qmul(qaxis(0, 0, 1, side * e->arm_up[k].x), qaxis(1, 0, 0, -e->arm_fwd[k].x));
    float step = e->hop_y > 0.01f ? 0.35f * side : 0;
    e->leg[k]->quaternion = qmul(qaxis(0, 0, 1, side * 0.05f), qaxis(1, 0, 0, step));
  }
  e->brows->position.y = (79.0f - 60.0f) / 90.0f + e->brow.x * 0.06f;
  float sy = 1 + e->squash.x, sxz = 1 - e->squash.x * 0.5f;
  e->inst->scale = (t3_vec3){ sxz, sy, sxz };
  e->inst->position.y = 0.6667f * (sy - 1);
  face(e, eyes, mouth);
  cw_node3d_set_position(e->node, (t3_vec3){ pos.x, pos.y + ELF_MID + e->hop_y, pos.z });
  cw_node3d_set_quaternion(e->node, qmul(qaxis(0, 1, 0, yaw + e->turn.x), qaxis(0, 0, 1, -e->lean.x)));
}

static void hop_step(elf *e, float dt) {
  if (e->hop_y > 0 || e->hop_v > 0) {
    e->hop_v -= 9.8f * dt, e->hop_y += e->hop_v * dt;
    if (e->hop_y <= 0) e->hop_y = 0, e->hop_v = 0, e->squash.v -= 1.2f; /* a landing squash */
  }
}

void elves_tick(const sim_game *g, float dt) {
  E.t += dt;
  for (int s = 0; s < g->seats && s < SEATS; s++) {
    elf *e = &E.baker[s];
    e->t += dt;
    hop_step(e, dt);
    if (e->cheer_t > 0) e->cheer_t -= dt;
    if (e->gasp_t > 0) e->gasp_t -= dt;
    float up_t[2] = { 0.18f, 0.18f }, fwd_t[2] = { 0, 0 }, lean_t = 0, turn_t = 0, squash_t = 0.015f * sinf(e->t * 2.1f + e->seed * 6), brow_t = 0;
    int eyes = EYES_OPEN, mouth = MOUTH_SMILE;
    e->blink_t -= dt;
    if (e->blink_t < 0) eyes = EYES_HAPPY;
    if (e->blink_t < -0.13f) e->blink_t = 2 + 3 * hash01(e->seed + E.t);
    t3_vec3 pos = e->at;
    if (E.on_podium && E.place[s] > 0) {
      int pl = E.place[s] <= 3 ? E.place[s] : 3;
      static const float PX[4] = { 0, 0, -1.25f, 1.25f };
      /* fourth stands on the counter beside the bronze tier */
      pos = E.place[s] > 3 ? (t3_vec3){ 2.45f, 0, 1.0f } : (t3_vec3){ PX[pl], podium_top[pl], 1.0f };
      float tt = E.t * (E.place[s] == 1 ? 7.5f : 5.0f) + e->seed * 6.2831853f;
      e->hop_y = fabsf(sinf(tt)) * (E.place[s] == 1 ? 0.35f : 0.15f), e->hop_v = 0;
      up_t[0] = up_t[1] = E.place[s] == 1 ? 2.7f + 0.25f * sinf(tt * 1.6f) : 1.6f + 0.3f * sinf(tt);
      eyes = EYES_HAPPY, mouth = MOUTH_OPEN, brow_t = 1;
      pose(e, dt, pos, 0, up_t, fwd_t, 0, 0, 0.04f * cosf(tt * 2), brow_t, eyes, mouth);
      continue;
    }
    /* watching its piece: leaning toward where it is, the near arm pointing up at it */
    const sim_seat *st = &g->s[s];
    float wx = 0;
    if (st->piece >= 0 && g->state == R_PLAY) {
      const sim_piece *p = &g->b[st->board].p[st->piece];
      wx = board_x(g, st->board) + p->x - pos.x;
      lean_t = fmaxf(-0.18f, fminf(0.18f, wx * 0.08f)) * -1.0f;
      turn_t = fmaxf(-0.6f, fminf(0.6f, wx * 0.25f)) * (wx < 0 ? 1 : 1) - e->yaw * 0.3f;
      int arm = wx < 0 ? 0 : 1;
      up_t[arm] = 2.4f + 0.12f * sinf(e->t * 3);
      fwd_t[arm] = 0.5f;
    }
    if (g->mixer_on == 2) squash_t += 0.04f * sinf(E.t * 50), lean_t += 0.05f * sinf(E.t * 23);
    if (g->mixer_on == 1) eyes = EYES_WIDE, brow_t = 0.8f;
    if (e->cheer_t > 0) {
      float k = e->cheer_t / 1.2f;
      up_t[0] = up_t[1] = 2.6f + 0.3f * sinf(e->t * 14);
      fwd_t[0] = fwd_t[1] = 0.3f * k;
      eyes = EYES_HAPPY, mouth = MOUTH_OPEN, brow_t = 1;
    }
    if (e->gasp_t > 0) {
      up_t[0] = up_t[1] = 2.0f, fwd_t[0] = fwd_t[1] = 1.2f;
      eyes = EYES_WIDE, mouth = MOUTH_O, brow_t = 1.6f, lean_t = 0.12f;
    }
    pose(e, dt, pos, e->yaw, up_t, fwd_t, lean_t, turn_t, squash_t, brow_t, eyes, mouth);
  }
  /* the judges */
  for (int k = 0; k < 3; k++) {
    elf *e = &E.judge[k];
    if (E.judge_board < 0) {
      cw_node_set(e->node, "visible", cw_val_bool(false));
      cw_node_set(E.cards[k], "visible", cw_val_bool(false));
      continue;
    }
    e->t += dt;
    float appear = fminf(1, fmaxf(0, (E.judge_t - 0.12f * (float)k) / 0.35f));
    cw_node_set(e->node, "visible", cw_val_bool(appear > 0));
    float bx = judge_x(g, E.judge_board, k);
    float hop = appear < 1 ? sinf(appear * 3.14159f) * 0.4f : 0;
    float raise = fminf(1, fmaxf(0, (E.judge_t - 0.5f - 0.35f * (float)k) / 0.3f));
    /* the card comes out as it goes up, when the HUD draws its picture and stars on it (never a blank card) */
    cw_node_set(E.cards[k], "visible", cw_val_bool(raise > 0));
    float up_t[2] = { 0.3f + 2.2f * raise, 0.3f + 2.2f * raise }, fwd_t[2] = { 0.6f * raise, 0.6f * raise };
    e->hop_y = hop;
    t3_vec3 pos = { bx, 0, 1.45f };
    pose(e, dt, pos, 0, up_t, fwd_t, 0, 0, 0.02f * sinf(e->t * 3), raise, raise > 0.9f ? EYES_HAPPY : EYES_OPEN, raise > 0.9f ? MOUTH_OPEN : MOUTH_SMILE);
    /* the card, held up over the judge's head */
    cw_node3d_set_position(E.cards[k], (t3_vec3){ bx, ELF_MID + 0.15f + 0.55f * raise + hop, 1.6f });
    float cs = raise * raise * (3 - 2 * raise); /* (as the HUD's card grows over it) */
    cw_node3d_set_scale(E.cards[k], (t3_vec3){ cs, cs, cs });
  }
}

void elves_judges(int board, float t, const int stars[3]) {
  (void)stars;
  E.judge_board = board, E.judge_t = t;
}

/* the card's middle in the world, for the HUD's picture and stars */
t3_vec3 elves_card(int k) {
  t3_vec3 p = cw_node3d_position(E.cards[k]);
  p.y += 0.62f;
  return p;
}

void elves_podium(bool on, const int place[SEATS]) {
  E.on_podium = on;
  cw_node_set(E.podium, "visible", cw_val_bool(on));
  for (int s = 0; s < SEATS; s++) E.place[s] = on && place ? place[s] : 0;
}

t3_vec3 elves_head(int s) {
  t3_vec3 p = cw_node3d_position(E.baker[s].node);
  p.y += 0.75f;
  return p;
}

/* the warm-up: the judges, their cards and the podium shown once so they are drawn under the loading screen */
void elves_warm(bool on) {
  for (int k = 0; k < 3; k++) {
    cw_node_set(E.judge[k].node, "visible", cw_val_bool(on));
    cw_node_set(E.cards[k], "visible", cw_val_bool(on));
    if (on) cw_node3d_set_position(E.judge[k].node, (t3_vec3){ (float)k - 1, ELF_MID, 1.4f }), cw_node3d_set_position(E.cards[k], (t3_vec3){ (float)k - 1, 1.2f, 1.6f });
  }
  cw_node_set(E.podium, "visible", cw_val_bool(on));
}
