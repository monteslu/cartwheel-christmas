/* The train as drawn: the engine, its tender, the toy wagons picked up so far and the caboose, each car set on the
 * track by two points under its ends (so it follows a bend like a real car), its wheels turning with the distance run
 * and the engine's coupling rods going round with the drivers. A toy wagon waits on a short siding at each station;
 * when the train stops there it hops across onto the train in a sparkle, the caboose easing back to make room.
 * Presentation only: the sim says where the engine is. */
#include "game.h"

enum { CAR_ENGINE, CAR_TENDER, CAR_WAGON0, CAR_CABOOSE = CAR_WAGON0 + MAX_WAGONS, CARS };
static const char *const WAGON_FILE[W_KINDS] = { "models/wagon_presents.glb", "models/wagon_teddy.glb", "models/wagon_horse.glb", "models/wagon_tree.glb", "models/wagon_candy.glb" };
static cw_res engine_res, tender_res, caboose_res, wagon_res[W_KINDS];
/* each car's half lengths ahead of and behind its origin, and the half spacing of its two track points */
typedef struct { float front, rear, wb; } car_dim;
static const car_dim ENGINE_D = { 2.45f, 1.95f, 1.1f }, TENDER_D = { 1.41f, 1.41f, 0.75f }, WAGON_D = { 1.53f, 1.53f, 0.8f }, CABOOSE_D = { 1.63f, 1.37f, 0.85f };
#define GAP 0.14f

typedef struct {
  t3_object *o;
  t3_object *wheel[6], *rod[2];
  float wheel_r[6];
  int n_wheel;
  t3_vec3 rod_rest[2];
  float back;        /* origin's distance behind the head (eased while the train grows) */
  bool shown;
  int kind;          /* wagons: W_* */
  /* the hop from the siding */
  float hop_t;       /* 0 none, else seconds into the hop */
  t3_vec3 hop_from;
  float hop_yaw;
} car;
static car C[CARS];
static cw_node train_n;
static float dist_run, last_u, roll;
static int last_seg_c, last_seg_r;
/* the wagons waiting at the stations */
static struct { t3_object *o; int c, r, kind; } waiting[8];
static int n_waiting;
static t3_vec3 eng_pos, chimney;
static float eng_yaw;
float train3d_engine_yaw(void) { return eng_yaw; }
t3_vec3 train3d_engine_pos(void) { return eng_pos; }
t3_vec3 train3d_chimney(void) { return chimney; }

static void shadows(t3_object *o) {
  o->cast_shadow = true, o->receive_shadow = true;
  for (int k = 0; k < o->child_count; k++) shadows(o->children[k]);
}
static void find_parts(car *c, t3_object *o) {
  if (o->name) {
    if (!strncmp(o->name, "wheel", 5) && c->n_wheel < 6) {
      c->wheel_r[c->n_wheel] = !strcmp(o->name, "wheel_p") ? 0.2f : !strncmp(o->name, "wheel_d", 7) ? 0.36f : 0.26f;
      c->wheel[c->n_wheel++] = o;
    }
    if (!strcmp(o->name, "rod_l")) c->rod[0] = o, c->rod_rest[0] = o->position;
    if (!strcmp(o->name, "rod_r")) c->rod[1] = o, c->rod_rest[1] = o->position;
  }
  for (int k = 0; k < o->child_count; k++) find_parts(c, o->children[k]);
}
static t3_object *make(cw_res r, car *c) {
  t3_object *o = cw_gltf_instantiate(r);
  if (!o) CW_FATAL("train: a train model did not load");
  shadows(o);
  t3_object_add(cw_node3d_object(train_n), o);
  t3_release(o);
  if (c) {
    c->n_wheel = 0, c->rod[0] = c->rod[1] = NULL;
    find_parts(c, o);
  }
  return o;
}

