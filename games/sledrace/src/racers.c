/* The kids on their sleds as drawn: each racer a sled model and a skinned kid posed in code every frame from what
 * the sled does (no clips): sat on the sled, legs out front or tucked by the sled's shape, hands on the rope or the
 * handles, leaning into a turn, crouched in a tuck, reaching down for a grab, arms up to cheer. The face follows:
 * a grin while racing, wide eyes high in the air, a wince on a wobble, joy at the finish, and a blink now and then.
 * Presentation only: nothing here feeds the simulation. */
#include "game.h"

#include "cartwheel/morph.h"

const kid_def KIDS[RACERS] = {
  { "Pip", "models/kids/pip.glb", 0xe33b2e, SLED_TOBOGGAN },
  { "Juno", "models/kids/juno.glb", 0x2b6fe8, SLED_SAUCER },
  { "Theo", "models/kids/theo.glb", 0x2fb350, SLED_RUNNER },
  { "Mira", "models/kids/mira.glb", 0xf5c21b, SLED_TUBE },
  { "Rosa", "models/kids/rosa.glb", 0x8a4ad0, SLED_RUNNER },
  { "Kit", "models/kids/kit.glb", 0xf08c1e, SLED_TOBOGGAN },
};
static const char *const SLED_MODEL[SLEDS] = { "models/props/sled_toboggan.glb", "models/props/sled_runner.glb", "models/props/sled_saucer.glb", "models/props/sled_tube.glb" };

typedef struct {
  cw_node root;
  t3_object *pivot, *sled[SLEDS], *kid;
  cw_pose pose;
  int hips, spine, chest, neck, head, ua_l, la_l, h_l, ua_r, la_r, h_r, ul_l, ll_l, f_l, ul_r, ll_r, f_r;
  t3_vec3 hip_rest;
  int kid_id, sled_shown;
  /* eased pose */
  float lean, tuck, grab, cheer, air, wob, look;
  float face_grin, face_bliss, face_fear, face_wince, blink_t;
  int blink_next;
  /* the frame drawn: last tick and this one, for the render between them */
  t3_vec3 p0, p1;
  t3_quat q0, q1;
  float cheer_want;
  /* a look back over the shoulder with a big grin, on a boost or a pass: seconds left, which shoulder, eased amount */
  float look_t, look_k;
  int look_side, last_place;
} racer_vis;
static racer_vis RV[RACERS];
static cw_res kid_res[RACERS], sled_res[SLEDS];

