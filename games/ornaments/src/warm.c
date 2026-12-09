/* Everything the game can draw, built and drawn once under the loading screen, so that play builds nothing on the GPU
 * (a program or a WebGPU pipeline made in play is a frame of tens to hundreds of milliseconds, and Auto graphics reads
 * such a frame as a slow machine).
 *
 * The app's warm-up (warm_step, a step a frame under the loading screen) lays out four trees with every ornament
 * kind, the guide, the rings, the hint arrows and a glitter burst showing, and the engine's own shader phase draws that
 * scene a slice a frame. What that cannot reach is drawn in the loading screen's last frame (warm_finish): every rung
 * of the graphics settings (the five presets and the steps Auto takes between them), each at one view and with the
 * four trees showing. A deterministic run (a test) renders none of it, as it has no shader phase.
 * ORN_WARM_SKIP=1 leaves warm_finish out (the control of tests/ornaments-hitch.mjs). */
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

void warm_finish(void) {
  if (finished) return;
  finished = true;
  finish_frame = cw_frame_index();
  const char *skip = getenv("ORN_WARM_SKIP");
  if (!skip) skip = cw_test_env("ORN_WARM_SKIP");
  if (!cw_is_deterministic_run() && !(skip && atoi(skip))) {
    busy = true;
    int w, h;
    cw_drawable_size(&w, &h);
    /* at the drawable's own size: a pass chain sized by the picture (bloom's levels) builds what a smaller one would not */
    uint32_t saved = cw_quality_saved();
    cw_quality q0 = cw_quality_get();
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
    for (int r = 0; r < (int)(sizeof RUNG / sizeof RUNG[0]); r++) {
      cw_quality_set(RUNG[r].q, false);
      if (RUNG[r].caps && !cw_quality_scope_push("warm", RUNG[r].cap)) continue;
      for (int trees = 4; trees >= 2; trees -= 2) {
        scene_layout(trees);
        scene_warm(true);
        { cw_node pr = cw_node_get(scene_level(), "Probe"); if (cw_node_valid(pr)) cw_reflection_probe_update(pr); } /* (its capture: a cube target of its own) */
        draw(w, h);
      }
      if (RUNG[r].caps) cw_quality_scope_pop();
    }
    if (saved) cw_quality_restore(saved);
    else cw_quality_set(q0, false); /* (Auto, when on, keeps choosing from the rung it was on) */
    busy = false;
  }
  scene_warm(false);
  scene_layout(GS.ph == PH_ATTRACT ? 2 : GS.trees);
}
