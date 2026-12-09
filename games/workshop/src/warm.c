/* Everything the game can draw, built and drawn once under the loading screen, so that play builds nothing on the GPU
 * (after sledrace's src/warm.c): a program or a WebGPU render pipeline made in play is a frame of tens to hundreds of
 * milliseconds, and Auto graphics reads such a frame as a slow machine and steps the settings down.
 *
 * The app's warm-up (warm_step, a step a frame under the loading screen) shows everything at once (world_warm: every
 * night's stations, every toy kind in every look, the presents, the elves with hammers, the cues). The engine's own
 * shader phase then draws that scene. What that cannot reach is drawn in the loading screen's last frame
 * (warm_finish, the first update): every rung of the graphics settings (the five presets and the steps Auto takes
 * between them), and the sun's shadow maps for every kind of caster, each drawn alone from a camera beside it.
 * A deterministic run (a test) renders none of it, as it has no shader phase. WS_WARM_SKIP=1 leaves warm_finish out
 * (the control of tests/workshop-hitch.mjs). */
#include <stdlib.h>
#include <string.h>

#include "build_count.h"
#include "cartwheel/core.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include "cartwheel/quality.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/debug.h"
#include "world.h"

static int stage;
static bool finished, busy;
static uint64_t finish_frame = (uint64_t)-1;
bool warm_busy(void) { return busy; }
uint64_t warm_frame(void) { return finish_frame; }

bool warm_step(void *user) {
  (void)user;
  enum { STEPS = 3 };
  if (stage == 1 && !cw_is_deterministic_run()) world_warm(true);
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
    if (!items) CW_FATAL("workshop: out of memory in the warm-up");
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
  const char *skip = getenv("WS_WARM_SKIP");
  if (!skip || !*skip) skip = cw_test_env("WS_WARM_SKIP");
  if (!cw_is_deterministic_run() && !(skip && atoi(skip))) {
    busy = true;
    int w, h;
    cw_drawable_size(&w, &h);
    w = w / 16 > 64 ? w / 16 : 64, h = h / 16 > 36 ? h / 16 : 36;
    cw_node sun = cw_node_get(world_level(), "Sun");
    n_items = 0;
    t3_object_traverse(cw_node3d_object(world_level()), collect, NULL);
    qsort(items, (size_t)n_items, sizeof *items, by_key);
    for (int i = 0; i < n_items; i++) items[i].first = !i || items[i].key != items[i - 1].key;
    for (int i = 0; i < n_items; i++) items[i].o->visible = true, items[i].o->frustum_culled = false;
    cw_node cam = world_camera();
    t3_vec3 cam_p = cw_node3d_global_position(cam);
    t3_quat cam_q = cw_node3d_quaternion(cam);
    uint32_t saved = cw_quality_saved();
    cw_quality q0 = cw_quality_get();
    static const struct { cw_quality q; int8_t cap[CW_GFX_ENGINE_COUNT]; bool caps, shadows; } RUNG[] = {
      { CW_QUALITY_HIGH, { 0 }, false, true },
      { CW_QUALITY_HIGH, { -1, -1, CW_GFX_SHADOWS_MEDIUM, -1, -1, -1 }, true, false },
      { CW_QUALITY_ULTRA, { 0 }, false, true },
      { CW_QUALITY_MEDIUM, { 0 }, false, true },
      { CW_QUALITY_MEDIUM, { -1, CW_GFX_SSAO_OFF, -1, -1, -1, -1 }, true, false },
      { CW_QUALITY_LOW, { 0 }, false, true },
      { CW_QUALITY_LOW, { -1, -1, -1, -1, CW_QUALITY_VERY_LOW, -1 }, true, false },
      { CW_QUALITY_VERY_LOW, { 0 }, false, true },
    };
    for (int r = 0; r < (int)(sizeof RUNG / sizeof RUNG[0]); r++) {
      cw_quality_set(RUNG[r].q, false);
      if (RUNG[r].caps && !cw_quality_scope_push("warm", RUNG[r].cap)) continue;
      if (cw_node_valid(sun)) cw_node_set(sun, "shadow_size", cw_val_int(256));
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
        cw_node3d_set_quaternion(cam, cam_q);
      }
      if (RUNG[r].caps) cw_quality_scope_pop();
    }
    if (saved) cw_quality_restore(saved);
    else cw_quality_set(cw_quality_is_auto() ? CW_QUALITY_HIGH : q0, false);
    if (cw_node_valid(sun)) cw_node_set(sun, "shadow_size", cw_val_int(4096));
    for (int i = 0; i < n_items; i++) items[i].o->visible = items[i].visible, items[i].o->frustum_culled = items[i].culled;
    free(items);
    items = NULL, n_items = cap_items = 0;
    busy = false;
  }
  world_warm(false);
}
