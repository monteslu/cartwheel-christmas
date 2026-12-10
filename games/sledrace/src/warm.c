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
static int n_kept;
static bool finished, busy;

static uint64_t finish_frame = (uint64_t)-1;
bool warm_busy(void) { return busy; }
uint64_t warm_frame(void) { return finish_frame; }

/* The warm-up's steps, one a frame, each a few tens of milliseconds at most (a frame that runs for long is a window
 * that cannot be redrawn: it looks locked up). In the order the game always made these things in: what init made
 * (the snow's materials, the racers' models, the views and effects, the HUD and its glyphs, the sounds), then
 * Lantern Ridge and Pinewood Run, each kept (not in a test), then Cocoa Bend and the title's race. A test (no spread
 * warm-up) runs every step in its first frame, as it ran init. */
enum { W_START, W_WORLD, W_RACERS, W_VIEW, W_HUD, W_GLYPHS, W_HUD_REST, W_AUDIO, W_HILL_2, W_HILL_1, W_HILL_0, W_ATTRACT, W_DONE };
static int warm_parts(int ph) {
  switch (ph) {
  case W_WORLD: return WORLD_INIT_PARTS;
  case W_RACERS: return RACERS_INIT_PARTS;
  case W_HILL_2: case W_HILL_1: return cw_is_deterministic_run() ? 0 : HILL_PARTS;
  case W_HILL_0: { /* Cocoa Bend, unless the game shows it already: decided once, before its first part */
    static int parts = -1;
    if (parts < 0) parts = GS.hill != 0 || !GS.hill_data.n ? HILL_PARTS : 0;
    return parts;
  }
  default: return 1;
  }
}
static int wphase, wpart, steps_done;
bool warm_step(void *user) {
  (void)user;
  CW_PROFILE_SCOPE("sled.warm_step");
  int glyphs = 0, glyphs_all = 1;
  /* (a phase with no parts left is passed in the same call) */
  while (wphase < W_DONE && wpart >= warm_parts(wphase)) wphase++, wpart = 0;
  switch (wphase) {
  case W_START: /* (the loading screen shows before the first part is made) */
    break;
  case W_WORLD: world_init_part(wpart); break;
  case W_RACERS: racers_init_part(wpart); break;
  case W_VIEW:
    view_init();
    fx_init();
    break;
  case W_HUD: hud_init_fonts(); break;
  case W_GLYPHS:
    if (!hud_glyphs_step(20, &glyphs, &glyphs_all)) wpart--; /* (the same part again, until every glyph is baked) */
    break;
  case W_HUD_REST: hud_init_rest(); break;
  case W_AUDIO: audio_init(); break;
  case W_HILL_2:
  case W_HILL_1:
    game_build_hill_part(wphase == W_HILL_2 ? 2 : 1, wpart);
    if (wpart == HILL_PARTS - 1) kept[n_kept++] = world_hill_keep();
    break;
  case W_HILL_0: game_build_hill_part(0, wpart); break;
  case W_ATTRACT: game_attract_setup(); break;
  }
  if (wphase < W_DONE) wpart++, steps_done++;
  while (wphase < W_DONE && wpart >= warm_parts(wphase)) wphase++, wpart = 0;
  /* the bar: the steps made of about all there are (the glyphs' steps depend on the machine: counted as twelve) */
  int all = 1 + WORLD_INIT_PARTS + RACERS_INIT_PARTS + 4 + 12 + 3 * HILL_PARTS + 1;
  int d = steps_done > all - 1 ? all - 1 : steps_done;
  cw_loading_set(wphase >= W_DONE ? all : d, all, CW_LOAD_MESHES);
  return wphase >= W_DONE;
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

/* The rungs: a preset, and what Auto's step under it caps (cartwheel/quality.h: High; High with shadows Medium; Medium;
 * Medium with ambient occlusion off; Low; Low with effects Very Low; Very Low) */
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

/* What warm_finish draws, as a list of renders made a few at a time: a loading phase (cw_loading_begin) runs
 * finish_step once a frame under the loading screen, as many renders a call as fit in about 25 ms, where all of them
 * in one frame held the window still for a second or two. They are the same renders in the same order. */
static struct {
  int w, h, rung, view, item, slice, bite, programs;
  bool rung_on, shadow_on;
  cw_node sun, cam;
  t3_vec3 cam_p;
  uint32_t saved;
  cw_quality q0;
  int renders, renders_all;
  double budget_ms; /* a frame's renders: about 25 ms of them (SLED_WARM_BUDGET_MS, the control of tests/loading-frames.mjs) */
} F;

static void finish_begin(void) {
  /* small pictures and small shadow maps: a program and a pipeline are made for a format, never for a size, and a
   * slow GPU (or a software one) draws these two hundred renders in the time of a few frames */
  cw_drawable_size(&F.w, &F.h);
  F.w = F.w / 16 > 64 ? F.w / 16 : 64, F.h = F.h / 16 > 36 ? F.h / 16 : 36;
  F.sun = cw_node_get(world_level(), "Sun");
  prune_kept();
  n_items = 0;
  t3_scene *sc = cw_render3d_scene(cw_scene_app_tree());
  if (sc) t3_object_traverse(cw_node3d_object(world_level()), collect, NULL);
  /* the first of each kind, for the shadow maps */
  qsort(items, (size_t)n_items, sizeof *items, by_key);
  int firsts = 0;
  for (int i = 0; i < n_items; i++) {
    items[i].first = !i || items[i].key != items[i - 1].key;
    if (items[i].first && items[i].o->cast_shadow) firsts++;
  }
  for (int i = 0; i < n_items; i++) items[i].o->visible = true, items[i].o->frustum_culled = false;
  fx_warm(true);
  F.cam = view_camera(0);
  F.cam_p = cw_node3d_global_position(F.cam);
  F.saved = cw_quality_saved();
  F.q0 = cw_quality_get();
  F.rung = 0, F.view = 4, F.item = 0, F.rung_on = F.shadow_on = false;
  F.renders = 0, F.renders_all = 0;
  const char *budget = getenv("SLED_WARM_BUDGET_MS");
  if (!budget) budget = cw_test_env("SLED_WARM_BUDGET_MS");
  F.budget_ms = budget && atof(budget) > 0 ? atof(budget) : 25;
  cw_render3d_stats st;
  cw_render3d_get_stats(cw_scene_app_tree(), &st);
  F.programs = st.programs;
  for (int r = 0; r < RUNGS; r++) F.renders_all += 4 + (RUNG[r].shadows ? firsts : 0);
}

/* the next render (or the setting change before it); false once there are none left */
static bool finish_next(void) {
  if (F.rung >= RUNGS) return false;
  if (!F.rung_on) {
    cw_quality_set(RUNG[F.rung].q, false);
    if (RUNG[F.rung].caps && !cw_quality_scope_push("warm", RUNG[F.rung].cap)) {
      F.renders += 4 + (RUNG[F.rung].shadows ? 1 : 0); /* (the bar only) */
      F.rung++;
      return true;
    }
    F.rung_on = true, F.view = 4, F.item = 0, F.shadow_on = false, F.slice = 0, F.bite = 1;
    return true;
  }
  /* A rung's settings make every material's program again (its shadows, its effects): in one render that was a frame of
   * half a second. So the first of each kind is drawn alone first, a bite of kinds a render, as the engine's shader
   * phase reveals a scene: one kind while each render still makes a program, doubling up to sixteen while none come. */
  if (F.slice < n_items) {
    cw_render3d_stats st;
    for (int i = 0; i < n_items; i++) items[i].o->visible = false;
    int shown = 0;
    while (F.slice < n_items && shown < F.bite) {
      if (items[F.slice].first) items[F.slice].o->visible = true, shown++;
      F.slice++;
    }
    view_setup(4);
    world_lod_shadows(4);
    cw_node_set(F.sun, "shadow_size", cw_val_int(256));
    draw(F.w, F.h);
    for (int i = 0; i < n_items; i++) items[i].o->visible = true;
    cw_render3d_get_stats(cw_scene_app_tree(), &st);
    F.bite = st.programs != F.programs ? 1 : F.bite < 16 ? F.bite * 2 : 16;
    F.programs = st.programs;
    return true;
  }
  if (F.view >= 1) {
    view_setup(F.view);
    world_lod_shadows(F.view);
    cw_node_set(F.sun, "shadow_size", cw_val_int(256));
    draw(F.w, F.h);
    F.view--, F.renders++;
    return true;
  }
  if (RUNG[F.rung].shadows) {
    /* each kind of caster alone, from beside it: inside the sun's nearest cascade whatever the Shadows setting */
    if (!F.shadow_on) {
      for (int i = 0; i < n_items; i++) items[i].o->visible = false;
      F.shadow_on = true;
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
  /* the settings as they were: the player's saved choice, or the preset (or Auto's rung) they were on, which is
   * the engine's start (High, or the host's preferred preset) until Auto steps */
  if (F.saved) cw_quality_restore(F.saved);
  else cw_quality_set(F.q0, false);
  view_setup(1);
  world_lod_shadows(0);
  for (int i = 0; i < n_items; i++) items[i].o->visible = items[i].visible, items[i].o->frustum_culled = items[i].culled;
  fx_warm(false);
  free(items);
  items = NULL, n_items = cap_items = 0;
  busy = false;
  /* (the kept hills go in the next update, out of the loading phase: the shader phase that follows it holds the
   * tree's objects as it found them, and a hill freed under it was drawn from freed memory) */
}

static bool finish_step(void *user) {
  (void)user;
  CW_PROFILE_SCOPE("sled.warm_finish");
  uint64_t t0 = cw_profile_now_ns();
  bool more = true;
  while ((more = finish_next()) && (double)(cw_profile_now_ns() - t0) / 1e6 < F.budget_ms) {}
  cw_loading_set(F.renders < F.renders_all ? F.renders : F.renders_all - 1, F.renders_all, CW_LOAD_SCENE);
  if (more) return false;
  finish_end();
  cw_loading_set(F.renders_all, F.renders_all, CW_LOAD_SCENE);
  return true;
}

/* the first update after the warm-up: the renders above, as a loading phase of their own (a test, or the control
 * SLED_WARM_SKIP=1, makes none of them) */
void warm_finish(void) {
  if (finished) {
    if (!busy && n_kept) {
      for (int k = 0; k < n_kept; k++)
        if (cw_node_valid(kept[k])) cw_node_free(kept[k]);
      n_kept = 0;
    }
    return;
  }
  finished = true;
  finish_frame = cw_frame_index();
  const char *skip = getenv("SLED_WARM_SKIP");
  if (!cw_is_deterministic_run() && !(skip && atoi(skip))) {
    busy = true;
    finish_begin();
    cw_loading_begin(finish_step, NULL);
    return;
  }
  for (int k = 0; k < n_kept; k++)
    if (cw_node_valid(kept[k])) cw_node_free(kept[k]);
  n_kept = 0;
}
