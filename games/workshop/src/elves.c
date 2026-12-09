/* workshop's elves: elfbowl's sculpted elf (assets/models/elf.glb, made by elfbowl's tools/elf/make-elf.mjs, copied in
 * tools/elf/) instanced per seat in its seat's colours and moved every frame from the simulation, with what it is
 * doing on top:
 *
 *   walk     legs swing, arms swing, a bob in each step, the hat's tip bounces on a spring
 *   carry    both arms out in front under the toy
 *   hammer   the right arm swings a hammer down on each hit, the left steadies the toy
 *   wrap     both hands fold the paper in turn
 *   bang     a two-handed overhead swing at a jammed chute's box
 *   nope     a shake of the head and a little shrug (it cannot put that there)
 *   cheer    a jump with both arms up (a present into the sleigh; the results)
 *   idle     breathing and blinking, a look round now and then
 *
 * Render only: nothing here reaches the simulation. */
#include "world.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/resource.h"
#include "models.h"

#define ELF_SCALE 0.98f              /* the glb's units to metres: a 1.33 unit elf stands 1.3 m (chunky, readable across a room) */
#define ELF_MID (0.6667f * ELF_SCALE) /* the glb's origin is the elf's middle, 60 px up of its 120 */

enum { EYES_OPEN, EYES_WIDE, EYES_HAPPY, EYES_SHUT, EYES_DIZZY, EYES_N };
enum { MOUTH_SMILE, MOUTH_OPEN, MOUTH_O, MOUTH_N };
static const char *const EYE_NODES[EYES_N] = { "EyesOpen", "EyesWide", "EyesHappy", "EyesShut", "EyesDizzy" };
static const char *const MOUTH_NODES[MOUTH_N] = { "MouthSmile", "MouthOpen", "MouthO" };

typedef struct spring { float x, v; } spring;
static void spring_step(spring *s, float target, float k, float damp, float dt) {
  float a = k * (target - s->x) - damp * s->v;
  s->v += a * dt, s->x += s->v * dt;
}

typedef struct eview {
  cw_node node;
  t3_object *inst, *arm[2], *leg[2], *tip, *brows, *eyes[EYES_N], *shine, *wide_shine, *mouth[MOUTH_N], *hammer;
  float line_k;
  float yaw, walk_ph, bob, blink_t, look_t, cheer_t, seed, work_ph;
  spring arm_up[2], arm_fwd[2], leg_fwd[2], tip_x, tip_z, squash, lean, shake;
  t3_vec3 prev_pos, prev_vel;
  bool shown;
} eview;

static struct {
  cw_res res;
  eview e[MAXP];
  t3_material *fur, *leather, *tights, *gold, *eye, *shine, *mouth;
  float t;
  bool party;
} E;

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color srgb(uint32_t hex) { return (t3_color){ lin((float)((hex >> 16) & 255) / 255.0f), lin((float)((hex >> 8) & 255) / 255.0f), lin((float)(hex & 255) / 255.0f) }; }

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

/* the seats' looks: tunic (the seat's colour), hat, collar, mittens, skin, hair */
typedef struct look { uint32_t tunic, hat, collar, mitten, skin, hair; } look;
static const look LOOKS[MAXP] = {
  { 0xd0141f, 0x1e9a3a, 0x1e9a3a, 0x1e9a3a, 0xf5d0b5, 0x8a3b12 },
  { 0x2a6fd8, 0xd0141f, 0xf2c230, 0xd0141f, 0xc98a5e, 0x1c1410 },
  { 0x1e9a3a, 0xd0141f, 0xd0141f, 0xf2efe8, 0xe7b08a, 0x3a2416 },
  { 0xf2b51e, 0x1e9a3a, 0xd0141f, 0x1e9a3a, 0x8d5a3b, 0x1c1410 },
};

static void set_material(t3_object *o, t3_material *m, const char *what) {
  if (!o || o->type != T3_MESH) CW_FATAL("workshop: elf.glb's %s is not a mesh", what);
  t3_mesh *mesh = (t3_mesh *)o;
  for (int i = 0; i < mesh->material_count; i++) {
    t3_retain(m);
    t3_release(mesh->materials[i]);
    mesh->materials[i] = m;
  }
  o->cast_shadow = true, o->receive_shadow = true;
}
static t3_object *part(eview *e, const char *name) {
  t3_object *o = t3_object_get_by_name(e->inst, name);
  if (!o) CW_FATAL("workshop: elf.glb has no %s", name);
  return o;
}

