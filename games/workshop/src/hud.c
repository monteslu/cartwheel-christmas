/* workshop: the HUD (hud.h). Pictures first: the order board is toys in their colours, the stars fill as the team
 * scores, the clock is the sleigh flying to the moon; words are few and short; every button is the engine's prompt
 * glyph for the pad each player holds. Nothing flashes: banners and cards swell in and fade out (the flash meters
 * below measure each one). The text audit and the panels are snowball's (games/snowball/src/hud.c). */
#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/profile.h"
#include "cartwheel/math.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "models.h"
#include "world.h"

#define PI_F 3.14159265f

static cw_font F_UI, F_BOLD, F_TITLE;
#define AUDIT_BYTES 16384
static char audit_json[AUDIT_BYTES];

static struct {
  float t;
  int go_t;               /* ticks since GO (-1 none) */
  float end_t;            /* seconds since the sleigh left (-1) */
  float card_in[MAXORD], card_out[MAXORD]; /* an order's card swelling in; a filled one swelling out */
  order card_last[MAXORD];
  float score_pop, star_pop[3];
  int last_stars;
  int pop_value;
  float pop_t;
  int32_t cue_cell[MAXP], cue_prompt[MAXP], cue_arrow[MAXP * 2], cue_elf[MAXP * 2], results_shown, ready_shown, orders_dbg[MAXORD * 2];
  int32_t seat_box[MAXP * 4], menu_box[12], board_box[4];
} H;

/* ── flash meters (sledrace's src/flash.c): a flash is a pair of opposing changes of 0.1 or more in what an effect
 * draws; the meter keeps the most in any one second. WS_STROBE=1 (the flash gate's control) makes each an 8 Hz strobe. */
typedef struct flash_meter { float last; int dir, window[60], wi, tick; int32_t flashes, peak; bool strobe, inited; } flash_meter;
static flash_meter FM[FL_N];
float hud_flash(int meter, float v) {
  flash_meter *m = &FM[meter];
  if (!m->inited) { const char *s = cw_test_env("WS_STROBE"); m->strobe = s && atoi(s) != 0; m->inited = cw_frame_index() > 3; }
  if (m->strobe) v = ((m->tick++ / 4) % 2) ? 1.0f : 0.0f;
  float dv = v - m->last;
  int dir = dv > 0.1f ? 1 : dv < -0.1f ? -1 : 0, flash = 0;
  if (dir) {
    if (m->dir && dir != m->dir) flash = 1;
    m->dir = dir, m->last = v;
  }
  m->window[m->wi] = flash;
  m->wi = (m->wi + 1) % 60;
  if (flash) m->flashes++;
  int n = 0;
  for (int k = 0; k < 60; k++) n += m->window[k];
  if (n > m->peak) m->peak = n;
  return v;
}

cw_font hud_font_ui(void) { return F_UI; }

void hud_init(void) {
  const cw_font_desc fd = { .mode = CW_FONT_SDF, .sdf_padding = 10 };
  F_UI = cw_font_load("fonts/Fredoka-SemiBold.ttf", &fd);
  F_BOLD = cw_font_load("fonts/Fredoka-Bold.ttf", &fd);
  F_TITLE = cw_font_load("fonts/TitanOne-Regular.ttf", &fd);
  if (!F_UI.id || !F_BOLD.id || !F_TITLE.id) CW_FATAL("workshop: a font did not load");
  cw_prompt_set_font(F_BOLD);
}

/* the three fonts' printable glyphs, a glyph at a time in the order one go bakes them (the same atlas), about budget_ms
 * a call: true once all are baked (under the loading screen: all at once held the window still for most of a second) */
bool hud_warmup(double budget_ms) {
  enum { FIRST = 32, LAST = 126, PER = LAST - FIRST + 1, ALL = 3 * PER };
  static int next;
  const cw_font fonts[3] = { F_UI, F_BOLD, F_TITLE };
  uint64_t t0 = cw_profile_now_ns();
  while (next < ALL) {
    int c = FIRST + next % PER;
    cw_font_preload_range(fonts[next / PER], c, c);
    next++;
    if ((double)(cw_profile_now_ns() - t0) / 1e6 >= budget_ms) break;
  }
  return next >= ALL;
}

void hud_debug_fields(void) {
  /* what the screen tells a newcomer (the newcomer gate reads only these): each person's arrow (its place: a cell, and
   * where it is on the screen), the button bubble over their elf (0 none, 1 grab, 2 work) and the elf on the screen */
  cw_debug_field("cue.cell", H.cue_cell, CW_DBG_I32, MAXP);
  cw_debug_field("cue.prompt", H.cue_prompt, CW_DBG_I32, MAXP);
  cw_debug_field("cue.arrow", H.cue_arrow, CW_DBG_I32, MAXP * 2);
  cw_debug_field("cue.elf", H.cue_elf, CW_DBG_I32, MAXP * 2);
  cw_debug_field("hud.orders", H.orders_dbg, CW_DBG_I32, MAXORD * 2);
  cw_debug_field("hud.board", H.board_box, CW_DBG_I32, 4);
  cw_debug_i32("hud.results_shown", &H.results_shown);
  cw_debug_i32("hud.ready_shown", &H.ready_shown);
  cw_debug_bytes("hud.contrast", audit_json, AUDIT_BYTES);
  cw_debug_field("menu.seat_box", H.seat_box, CW_DBG_I32, MAXP * 4);
  cw_debug_field("menu.box", H.menu_box, CW_DBG_I32, 12);
  static const char *const N[FL_N] = { "count", "banner", "cards", "warn", "belt" };
  for (int k = 0; k < FL_N; k++) {
    char f[40];
    snprintf(f, sizeof f, "fl.%s_peak", N[k]);
    cw_debug_i32(cw_strdup(f, CW_MEM_GAME), &FM[k].peak);
    snprintf(f, sizeof f, "fl.%s_flashes", N[k]);
    cw_debug_i32(cw_strdup(f, CW_MEM_GAME), &FM[k].flashes);
  }
}

void hud_reset(void) {
  H.go_t = -1, H.end_t = -1;
  for (int k = 0; k < MAXORD; k++) H.card_in[k] = H.card_out[k] = 0, H.card_last[k].live = false;
  H.score_pop = 0, H.last_stars = 0, H.pop_t = -1;
  for (int k = 0; k < 3; k++) H.star_pop[k] = 0;
}

void hud_events(const sim *s) {
  for (int e = 0; e < s->ev_n; e++) {
    const ws_event *v = &s->ev[e];
    switch (v->kind) {
    case EV_GO: H.go_t = 0; break;
    case EV_TIME: H.end_t = 0; break;
    case EV_ORDER: H.card_in[v->a] = 1; break;
    case EV_DELIVER:
      H.score_pop = 1, H.pop_value = v->c, H.pop_t = 0;
      if (v->x > 0.5f) { int k = (int)v->z; if (k >= 0 && k < MAXORD) H.card_out[k] = 1; }
      break;
    }
  }
  if (H.go_t >= 0) H.go_t++;
  int st = sim_stars_for(s, s->score);
  for (int k = H.last_stars; k < st && k < 3; k++) H.star_pop[k] = 1;
  H.last_stars = st;
  for (int k = 0; k < MAXORD; k++) if (s->o[k].live) H.card_last[k] = s->o[k];
}

/* ── keyboard players read the pad's glyphs ── */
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
  const char *v = cw_test_env("WS_NO_HUD");
  return v && *v && strcmp(v, "0") != 0;
}

