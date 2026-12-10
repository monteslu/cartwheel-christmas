/* Everything the game can draw, built and drawn once under the loading screen, so that play builds nothing on the GPU
 * (a program or a WebGPU pipeline made in play is a frame of tens to hundreds of milliseconds, and Auto graphics reads
 * such a frame as a slow machine). sledrace's warm.c (same repository, MIT), for one street.
 *
 * warm_step (a step a frame under the loading screen): the street of every carol in turn (their houses differ), then
 * the title's street with every door open, the families out and every particle system bursting; the engine's shader
 * phase then draws that scene a slice a frame. warm_finish (the first update) draws every rung of the graphics settings,
 * and each kind of shadow caster alone, at a small size, as a loading phase of its own (cw_loading_begin): as many
 * renders a frame as fit in about 25 ms (one that builds a program or a pipeline ends the frame), where all of them in one frame held the window still for seconds. A
 * deterministic run renders none of it. CAROLS_WARM_SKIP=1 leaves warm_finish out (the control of tests/carols-hitch.mjs).
 * Before all of it, the start's longer parts are made a part a frame (init_step, main.c). */
#include "game.h"

static int stage;
static bool finished, busy;
static uint64_t finish_frame = (uint64_t)-1;
bool warm_busy(void) { return busy; }
uint64_t warm_frame(void) { return finish_frame; }

static void bursts(void) {
  static const char *const SYS[] = { "Spark0", "Spark1", "Spark2", "Spark3", "SparkGold", "Breath", "Fountain", "StarBurst" };
  for (int i = 0; i < (int)(sizeof SYS / sizeof SYS[0]); i++) world_burst(SYS[i], (t3_vec3){ (float)i * 0.6f - 2, 1.2f, 1 });
}

bool warm_step(void *user) {
  (void)user;
  enum { STEPS = CN_SONGS + 2 };
  {
    int d, all;
    bool ready = init_step(&d, &all);
    if (!ready) return cw_loading_set(d, all, CW_LOAD_ASSETS), false;
  }
  if (stage >= 1 && stage <= CN_SONGS) world_build(CN_SONGS - stage); /* the last built is carol 0, the title's */
  if (stage == CN_SONGS + 1) {
    world_warm(true);
    world_tick(&GS.game, 0, 3.0f); /* the doors swing open, the families step out */
    bursts();
  }
  stage++;
  cw_loading_set(stage, STEPS, CW_LOAD_MESHES);
  return stage >= STEPS;
}

typedef struct { t3_object *o; bool visible, culled; uint64_t key; bool first; } item;
static item *items;
static int n_items, cap_items;
static uint64_t key_of(const t3_object *o) {
  const t3_mesh *m = (const t3_mesh *)o;
  uint64_t h = 1469598103934665603ull ^ (uint64_t)o->type;
  for (int i = 0; i < m->material_count; i++) h = (h ^ (uint64_t)(uintptr_t)m->materials[i]) * 1099511628211ull;
  if (m->geometry)
    for (int a = 0; a < T3_ATTR_COUNT; a++) {
      const t3_attribute *at = m->geometry->attributes[a];
      if (at) h = (h ^ ((uint64_t)a << 32 | (uint64_t)at->type << 8 | (uint64_t)at->item_size << 1 | at->normalized)) * 1099511628211ull;
    }
  h = (h ^ ((uint64_t)o->cast_shadow << 1 | (uint64_t)o->receive_shadow)) * 1099511628211ull;
  return h ? h : 1;
}
static void collect(t3_object *o, void *ctx) {
  (void)ctx;
  if (o->type != T3_MESH && o->type != T3_INSTANCED_MESH && o->type != T3_SKINNED_MESH) return;
  if (n_items == cap_items) {
    cap_items = cap_items ? cap_items * 2 : 1024;
    items = realloc(items, sizeof *items * (size_t)cap_items);
    if (!items) CW_FATAL("carols: out of memory in the warm-up");
  }
  items[n_items++] = (item){ o, o->visible, o->frustum_culled, key_of(o), false };
}
static int by_key(const void *a, const void *b) {
  const item *x = a, *y = b;
  return x->key < y->key ? -1 : x->key > y->key;
}
static void draw(int w, int h) {
  cw_tree *t = cw_scene_app_tree();
  cw_tree_pre_render(t, 0);
  cw_pipeline_render(t, w, h, 0);
}
static t3_vec3 centre_of(t3_object *o, float *r) {
  const t3_mesh *m = (const t3_mesh *)o;
  t3_vec3 c = { 0, 0, 0 };
  *r = 1;
  if (o->type != T3_SKINNED_MESH && m->geometry && m->geometry->attributes[T3_ATTR_POSITION]) {
    if (!m->geometry->has_bounding_sphere) t3_geometry_compute_bounding_sphere(m->geometry);
    c = m->geometry->bounding_sphere.center, *r = m->geometry->bounding_sphere.radius;
  }
  c = t3_vec3_apply_mat4(c, &o->matrix_world);
  if (!(*r > 0.2f)) *r = 0.2f;
  if (*r > 30) *r = 30;
  return c;
}

static const struct { cw_quality q; int8_t cap[CW_GFX_ENGINE_COUNT]; bool caps, shadows; } RUNG[] = {
  { CW_QUALITY_HIGH, { 0 }, false, true },
  { CW_QUALITY_HIGH, { -1, -1, CW_GFX_SHADOWS_MEDIUM, -1, -1, -1 }, true, false },
  { CW_QUALITY_ULTRA, { 0 }, false, true },
  { CW_QUALITY_MEDIUM, { 0 }, false, false },
  { CW_QUALITY_MEDIUM, { -1, CW_GFX_SSAO_OFF, -1, -1, -1, -1 }, true, false },
  { CW_QUALITY_LOW, { 0 }, false, true },
  { CW_QUALITY_LOW, { -1, -1, -1, -1, CW_QUALITY_VERY_LOW, -1 }, true, false },
  { CW_QUALITY_VERY_LOW, { 0 }, false, true },
};
enum { RUNGS = sizeof RUNG / sizeof RUNG[0] };

