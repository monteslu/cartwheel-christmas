/* Everything the game can draw, built and drawn once under the loading screen, so that play builds nothing on the GPU:
 * a program or a WebGPU render pipeline made in play is a frame of tens to hundreds of milliseconds (and Auto graphics
 * reads such a frame as a slow machine and steps the settings down, which builds every pipeline again).
 *
 * The app's warm-up (warm_step, a step a frame under the loading screen) builds Lantern Ridge and Pinewood Run and
 * keeps them in the tree beside Cocoa Bend (the title's hill), with the six kids on the four kinds of sled and every
 * particle system running. The engine's own shader phase then draws that scene a slice a frame: every material of
 * every hill, at one view and the graphics settings of the moment.
 *
 * What that cannot reach is drawn in the same loading screen's last frame (warm_finish, the first update):
 *   - every rung of the graphics settings (the five presets, and the three steps Auto takes between them), each
 *     with one, two, three and four views: a preset changes the scene's format and its samples, and a WebGPU pipeline
 *     is made for each of those a program draws with;
 *   - the sun's shadow maps for every kind of caster: the shadow maps hold only what stands near the camera, so a
 *     cabin at the foot of the hill first cast a shadow, and built its depth program, a minute into a race. The first
 *     caster of each kind (its materials, its vertex layout) is drawn alone from a camera beside it;
 *   - what is hidden: the sleds a kid is not on.
 * A deterministic run (a test) renders none of it, as it has no shader phase: its frames are as they were.
 * SLED_WARM_SKIP=1 leaves warm_finish out (the control of tests/sledrace-hitch.mjs). */
#include "game.h"

#include "cartwheel/render3d.h"

static cw_node kept[HILLS];
static int n_kept, stage;
static bool finished, busy;

static uint64_t finish_frame = (uint64_t)-1;
bool warm_busy(void) { return busy; }
uint64_t warm_frame(void) { return finish_frame; }

bool warm_step(void *user) {
  (void)user;
  enum { STEPS = 4 };
  switch (stage) {
    case 0: /* (the loading screen shows before the first hill is built) */
      break;
    case 1:
    case 2:
      if (!cw_is_deterministic_run()) {
        game_build_hill(HILLS - stage);
        kept[n_kept++] = world_hill_keep();
      }
      break;
    case 3:
      game_attract_setup();
      break;
  }
  stage++;
  cw_loading_set(stage, STEPS, CW_LOAD_MESHES);
  return stage >= STEPS;
}

/* ── the drawables of the game's own nodes ── */
typedef struct { t3_object *o; bool visible, culled; uint64_t key; bool first; } item;
static item *items;
static int n_items, cap_items;

/* what a program and its pipelines come from: the materials, the kind of object, the vertex layout, the shadow passes */
static uint64_t key_of(const t3_object *o) {
  const t3_mesh *m = (const t3_mesh *)o;
  uint64_t h = 1469598103934665603ull ^ (uint64_t)o->type;
  for (int i = 0; i < m->material_count; i++) {
    h = (h ^ (uint64_t)(uintptr_t)m->materials[i]) * 1099511628211ull;
  }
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
    if (!items) CW_FATAL("sledrace: out of memory in the warm-up");
  }
  items[n_items++] = (item){ o, o->visible, o->frustum_culled, key_of(o), false };
}
static int by_key(const void *a, const void *b) {
  const item *x = a, *y = b;
  return x->key < y->key ? -1 : x->key > y->key;
}

/* The hills kept for the shader phase have been drawn: of each, only what holds the first drawable of a kind stays
 * for the renders below (a fir chunk, one cabin, one arch), the rest is freed now, so the settings' targets and three
 * hills' meshes are never on the GPU together. */