/* ── drawing helpers ── */
static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static cw_color seat_col(int i, float a) { cw_color c = cw_hex(SEAT_HEX[i]); c.a = a; return c; }
static cw_color darker(cw_color c, float k) { return rgba(c.r * k, c.g * k, c.b * k, c.a); }
static cw_color with_a(cw_color c, float a) { c.a *= a; return c; }
static const cw_color INK = { 0.18f, 0.07f, 0.04f, 1 };
static const cw_color WHITE = { 1, 1, 1, 1 };
/* the workshop's panels: deep red-brown wood under cream words, cream cards under dark ink */
static const cw_color WOOD = { 0.30f, 0.09f, 0.06f, 0.94f };
static const cw_color CREAM = { 0.99f, 0.95f, 0.86f, 1 };
static cw_color chip_col(int i, float a) {
  static const uint32_t CHIP[MAXP] = { 0xc62a20ff, 0x2360d8ff, 0x44cc5cff, 0xf7c21cff };
  cw_color c = cw_hex(CHIP[i]);
  c.a = a;
  return c;
}
static cw_color chip_ink(int i, float a) { return i < 2 ? rgba(1, 1, 1, a) : rgba(0.06f, 0.16f, 0.36f, a); }

/* the text audit behind the contrast gate (tests/workshop-contrast.mjs), as snowball's */
typedef struct audit_rec { float x0, y0, x1, y1, px; cw_color c, o; float ow; char t[40]; bool covered; } audit_rec;
#define AUDIT_MAX 160
static audit_rec audit_recs[AUDIT_MAX];
static int audit_n;
static cw_vec2 audit_cs;
void hud_audit_begin(cw_vec2 cs) {
  audit_cs = cs, audit_n = 0;
  for (int i = 0; i < MAXP * 4; i++) H.seat_box[i] = -1;
  for (int i = 0; i < 12; i++) H.menu_box[i] = -1;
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
/* the contrast gate's control: every HUD word a dusky mid tone with no outline (unreadable on the dark panels and the light cards alike) */
static bool low_contrast(void) {
  static int v = -1;
  if (v < 0) { const char *e = cw_test_env("WS_LOW_CONTRAST"); if (e) v = *e && strcmp(e, "0") != 0; }
  return v > 0;
}
static cw_text_metrics text(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al, float outline) {
  if (low_contrast()) c = rgba(0.5f, 0.42f, 0.38f, c.a), outline = 0;
  cw_text_style st = { .size = size, .color = c, .align = al, .own_backdrop = outline > 0, .outline_width = outline,
                       .outline_color = rgba(0.2f, 0.05f, 0.03f, c.a * 0.9f) };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  st.align = CW_ALIGN_LEFT;
  audit(s, x + ox, y, m.width, m.height, size, c, outline > 0 ? st.outline_color : rgba(0, 0, 0, 0), outline);
  return cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
}
static cw_vec2 audited_prompt(cw_font f, const char *s, int seat, cw_vec2 p, float size, cw_color c, cw_text_align al) {
  cw_vec2 sz = cw_prompt_text_size(f, s, seat, size);
  float ox = al == CW_ALIGN_CENTER ? -sz.x * 0.5f : al == CW_ALIGN_RIGHT ? -sz.x : 0;
  if (low_contrast()) c = rgba(0.5f, 0.42f, 0.38f, c.a);
  audit(s, p.x + ox, p.y, sz.x, sz.y, size, c, rgba(0, 0, 0, 0), 0);
  return cw_prompt_text(f, s, seat, p, size, c, al);
}
#define cw_prompt_text audited_prompt

static void panel(cw_rect r, float rad, cw_color fill, cw_color edge, float a) {
  cw_r2d_round_rect(cw_rect_make(r.x + 4, r.y + 7, r.w, r.h), rad, 10, rgba(0.1f, 0.03f, 0.02f, 0.3f * a));
  cw_r2d_round_rect(r, rad, 10, with_a(fill, a));
  if (edge.a > 0) cw_r2d_round_rect_lines(r, rad, 4, 10, with_a(edge, a));
}
static void star(float x, float y, float r, cw_color fill, float rot) {
  cw_vec2 p[10];
  for (int i = 0; i < 10; i++) {
    float a = -PI_F * 0.5f + rot + (float)i / 10 * 2 * PI_F, rr = i & 1 ? r * 0.45f : r;
    p[i] = cw_v2(x + cosf(a) * rr, y + sinf(a) * rr);
  }
  cw_r2d_fan(cw_v2(x, y), p, 10, true, fill);
  cw_r2d_polygon_lines(p, 10, r * 0.12f, darker(fill, 0.55f));
  if (fill.a > 0.5f) cw_r2d_circle(cw_v2(x - r * 0.15f, y - r * 0.2f), r * 0.16f, 10, rgba(1, 1, 1, 0.55f * fill.a));
}
static void star_empty(float x, float y, float r, float a) {
  cw_vec2 p[10];
  for (int i = 0; i < 10; i++) {
    float an = -PI_F * 0.5f + (float)i / 10 * 2 * PI_F, rr = i & 1 ? r * 0.45f : r;
    p[i] = cw_v2(x + cosf(an) * rr, y + sinf(an) * rr);
  }
  cw_r2d_fan(cw_v2(x, y), p, 10, true, rgba(0.18f, 0.06f, 0.04f, 0.8f * a));
  cw_r2d_polygon_lines(p, 10, r * 0.1f, rgba(0.95f, 0.8f, 0.5f, 0.8f * a));
}

/* ── toy pictures: each kind in its colour (raw wood when -1), about (x, y), s its half width ── */
static cw_color paint_col(int c, float a) {
  if (c < 0) return rgba(0.86f, 0.66f, 0.42f, a);
  cw_color k = cw_hex(PAINT_HEX[c]);
  k.a = a;
  return k;
}
static void wheel_icon(float x, float y, float r, cw_color hub, float a) {
  cw_r2d_circle(cw_v2(x, y), r, 16, rgba(0.1f, 0.09f, 0.1f, a));
  cw_r2d_circle(cw_v2(x, y), r * 0.55f, 12, hub);
  cw_r2d_circle(cw_v2(x, y), r * 0.2f, 8, rgba(0.95f, 0.78f, 0.3f, a));
}
static void toy_icon(int kind, int color, float x, float y, float s, float a) {
  cw_color c = paint_col(color, a), d = darker(c, 0.6f), ink = rgba(0.12f, 0.06f, 0.05f, a), gold = rgba(0.95f, 0.75f, 0.25f, a), glass = rgba(0.75f, 0.9f, 1, a);
  switch (kind) {
  case TOY_TRAIN:
    cw_r2d_round_rect(cw_rect_make(x - s, y + s * 0.15f, s * 2, s * 0.22f), s * 0.08f, 4, d);
    cw_r2d_round_rect(cw_rect_make(x - s * 0.35f, y - s * 0.4f, s * 1.3f, s * 0.6f), s * 0.28f, 8, c);
    cw_r2d_round_rect(cw_rect_make(x - s * 0.95f, y - s * 0.7f, s * 0.62f, s * 0.92f), s * 0.08f, 4, c);
    cw_r2d_round_rect(cw_rect_make(x - s * 1.02f, y - s * 0.82f, s * 0.76f, s * 0.16f), s * 0.06f, 4, ink);
    cw_r2d_round_rect(cw_rect_make(x - s * 0.82f, y - s * 0.55f, s * 0.36f, s * 0.3f), s * 0.05f, 4, glass);
    cw_r2d_round_rect(cw_rect_make(x + s * 0.5f, y - s * 0.85f, s * 0.24f, s * 0.48f), s * 0.05f, 4, d);
    cw_r2d_rect(cw_rect_make(x - s * 0.05f, y - s * 0.4f, s * 0.08f, s * 0.6f), gold);
    for (int k = 0; k < 3; k++) wheel_icon(x - s * 0.62f + (float)k * s * 0.6f, y + s * 0.45f, s * (k ? 0.24f : 0.28f), c, a);
    break;
  case TOY_TEDDY:
    cw_r2d_circle(cw_v2(x, y + s * 0.3f), s * 0.6f, 20, c);
    cw_r2d_circle(cw_v2(x - s * 0.52f, y + s * 0.75f), s * 0.25f, 12, c);
    cw_r2d_circle(cw_v2(x + s * 0.52f, y + s * 0.75f), s * 0.25f, 12, c);
    cw_r2d_circle(cw_v2(x - s * 0.62f, y + s * 0.1f), s * 0.2f, 12, c);
    cw_r2d_circle(cw_v2(x + s * 0.62f, y + s * 0.1f), s * 0.2f, 12, c);
    cw_r2d_circle(cw_v2(x - s * 0.42f, y - s * 0.82f), s * 0.2f, 12, c);
    cw_r2d_circle(cw_v2(x + s * 0.42f, y - s * 0.82f), s * 0.2f, 12, c);
    cw_r2d_circle(cw_v2(x, y - s * 0.45f), s * 0.5f, 20, c);
    cw_r2d_circle(cw_v2(x, y + s * 0.35f), s * 0.33f, 16, rgba(0.98f, 0.9f, 0.78f, a));
    cw_r2d_circle(cw_v2(x, y - s * 0.3f), s * 0.2f, 12, rgba(0.98f, 0.9f, 0.78f, a));
    cw_r2d_circle(cw_v2(x - s * 0.18f, y - s * 0.55f), s * 0.07f, 8, ink);
    cw_r2d_circle(cw_v2(x + s * 0.18f, y - s * 0.55f), s * 0.07f, 8, ink);
    cw_r2d_circle(cw_v2(x, y - s * 0.36f), s * 0.08f, 8, ink);
    break;
  case TOY_CAR:
    cw_r2d_round_rect(cw_rect_make(x - s * 0.45f, y - s * 0.6f, s * 0.95f, s * 0.6f), s * 0.25f, 8, c);
    cw_r2d_round_rect(cw_rect_make(x - s * 0.35f, y - s * 0.48f, s * 0.35f, s * 0.32f), s * 0.08f, 6, glass);
    cw_r2d_round_rect(cw_rect_make(x + s * 0.05f, y - s * 0.48f, s * 0.35f, s * 0.32f), s * 0.08f, 6, glass);
    cw_r2d_round_rect(cw_rect_make(x - s, y - s * 0.15f, s * 2, s * 0.55f), s * 0.25f, 8, c);
    cw_r2d_circle(cw_v2(x + s * 0.9f, y), s * 0.1f, 8, rgba(1, 0.95f, 0.7f, a));
    wheel_icon(x - s * 0.55f, y + s * 0.42f, s * 0.27f, c, a);
    wheel_icon(x + s * 0.55f, y + s * 0.42f, s * 0.27f, c, a);
    break;
  default: { /* a rocket standing up */
    cw_vec2 fin_l[3] = { cw_v2(x - s * 0.3f, y + s * 0.1f), cw_v2(x - s * 0.75f, y + s * 0.85f), cw_v2(x - s * 0.3f, y + s * 0.7f) };
    cw_vec2 fin_r[3] = { cw_v2(x + s * 0.3f, y + s * 0.1f), cw_v2(x + s * 0.3f, y + s * 0.7f), cw_v2(x + s * 0.75f, y + s * 0.85f) };
    cw_r2d_polygon(fin_l, 3, d);
    cw_r2d_polygon(fin_r, 3, d);
    cw_vec2 body[8] = { cw_v2(x, y - s), cw_v2(x + s * 0.22f, y - s * 0.75f), cw_v2(x + s * 0.36f, y - s * 0.3f), cw_v2(x + s * 0.36f, y + s * 0.6f),
                        cw_v2(x - s * 0.36f, y + s * 0.6f), cw_v2(x - s * 0.36f, y - s * 0.3f), cw_v2(x - s * 0.22f, y - s * 0.75f), cw_v2(x, y - s) };
    cw_r2d_fan(cw_v2(x, y), body, 8, true, c);
    cw_r2d_circle(cw_v2(x, y - s * 0.2f), s * 0.17f, 14, gold);
    cw_r2d_circle(cw_v2(x, y - s * 0.2f), s * 0.11f, 12, glass);
    cw_r2d_round_rect(cw_rect_make(x - s * 0.22f, y + s * 0.6f, s * 0.44f, s * 0.18f), s * 0.05f, 4, rgba(0.25f, 0.25f, 0.28f, a));
    break;
  }
  }
}
/* a present picture: a box in the colour, a white ribbon and a bow */
static void present_icon(int color, float x, float y, float s, float a) {
  cw_color p = paint_col(color, a), r = rgba(1, 0.97f, 0.9f, a);
  cw_r2d_round_rect(cw_rect_make(x - s, y - s * 0.7f, s * 2, s * 1.6f), s * 0.16f, 6, p);
  cw_r2d_rect(cw_rect_make(x - s * 0.14f, y - s * 0.7f, s * 0.28f, s * 1.6f), r);
  cw_r2d_rect(cw_rect_make(x - s, y - s * 0.05f, s * 2, s * 0.26f), r);
  cw_r2d_circle_lines(cw_v2(x - s * 0.3f, y - s * 0.9f), s * 0.26f, s * 0.12f, 12, r);
  cw_r2d_circle_lines(cw_v2(x + s * 0.3f, y - s * 0.9f), s * 0.26f, s * 0.12f, 12, r);
}
static void hammer_icon(float x, float y, float s, float a) {
  cw_r2d_line(cw_v2(x - s * 0.6f, y + s * 0.7f), cw_v2(x + s * 0.3f, y - s * 0.3f), s * 0.22f, rgba(0.75f, 0.5f, 0.28f, a));
  cw_vec2 h[4] = { cw_v2(x - s * 0.05f, y - s * 0.85f), cw_v2(x + s * 0.85f, y + s * 0.05f), cw_v2(x + s * 0.6f, y + s * 0.3f), cw_v2(x - s * 0.3f, y - s * 0.6f) };
  cw_r2d_polygon(h, 4, rgba(0.45f, 0.5f, 0.56f, a));
}
static void brush_icon(int color, float x, float y, float s, float a) {
  cw_r2d_circle(cw_v2(x + s * 0.2f, y + s * 0.45f), s * 0.42f, 16, paint_col(color, a));
  cw_r2d_line(cw_v2(x - s * 0.6f, y - s * 0.7f), cw_v2(x, y - s * 0.05f), s * 0.18f, rgba(0.75f, 0.5f, 0.28f, a));
  cw_r2d_round_rect(cw_rect_make(x - s * 0.15f, y - s * 0.2f, s * 0.42f, s * 0.42f), s * 0.1f, 4, rgba(0.75f, 0.77f, 0.8f, a));
}

static bool cell_screen(const sim *s, int cell, float y, cw_vec2 cs, cw_vec2 *out) {
  float x = cell_x(cell);
  int bo = sim_booth_at(s, cell);
  if (bo >= 0) x = s->bo[bo].x;
  return world_point_on_screen((t3_vec3){ x, y, cell_z(cell) }, cs, out);
}

/* a progress ring over a station: gold on a dark disc */
static void ring(cw_vec2 p, float r, float k, cw_color c, float u) {
  cw_r2d_circle(p, r + 5 * u, 24, rgba(0.15f, 0.05f, 0.03f, 0.75f));
  cw_r2d_arc(p, r - 6 * u, r, -PI_F * 0.5f, -PI_F * 0.5f + 2 * PI_F * k, 32, c);
}

/* ── the night's HUD ── */
static void draw_orders(const sim *s, cw_vec2 cs) {
  float u = cs.y / 1080.0f, W = cs.x;
  float cw = 150 * u, ch = 126 * u, gap = 14 * u;
  float bw = cw * MAXORD + gap * (MAXORD - 1) + 40 * u, bx = W * 0.5f - bw * 0.5f, by = 10 * u;
  panel(cw_rect_make(bx, by, bw, ch + 28 * u), 26 * u, WOOD, rgba(0.95f, 0.75f, 0.3f, 1), 1);
  H.board_box[0] = (int32_t)(bx / u), H.board_box[1] = (int32_t)(by / u), H.board_box[2] = (int32_t)((bx + bw) / u), H.board_box[3] = (int32_t)((by + ch + 28 * u) / u);
  float cards = 0;
  for (int k = 0; k < MAXORD; k++) {
    float x = bx + 20 * u + (float)k * (cw + gap), y = by + 14 * u;
    H.card_in[k] = fmaxf(0, H.card_in[k] - 1.0f / 60 * 2.5f);
    H.card_out[k] = fmaxf(0, H.card_out[k] - 1.0f / 60 * 1.6f);
    const order *o = &s->o[k];
    H.orders_dbg[k * 2] = o->live ? o->kind : -1, H.orders_dbg[k * 2 + 1] = o->live ? o->color : -1;
    /* an empty slot: a dim outline */
    cw_r2d_round_rect(cw_rect_make(x, y, cw, ch), 18 * u, 8, rgba(0.18f, 0.06f, 0.04f, 0.6f));
    float out = H.card_out[k];
    const order *show = o->live ? o : (out > 0 && H.card_last[k].live ? &H.card_last[k] : NULL);
    if (!show) continue;
    /* swells in (a new order) and lifts away golden (a filled one); its scale eases, never blinks */
    float in = H.card_in[k], sc = 1 + 0.18f * sinf(in * PI_F), a = 1;
    if (!o->live) a = out, sc = 1 + 0.25f * (1 - out);
    cards += a * (1 + in * 0.2f);
    cw_rect r = cw_rect_make(x + cw * 0.5f * (1 - sc), y + ch * 0.5f * (1 - sc) - (o->live ? 0 : (1 - out) * 30 * u), cw * sc, ch * sc);
    cw_r2d_round_rect(r, 18 * u, 8, o->live ? with_a(CREAM, a) : rgba(1, 0.86f, 0.4f, a));
    toy_icon(show->kind, show->color, r.x + r.w * 0.5f, r.y + r.h * 0.44f, 40 * u * sc, a);
    if (o->live) {
      /* the fast bonus: a gold bar under the toy that runs down */
      float f = 1 - (float)o->age / (float)o->fast;
      if (f > 0) {
        cw_r2d_round_rect(cw_rect_make(r.x + 16 * u, r.y + r.h - 20 * u, r.w - 32 * u, 9 * u), 4 * u, 4, rgba(0.3f, 0.12f, 0.08f, 0.35f));
        cw_r2d_round_rect(cw_rect_make(r.x + 16 * u, r.y + r.h - 20 * u, (r.w - 32 * u) * f, 9 * u), 4 * u, 4, rgba(0.95f, 0.66f, 0.08f, 1));
      }
    } else star(r.x + r.w - 24 * u, r.y + 24 * u, 18 * u, rgba(1, 0.8f, 0.15f, a), 0);
  }
  hud_flash(FL_CARDS, fminf(1, cards / MAXORD));
}

static void draw_stars(const sim *s, cw_vec2 cs) {
  float u = cs.y / 1080.0f;
  cw_rect r = cw_rect_make(18 * u, 14 * u, 380 * u, 120 * u);
  panel(r, 26 * u, WOOD, rgba(0.95f, 0.75f, 0.3f, 1), 1);
  int got = sim_stars_for(s, s->score);
  for (int k = 0; k < 3; k++) {
    H.star_pop[k] = fmaxf(0, H.star_pop[k] - 1.0f / 60 * 1.8f);
    float x = r.x + 62 * u + (float)k * 84 * u, y = r.y + 52 * u, rr = 34 * u * (1 + 0.3f * sinf(H.star_pop[k] * PI_F));
    if (k < got) star(x, y, rr, rgba(1, 0.8f, 0.15f, 1), 0);
    else star_empty(x, y, rr, 1);
  }
  /* the bar toward the next star */
  int need0 = got > 0 ? sim_star_need(s, got - 1) : 0, need1 = got < 3 ? sim_star_need(s, got) : need0;
  float f = got >= 3 ? 1 : (float)(s->score - need0) / (float)(need1 - need0 > 0 ? need1 - need0 : 1);
  cw_rect bar = cw_rect_make(r.x + 26 * u, r.y + 94 * u, 250 * u, 14 * u);
  cw_r2d_round_rect(bar, 7 * u, 6, rgba(0.12f, 0.04f, 0.03f, 0.8f));
  cw_r2d_round_rect(cw_rect_make(bar.x, bar.y, bar.w * cw_clampf(f, 0.02f, 1), bar.h), 7 * u, 6, rgba(1, 0.75f, 0.12f, 1));
  char b[16];
  snprintf(b, sizeof b, "%d", s->score);
  H.score_pop = fmaxf(0, H.score_pop - 1.0f / 60 * 2);
  float sz = 52 * u * (1 + 0.2f * sinf(H.score_pop * PI_F));
  text(F_TITLE, b, r.x + r.w - 24 * u, r.y + 60 * u - sz * 0.5f, sz, CREAM, CW_ALIGN_RIGHT, 0);
  /* a "+15" lifting off the score */
  if (H.pop_t >= 0) {
    H.pop_t += 1.0f / 60;
    if (H.pop_t > 1.2f) H.pop_t = -1;
    else {
      float a = H.pop_t < 0.2f ? H.pop_t / 0.2f : 1 - (H.pop_t - 0.2f) / 1.0f;
      snprintf(b, sizeof b, "+%d", H.pop_value);
      text(F_TITLE, b, r.x + r.w + 18 * u, r.y + 40 * u - H.pop_t * 30 * u, 44 * u, rgba(1, 0.85f, 0.3f, a), CW_ALIGN_LEFT, 5 * u);
    }
  }
}

static void draw_clock(const sim *s, cw_vec2 cs) {
  float u = cs.y / 1080.0f, W = cs.x;
  cw_rect r = cw_rect_make(W - 398 * u, 14 * u, 380 * u, 120 * u);
  panel(r, 26 * u, rgba(0.06f, 0.1f, 0.28f, 0.94f), rgba(0.95f, 0.75f, 0.3f, 1), 1);
  /* the sky: the sleigh flies from the left to the moon as the night runs out */
  int total = s->clock + (s->state == ST_PLAY ? s->tick : 0);
  (void)total;
  float f = s->state == ST_COUNT ? 0 : 1 - (float)s->clock / (float)(s->clock + s->state_ticks + 1);
  if (s->state == ST_END) f = 1;
  float x0 = r.x + 34 * u, x1 = r.x + 150 * u, y = r.y + 62 * u; /* the moon clear of the widest time, 0:00 */
  for (int k = 0; k < 9; k++) cw_r2d_circle(cw_v2(x0 + (x1 - x0) * (float)k / 8, y + 22 * u), 2.5f * u, 6, rgba(1, 0.9f, 0.6f, 0.5f));
  cw_r2d_circle(cw_v2(x1 + 22 * u, y - 10 * u), 26 * u, 20, rgba(1, 0.96f, 0.8f, 1));
  cw_r2d_circle(cw_v2(x1 + 32 * u, y - 16 * u), 24 * u, 20, rgba(0.06f, 0.1f, 0.28f, 1));
  float sx = x0 + (x1 - x0) * f, sy = y + 10 * u - sinf(f * PI_F) * 26 * u;
  cw_r2d_round_rect(cw_rect_make(sx - 22 * u, sy - 10 * u, 40 * u, 20 * u), 8 * u, 6, rgba(0.85f, 0.1f, 0.12f, 1));
  cw_r2d_line(cw_v2(sx - 26 * u, sy + 14 * u), cw_v2(sx + 24 * u, sy + 14 * u), 4 * u, rgba(1, 0.8f, 0.3f, 1));
  int secs = (s->clock + TICK_HZ - 1) / TICK_HZ;
  if (s->state == ST_COUNT) secs = (s->clock + TICK_HZ - 1) / TICK_HZ;
  char b[16];
  snprintf(b, sizeof b, "%d:%02d", secs / 60, secs % 60);
  bool hurry = s->state == ST_PLAY && secs <= 10;
  text(F_TITLE, b, r.x + r.w - 22 * u, r.y + 30 * u, 56 * u, hurry ? rgba(1, 0.85f, 0.4f, 1) : WHITE, CW_ALIGN_RIGHT, 0);
}

/* the button bubble over a person's elf: what the button does at what it faces */
static void elf_bubbles(const sim *s, cw_vec2 cs) {
  float u = cs.y / 1080.0f;
  for (int i = 0; i < MAXP; i++) { H.cue_prompt[i] = 0, H.cue_elf[i * 2] = H.cue_elf[i * 2 + 1] = -1; }
  for (int i = 0; i < s->players; i++) {
    cw_vec2 h;
    if (!world_elf_head(i, cs, &h)) continue;
    H.cue_elf[i * 2] = (int32_t)(h.x / u), H.cue_elf[i * 2 + 1] = (int32_t)(h.y / u);
    if (G.cpu[i] >= 0) {
      /* a computer elf: a small tag */
      cw_vec2 sz = cw_v2(cw_font_measure(F_BOLD, "CPU", &(cw_text_style){ .size = 20 * u }).width, 24 * u);
      cw_rect rr = cw_rect_make(h.x - sz.x * 0.5f - 8 * u, h.y - 30 * u, sz.x + 16 * u, 27 * u);
      cw_r2d_round_rect(rr, 12 * u, 6, chip_col(i, 0.95f));
      text(F_BOLD, "CPU", h.x, rr.y + 2 * u, 20 * u, chip_ink(i, 1), CW_ALIGN_CENTER, 0);
      continue;
    }
    if (s->state != ST_PLAY) continue;
    { const char *nc = cw_test_env("WS_NO_CUES"); if (nc && *nc && strcmp(nc, "0") != 0) continue; }
    const elf *e = &s->e[i];
    const char *line = NULL;
    int kind = 0;
    if (e->target_act == ACT_GRAB || e->target_act == ACT_PUT) line = "{grab}", kind = 1;
    else if (e->target_act == ACT_WORK && e->hold < 0) line = e->work_t > 0 ? "{work}" : "hold {work}", kind = 2;
    /* a person's seat chip, the bubble over it */
    cw_r2d_circle(cw_v2(h.x, h.y - 14 * u), 12 * u, 14, seat_col(i, 1));
    cw_r2d_circle_lines(cw_v2(h.x, h.y - 14 * u), 12 * u, 3 * u, 14, rgba(1, 1, 1, 1));
    if (!line) continue;
    H.cue_prompt[i] = kind;
    cw_vec2 sz = cw_prompt_text_size(F_BOLD, line, i, 36 * u);
    float pulse = e->work_t > 0 ? 1 + 0.06f * sinf(H.t * 18) : 1;
    cw_rect rr = cw_rect_make(h.x - sz.x * 0.5f - 16 * u, h.y - 40 * u - sz.y - 18 * u, sz.x + 32 * u, sz.y + 16 * u);
    rr.x -= rr.w * (pulse - 1) * 0.5f, rr.w *= pulse;
    panel(rr, 18 * u, rgba(0.07f, 0.12f, 0.32f, 0.94f), seat_col(i, 1), 1);
    cw_vec2 tip[3] = { cw_v2(h.x - 10 * u, rr.y + rr.h - 1), cw_v2(h.x + 10 * u, rr.y + rr.h - 1), cw_v2(h.x, rr.y + rr.h + 12 * u) };
    cw_r2d_polygon(tip, 3, rgba(0.07f, 0.12f, 0.32f, 0.94f));
    cw_prompt_text(F_BOLD, line, i, cw_v2(h.x, rr.y + 8 * u), 36 * u, WHITE, CW_ALIGN_CENTER);
  }
}

/* progress over the stations: hammering, painting, wrapping, a chute's bangs; a jammed chute's warning */
static void station_rings(const sim *s, cw_vec2 cs) {
  float u = cs.y / 1080.0f;
  for (int c = 0; c < GW * GH; c++) {
    int ti = s->cell_toy[c];
    if (ti < 0) continue;
    const toy *t = &s->t[ti];
    float k = -1;
    cw_color col = rgba(1, 0.78f, 0.2f, 1);
    if (s->cell[c] == C_BENCH && t->stage == STG_PARTS && t->hits > 0) k = (float)t->hits / HAMMER_HITS;
    if (s->cell[c] == C_WRAP && t->stage == STG_PAINTED && t->hits > 0) k = (float)t->hits / WRAP_FOLDS, col = paint_col(t->color, 1);
    cw_vec2 p;
    if (k > 0 && world_point_on_screen((t3_vec3){ cell_x(c) + 0.55f, 1.15f, cell_z(c) + 0.1f }, cs, &p)) ring(p, 26 * u, k, col, u); /* beside the station, clear of the elf at work */
  }
  for (int b = 0; b < s->nbooths; b++) {
    int ti = s->bo[b].toy;
    if (ti < 0) continue;
    const toy *t = &s->t[ti];
    bool done = t->stage == STG_PAINTED && t->color == s->bo[b].color;
    cw_vec2 p;
    if (!world_point_on_screen((t3_vec3){ s->bo[b].x, 2.35f, sim_booth_z(s, b) }, cs, &p)) continue;
    if (done) {
      /* done: a gold tick in a cream disc */
      cw_r2d_circle(p, 26 * u, 20, CREAM);
      cw_r2d_line(cw_v2(p.x - 12 * u, p.y), cw_v2(p.x - 3 * u, p.y + 10 * u), 7 * u, rgba(0.15f, 0.55f, 0.2f, 1));
      cw_r2d_line(cw_v2(p.x - 3 * u, p.y + 10 * u), cw_v2(p.x + 14 * u, p.y - 10 * u), 7 * u, rgba(0.15f, 0.55f, 0.2f, 1));
    } else ring(p, 26 * u, (float)t->paint / PAINT_TICKS, paint_col(s->bo[b].color, 1), u);
  }
  for (int k = 0; k < s->nchutes; k++) {
    if (!s->ch[k].jammed) continue;
    cw_vec2 p;
    if (!cell_screen(s, s->ch[k].box, 1.7f, cs, &p)) continue;
    /* a jam: a hammer in a red disc that swells and settles, and the bangs so far */
    float sw = 1 + 0.1f * sinf(H.t * 4);
    cw_r2d_circle(p, 34 * u * sw, 24, rgba(0.8f, 0.12f, 0.08f, 0.95f));
    cw_r2d_circle_lines(p, 34 * u * sw, 4 * u, 24, CREAM);
    hammer_icon(p.x, p.y, 20 * u, 1);
    if (s->ch[k].bangs) cw_r2d_arc(p, 38 * u, 44 * u, -PI_F * 0.5f, -PI_F * 0.5f + 2 * PI_F * (float)s->ch[k].bangs / UNJAM_BANGS, 32, rgba(1, 0.8f, 0.2f, 1));
  }
}

/* belts about to turn round and the paint shop about to move: round arrows over them, swelling gently */
static void warnings(const sim *s, cw_vec2 cs) {
  float u = cs.y / 1080.0f, warn = 0;
  for (int b = 0; b < s->nbelts; b++) {
    if (!s->b[b].flips || s->state != ST_PLAY || s->b[b].flip_t > 150) continue;
    const belt *bl = &s->b[b];
    cw_vec2 p;
    if (!cell_screen(s, bl->cell[bl->n / 2], 1.2f, cs, &p)) continue;
    float k = 1 - (float)bl->flip_t / 150.0f, a = sinf(k * PI_F);
    warn = fmaxf(warn, a);
    cw_r2d_circle(p, 34 * u, 24, rgba(0.95f, 0.7f, 0.1f, 0.9f * a));
    cw_r2d_arc(p, 16 * u, 23 * u, 0.3f, PI_F - 0.3f, 16, rgba(0.2f, 0.07f, 0.03f, a));
    cw_r2d_arc(p, 16 * u, 23 * u, PI_F + 0.3f, 2 * PI_F - 0.3f, 16, rgba(0.2f, 0.07f, 0.03f, a));
    cw_vec2 t1[3] = { cw_v2(p.x + 26 * u, p.y - 4 * u), cw_v2(p.x + 12 * u, p.y - 4 * u), cw_v2(p.x + 19 * u, p.y + 8 * u) };
    cw_vec2 t2[3] = { cw_v2(p.x - 26 * u, p.y + 4 * u), cw_v2(p.x - 12 * u, p.y + 4 * u), cw_v2(p.x - 19 * u, p.y - 8 * u) };
    cw_r2d_polygon(t1, 3, rgba(0.2f, 0.07f, 0.03f, a));
    cw_r2d_polygon(t2, 3, rgba(0.2f, 0.07f, 0.03f, a));
  }
  if (NIGHT[s->night].shop_ticks && s->state == ST_PLAY && (s->shop_t < 150 || s->shop_move)) {
    float k = s->shop_move ? 1 : 1 - (float)s->shop_t / 150.0f, a = s->shop_move ? 1 : sinf(k * PI_F * 0.5f);
    float mid = 0;
    for (int b = 0; b < s->nbooths; b++) mid += s->bo[b].x;
    mid /= (float)(s->nbooths ? s->nbooths : 1);
    cw_vec2 p;
    if (world_point_on_screen((t3_vec3){ mid, 0.35f, cell_z(s->bo[0].cell_a) + 0.85f }, cs, &p)) { /* on the floor in front of the rail */
      float dir = s->shop_bay ? 1.0f : -1.0f;
      if (!s->shop_move) dir = -dir;
      warn = fmaxf(warn, a);
      cw_r2d_round_rect(cw_rect_make(p.x - 60 * u, p.y - 26 * u, 120 * u, 52 * u), 26 * u, 10, rgba(0.95f, 0.7f, 0.1f, 0.9f * a));
      cw_vec2 tri[3] = { cw_v2(p.x + dir * 44 * u, p.y), cw_v2(p.x + dir * 14 * u, p.y - 18 * u), cw_v2(p.x + dir * 14 * u, p.y + 18 * u) };
      cw_r2d_rect(cw_rect_make(p.x - (dir > 0 ? 36 : -14) * u, p.y - 7 * u, 22 * u, 14 * u), rgba(0.2f, 0.07f, 0.03f, a));
      cw_r2d_polygon(tri, 3, rgba(0.2f, 0.07f, 0.03f, a));
      brush_icon(s->bo[0].color, p.x - dir * 34 * u, p.y, 14 * u, a);
    }
  }
  hud_flash(FL_WARN, warn);
}

static void draw_count(const sim *s, cw_vec2 cs) {
  float u = cs.y / 1080.0f, W = cs.x;
  float a = 0;
  const char *word = NULL;
  char b[16];
  if (s->state == ST_COUNT && !s->hold) {
    int left = 3 - s->state_ticks / TICK_HZ;
    float f = (float)(s->state_ticks % TICK_HZ) / TICK_HZ;
    a = cw_clampf(1.15f - f, 0, 1);
    snprintf(b, sizeof b, "%d", left);
    word = b;
  } else if (H.go_t >= 0 && H.go_t < 70) {
    float f = (float)H.go_t / 70;
    a = f < 0.2f ? f / 0.2f : 1 - (f - 0.2f) / 0.8f;
    word = "Go!";
  }
  hud_flash(FL_COUNT, word ? a : 0);
  if (!word || a <= 0) return;
  /* big in the middle of the floor: nothing can be done there before Go, and "Go!" fades in about a second */
  float sz = 170 * u;
  text(F_TITLE, word, W * 0.5f, 450 * u, sz, rgba(1, 0.88f, 0.35f, a), CW_ALIGN_CENTER, 17 * u);
}

static void draw_end(cw_vec2 cs) {
  if (H.end_t < 0) { hud_flash(FL_BANNER, 0); return; }
  H.end_t += 1.0f / 60;
  float u = cs.y / 1080.0f, W = cs.x;
  float a = fminf(1, H.end_t / 0.4f) * fminf(1, fmaxf(0, (4.8f - H.end_t) / 0.6f));
  hud_flash(FL_BANNER, a);
  if (a <= 0) return;
  cw_rect r = cw_rect_make(W * 0.5f - 330 * u, 160 * u, 660 * u, 110 * u);
  panel(r, 40 * u, rgba(0.62f, 0.07f, 0.08f, 0.95f), rgba(0.95f, 0.75f, 0.3f, 1), a);
  text(F_TITLE, "Sleigh away!", W * 0.5f, r.y + 14 * u, 76 * u, rgba(1, 0.95f, 0.85f, a), CW_ALIGN_CENTER, 0);
}

void hud_draw_play(cw_vec2 cs) {
  H.t += 1.0f / 60;
  const sim *s = &G.S;
  station_rings(s, cs);
  warnings(s, cs);
  elf_bubbles(s, cs);
  draw_orders(s, cs);
  draw_stars(s, cs);
  draw_clock(s, cs);
  draw_count(s, cs);
  draw_end(cs);
  float u = cs.y / 1080.0f;
  for (int i = 0; i < MAXP; i++) {
    H.cue_cell[i] = G.human[i] ? G.cue[i] : -1;
    cw_vec2 p = { -1, -1 };
    if (G.cue[i] >= 0 && G.human[i]) cell_screen(s, G.cue[i], 1.5f, cs, &p);
    H.cue_arrow[i * 2] = (int32_t)(p.x / u), H.cue_arrow[i * 2 + 1] = (int32_t)(p.y / u);
  }
}

/* ── the ready card: the toy's road in pictures, the night picker, who is ready ── */
void hud_draw_ready(cw_vec2 cs) {
  H.t += 1.0f / 60;
  H.ready_shown++;
  float u = cs.y / 1080.0f, W = cs.x;
  const sim *s = &G.S;
  elf_bubbles(s, cs);
  cw_rect r = cw_rect_make(W * 0.5f - 600 * u, 14 * u, 1200 * u, 250 * u);
  panel(r, 34 * u, WOOD, rgba(0.95f, 0.75f, 0.3f, 1), 1);
  char b[64];
  snprintf(b, sizeof b, "Night %d: %s", G.night_pick + 1, NIGHT[G.night_pick].name);
  text(F_TITLE, b, W * 0.5f, r.y + 12 * u, 54 * u, CREAM, CW_ALIGN_CENTER, 0);
  /* the night picker's arrows and the stars won on it */
  cw_prompt_text(F_BOLD, "{move_left|move_right}", -1, cw_v2(r.x + 40 * u, r.y + 22 * u), 34 * u, CREAM, CW_ALIGN_LEFT);
  for (int k = 0; k < 3; k++) {
    float x = r.x + r.w - 150 * u + (float)k * 46 * u, y = r.y + 44 * u;
    if (k < G.best_stars[G.night_pick]) star(x, y, 19 * u, rgba(1, 0.8f, 0.15f, 1), 0);
    else star_empty(x, y, 19 * u, 1);
  }
  /* the road: a tray of parts, hammer, paint, wrap, the sleigh, with arrows between */
  float y = r.y + 150 * u, x = r.x + 110 * u, step = 245 * u;
  int kind = (int)(H.t / 2) % NIGHT[G.night_pick].kinds, color = (int)(H.t / 2 + 1) % NIGHT[G.night_pick].colors;
  for (int k = 0; k < 5; k++) {
    float cx = x + (float)k * step;
    cw_r2d_circle(cw_v2(cx, y), 58 * u, 28, rgba(0.99f, 0.95f, 0.86f, 0.12f));
    switch (k) {
    case 0: toy_icon(kind, -1, cx, y - 4 * u, 34 * u, 1); break;
    case 1: toy_icon(kind, -1, cx + 10 * u, y + 8 * u, 28 * u, 1); hammer_icon(cx - 26 * u, y - 22 * u, 24 * u, 1); break;
    case 2: toy_icon(kind, color, cx + 10 * u, y + 8 * u, 28 * u, 1); brush_icon(color, cx - 30 * u, y - 20 * u, 22 * u, 1); break;
    case 3: present_icon(color, cx, y + 6 * u, 34 * u, 1); break;
    default: /* the sleigh */
      cw_r2d_round_rect(cw_rect_make(cx - 44 * u, y - 18 * u, 80 * u, 40 * u), 14 * u, 8, rgba(0.85f, 0.1f, 0.12f, 1));
      cw_r2d_line(cw_v2(cx - 50 * u, y + 30 * u), cw_v2(cx + 50 * u, y + 30 * u), 6 * u, rgba(1, 0.8f, 0.3f, 1));
      present_icon(color, cx - 6 * u, y - 30 * u, 16 * u, 1);
      break;
    }
    if (k < 4) {
      cw_vec2 tri[3] = { cw_v2(cx + step * 0.5f + 14 * u, y), cw_v2(cx + step * 0.5f - 8 * u, y - 16 * u), cw_v2(cx + step * 0.5f - 8 * u, y + 16 * u) };
      cw_r2d_polygon(tri, 3, rgba(1, 0.8f, 0.3f, 1));
    }
  }
  cw_prompt_text(F_BOLD, "{grab}", -1, cw_v2(x + step * 0.5f, y + 62 * u), 30 * u, CREAM, CW_ALIGN_CENTER);
  cw_prompt_text(F_BOLD, "hold {work}", -1, cw_v2(x + step * 1.0f, y + 62 * u), 30 * u, CREAM, CW_ALIGN_CENTER);
  cw_prompt_text(F_BOLD, "{grab}", -1, cw_v2(x + step * 2.0f, y + 62 * u), 30 * u, CREAM, CW_ALIGN_CENTER);
  cw_prompt_text(F_BOLD, "hold {work}", -1, cw_v2(x + step * 3.0f, y + 62 * u), 30 * u, CREAM, CW_ALIGN_CENTER);
  cw_prompt_text(F_BOLD, "{grab}", -1, cw_v2(x + step * 4.0f, y + 62 * u), 30 * u, CREAM, CW_ALIGN_CENTER);
  /* each person: ready or not, over their elf */
  for (int i = 0; i < s->players; i++) {
    if (G.cpu[i] >= 0) continue;
    cw_vec2 h;
    if (!world_elf_head(i, cs, &h)) continue;
    bool rd = G.ready[i];
    const char *line = rd ? "Ready!" : "{grab} ready";
    cw_vec2 sz = rd ? cw_v2(cw_font_measure(F_BOLD, line, &(cw_text_style){ .size = 34 * u }).width, 40 * u) : cw_prompt_text_size(F_BOLD, line, i, 34 * u);
    cw_rect rr = cw_rect_make(h.x - sz.x * 0.5f - 16 * u, h.y - 70 * u - sz.y, sz.x + 32 * u, sz.y + 16 * u);
    panel(rr, 18 * u, rd ? chip_col(i, 1) : rgba(0.07f, 0.12f, 0.32f, 0.94f), seat_col(i, 1), 1);
    if (rd) text(F_BOLD, line, h.x, rr.y + 8 * u, 34 * u, chip_ink(i, 1), CW_ALIGN_CENTER, 0);
    else cw_prompt_text(F_BOLD, line, i, cw_v2(h.x, rr.y + 8 * u), 34 * u, WHITE, CW_ALIGN_CENTER), H.cue_prompt[i] = 3;
  }
}

/* ── the results ── */
static void award_icon(int a, float x, float y, float s) {
  switch (a) {
  case AWARD_HAMMER: hammer_icon(x, y, s, 1); break;
  case AWARD_PAINT: brush_icon(COL_RED, x, y, s, 1); break;
  case AWARD_WRAP: present_icon(COL_BLUE, x, y + s * 0.1f, s * 0.8f, 1); break;
  case AWARD_SLEIGH: cw_r2d_round_rect(cw_rect_make(x - s, y - s * 0.4f, s * 1.8f, s * 0.9f), s * 0.3f, 8, rgba(0.85f, 0.1f, 0.12f, 1)); cw_r2d_line(cw_v2(x - s * 1.1f, y + s * 0.7f), cw_v2(x + s, y + s * 0.7f), s * 0.15f, rgba(1, 0.8f, 0.3f, 1)); break;
  case AWARD_FIXER: cw_r2d_circle(cw_v2(x, y), s * 0.9f, 16, rgba(0.55f, 0.58f, 0.62f, 1)); hammer_icon(x, y, s * 0.6f, 1); break;
  default: star(x, y, s, rgba(1, 0.8f, 0.15f, 1), 0); break;
  }
}
void hud_draw_results(cw_vec2 cs) {
  H.t += 1.0f / 60;
  H.results_shown++;
  float u = cs.y / 1080.0f, W = cs.x;
  const sim *s = &G.S;
  (void)W;
  cw_rect r = cw_rect_make(50 * u, 60 * u, 1000 * u, 760 * u); /* the left: the elves wave the sleigh off on the right */
  const float CX = r.x + r.w * 0.5f;
  panel(r, 40 * u, WOOD, rgba(0.95f, 0.75f, 0.3f, 1), 1);
  const char *head = s->stars >= 3 ? "Super night!" : s->stars == 2 ? "Great night!" : s->stars == 1 ? "Good night!" : "Try again!";
  text(F_TITLE, head, CX, r.y + 24 * u, 80 * u, CREAM, CW_ALIGN_CENTER, 0);
  for (int k = 0; k < 3; k++) {
    float t = cw_clampf((float)G.mode_ticks / 60.0f - 0.4f - 0.35f * (float)k, 0, 1);
    float sc = t <= 0 ? 0 : 1 + 0.4f * sinf(fminf(1, t * 2) * PI_F);
    float x = CX + (float)(k - 1) * 150 * u, y = r.y + 200 * u + (k == 1 ? -16 * u : 0);
    if (k < s->stars && t > 0) star(x, y, 62 * u * sc, rgba(1, 0.8f, 0.15f, 1), 0);
    else star_empty(x, y, 62 * u, 1);
  }
  char b[64];
  snprintf(b, sizeof b, "%d", s->score);
  text(F_TITLE, b, CX, r.y + 290 * u, 64 * u, rgba(1, 0.85f, 0.35f, 1), CW_ALIGN_CENTER, 0);
  /* the orders filled, as presents */
  int n = s->filled + s->extras;
  float px = CX - (float)(n < 12 ? n : 12) * 26 * u;
  for (int k = 0; k < n && k < 12; k++) present_icon(k < s->filled ? k % COL_N : -1, px + (float)k * 52 * u + 26 * u, r.y + 405 * u, 20 * u, 1);
  /* each elf: its seat, its award */
  float cwid = 228 * u, gap = 14 * u, x0 = CX - (cwid * (float)s->players + gap * (float)(s->players - 1)) * 0.5f;
  for (int i = 0; i < s->players; i++) {
    cw_rect c = cw_rect_make(x0 + (float)i * (cwid + gap), r.y + 470 * u, cwid, 250 * u);
    panel(c, 24 * u, CREAM, seat_col(i, 1), 1);
    cw_r2d_round_rect(cw_rect_make(c.x, c.y, c.w, 54 * u), 24 * u, 8, chip_col(i, 1));
    text(F_BOLD, G.cpu[i] >= 0 ? "CPU" : SEAT_NAME[i], c.x + c.w * 0.5f, c.y + 8 * u, 36 * u, chip_ink(i, 1), CW_ALIGN_CENTER, 0);
    award_icon(s->award[i], c.x + c.w * 0.5f, c.y + 112 * u, 34 * u);
    text(F_BOLD, sim_award_name(s->award[i]), c.x + c.w * 0.5f, c.y + 160 * u, 32 * u, INK, CW_ALIGN_CENTER, 0);
    snprintf(b, sizeof b, "%d", s->e[i].delivered);
    present_icon(COL_RED, c.x + c.w * 0.5f - 30 * u, c.y + 220 * u, 13 * u, 1);
    text(F_BOLD, b, c.x + c.w * 0.5f, c.y + 200 * u, 34 * u, INK, CW_ALIGN_LEFT, 0);
  }
  bool anyone = false;
  for (int i = 0; i < s->players; i++) anyone |= G.cpu[i] < 0;
  if (G.mode_ticks > 90 && anyone) {
    const char *line = "{grab} next night";
    cw_vec2 sz = cw_prompt_text_size(F_BOLD, line, -1, 36 * u);
    cw_rect pr = cw_rect_make(CX - sz.x * 0.5f - 20 * u, r.y + r.h + 18 * u, sz.x + 40 * u, sz.y + 16 * u);
    panel(pr, 20 * u, rgba(0.07f, 0.12f, 0.32f, 0.94f), rgba(0, 0, 0, 0), 1);
    cw_prompt_text(F_BOLD, line, -1, cw_v2(CX, pr.y + 8 * u), 36 * u, WHITE, CW_ALIGN_CENTER);
  }
}

/* ── the menus' backdrop: the workshop plays behind them; a warm veil keeps the shell's words readable ── */
void hud_draw_menu_backdrop(cw_shell_screen screen, cw_vec2 cs) {
  for (int i = 0; i < MAXP; i++) {
    cw_rect r = screen == CW_SHELL_JOIN ? cw_shell_join_seat_rect(i) : cw_rect_make(-1, -1, 0, 0);
    float k = 1080.0f / cs.y;
    H.seat_box[i * 4] = (int32_t)(r.x * k), H.seat_box[i * 4 + 1] = (int32_t)(r.y * k);
    H.seat_box[i * 4 + 2] = (int32_t)((r.x + r.w) * k), H.seat_box[i * 4 + 3] = (int32_t)((r.y + r.h) * k);
  }
  float u = cs.y / 1080.0f;
  bool title = screen == CW_SHELL_TITLE, foot_on = title || screen == CW_SHELL_JOIN || screen == CW_SHELL_PAGE;
  cw_rect list = cw_rect_make(cs.x * 0.5f - 300 * u, cs.y * 0.47f, 600 * u, cs.y * 0.4f);
  cw_rect foot = cw_rect_make(0, cs.y - 120 * u, cs.x, 120 * u);
  cw_rect head = cw_rect_make(cs.x * 0.5f - 560 * u, cs.y * 0.2f - 10 * u, 1120 * u, cs.y * 0.21f);
  const cw_color GLASS = { 0.22f, 0.05f, 0.04f, 0.72f };
  if (title) cw_r2d_round_rect(head, 40 * u, 12, GLASS), cw_r2d_round_rect(list, 36 * u, 12, GLASS);
  if (screen == CW_SHELL_JOIN || screen == CW_SHELL_PAGE || screen == CW_SHELL_SETTINGS || screen == CW_SHELL_PAUSE) cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), rgba(0.18f, 0.04f, 0.03f, 0.45f));
  if (foot_on) cw_r2d_rect(foot, GLASS);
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
  cw_rect r = cw_rect_make(W * 0.5f - 560 * u, 80 * u, 1120 * u, 880 * u);
  panel(r, 40 * u, WOOD, rgba(0.95f, 0.75f, 0.3f, 1), 1);
  text(F_TITLE, "How to play", W * 0.5f, r.y + 24 * u, 72 * u, CREAM, CW_ALIGN_CENTER, 0);
  float x = r.x + 110 * u, y = r.y + 140 * u, step = 96 * u, sz = 38 * u;
  toy_icon(TOY_TRAIN, -1, x, y + 22 * u, 30 * u, 1);
  cw_prompt_text(F_BOLD, "{grab} take toy parts off a belt", -1, cw_v2(x + 70 * u, y), sz, CREAM, CW_ALIGN_LEFT);
  y += step;
  hammer_icon(x, y + 22 * u, 28 * u, 1);
  cw_prompt_text(F_BOLD, "put them on a bench, hold {work}", -1, cw_v2(x + 70 * u, y), sz, CREAM, CW_ALIGN_LEFT);
  y += step;
  brush_icon(COL_BLUE, x, y + 22 * u, 28 * u, 1);
  text(F_BOLD, "a paint booth paints it", x + 70 * u, y, sz, CREAM, CW_ALIGN_LEFT, 0);
  y += step;
  present_icon(COL_RED, x, y + 26 * u, 26 * u, 1);
  cw_prompt_text(F_BOLD, "wrap it: hold {work} at a wrap table", -1, cw_v2(x + 70 * u, y), sz, CREAM, CW_ALIGN_LEFT);
  y += step;
  award_icon(AWARD_SLEIGH, x, y + 20 * u, 30 * u);
  present_icon(COL_BLUE, x - 4 * u, y - 2 * u, 11 * u, 1);
  text(F_BOLD, "into the sleigh it goes!", x + 70 * u, y, sz, CREAM, CW_ALIGN_LEFT, 0);
  y += step;
  toy_icon(TOY_TEDDY, COL_BLUE, x, y + 26 * u, 28 * u, 1);
  text(F_BOLD, "the toys on the board fill orders", x + 70 * u, y, sz, CREAM, CW_ALIGN_LEFT, 0);
  y += step;
  hammer_icon(x, y + 22 * u, 28 * u, 1);
  cw_prompt_text(F_BOLD, "a chute jams: hold {work} at its box", -1, cw_v2(x + 70 * u, y), sz, CREAM, CW_ALIGN_LEFT);
  y += step;
  cw_prompt_text(F_BOLD, "{dash} dash", -1, cw_v2(x + 70 * u, y), sz, CREAM, CW_ALIGN_LEFT);
}

void hud_draw_credits(cw_vec2 cs) {
  float u = cs.y / 1080.0f, W = cs.x;
  cw_rect r = cw_rect_make(W * 0.5f - 560 * u, 80 * u, 1120 * u, 880 * u);
  panel(r, 40 * u, WOOD, rgba(0.95f, 0.75f, 0.3f, 1), 1);
  text(F_TITLE, "Credits", W * 0.5f, r.y + 24 * u, 72 * u, CREAM, CW_ALIGN_CENTER, 0);
  static const char *const L[] = {
    "Elf Toyworks, made with cartwheel-engine",
    "Models, toys and textures: made in code",
    "Elves: sculpted for Jingle Pins",
    "Music: carols in our own arrangements",
    "Up on the Housetop, Deck the Halls,",
    "Jingle Bells (public domain)",
    "Fonts: Fredoka, Titan One (SIL OFL 1.1)",
    "Full credits: games/workshop/CREDITS",
  };
  for (int k = 0; k < 8; k++) text(F_BOLD, L[k], W * 0.5f, r.y + 150 * u + (float)k * 82 * u, 38 * u, CREAM, CW_ALIGN_CENTER, 0);
}
