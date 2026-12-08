/* elfbowl's elves (elves.h). Lengths are the simulation's px until VW() turns them into render units. */
#include "elves.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/resource.h"
#include "bowl.h"
#include "sound.h"
#include "view.h"

enum { M_STAND, M_BRACE, M_TUMBLE, M_DOWN, M_HOP, M_JUMP };
enum { EYES_OPEN, EYES_WIDE, EYES_HAPPY, EYES_SHUT, EYES_DIZZY, EYES_N };
enum { MOUTH_SMILE, MOUTH_OPEN, MOUTH_O, MOUTH_N };
static const char *const EYE_NODES[EYES_N] = { "EyesOpen", "EyesWide", "EyesHappy", "EyesShut", "EyesDizzy" };
static const char *const MOUTH_NODES[MOUTH_N] = { "MouthSmile", "MouthOpen", "MouthO" };

typedef struct spring { float x, v; } spring;
static void spring_step(spring *s, float target, float k, float damp, float dt) {
  float a = k * (target - s->x) - damp * s->v;
  s->v += a * dt, s->x += s->v * dt;
}

/* a hat knocked off a tossed elf: it flies off the head, flutters down like a leaf, lies on the deck, and pops back on
 * its elf's head as the elf hops up */
enum { HAT_ON, HAT_FLYING, HAT_DOWN, HAT_BACK };
typedef struct hat {
  cw_node node;
  t3_object *inst, *star, *parts[4];
  int state;
  t3_vec3 p, v, from;  /* render units */
  float yaw, spin, tilt, t, ground;
} hat;

typedef struct elf {
  cw_node node;
  t3_object *inst, *arm[2], *leg[2], *tip, *hat_on[4], *hair_top, *brows, *eyes[EYES_N], *shine, *wide_shine, *mouth[MOUTH_N], *star, *hat_parts[3];
  t3_material *hat_m, *hat_gold;
  float yaw, seed;
  int mode, eyes_now, mouth_now;
  float mode_t, blink_t, wave_t, wave_delay, say_cool;
  float star_pop;  /* the star hat just landed on it: a little hop */
  spring arm_up[2], arm_fwd[2], leg_fwd[2], leg_out[2], tip_x, tip_z, squash, brow;
  hat hat;
  float toss;      /* the last pop's power (0..1), fading: how wildly it flails */
  float pop;       /* a pop this frame (elves_pop), handled at the next sync */
  bool is_star;
  t3_vec3 prev_pos, prev_vel;
  bool said_whee, said_giggle, was_down, shown;
  float appear;               /* 0..1: popping in when a fresh rack is set */
  /* hopping up: where it stands (smoothed), how high it is */
  float hop_y;
} elf;

static struct {
  cw_node root;
  cw_res res;
  elf rack[10], crowd[ELVES_CROWD];
  int star;
  int cheers, voices, eeks, whees, giggles;
  float crowd_t, crowd_kind;
  bool party;      /* the results: every elf cheers */
  float t, raise;
  bool face_set;
  float face_x, face_z;      /* the launcher art's camera: the rack turns to face it (px) */
  t3_material *fur, *leather, *tights, *gold, *eye, *shine, *mouth;
} E;

/* ── colours ─────────────────────────────────────────────────────────── */

static float lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color srgb(uint32_t hex) { return (t3_color){ lin((float)((hex >> 16) & 255) / 255.0f), lin((float)((hex >> 8) & 255) / 255.0f), lin((float)(hex & 255) / 255.0f) }; }

/* felt: matte cloth with a soft sheen at grazing angles, lighter than its colour */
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

/* the looks: tunic, hat (and its tip), collar, mittens; skin; hair */
typedef struct look { uint32_t tunic, hat, collar, mitten, skin, hair; } look;
static const look LOOKS[] = {
  { 0x1e9a3a, 0xd0141f, 0xd0141f, 0xd0141f, 0xf5d0b5, 0x8a3b12 }, { 0xd0141f, 0x1e9a3a, 0x1e9a3a, 0x1e9a3a, 0xe7b08a, 0x3a2416 },
  { 0x1e9a3a, 0x1e9a3a, 0xd0141f, 0xf2efe8, 0xc98a5e, 0x1c1410 }, { 0x2a6fd8, 0xd0141f, 0xf2c230, 0xd0141f, 0xf5d0b5, 0xe8b84a },
  { 0xd0141f, 0xd0141f, 0x1e9a3a, 0xf2efe8, 0x8d5a3b, 0x1c1410 }, { 0x7a3cc8, 0x1e9a3a, 0xf2c230, 0x1e9a3a, 0xe7b08a, 0xc4561c },
  { 0x1f9c8a, 0xd0141f, 0xd0141f, 0xd0141f, 0xf0c3a2, 0x5a3418 }, { 0x1e9a3a, 0x2a6fd8, 0xd0141f, 0x2a6fd8, 0xc98a5e, 0x3a2416 },
  { 0xe0621e, 0x1e9a3a, 0x1e9a3a, 0x1e9a3a, 0xf5d0b5, 0x8a3b12 }, { 0xd0141f, 0x1e9a3a, 0xf2efe8, 0x1e9a3a, 0x9c6644, 0x1c1410 },
};
#define NLOOKS ((int)(sizeof LOOKS / sizeof LOOKS[0]))