void train3d_init(void) {
  engine_res = cw_res_load("models/engine.glb", CW_RES_GLTF);
  tender_res = cw_res_load("models/tender.glb", CW_RES_GLTF);
  caboose_res = cw_res_load("models/caboose.glb", CW_RES_GLTF);
  for (int k = 0; k < W_KINDS; k++) wagon_res[k] = cw_res_load(WAGON_FILE[k], CW_RES_GLTF);
}

static const car_dim *dim_of(int i) {
  return i == CAR_ENGINE ? &ENGINE_D : i == CAR_TENDER ? &TENDER_D : i == CAR_CABOOSE ? &CABOOSE_D : &WAGON_D;
}
/* the origin of each car behind the head: the engine, the tender, the wagons taken, the caboose */
static float slot_back(const sim_game *G, int i) {
  float b = ENGINE_D.front;
  if (i == CAR_ENGINE) return b;
  b += ENGINE_D.rear + GAP + TENDER_D.front;
  if (i == CAR_TENDER) return b;
  float rear = TENDER_D.rear;
  int nw = i == CAR_CABOOSE ? G->wagons : i - CAR_WAGON0;
  for (int k = 0; k < nw; k++) b += rear + GAP + WAGON_D.front, rear = WAGON_D.rear;
  if (i == CAR_CABOOSE) return b + rear + GAP + CABOOSE_D.front;
  return b + rear + GAP + WAGON_D.front;
}

void train3d_reset(const sim_game *G) {
  if (cw_node_valid(train_n)) cw_node_free(train_n);
  train_n = cw_node_new("Node3D", "Train");
  cw_node_add_child(world_board(), train_n);
  memset(C, 0, sizeof C);
  C[CAR_ENGINE].o = make(engine_res, &C[CAR_ENGINE]);
  C[CAR_TENDER].o = make(tender_res, &C[CAR_TENDER]);
  C[CAR_CABOOSE].o = make(caboose_res, &C[CAR_CABOOSE]);
  for (int i = 0; i < CARS; i++) C[i].back = slot_back(G, i), C[i].kind = -1;
  C[CAR_ENGINE].shown = C[CAR_TENDER].shown = C[CAR_CABOOSE].shown = true;
  dist_run = 0, last_u = G->u, roll = 0, last_seg_c = G->seg[0].c, last_seg_r = G->seg[0].r;
  /* the waiting wagons, on their sidings south of each station's track */
  n_waiting = 0;
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < G->L.w; c++) {
      const sim_tile *t = &G->L.t[r][c];
      if (t->terrain != T_STATION || t->wagon < 0 || n_waiting >= 8) continue;
      t3_vec3 p = tile_pos(c, r);
      t3_object *o = make(wagon_res[t->wagon], NULL);
      t3_object_set_position(o, p.x, TRACK_Y, p.z + 2.1f);
      t3_object_set_rotation(o, 0, 1.5708f, 0);
      waiting[n_waiting].o = o, waiting[n_waiting].c = c, waiting[n_waiting].r = r, waiting[n_waiting].kind = t->wagon;
      n_waiting++;
    }
}

/* a wagon couples: the one waiting at (c, r) hops onto the train as wagon number `wagon` */
void train3d_couple(int wagon, int kind, int c, int r) {
  if (wagon < 0 || wagon >= MAX_WAGONS) return;
  car *w = &C[CAR_WAGON0 + wagon];
  for (int k = 0; k < n_waiting; k++) {
    if (waiting[k].c != c || waiting[k].r != r || !waiting[k].o) continue;
    w->hop_from = waiting[k].o->position;
    t3_object_remove(cw_node3d_object(train_n), waiting[k].o);
    waiting[k].o = NULL;
  }
  if (!w->o) w->o = make(wagon_res[kind], w);
  w->kind = kind, w->shown = true;
  w->hop_t = 0.0001f;
  w->hop_yaw = 1.5708f;
}

