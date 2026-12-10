/* snowball: the HUD. Pictures first (stars, snowballs, gifts, a target ring over the snowman you will hit), few short
 * words, the engine's button prompts for every button (the glyph of the pad each player holds), the seats' own
 * colours. Nothing flashes: banners swell in and fade out. */
#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/math.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/profile.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "cartwheel/scene_file.h"
#include "world.h"

#define PI_F 3.14159265f
#define MAXPOP 24

static cw_font F_UI, F_BOLD, F_TITLE;
#define AUDIT_BYTES 16384
static char audit_json[AUDIT_BYTES]; /* the contrast audit (below, by text()) */

typedef struct popup { bool live; float x, z, age; int who, kind, value; } popup;
enum { POP_STARS, POP_GIFT, POP_SHIELD, POP_DODGE };
static struct {
  popup pop[MAXPOP];
  int pop_i;
  float banner_t;     /* the storm banner's age (s), -1 none */
  int go_t;           /* ticks since GO */
  int throws[MAXP], slides[MAXP];
  float time;
  int32_t view_size[MAXP], view_out[MAXP], view_box[MAXP * 4], view_pond[4], ready_panel[4];
  int32_t seat_box[MAXP * 4], menu_box[12];
  int32_t cue_throw[MAXP], cue_ready[MAXP], cue_target[MAXP * 2], cue_marker[MAXP * 2], awards_shown, ready_shown;
} H;

cw_font hud_font_ui(void) { return F_UI; }

void hud_init(void) {
  const cw_font_desc fd = { .mode = CW_FONT_SDF, .sdf_padding = 10 };
  F_UI = cw_font_load("fonts/Fredoka-SemiBold.ttf", &fd);
  F_BOLD = cw_font_load("fonts/Fredoka-Bold.ttf", &fd);
  F_TITLE = cw_font_load("fonts/TitanOne-Regular.ttf", &fd);
  if (!F_UI.id || !F_BOLD.id || !F_TITLE.id) CW_FATAL("snowball: a font did not load");
  cw_prompt_set_font(F_BOLD);
}

/* the three fonts' printable glyphs, a glyph at a time in the order one go bakes them (the same atlas), as many a call as
 * fit in budget_ms: true once all are baked; *done and *total count the glyphs, for the loading bar */
bool hud_warmup_step(double budget_ms, int *done, int *total) {
  enum { FIRST = 32, LAST = 126, PER = LAST - FIRST + 1, ALL = HUD_WARM_GLYPHS };
  _Static_assert(ALL == 3 * PER, "three fonts of printable ASCII");
  static int next;
  const cw_font fonts[3] = { F_UI, F_BOLD, F_TITLE };
  uint64_t t0 = cw_profile_now_ns();
  while (next < ALL) {
    int c = FIRST + next % PER;
    cw_font_preload_range(fonts[next / PER], c, c);
    next++;
    if ((double)(cw_profile_now_ns() - t0) / 1e6 >= budget_ms) break;
  }
  *done = next, *total = ALL;
  return next >= ALL;
}

void hud_debug_fields(void) {
  /* what the screen tells a newcomer (the newcomer gate reads only these): per seat, the throw prompt and the ready
   * prompt are up (0/1), where the target ring is (canvas x, y; -1 none) and where the seat's own marker is */
  cw_debug_field("cue.throw", H.cue_throw, CW_DBG_I32, MAXP);
  cw_debug_field("cue.ready", H.cue_ready, CW_DBG_I32, MAXP);
  cw_debug_field("cue.target", H.cue_target, CW_DBG_I32, MAXP * 2);
  cw_debug_field("cue.marker", H.cue_marker, CW_DBG_I32, MAXP * 2);
  /* each snowman's height on the screen (feet to hat, pixels of a 1080-line frame) and whether it is out of the frame
   * (its chip at the screen's edge is up): the framing check reads these */
  cw_debug_field("view.size", H.view_size, CW_DBG_I32, MAXP);
  cw_debug_field("view.out", H.view_out, CW_DBG_I32, MAXP);
  cw_debug_field("view.box", H.view_box, CW_DBG_I32, MAXP * 4); /* each snowman's box on the screen: x0, y0, x1, y1 */
  cw_debug_field("view.pond", H.view_pond, CW_DBG_I32, 4);     /* the frozen pond's box on the screen */
  cw_debug_field("ready.panel", H.ready_panel, CW_DBG_I32, 4);  /* the ready card's how-to panel: x, y, w, h */
  cw_debug_i32("hud.awards_shown", &H.awards_shown);
  cw_debug_i32("hud.ready_shown", &H.ready_shown);
  cw_debug_bytes("hud.contrast", audit_json, AUDIT_BYTES);
  /* the join screen's seat boxes (the shell draws their words: the contrast gate reads them from the frame) */
  cw_debug_field("menu.seat_box", H.seat_box, CW_DBG_I32, MAXP * 4);
  cw_debug_field("menu.box", H.menu_box, CW_DBG_I32, 12); /* the title's list, the foot's hint line, the title's subtitle (-1 off) */
}

void hud_reset(void) {
  memset(H.pop, 0, sizeof H.pop);
  H.banner_t = -1;
  H.go_t = -1;
  memset(H.throws, 0, sizeof H.throws);
  memset(H.slides, 0, sizeof H.slides);
}

static void add_pop(int kind, int who, int value, float x, float z) {
  /* a quick second score for the same snowman joins the first (+1 becomes +2) instead of stacking another */
  for (int k = 0; k < MAXPOP; k++) {
    popup *q = &H.pop[k];
    if (q->live && q->kind == kind && q->who == who && q->age < 0.9f && (kind == POP_STARS || kind == POP_DODGE)) {
      q->value += value;
      q->age = fminf(q->age, 0.12f);
      q->x = x, q->z = z;
      return;
    }
  }
  popup *p = &H.pop[H.pop_i++ % MAXPOP];
  *p = (popup){ true, x, z, 0, who, kind, value };
}

void hud_events(const sim *s) {
  for (int e = 0; e < s->ev_n; e++) {
    const sb_event *v = &s->ev[e];
    switch (v->kind) {
    case EV_HIT: {
      add_pop(POP_STARS, v->b, v->c, v->x, v->z);
      break;
    }
    case EV_FLOP: add_pop(POP_STARS, v->b, 1, v->x + 0.3f, v->z); break;
    case EV_STAR_PICK: add_pop(POP_STARS, v->a, v->b, v->x, v->z); break;
    case EV_GIFT_OPEN: add_pop(POP_GIFT, v->a, v->b, v->x, v->z); break;
    case EV_SHIELD: add_pop(POP_SHIELD, v->a, 0, v->x, v->z); break;
    case EV_DODGE: add_pop(POP_DODGE, v->a, 0, v->x, v->z); break;
    case EV_STORM: H.banner_t = 0; break;
    case EV_GO: H.go_t = 0; break;
    case EV_THROW: if (v->a < MAXP) H.throws[v->a]++; break;
    case EV_SLIDE: if (v->a < MAXP) H.slides[v->a]++; break;
    }
  }
  if (H.go_t >= 0) H.go_t++;
}

/* ── keyboard players read the pad's glyphs (the host maps the keyboard to pad 0) ── */
void hud_prompt_pad(void) {
  static bool as_pad[CW_INPUT_MAX_PLAYERS];
  for (int p = 0; p < CW_INPUT_MAX_PLAYERS; p++) {
    if (as_pad[p] && cw_prompt_device_of(p) == CW_PROMPT_PAD) cw_prompt_force_device(p, CW_PROMPT_NONE);
    as_pad[p] = false;
    cw_prompt_device d = cw_prompt_device_of(p);
    if (d == CW_PROMPT_KEYBOARD || d == CW_PROMPT_MOUSE) cw_prompt_force_device(p, CW_PROMPT_PAD), as_pad[p] = true;
  }
}

bool hud_hidden(void) {
  const char *v = cw_test_env("SNOWBALL_NO_HUD");
  if (v && *v && strcmp(v, "0") != 0) return true;
  if (cw_frame_index() < 1) return false;
  v = cw_test_env("SNOWBALL_COVER");
  return v && *v && strcmp(v, "0") != 0;
}

