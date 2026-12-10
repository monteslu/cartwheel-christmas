/* Everything the game can draw, built and drawn once under the loading screen, so that play builds nothing on the GPU:
 * a program or a WebGPU render pipeline made in play is a frame of tens to hundreds of milliseconds (and Auto graphics
 * reads such a frame as a slow machine and steps the settings down, which builds every pipeline again).
 *
 * The warm-up (warm_step, a step a frame under the loading screen) builds the North Pole stop (the river and its
 * water, the mountain, a switch, stations, houses, rocks and firs) and keeps it in the tree, lays a showcase beside it
 * with one of every model the game can put down later (every wagon, the bridge, the portal, the crate, the stations,
 * the buffer stop), shows every ghost piece and cursor ring and runs every particle system; then builds the title's
 * stop. The engine's shader phase draws that scene a slice a frame.
 *
 * What that cannot reach is drawn after (warm_finish, the first update): every rung of the graphics settings (the five
 * presets and the steps Auto takes between them), and the sun's shadow maps for every kind of caster, each drawn alone
 * from beside it, as a loading phase of its own (cw_loading_begin): as many renders a frame as fit in about 25 ms (one
 * that builds a program or a pipeline ends the frame), where all of them in one frame held the window still for over
 * a second. A deterministic run (a test) renders none of it, as it has no shader phase. TRAIN_WARM_SKIP=1 leaves
 * warm_finish out (the control of tests/train-hitch.mjs). Before all of it, the start's longer parts are made a part
 * a frame (init_step, main.c). */
#include "game.h"

static cw_node kept, showcase;
static int stage;
static bool finished, busy;
static uint64_t finish_frame = (uint64_t)-1;
bool warm_busy(void) { return busy; }
uint64_t warm_frame(void) { return finish_frame; }

static const char *const SHOW[] = {
  "models/engine.glb", "models/tender.glb", "models/caboose.glb", "models/wagon_presents.glb", "models/wagon_teddy.glb",
  "models/wagon_horse.glb", "models/wagon_tree.glb", "models/wagon_candy.glb", "models/station.glb", "models/goal.glb",
  "models/northpole.glb", "models/bridge.glb", "models/portal.glb", "models/switchstand.glb", "models/crate.glb",
  "models/bufferstop.glb", "models/rocks.glb", "models/props/cabin.glb", "models/props/gingerbread.glb",
  "models/props/snowman.glb", "models/props/lantern.glb", "models/props/candycane.glb", "models/props/fence.glb",
};

static void build_showcase(void) {
  showcase = cw_node_new("Node3D", "Showcase");
  cw_node_add_child(world_level(), showcase);
  int n = (int)(sizeof SHOW / sizeof SHOW[0]);
  for (int k = 0; k < n; k++) {
    t3_object *o = cw_gltf_instantiate(cw_res_load(SHOW[k], CW_RES_GLTF));
    if (!o) CW_FATAL("train: %s did not load", SHOW[k]);
    t3_object_set_position(o, 4.0f + (float)(k % 8) * 4.5f, 0, 6.0f + (float)(k / 8) * 6.0f);
    t3_object_add(cw_node3d_object(showcase), o);
    t3_release(o);
  }
}

bool warm_step(void *user) {
  (void)user;
  enum { STEPS = 4 };
  {
    int d, all;
    if (!init_step(&d, &all)) return cw_loading_set(d, all, CW_LOAD_ASSETS), false;
  }
  switch (stage) {
    case 0: break; /* (the loading screen shows before the first stop is built) */
    case 1:
      if (!cw_is_deterministic_run()) {
        game_build_level(LEVELS - 1);
        kept = world_keep();
        build_showcase();
      }
      break;
    case 2:
      game_build_level(0);
      break;
    case 3:
      track_warm(true);
      fx_warm(true);
      break;
  }
  stage++;
  cw_loading_set(stage, STEPS, CW_LOAD_MESHES);
  return stage >= STEPS;
}

/* ── the drawables, for the shadow maps ──
 * A render may replace an object the engine owns under a node (a MultiMesh, a glTF model): each listed object is
 * retained while it is listed, so a replaced one is never freed under the list, and the list is made again before the
 * renders that hide and show its objects, so they act on the ones in the tree. */
typedef struct { t3_object *o; bool visible, culled; uint64_t key; bool first; } item;
static item *items;
static int n_items, cap_items;
static uint64_t key_of(const t3_object *o) {
  const t3_mesh *m = (const t3_mesh *)o;
  uint64_t h = 1469598103934665603ull ^ (uint64_t)o->type;
  for (int i = 0; i < m->material_count; i++) h = (h ^ (uint64_t)(uintptr_t)m->materials[i]) * 1099511628211ull;
  if (m->geometry) {
    for (int a = 0; a < T3_ATTR_COUNT; a++) {
      const t3_attribute *at = m->geometry->attributes[a];
      if (at) h = (h ^ ((uint64_t)a << 32 | (uint64_t)at->type << 8 | (uint64_t)at->item_size << 1 | at->normalized)) * 1099511628211ull;
    }
    h = (h ^ ((uint64_t)(m->geometry->morph_position != NULL) << 1 | (uint64_t)(m->geometry->morph_normal != NULL))) * 1099511628211ull;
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
    if (!items) CW_FATAL("train: out of memory in the warm-up");
  }
  t3_retain(o);
  items[n_items++] = (item){ o, o->visible, o->frustum_culled, key_of(o), false };
}
static int by_key(const void *a, const void *b) {
  const item *x = a, *y = b;
  return x->key < y->key ? -1 : x->key > y->key;
}
/* every drawable as it is now, all shown and none culled; list_drop puts each back as it was and lets it go */
static void list_make(void) {
  t3_object_traverse(cw_node3d_object(world_level()), collect, NULL);
  qsort(items, (size_t)n_items, sizeof *items, by_key);
  for (int i = 0; i < n_items; i++) {
    items[i].first = !i || items[i].key != items[i - 1].key;
    items[i].o->visible = true, items[i].o->frustum_culled = false;
  }
}
static void list_drop(void) {
  for (int i = 0; i < n_items; i++) {
    items[i].o->visible = items[i].visible, items[i].o->frustum_culled = items[i].culled;
    t3_release(items[i].o);
  }
  n_items = 0;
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
  if (o->type == T3_INSTANCED_MESH && ((t3_instanced_mesh *)o)->count > 0) {
    t3_mat4 im;
    t3_instanced_mesh_get_matrix_at((t3_instanced_mesh *)o, 0, &im);
    c = t3_vec3_apply_mat4(c, &im);
  }
  c = t3_vec3_apply_mat4(c, &o->matrix_world);
  if (!(*r > 0.2f)) *r = 0.2f;
  if (*r > 30) *r = 30;
  return c;
}

