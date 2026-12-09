/* Everything the game can draw, built and drawn once under the loading screen, so that play builds nothing on the GPU
 * (a program or a WebGPU pipeline made in play is a frame of tens to hundreds of milliseconds, and Auto graphics reads
 * such a frame as a slow machine). sledrace's warm.c (same repository, MIT), for one street.
 *
 * warm_step (a step a frame under the loading screen): the street of every carol in turn (their houses differ), then
 * the title's street with every door open, the families out and every particle system bursting; the engine's shader
 * phase then draws that scene a slice a frame. warm_finish (the loading screen's last frame) draws every rung of the
 * graphics settings, and each kind of shadow caster alone, at a small size. A deterministic run renders none of it.
 * CAROLS_WARM_SKIP=1 leaves warm_finish out (the control of tests/carols-hitch.mjs). */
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

void warm_finish(void) {
  if (finished) return;
  finished = true;
  finish_frame = cw_frame_index();
  const char *skip = getenv("CAROLS_WARM_SKIP");
  const char *skip2 = cw_test_env("CAROLS_WARM_SKIP");
  if (!cw_is_deterministic_run() && !(skip && atoi(skip)) && !(skip2 && atoi(skip2))) {
    busy = true;
    int w, h;
    cw_drawable_size(&w, &h);
    w = w / 16 > 64 ? w / 16 : 64, h = h / 16 > 36 ? h / 16 : 36;
    n_items = 0;
    t3_object_traverse(cw_node3d_object(world_level()), collect, NULL);
    qsort(items, (size_t)n_items, sizeof *items, by_key);
    for (int i = 0; i < n_items; i++) items[i].first = !i || items[i].key != items[i - 1].key;
    for (int i = 0; i < n_items; i++) items[i].o->visible = true, items[i].o->frustum_culled = false;
    cw_node cam = world_camera();
    t3_vec3 cam_p = cw_node3d_global_position(cam);
    cw_node moon = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Moon");
    if (!moon.id) moon = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Root/Moon");
    uint32_t saved = cw_quality_saved();
    cw_quality q0 = cw_quality_get();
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
    for (int r = 0; r < (int)(sizeof RUNG / sizeof RUNG[0]); r++) {
      cw_quality_set(RUNG[r].q, false);
      if (RUNG[r].caps && !cw_quality_scope_push("warm", RUNG[r].cap)) continue;
      if (moon.id) cw_node_set(moon, "shadow_size", cw_val_int(256));
      draw(w, h);
      if (RUNG[r].shadows) {
        for (int i = 0; i < n_items; i++) items[i].o->visible = false;
        for (int i = 0; i < n_items; i++) {
          if (!items[i].first || !items[i].o->cast_shadow) continue;
          float rad;
          t3_vec3 c = centre_of(items[i].o, &rad);
          float d = rad * 1.6f + 2.0f;
          items[i].o->visible = true;
          cw_node3d_set_position(cam, (t3_vec3){ c.x + d * 0.5f, c.y + d * 0.45f, c.z + d * 0.75f });
          cw_node3d_look_at(cam, c, (t3_vec3){ 0, 1, 0 });
          draw(w, h);
          items[i].o->visible = false;
        }
        for (int i = 0; i < n_items; i++) items[i].o->visible = true;
        cw_node3d_set_position(cam, cam_p);
      }
      if (RUNG[r].caps) cw_quality_scope_pop();
    }
    if (saved) cw_quality_restore(saved);
    else cw_quality_set(q0, false); /* (Auto, when on, goes on from the rung it was on: never a rung forced here) */
    if (moon.id) cw_node_set(moon, "shadow_size", cw_val_int(2048));
    for (int i = 0; i < n_items; i++) items[i].o->visible = items[i].visible, items[i].o->frustum_culled = items[i].culled;
    free(items);
    items = NULL, n_items = cap_items = 0;
    busy = false;
  }
  world_warm(false);
}