/* art staging (SNOWBALL_COVER): the camera at eye looking at a target, set before the nodes run */
static struct { char text[160]; t3_vec3 eye, at; float fov; } COVER;
static void cover_pre_render(cw_tree *t, double dt, void *user) {
  (void)dt, (void)user;
  if (cw_frame_index() < 1) return;
  const char *v = cw_test_env("SNOWBALL_COVER");
  if (!v || !*v || strcmp(v, "0") == 0) return;
  if (strncmp(v, COVER.text, sizeof COVER.text) != 0) {
    float f[7] = { 0 };
    int n = sscanf(v, "%f,%f,%f,%f,%f,%f,%f", &f[0], &f[1], &f[2], &f[3], &f[4], &f[5], &f[6]);
    if (n < 6) CW_FATAL("SNOWBALL_COVER: want ex,ey,ez,tx,ty,tz[,fov], got \"%s\"", v);
    snprintf(COVER.text, sizeof COVER.text, "%s", v);
    COVER.eye = (t3_vec3){ f[0], f[1], f[2] }, COVER.at = (t3_vec3){ f[3], f[4], f[5] }, COVER.fov = n > 6 ? f[6] : 0;
  }
  cw_node cam = cw_render3d_camera(t);
  if (!cw_node_valid(cam)) return;
  cw_node3d_set_position(cam, COVER.eye);
  cw_node3d_look_at(cam, COVER.at, (t3_vec3){ 0, 1, 0 });
  if (COVER.fov > 0) cw_node_set(cam, "fov", cw_val_float(COVER.fov));
}
void hud_cover_hook(void) {
  static bool hooked;
  if (hooked || !cw_scene_app_tree()) return;
  cw_tree_add_hook(cw_scene_app_tree(), 2, -1000, cover_pre_render, NULL);
  hooked = true;
}

/* ── drawing helpers ── */

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static cw_color seat_col(int i, float a) { cw_color c = cw_hex(SEAT_HEX[i]); c.a = a; return c; }
static cw_color darker(cw_color c, float k) { return rgba(c.r * k, c.g * k, c.b * k, c.a); }
static const cw_color INK = { 0.06f, 0.16f, 0.36f, 1 };
/* a seat's chips and tags (words on the seat's colour): red and blue a shade deeper under white words, green and gold
 * (green a shade lighter) under the deep blue ink; every one 5:1 or better, no outline needed (tests/snowball-contrast.mjs) */
static cw_color chip_col(int i, float a) {
  static const uint32_t CHIP[MAXP] = { 0xc62a20ff, 0x2360d8ff, 0x44cc5cff, 0xf7c21cff };
  cw_color c = cw_hex(CHIP[i]);
  c.a = a;
  return c;
}
static cw_color chip_ink(int i, float a) { return i < 2 ? rgba(1, 1, 1, a) : rgba(INK.r, INK.g, INK.b, a); }
/* panels that hold button prompts are deep blue with white words (a prompt's words carry a dark outline) */
static const cw_color NAVY = { 0.05f, 0.15f, 0.4f, 0.92f };
static const cw_color WHITE = { 1, 1, 1, 1 };

/* the text audit behind the contrast gate (tests/snowball-contrast.mjs): every HUD text drawn this frame, its box as a
 * share of the canvas, its colour, its outline (colour and width as a share of its size), its size at 1080 lines and
 * its first words, as JSON in the debug field hud.contrast (rewritten at the end of each HUD pass, so a screenshot and
 * a read of the field without a step between them describe the same frame). Render side only. */
typedef struct audit_rec { float x0, y0, x1, y1, px; cw_color c, o; float ow; char t[40]; bool covered; } audit_rec;
#define AUDIT_MAX 160
static audit_rec audit_recs[AUDIT_MAX];
static int audit_n;
static cw_vec2 audit_cs;
void hud_audit_begin(cw_vec2 cs) {
  audit_cs = cs, audit_n = 0;
  /* the menus' boxes are set again by the backdrop when a menu shows this frame */
  for (int i = 0; i < MAXP * 4; i++) H.seat_box[i] = -1;
  for (int i = 0; i < 12; i++) H.menu_box[i] = -1;
}
/* a solid panel drawn over the HUD (a ribbon): the texts drawn before it under it are covered, not judged */
static void audit_cover(cw_rect r) {
  for (int i = 0; i < audit_n; i++) {
    audit_rec *e = &audit_recs[i];
    if (e->x0 * audit_cs.x < r.x + r.w && r.x < e->x1 * audit_cs.x && e->y0 * audit_cs.y < r.y + r.h && r.y < e->y1 * audit_cs.y) e->covered = true;
  }
}
void hud_audit_end(void) {
  static char b[AUDIT_BYTES];
  int len = snprintf(b, AUDIT_BYTES, "{\"texts\":[");
  for (int i = 0; i < audit_n && len < AUDIT_BYTES - 400; i++) {
    const audit_rec *e = &audit_recs[i];
    len += snprintf(b + len, AUDIT_BYTES - len,
                    "%s{\"box\":[%.4f,%.4f,%.4f,%.4f],\"px\":%.1f,\"c\":[%.3f,%.3f,%.3f,%.3f],\"o\":[%.3f,%.3f,%.3f,%.3f],\"ow\":%.3f,\"t\":\"%s\",\"at\":\"hud.c\"%s}",
                    i ? "," : "", e->x0, e->y0, e->x1, e->y1, e->px, e->c.r, e->c.g, e->c.b, e->c.a, e->o.r, e->o.g, e->o.b, e->o.a, e->ow, e->t,
                    e->covered ? ",\"covered\":true" : "");
  }
  snprintf(b + len, AUDIT_BYTES - len, "]}");
  memcpy(audit_json, b, AUDIT_BYTES);
}
static void audit(const char *s, float x, float y, float w, float h, float size, cw_color c, cw_color o, float ow) {
  if (audit_cs.x <= 0 || audit_n >= AUDIT_MAX) return;
  audit_rec *e = &audit_recs[audit_n++];
  int k = 0;
  for (const char *p = s; *p && k < 36; p++) if ((unsigned char)*p >= 32 && *p != '"' && *p != '\\') e->t[k++] = *p;
  e->t[k] = 0;
  e->x0 = x / audit_cs.x, e->y0 = y / audit_cs.y, e->x1 = (x + w) / audit_cs.x, e->y1 = (y + h) / audit_cs.y;
  e->px = size * 1080.0f / audit_cs.y, e->c = c, e->o = o, e->ow = size > 0 ? ow / size : 0, e->covered = false;
}

/* test switch (the contrast gate's control): every HUD word in pale cream with no outline, unreadable on snow and on
 * the light panels alike */
static bool low_contrast(void) {
  static int v = -1;
  if (v < 0) { const char *e = cw_test_env("SNOWBALL_LOW_CONTRAST"); if (e) v = *e && strcmp(e, "0") != 0; }
  return v > 0;
}
static cw_text_metrics text(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al, float outline) {
  if (low_contrast()) c = rgba(0.93f, 0.9f, 0.82f, c.a), outline = 0;
  cw_text_style st = { .size = size, .color = c, .align = al, .own_backdrop = outline > 0, .outline_width = outline,
                       .outline_color = rgba(0.04f, 0.1f, 0.26f, c.a * 0.9f) };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  st.align = CW_ALIGN_LEFT;
  audit(s, x + ox, y, m.width, m.height, size, c, outline > 0 ? st.outline_color : rgba(0, 0, 0, 0), outline);
  return cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
}
/* a prompt line (the engine draws its words with a dark outline of its own; noted without it, so the words are judged
 * against what they sit on) */
static cw_vec2 audited_prompt(cw_font f, const char *s, int seat, cw_vec2 p, float size, cw_color c, cw_text_align al) {
  cw_vec2 sz = cw_prompt_text_size(f, s, seat, size);
  float ox = al == CW_ALIGN_CENTER ? -sz.x * 0.5f : al == CW_ALIGN_RIGHT ? -sz.x : 0;
  audit(s, p.x + ox, p.y, sz.x, sz.y, size, c, rgba(0, 0, 0, 0), 0);
  return cw_prompt_text(f, s, seat, p, size, c, al);
}
#define cw_prompt_text audited_prompt

static void panel(cw_rect r, float rad, cw_color fill, cw_color edge, float a) {
  cw_r2d_round_rect(cw_rect_make(r.x + 4, r.y + 7, r.w, r.h), rad, 10, rgba(0.05f, 0.12f, 0.3f, 0.25f * a));
  cw_r2d_round_rect(r, rad, 10, fill);
  if (edge.a > 0) cw_r2d_round_rect_lines(r, rad, 4, 10, edge);
}

void hud_star(float x, float y, float r, cw_color fill, float rot) {
  cw_vec2 p[10];
  for (int i = 0; i < 10; i++) {
    float a = -PI_F * 0.5f + rot + (float)i / 10 * 2 * PI_F, rr = i & 1 ? r * 0.45f : r;
    p[i] = cw_v2(x + cosf(a) * rr, y + sinf(a) * rr);
  }
  cw_r2d_fan(cw_v2(x, y), p, 10, true, fill);
  cw_r2d_polygon_lines(p, 10, r * 0.12f, darker(fill, 0.6f));
  cw_r2d_circle(cw_v2(x - r * 0.15f, y - r * 0.2f), r * 0.16f, 10, rgba(1, 1, 1, 0.55f * fill.a));
}