static uint64_t *seen;
static int n_seen;
static bool seen_add(uint64_t k) {
  for (int i = 0; i < n_seen; i++)
    if (seen[i] == k) return false;
  seen = realloc(seen, sizeof *seen * (size_t)(n_seen + 1));
  if (!seen) CW_FATAL("sledrace: out of memory in the warm-up");
  seen[n_seen++] = k;
  return true;
}
static void mark_new(t3_object *o, void *ctx) {
  if (o->type != T3_MESH && o->type != T3_INSTANCED_MESH && o->type != T3_SKINNED_MESH) return;
  if (seen_add(key_of(o))) *(bool *)ctx = true;
}
static void prune_kept(void) {
  bool any = false;
  t3_object_traverse(cw_node3d_object(world_hill()), mark_new, &any); /* the title's hill has its kinds already */
  for (int k = 0; k < n_kept; k++) {
    t3_object *root = cw_node3d_object(kept[k]);
    for (int c = root->child_count - 1; c >= 0; c--) {
      bool has_new = false;
      t3_object_traverse(root->children[c], mark_new, &has_new);
      if (!has_new) t3_object_remove(root, root->children[c]);
    }
  }
  free(seen);
  seen = NULL, n_seen = 0;
}

static void draw(int w, int h) {
  cw_tree *t = cw_scene_app_tree();
  cw_tree_pre_render(t, 0);
  cw_pipeline_render(t, w, h, 0);
}

/* where a drawable stands in the world, and how big it is */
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

void warm_finish(void) {
  if (finished) return;
  finished = true;
  finish_frame = cw_frame_index();
  const char *skip = getenv("SLED_WARM_SKIP");
  if (!cw_is_deterministic_run() && !(skip && atoi(skip))) {
    busy = true;
    cw_tree *t = cw_scene_app_tree();
    /* small pictures and small shadow maps: a program and a pipeline are made for a format, never for a size, and a
     * slow GPU (or a software one) draws these two hundred renders in the time of a few frames */
    int w, h;
    cw_drawable_size(&w, &h);
    w = w / 16 > 64 ? w / 16 : 64, h = h / 16 > 36 ? h / 16 : 36;
    cw_node sun = cw_node_get(world_level(), "Sun");
    prune_kept();
    n_items = 0;
    t3_scene *sc = cw_render3d_scene(t);
    if (sc) t3_object_traverse(cw_node3d_object(world_level()), collect, NULL);
    /* the first of each kind, for the shadow maps */
    qsort(items, (size_t)n_items, sizeof *items, by_key);
    for (int i = 0; i < n_items; i++) items[i].first = !i || items[i].key != items[i - 1].key;
    for (int i = 0; i < n_items; i++) items[i].o->visible = true, items[i].o->frustum_culled = false;
    fx_warm(true);
    cw_node cam = view_camera(0);
    t3_vec3 cam_p = cw_node3d_global_position(cam);
    uint32_t saved = cw_quality_saved();
    cw_quality q0 = cw_quality_get();
    /* the rungs: a preset, and what Auto's step under it caps (cartwheel/quality.h: High; High with shadows Medium;
     * Medium; Medium with ambient occlusion off; Low; Low with effects Very Low; Very Low) */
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
    for (int r = 0; r < (int)(sizeof RUNG / sizeof RUNG[0]); r++) {
      cw_quality_set(RUNG[r].q, false);
      if (RUNG[r].caps && !cw_quality_scope_push("warm", RUNG[r].cap)) continue;
      for (int v = 4; v >= 1; v--) {
        view_setup(v);
        world_lod_shadows(v);
        cw_node_set(sun, "shadow_size", cw_val_int(256));
        draw(w, h);
      }
      if (RUNG[r].shadows) {
        /* each kind of caster alone, from beside it: inside the sun's nearest cascade whatever the Shadows setting */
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
    /* the settings as they were: the player's saved choice, or the preset (or Auto's rung) they were on, which is
     * the engine's start (High, or the host's preferred preset) until Auto steps */
    if (saved) cw_quality_restore(saved);
    else cw_quality_set(q0, false);
    view_setup(1);
    world_lod_shadows(0);
    for (int i = 0; i < n_items; i++) items[i].o->visible = items[i].visible, items[i].o->frustum_culled = items[i].culled;
    fx_warm(false);
    free(items);
    items = NULL, n_items = cap_items = 0;
    busy = false;
  }
  for (int k = 0; k < n_kept; k++)
    if (cw_node_valid(kept[k])) cw_node_free(kept[k]);
  n_kept = 0;
}