static void set_material(t3_object *o, t3_material *m, const char *what) {
  if (!o || o->type != T3_MESH) CW_FATAL("elfbowl: elf.glb's %s is not a mesh", what);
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
  if (!o) CW_FATAL("elfbowl: elf.glb has no %s", name);
  return o;
}

static void build_elf(elf *e, cw_node parent, const char *name, int look_i, float yaw, float seed) {
  const look *L = &LOOKS[look_i % NLOOKS];
  e->node = cw_node_new("Node3D", name);
  cw_node_add_child(parent, e->node);
  t3_object *grp = t3_group_new();
  e->inst = cw_gltf_instantiate(E.res);
  if (!e->inst) CW_FATAL("elfbowl: elf.glb did not instantiate");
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
  e->hat_parts[0] = part(e, "Hat"), e->hat_parts[1] = part(e, "HatTipMesh"), e->hat_parts[2] = NULL;
  e->hat_m = hat;
  t3_retain(hat);
  e->hat_gold = felt(0xf4c21e);
  set_material(part(e, "Collar"), collar, "Collar");
  set_material(part(e, "MittenL"), mitten, "MittenL");
  set_material(part(e, "MittenR"), mitten, "MittenR");
  set_material(part(e, "SleeveL"), tunic, "SleeveL");
  set_material(part(e, "SleeveR"), tunic, "SleeveR");
  set_material(part(e, "Skin"), skin, "Skin");
  set_material(part(e, "Hair"), hair, "Hair");
  set_material(e->hair_top = part(e, "HairTop"), hair, "HairTop");
  e->hair_top->visible = false; /* under the hat */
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
  /* the face's small parts cast no shadow (a shadow map that fine would only shimmer) */
  for (int k = 0; k < EYES_N; k++) e->eyes[k]->cast_shadow = false;
  for (int k = 0; k < MOUTH_N; k++) e->mouth[k]->cast_shadow = false;
  e->shine->cast_shadow = e->wide_shine->cast_shadow = false;
  e->arm[0] = part(e, "ArmL"), e->arm[1] = part(e, "ArmR");
  e->leg[0] = part(e, "LegL"), e->leg[1] = part(e, "LegR");
  e->hat_on[0] = part(e, "Brim"), e->hat_on[1] = part(e, "Hat"), e->hat_on[2] = part(e, "HatTip"), e->hat_on[3] = NULL;
  e->tip = part(e, "HatTip"), e->brows = part(e, "Brows");
  e->star = part(e, "Star");
  e->star->visible = false;
  e->yaw = yaw, e->seed = seed;
  e->blink_t = 1 + seed * 3;
  cw_node_set(e->node, "layers", cw_val_int(4));
}

/* the face: one set of eyes and one mouth shown */
static void face(elf *e, int eyes, int mouth) {
  for (int k = 0; k < EYES_N; k++) e->eyes[k]->visible = k == eyes;
  e->shine->visible = eyes == EYES_OPEN;
  e->wide_shine->visible = eyes == EYES_WIDE;
  for (int k = 0; k < MOUTH_N; k++) e->mouth[k]->visible = k == mouth;
  e->eyes_now = eyes, e->mouth_now = mouth;
}

static t3_quat qaxis(float x, float y, float z, float a) { return t3_quat_from_axis_angle((t3_vec3){ x, y, z }, a); }
static t3_quat qmul(t3_quat a, t3_quat b) { return t3_quat_multiply(a, b); }
static t3_vec3 qrot(t3_quat q, t3_vec3 v) {
  float ix = q.w * v.x + q.y * v.z - q.z * v.y, iy = q.w * v.y + q.z * v.x - q.x * v.z, iz = q.w * v.z + q.x * v.y - q.y * v.x,
        iw = -q.x * v.x - q.y * v.y - q.z * v.z;
  return (t3_vec3){ ix * q.w + iw * -q.x + iy * -q.z - iz * -q.y, iy * q.w + iw * -q.y + iz * -q.x - ix * -q.z, iz * q.w + iw * -q.z + ix * -q.y - iy * -q.x };
}
static t3_quat qconj(t3_quat q) { return (t3_quat){ -q.x, -q.y, -q.z, q.w }; }
static float hash01(float x) { float s = sinf(x * 127.1f) * 43758.5453f; return s - floorf(s); }