static void snowball_icon(float x, float y, float r, float a, bool full) {
  if (!full) {
    cw_r2d_circle_lines(cw_v2(x, y), r, r * 0.22f, 16, rgba(1, 1, 1, 0.45f * a));
    return;
  }
  cw_r2d_circle(cw_v2(x + r * 0.12f, y + r * 0.16f), r * 1.05f, 18, rgba(0.1f, 0.2f, 0.45f, 0.35f * a));
  cw_r2d_circle(cw_v2(x, y), r, 18, rgba(0.98f, 0.99f, 1, a));
  cw_r2d_circle(cw_v2(x + r * 0.25f, y + r * 0.25f), r * 0.55f, 14, rgba(0.78f, 0.86f, 1, 0.7f * a));
  cw_r2d_circle(cw_v2(x - r * 0.3f, y - r * 0.32f), r * 0.28f, 10, rgba(1, 1, 1, a));
}

static void gift_icon(float x, float y, float s, int kind, float a) {
  static const uint32_t PAPER[5] = { 0xd4262bff, 0x2a6fd6ff, 0x2f9e3fff, 0xa23ab0ff, 0xf29b17ff };
  static const uint32_t RIBBON[5] = { 0xffd34aff, 0xffffffff, 0xe83a2eff, 0xffd34aff, 0x2f7fe8ff };
  cw_color p = cw_hex(PAPER[kind % 5]), r = cw_hex(RIBBON[kind % 5]);
  p.a = r.a = a;
  cw_r2d_round_rect(cw_rect_make(x - s, y - s * 0.75f, s * 2, s * 1.75f), s * 0.2f, 6, p);
  cw_r2d_rect(cw_rect_make(x - s * 0.16f, y - s * 0.75f, s * 0.32f, s * 1.75f), r);
  cw_r2d_rect(cw_rect_make(x - s, y - s * 0.05f, s * 2, s * 0.3f), r);
  cw_r2d_circle_lines(cw_v2(x - s * 0.35f, y - s * 0.95f), s * 0.3f, s * 0.14f, 12, r);
  cw_r2d_circle_lines(cw_v2(x + s * 0.35f, y - s * 0.95f), s * 0.3f, s * 0.14f, 12, r);
}

/* what each gift does, as a picture: three balls in a fan, one huge ball, boots with speed lines, an ice ring, a stream */
static void gift_effect_icon(float x, float y, float s, int kind, float a) {
  cw_color ice = rgba(0.55f, 0.85f, 1, a);
  switch (kind) {
  case GIFT_TRIPLE:
    for (int k = -1; k <= 1; k++) snowball_icon(x + (float)k * s * 0.75f, y - (k == 0 ? s * 0.35f : 0), s * 0.38f, a, true);
    break;
  case GIFT_GIANT: snowball_icon(x, y, s * 0.95f, a, true); break;
  case GIFT_BOOTS: { /* a red winter boot with a white fur cuff and a dark sole, speed lines behind */
    cw_color red = rgba(0.88f, 0.16f, 0.12f, a);
    cw_r2d_round_rect(cw_rect_make(x - s * 0.4f, y - s * 0.6f, s * 0.7f, s * 1.1f), s * 0.2f, 6, red);
    cw_r2d_round_rect(cw_rect_make(x - s * 0.4f, y + s * 0.05f, s * 1.25f, s * 0.55f), s * 0.27f, 8, red);
    cw_r2d_round_rect(cw_rect_make(x - s * 0.45f, y + s * 0.5f, s * 1.32f, s * 0.2f), s * 0.1f, 4, rgba(0.15f, 0.1f, 0.12f, a));
    cw_r2d_round_rect(cw_rect_make(x - s * 0.52f, y - s * 0.85f, s * 0.94f, s * 0.36f), s * 0.18f, 6, rgba(1, 1, 1, a));
    for (int k = 0; k < 3; k++) cw_r2d_line(cw_v2(x - s * 1.25f, y - s * 0.5f + (float)k * s * 0.4f), cw_v2(x - s * 0.55f, y - s * 0.5f + (float)k * s * 0.4f), s * 0.12f, rgba(1, 1, 1, 0.8f * a));
    break;
  }
  case GIFT_SHIELD:
    cw_r2d_circle_lines(cw_v2(x, y), s * 0.85f, s * 0.22f, 24, ice);
    for (int k = 0; k < 6; k++) {
      float an = (float)k / 6 * 2 * PI_F;
      cw_r2d_circle(cw_v2(x + cosf(an) * s * 0.85f, y + sinf(an) * s * 0.85f), s * 0.16f, 8, rgba(1, 1, 1, a));
    }
    break;
  default:
    for (int k = 0; k < 4; k++) snowball_icon(x - s * 0.9f + (float)k * s * 0.6f, y + sinf((float)k) * s * 0.15f, s * 0.26f + (float)k * 0.04f * s, a, true);
    break;
  }
}

/* test switch (the newcomer gate's control): no cues at all, the ready bubble, the throw bubble and the target ring hidden */
static bool no_cues(void) {
  const char *v = cw_test_env("SNOWBALL_NO_CUES");
  return v && *v && strcmp(v, "0") != 0;
}

static bool head_xy(int who, cw_vec2 cs, cw_vec2 *out) { return world_head_on_screen(who, cs, out); }

/* a prompt line ("{throw} throw") centred at (x, y) */
static void prompt(const char *s, int seat, float x, float y, float size, cw_color c) {
  cw_prompt_text(F_BOLD, s, seat, cw_v2(x, y), size, c, CW_ALIGN_CENTER);
}

/* ── the round ── */

static void player_cards(cw_vec2 cs, float a) {
  const sim *s = &G.S;
  float W = cs.x, u = cs.y / 1080.0f;
  float cw = 300 * u, ch = 92 * u, gap = 18 * u, y = cs.y - 20 * u - ch;
  for (int i = 0; i < s->players; i++) {
    float x = i < 2 ? 22 * u + (float)i * (cw + gap) : W - 22 * u - (float)(4 - i) * (cw + gap) + gap;
    if (s->players == 3 && i == 2) x = W - 22 * u - cw;
    cw_rect r = cw_rect_make(x, y, cw, ch);
    cw_color c = seat_col(i, a);
    panel(r, 22 * u, rgba(1, 1, 1, 0.9f * a), c, a);
    cw_r2d_round_rect(cw_rect_make(x, y, 82 * u, ch), 22 * u, 10, chip_col(i, a));
    cw_r2d_rect(cw_rect_make(x + 60 * u, y, 22 * u, ch), chip_col(i, a));
    /* the seat's tag: P1.. for a person, a little computer for a computer snowman */
    char tag[8];
    snprintf(tag, sizeof tag, G.cpu[i] >= 0 ? "CPU" : "P%d", i + 1);
    text(F_TITLE, tag, x + 41 * u, y + (G.cpu[i] >= 0 ? 28 : 18) * u, (G.cpu[i] >= 0 ? 28 : 46) * u, chip_ink(i, a), CW_ALIGN_CENTER, 0);
    hud_star(x + 122 * u, y + ch * 0.5f, 30 * u, rgba(1, 0.78f, 0.12f, a), 0);
    char n[16];
    snprintf(n, sizeof n, "%d", s->p[i].stars);
    text(F_TITLE, n, x + 164 * u, y + 14 * u, 56 * u, INK, CW_ALIGN_LEFT, 0);
    if (s->leader == i) { /* the crown */
      float cx = x + cw - 40 * u, cy = y + 30 * u, k = 22 * u;
      cw_vec2 pts[7] = { cw_v2(cx - k, cy + k * 0.6f), cw_v2(cx - k, cy - k * 0.5f), cw_v2(cx - k * 0.5f, cy), cw_v2(cx, cy - k * 0.8f), cw_v2(cx + k * 0.5f, cy),
                         cw_v2(cx + k, cy - k * 0.5f), cw_v2(cx + k, cy + k * 0.6f) };
      cw_r2d_polygon(pts, 7, rgba(1, 0.78f, 0.12f, a));
      cw_r2d_polygon_lines(pts, 7, 3 * u, rgba(0.6f, 0.38f, 0.02f, a));
    }
    if (s->p[i].gift >= 0) gift_effect_icon(x + cw - 44 * u, y + ch * 0.66f, 21 * u, s->p[i].gift, a);
  }
}

static void timer(cw_vec2 cs, float a) {
  const sim *s = &G.S;
  float u = cs.y / 1080.0f, W = cs.x;
  int secs = (s->clock + TICK_HZ - 1) / TICK_HZ;
  char t[16];
  snprintf(t, sizeof t, "%d:%02d", secs / 60, secs % 60);
  cw_rect r = cw_rect_make(W * 0.5f - 110 * u, cs.y - 116 * u, 220 * u, 96 * u);
  bool low = s->state == ST_PLAY && secs <= 10;
  panel(r, 26 * u, low ? rgba(1, 0.92f, 0.75f, 0.95f * a) : rgba(1, 1, 1, 0.9f * a), s->storm ? rgba(0.4f, 0.65f, 1, a) : rgba(0, 0, 0, 0), a);
  text(F_TITLE, t, W * 0.5f, cs.y - 110 * u, 64 * u, low ? rgba(0.8f, 0.2f, 0.05f, a) : INK, CW_ALIGN_CENTER, 0);
}

