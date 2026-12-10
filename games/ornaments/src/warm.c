/* Everything the game can draw, built and drawn once under the loading screen, so that play builds nothing on the GPU
 * (a program or a WebGPU pipeline made in play is a frame of tens to hundreds of milliseconds, and Auto graphics reads
 * such a frame as a slow machine).
 *
 * The app's warm-up (warm_step, a step a frame under the loading screen) lays out four trees with every ornament
 * kind, the guide, the rings, the hint arrows and a glitter burst showing, and the engine's own shader phase draws that
 * scene a slice a frame. What that cannot reach is drawn after (warm_finish, the first update): every rung of the
 * graphics settings (the five presets and the steps Auto takes between them), each at one view with four trees
 * showing and with two, as a loading phase of its own (cw_loading_begin): a render a frame (each is the room's
 * reflection captured and the picture drawn at full size), where all sixteen in one frame held the window still for
 * seconds. A deterministic run (a test) renders none of it, as it has no shader phase. ORN_WARM_SKIP=1 leaves
 * warm_finish out (the control of tests/ornaments-hitch.mjs). Before all of it, the start's longer parts are made a
 * part a frame (init_step, main.c). */
#include "game.h"

#include "cartwheel/gi.h"

static int stage;
static bool finished, busy;
static uint64_t finish_frame = (uint64_t)-1;
bool warm_busy(void) { return busy; }
uint64_t warm_frame(void) { return finish_frame; }

bool warm_step(void *user) {
  (void)user;
  enum { STEPS = 3 };
  {
    int d, all;
    if (!init_step(&d, &all)) return cw_loading_set(d, all, CW_LOAD_ASSETS), false;
  }
  if (stage == 1) {
    scene_layout(4);
    scene_warm(true);
  }
  stage++;
  cw_loading_set(stage, STEPS, CW_LOAD_MESHES);
  return stage >= STEPS;
}

static void draw(int w, int h) {
  cw_tree *t = cw_scene_app_tree();
  cw_tree_pre_render(t, 0);
  cw_pipeline_render(t, w, h, 0);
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
enum { RUNGS = sizeof RUNG / sizeof RUNG[0] };

/* the renders, a few a frame: a rung, and its four trees then its two */
static struct {
  int w, h, rung, trees;
  bool rung_on;
  uint32_t saved;
  cw_quality q0;
} F;

/* the next render (in the order one frame made them all before); false once there are none left */
static bool finish_next(void) {
  if (F.rung >= RUNGS) return false;
  if (!F.rung_on) {
    cw_quality_set(RUNG[F.rung].q, false);
    if (RUNG[F.rung].caps && !cw_quality_scope_push("warm", RUNG[F.rung].cap)) {
      F.rung++;
      return true;
    }
    F.rung_on = true, F.trees = 4;
  }
  if (F.trees >= 2) {
    scene_layout(F.trees);
    scene_warm(true);
    { cw_node pr = cw_node_get(scene_level(), "Probe"); if (cw_node_valid(pr)) cw_reflection_probe_update(pr); } /* (its capture: a cube target of its own) */
    draw(F.w, F.h);
    F.trees -= 2;
    if (F.trees >= 2) return true;
  }
  if (RUNG[F.rung].caps) cw_quality_scope_pop();
  F.rung++, F.rung_on = false;
  return true;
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
  if (F.saved) cw_quality_restore(F.saved);
  else cw_quality_set(F.q0, false); /* (Auto, when on, keeps choosing from the rung it was on) */
  busy = false;
  scene_warm(false);
  scene_layout(GS.ph == PH_ATTRACT ? 2 : GS.trees);
  cw_loading_set(RUNGS, RUNGS, CW_LOAD_SCENE);
  return true;
}

void warm_finish(void) {
  if (finished) return;
  finished = true;
  finish_frame = cw_frame_index();
  const char *skip = getenv("ORN_WARM_SKIP");
  if (!skip) skip = cw_test_env("ORN_WARM_SKIP");
  if (!cw_is_deterministic_run() && !(skip && atoi(skip))) {
    busy = true;
    /* at the drawable's own size: a pass chain sized by the picture (bloom's levels) builds what a smaller one would not */
    cw_drawable_size(&F.w, &F.h);
    F.saved = cw_quality_saved();
    F.q0 = cw_quality_get();
    F.rung = 0, F.rung_on = false;
    cw_loading_begin(finish_step, NULL);
    return;
  }
  scene_warm(false);
  scene_layout(GS.ph == PH_ATTRACT ? 2 : GS.trees);
}