/* the limbs, the hat's tip and the brows, from the springs; squash about the soles */
static void pose(elf *e, float dt, t3_quat body_q, t3_vec3 world_pos) {
  /* the hat's tip swings against the body's acceleration and hangs with gravity, in the elf's own frame */
  t3_vec3 vel = { (world_pos.x - e->prev_pos.x) / fmaxf(dt, 1e-3f), (world_pos.y - e->prev_pos.y) / fmaxf(dt, 1e-3f), (world_pos.z - e->prev_pos.z) / fmaxf(dt, 1e-3f) };
  t3_vec3 acc = { (vel.x - e->prev_vel.x) / fmaxf(dt, 1e-3f), (vel.y - e->prev_vel.y) / fmaxf(dt, 1e-3f), (vel.z - e->prev_vel.z) / fmaxf(dt, 1e-3f) };
  e->prev_pos = world_pos, e->prev_vel = vel;
  t3_vec3 g = qrot(qconj(body_q), (t3_vec3){ -acc.x * 0.02f, -9.8f - acc.y * 0.02f, -acc.z * 0.02f });
  float tx = CW_CLAMP(g.z * 0.09f, -0.9f, 0.9f), tz = CW_CLAMP(-g.x * 0.09f, -0.9f, 0.9f);
  spring_step(&e->tip_x, tx, 90, 5, dt), spring_step(&e->tip_z, tz, 90, 5, dt);
  e->tip->quaternion = qmul(qaxis(1, 0, 0, e->tip_x.x), qaxis(0, 0, 1, e->tip_z.x));
  for (int k = 0; k < 2; k++) {
    float side = k == 0 ? -1.0f : 1.0f;
    e->arm[k]->quaternion = qmul(qaxis(0, 0, 1, side * e->arm_up[k].x), qaxis(1, 0, 0, -e->arm_fwd[k].x));
    e->leg[k]->quaternion = qmul(qaxis(0, 0, 1, side * e->leg_out[k].x), qaxis(1, 0, 0, -e->leg_fwd[k].x));
  }
  e->brows->position.y = (79.0f - 60.0f) / 90.0f + VW(e->brow.x);
  float ap = e->appear >= 1 ? 1 : e->appear <= 0 ? 0.001f : 1 - (1 - e->appear) * (1 - e->appear) + 0.45f * sinf(e->appear * 3.14159f) * (1 - e->appear);
  float sy = (1 + e->squash.x) * ap, sxz = (1 - e->squash.x * 0.5f) * ap;
  e->inst->scale = (t3_vec3){ sxz, sy, sxz };
  e->inst->position.y = VW(BW_PIN_H * 0.5f) * (sy - 1); /* the soles stay on the deck */
  e->inst->position.x = e->inst->position.z = 0;
}

static void say(bw_snd s, float vol, float pitch) {
  bw_sound_play(s, vol, pitch);
  E.voices++;
}

/* ── the hats ────────────────────────────────────────────────────────── */

#define HAT_UP 40.0f /* the hat's middle above the elf's, px */