/* labels never pile up: each new box moves (up for tags, down for bubbles) until it overlaps none placed before it */
static cw_rect placed[32];
static int nplaced;
static float place_box(cw_rect r, float dir, float gap) {
  float y0 = r.y;
  for (int it = 0; it < 12; it++) {
    bool hit = false;
    for (int k = 0; k < nplaced; k++) {
      cw_rect q = placed[k];
      if (r.x < q.x + q.w && q.x < r.x + r.w && r.y < q.y + q.h && q.y < r.y + r.h) {
        r.y = dir < 0 ? q.y - r.h - gap : q.y + q.h + gap;
        hit = true;
      }
    }
    if (!hit) break;
  }
  if (nplaced < 32) placed[nplaced++] = r;
  return r.y - y0;
}

/* a snowman the camera does not show (the snowmen are far apart): a round chip in its colour at the screen's edge with
 * its tag, pointing toward it, so nobody loses their snowman */
static void snowman_chips(cw_vec2 cs) {
  const sim *s = &G.S;
  float u = cs.y / 1080.0f, mx = 80 * u, top = 80 * u, bot = cs.y - 200 * u;
  for (int i = 0; i < MAXP; i++) H.view_size[i] = 0, H.view_out[i] = 0;
  for (int i = 0; i < MAXP * 4; i++) H.view_box[i] = -1;
  { /* the pond's box: its four extremes on the screen */
    cw_vec2 q[4];
    world_point_on_screen((t3_vec3){ -POND_RX, 0, 0 }, cs, &q[0]), world_point_on_screen((t3_vec3){ POND_RX, 0, 0 }, cs, &q[1]);
    world_point_on_screen((t3_vec3){ 0, 0, -POND_RZ }, cs, &q[2]), world_point_on_screen((t3_vec3){ 0, 0, POND_RZ }, cs, &q[3]);
    H.view_pond[0] = (int32_t)q[0].x, H.view_pond[1] = (int32_t)q[2].y, H.view_pond[2] = (int32_t)q[1].x, H.view_pond[3] = (int32_t)q[3].y;
  }
  for (int i = 0; i < s->players; i++) {
    cw_vec2 f, t;
    if (!world_snowman_screen(i, cs, &f, &t)) continue;
    H.view_size[i] = (int32_t)((f.y - t.y) / u);
    { float hw = (f.y - t.y) * 0.32f; /* about the body's half width, the arms in */
      H.view_box[i * 4] = (int32_t)(f.x - hw), H.view_box[i * 4 + 1] = (int32_t)t.y, H.view_box[i * 4 + 2] = (int32_t)(f.x + hw), H.view_box[i * 4 + 3] = (int32_t)f.y; }
    bool seen = t.y > -10 * u && f.y < cs.y - 110 * u && f.x > 30 * u && f.x < cs.x - 30 * u;
    if (seen) continue;
    H.view_out[i] = 1;
    cw_vec2 p = cw_v2(f.x, (f.y + t.y) * 0.5f);
    cw_vec2 c = cw_v2(cw_clampf(p.x, mx, cs.x - mx), cw_clampf(p.y, top, bot));
    float dx = p.x - c.x, dy = p.y - c.y, l = sqrtf(dx * dx + dy * dy);
    if (l < 1) dx = 0, dy = 1, l = 1;
    dx /= l, dy /= l;
    float r = 40 * u, pulse = 1 + 0.05f * sinf(H.time * 3 + (float)i);
    cw_color col = seat_col(i, 1);
    cw_vec2 tip = cw_v2(c.x + dx * r * 1.7f, c.y + dy * r * 1.7f);
    cw_vec2 tri[3] = { tip, cw_v2(c.x - dy * r * 0.62f + dx * r * 0.7f, c.y + dx * r * 0.62f + dy * r * 0.7f), cw_v2(c.x + dy * r * 0.62f + dx * r * 0.7f, c.y - dx * r * 0.62f + dy * r * 0.7f) };
    cw_r2d_polygon(tri, 3, col);
    cw_r2d_circle(cw_v2(c.x + 3 * u, c.y + 5 * u), r * pulse, 28, rgba(0.05f, 0.12f, 0.3f, 0.3f));
    cw_r2d_circle(c, r * pulse, 28, rgba(1, 1, 1, 0.97f));
    cw_r2d_circle(c, r * pulse - 6 * u, 28, chip_col(i, 1));
    char tag[8];
    snprintf(tag, sizeof tag, G.cpu[i] >= 0 ? "CPU" : "P%d", i + 1);
    text(F_TITLE, tag, c.x, c.y - (G.cpu[i] >= 0 ? 14 : 18) * u, (G.cpu[i] >= 0 ? 24 : 32) * u, chip_ink(i, 1), CW_ALIGN_CENTER, 0);
  }
}

static void markers(cw_vec2 cs) {
  const sim *s = &G.S;
  float u = cs.y / 1080.0f;
  for (int i = 0; i < MAXP; i++) H.cue_marker[i * 2] = H.cue_marker[i * 2 + 1] = -1, H.cue_target[i * 2] = H.cue_target[i * 2 + 1] = -1, H.cue_throw[i] = 0;
  /* the tags first: the nearest snowman (lowest on the screen) keeps its place, the others step up over it, each with
   * a thin stem down to its own snowman; eased, so a tag glides rather than jumps */
  static float lift[MAXP];
  float tag_y[MAXP];
  cw_vec2 head[MAXP];
  bool seen[MAXP] = { 0 };
  int order[MAXP], n = 0;
  for (int i = 0; i < s->players; i++)
    if (head_xy(i, cs, &head[i])) seen[i] = true, order[n++] = i;
  for (int a = 0; a < n; a++)
    for (int b = a + 1; b < n; b++)
      if (head[order[b]].y > head[order[a]].y) { int t = order[a]; order[a] = order[b]; order[b] = t; }
  nplaced = 0;
  for (int k = 0; k < n; k++) {
    int i = order[k];
    float want = head[i].y - 50 * u;
    float dy = place_box(cw_rect_make(head[i].x - 62 * u, want - 34 * u, 124 * u, 74 * u), -1, 4 * u);
    lift[i] += (dy - lift[i]) * 0.25f;
    tag_y[i] = want + lift[i];
  }
  for (int i = 0; i < s->players; i++) {
    const snowman *p = &s->p[i];
    if (!seen[i]) continue;
    cw_vec2 h = head[i];
    H.cue_marker[i * 2] = (int32_t)h.x, H.cue_marker[i * 2 + 1] = (int32_t)h.y;
    cw_color c = seat_col(i, 1);
    /* the tag over the head: a rounded chip in the seat's colour with a point down at the snowman */
    char tag[8];
    snprintf(tag, sizeof tag, G.cpu[i] >= 0 ? "CPU" : "P%d", i + 1);
    float cw = (G.cpu[i] >= 0 ? 70 : 56) * u, chh = 36 * u, y0 = tag_y[i];
    if (y0 < h.y - 56 * u) { /* stepped up: a stem down to the hat */
      cw_r2d_line(cw_v2(h.x, y0 + chh), cw_v2(h.x, h.y - 8 * u), 7 * u, rgba(1, 1, 1, 0.9f));
      cw_r2d_line(cw_v2(h.x, y0 + chh), cw_v2(h.x, h.y - 8 * u), 4 * u, c);
    }
    cw_r2d_round_rect(cw_rect_make(h.x - cw * 0.5f, y0, cw, chh), 14 * u, 8, chip_col(i, 1));
    cw_vec2 tri[3] = { cw_v2(h.x - 9 * u, y0 + chh - 1), cw_v2(h.x + 9 * u, y0 + chh - 1), cw_v2(h.x, y0 + chh + 10 * u) };
    cw_r2d_polygon(tri, 3, chip_col(i, 1));
    text(F_TITLE, tag, h.x, y0 + 3 * u, 26 * u, chip_ink(i, 1), CW_ALIGN_CENTER, 0);
    if (p->flop) continue;
    /* snowballs in hand: three pips over the tag */
    for (int k = 0; k < MAX_AMMO; k++) snowball_icon(h.x + ((float)k - 1) * 24 * u, y0 - 18 * u, 9 * u, 1, k < p->ammo || p->gift == GIFT_CANNON);
    if (p->gift >= 0) gift_effect_icon(h.x + 72 * u, y0 - 22 * u, 16 * u, p->gift, 1); /* the gift it holds */
    /* charging: a ring filling round the tag, gold once the ball is big */
    if (p->charge > 0) {
      float k = fminf(1, (float)p->charge / (float)sim_charge_ticks_big());
      cw_r2d_arc(cw_v2(h.x, y0 + chh * 0.5f), 40 * u, 48 * u, -PI_F * 0.5f, -PI_F * 0.5f + k * 2 * PI_F, 32, k >= 1 ? rgba(1, 0.8f, 0.15f, 1) : rgba(1, 1, 1, 0.9f));
    }
    /* a person's target: a ring in their colour over the snowman auto-aim marked, with an arrow down */
    if (G.cpu[i] < 0 && p->target >= 0 && s->state == ST_PLAY && !no_cues()) {
      cw_vec2 t;
      if (world_feet_on_screen(p->target, cs, &t)) {
        /* a ring on the snow round the target's feet, in the thrower's colour, gently pulsing, with four ticks */
        float k = 1 + 0.08f * sinf(H.time * 7 + (float)i), rx = 78 * u * k + (float)i * 6 * u, ry = rx * 0.42f;
        cw_vec2 pts[40];
        for (int q = 0; q < 40; q++) pts[q] = cw_v2(t.x + cosf((float)q / 40 * 2 * PI_F) * rx, t.y + sinf((float)q / 40 * 2 * PI_F) * ry);
        cw_r2d_polyline(pts, 40, 9 * u, true, rgba(1, 1, 1, 0.9f));
        cw_r2d_polyline(pts, 40, 5 * u, true, c);
        for (int q = 0; q < 4; q++) {
          float a = (float)q * PI_F * 0.5f + H.time * 1.5f;
          cw_vec2 o = cw_v2(t.x + cosf(a) * rx * 1.18f, t.y + sinf(a) * ry * 1.18f), in = cw_v2(t.x + cosf(a) * rx * 0.92f, t.y + sinf(a) * ry * 0.92f);
          cw_r2d_line(o, in, 7 * u, c);
        }
        H.cue_target[i * 2] = (int32_t)t.x, H.cue_target[i * 2 + 1] = (int32_t)t.y;
      }
    }
    /* newcomer cues: the throw prompt under a person's tag until they have thrown a few times, the slide once later
     * (Settings, Show controls off: neither) */
    if (G.cpu[i] < 0 && s->state == ST_PLAY && !no_cues() && cw_shell_prompts_shown()) {
      bool show_throw = H.throws[i] < 3 && (p->ammo > 0);
      bool show_slide = !show_throw && H.slides[i] == 0 && s->state_ticks > 20 * TICK_HZ && s->state_ticks < 40 * TICK_HZ;
      if (show_throw || show_slide) {
        const char *line = show_throw ? (p->target >= 0 ? "{throw} throw!" : "{throw} throw") : "{slide} slide";
        cw_vec2 ft;
        float py = (world_feet_on_screen(i, cs, &ft) ? ft.y : h.y + 200 * u) + 44 * u;
        cw_vec2 sz = cw_prompt_text_size(F_BOLD, line, i, 30 * u);
        py += place_box(cw_rect_make(h.x - sz.x * 0.5f - 14 * u, py - 8 * u, sz.x + 28 * u, sz.y + 16 * u), 1, 6 * u);
        panel(cw_rect_make(h.x - sz.x * 0.5f - 14 * u, py - 8 * u, sz.x + 28 * u, sz.y + 16 * u), 16 * u, NAVY, c, 1);
        prompt(line, i, h.x, py, 30 * u, WHITE);
        H.cue_throw[i] = show_throw;
      }
    }
  }
}