static void build(eview *e, cw_node parent, int seat) {
  const look *L = &LOOKS[seat];
  char name[16];
  snprintf(name, sizeof name, "Elf%d", seat);
  e->node = cw_node_new("Node3D", name);
  cw_node_add_child(parent, e->node);
  t3_object *grp = t3_group_new();
  e->inst = cw_gltf_instantiate(E.res);
  if (!e->inst) CW_FATAL("workshop: elf.glb did not instantiate");
  t3_object_add(grp, e->inst);
  cw_node3d_set_object(e->node, grp);
  t3_release(grp);
  t3_material *tunic = felt(L->tunic), *hat = felt(L->hat), *collar = felt(L->collar), *mitten = felt(L->mitten);
  t3_material *skin = t3_mesh_physical_material_new(0xffffff);
  skin->color = srgb(L->skin), skin->roughness = 0.55f, skin->vertex_colors = true;
  skin->sheen = 0.25f, skin->sheen_color = (t3_color){ 0.9f, 0.55f, 0.45f }, skin->sheen_roughness = 0.6f;
  t3_material *hair = plain(L->hair, 0.62f, 0, false);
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
  t3_object *ht = part(e, "HairTop");
  set_material(ht, hair, "HairTop");
  ht->visible = false;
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
  t3_object *star = part(e, "Star");
  set_material(star, E.gold, "Star");
  star->visible = false;
  for (int k = 0; k < EYES_N; k++) set_material(e->eyes[k] = part(e, EYE_NODES[k]), E.eye, EYE_NODES[k]), e->eyes[k]->cast_shadow = false;
  set_material(e->shine = part(e, "EyesShine"), E.shine, "EyesShine");
  set_material(e->wide_shine = part(e, "EyesWideShine"), E.shine, "EyesWideShine");
  e->shine->cast_shadow = e->wide_shine->cast_shadow = false;
  for (int k = 0; k < MOUTH_N; k++) set_material(e->mouth[k] = part(e, MOUTH_NODES[k]), E.mouth, MOUTH_NODES[k]), e->mouth[k]->cast_shadow = false;
  e->arm[0] = part(e, "ArmL"), e->arm[1] = part(e, "ArmR");
  e->leg[0] = part(e, "LegL"), e->leg[1] = part(e, "LegR");
  e->tip = part(e, "HatTip"), e->brows = part(e, "Brows");
  /* the hammer in the right mitten (the arm's frame: the mitten is about 0.22 units down the arm) */
  e->hammer = model_hammer();
  e->hammer->position = (t3_vec3){ 0.055f, -0.215f, 0.035f };
  e->hammer->rotation = (t3_euler){ 1.45f, 0, 0, T3_YXZ };
  t3_object_rotation_changed(e->hammer);
  e->hammer->scale = (t3_vec3){ 1.25f, 1.25f, 1.25f };
  e->hammer->visible = false;
  t3_object_add(e->arm[1], e->hammer);
  t3_release(e->hammer);
  e->seed = 0.37f * (float)seat + 0.11f;
  e->blink_t = 1 + e->seed * 3;
  e->inst->scale = (t3_vec3){ ELF_SCALE, ELF_SCALE, ELF_SCALE };
  cw_node_set(e->node, "visible", cw_val_bool(false));
}

void elves_init(cw_node parent) {
  E.res = cw_res_load("models/elf.glb", CW_RES_GLTF);
  if (!cw_res_is_ready(E.res)) CW_FATAL("workshop: models/elf.glb did not load");
  E.fur = felt(0xf4f0e8);
  E.fur->sheen = 0.8f;
  E.leather = coated(0x4a2c1c, 0.5f, 0.25f, 0.4f);
  E.tights = plain(0xffffff, 0.85f, 0, true);
  E.gold = plain(0xf2c45a, 0.26f, 1, false);
  E.eye = coated(0x1a1214, 0.2f, 0.8f, 0.05f);
  E.shine = plain(0xffffff, 0.3f, 0, false);
  E.shine->emissive = (t3_color){ 1, 1, 1 }, E.shine->emissive_intensity = 0.8f;
  E.mouth = plain(0xffffff, 0.5f, 0, true);
  for (int i = 0; i < MAXP; i++) build(&E.e[i], parent, i);
}

static void face(eview *e, int eyes, int mouth) {
  for (int k = 0; k < EYES_N; k++) e->eyes[k]->visible = k == eyes;
  e->shine->visible = eyes == EYES_OPEN;
  e->wide_shine->visible = eyes == EYES_WIDE;
  for (int k = 0; k < MOUTH_N; k++) e->mouth[k]->visible = k == mouth;
}
static t3_quat qaxis(float x, float y, float z, float a) { return t3_quat_from_axis_angle((t3_vec3){ x, y, z }, a); }
static t3_quat qmul(t3_quat a, t3_quat b) { return t3_quat_multiply(a, b); }
static bool showcase_on(void) { const char *v = cw_test_env("WS_SHOWCASE"); return v && *v && strcmp(v, "0") != 0; }
static float wrap_pi(float a) {
  while (a > 3.14159265f) a -= 6.2831853f;
  while (a < -3.14159265f) a += 6.2831853f;
  return a;
}