static bool hat_part(const char *n) { return n && (!strcmp(n, "Brim") || !strcmp(n, "Hat") || !strcmp(n, "HatTipMesh") || !strcmp(n, "Bell") || !strcmp(n, "Star")); }
static void hide_rest(t3_object *o, void *u) {
  (void)u;
  if (o->type == T3_MESH) o->visible = hat_part(o->name);
}
/* a second copy of the elf with only its hat shown, the hat's middle at the node */
static void build_hat(elf *e, cw_node parent, const char *name) {
  hat *h = &e->hat;
  h->node = cw_node_new("Node3D", name);
  cw_node_add_child(parent, h->node);
  t3_object *grp = t3_group_new();
  h->inst = cw_gltf_instantiate(E.res);
  if (!h->inst) CW_FATAL("elfbowl: elf.glb did not instantiate (a hat)");
  t3_object_add(grp, h->inst);
  cw_node3d_set_object(h->node, grp);
  t3_release(grp);
  t3_object_traverse(h->inst, hide_rest, NULL);
  const char *names[4] = { "Brim", "Hat", "HatTipMesh", "Bell" };
  for (int k = 0; k < 4; k++) h->parts[k] = t3_object_get_by_name(h->inst, names[k]);
  for (int k = 0; k < 4; k++)
    if (!h->parts[k]) CW_FATAL("elfbowl: elf.glb has no %s", names[k]);
  set_material(h->parts[0], E.fur, "Brim");
  set_material(h->parts[3], E.gold, "Bell");
  h->star = t3_object_get_by_name(h->inst, "Star");
  if (!h->star) CW_FATAL("elfbowl: elf.glb has no Star");
  set_material(h->star, E.gold, "Star");
  h->inst->position = (t3_vec3){ 0, -VW(HAT_UP), 0 };
  cw_node_set(h->node, "visible", cw_val_bool(false));
  cw_node_set(h->node, "layers", cw_val_int(4));
  h->state = HAT_ON;
}
/* where the elf's hat sits on its head (render units) */
static t3_vec3 head_point(t3_vec3 pos, t3_quat q) {
  t3_vec3 o = qrot(q, (t3_vec3){ 0, VW(HAT_UP), 0 });
  return (t3_vec3){ pos.x + o.x, pos.y + o.y, pos.z + o.z };
}
/* knocked off: it leaves the head with the elf's speed, upward and spinning */
static void hat_launch(elf *e, int i, t3_vec3 at, t3_vec3 vel, bool star) {
  hat *h = &e->hat;
  t3_material *m = star ? e->hat_gold : e->hat_m;
  set_material(h->parts[1], m, "Hat");
  set_material(h->parts[2], m, "HatTipMesh");
  h->star->visible = star;
  h->state = HAT_FLYING, h->t = 0, h->p = at;
  float r1 = hash01(e->seed * 9.1f + E.t), r2 = hash01(e->seed * 4.3f + E.t * 1.7f);
  h->v = (t3_vec3){ vel.x * 0.45f + (r1 - 0.5f) * 2.4f, 3.6f + 1.4f * r2, vel.z * 0.45f + (r2 - 0.5f) * 1.6f };
  h->yaw = e->yaw, h->spin = (r1 < 0.5f ? -1 : 1) * (7 + 5 * r2), h->tilt = 0;
  cw_node_set(h->node, "visible", cw_val_bool(true));
  bw_sound_play(SND_HOP, 0.3f, 1.55f + 0.2f * r1);
  (void)i;
}
/* flutters down like a leaf: little gravity, a lot of air, a sway and a spin, and lies where it lands */
static void hat_step(elf *e, float dt, t3_vec3 head) {
  hat *h = &e->hat;
  h->t += dt;
  if (h->state == HAT_FLYING) {
    const float g = 9.81f * 0.55f;
    h->v.y -= g * dt;
    float drag = h->v.y < 0 ? 2.6f : 0.6f;
    h->v.x *= 1 - dt * drag * 0.7f, h->v.z *= 1 - dt * drag * 0.7f;
    if (h->v.y < -1.9f) h->v.y = -1.9f;
    float sway = h->v.y < 0 ? 1.4f : 0;
    h->p.x += (h->v.x + sway * sinf(h->t * 5.2f + e->seed * 6)) * dt, h->p.y += h->v.y * dt;
    h->p.z += (h->v.z + sway * 0.6f * cosf(h->t * 4.1f + e->seed * 3)) * dt;
    float lim = VW(BW_LANE_W * 0.5f + BW_GUT_W - 14);
    if (h->p.x > lim) h->p.x = lim, h->v.x = -fabsf(h->v.x) * 0.5f;
    if (h->p.x < -lim) h->p.x = -lim, h->v.x = fabsf(h->v.x) * 0.5f;
    h->yaw += h->spin * dt;
    h->spin *= 1 - dt * 0.8f;
    h->tilt = 0.5f * sinf(h->t * 6.5f + e->seed * 2);
    float ground = h->p.z * 90.0f > BW_DECK_END_Z ? -VW(BW_PIT_DEPTH) : 0;
    h->ground = ground + VW(12);
    if (h->p.y <= h->ground && h->v.y < 0) h->p.y = h->ground, h->state = HAT_DOWN, h->t = 0;
  } else if (h->state == HAT_DOWN) {
    h->tilt += (1.25f - h->tilt) * (1 - expf(-dt * 12)); /* tipped over on its side */
  } else if (h->state == HAT_BACK) {
    /* back onto the head in a hop: an arc, turning upright */
    float u = fminf(1, h->t / 0.4f), k = u * u * (3 - 2 * u);
    h->p = (t3_vec3){ h->from.x + (head.x - h->from.x) * k, h->from.y + (head.y - h->from.y) * k + sinf(u * 3.14159265f) * VW(70), h->from.z + (head.z - h->from.z) * k };
    h->tilt *= 1 - k;
    h->yaw += (e->yaw - h->yaw) * k;
    if (u >= 1) h->state = HAT_ON, cw_node_set(h->node, "visible", cw_val_bool(false));
  }
  if (h->state != HAT_ON) {
    cw_node3d_set_position(h->node, h->p);
    cw_node3d_set_quaternion(h->node, qmul(qaxis(0, 1, 0, h->yaw), qaxis(1, 0, 0, h->tilt)));
  }
}
static void hat_home(elf *e) {
  if (e->hat.state == HAT_FLYING || e->hat.state == HAT_DOWN) e->hat.state = HAT_BACK, e->hat.t = 0, e->hat.from = e->hat.p;
}
static void hat_reset(elf *e) {
  if (!cw_node_valid(e->hat.node)) return;
  e->hat.state = HAT_ON;
  cw_node_set(e->hat.node, "visible", cw_val_bool(false));
}