static void popups(cw_vec2 cs, float dt) {
  float u = cs.y / 1080.0f;
  for (int k = 0; k < MAXPOP; k++) {
    popup *p = &H.pop[k];
    if (!p->live) continue;
    p->age += dt;
    if (p->age > 1.3f) { p->live = false; continue; }
    cw_vec2 s;
    if (!world_point_on_screen((t3_vec3){ p->x, 2.4f, p->z }, cs, &s)) continue;
    float t = p->age, a = t < 0.15f ? t / 0.15f : t > 0.9f ? 1 - (t - 0.9f) / 0.4f : 1;
    float rise = t * 70 * u, pop = 1 + 0.35f * expf(-t * 8);
    float y = s.y - rise;
    /* clear of the tags and the other pop-ups */
    y += place_box(cw_rect_make(s.x - 50 * u, y - 4 * u, 130 * u, 56 * u), -1, 2 * u);
    switch (p->kind) {
    case POP_STARS: {
      char n[8];
      snprintf(n, sizeof n, "+%d", p->value);
      hud_star(s.x - 26 * u, y + 24 * u, 20 * u * pop, rgba(1, 0.8f, 0.15f, a), t);
      cw_color c = p->who >= 0 && p->who < MAXP ? seat_col(p->who, a) : rgba(1, 1, 1, a);
      text(F_TITLE, n, s.x + 2 * u, y, 44 * u * pop, c, CW_ALIGN_LEFT, 5 * u * pop); /* an outline a tenth of the size: it reads over the snow */
      break;
    }
    case POP_GIFT: gift_effect_icon(s.x, y, 34 * u * pop, p->value, a); break;
    case POP_SHIELD: gift_effect_icon(s.x, y, 30 * u * pop, GIFT_SHIELD, a); break;
    case POP_DODGE: text(F_TITLE, "Whoosh!", s.x, y, 38 * u * pop, rgba(1, 1, 1, a), CW_ALIGN_CENTER, 4.5f * u * pop); break;
    }
  }
}

/* a star or a gift the camera does not show: a round chip at the screen's edge with its picture and a point toward it */
static void edge_pointers(cw_vec2 cs) {
  const sim *s = &G.S;
  float u = cs.y / 1080.0f, mx = 70 * u, top = 70 * u, bot = cs.y - 190 * u;
  for (int k = 0; k < MAXS + MAXG; k++) {
    bool star = k < MAXS;
    t3_vec3 at;
    if (star) { const struct star *st = &s->s[k - 0]; if (!st->live || st->y > 2) continue; at = (t3_vec3){ st->x, 0.4f, st->z }; }
    else { const gift *g = &s->g[k - MAXS]; if (!g->live || g->age < 20) continue; at = (t3_vec3){ g->x, 0.3f, g->z }; }
    cw_vec2 p;
    world_point_on_screen(at, cs, &p);
    if (p.x > 20 * u && p.x < cs.x - 20 * u && p.y > 20 * u && p.y < cs.y - 120 * u) continue; /* in sight */
    cw_vec2 c = cw_v2(cw_clampf(p.x, mx, cs.x - mx), cw_clampf(p.y, top, bot));
    float dx = p.x - c.x, dy = p.y - c.y, l = sqrtf(dx * dx + dy * dy);
    if (l < 1) continue;
    dx /= l, dy /= l;
    float r = 34 * u, pulse = 1 + 0.06f * sinf(H.time * 4 + (float)k);
    cw_vec2 tip = cw_v2(c.x + dx * r * 1.65f, c.y + dy * r * 1.65f);
    cw_vec2 tri[3] = { tip, cw_v2(c.x - dy * r * 0.6f + dx * r * 0.7f, c.y + dx * r * 0.6f + dy * r * 0.7f), cw_v2(c.x + dy * r * 0.6f + dx * r * 0.7f, c.y - dx * r * 0.6f + dy * r * 0.7f) };
    cw_r2d_polygon(tri, 3, star ? rgba(1, 0.8f, 0.15f, 0.95f) : rgba(0.85f, 0.15f, 0.2f, 0.95f));
    cw_r2d_circle(cw_v2(c.x + 3 * u, c.y + 5 * u), r * pulse, 24, rgba(0.05f, 0.12f, 0.3f, 0.3f));
    cw_r2d_circle(c, r * pulse, 24, rgba(1, 1, 1, 0.95f));
    cw_r2d_circle_lines(c, r * pulse, 4 * u, 24, star ? rgba(1, 0.75f, 0.1f, 1) : rgba(0.85f, 0.15f, 0.2f, 1));
    if (star) hud_star(c.x, c.y, 21 * u * pulse, rgba(1, 0.78f, 0.12f, 1), 0);
    else gift_icon(c.x, c.y + 3 * u, 15 * u * pulse, s->g[k - MAXS].kind, 1);
  }
}

/* a ribbon: a solid band with folded tails each side and a white edge (the awards' line, "Time!", the storm) */
static void ribbon(cw_rect r, cw_color fill, float a, float u) {
  float cx = r.x + r.w * 0.5f, k = r.h / 132.0f;
  for (int side = -1; side <= 1; side += 2) { /* the folded tails */
    float tx = cx + (float)side * (r.w * 0.5f + 10 * u);
    cw_vec2 tail[5] = { cw_v2(tx - (float)side * 60 * u * k, r.y + 30 * u * k), cw_v2(tx + (float)side * 90 * u * k, r.y + 30 * u * k), cw_v2(tx + (float)side * 55 * u * k, r.y + 30 * u * k + r.h * 0.5f),
                        cw_v2(tx + (float)side * 90 * u * k, r.y + r.h + 30 * u * k), cw_v2(tx - (float)side * 60 * u * k, r.y + r.h + 30 * u * k) };
    cw_r2d_polygon(tail, 5, darker(fill, 0.72f));
  }
  panel(r, 30 * u * k, fill, rgba(1, 1, 1, 0.9f * a), a);
  if (a > 0.5f) audit_cover(cw_rect_make(r.x - 150 * u * k, r.y, r.w + 300 * u * k, r.h + 30 * u * k));
}