void elves_cheer(int i) {
  if (i >= 0 && i < MAXP) E.e[i].cheer_t = 1.0f;
}
void elves_party(bool on) { E.party = on; }

cw_node elves_node(int i) { return E.e[i].node; }

void elves_sync(const sim *s, const sim *prev, float alpha, float dt) {
  E.t += dt;
  for (int i = 0; i < MAXP; i++) {
    eview *e = &E.e[i];
    bool on = i < s->players && s->e[i].on;
    cw_node_set(e->node, "visible", cw_val_bool(on));
    if (!on) continue;
    const elf *a = &prev->e[i], *b = &s->e[i];
    float x = a->x + (b->x - a->x) * alpha, z = a->z + (b->z - a->z) * alpha;
    /* the night is over: they line up on the right of the floor to wave the sleigh off and dance */
    e->line_k = E.party ? fminf(1, e->line_k + dt * 0.8f) : 0;
    if (e->line_k > 0) {
      float k = e->line_k * e->line_k * (3 - 2 * e->line_k), lx = 3.2f + 1.05f * (float)i, lz = 2.6f;
      x += (lx - x) * k, z += (lz - z) * k;
    }
    float speed = sqrtf(b->vx * b->vx + b->vz * b->vz);
    /* facing: turns quickly toward the sim's facing */
    float want = e->line_k > 0.3f || showcase_on() ? 0 : atan2f(b->fx, b->fz);
    if (!e->shown) e->yaw = want, e->shown = true;
    e->yaw += wrap_pi(want - e->yaw) * (1 - expf(-dt * 16));
    int act = b->work_t > 0 && b->target >= 0 ? s->cell[b->target] : -1;
    bool hammer = act == C_BENCH, wrap = act == C_WRAP, bang = act == C_CHUTE_BOX, carry = b->hold >= 0 && e->line_k <= 0;
    float ph_hit = b->work_t > 0 ? (float)(b->work_t % HIT_TICKS) / HIT_TICKS : 0; /* 0.5 is the moment of the hit */
    /* targets */
    float up_t[2] = { 0.12f, 0.12f }, fwd_t[2] = { 0, 0 }, legf_t[2] = { 0, 0 }, squash_t = 0.012f * sinf(E.t * 2.3f + e->seed * 6), lean_t = 0;
    float y = 0;
    int eyes = EYES_OPEN, mouth = MOUTH_SMILE;
    if (speed > 0.3f) {
      e->walk_ph += dt * (3.2f + speed * 2.6f);
      float sw = sinf(e->walk_ph), k = fminf(1, speed / WALK);
      legf_t[0] = sw * 0.75f * k, legf_t[1] = -sw * 0.75f * k;
      fwd_t[0] = -sw * 0.6f * k, fwd_t[1] = sw * 0.6f * k;
      y += fabsf(cosf(e->walk_ph)) * 0.045f * k;
      lean_t = 0.12f * k;
      if (b->dash) lean_t = 0.35f, eyes = EYES_HAPPY, mouth = MOUTH_OPEN;
    }
    if (carry) fwd_t[0] = fwd_t[1] = 1.45f, up_t[0] = up_t[1] = 0.25f, lean_t *= 0.5f;
    if (hammer) {
      /* the right arm up and down with the hammer (down on the hit), the left on the work */
      float sw = ph_hit < 0.5f ? ph_hit / 0.5f : 1 - (ph_hit - 0.5f) / 0.5f * 0.85f;
      fwd_t[1] = 2.6f - 1.4f * (ph_hit < 0.5f ? (1 - cosf(ph_hit / 0.5f * 3.14159f)) * 0.5f : 1 - (ph_hit - 0.5f) * 2);
      (void)sw;
      fwd_t[0] = 1.1f, up_t[0] = 0.3f;
      lean_t = 0.18f;
      eyes = ph_hit > 0.45f && ph_hit < 0.6f ? EYES_SHUT : EYES_OPEN;
      mouth = MOUTH_O;
    } else if (wrap) {
      float k = sinf(ph_hit * 6.2831853f);
      fwd_t[0] = 1.25f + 0.35f * k, fwd_t[1] = 1.25f - 0.35f * k;
      up_t[0] = 0.45f + 0.25f * fmaxf(0, k), up_t[1] = 0.45f + 0.25f * fmaxf(0, -k);
      lean_t = 0.2f;
      eyes = EYES_HAPPY, mouth = MOUTH_SMILE;
    } else if (bang) {
      float k = ph_hit < 0.5f ? ph_hit * 2 : 1 - (ph_hit - 0.5f) * 2;
      fwd_t[0] = fwd_t[1] = 2.9f - 1.9f * k;
      up_t[0] = up_t[1] = 0.15f;
      y += 0.04f * (1 - k);
      eyes = EYES_SHUT, mouth = MOUTH_OPEN;
    }
    e->hammer->visible = hammer || bang;
    if (b->nope > 0) {
      spring_step(&e->shake, sinf(E.t * 30) * 0.5f, 400, 10, dt);
      up_t[0] = up_t[1] = 0.6f, eyes = EYES_WIDE, mouth = MOUTH_O;
    } else spring_step(&e->shake, 0, 200, 14, dt);
    if (e->cheer_t > 0 || E.party || showcase_on()) {
      if (e->cheer_t > 0) e->cheer_t -= dt;
      float t = E.t * 8 + e->seed * 6.2831853f;
      y += fabsf(sinf(t)) * 0.12f;
      if (!carry) up_t[0] = up_t[1] = 2.7f + 0.2f * sinf(t * 1.6f), fwd_t[0] = fwd_t[1] = 0.2f;
      eyes = EYES_HAPPY, mouth = MOUTH_OPEN;
      squash_t = 0.06f * cosf(t * 2);
    }
    if (eyes == EYES_OPEN) {
      e->blink_t -= dt;
      if (e->blink_t < 0) eyes = EYES_SHUT;
      if (e->blink_t < -0.12f) e->blink_t = 2 + 3 * (0.5f + 0.5f * sinf(E.t * 7.1f + e->seed * 13));
    }
    face(e, eyes, mouth);
    for (int k = 0; k < 2; k++) {
      spring_step(&e->arm_up[k], up_t[k], 160, 14, dt);
      spring_step(&e->arm_fwd[k], fwd_t[k], hammer || bang ? 420 : 160, hammer || bang ? 22 : 14, dt);
      spring_step(&e->leg_fwd[k], legf_t[k], 260, 18, dt);
    }
    spring_step(&e->squash, squash_t, 200, 12, dt);
    spring_step(&e->lean, lean_t, 120, 14, dt);
    /* the hat's tip swings against the motion */
    t3_vec3 pos = { x, ELF_MID + y, z };
    t3_vec3 vel = { (pos.x - e->prev_pos.x) / fmaxf(dt, 1e-3f), 0, (pos.z - e->prev_pos.z) / fmaxf(dt, 1e-3f) };
    float ax = (vel.x - e->prev_vel.x), az = (vel.z - e->prev_vel.z);
    e->prev_pos = pos, e->prev_vel = vel;
    float c = cosf(e->yaw), sn = sinf(e->yaw);
    float lf = -(ax * sn + az * c) * 0.05f, ls = -(ax * c - az * sn) * 0.05f;
    spring_step(&e->tip_x, CW_CLAMP(-lf * 2.5f + e->lean.x * 0.8f, -0.9f, 0.9f), 90, 5, dt);
    spring_step(&e->tip_z, CW_CLAMP(ls * 2.5f, -0.9f, 0.9f), 90, 5, dt);
    e->tip->quaternion = qmul(qaxis(1, 0, 0, e->tip_x.x), qaxis(0, 0, 1, e->tip_z.x));
    for (int k = 0; k < 2; k++) {
      float side = k == 0 ? -1.0f : 1.0f;
      e->arm[k]->quaternion = qmul(qaxis(0, 0, 1, side * e->arm_up[k].x), qaxis(1, 0, 0, -e->arm_fwd[k].x));
      e->leg[k]->quaternion = qaxis(1, 0, 0, -e->leg_fwd[k].x);
    }
    float sy = 1 + e->squash.x, sxz = 1 - e->squash.x * 0.5f;
    e->inst->scale = (t3_vec3){ ELF_SCALE * sxz, ELF_SCALE * sy, ELF_SCALE * sxz };
    e->inst->position.y = ELF_MID * (sy - 1);
    cw_node3d_set_position(e->node, pos);
    cw_node3d_set_quaternion(e->node, qmul(qaxis(0, 1, 0, e->yaw + e->shake.x * 0.6f), qaxis(1, 0, 0, e->lean.x)));
  }
}
void elves_warm(bool on) {
  for (int i = 0; i < MAXP; i++) E.e[i].hammer->visible = on;
}
