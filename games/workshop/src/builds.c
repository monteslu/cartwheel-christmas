/* What the GPU is asked to build, and when: every shader module, render pipeline and compute pipeline (WebGPU) and
 * every linked program (GL) the cart asks its host for is counted here, where the call is made (the cart links with
 * --wrap on those four functions, CMakeLists.txt), so the count holds three.c's material programs and their pipelines
 * (one per target format, sample count, cull and blend a program draws with), the engine's pass programs and the 2D
 * renderer's alike. Each costs milliseconds of CPU the frame it is made: all of them belong under the loading screen
 * (warm.c), and tests/workshop-hitch.mjs holds what play adds to none.
 *
 *   ws.builds        all of them so far
 *   ws.builds_late   those made with no loading screen up, after the first one came down
 *   ws.loading       a loading screen is up (the first, or a hill being built)
 *   ws.builds_log    the last of them, a line each: "<frame> <L|-> <kind> <what>" (L = under a loading screen)
 *   ws.programs3d    three.c's programs so far (cw_render3d_get_stats), cw.gpu.pass_builds the engine's passes'
 * A native build has no wraps: its count is those two counters, read each frame. */
#include "build_count.h"

#include <stdio.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include "cartwheel/scene.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/debug.h"

#include "cartwheel/render3d.h"

static int32_t d_builds, d_late, d_programs3d, d_loading = 1;
static char d_log[8192];
static int32_t g_live; /* the first loading screen has come down */

static void note(const char *kind, const char *what, int what_len) {
  d_builds++;
  bool loading = cw_loading_active() || !g_live;
  if (!loading) d_late++;
  char line[160];
  int n = snprintf(line, sizeof line, "%llu %c %s %.*s\n", (unsigned long long)cw_frame_index(), loading ? 'L' : '-', kind, what_len > 96 ? 96 : what_len, what);
  if (n <= 0) return;
  if (n >= (int)sizeof line) n = (int)sizeof line - 1;
  size_t have = strlen(d_log);
  if (have + (size_t)n + 1 > sizeof d_log) { /* the oldest lines go */
    size_t drop = have + (size_t)n + 1 - sizeof d_log;
    const char *nl = memchr(d_log + drop, '\n', have - drop);
    size_t from = nl ? (size_t)(nl - d_log) + 1 : have;
    memmove(d_log, d_log + from, have - from + 1);
    have -= from;
  }
  memcpy(d_log + have, line, (size_t)n + 1);
  if (!loading) cw_warn("workshop: built after loading: %s %.*s", kind, what_len > 96 ? 96 : what_len, what);
}

#ifdef WS_WRAP_BUILDS
/* the descriptors' first words (webgpu.h): { nextInChain, label { data, length }, ... }; a WGSL source hangs off a
 * shader module's chain as { { next, sType }, code { data, length } } */
typedef struct { const void *next; const char *label; size_t label_len; } desc_head;
typedef struct { const void *next; uint32_t stype; const char *code; size_t code_len; } wgsl_source;
void *__real_wgpuDeviceCreateShaderModule(void *dev, const void *desc);
void *__real_wgpuDeviceCreateRenderPipeline(void *dev, const void *desc);
void *__real_wgpuDeviceCreateComputePipeline(void *dev, const void *desc);
void __real_glLinkProgram(unsigned program);

static const char *label_of(const void *desc, int *len) {
  const desc_head *h = desc;
  if (h && h->label && h->label_len && h->label_len < 4096) { *len = (int)h->label_len; return h->label; }
  *len = 5;
  return "(3d)"; /* three.c names none of its own */
}
void *__wrap_wgpuDeviceCreateShaderModule(void *dev, const void *desc) {
  const desc_head *h = desc;
  const wgsl_source *w = h ? h->next : NULL;
  char what[96];
  int len;
  const char *label = label_of(desc, &len);
  /* a program with no label is told apart by its text: its size, and the parts of a material it carries */
  const char *c = w && w->code ? w->code : "";
  size_t n = w ? w->code_len : 0;
  if (n == (size_t)-1) n = strlen(c);
  bool z = n && c[n] == 0; /* (strstr needs the terminator: three.c's and the engine's texts have it) */
  int k = snprintf(what, sizeof what, "%.*s %u bytes%s%s%s%s%s", len > 40 ? 40 : len, label, (unsigned)n,
                   z && strstr(c, "@fragment") ? " fs" : "", z && strstr(c, "@vertex") ? " vs" : "",
                   z && strstr(c, "bindMatrix") ? " skin" : "", z && strstr(c, "instanceMatrix") ? " inst" : "", z && strstr(c, "morph") ? " morph" : "");
  note("module", what, k);
  return __real_wgpuDeviceCreateShaderModule(dev, desc);
}
void *__wrap_wgpuDeviceCreateRenderPipeline(void *dev, const void *desc) {
  int len;
  const char *label = label_of(desc, &len);
  note("pipeline", label, len);
  return __real_wgpuDeviceCreateRenderPipeline(dev, desc);
}
void *__wrap_wgpuDeviceCreateComputePipeline(void *dev, const void *desc) {
  int len;
  const char *label = label_of(desc, &len);
  note("compute", label, len);
  return __real_wgpuDeviceCreateComputePipeline(dev, desc);
}
void __wrap_glLinkProgram(unsigned program) {
  char what[32];
  int k = snprintf(what, sizeof what, "gl %u", program);
  note("program", what, k);
  __real_glLinkProgram(program);
}
#endif

/* all of them so far (warm.c ends a loading frame after a render that built something) */
int builds_total(void) { return d_builds; }

/* a loading screen goes up (cw_loading_begin): its frames are not play */
void builds_loading(void) { d_loading = 1; }

/* once a frame (render): the loading screen's first fall, and three.c's own count */
void builds_frame(void) {
  /* (the frame of the warm-up's last step still shows the loading screen: it is drawn at this frame's end) */
  if (!cw_loading_active() && cw_frame_index() != warm_frame()) g_live = 1, d_loading = 0;
  cw_render3d_stats st;
  cw_render3d_get_stats(cw_scene_app_tree(), &st);
#ifndef WS_WRAP_BUILDS
  static int last;
  int now = st.programs + cw_pipeline_pass_builds();
  for (; last < now; last++) note("program", "(counted)", 9);
#endif
  d_programs3d = st.programs;
}

void builds_init(void) {
  cw_debug_i32("ws.builds", &d_builds);
  cw_debug_i32("ws.live", &g_live);
  cw_debug_i32("ws.builds_late", &d_late);
  cw_debug_i32("ws.loading", &d_loading);
  cw_debug_i32("ws.programs3d", &d_programs3d);
  cw_debug_bytes("ws.builds_log", d_log, sizeof d_log);
}