/* one rack elf's mood from what its body is doing */
static void rack_elf(const bw_sim *s, int i, float dt) {
  elf *e = &E.rack[i];
  const bw_pin *p = &s->pins[i];
  bool show = !p->parked;
  cw_node_set(e->node, "visible", cw_val_bool(show));
  if (!show) {
    e->mode = M_STAND, e->said_whee = e->said_giggle = false, e->hop_y = 0, e->shown = false, e->toss = e->pop = 0;
    hat_reset(e);
    return;
  }
  if (!e->shown) {
    /* a fresh rack: each elf pops in with a hop sound, a moment after the one before */
    e->shown = true, e->appear = -0.06f * (float)i;
    if (i % 3 == 0) bw_sound_play(SND_HOP, 0.3f, 1.0f + 0.05f * (float)i);
  }
  e->appear = fminf(1, e->appear + dt / 0.3f);
  cw_xform3 x = cw_body3d_transform(p->body);
  t3_vec3 v = cw_body3d_velocity(p->body), w = cw_body3d_angular_velocity(p->body);
  float speed = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z) * 90.0f, spin = sqrtf(w.x * w.x + w.y * w.y + w.z * w.z);
  float uy = 1 - 2 * (x.q.x * x.q.x + x.q.z * x.q.z);
  float bx, by, bz;
  bw_sim_ball_pos(s, &bx, &by, &bz);
  int mode;
  if (s->cycling && p->down && !p->lifted) mode = M_HOP;
  else if (p->lifted) mode = M_JUMP;
  else if ((speed > 35 || spin > 1.2f || uy < 0.96f) && (s->rolling || uy < BW_DOWN_TILT)) mode = (uy < BW_DOWN_TILT && speed < 25 && spin < 0.8f) ? M_DOWN : M_TUMBLE;
  else if (s->rolling && !s->in_gutter && bz > BW_PIN_ROW_Z - 1700 && bz < BW_PIN_ROW_Z + 60 && !s->hit_rack) mode = M_BRACE;
  else mode = M_STAND;
  if (mode != e->mode) e->mode = mode, e->mode_t = 0;
  e->mode_t += dt;
  if (E.face_set) {
    float sx, sz;
    bw_pin_spot(i, &sx, &sz);
    e->yaw = atan2f(E.face_x - sx, E.face_z - sz);
  }
  t3_quat yaw = qaxis(0, 1, 0, e->yaw);
  t3_quat q = qmul(x.q, yaw);
  t3_vec3 pos = x.p;
  pos.y += VW(E.raise);

  /* what it says, once a ball each: a tossed elf a "whee" of its own (each a different pitch), a tipped one sometimes */
  bool tossed = e->pop > 0;
  if (tossed) e->toss = fmaxf(e->toss, e->pop);
  e->toss = fmaxf(0, e->toss - dt * 0.7f);
  if (((tossed && e->pop > 0.2f) || mode == M_TUMBLE) && !e->said_whee && E.whees < (tossed ? 7 : 3) && s->hit_rack) {
    e->said_whee = true, E.whees++;
    say(SND_WHEE, 0.42f + 0.2f * e->pop, 0.88f + 0.45f * hash01(e->seed * 2.3f + (float)i));
  }
  if (mode == M_BRACE && e->mode_t < dt * 1.5f && E.eeks < 2 && hash01(e->seed * 3.1f + E.t) < 0.35f) {
    E.eeks++;
    say(SND_EEK, 0.42f, 0.95f + 0.3f * hash01(e->seed + 1.7f));
  }

  float up_t[2] = { 0.18f, 0.18f }, fwd_t[2] = { 0, 0 }, squash_t = 0.012f * sinf(E.t * 2.1f + e->seed * 6), brow_t = 0;
  float legf_t[2] = { 0, 0 }, lego_t[2] = { 0, 0 };
  int eyes = EYES_OPEN, mouth = MOUTH_SMILE;
  switch (mode) {
  case M_STAND:
    e->blink_t -= dt;
    if (e->blink_t < 0) eyes = EYES_HAPPY;
    if (e->blink_t < -0.13f) e->blink_t = 2 + 3 * hash01(e->seed + E.t);
    if (E.party) {
      /* the results: jumping and cheering, both arms up, each elf on its own beat */
      float t = E.t * 7.5f + e->seed * 6.2831853f;
      pos.y += fabsf(sinf(t)) * VW(30);
      up_t[0] = up_t[1] = 2.7f + 0.25f * sinf(t * 1.6f);
      eyes = EYES_HAPPY, mouth = MOUTH_OPEN, brow_t = 1.0f;
      squash_t = 0.07f * cosf(t * 2);
      break;
    }
    if (e->star_pop > 0) {
      /* the star hat lands on it: a hop and a grin */
      e->star_pop = fmaxf(0, e->star_pop - dt);
      float k = 1 - e->star_pop / 0.4f;
      pos.y += sinf(k * 3.14159265f) * VW(22);
      up_t[0] = up_t[1] = 1.8f * sinf(k * 3.14159265f);
      eyes = EYES_HAPPY, mouth = MOUTH_OPEN;
    }
    if (e->wave_t > 0) {
      e->wave_t -= dt;
      if (e->wave_t < 1.6f) {
        /* a wave: one arm up and swinging, a big smile */
        up_t[1] = 2.5f + 0.35f * sinf(E.t * 11 + e->seed * 4);
        fwd_t[1] = 0.3f;
        eyes = EYES_HAPPY, mouth = MOUTH_OPEN, brow_t = 0.8f;
      }
    }
    break;
  case M_BRACE:
    eyes = EYES_WIDE, mouth = MOUTH_O, brow_t = 1.6f;
    up_t[0] = up_t[1] = 2.6f + 0.12f * sinf(E.t * 30 + e->seed * 9);
    squash_t = -0.04f + 0.015f * sinf(E.t * 37 + e->seed * 5);
    break;
  case M_TUMBLE: {
    /* tumbling, and tossed: arms windmilling and legs kicking, wilder the harder it was thrown, a laugh on its face */
    float k = 0.45f + 0.55f * fminf(1, e->toss * 1.6f);
    eyes = e->toss > 0.15f && fmodf(E.t * 3 + e->seed, 1) < 0.5f ? EYES_HAPPY : EYES_SHUT, mouth = MOUTH_OPEN, brow_t = 1.4f;
    up_t[0] = 1.7f + 1.3f * k * sinf(E.t * 19 + e->seed * 3), up_t[1] = 1.7f + 1.3f * k * sinf(E.t * 17 + e->seed * 5 + 1);
    fwd_t[0] = 1.1f * k * sinf(E.t * 14 + e->seed), fwd_t[1] = 1.1f * k * cosf(E.t * 13 + e->seed);
    for (int l = 0; l < 2; l++) {
      legf_t[l] = 0.95f * k * sinf(E.t * 16 + e->seed * 5 + (float)l * 3.14159265f);
      lego_t[l] = 0.12f + 0.3f * k * (0.5f + 0.5f * sinf(E.t * 11 + e->seed * 2 + (float)l * 1.7f));
    }
    squash_t = 0.05f * k * sinf(E.t * 23 + e->seed);
    break;
  }
  case M_DOWN:
    eyes = EYES_DIZZY, mouth = fmodf(e->mode_t + e->seed, 1.6f) < 0.8f ? MOUTH_SMILE : MOUTH_O;
    up_t[0] = 0.9f, up_t[1] = 1.1f;
    /* lying there giggling, feet waggling */
    legf_t[0] = 0.25f * sinf(E.t * 5 + e->seed * 4), legf_t[1] = 0.25f * sinf(E.t * 5 + e->seed * 4 + 2.2f);
    break;
  case M_JUMP: {
    /* the pinsetter holds it up while the rake sweeps: drawn as an elf jumping up and down on the spot, arms up, over the
     * rake (never hanging in the air: the table that carries it is out of sight) */
    float lift = x.p.y * 90.0f - BW_PIN_H * 0.5f, k = CW_CLAMP(lift / 50.0f, 0, 1);
    pos.y = VW(BW_PIN_H * 0.5f) + VW(E.raise) + k * VW(fabsf(sinf(e->mode_t * 8.5f + e->seed * 3)) * 46);
    q = qaxis(0, 1, 0, e->yaw);
    eyes = EYES_HAPPY, mouth = MOUTH_OPEN;
    up_t[0] = up_t[1] = 2.4f;
    squash_t = 0.06f * sinf(e->mode_t * 17 + e->seed);
    break;
  }
  case M_HOP: {
    /* up on its feet: tipped upright over a third of a second after a dizzy beat, then hopping away laughing; it stands on
     * the deck where its body lies, and drops into the pit with it */
    float u = CW_CLAMP((e->mode_t - 0.35f) / 0.35f, 0, 1);
    u = u * u * (3 - 2 * u);
    float ground = VW(x.p.z * 90.0f > BW_DECK_END_Z ? -BW_PIT_DEPTH : 0);
    float hop = u * fabsf(sinf((e->mode_t - 0.35f) * 9.5f + e->seed)) * VW(16);
    float stand_y = ground + VW(BW_PIN_H * 0.5f) + hop;
    if (e->mode_t < dt * 1.5f) e->hop_y = x.p.y;
    e->hop_y += (stand_y - e->hop_y) * (1 - expf(-dt * 14));
    pos.y = x.p.y + (e->hop_y - x.p.y) * u + VW(E.raise);
    q = t3_quat_slerp(q, qmul(qaxis(0, 1, 0, e->yaw + 0.25f * sinf(e->mode_t * 6)), qaxis(1, 0, 0, -0.18f)), u);
    eyes = u < 0.5f ? EYES_DIZZY : EYES_HAPPY, mouth = u < 0.5f ? MOUTH_O : MOUTH_OPEN;
    up_t[0] = up_t[1] = u * (2.2f + 0.4f * sinf(e->mode_t * 9));
    squash_t = u * 0.08f * sinf((e->mode_t - 0.35f) * 19 + e->seed * 2);
    legf_t[0] = u * 0.35f * sinf((e->mode_t - 0.35f) * 9.5f + e->seed), legf_t[1] = -legf_t[0];
    if (u > 0.5f) hat_home(e);
    if (u > 0.5f && !e->said_giggle && E.giggles < 5) {
      e->said_giggle = true, E.giggles++;
      say(SND_GIGGLE, 0.45f, 0.92f + 0.3f * hash01(e->seed * 7 + E.t));
    }
    break;
  }
  }
  if (e->mode != M_HOP) e->hop_y = pos.y;
  cw_node3d_set_position(e->node, pos);
  cw_node3d_set_quaternion(e->node, q);
  /* the hat: knocked off by a hard toss, home again once the elf is up (or the rack stands still for the next ball) */
  t3_vec3 head = head_point(pos, q);
  if (tossed && e->pop > 0.4f && e->hat.state == HAT_ON && !E.face_set) {
    t3_vec3 bv = cw_body3d_velocity(p->body);
    hat_launch(e, i, head, bv, e->is_star);
  }
  if (mode == M_JUMP || (mode == M_STAND && !s->rolling)) hat_home(e);
  hat_step(e, dt, head);
  for (int k = 0; e->hat_on[k]; k++) e->hat_on[k]->visible = e->hat.state == HAT_ON;
  e->hair_top->visible = e->hat.state != HAT_ON;
  e->star->visible = e->is_star && e->hat.state == HAT_ON;
  e->pop = 0;
  float fl = 1.0f + 1.5f * e->toss; /* a tossed elf's limbs whip round faster */
  for (int k = 0; k < 2; k++) {
    spring_step(&e->leg_fwd[k], legf_t[k], 300 * fl, 16, dt), spring_step(&e->leg_out[k], lego_t[k], 300 * fl, 16, dt);
  }
  for (int k = 0; k < 2; k++) spring_step(&e->arm_up[k], up_t[k], 160 * fl, 11, dt), spring_step(&e->arm_fwd[k], fwd_t[k], 160 * fl, 11, dt);
  spring_step(&e->squash, squash_t, 300, 14, dt);
  spring_step(&e->brow, brow_t, 200, 18, dt);
  face(e, eyes, mouth);
  pose(e, dt, q, pos);
}

