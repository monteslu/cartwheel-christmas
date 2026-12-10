/* Everything the game can draw, built and drawn once under the loading screen, so that play builds nothing on the GPU
 * (after sledrace's src/warm.c): a program or a WebGPU render pipeline made in play is a frame of tens to hundreds of
 * milliseconds, and Auto graphics reads such a frame as a slow machine and steps the settings down.
 *
 * A step a frame under the loading screen (warm_step): everything shown at once (world_warm: every night's stations,
 * every toy kind in every look, the presents, the elves with hammers, the cues) and every particle system emitting;
 * then each rung of the graphics settings (the five presets and the steps Auto takes between them) set at one step
 * and drawn at the next (settings and scopes are read at a frame's start), with each kind of shadow caster drawn alone
 * from beside it, a rung's renders over as many frames as they take at about 25 ms a frame. The first frame after (warm_finish) hides what was shown. A deterministic run (a test) renders none
 * of it. WS_WARM_SKIP=1 leaves the rungs out (the control of tests/workshop-hitch.mjs). */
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
#include "cartwheel/profile.h"
#include "world.h"

static int stage;
static bool finished, busy;
static uint64_t finish_frame = (uint64_t)-1;
bool warm_busy(void) { return busy; }
uint64_t warm_frame(void) { return finish_frame; }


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

static const struct { cw_quality q; int8_t cap[CW_GFX_ENGINE_COUNT]; bool caps; } RUNG[] = {
  { CW_QUALITY_HIGH, { 0 }, false },
  { CW_QUALITY_HIGH, { -1, -1, CW_GFX_SHADOWS_MEDIUM, -1, -1, -1 }, true },
  { CW_QUALITY_ULTRA, { 0 }, false },
  { CW_QUALITY_MEDIUM, { 0 }, false },
  { CW_QUALITY_MEDIUM, { -1, CW_GFX_SSAO_OFF, -1, -1, -1, -1 }, true },
  { CW_QUALITY_LOW, { 0 }, false },
  { CW_QUALITY_LOW, { -1, -1, -1, -1, CW_QUALITY_VERY_LOW, -1 }, true },
  { CW_QUALITY_VERY_LOW, { 0 }, false },
};
#define NRUNG ((int)(sizeof RUNG / sizeof RUNG[0]))
static struct { int w, h; cw_node sun, cam; t3_vec3 cam_p; t3_quat cam_q; uint32_t saved; cw_quality q0; bool scoped; } WS;

/* a rung: its preset, and the step Auto takes under it as a scope (both read at a frame's start: set here, drawn in
 * the next warm-up frame) */
static void rung_apply(int r) {
  cw_quality_set(RUNG[r].q, false);
  WS.scoped = RUNG[r].caps && cw_quality_scope_push("warm", RUNG[r].cap);
}
/* the scene at the rung set last frame, small, then each kind of shadow caster alone from beside it: as many renders a
 * call as fit in about 25 ms (one that builds a program or a pipeline ends the call), where a rung's hundred renders
 * in one frame held the window still for up to two seconds. True once the rung's last is drawn. */
static int rung_item = -1; /* -1: the scene's render is next */
static bool rung_draw(void) {
  uint64_t t0 = cw_profile_now_ns();
  int built = builds_total();
  if (rung_item < 0) {
    if (cw_node_valid(WS.sun)) cw_node_set(WS.sun, "shadow_size", cw_val_int(256));
    draw(WS.w, WS.h);
    for (int i = 0; i < n_items; i++) items[i].o->visible = false;
    rung_item = 0;
  }
  for (; rung_item < n_items; rung_item++) {
    int i = rung_item;
    if (!items[i].first || !items[i].o->cast_shadow) continue;
    if ((double)(cw_profile_now_ns() - t0) / 1e6 >= 25 || builds_total() != built) return false;
    float rad;
    t3_vec3 c = centre_of(items[i].o, &rad);
    float d = rad * 1.6f + 2.0f;
    items[i].o->visible = true;
    cw_node3d_set_position(WS.cam, (t3_vec3){ c.x + d * 0.5f, c.y + d * 0.45f, c.z + d * 0.75f });
    cw_node3d_look_at(WS.cam, c, (t3_vec3){ 0, 1, 0 });
    draw(WS.w, WS.h);
    items[i].o->visible = false;
  }
  rung_item = -1;
  for (int i = 0; i < n_items; i++) items[i].o->visible = true;
  cw_node3d_set_position(WS.cam, WS.cam_p);
  cw_node3d_set_quaternion(WS.cam, WS.cam_q);
  if (WS.scoped) cw_quality_scope_pop(), WS.scoped = false;
  return true;
}

/* The warm-up, a step a frame under the loading screen: everything shown (step 1), the particle systems emitting for
 * a few frames, then a rung of the graphics settings a frame: set at one step, drawn at the next. */
bool warm_step(void *user) {
  (void)user;
  enum { SHOW = 1, BEGIN = 8 };
  const char *skip = getenv("WS_WARM_SKIP");
  if (!skip || !*skip) skip = cw_test_env("WS_WARM_SKIP");
  bool full = !cw_is_deterministic_run() && !(skip && atoi(skip));
  int steps = full ? BEGIN + NRUNG + 1 : 3;
  if (stage == SHOW && !cw_is_deterministic_run()) world_warm(true), fx_warm(true);
  if (full && stage == BEGIN) {
    busy = true;
    cw_drawable_size(&WS.w, &WS.h);
    WS.w = WS.w / 16 > 64 ? WS.w / 16 : 64, WS.h = WS.h / 16 > 36 ? WS.h / 16 : 36;
    WS.sun = cw_node_get(world_level(), "Sun"), WS.cam = world_camera();
    WS.cam_p = cw_node3d_global_position(WS.cam), WS.cam_q = cw_node3d_quaternion(WS.cam);
    WS.saved = cw_quality_saved(), WS.q0 = cw_quality_get();
    n_items = 0;
    t3_object_traverse(cw_node3d_object(world_level()), collect, NULL);
    qsort(items, (size_t)n_items, sizeof *items, by_key);
    for (int i = 0; i < n_items; i++) items[i].first = !i || items[i].key != items[i - 1].key;
    for (int i = 0; i < n_items; i++) items[i].o->visible = true, items[i].o->frustum_culled = false;
    rung_apply(0);
  } else if (full && stage > BEGIN && stage <= BEGIN + NRUNG) {
    int r = stage - BEGIN - 1;
    if (!rung_draw()) return false; /* (the same step again next frame: the bar stays) */
    if (r + 1 < NRUNG) rung_apply(r + 1);
    else {
      if (WS.saved) cw_quality_restore(WS.saved);
      else cw_quality_set(WS.q0, false); /* the preset (or Auto's rung) it was on: the engine's start until Auto steps */
      if (cw_node_valid(WS.sun)) cw_node_set(WS.sun, "shadow_size", cw_val_int(4096));
      for (int i = 0; i < n_items; i++) items[i].o->visible = items[i].visible, items[i].o->frustum_culled = items[i].culled;
      free(items);
      items = NULL, n_items = cap_items = 0;
      busy = false;
    }
  }
  stage++;
  cw_loading_set(stage, steps, CW_LOAD_MESHES);
  return stage >= steps;
}

/* the first frame after the loading screen: what the warm-up showed goes back */
void warm_finish(void) {
  if (finished) return;
  finished = true;
  finish_frame = cw_frame_index();
  fx_warm(false);
  world_warm(false);
}