static void center_banner(cw_vec2 cs, const char *s, float size, float a, cw_color c) {
  float u = cs.y / 1080.0f;
  /* over the snowy yard: a deep outline a tenth of the letters' size, so the words read on white snow */
  text(F_TITLE, s, cs.x * 0.5f, cs.y * 0.36f - size * 0.5f, size * u, c, CW_ALIGN_CENTER, fmaxf(8 * u, 0.1f * size * u));
  (void)a;
}

void hud_draw_play(cw_vec2 cs) {
  static float last;
  float dt = H.time > 0 ? 1.0f / 60.0f : 0;
  (void)last;
  H.time += 1.0f / 60.0f;
  const sim *s = &G.S;
  markers(cs);
  snowman_chips(cs);
  popups(cs, dt);
  if (s->state == ST_PLAY) edge_pointers(cs);
  player_cards(cs, 1);
  timer(cs, 1);
  if (s->state == ST_COUNT) {
    int n = 3 - s->state_ticks / TICK_HZ;
    float t = (float)(s->state_ticks % TICK_HZ) / TICK_HZ, k = 1 + 0.4f * expf(-t * 6);
    char b[12];
    snprintf(b, sizeof b, "%d", n < 1 ? 1 : n);
    center_banner(cs, b, 200 * k, 1, rgba(1, 1, 1, 1));
  } else if (H.go_t >= 0 && H.go_t < 50) {
    float t = (float)H.go_t / 50.0f;
    center_banner(cs, "Go!", 220 * (1 + 0.3f * expf(-t * 6)), 1, rgba(1, 0.85f, 0.2f, 1 - t * t));
  }
  if (H.banner_t >= 0 && H.banner_t < 4) {
    H.banner_t += dt;
    /* on a solid ribbon from its first frame: it swells from a little smaller (no fade in), and fades out at the end */
    float t = H.banner_t, a = t > 3.2f ? 1 - (t - 3.2f) / 0.8f : 1, e = 1 + 0.12f * expf(-t * 7) - 0.1f * fmaxf(0, 1 - t * 6);
    float u = cs.y / 1080.0f, y = cs.y * 0.17f;
    float bw = 760 * u * e, bh = 210 * u * e;
    ribbon(cw_rect_make(cs.x * 0.5f - bw * 0.5f, y, bw, bh), rgba(0.16f, 0.42f, 0.86f, a), a, u);
    text(F_TITLE, "Snow storm!", cs.x * 0.5f, y + 14 * u * e, 96 * u * e, rgba(1, 1, 1, a), CW_ALIGN_CENTER, 7 * u);
    hud_star(cs.x * 0.5f - 50 * u * e, y + 160 * u * e, 34 * u * e, rgba(1, 0.8f, 0.15f, a), 0);
    text(F_TITLE, "x2", cs.x * 0.5f, y + 124 * u * e, 64 * u * e, rgba(1, 0.85f, 0.2f, a), CW_ALIGN_LEFT, 5 * u);
  }
  if (s->state == ST_END) {
    float t = (float)s->state_ticks / 30.0f;
    /* "Time!" on a solid ribbon from its first frame (it swells in, no fade) */
    float u = cs.y / 1080.0f, e = 1 + 0.15f * expf(-t * 4), size = 170 * e;
    float bw = 640 * u * e, bh = 200 * u * e, by = cs.y * 0.36f - size * u * 0.5f - 10 * u * e;
    ribbon(cw_rect_make(cs.x * 0.5f - bw * 0.5f, by, bw, bh), rgba(0.85f, 0.16f, 0.14f, 1), 1, u);
    text(F_TITLE, "Time!", cs.x * 0.5f, by + 2 * u * e, size * u, WHITE, CW_ALIGN_CENTER, 8 * u);
  }
}

/* ── the ready card ── */

void hud_draw_ready(cw_vec2 cs) {
  H.time += 1.0f / 60.0f;
  H.ready_shown++;
  float u = cs.y / 1080.0f, W = cs.x;
  const sim *s = &G.S;
  player_cards(cs, 1);
  /* who is who: each snowman's tag, and "Ready?" over each person who has not said so */
  for (int i = 0; i < MAXP; i++) H.cue_ready[i] = 0;
  markers(cs);
  snowman_chips(cs);
  for (int i = 0; i < s->players; i++) {
    cw_vec2 h;
    if (!head_xy(i, cs, &h)) continue;
    if (G.cpu[i] >= 0 || no_cues()) continue;
    bool r = G.ready[i];
    const char *line = r ? "Ready!" : "{throw} ready";
    cw_vec2 ft;
    float py = (world_feet_on_screen(i, cs, &ft) ? ft.y : h.y + 200 * u) + 44 * u;
    cw_vec2 sz = r ? cw_v2(cw_font_measure(F_BOLD, line, &(cw_text_style){ .size = 34 * u }).width, 40 * u) : cw_prompt_text_size(F_BOLD, line, i, 34 * u);
    /* the ready bubble and the aim-help chip under it, kept clear of the others */
    py += place_box(cw_rect_make(h.x - fmaxf(sz.x * 0.5f + 16 * u, 70 * u), py - 8 * u, fmaxf(sz.x + 32 * u, 140 * u), sz.y + 16 * u + 30 * u + 48 * u), 1, 6 * u);
    panel(cw_rect_make(h.x - sz.x * 0.5f - 16 * u, py - 8 * u, sz.x + 32 * u, sz.y + 16 * u), 18 * u, r ? chip_col(i, 1) : NAVY, seat_col(i, 1), 1);
    if (r) text(F_BOLD, line, h.x, py, 34 * u, chip_ink(i, 1), CW_ALIGN_CENTER, 0);
    else prompt(line, i, h.x, py, 34 * u, WHITE), H.cue_ready[i] = 1;
    /* aim help: the help button switches big and small (a big ring, a small ring) */
    float ay = py + sz.y + 30 * u;
    bool big = s->p[i].aim_help;
    cw_vec2 hs = cw_prompt_text_size(F_BOLD, "{help}", i, 28 * u);
    panel(cw_rect_make(h.x - 70 * u, ay - 6 * u, 140 * u, 48 * u), 16 * u, NAVY, rgba(0, 0, 0, 0), 1);
    prompt("{help}", i, h.x - 38 * u, ay, 28 * u, WHITE);
    (void)hs;
    cw_r2d_circle_lines(cw_v2(h.x + 30 * u, ay + 18 * u), big ? 20 * u : 9 * u, 4 * u, 24, seat_col(i, 1));
    cw_r2d_circle(cw_v2(h.x + 30 * u, ay + 18 * u), 4 * u, 8, seat_col(i, 1));
  }
  /* how to play, in pictures and button prompts: a compact card at the top (the camera leaves the top clear for it while
   * the card is up), two by two, so the yard, the pond and the snowmen stay in sight */
  cw_rect r = cw_rect_make(W * 0.5f - 450 * u, 16 * u, 900 * u, 192 * u);
  panel(r, 30 * u, NAVY, rgba(0.6f, 0.8f, 1, 1), 1);
  H.ready_panel[0] = (int32_t)r.x, H.ready_panel[1] = (int32_t)r.y, H.ready_panel[2] = (int32_t)r.w, H.ready_panel[3] = (int32_t)r.h;
  text(F_TITLE, "Snowball fight!", W * 0.5f, r.y + 8 * u, 46 * u, WHITE, CW_ALIGN_CENTER, 0);
  float sz = 32 * u, x0 = r.x + 58 * u, x1 = r.x + 488 * u, y0 = r.y + 76 * u, y1 = r.y + 132 * u;
  snowball_icon(x0, y0 + 18 * u, 15 * u, 1, true);
  cw_prompt_text(F_BOLD, "{throw} throw", -1, cw_v2(x0 + 40 * u, y0), sz, WHITE, CW_ALIGN_LEFT);
  snowball_icon(x1, y0 + 18 * u, 23 * u, 1, true);
  cw_prompt_text(F_BOLD, "hold {throw} big snowball", -1, cw_v2(x1 + 40 * u, y0), sz, WHITE, CW_ALIGN_LEFT);
  cw_r2d_line(cw_v2(x0 - 20 * u, y1 + 18 * u), cw_v2(x0 + 18 * u, y1 + 18 * u), 7 * u, rgba(0.5f, 0.72f, 1, 1));
  cw_prompt_text(F_BOLD, "{slide} slide away", -1, cw_v2(x0 + 40 * u, y1), sz, WHITE, CW_ALIGN_LEFT);
  hud_star(x1 - 8 * u, y1 + 18 * u, 19 * u, rgba(1, 0.78f, 0.12f, 1), 0);
  gift_icon(x1 + 18 * u, y1 + 22 * u, 13 * u, 0, 1);
  text(F_BOLD, "grab stars and gifts", x1 + 40 * u, y1, sz, WHITE, CW_ALIGN_LEFT, 0);
}

/* ── the awards ── */