/* the crowd: stands beside the approach, bobs to the music, jumps and cheers */
static const float CROWD_AT[ELVES_CROWD][2] = { { 400, 2560 }, { 520, 2700 }, { 390, 2860 }, { 560, 2420 }, { 640, 2600 } };
static void crowd_elf(int i, float dt) {
  elf *e = &E.crowd[i];
  float t = E.t + e->seed * 3, k = E.party ? 2 : E.crowd_t > 0 ? E.crowd_kind : -9;
  float up_t[2] = { 0.25f, 0.25f }, fwd_t[2] = { 0.5f, 0.5f }, squash_t = 0.02f * sinf(t * 3.4f), brow_t = 0, hop = 0;
  int eyes = EYES_OPEN, mouth = MOUTH_SMILE;
  e->blink_t -= dt;
  if (e->blink_t < 0) eyes = EYES_HAPPY;
  if (e->blink_t < -0.13f) e->blink_t = 2 + 3 * hash01(e->seed + E.t);
  float late = E.party ? E.t + e->seed : E.crowd_t - e->seed * 0.25f; /* each starts a moment after the last */
  if (k >= 1 && late > 0) {
    /* a strike: jumping and cheering, both arms up; a spare: a hop and a cheer */
    float rate = k >= 2 ? 8.5f : 7.0f;
    hop = fabsf(sinf(late * rate)) * VW(k >= 2 ? 26 : 16);
    up_t[0] = up_t[1] = 2.7f + 0.25f * sinf(late * 13);
    eyes = EYES_HAPPY, mouth = MOUTH_OPEN, brow_t = 1.0f;
    squash_t = 0.07f * cosf(late * rate * 2);
  } else if (k == 0 && late > 0) {
    /* some pins: a clap */
    up_t[0] = up_t[1] = 0.9f, fwd_t[0] = fwd_t[1] = 1.2f + 0.25f * sinf(late * 18);
    eyes = EYES_HAPPY, mouth = MOUTH_SMILE;
  } else if (k == -1 && late > 0) {
    /* none: a kind "aww", hands to the cheeks */
    up_t[0] = up_t[1] = 0.55f, fwd_t[0] = fwd_t[1] = 2.3f;
    eyes = EYES_WIDE, mouth = MOUTH_O, brow_t = 1.2f;
  }
  float y = hop + VW(E.raise);
  float bob = k < -1 ? 0.04f * sinf(t * 3.4f) : 0;
  t3_quat q = qmul(qaxis(0, 1, 0, e->yaw + bob), qaxis(0, 0, 1, bob * 0.5f));
  t3_vec3 pos = { VW(CROWD_AT[i][0]), VW(BW_PIN_H * 0.5f) + y, VW(CROWD_AT[i][1]) };
  cw_node3d_set_position(e->node, pos);
  cw_node3d_set_quaternion(e->node, q);
  for (int s = 0; s < 2; s++) spring_step(&e->arm_up[s], up_t[s], 160, 11, dt), spring_step(&e->arm_fwd[s], fwd_t[s], 160, 11, dt);
  spring_step(&e->squash, squash_t, 300, 14, dt);
  spring_step(&e->brow, brow_t, 200, 18, dt);
  face(e, eyes, mouth);
  pose(e, dt, q, pos);
}