/* where the track puts a car: its origin `back` behind the head, its heading from its two track points */
static void car_place(const sim_game *G, float back, float wb, t3_vec3 *p, float *yaw) {
  float fx, fz, fh, rx, rz, rh;
  sim_train_point(G, back - wb, &fx, &fz, &fh);
  sim_train_point(G, back + wb, &rx, &rz, &rh);
  *p = (t3_vec3){ (fx + rx) * 0.5f, TRACK_Y, (fz + rz) * 0.5f };
  float h = atan2f(fz - rz, fx - rx);
  *yaw = 1.5707963f - h;
}

void train3d_draw(const sim_game *G, float alpha, float dt) {
  (void)alpha;
  if (!cw_node_valid(train_n)) return;
  /* the distance run since the last frame (the head moves on along the track) */
  float du = G->u - last_u;
  if (G->seg[0].c != last_seg_c || G->seg[0].r != last_seg_r) du += sim_seg_len(&G->seg[1]);
  if (du < 0 || du > 2) du = 0;
  last_u = G->u, last_seg_c = G->seg[0].c, last_seg_r = G->seg[0].r;
  dist_run += du;
  for (int i = 0; i < CARS; i++) {
    car *c = &C[i];
    if (!c->o) continue;
    c->o->visible = c->shown;
    if (!c->shown) continue;
    /* a car's place in the train eases to its slot (the caboose backs up to make room) */
    float want = slot_back(G, i);
    c->back += (want - c->back) * fminf(1, dt * 3);
    const car_dim *d = dim_of(i);
    t3_vec3 p;
    float yaw;
    car_place(G, c->back, d->wb, &p, &yaw);
    if (c->hop_t > 0) { /* across from the siding in an arc */
      c->hop_t += dt;
      float k = fminf(1, c->hop_t / 0.9f), e = k * k * (3 - 2 * k);
      p = (t3_vec3){ c->hop_from.x + (p.x - c->hop_from.x) * e, c->hop_from.y + (p.y - c->hop_from.y) * e + 1.3f * cw_sin(k * 3.14159f), c->hop_from.z + (p.z - c->hop_from.z) * e };
      float dy = yaw - c->hop_yaw;
      while (dy > 3.14159f) dy -= 6.2831853f;
      while (dy < -3.14159f) dy += 6.2831853f;
      yaw = c->hop_yaw + dy * e;
      if (k >= 1) c->hop_t = 0;
    }
    t3_object_set_position(c->o, p.x, p.y, p.z);
    t3_object_set_rotation(c->o, 0, yaw, 0);
    for (int k = 0; k < c->n_wheel; k++) {
      float a = dist_run / c->wheel_r[k];
      t3_object_set_rotation(c->wheel[k], a, 0, 0);
    }
    for (int s = 0; s < 2; s++) {
      if (!c->rod[s]) continue;
      float a = dist_run / 0.36f + (s ? 1.5708f : 0);
      t3_vec3 r = c->rod_rest[s];
      t3_object_set_position(c->rod[s], r.x, r.y + 0.12f * cw_cos(a), r.z + 0.12f * cw_sin(a));
    }
    if (i == CAR_ENGINE) {
      eng_pos = p, eng_yaw = yaw;
      float cy = cw_cos(yaw), sy = cw_sin(yaw);
      /* (the chimney: 1.62 ahead of the origin, 2.45 up) */
      chimney = (t3_vec3){ p.x + sy * 1.62f, p.y + 2.45f, p.z + cy * 1.62f };
    }
  }
  /* the waiting wagons bob a little on their springs, as if eager */
  roll += dt;
  for (int k = 0; k < n_waiting; k++)
    if (waiting[k].o) {
      t3_vec3 tp = tile_pos(waiting[k].c, waiting[k].r);
      waiting[k].o->position.y = TRACK_Y + 0.02f * cw_sin(roll * 4 + (float)k);
      (void)tp;
    }
}
