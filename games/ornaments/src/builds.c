/* What the GPU is asked to build, and when: every shader module, render pipeline and compute pipeline (WebGPU) and
 * every linked program (GL) the cart asks its host for is counted here, where the call is made (the cart links with
 * --wrap on those four functions, CMakeLists.txt), so the count holds three.c's material programs and their pipelines
 * (one per target format, sample count, cull and blend a program draws with), the engine's pass programs and the 2D
 * renderer's alike. Each costs milliseconds of CPU the frame it is made: all of them belong under the loading screen
 * (warm.c), and tests/ornaments-hitch.mjs holds what play adds to none.
 *
 *   orn.builds        all of them so far
 *   orn.builds_late   those made with no loading screen up, after the first one came down
 *   orn.loading       a loading screen is up (the first)
 *   orn.builds_log    the last of them, a line each: "<frame> <L|-> <kind> <what>" (L = under a loading screen)
 *   orn.programs3d    three.c's programs so far (cw_render3d_get_stats), cw.gpu.pass_builds the engine's passes'
 * A native build has no wraps: its count is those two counters, read each frame. */
#include "game.h"

#include "cartwheel/render3d.h"

static int32_t d_builds, d_late, d_programs3d, d_loading = 1;
static char d_log[65536]; /* (every build of a load fits: about 530 lines) */
static int32_t g_live; /* the first loading screen has come down */

static void note(const char *kind, const char *what, int what_len) {
  d_builds++;
  bool loading = cw_loading_active() || !g_live;
  if (!loading) d_late++;
  char line[512];
  int n = snprintf(line, sizeof line, "%llu %c %s %.*s q%d ph%d\n", (unsigned long long)cw_frame_index(), loading ? 'L' : '-', kind, what_len > 400 ? 400 : what_len, what, (int)cw_quality_get(), GS.ph);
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
  if (!loading) cw_warn("ornaments: built after loading: %s %.*s", kind, what_len > 96 ? 96 : what_len, what);
}

#ifdef ORN_WRAP_BUILDS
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
enum { MODS = 1024 };
static struct { uintptr_t h; char what[160]; } mods[MODS];
static const char *mod_what(uint32_t h) {
  for (int i = 0; i < MODS; i++)
    if (mods[i].h == h && h) return mods[i].what;
  return "?";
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
  void *m = __real_wgpuDeviceCreateShaderModule(dev, desc);
  /* kept by its handle, so a pipeline names the program it draws with */
  static int nm;
  if (nm < MODS) {
    static const char *W[] = { "map", "normal", "emissive", "envMap", "fog", "clearcoat", "sheen", "color", "alpha", "shadow", "opacity", "lights", "position", "uv" };
    int o = snprintf(mods[nm].what, sizeof mods[nm].what, "%.*s", k, what);
    for (int i = 0; z && i < (int)(sizeof W / sizeof W[0]) && o < (int)sizeof mods[nm].what - 12; i++)
      if (strstr(c, W[i])) o += snprintf(mods[nm].what + o, sizeof mods[nm].what - (size_t)o, " %s", W[i]);
    mods[nm].h = (uintptr_t)m, nm++;
  }
  return m;
}
/* what a render pipeline is for, read from its descriptor (webgpu.h, 32-bit: the multisample count at 80, the depth
 * state at 72, the fragment state at 92 with its target count at 24 and targets at 28, a target's format at 4, the cull
 * mode at 64, the vertex module at 20): the samples, the colour and depth formats, the cull, which program */
static void pipe_what(const void *desc, char *out, int cap) {
  const uint8_t *d = desc;
  uint32_t samples, cull, vmod, ds, frag, fmt = 0, dfmt = 0, nt = 0;
  memcpy(&samples, d + 80, 4), memcpy(&cull, d + 64, 4), memcpy(&vmod, d + 20, 4), memcpy(&ds, d + 72, 4), memcpy(&frag, d + 92, 4);
  if (ds) memcpy(&dfmt, (const uint8_t *)(uintptr_t)ds + 4, 4);
  if (frag) {
    const uint8_t *fr = (const uint8_t *)(uintptr_t)frag;
    uint32_t tg;
    memcpy(&nt, fr + 24, 4), memcpy(&tg, fr + 28, 4);
    if (nt && tg) memcpy(&fmt, (const uint8_t *)(uintptr_t)tg + 4, 4);
  }
  uint32_t fmod = 0, blend = 0;
  if (frag) {
    memcpy(&fmod, (const uint8_t *)(uintptr_t)frag + 4, 4);
    uint32_t tg;
    memcpy(&tg, (const uint8_t *)(uintptr_t)frag + 28, 4);
    if (nt && tg) memcpy(&blend, (const uint8_t *)(uintptr_t)tg + 8, 4);
  }
  /* the vertex buffers (count at 40, layouts at 44: 24 bytes each, the step mode at 4, the stride at 8, the attribute
   * count at 16), the depth state's write, compare and bias (8, 12, 56), the topology (52), the front face (60) and the
   * pipeline layout (12): what tells two pipelines of one program apart */
  uint32_t nb, bufs, topo, dw = 0, dc = 0;
  memcpy(&nb, d + 40, 4), memcpy(&bufs, d + 44, 4), memcpy(&topo, d + 52, 4);
  if (ds) memcpy(&dw, (const uint8_t *)(uintptr_t)ds + 8, 4), memcpy(&dc, (const uint8_t *)(uintptr_t)ds + 12, 4);
  char vb[128];
  uint32_t ff, lay, bias = 0;
  memcpy(&ff, d + 60, 4), memcpy(&lay, d + 12, 4);
  if (ds) memcpy(&bias, (const uint8_t *)(uintptr_t)ds + 56, 4);
  int o = snprintf(vb, sizeof vb, "t%u f%u L%x db%d dw%u dc%u vb%u", topo, ff, lay, (int)bias, dw, dc, nb);
  for (uint32_t i = 0; i < nb && i < 6 && bufs && o < (int)sizeof vb - 16; i++) {
    const uint8_t *l = (const uint8_t *)(uintptr_t)bufs + 24 * i;
    uint32_t sm, st, na;
    memcpy(&sm, l + 4, 4), memcpy(&st, l + 8, 4), memcpy(&na, l + 16, 4);
    o += snprintf(vb + o, sizeof vb - (size_t)o, " %s%u/%u", sm == 2 ? "i" : "v", st, na);
  }
  snprintf(out, (size_t)cap, "s%u c%u fmt%u n%u d%u b%d %s vm[%s] fm[%s]", samples, cull, fmt, nt, dfmt, blend != 0, vb, mod_what(vmod), mod_what(fmod));
}
void *__wrap_wgpuDeviceCreateRenderPipeline(void *dev, const void *desc) {
  int len;
  const char *label = label_of(desc, &len);
  char what[400];
  if (len == 5 && !memcmp(label, "(3d)", 4)) {
    pipe_what(desc, what, sizeof what);
    label = what, len = (int)strlen(what);
  }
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
#ifndef ORN_WRAP_BUILDS
  static int last;
  int now = st.programs + cw_pipeline_pass_builds();
  for (; last < now; last++) note("program", "(counted)", 9);
#endif
  d_programs3d = st.programs;
}

void builds_init(void) {
  cw_debug_i32("orn.builds", &d_builds);
  cw_debug_i32("orn.live", &g_live);
  cw_debug_i32("orn.builds_late", &d_late);
  cw_debug_i32("orn.loading", &d_loading);
  cw_debug_i32("orn.programs3d", &d_programs3d);
  cw_debug_bytes("orn.builds_log", d_log, sizeof d_log);
}