/* ── the module ──────────────────────────────────────────────────────── */

void elves_init(cw_node parent) {
  memset(&E, 0, sizeof E);
  E.root = parent;
  E.star = -1;
  E.res = cw_res_load("models/elf.glb", CW_RES_GLTF);
  if (cw_res_get_state(E.res) != CW_RES_STATE_READY) CW_FATAL("elfbowl: models/elf.glb did not load");
  E.fur = t3_mesh_physical_material_new(0xffffff);
  E.fur->color = srgb(0xf4f1ea), E.fur->roughness = 1, E.fur->sheen = 1, E.fur->sheen_color = (t3_color){ 1, 1, 1 }, E.fur->sheen_roughness = 0.35f;
  E.leather = coated(0x5a2e16, 0.42f, 0.5f, 0.3f);
  E.tights = plain(0xffffff, 0.85f, 0, true);
  E.gold = plain(0xf2c45a, 0.26f, 1, false);
  E.eye = coated(0x0b080a, 0.2f, 1, 0.04f);
  E.shine = plain(0xffffff, 0.4f, 0, false);
  E.shine->emissive = (t3_color){ 1, 1, 1 }, E.shine->emissive_intensity = 0.8f;
  E.mouth = plain(0xffffff, 0.45f, 0, true);
  /* the rack faces the bowler and the camera behind them: +z of the model turned toward -z and a touch toward the
   * rack camera on the bowler's left, each elf a little differently */
  float base = atan2f(-0.15f, -1.0f);
  for (int i = 0; i < 10; i++) {
    char n[16];
    snprintf(n, sizeof n, "Elf%d", i);
    build_elf(&E.rack[i], parent, n, i, base + (hash01((float)i + 0.3f) - 0.5f) * 0.4f, hash01((float)i * 1.37f + 0.1f));
    snprintf(n, sizeof n, "Hat%d", i);
    build_hat(&E.rack[i], parent, n);
  }
  for (int i = 0; i < ELVES_CROWD; i++) {
    char n[16];
    snprintf(n, sizeof n, "Crowd%d", i);
    /* the crowd faces the lane (+x), turned a little toward the pins */
    E.crowd[i].appear = 1;
    build_elf(&E.crowd[i], parent, n, i * 3 + 2, atan2f(-1.0f, 0.55f) + (hash01((float)i * 2.1f) - 0.5f) * 0.5f, hash01((float)i * 0.71f + 0.5f));
  }
}