static t3_quat qeuler(float x, float y, float z) {
  float sx, cx, sy, cy, sz, cz;
  cw_sincos(x * 0.5f, &sx, &cx), cw_sincos(y * 0.5f, &sy, &cy), cw_sincos(z * 0.5f, &sz, &cz);
  return (t3_quat){ sx * cy * cz + cx * sy * sz, cx * sy * cz - sx * cy * sz, cx * cy * sz + sx * sy * cz, cx * cy * cz - sx * sy * sz };
}
static t3_quat qmul(t3_quat a, t3_quat b) { return t3_quat_multiply(a, b); }
static t3_quat qaxis(t3_vec3 ax, float a) { return t3_quat_from_axis_angle(ax, a); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float ease(float cur, float want, float k) { return cur + (want - cur) * k; }

static void rot(racer_vis *v, int b, float x, float y, float z) {
  if (b < 0) return;
  v->pose.rot[b] = qmul(v->pose.rest_rot[b], qeuler(x, y, z));
}

static void tint_paint(t3_object *o, uint32_t color) {
  if (o->type == T3_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    for (int k = 0; k < m->material_count; k++) {
      t3_material *old = m->materials[k];
      if (!old || !old->name || strcmp(old->name, "paint")) continue;
      t3_material *c = t3_material_clone(old);
      c->color = t3_color_hex(color); /* sRGB hex to linear, as three.js */
      m->materials[k] = c; /* the clone's reference passes to the mesh */
      t3_release(old);
    }
  }
  for (int k = 0; k < o->child_count; k++) tint_paint(o->children[k], color);
}
static void shadows(t3_object *o, bool cast) {
  o->cast_shadow = cast, o->receive_shadow = true;
  o->frustum_culled = false; /* a skinned kid is posed far from its bind pose (sat down): its bind bounds would cull the head */
  for (int k = 0; k < o->child_count; k++) shadows(o->children[k], cast);
}

/* the kids' and the sleds' models, one a part, then the racers' nodes: RACERS_INIT_PARTS parts, in order */
void racers_init_part(int part) {
  CW_PROFILE_SCOPE("sled.racers_init");
  if (part < RACERS) {
    kid_res[part] = cw_res_load(KIDS[part].model, CW_RES_GLTF);
    return;
  }
  if (part < RACERS + SLEDS) {
    sled_res[part - RACERS] = cw_res_load(SLED_MODEL[part - RACERS], CW_RES_GLTF);
    return;
  }
  cw_node level = world_level();
  for (int i = 0; i < RACERS; i++) {
    racer_vis *v = &RV[i];
    char nm[16];
    snprintf(nm, sizeof nm, "Racer%d", i + 1);
    v->root = cw_node_new("Node3D", nm);
    cw_node_add_child(level, v->root);
    v->pivot = t3_object_new();
    t3_object_add(cw_node3d_object(v->root), v->pivot);
    t3_release(v->pivot);
    v->kid_id = -1;
    v->sled_shown = -1;
  }
}

static int bone(racer_vis *v, const char *n) { return cw_pose_find(&v->pose, n); }

/* dress racer i as kid k on its sled (called when the line-up changes) */
static void dress(int i, int kid, int sled) {
  racer_vis *v = &RV[i];
  if (v->kid_id != kid) {
    if (v->kid) { t3_object_remove(v->pivot, v->kid); cw_pose_free(&v->pose); v->kid = NULL; }
    t3_object *o = cw_gltf_instantiate(kid_res[kid]);
    if (!o) { cw_error("sledrace: %s did not load", KIDS[kid].model); return; }
    shadows(o, true);
    t3_object_add(v->pivot, o);
    t3_release(o);
    v->kid = o;
    if (!cw_pose_bind(&v->pose, o)) { cw_error("sledrace: %s has no skeleton", KIDS[kid].model); return; }
    v->hips = bone(v, "Hips"), v->spine = bone(v, "Spine"), v->chest = bone(v, "Chest"), v->neck = bone(v, "Neck"), v->head = bone(v, "Head");
    v->ua_l = bone(v, "UpperArmL"), v->la_l = bone(v, "LowerArmL"), v->h_l = bone(v, "HandL");
    v->ua_r = bone(v, "UpperArmR"), v->la_r = bone(v, "LowerArmR"), v->h_r = bone(v, "HandR");
    v->ul_l = bone(v, "UpperLegL"), v->ll_l = bone(v, "LowerLegL"), v->f_l = bone(v, "FootL");
    v->ul_r = bone(v, "UpperLegR"), v->ll_r = bone(v, "LowerLegR"), v->f_r = bone(v, "FootR");
    v->hip_rest = v->pose.rest_pos[v->hips];
    v->kid_id = kid;
    v->blink_next = 90 + i * 37;
  }
  if (v->sled_shown != sled || !v->sled[sled]) {
    for (int s = 0; s < SLEDS; s++)
      if (v->sled[s]) v->sled[s]->visible = s == sled;
    if (!v->sled[sled]) {
      t3_object *o = cw_gltf_instantiate(sled_res[sled]);
      if (!o) { cw_error("sledrace: %s did not load", SLED_MODEL[sled]); return; }
      tint_paint(o, KIDS[kid].color);
      shadows(o, true);
      t3_object_add(v->pivot, o);
      t3_release(o);
      v->sled[sled] = o;
    }
    v->sled_shown = sled;
  }
}

void racers_spawn(const sim_race *R) {
  for (int i = 0; i < RACERS; i++) {
    dress(i, R->r[i].kid, R->r[i].sled);
    racer_vis *v = &RV[i];
    v->lean = v->tuck = v->grab = v->cheer = v->air = v->wob = 0;
    v->cheer_want = 0;
    v->look_t = v->look_k = 0, v->look_side = i % 2 ? 1 : -1, v->last_place = 0;
    v->q0.w = v->q1.w = 1;
  }
}

/* how each sled seats its rider: the seat's height and where along the sled the hips sit, how the legs go, where the
 * hands hold on (a kid four heads tall: the angles put the boots and mittens where tools/chars/pose-check.mjs finds
 * them clear of the sled) */
typedef struct { float seat, z, thigh, knee, arm_fwd, arm_out, elbow, back, reach; } seat_def;
static const seat_def SEAT[SLEDS] = {
  { 0.105f, 0.0f, -1.6f, 0.08f, -0.74f, 0.25f, -0.05f, 0.32f, 1.0f }, /* toboggan: on the cushion, legs out along the deck, hands on the side ropes */
  { 0.19f, 0.04f, -1.7f, 0.0f, -0.7f, 0.15f, -0.2f, 0.35f, 1.0f },      /* runner sled: heels on the steering bar, hands on the deck by the knees */
  { 0.05f, -0.02f, -2.27f, 1.08f, -0.17f, 0.77f, 0.0f, 0.2f, 0.5f },   /* saucer: knees up, boots on the dish in front, hands on the handles */
  { 0.09f, -0.1f, -2.6f, 2.24f, -0.62f, 0.7f, -0.81f, 0.05f, 0.0f },  /* tube: down in the ring on its floor, knees up, hands on the handles */
};

/* the sled's place and turn from the racer's state: heading along the course plus its yaw, pitched and rolled to the
 * snow under it (in the air: kept as it left), then the trick's spin and flip about the middle of the rider */
static void place(const sim_race *R, int i, t3_vec3 *p, t3_quat *q) {
  const sim_hill *h = R->hill;
  const sim_racer *r = &R->r[i];
  float x, z;
  sim_world(h, r->s, r->d, &x, &z);
  int k = sim_sample(h, r->s);
  float hd = cw_atan2(h->tx[k], h->tz[k]) + r->yaw; /* +Z toward the tangent */
  /* the snow's slope under the sled along its heading and across it */
  float s1 = r->s + 0.6f, s0 = r->s - 0.6f;
  float pitch = cw_atan2(sim_surface(h, s0, r->d) - sim_surface(h, s1, r->d), 1.2f);
  float roll = cw_atan2(sim_surface(h, r->s, r->d + 0.4f) - sim_surface(h, r->s, r->d - 0.4f), 0.8f);
  if (r->air) pitch *= 0.6f, roll *= 0.3f;
  t3_quat qh = qaxis((t3_vec3){ 0, 1, 0 }, hd);
  t3_quat qp = qaxis((t3_vec3){ 1, 0, 0 }, pitch);
  t3_quat qr = qaxis((t3_vec3){ 0, 0, 1 }, -roll);
  *q = qmul(qh, qmul(qp, qr));
  *p = (t3_vec3){ x, r->y, z };
}

void racers_cheer(int i, float k) { RV[i].cheer_want = k; }
static bool podium_on;
static float podium_t;
void racers_podium(bool on) { podium_on = on; podium_t = 0; }
/* the podium: first on the top block, second and third either side, the rest standing beside them; every kid cheers */
static void podium_place(const sim_race *R, int i, t3_vec3 *p, t3_quat *q) {
  static const float SLOT[RACERS][2] = { { 0, 1.19f }, { -2.2f, 0.85f }, { 2.2f, 0.56f }, { -4.4f, 0 }, { 4.4f, 0 }, { -6.2f, 0 } };
  const sim_hill *h = R->hill;
  int pl = R->r[i].place < 1 ? 1 : R->r[i].place > RACERS ? RACERS : R->r[i].place;
  float s = h->len + PODIUM_S, d = -SLOT[pl - 1][0], x, z;
  if (pl == 6) d = 6.1f * (R->r[i].kid % 2 ? 1.0f : -1.0f);
  sim_world(h, s, d, &x, &z);
  extern float g_podium_y;
  float y = SLOT[pl - 1][1] > 0 ? g_podium_y + SLOT[pl - 1][1] : world_ground(x, z); /* on its block's snow */
  int k = sim_sample(h, s);
  *q = qaxis((t3_vec3){ 0, 1, 0 }, cw_atan2(h->tx[k], h->tz[k]));
  *p = (t3_vec3){ x, y, z };
}
/* how high the block a racer stands on is (0: on the snow) */
static float podium_block_h(const sim_race *R, int i) {
  static const float H[RACERS] = { 1.19f, 0.85f, 0.56f, 0, 0, 0 };
  int pl = R->r[i].place < 1 ? 1 : R->r[i].place > RACERS ? RACERS : R->r[i].place;
  return H[pl - 1];
}
t3_vec3 racer_pos(int i) { return RV[i].p1; }
t3_vec3 racer_pos_at(int i, float alpha) {
  const racer_vis *v = &RV[i];
  return (t3_vec3){ v->p0.x + (v->p1.x - v->p0.x) * alpha, v->p0.y + (v->p1.y - v->p0.y) * alpha, v->p0.z + (v->p1.z - v->p0.z) * alpha };
}
float racer_heading(int i) {
  t3_quat q = RV[i].q1;
  return cw_atan2(2 * (q.w * q.y + q.x * q.z), 1 - 2 * (q.y * q.y + q.x * q.x));
}

static void face(racer_vis *v, int i, const sim_racer *r, float dt) {
  (void)i;
  float fear = r->air && r->air_peak > 1.6f && !r->trick ? 0.55f : 0;
  float bliss = clampf(clampf(v->cheer, 0, 1) * 0.9f + (r->boost_t > 0 ? 0.25f : 0) + 0.3f * v->look_k, 0, 1); /* (past 1 the lids would cross) */
  float wince = r->wobble_t > 0 ? 0.8f : 0;
  float grin = fmaxf(0.55f * (1 - bliss), v->look_k) * (1 - wince); /* a look back is a big open grin */
  float k = 1 - cw_exp(-dt * 8);
  v->face_grin = ease(v->face_grin, grin, k), v->face_bliss = ease(v->face_bliss, bliss, k);
  v->face_fear = ease(v->face_fear, fear, k), v->face_wince = ease(v->face_wince, wince, k);
  /* a blink: shut in 4 frames, open in 7 */
  float blink = 0;
  if (--v->blink_next <= 0) { v->blink_t = 0; v->blink_next = 150 + (int)((r->kid * 53 + (int)(r->s * 7)) % 180); }
  if (v->blink_t < 11) { blink = v->blink_t < 4 ? (v->blink_t + 1) / 4.0f : 1 - (v->blink_t - 4) / 7.0f; v->blink_t += 1; }
  if (!v->kid) return;
  cw_morph_set(v->kid, "grin", v->face_grin);
  cw_morph_set(v->kid, "bliss", v->face_bliss);
  cw_morph_set(v->kid, "fear", v->face_fear);
  cw_morph_set(v->kid, "wince", v->face_wince);
  cw_morph_set(v->kid, "blink", v->face_bliss > 0.5f ? 0 : clampf(blink, 0, 1) * (1 - v->face_wince));
}

static void pose(racer_vis *v, const sim_racer *r, float dt) {
  if (!v->kid || v->hips < 0) return;
  const seat_def *S = &SEAT[r->sled];
  float k = 1 - cw_exp(-dt * 10);
  v->lean = ease(v->lean, r->lean, k);
  v->tuck = ease(v->tuck, r->tuck_k, k);
  v->grab = ease(v->grab, r->grab, 1 - cw_exp(-dt * 18));
  v->cheer = ease(v->cheer, v->cheer_want, 1 - cw_exp(-dt * 5));
  v->air = ease(v->air, r->air ? 1.0f : 0.0f, k);
  v->wob = r->wobble_t;
  v->look_k = ease(v->look_k, v->look_t > 0 && !r->air && !r->finished ? 1.0f : 0.0f, 1 - cw_exp(-dt * 7));
  float c = v->cheer, t = v->tuck * (1 - c), g = v->grab, ln = v->lean * (1 - c);
  /* the hips down onto the seat */
  float seat = S->seat + 0.02f;
  v->pose.pos[v->hips] = (t3_vec3){ v->hip_rest.x, seat + 0.09f, v->hip_rest.z + S->z }; /* the hip joint a little above the seat */
  /* sat up, leaning a little forward; into the turn (the outside hand pulls the rope); down into a tuck */
  rot(v, v->hips, 0, 0, 0);
  /* the look back: the chest and the head turn toward the camera behind, over one shoulder, the chin up */
  float lb = v->look_k * (1 - c) * (1 - g), ls = (float)v->look_side;
  rot(v, v->spine, S->back + 0.45f * t + 0.25f * g - 0.25f * c - 0.15f * lb, ls * 0.25f * lb, -ln * 0.32f);
  rot(v, v->chest, 0.1f + 0.2f * t - 0.15f * c - 0.1f * lb, -ln * 0.15f + ls * 0.4f * lb, -ln * 0.12f);
  rot(v, v->neck, -0.1f - 0.3f * t, ls * 0.35f * lb, ln * 0.12f);
  rot(v, v->head, -0.15f - 0.35f * t + 0.1f * g - 0.25f * c - 0.12f * lb, -ln * 0.25f + ls * 0.75f * lb, ln * 0.2f + ls * 0.12f * lb);
  /* the legs: out along the sled, or knees up; lifted for a grab, kicked out wide to cheer */
  float thigh = S->thigh - 0.25f * g, knee = S->knee + 0.6f * g;
  rot(v, v->ul_l, thigh, 0, 0.10f + 0.15f * c);
  rot(v, v->ul_r, thigh, 0, -0.10f - 0.15f * c);
  rot(v, v->ll_l, knee, 0, 0);
  rot(v, v->ll_r, knee, 0, 0);
  rot(v, v->f_l, 0.35f, 0, 0);
  rot(v, v->f_r, 0.35f, 0, 0);
  /* the arms: on the rope or the handles; reaching down to the sled for a grab; up and out to cheer; the outside one
   * pulled in a turn; flung out for balance on a wobble */
  float wob = clampf(v->wob * 2, 0, 1);
  float pull_l = ln > 0 ? ln * 0.3f : 0, pull_r = ln < 0 ? -ln * 0.3f : 0;
  /* (a grab reaches down to the sled, never in through its sides; a tuck reaches forward; both as far as the sled
   * leaves room: a tube's ring is all round the hands, so there they keep their hold) */
  float rg = g * S->reach, rt = t * S->reach;
  float g_out = S->arm_out > 0.35f ? S->arm_out : 0.35f;
  float hold = 1.4f * (0.65f * t + 0.6f * g) * (1 - S->reach); /* the arms lifted clear of the ring as the back bends */
  float fwd = (S->arm_fwd - 0.6f * rt) * (1 - rg) * (1 - c) + (-0.35f) * rg + (-0.4f) * c;
  float out = (S->arm_out + hold) * (1 - rg) * (1 - c) + g_out * rg + 2.55f * c + 1.0f * wob;
  float elbow = S->elbow * (1 - c) - 0.25f * c;
  rot(v, v->ua_l, fwd + pull_l, 0, out);
  rot(v, v->ua_r, fwd + pull_r, 0, -out);
  rot(v, v->la_l, elbow - 0.3f * rt, 0, 0);
  rot(v, v->la_r, elbow - 0.3f * rt, 0, 0);
  cw_pose_flush(&v->pose);
}

static void stand(racer_vis *v, const sim_racer *r, float dt) {
  if (!v->kid || v->hips < 0) return;
  v->cheer = ease(v->cheer, 1, 1 - cw_exp(-dt * 4));
  float c = v->cheer, wave = cw_sin(podium_t * 6.0f + (float)r->kid) * 0.25f;
  for (int b = 0; b < v->pose.count; b++) v->pose.rot[b] = v->pose.rest_rot[b], v->pose.pos[b] = v->pose.rest_pos[b];
  rot(v, v->spine, -0.08f * c, 0, 0);
  rot(v, v->head, -0.15f * c, 0, 0);
  rot(v, v->ua_l, -0.3f * c, 0, 2.6f * c + wave);
  rot(v, v->ua_r, -0.3f * c, 0, -2.6f * c + wave);
  rot(v, v->la_l, -0.35f * c, 0, 0);
  rot(v, v->la_r, -0.35f * c, 0, 0);
  rot(v, v->ul_l, 0, 0, 0.06f), rot(v, v->ul_r, 0, 0, -0.06f);
  cw_pose_flush(&v->pose);
}

void racers_draw(const sim_race *R, float alpha, float dt) {
  for (int i = 0; i < RACERS; i++) {
    racer_vis *v = &RV[i];
    const sim_racer *r = &R->r[i];
    if (v->kid_id != r->kid || v->sled_shown != r->sled) dress(i, r->kid, r->sled);
    if (alpha < 0) { /* a tick: the frame moves on */
      v->p0 = v->p1, v->q0 = v->q1;
      if (podium_on) podium_place(R, i, &v->p1, &v->q1), v->cheer_want = 1, podium_t += TICK / RACERS;
      else {
        place(R, i, &v->p1, &v->q1);
        /* a boost or a pass: a look back with a grin (not mid-trick, not wobbling) */
        bool passed = R->state == RACE_GO && v->last_place > 0 && r->place > 0 && r->place < v->last_place && R->time > 3;
        static int no_look = -1; /* SLED_NO_LOOKBACK=1: the art script's staged shots from in front keep the faces forward */
        if (no_look < 0) { const char *e = cw_test_env("SLED_NO_LOOKBACK"); no_look = e && atoi(e) ? 1 : 0; }
        if (!no_look && ((r->ev & (EV_PRESENT | EV_GATE | EV_TRICK_DONE | EV_GOOD_START)) || passed) && v->look_t <= 0.2f && r->wobble_t <= 0) {
          v->look_t = 1.15f;
          v->look_side = -v->look_side;
        }
        if (v->look_t > 0) v->look_t -= TICK;
        v->last_place = r->place;
      }
      if (v->q0.w == 0 && v->q0.x == 0 && v->q0.y == 0 && v->q0.z == 0) v->p0 = v->p1, v->q0 = v->q1;
      continue;
    }
    t3_vec3 p = { v->p0.x + (v->p1.x - v->p0.x) * alpha, v->p0.y + (v->p1.y - v->p0.y) * alpha, v->p0.z + (v->p1.z - v->p0.z) * alpha };
    t3_quat q = t3_quat_slerp(v->q0, v->q1, alpha);
    cw_node3d_set_position(v->root, p);
    cw_node3d_set_quaternion(v->root, q);
    /* the trick's turn, about the middle of the rider */
    t3_quat tq = podium_on ? (t3_quat){ 0, 0, 0, 1 } : qmul(qaxis((t3_vec3){ 0, 1, 0 }, r->spin), qaxis((t3_vec3){ 1, 0, 0 }, r->flip));
    t3_object *sl = v->sled[v->sled_shown];
    if (sl) { /* racing: under the kid; on the podium: stood on its tail beside them, held up like a prize */
      sl->visible = true;
      if (!podium_on) t3_object_set_position(sl, 0, 0, 0), t3_object_set_rotation(sl, 0, 0, 0);
    }
    t3_vec3 mid = { 0, 0.5f, 0 }, rm = t3_vec3_apply_quat(mid, tq);
    t3_object_set_quaternion(v->pivot, tq);
    t3_object_set_position(v->pivot, mid.x - rm.x, mid.y - rm.y, mid.z - rm.z);
    if (podium_on) {
      /* standing, arms up, a little hop now and then */
      float hop = cw_sin(podium_t * 7.0f + (float)i * 1.7f);
      float hy = hop > 0.6f ? (hop - 0.6f) * 0.35f : 0;
      t3_object_set_position(v->pivot, 0, hy, 0);
      if (sl) {
        /* a kid on a block: the sled is parked on the snow in front of the block, lying flat across it (never over the
         * block's edge, never in front of the kid); a kid on the snow holds it up beside them */
        bool round = r->sled == SLED_SAUCER || r->sled == SLED_TUBE;
        float block = podium_block_h(R, i);
        if (block > 0) {
          t3_vec3 loc = { 0, 0, 0.85f + (round ? 0.75f : 0.55f) }, w = t3_vec3_apply_quat(loc, q);
          float gy = world_ground(p.x + w.x, p.z + w.z) + 0.03f; /* on the snow there */
          t3_object_set_position(sl, loc.x, gy - p.y - hy, loc.z);
          t3_object_set_rotation(sl, 0, 1.5708f, 0);
        } else {
          t3_object_set_position(sl, round ? -0.62f : -0.58f, -hy + (round ? 0.38f : 0.05f), round ? -0.05f : -0.25f);
          t3_object_set_rotation(sl, round ? -1.45f : -1.3f, 0.35f, 0);
        }
      }
      stand(v, r, dt);
    } else pose(v, r, dt);
    face(v, i, r, dt);
  }
}