static const struct { cw_quality q; int8_t cap[CW_GFX_ENGINE_COUNT]; bool caps, shadows; } RUNG[] = {
  { CW_QUALITY_HIGH, { 0 }, false, true },
  { CW_QUALITY_HIGH, { -1, -1, CW_GFX_SHADOWS_MEDIUM, -1, -1, -1 }, true, false },
  { CW_QUALITY_ULTRA, { 0 }, false, false },
  { CW_QUALITY_MEDIUM, { 0 }, false, false },
  { CW_QUALITY_MEDIUM, { -1, CW_GFX_SSAO_OFF, -1, -1, -1, -1 }, true, false },
  { CW_QUALITY_LOW, { 0 }, false, true },
  { CW_QUALITY_LOW, { -1, -1, -1, -1, CW_QUALITY_VERY_LOW, -1 }, true, false },
  { CW_QUALITY_VERY_LOW, { 0 }, false, true },
};
enum { RUNGS = sizeof RUNG / sizeof RUNG[0] };

/* the renders, a few a frame: where they are (a rung, then its casters), and what to put back after */
static struct {
  int w, h, rung, item;
  bool rung_on, casters;
  cw_node cam;
  t3_vec3 cam_p;
  uint32_t saved;
  cw_quality q0;
} F;

static void finish_begin(void) {
  cw_drawable_size(&F.w, &F.h);
  F.w = F.w / 16 > 64 ? F.w / 16 : 64, F.h = F.h / 16 > 36 ? F.h / 16 : 36;
  list_make();
  F.cam = view_camera();
  F.cam_p = cw_node3d_global_position(F.cam);
  F.saved = cw_quality_saved();
  F.q0 = cw_quality_get();
  F.rung = 0, F.rung_on = false;
}

/* the next render (in the order one frame made them all before); false once there are none left */
static bool finish_next(void) {
  if (F.rung >= RUNGS) return false;
  if (!F.rung_on) {
    cw_quality_set(RUNG[F.rung].q, false);
    if (RUNG[F.rung].caps && !cw_quality_scope_push("warm", RUNG[F.rung].cap)) {
      F.rung++;
      return true;
    }
    draw(F.w, F.h);
    F.rung_on = true, F.casters = false, F.item = 0;
    return true;
  }
  if (RUNG[F.rung].shadows) {
    if (!F.casters) {
      list_drop(), list_make(); /* (the renders since the last list may have replaced some) */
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
  /* the preset (or Auto's rung) it was on: the engine's start (High, or the host's preferred preset) until Auto
   * steps. cw_quality_auto(true) here would change nothing: the rungs above keep Auto on, so it would stay on the
   * last one drawn (Very Low) */
  else cw_quality_set(F.q0, false);
  list_drop();
  free(items);
  items = NULL, cap_items = 0;
  busy = false;
  track_warm(false);
  fx_warm(false);
  /* (the kept stop and the showcase go in the next update, out of the loading phase: the shader phase that follows it
   * holds the tree's objects as it found them) */
}

static bool finish_step(void *user) {
  (void)user;
  uint64_t t0 = cw_profile_now_ns();
  int built = builds_total();
  bool more;
  /* (a render that built a program or a pipeline ends the frame: the next such one may be as long again) */
  while ((more = finish_next()) && (double)(cw_profile_now_ns() - t0) / 1e6 < 25 && builds_total() == built) {}
  cw_loading_set(F.rung < RUNGS ? F.rung : RUNGS - 1, RUNGS, CW_LOAD_SCENE);
  if (more) return false;
  finish_end();
  cw_loading_set(RUNGS, RUNGS, CW_LOAD_SCENE);
  return true;
}

void warm_finish(void) {
  if (finished) {
    if (!busy && (cw_node_valid(kept) || cw_node_valid(showcase))) {
      if (cw_node_valid(kept)) cw_node_free(kept);
      if (cw_node_valid(showcase)) cw_node_free(showcase);
      kept = showcase = (cw_node){ 0 };
    }
    return;
  }
  finished = true;
  finish_frame = cw_frame_index();
  const char *skip = getenv("TRAIN_WARM_SKIP");
  if (!cw_is_deterministic_run() && !(skip && atoi(skip))) {
    busy = true;
    finish_begin();
    cw_loading_begin(finish_step, NULL);
    return;
  }
  track_warm(false);
  fx_warm(false);
  if (cw_node_valid(kept)) cw_node_free(kept);
  if (cw_node_valid(showcase)) cw_node_free(showcase);
}