void elves_set_raise(float px) { E.raise = px; }
void elves_face(float x, float z) { E.face_set = true, E.face_x = x, E.face_z = z; }

void elves_sync(const bw_sim *s, float dt) {
  if (!E.res.id) return;
  E.t += dt;
  if (E.crowd_t > 0) E.crowd_t = fmaxf(0, E.crowd_t - dt);
  /* the star elf's hat: gold, with the star on its front */
  for (int i = 0; i < 10; i++) {
    elf *e = &E.rack[i];
    bool st = i == E.star;
    if (e->is_star != st) {
      e->is_star = st;
      for (int k = 0; e->hat_parts[k]; k++) set_material(e->hat_parts[k], st ? e->hat_gold : e->hat_m, "Hat");
    }
    rack_elf(s, i, dt);
  }
  for (int i = 0; i < ELVES_CROWD; i++) crowd_elf(i, dt);
}

void elves_turn(int star) {
  E.star = star;
  for (int i = 0; i < 10; i++) E.rack[i].wave_t = 1.6f + 0.5f * hash01((float)i * 3.3f + E.t);
}

void elves_crowd(int kind) {
  E.crowd_t = kind >= 2 ? 3.2f : kind == 1 ? 2.4f : 1.8f;
  E.crowd_kind = (float)kind;
  if (kind >= 1) E.cheers++;
}

void elves_pop(int i, float power) {
  if (i >= 0 && i < 10) E.rack[i].pop = fmaxf(E.rack[i].pop, power);
}

int elves_hats_off(void) {
  int n = 0;
  for (int i = 0; i < 10; i++) n += E.rack[i].hat.state != HAT_ON;
  return n;
}

void elves_ball(void) {
  E.eeks = E.whees = E.giggles = 0;
  for (int i = 0; i < 10; i++) E.rack[i].said_whee = E.rack[i].said_giggle = false, E.rack[i].wave_t = 0;
}

int elves_star(void) { return E.star; }
void elves_set_star(int star) {
  if (star == E.star) return;
  E.star = star;
  if (star >= 0 && star < 10) E.rack[star].star_pop = 0.4f;
}
void elves_party(bool on) { E.party = on; }
int elves_mood(int i) { return i >= 0 && i < 10 ? E.rack[i].mode : 0; }
int elves_cheers(void) { return E.cheers; }
int elves_voices(void) { return E.voices; }

int elves_dizzy_heads(float (*out)[3], int cap) {
  int n = 0;
  for (int i = 0; i < 10 && n < cap; i++) {
    elf *e = &E.rack[i];
    if (e->eyes_now != EYES_DIZZY) continue;
    t3_vec3 p = cw_node3d_position(e->node);
    t3_quat q = cw_node3d_quaternion(e->node);
    t3_vec3 h = qrot(q, (t3_vec3){ 0, VW(34), 0 });
    out[n][0] = (p.x + h.x) * 90.0f, out[n][1] = (p.y + h.y) * 90.0f, out[n][2] = (p.z + h.z) * 90.0f;
    n++;
  }
  return n;
}

cw_node elves_node(int i) { return E.rack[i].node; }
cw_node elves_crowd_node(int i) { return E.crowd[i].node; }