static const char *winner_line(char *buf, size_t n) {
  if (G.S.winner < 0) snprintf(buf, n, "What a tie!");
  else snprintf(buf, n, "%s wins!", SEAT_NAME[G.S.winner]);
  return buf;
}

static void award_icon(int a, float x, float y, float s, cw_color c) {
  switch (a) {
  case AWARD_THROWER: snowball_icon(x, y, s * 0.8f, 1, true); break;
  case AWARD_STARS: hud_star(x, y, s, rgba(1, 0.78f, 0.12f, 1), 0); break;
  case AWARD_DODGER:
    for (int k = 0; k < 3; k++) cw_r2d_line(cw_v2(x - s, y - s * 0.5f + (float)k * s * 0.5f), cw_v2(x + s * 0.6f, y - s * 0.5f + (float)k * s * 0.5f), s * 0.2f, rgba(0.5f, 0.75f, 1, 1));
    break;
  case AWARD_GIFTS: gift_icon(x, y + s * 0.2f, s * 0.7f, 0, 1); break;
  case AWARD_FLOPPER:
    for (int k = 0; k < 3; k++) snowball_icon(x - s * 0.7f + (float)k * s * 0.7f, y + s * 0.3f - (k == 1 ? s * 0.4f : 0), s * (0.45f - (float)k * 0.08f), 1, true);
    break;
  case AWARD_BUILDER:
    for (int k = 0; k < 3; k++) {
      cw_rect r = cw_rect_make(x - s + (float)k * s * 0.68f, y, s * 0.62f, s * 0.5f);
      cw_r2d_round_rect(r, s * 0.12f, 4, rgba(0.95f, 0.97f, 1, 1));
      cw_r2d_round_rect_lines(r, s * 0.12f, s * 0.08f, 4, rgba(0.35f, 0.55f, 0.85f, 1));
    }
    { cw_rect r = cw_rect_make(x - s * 0.66f, y - s * 0.55f, s * 0.62f, s * 0.5f);
      cw_r2d_round_rect(r, s * 0.12f, 4, rgba(0.95f, 0.97f, 1, 1));
      cw_r2d_round_rect_lines(r, s * 0.12f, s * 0.08f, 4, rgba(0.35f, 0.55f, 0.85f, 1)); }
    break;
  default: { /* never gave up: a heart */
    cw_r2d_circle(cw_v2(x - s * 0.35f, y - s * 0.2f), s * 0.42f, 14, c);
    cw_r2d_circle(cw_v2(x + s * 0.35f, y - s * 0.2f), s * 0.42f, 14, c);
    cw_vec2 tri[3] = { cw_v2(x - s * 0.76f, y - s * 0.05f), cw_v2(x + s * 0.76f, y - s * 0.05f), cw_v2(x, y + s * 0.75f) };
    cw_r2d_polygon(tri, 3, c);
  }
  }
}

/* the place badge: a round medal (gold, silver, bronze, snow) with the place's number */
static void medal(float x, float y, float r, int place, float a) {
  static const uint32_t FACE[4] = { 0xffc93aff, 0xd9e2ecff, 0xe09a5aff, 0xeaf3ffff }, EDGE[4] = { 0xb07a08ff, 0x8a98aaff, 0x9a5a26ff, 0x7aa0d0ff };
  int k = place < 1 ? 0 : place > 4 ? 3 : place - 1;
  cw_color f = cw_hex(FACE[k]), e = cw_hex(EDGE[k]);
  f.a = e.a = a;
  cw_r2d_circle(cw_v2(x + r * 0.08f, y + r * 0.14f), r, 24, rgba(0.05f, 0.12f, 0.3f, 0.3f * a));
  cw_r2d_circle(cw_v2(x, y), r, 24, e);
  cw_r2d_circle(cw_v2(x, y), r * 0.82f, 24, f);
  char n[4];
  snprintf(n, sizeof n, "%d", place);
  text(F_TITLE, n, x, y - r * 0.62f, r * 1.2f, rgba(1, 1, 1, a), CW_ALIGN_CENTER, r * 0.12f);
}

void hud_draw_awards(cw_vec2 cs) {
  H.time += 1.0f / 60.0f;
  H.awards_shown++;
  const sim *s = &G.S;
  float u = cs.y / 1080.0f, W = cs.x, t = (float)G.awards_ticks / 60.0f;
  /* the banner: a ribbon in the winner's colour (gold for a tie) across the sky, the line in big white letters */
  {
    float k = cw_clampf((t - 0.2f) * 2.5f, 0, 1), e = k < 1 ? 1 + 0.12f * sinf(k * PI_F) : 1;
    char line[48];
    cw_color rc = s->winner >= 0 ? seat_col(s->winner, k) : rgba(0.97f, 0.72f, 0.1f, k);
    float bw = 860 * u * e, bh = 132 * u * e, bx = W * 0.5f - bw * 0.5f, by = 34 * u;
    ribbon(cw_rect_make(bx, by, bw, bh), rc, k, u);
    text(F_TITLE, winner_line(line, sizeof line), W * 0.5f, by + 10 * u, 104 * u * e, rgba(1, 1, 1, k), CW_ALIGN_CENTER, 8 * u);
    for (int q = 0; q < 6; q++) { /* little stars round it, swelling and fading slowly */
      float ang = (float)q / 6 * 2 * PI_F + H.time * 0.3f, rr = 1 + 0.15f * sinf(H.time * 2 + (float)q);
      float sx = W * 0.5f + cosf(ang) * (bw * 0.5f + 40 * u) * 1.05f, sy = by + bh * 0.5f + sinf(ang) * (bh * 0.5f + 34 * u);
      hud_star(sx, sy, 16 * u * rr, rgba(1, 0.85f, 0.2f, k * (0.6f + 0.4f * sinf(H.time * 1.5f + (float)q))), ang);
    }
  }
  /* a card under each snowman's block: its medal, its stars, its award in a picture and a word */
  for (int i = 0; i < s->players; i++) {
    cw_vec2 at;
    if (!world_awards_slot(i, cs, &at)) continue;
    float delay = 1.0f + (float)i * 0.18f, k = cw_clampf((t - delay) * 3, 0, 1);
    if (k <= 0) continue;
    float pop = k < 1 ? 1 + 0.1f * sinf(k * PI_F) : 1;
    float cw = 286 * u * pop, ch = 214 * u * pop, x = cw_clampf(at.x, cw * 0.5f + 10 * u, W - cw * 0.5f - 10 * u) - cw * 0.5f;
    float y = cs.y - ch - 22 * u + (1 - k) * 60 * u;
    cw_color c = seat_col(i, k);
    panel(cw_rect_make(x, y, cw, ch), 28 * u, rgba(1, 1, 1, 0.96f * k), c, k);
    cw_r2d_round_rect(cw_rect_make(x, y, cw, 58 * u), 28 * u, 10, chip_col(i, k));
    cw_r2d_rect(cw_rect_make(x, y + 30 * u, cw, 28 * u), chip_col(i, k));
    char nm[24];
    if (G.cpu[i] >= 0) snprintf(nm, sizeof nm, "%s CPU", SEAT_NAME[i]);
    else snprintf(nm, sizeof nm, "P%d %s", i + 1, SEAT_NAME[i]);
    { /* the name right of the medal, made smaller when it is long */
      float room = cw - 84 * u, sz = 40 * u, w = cw_font_measure(F_TITLE, nm, &(cw_text_style){ .size = sz }).width;
      if (w > room) sz *= room / w, w = room;
      text(F_TITLE, nm, x + 72 * u + room * 0.5f, y + 8 * u + (40 * u - sz) * 0.5f, sz, chip_ink(i, k), CW_ALIGN_CENTER, 0);
    }
    medal(x + 34 * u, y + 28 * u, 30 * u, sim_place(s, i), k);
    hud_star(x + 62 * u, y + 104 * u, 32 * u, rgba(1, 0.78f, 0.12f, k), sinf(H.time * 2 + (float)i) * 0.1f);
    char st[8];
    snprintf(st, sizeof st, "%d", s->p[i].stars);
    text(F_TITLE, st, x + 104 * u, y + 68 * u, 68 * u, rgba(INK.r, INK.g, INK.b, k), CW_ALIGN_LEFT, 0);
    int aw = s->award[i];
    award_icon(aw, x + cw - 64 * u, y + 102 * u, 30 * u, seat_col(i, k));
    text(F_BOLD, sim_award_name(aw), x + cw * 0.5f, y + 150 * u, 36 * u, rgba(INK.r, INK.g, INK.b, k), CW_ALIGN_CENTER, 0);
  }
  if (t > 2.0f) {
#ifndef SNOWBALL_AUTOPILOT
    float pa = fminf(1, (t - 2.0f) * 3);
    cw_vec2 sz = cw_prompt_text_size(F_BOLD, "{ui_accept} play again", -1, 36 * u);
    float px = W - sz.x - 60 * u, py = 40 * u;
    panel(cw_rect_make(px - 22 * u, py - 12 * u, sz.x + 44 * u, sz.y + 24 * u), 24 * u, rgba(NAVY.r, NAVY.g, NAVY.b, NAVY.a * pa), rgba(0.45f, 0.7f, 1, pa), pa);
    prompt("{ui_accept} play again", -1, px + sz.x * 0.5f, py, 36 * u, rgba(1, 1, 1, pa));
#endif
  }
}