/* the renders, a few a frame: where they are (a rung, then its casters), and what to put back after */
static struct {
  int w, h, rung, item, casters_all, renders, renders_all;
  bool rung_on, casters;
  cw_node cam, moon;
  t3_vec3 cam_p;
  uint32_t saved;
  cw_quality q0;
} F;

static void finish_begin(void) {
  cw_drawable_size(&F.w, &F.h);
  F.w = F.w / 16 > 64 ? F.w / 16 : 64, F.h = F.h / 16 > 36 ? F.h / 16 : 36;
  n_items = 0;
  t3_object_traverse(cw_node3d_object(world_level()), collect, NULL);
  qsort(items, (size_t)n_items, sizeof *items, by_key);
  int casters = 0;
  for (int i = 0; i < n_items; i++) {
    items[i].first = !i || items[i].key != items[i - 1].key;
    if (items[i].first && items[i].o->cast_shadow) casters++;
  }
  for (int i = 0; i < n_items; i++) items[i].o->visible = true, items[i].o->frustum_culled = false;
  F.cam = world_camera();
  F.cam_p = cw_node3d_global_position(F.cam);
  F.moon = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Moon");
  if (!F.moon.id) F.moon = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Root/Moon");
  F.saved = cw_quality_saved();
  F.q0 = cw_quality_get();
  F.rung = 0, F.rung_on = false, F.renders = 0, F.renders_all = 0;
  F.casters_all = casters;
  for (int r = 0; r < RUNGS; r++) F.renders_all += 1 + (RUNG[r].shadows ? casters : 0);
}

/* the next render (in the order one frame made them all before); false once there are none left */
static bool finish_next(void) {
  if (F.rung >= RUNGS) return false;
  if (!F.rung_on) {
    cw_quality_set(RUNG[F.rung].q, false);
    if (RUNG[F.rung].caps && !cw_quality_scope_push("warm", RUNG[F.rung].cap)) {
      F.renders += 1 + (RUNG[F.rung].shadows ? F.casters_all : 0), F.rung++; /* (the bar only) */
      return true;
    }
    if (F.moon.id) cw_node_set(F.moon, "shadow_size", cw_val_int(256));
    draw(F.w, F.h);
    F.renders++;
    F.rung_on = true, F.casters = false, F.item = 0;
    return true;
  }
  if (RUNG[F.rung].shadows) {
    if (!F.casters) {
      for (int i = 0; i < n_items; i++) items[i].o->visible = false;
      F.casters = true;
    }
    while (F.item < n_items && (!items[F.item].first || !items[F.item].o->cast_shadow)) F.item++;
    if (F.item < n_items) {
      item *it = &items[F.item++];
      float rad;
      t3_vec3 c = centre_of(it->o, &rad);
      float d = rad * 1.6f + 2.0f;
      it->o->visible = true;
      cw_node3d_set_position(F.cam, (t3_vec3){ c.x + d * 0.5f, c.y + d * 0.45f, c.z + d * 0.75f });
      cw_node3d_look_at(F.cam, c, (t3_vec3){ 0, 1, 0 });
      draw(F.w, F.h);
      it->o->visible = false;
      F.renders++;
      return true;
    }
    for (int i = 0; i < n_items; i++) items[i].o->visible = true;
    cw_node3d_set_position(F.cam, F.cam_p);
  }
  if (RUNG[F.rung].caps) cw_quality_scope_pop();
  F.rung++, F.rung_on = false;
  return true;
}

static void finish_end(void) {
  if (F.saved) cw_quality_restore(F.saved);
  else cw_quality_set(F.q0, false); /* (Auto, when on, goes on from the rung it was on: never a rung forced here) */
  if (F.moon.id) cw_node_set(F.moon, "shadow_size", cw_val_int(2048));
  for (int i = 0; i < n_items; i++) items[i].o->visible = items[i].visible, items[i].o->frustum_culled = items[i].culled;
  free(items);
  items = NULL, n_items = cap_items = 0;
  busy = false;
  world_warm(false);
}

static bool finish_step(void *user) {
  (void)user;
  uint64_t t0 = cw_profile_now_ns();
  int built = builds_total();
  bool more;
  /* (a render that built a program or a pipeline ends the frame: the next such one may be as long again) */
  while ((more = finish_next()) && (double)(cw_profile_now_ns() - t0) / 1e6 < 25 && builds_total() == built) {}
  cw_loading_set(F.renders < F.renders_all ? F.renders : F.renders_all - 1, F.renders_all, CW_LOAD_SCENE);
  if (more) return false;
  finish_end();
  cw_loading_set(F.renders_all, F.renders_all, CW_LOAD_SCENE);
  return true;
}

void warm_finish(void) {
  if (finished) return;
  finished = true;
  finish_frame = cw_frame_index();
  const char *skip = getenv("CAROLS_WARM_SKIP");
  const char *skip2 = cw_test_env("CAROLS_WARM_SKIP");
  if (!cw_is_deterministic_run() && !(skip && atoi(skip)) && !(skip2 && atoi(skip2))) {
    busy = true;
    finish_begin();
    cw_loading_begin(finish_step, NULL);
    return;
  }
  world_warm(false);
}