/* ── the menus' backdrop, How to play, Credits ── */

void hud_draw_menu_backdrop(cw_shell_screen screen, cw_vec2 cs) {
  for (int i = 0; i < MAXP; i++) {
    cw_rect r = screen == CW_SHELL_JOIN ? cw_shell_join_seat_rect(i) : cw_rect_make(-1, -1, 0, 0);
    float k = 1080.0f / cs.y;
    H.seat_box[i * 4] = (int32_t)(r.x * k), H.seat_box[i * 4 + 1] = (int32_t)(r.y * k);
    H.seat_box[i * 4 + 2] = (int32_t)((r.x + r.w) * k), H.seat_box[i * 4 + 3] = (int32_t)((r.y + r.h) * k);
  }
  /* the yard plays behind the menus; a soft blue veil at the top and the foot keeps the menu's text readable */
  float H2 = cs.y;
  for (int k = 0; k < 96; k++) {
    float t = (float)k / 96.0f;
    cw_r2d_rect(cw_rect_make(0, t * H2 * 0.4f, cs.x, H2 * 0.4f / 96 + 1), rgba(0.03f, 0.1f, 0.3f, 0.3f * (1 - t) * (1 - t)));
  }
  /* the shell's white words over the snow: a deep blue glass behind the title's list and a band under the hint line
   * at the foot (title and join), so each reads 4.5:1 or better on the brightest snow (tests/snowball-contrast.mjs) */
  float u = cs.y / 1080.0f;
  cw_rect list = cw_rect_make(cs.x * 0.5f - 300 * u, cs.y * 0.47f, 600 * u, cs.y * 0.4f);
  cw_rect foot = cw_rect_make(0, cs.y - 120 * u, cs.x, 120 * u);
  bool title = screen == CW_SHELL_TITLE, foot_on = title || screen == CW_SHELL_JOIN || screen == CW_SHELL_PAGE;
  /* the name and the line under it: a band of the same glass behind them */
  cw_rect head = cw_rect_make(cs.x * 0.5f - 560 * u, cs.y * 0.2f - 10 * u, 1120 * u, cs.y * 0.21f);
  if (title) cw_r2d_round_rect(head, 40 * u, 12, rgba(0.03f, 0.1f, 0.3f, 0.55f));
  if (title) cw_r2d_round_rect(list, 36 * u, 12, rgba(0.03f, 0.1f, 0.3f, 0.62f));
  if (foot_on)
    for (int k = 0; k < 24; k++) { /* the foot band, its top edge soft */
      float t = (float)k / 24.0f;
      cw_r2d_rect(cw_rect_make(0, foot.y + t * 24 * u, cs.x, 24 * u / 24 + 1), rgba(0.03f, 0.1f, 0.3f, 0.6f * t));
    }
  if (foot_on) cw_r2d_rect(cw_rect_make(0, foot.y + 24 * u, cs.x, foot.h - 24 * u), rgba(0.03f, 0.1f, 0.3f, 0.6f));
  float k = 1080.0f / cs.y;
  cw_rect none = cw_rect_make(-1, -1, 0, 0);
  cw_rect mb[3] = { title ? list : none, foot_on ? cw_rect_make(cs.x * 0.25f, foot.y + 30 * u, cs.x * 0.5f, foot.h - 40 * u) : none,
                    title ? cw_rect_make(head.x + 40 * u, cs.y * 0.34f, head.w - 80 * u, cs.y * 0.06f) : none };
  for (int b = 0; b < 3; b++)
    H.menu_box[b * 4] = (int32_t)(mb[b].x * k), H.menu_box[b * 4 + 1] = (int32_t)(mb[b].y * k), H.menu_box[b * 4 + 2] = (int32_t)((mb[b].x + mb[b].w) * k),
    H.menu_box[b * 4 + 3] = (int32_t)((mb[b].y + mb[b].h) * k);
}

void hud_draw_how_to(cw_vec2 cs) {
  float u = cs.y / 1080.0f, W = cs.x;
  cw_rect r = cw_rect_make(W * 0.5f - 520 * u, 90 * u, 1040 * u, 900 * u);
  panel(r, 40 * u, NAVY, rgba(0.6f, 0.8f, 1, 1), 1);
  text(F_TITLE, "How to play", W * 0.5f, r.y + 26 * u, 72 * u, WHITE, CW_ALIGN_CENTER, 0);
  float x = r.x + 110 * u, y = r.y + 150 * u, step = 82 * u, sz = 38 * u;
  snowball_icon(x, y + 22 * u, 20 * u, 1, true);
  cw_prompt_text(F_BOLD, "{throw} throw a snowball", -1, cw_v2(x + 60 * u, y), sz, WHITE, CW_ALIGN_LEFT);
  y += step;
  snowball_icon(x, y + 22 * u, 30 * u, 1, true);
  cw_prompt_text(F_BOLD, "hold {throw}, let go: a big one", -1, cw_v2(x + 60 * u, y), sz, WHITE, CW_ALIGN_LEFT);
  y += step;
  cw_r2d_line(cw_v2(x - 26 * u, y + 22 * u), cw_v2(x + 22 * u, y + 22 * u), 9 * u, rgba(0.5f, 0.72f, 1, 1));
  cw_prompt_text(F_BOLD, "{slide} slide out of the way", -1, cw_v2(x + 60 * u, y), sz, WHITE, CW_ALIGN_LEFT);
  y += step;
  hud_star(x, y + 22 * u, 26 * u, rgba(1, 0.78f, 0.12f, 1), 0);
  text(F_BOLD, "a hit, a falling star: one star each", x + 60 * u, y, sz, WHITE, CW_ALIGN_LEFT, 0);
  y += step;
  gift_icon(x, y + 26 * u, 20 * u, 1, 1);
  text(F_BOLD, "walk into a gift for a surprise", x + 60 * u, y, sz, WHITE, CW_ALIGN_LEFT, 0);
  y += step;
  for (int k = 0; k < 3; k++) snowball_icon(x - 22 * u + (float)k * 22 * u, y + 30 * u - (k == 1 ? 10 * u : 0), 12 * u, 1, true);
  text(F_BOLD, "three hits: flop! back in two seconds", x + 60 * u, y, sz, WHITE, CW_ALIGN_LEFT, 0);
  y += step;
  award_icon(AWARD_BUILDER, x, y + 22 * u, 24 * u, WHITE);
  text(F_BOLD, "walk into a broken wall to build it up", x + 60 * u, y, sz, WHITE, CW_ALIGN_LEFT, 0);
  y += step;
  cw_r2d_circle_lines(cw_v2(x, y + 22 * u), 22 * u, 5 * u, 24, rgba(0.9f, 0.2f, 0.15f, 1));
  cw_prompt_text(F_BOLD, "{aim_left|aim_right} aim (or let the ring pick)", -1, cw_v2(x + 60 * u, y), sz, WHITE, CW_ALIGN_LEFT);
  y += step;
  hud_star(x, y + 22 * u, 22 * u, rgba(1, 0.78f, 0.12f, 1), 0);
  text(F_BOLD, "most stars when time is up wins", x + 60 * u, y, sz, WHITE, CW_ALIGN_LEFT, 0);
}

void hud_draw_credits(cw_vec2 cs) {
  float u = cs.y / 1080.0f, W = cs.x;
  cw_rect r = cw_rect_make(W * 0.5f - 560 * u, 120 * u, 1120 * u, 800 * u);
  panel(r, 40 * u, rgba(1, 1, 1, 0.95f), rgba(0.45f, 0.7f, 1, 1), 1);
  text(F_TITLE, "Credits", W * 0.5f, r.y + 26 * u, 72 * u, INK, CW_ALIGN_CENTER, 0);
  static const char *const L[] = {
    "Game, snowmen, yard, sounds and music: made for this game in code",
    "Fir trees: made with EZ-Tree by Daniel Greenheck (MIT)",
    "Bark, needles, snow and ice textures: ambientCG and Poly Haven (CC0)",
    "Fonts: Titan One by Rodrigo Fuenzalida, Fredoka by the Fredoka Project",
    "Authors (SIL Open Font License 1.1)",
    "Made with cartwheel and three.c",
  };
  float y = r.y + 160 * u;
  for (size_t i = 0; i < sizeof L / sizeof L[0]; i++) {
    cw_text_metrics m = cw_r2d_text(F_UI, L[i], cw_v2(r.x + 70 * u, y), &(cw_text_style){ .size = 34 * u, .color = INK, .wrap_width = r.w - 140 * u });
    audit(L[i], r.x + 70 * u, y, m.width, m.height, 34 * u, INK, rgba(0, 0, 0, 0), 0);
    y += m.height + 22 * u;
  }
}
