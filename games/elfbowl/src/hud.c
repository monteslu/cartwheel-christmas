/* elfbowl's HUD: the players' cards and the bowler's score sheet, the aim, the curve meter, the turn card, the setup
 * card, the results, the banners and the celebrations' snowflakes and confetti (they swell in and fade: never a
 * flash). Text is short and always next to a picture; buttons are the engine's prompts. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"

#include "cartwheel/core.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render2d.h"
#include "cartwheel/shell.h"
#include "bowl.h"
#include "elves.h"
#include "game.h"
#include "project.h"
#include "view.h"

static cw_font font;
static float T;
static char card_json[4096]; /* card.text (sheet_at) */

/* THE TEXT AUDIT (tests/elfbowl-contrast.mjs): with the test switch ELFBOWL_CONTRAST_AUDIT=1 every text the HUD and
 * the title's page draw is noted with its box (a share of the canvas), its colour and outline, its size at 1080 lines
 * and the line that drew it, as JSON in the debug field eb.contrast, rewritten after each pass; a test screenshots the
 * frame and reads the field without stepping, and the frame's pixels say what each text sits on. Off, a flag test. */
#define AUDIT_MAX 96
static struct {
  bool registered, on;
  uint64_t frame;
  int n;
  struct { float x0, y0, x1, y1, px; cw_color c, o; float ow; char t[33]; int line; } e[AUDIT_MAX];
  char json[AUDIT_MAX * 300 + 64];
} AU;
static void audit_note(const char *s, float x, float y, float w, float h, float size, cw_color c, cw_color o, float ow, int line) {
  uint64_t f = cw_frame_index();
  if (f != AU.frame) {
    AU.frame = f, AU.n = 0;
    const char *v = cw_test_env("ELFBOWL_CONTRAST_AUDIT");
    AU.on = v && v[0] == '1';
  }
  if (!AU.on || !s || !*s || AU.n == AUDIT_MAX) return;
  cw_vec2 cv = cw_r2d_canvas_size();
  if (cv.x <= 0 || cv.y <= 0) return;
  typeof(AU.e[0]) *e = &AU.e[AU.n++];
  e->x0 = x / cv.x, e->y0 = y / cv.y, e->x1 = (x + w) / cv.x, e->y1 = (y + h) / cv.y;
  e->px = cw_text_drawn_size(font, size) / cv.y * 1080.0f, e->c = c, e->o = o, e->ow = ow, e->line = line;
  int k = 0;
  for (; s[k] && k < 32; k++) e->t[k] = s[k] == '"' || s[k] == '\\' || (unsigned char)s[k] < 0x20 ? ' ' : s[k];
  while (k > 0 && ((unsigned char)e->t[k - 1] & 0xc0) == 0x80) k--;
  if (k > 0 && ((unsigned char)e->t[k - 1] & 0x80)) k--;
  e->t[k] = 0;
}
static void audit_publish(void) {
  if (!AU.registered || !AU.on) return;
  char *w = AU.json, *end = AU.json + sizeof AU.json;
  w += snprintf(w, (size_t)(end - w), "{\"frame\":%llu,\"texts\":[", (unsigned long long)AU.frame);
  for (int i = 0; i < AU.n && w < end - 320; i++)
    w += snprintf(w, (size_t)(end - w), "%s{\"box\":[%.5f,%.5f,%.5f,%.5f],\"px\":%.2f,\"c\":[%.4f,%.4f,%.4f,%.4f],\"o\":[%.4f,%.4f,%.4f,%.4f],"
                  "\"ow\":%.4f,\"t\":\"%s\",\"at\":\"hud.c:%d\"}", i ? "," : "", (double)AU.e[i].x0, (double)AU.e[i].y0, (double)AU.e[i].x1,
                  (double)AU.e[i].y1, (double)AU.e[i].px, (double)AU.e[i].c.r, (double)AU.e[i].c.g, (double)AU.e[i].c.b, (double)AU.e[i].c.a,
                  (double)AU.e[i].o.r, (double)AU.e[i].o.g, (double)AU.e[i].o.b, (double)AU.e[i].o.a, (double)AU.e[i].ow, AU.e[i].t, AU.e[i].line);
  snprintf(w, (size_t)(end - w), "]}");
}
/* a text drawn, noted for the audit (the style's outline as the engine draws it: black when unset) */
static void audit_style(const char *s, cw_vec2 p, const cw_text_style *st, cw_text_metrics m, int line) {
  cw_color o = { 0, 0, 0, 0 };
  float ow = 0;
  if (st->outline_width > 0) {
    o = st->outline_color;
    if (o.r == 0 && o.g == 0 && o.b == 0 && o.a == 0) o = (cw_color){ 0, 0, 0, 1 };
    ow = st->outline_width / st->size;
  }
  audit_note(s, p.x, p.y, m.width, m.height, st->size, st->color, o, ow, line);
}
#define AUDIT_TEXT(s, p, st) do { cw_text_metrics am_ = cw_r2d_text(font, (s), (p), (st)); audit_style((s), (p), (st), am_, __LINE__); } while (0)
/* a prompt line: the engine draws it with an outline of 0.07 of its size in near black (src/ui/prompt.c) */
static cw_vec2 audit_prompt(const char *s, int player, cw_vec2 pos, float size, cw_color c, cw_text_align al, int line) {
  cw_vec2 sz = cw_prompt_text(font, s, player, pos, size, c, al);
  float x = al == CW_ALIGN_CENTER ? pos.x - sz.x * 0.5f : al == CW_ALIGN_RIGHT ? pos.x - sz.x : pos.x;
  audit_note(s, x, pos.y, sz.x, sz.y, size, c, (cw_color){ 0.03f, 0.03f, 0.06f, 0.85f * c.a }, 0.07f, line);
  return sz;
}

/* the prompts drawn this frame, for the newcomer gate (hud.prompt); ELFBOWL_NO_PROMPTS (its control) draws none */
char hud_prompt_text[240];
static cw_vec2 prompt(const char *text_, int player, cw_vec2 pos, float size, cw_color c, cw_text_align al) {
  const char *np = cw_test_env("ELFBOWL_NO_PROMPTS");
  if (np && atoi(np)) return cw_v2(0, 0);
  size_t n = strlen(hud_prompt_text);
  snprintf(hud_prompt_text + n, sizeof hud_prompt_text - n, "%s%s", n ? " | " : "", text_);
  return audit_prompt(text_, player, pos, size, c, al, __LINE__);
}

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static const cw_color GOLD = { 0.98f, 0.80f, 0.30f, 1 }, QUIET = { 0.92f, 0.92f, 0.88f, 1 }, SNOW = { 1, 1, 1, 1 };
static const cw_color PANEL = { 0.03f, 0.05f, 0.09f, 0.88f };
/* the score cards and the sheet: cream card with dark ink, the seat's colour on its edge, so they read as part of a
 * bright workshop rather than a dark overlay */
static const cw_color CARD = { 0.995f, 0.975f, 0.93f, 0.96f }, CARD_INK = { 0.17f, 0.10f, 0.09f, 1 }, CARD_SOFT = { 0.47f, 0.38f, 0.34f, 1 };
static const cw_color CARD_LINE = { 0.80f, 0.72f, 0.60f, 1 }, CARD_BOX = { 0.93f, 0.89f, 0.81f, 1 }, CARD_LIVE = { 0.84f, 0.95f, 0.84f, 1 };
static const cw_color MARK_X = { 0.76f, 0.09f, 0.11f, 1 }, MARK_SPARE = { 0.09f, 0.30f, 0.74f, 1 };

void hud_init(cw_font f) {
  font = f;
  AU.registered = true, AU.json[0] = 0, cw_debug_bytes("eb.contrast", AU.json, (int)sizeof AU.json); /* the field from the start */
  cw_debug_bytes("card.text", card_json, (int)sizeof card_json);
}

cw_vec2 to_screen(float x, float y, float z) { return bw_project(G.camera, (t3_vec3){ VW(x), VW(y), VW(z) }); }

/* a seat's colour made light enough to read on the dark panels */
static cw_color ink(int seat) {
  cw_color c = seat_color(seat);
  float l = 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
  float k = l < 0.55f ? (0.55f - l) / (1.0f - l) : 0;
  return rgba(c.r + (1 - c.r) * k, c.g + (1 - c.g) * k, c.b + (1 - c.b) * k, 1);
}

static float text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .shadow_color = rgba(0, 0, 0, 0.7f * c.a), .shadow_offset = cw_v2(0, size * 0.05f), .shadow_softness = size * 0.08f };
  cw_text_metrics m = cw_font_measure(font, s, &st);
  if (al == CW_ALIGN_CENTER) x -= m.width * 0.5f;
  else if (al == CW_ALIGN_RIGHT) x -= m.width;
  AUDIT_TEXT(s, cw_v2(x, y), &st);
  return m.width;
}
/* text on the cream cards: ink, no drop shadow. ELFBOWL_CONTRAST_CONTROL=1 (the contrast check's control) inks
 * the cards in a pale tan that the cream does not hold */
static float ink_text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  const char *ctl = cw_test_env("ELFBOWL_CONTRAST_CONTROL");
  if (ctl && ctl[0] == '1') c = rgba(0.86f, 0.80f, 0.70f, c.a);
  cw_text_style st = { .size = size, .color = c };
  cw_text_metrics m = cw_font_measure(font, s, &st);
  if (al == CW_ALIGN_CENTER) x -= m.width * 0.5f;
  else if (al == CW_ALIGN_RIGHT) x -= m.width;
  AUDIT_TEXT(s, cw_v2(x, y), &st);
  return m.width;
}
/* a seat's colour deep enough to read as ink on the cream cards: darkened until it holds 4.6:1 on the darkest cream
 * (CARD_BOX, the score boxes), so even its small letters read (tests/elfbowl-contrast.mjs) */
static float lin1(float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); }
static float lum(cw_color c) { return 0.2126f * lin1(c.r) + 0.7152f * lin1(c.g) + 0.0722f * lin1(c.b); }
static cw_color deep(int seat) {
  cw_color c = seat_color(seat);
  if (seat % 4 == 3) c = rgba(0.72f, 0.46f, 0.0f, 1);
  const float ground = lum(CARD_BOX);
  for (int i = 0; i < 40 && (ground + 0.05f) / (lum(c) + 0.05f) < 4.6f; i++) c.r *= 0.96f, c.g *= 0.96f, c.b *= 0.96f;
  return c;
}
/* a cream card with a soft shadow under it */
static void card(cw_rect r, float radius, float a) {
  cw_r2d_round_rect(cw_rect_make(r.x + 2, r.y + 5, r.w, r.h), radius, 8, rgba(0.1f, 0.04f, 0.02f, 0.28f * a));
  cw_r2d_round_rect(r, radius, 8, rgba(CARD.r, CARD.g, CARD.b, CARD.a * a));
}
/* text over the alley itself: a dark outline so it reads over anything */
static void text_over(const char *s, float x, float y, float size, cw_color c) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.08f, .outline_color = rgba(0.05f, 0.03f, 0.06f, 0.95f * c.a),
                       .shadow_color = rgba(0, 0, 0, 0.6f * c.a), .shadow_offset = cw_v2(0, size * 0.06f), .shadow_softness = size * 0.12f };
  cw_text_metrics m = cw_font_measure(font, s, &st);
  AUDIT_TEXT(s, cw_v2(x - m.width * 0.5f, y), &st);
}

/* a five-pointed star */
static void star_shape(float cx, float cy, float r, float rot, cw_color c) {
  cw_vec2 p[10];
  for (int i = 0; i < 10; i++) {
    float a = rot - 1.5707963f + (float)i * 0.6283185f, rr = i % 2 ? r * 0.45f : r;
    p[i] = cw_v2(cx + cosf(a) * rr, cy + sinf(a) * rr);
  }
  for (int i = 0; i < 10; i++) {
    cw_vec2 tri[3] = { cw_v2(cx, cy), p[i], p[(i + 1) % 10] };
    cw_r2d_polygon(tri, 3, c);
  }
}
/* an ornament: the seat's glass ball, a highlight, a gold cap and loop */
static void ornament(float cx, float cy, float r, int seat) {
  cw_color c = seat_color(seat);
  cw_r2d_circle(cw_v2(cx, cy + r * 0.08f), r * 1.04f, 40, rgba(0, 0, 0, 0.45f));
  cw_r2d_circle(cw_v2(cx, cy), r, 40, c);
  cw_r2d_circle(cw_v2(cx + r * 0.12f, cy + r * 0.15f), r * 0.78f, 40, rgba(c.r * 0.75f, c.g * 0.75f, c.b * 0.75f, 0.6f));
  cw_r2d_rect(cw_rect_make(cx - r, cy - r * 0.12f, r * 2, r * 0.22f), rgba(0.98f, 0.80f, 0.30f, 0.95f));
  cw_r2d_circle(cw_v2(cx - r * 0.38f, cy - r * 0.42f), r * 0.22f, 20, rgba(1, 1, 1, 0.75f));
  cw_r2d_round_rect(cw_rect_make(cx - r * 0.28f, cy - r * 1.22f, r * 0.56f, r * 0.3f), r * 0.06f, 4, GOLD);
  cw_r2d_circle_lines(cw_v2(cx, cy - r * 1.32f), r * 0.14f, 16, r * 0.06f, GOLD);
}
/* a star's outline (on the cream cards, a gold star needs an edge) */
static void star_lines(float cx, float cy, float r) {
  cw_vec2 p[10];
  for (int i = 0; i < 10; i++) {
    float a = -1.5707963f + (float)i * 0.6283185f, rr = i % 2 ? r * 0.45f : r;
    p[i] = cw_v2(cx + cosf(a) * rr, cy + sinf(a) * rr);
  }
  cw_r2d_polygon_lines(p, 10, 1.5f, rgba(0.55f, 0.33f, 0.0f, 0.9f));
}
/* a six-armed snowflake */
static void snowflake(float cx, float cy, float r, float rot, cw_color c) {
  float w = fmaxf(2, r * 0.16f);
  for (int i = 0; i < 6; i++) {
    float a = rot + (float)i * 1.0471976f, ca = cosf(a), sa = sinf(a);
    cw_r2d_line(cw_v2(cx, cy), cw_v2(cx + ca * r, cy + sa * r), w, c);
    for (int k = 1; k <= 2; k++) {
      float d = r * (0.35f + 0.25f * (float)k), b = r * 0.28f;
      cw_vec2 o = cw_v2(cx + ca * d, cy + sa * d);
      cw_r2d_line(o, cw_v2(o.x + cosf(a + 0.8f) * b, o.y + sinf(a + 0.8f) * b), w * 0.8f, c);
      cw_r2d_line(o, cw_v2(o.x + cosf(a - 0.8f) * b, o.y + sinf(a - 0.8f) * b), w * 0.8f, c);
    }
  }
}

static int total_of(int p) {
  int fr[BW_MAX_FRAMES];
  return bw_score(G.match.games[p].rolls, G.match.games[p].nrolls, G.nframes, fr);
}

/* ── the cards and the sheet ───────────────────────────────────────── */

#define CARD_H 100.0f
static void cards(void) {
  int n = G.players;
  float w = fminf(440, 1840.0f / (float)n), x0 = 960 - w * (float)n * 0.5f;
  for (int p = 0; p < n; p++) {
    bool up = p == G.match.up && G.state != ST_DONE;
    float x = x0 + (float)p * w + 6, y = 10, cw = w - 12;
    cw_color sc = seat_color(p);
    if (up) {
      float k = 0.65f + 0.35f * sinf(T * 3.0f);
      cw_r2d_round_rect(cw_rect_make(x - 5, y - 5, cw + 10, CARD_H + 10), 22, 8, rgba(GOLD.r, GOLD.g, GOLD.b, 0.55f + 0.35f * k));
    }
    card(cw_rect_make(x, y, cw, CARD_H), 18, 1);
    cw_r2d_round_rect(cw_rect_make(x + 14, y + CARD_H - 9, cw - 28, 5), 2.5f, 4, rgba(sc.r, sc.g, sc.b, 1));
    ornament(x + 46, y + 52, 27, p);
    ink_text(seat_name(p), x + 84, y + 8, 38, deep(p), CW_ALIGN_LEFT);
    const char *kind = G.seat[p].kind == 2 ? (G.seat[p].level == 0 ? "CPU Easy" : G.seat[p].level == 1 ? "CPU" : "CPU Hard") : "";
    if (*kind) ink_text(kind, x + 86, y + 52, 24, CARD_SOFT, CW_ALIGN_LEFT);
    char b[16];
    snprintf(b, sizeof b, "%d", total_of(p));
    ink_text(b, x + cw - 22, y + 12, 64, CARD_INK, CW_ALIGN_RIGHT);
    /* stars earned */
    int st = G.seat[p].stars;
    float sx = x + 96 + (*kind ? 118 : 0);
    for (int k = 0; k < st && k < 5; k++) star_shape(sx + (float)k * 26, y + 66, 12, 0, GOLD), star_lines(sx + (float)k * 26, y + 66, 12);
    if (st > 5) {
      snprintf(b, sizeof b, "x%d", st);
      ink_text(b, sx + 5 * 26 - 6, y + 52, 26, rgba(0.7f, 0.45f, 0.0f, 1), CW_ALIGN_LEFT);
    }
  }
}

/* THE CARD AS DRAWN (card.text, for tests/elfbowl-card.mjs): every bowler's sheet drawn this frame, each frame's
 * boxes and total exactly as the strings on screen, JSON, rewritten each frame */
static int card_n;
static uint64_t card_frame;
static void card_note(int p, const bw_sheet_frame *sh, int nf) {
  uint64_t f = cw_frame_index();
  if (f != card_frame) card_frame = f, card_n = 0, snprintf(card_json, sizeof card_json, "{\"frame\":%llu,\"sheets\":[]}", (unsigned long long)f);
  size_t len = strlen(card_json);
  if (len < 3 || len > sizeof card_json - 700) return;
  char *w = card_json + len - 2; /* over the closing "]}" */
  char *end = card_json + sizeof card_json;
  w += snprintf(w, (size_t)(end - w), "%s{\"seat\":%d,\"frames\":[", card_n++ ? "," : "", p);
  for (int k = 0; k < nf; k++) {
    w += snprintf(w, (size_t)(end - w), "%s[\"%s\",\"%s\",\"%s\",", k ? "," : "", sh[k].marks[0], sh[k].marks[1], sh[k].marks[2]);
    if (sh[k].total >= 0) w += snprintf(w, (size_t)(end - w), "\"%d\"]", sh[k].total);
    else w += snprintf(w, (size_t)(end - w), "\"\"]");
  }
  snprintf(w, (size_t)(end - w), "]}]}");
}
/* a bowler's sheet: nf frames side by side, centred on cx, its top at y, faded by a */
static void sheet_at(int p, float cx, float y, float a) {
  int nf = G.nframes;
  bw_sheet_frame sh[BW_MAX_FRAMES];
  bw_sheet(G.match.games[p].rolls, G.match.games[p].nrolls, nf, sh);
  card_note(p, sh, nf);
  const float FW = nf == 5 ? 136 : 102, LAST = FW + (nf == 5 ? 36 : 44), H = 82;
  float w = FW * (float)(nf - 1) + LAST, x0 = cx - w * 0.5f;
  card(cw_rect_make(x0 - 8, y - 6, w + 16, H + 12), 14, a);
  for (int f = 0; f < nf; f++) {
    float fw = f == nf - 1 ? LAST : FW, x = x0 + (float)f * FW;
    bool live = f + 1 == G.match.games[p].frame && !G.match.games[p].done;
    if (live) cw_r2d_round_rect(cw_rect_make(x + 2, y, fw - 4, H), 10, 5, rgba(CARD_LIVE.r, CARD_LIVE.g, CARD_LIVE.b, a));
    if (f) cw_r2d_rect(cw_rect_make(x, y + 6, 2, H - 12), rgba(CARD_LINE.r, CARD_LINE.g, CARD_LINE.b, a));
    char b[16];
    snprintf(b, sizeof b, "%d", f + 1);
    cw_color nc = live ? CARD_INK : CARD_SOFT;
    nc.a = a;
    ink_text(b, x + 12, y + 4, 20, nc, CW_ALIGN_LEFT);
    int nb = f == nf - 1 ? 3 : 2;
    const float BS = 34;
    for (int r = 0; r < nb; r++) {
      float bx = x + fw - 8 - (float)(nb - r) * BS;
      cw_rect box = cw_rect_make(bx, y + 6, BS - 4, BS - 4);
      cw_r2d_round_rect(box, 5, 4, rgba(CARD_BOX.r, CARD_BOX.g, CARD_BOX.b, a));
      const char *m = sh[f].marks[r];
      cw_color mc = m[0] == 'X' ? MARK_X : m[0] == '/' ? MARK_SPARE : CARD_INK;
      mc.a = a;
      if (m[0]) ink_text(m, bx + (BS - 4) * 0.5f, y + 5, 27, mc, CW_ALIGN_CENTER);
    }
    if (sh[f].total >= 0) {
      snprintf(b, sizeof b, "%d", sh[f].total);
      ink_text(b, x + fw * 0.5f, y + 38, 40, rgba(CARD_INK.r, CARD_INK.g, CARD_INK.b, a), CW_ALIGN_CENTER);
    }
  }
}
static void sheet(int p, float y) { sheet_at(p, 960, y, 1); }

/* ── the aim, the power meter and the nudge ─────────────────────────── */

/* the ball's outline on screen: its centre and radius (px) */
static cw_vec2 ball_on_screen(float *rad) {
  float rx, ry, rz;
  bw_sim_ball_pos(&G.sim, &rx, &ry, &rz);
  cw_vec2 bc = to_screen(rx, ry, rz), btop = to_screen(rx, ry + BW_BALL_R, rz), bside = to_screen(rx + BW_BALL_R, ry, rz);
  *rad = fmaxf(fabsf(btop.y - bc.y), fabsf(bside.x - bc.x));
  return bc;
}

/* what the meter shows now: the power held or pulled, or let go at */
static float meter_power(void) {
  const bw_shot *s = &G.shot;
  return s->power_set ? s->power : s->fill;
}

static void aim_arrow(void) {
  const bw_shot *s = &G.shot;
  const seat_info *st = &G.seat[G.match.up];
  float frac = meter_power();
  float bx, by, bz;
  bw_sim_ball_pos(&G.sim, &bx, &by, &bz);
  bz = BW_FOUL_Z + BW_BALL_R;
  /* from the camera high behind, the ball covers the boards for a way in front of it: the line and the arrow start past it */
  float rad;
  cw_vec2 bc = ball_on_screen(&rad);
  /* where the ball will go: a dotted line of little lights straight down the line to the rack */
  {
    float len = BW_PIN_ROW_Z - bz;
    const int n = 32;
    for (int i = 1; i <= n; i++) {
      float f = (float)i / (float)n, dz = f * len;
      float x = bx + tanf(s->aim) * dz;
      if (st->helper) x = CW_CLAMP(x, -BW_LANE_W * 0.5f + BW_BALL_R, BW_LANE_W * 0.5f - BW_BALL_R);
      cw_vec2 q = to_screen(x, 4, bz + dz);
      if (hypotf(q.x - bc.x, q.y - bc.y) < rad + 8) continue;
      float a = (0.9f - 0.35f * f) * (0.75f + 0.25f * sinf(T * 6 - (float)i * 0.5f));
      cw_r2d_circle(q, 7.5f - 3.5f * f, 12, rgba(1, 0.92f, 0.55f, a));
    }
  }
  if (frac < 0.001f) return;
  /* the power: an arrow from the front of the ball up the line, longer and redder the harder the throw */
  float r1 = BW_BALL_R + 420 + frac * 800;
  cw_vec2 bp = to_screen(bx + sinf(s->aim) * r1, 6, bz + cosf(s->aim) * r1);
  float ux = bp.x - bc.x, uy = bp.y - bc.y, ul = sqrtf(ux * ux + uy * uy);
  if (ul < 1) return;
  ux /= ul, uy /= ul;
  float lead = rad + 14;
  /* never shorter than its head and a stub of shaft: a gentle throw still reads as an arrow */
  if (ul < lead + 70) bp = cw_v2(bc.x + ux * (lead + 70), bc.y + uy * (lead + 70)), ul = lead + 70;
  cw_vec2 pp = cw_v2(bc.x + ux * lead, bc.y + uy * lead);
  ul -= lead;
  float nx = -uy, ny = ux, head = fminf(ul * 0.4f, 60), hw = 24, sw = 9;
  cw_vec2 j = cw_v2(bp.x - ux * head, bp.y - uy * head);
  cw_color c = rgba(1, 0.84f - 0.6f * frac, 0.22f - 0.16f * frac, 0.95f);
  cw_vec2 shaft[4] = { cw_v2(pp.x + nx * sw, pp.y + ny * sw), cw_v2(j.x + nx * sw, j.y + ny * sw), cw_v2(j.x - nx * sw, j.y - ny * sw), cw_v2(pp.x - nx * sw, pp.y - ny * sw) };
  cw_vec2 tip[3] = { bp, cw_v2(j.x + nx * hw, j.y + ny * hw), cw_v2(j.x - nx * hw, j.y - ny * hw) };
  cw_r2d_polygon_lines(shaft, 4, 3, rgba(0, 0, 0, 0.5f));
  cw_r2d_polygon(shaft, 4, c);
  cw_r2d_polygon(tip, 3, c);
  cw_r2d_polygon_lines(tip, 3, 3, rgba(0, 0, 0, 0.55f));
}

/* the meter's colour at power p: a soft sky blue at the bottom through green and gold to a hot red at the top */
static cw_color heat(float p) {
  static const cw_color K[5] = { { 0.45f, 0.78f, 1.0f, 1 }, { 0.35f, 0.88f, 0.48f, 1 }, { 1.0f, 0.86f, 0.25f, 1 }, { 1.0f, 0.52f, 0.16f, 1 }, { 0.95f, 0.16f, 0.14f, 1 } };
  float x = CW_CLAMP(p, 0, 1) * 4;
  int i = (int)fminf(3, floorf(x));
  float f = x - (float)i;
  return rgba(K[i].r + (K[i + 1].r - K[i].r) * f, K[i].g + (K[i + 1].g - K[i].g) * f, K[i].b + (K[i + 1].b - K[i].b) * f, 1);
}

/* THE POWER METER: a tall bar beside the ball, filled from the bottom in colours from soft to hot, the sweet band near
 * its top marked in gold with a star. It fills while the throw button is held (or the finger pulls), and stays a moment
 * after the release showing the power let go at; a release in the sweet band glows gold and cheers. */
static void power_meter(void) {
  const bw_shot *s = &G.shot;
  bool live = G.state == ST_AIM && !s->power_set;
  float shown = live ? 1 : fminf(1, G.power_shown / 0.4f);
  if (shown <= 0.01f) return;
  float a = shown * shown * (3 - 2 * shown);
  float p = meter_power();
  float rad;
  cw_vec2 bc = ball_on_screen(&rad);
  if (!live) {
    /* after the release the ball rolls away: the meter stays where it stood */
    static cw_vec2 kept;
    if (G.power_shown > 1.35f || kept.x == 0) kept = bc;
    bc = kept, rad = 60;
  }
  const float W = 74, H = 440;
  float x = fminf(1920 - W - 150, bc.x + fmaxf(rad, 60) + 240), bot = fminf(1040, bc.y + 70), top = bot - H;
  /* the panel, the empty tube */
  cw_r2d_round_rect(cw_rect_make(x - 20, top - 70, W + 40, H + 90), 24, 8, rgba(0.03f, 0.05f, 0.09f, 0.86f * a));
  cw_r2d_round_rect(cw_rect_make(x, top, W, H), 16, 8, rgba(0.16f, 0.18f, 0.24f, a));
  text("Power", x + W * 0.5f, top - 58, 36, rgba(QUIET.r, QUIET.g, QUIET.b, a), CW_ALIGN_CENTER);
  /* the fill, a stack of thin bands in the colour of their height */
  const int N = 44;
  int lit = (int)ceilf(p * (float)N - 0.001f);
  for (int i = 0; i < N; i++) {
    float h0 = (float)i / N, y = bot - (h0 + 1.0f / N) * H;
    cw_color c = heat(h0);
    bool on = i < lit;
    c.a = a * (on ? 1 : 0.16f);
    cw_r2d_rect(cw_rect_make(x + 7, y + 1.5f, W - 14, H / N - 1.5f), c);
  }
  /* the sweet band: gold edges and a star beside it, glowing while the fill is in it */
  float sy0 = bot - BW_POWER_SWEET_HI * H, sy1 = bot - BW_POWER_SWEET_LO * H;
  bool in = bw_power_sweet(p);
  float glow = in ? 0.75f + 0.25f * sinf(T * 7) : 0.55f;
  cw_r2d_round_rect_lines(cw_rect_make(x - 6, sy0 - 3, W + 12, sy1 - sy0 + 6), 8, 5, 6, rgba(GOLD.r, GOLD.g, GOLD.b, glow * a));
  star_shape(x + W + 34, (sy0 + sy1) * 0.5f, in ? 22 : 17, 0, rgba(GOLD.r, GOLD.g, GOLD.b, a));
  /* the level: a white bar with a pointer on the side */
  float ly = bot - p * H;
  cw_r2d_round_rect(cw_rect_make(x - 10, ly - 5, W + 20, 10), 5, 4, rgba(1, 1, 1, a));
  cw_vec2 tri[3] = { cw_v2(x - 12, ly), cw_v2(x - 34, ly - 14), cw_v2(x - 34, ly + 14) };
  cw_r2d_polygon(tri, 3, rgba(1, 1, 1, a));
  /* let go in the band: a cheer over the meter (it swells in and fades) */
  if (!live && s->sweet) {
    float k = fminf(1, (1.4f - G.power_shown) / 0.2f);
    /* on a dark card edged in gold, so it reads over the busy lane behind it (the presents on the right) */
    float sz = 52 * (0.85f + 0.15f * k), cx = x + W * 0.5f, ty = top - 148;
    cw_text_style st = { .size = sz };
    float tw = cw_font_measure(font, "Great!", &st).width;
    cw_rect card = cw_rect_make(cx - tw * 0.5f - 26, ty - 9, tw + 52, sz * 1.2f + 18);
    cw_r2d_round_rect(card, 22, 8, rgba(0.03f, 0.05f, 0.09f, 0.9f * a * k));
    cw_r2d_round_rect_lines(card, 22, 4, 8, rgba(GOLD.r, GOLD.g, GOLD.b, 0.85f * a * k));
    text_over("Great!", cx, ty, sz, rgba(GOLD.r, GOLD.g, GOLD.b, a * k));
  }
}

/* the ball's path as the bowler sees it from behind: up the screen from (cx, cy + ht / 2), bending side (-1 left, 1 right)
 * by the end */
static void hook_arrow(float cx, float cy, float ht, float side, cw_color c) {
  const int N = 16;
  float w = ht * 0.75f;
  cw_vec2 prev = cw_v2(cx - side * w * 0.3f, cy + ht * 0.5f);
  for (int i = 1; i <= N; i++) {
    float t = (float)i / N;
    cw_vec2 p = cw_v2(cx - side * w * 0.3f + side * powf(t, 2.4f) * w, cy + ht * 0.5f - t * ht);
    cw_r2d_line(prev, p, 5 + t * 6, rgba(c.r, c.g, c.b, c.a * (0.5f + t * 0.5f)));
    prev = p;
  }
  float t = 1 - 1.0f / N;
  cw_vec2 b = cw_v2(cx - side * w * 0.3f + side * powf(t, 2.4f) * w, cy + ht * 0.5f - t * ht);
  float an = atan2f(prev.y - b.y, prev.x - b.x), s = 24;
  cw_vec2 tri[3] = { cw_v2(prev.x + cosf(an) * s * 0.7f, prev.y + sinf(an) * s * 0.7f), cw_v2(prev.x + cosf(an + 2.5f) * s, prev.y + sinf(an + 2.5f) * s),
                     cw_v2(prev.x + cosf(an - 2.5f) * s, prev.y + sinf(an - 2.5f) * s) };
  cw_r2d_polygon(tri, 3, c);
}

/* THE NUDGE as the bowler sees it: a swirl round the ball turning the way its spin is wound (faster and brighter the
 * more spin), a bent arrow over it pointing where the spin takes it, and lights ahead of it to the rack where it will go */
static void nudge_hud(void) {
  const bw_shot *s = &G.shot;
  if (G.state != ST_ROLL || G.sim.crossed || G.sim.in_gutter || G.sim.hit_rack) return;
  float rad;
  cw_vec2 bc = ball_on_screen(&rad);
  float c = s->curve, k = fabsf(c);
  /* on screen, + spin (the bowler's right, -x) bends to the right */
  float side = c > 0 ? 1.0f : -1.0f;
  static float turn;
  turn += side * (1.5f + 9 * k) * (1.0f / 60.0f);
  if (k > 0.02f) {
    for (int arm = 0; arm < 3; arm++) {
      float a0 = turn + (float)arm * 2.0944f;
      cw_vec2 prev = cw_v2(0, 0);
      for (int i = 0; i <= 10; i++) {
        float t = (float)i / 10, an = a0 + side * t * 1.6f, r = rad * (1.12f + 0.18f * t);
        cw_vec2 q = cw_v2(bc.x + cosf(an) * r, bc.y + sinf(an) * r * 0.55f);
        if (i) cw_r2d_line(prev, q, 3 + 4 * t, rgba(1, 0.95f, 0.7f, (0.25f + 0.65f * k) * t));
        prev = q;
      }
    }
    hook_arrow(bc.x, bc.y - rad - 70, 90, side * fminf(1, 0.35f + k), rgba(1, 0.9f, 0.4f, 0.55f + 0.45f * k));
  }
  /* the lights ahead: where the ball goes with the spin it has now */
  float bx, by, bz;
  bw_sim_ball_pos(&G.sim, &bx, &by, &bz);
  t3_vec3 v = cw_body3d_velocity(G.sim.ball);
  float vx = v.x * BW_PPM, vz = v.z * BW_PPM, end = BW_PIN_ROW_Z - BW_PIN_SPACING;
  if (vz < 100) return;
  for (int i = 1; i <= 14; i++) {
    float z = bz + (end - bz) * (float)i / 14;
    float x = bw_nudge_predict(bx, bz, vx, vz, s->curve, z);
    cw_vec2 q = to_screen(x, 4, z);
    if (hypotf(q.x - bc.x, q.y - bc.y) < rad + 8) continue;
    cw_r2d_circle(q, 6 - 3 * (float)i / 14, 12, rgba(1, 0.92f, 0.55f, 0.75f - 0.35f * (float)i / 14));
  }
}

/* a computer bowler's ball: the first person at the table may hurry it along (a fast-forward sign while it does) */
static void hurry_line(void) {
  int up = G.match.up, who = -1;
  if (G.seat[up].kind != SEAT_CPU || G.state == ST_DONE || G.state == ST_SETUP) return;
  for (int p = 0; p < G.players && who < 0; p++)
    if (G.seat[p].kind != SEAT_CPU) who = p;
  if (who < 0) return;
  const float y = 1004;
  if (G.ff) {
    cw_r2d_round_rect(cw_rect_make(960 - 70, y - 12, 140, 66), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.8f));
    for (int k = 0; k < 2; k++) {
      float x = 930 + (float)k * 34;
      cw_vec2 tri[3] = { cw_v2(x, y + 4), cw_v2(x + 30, y + 21), cw_v2(x, y + 38) };
      cw_r2d_polygon(tri, 3, rgba(1, 0.92f, 0.55f, 0.95f));
    }
    return;
  }
  if (cw_prompt_device_of(who) == CW_PROMPT_TOUCH || !cw_shell_prompts_shown()) return;
  const char *line = "{throw}: faster";
  cw_vec2 sz = cw_prompt_text_size(font, line, who, 36);
  cw_r2d_round_rect(cw_rect_make(960 - (sz.x + 70) * 0.5f, y - 10, sz.x + 70, 62), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.75f));
  prompt(line, who, cw_v2(960, y), 36, QUIET, CW_ALIGN_CENTER);
}

/* the bowler's line at the foot of the screen: what to press now (aiming, holding the meter, steering the roll). With
 * Settings, Show controls off only "let go to roll" stays, which a held meter waits for */
static void help_line(void) {
  int up = G.match.up;
  const seat_info *st = &G.seat[up];
  const bw_shot *s = &G.shot;
  if (st->kind == SEAT_CPU) return;
  bool touch = G.dragging || cw_prompt_device_of(up) == CW_PROMPT_TOUCH;
  const char *line = NULL;
  if (G.state == ST_AIM && !s->power_set) {
    if (s->charging) line = "Let go of {throw} to roll!";
    else if (touch) line = "Drag down anywhere and let go to roll!";
    else line = st->helper ? "{aim_left|aim_right}: aim    hold {throw}: power, let go: roll!"
                           : "{aim_left|aim_right}: aim    {step_left|step_right}: step    hold {throw}: power, let go: roll!";
  } else if (G.state == ST_ROLL && !G.sim.crossed && !G.sim.in_gutter && !G.sim.hit_rack && s->nudge_used < BW_NUDGE_BUDGET) {
    line = touch ? "Hold a side: steer the spin" : "{aim_left|aim_right}: steer the spin";
  }
  if (!line || (!cw_shell_prompts_shown() && !(G.state == ST_AIM && s->charging))) return;
  const float y = 1004;
  bool glyphs = strchr(line, '{') != NULL;
  cw_vec2 sz = glyphs ? cw_prompt_text_size(font, line, up, 40) : cw_v2(cw_font_measure(font, line, &(cw_text_style){ .size = 40 }).width, 40);
  float w = sz.x + 80;
  cw_r2d_round_rect(cw_rect_make(960 - w * 0.5f, y - 12, w, 66), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.8f));
  if (glyphs) prompt(line, up, cw_v2(960, y), 40, QUIET, CW_ALIGN_CENTER);
  else text(line, 960, y, 40, QUIET, CW_ALIGN_CENTER);
}

/* the turn card: whose ball it is, in their colour, over the lane's near end (the elves stay in view, waving): a cream
 * card with dark ink like the score cards, the seat's colour along its foot */
static void turn_card(void) {
  float t = G.state == ST_TURN ? G.card_t : G.state_t, in = G.state == ST_TURN ? fminf(1, t / 0.25f) : 1, out = G.state == ST_TURN ? 1 : fmaxf(0, 1 - t / 0.3f);
  float a = in * out;
  if (a <= 0.01f) return;
  int up = G.match.up;
  float s = 0.85f + 0.15f * in * in * (3 - 2 * in), cx = 560, cy = 560;
  cw_rect r = cw_rect_make(cx - 300 * s, cy - 100 * s, 600 * s, 240 * s);
  card(r, 30 * s, a);
  cw_color sc = seat_color(up);
  cw_r2d_round_rect(cw_rect_make(r.x + 26 * s, r.y + r.h - 16 * s, r.w - 52 * s, 7 * s), 3.5f * s, 4, rgba(sc.r, sc.g, sc.b, a));
  ornament(cx - 190 * s, cy + 6 * s, 52 * s, up);
  char b[48];
  snprintf(b, sizeof b, "%s!", seat_name(up));
  cw_color c = deep(up);
  c.a = a;
  ink_text(b, cx + 70 * s, cy - 88 * s, 96 * s, c, CW_ALIGN_CENTER);
  const bw_game *g = &G.match.games[up];
  snprintf(b, sizeof b, "Frame %d of %d", g->frame, G.nframes);
  ink_text(b, cx + 70 * s, cy + 16 * s, 34 * s, rgba(CARD_SOFT.r, CARD_SOFT.g, CARD_SOFT.b, a), CW_ALIGN_CENTER);
  if (G.seat[up].kind != SEAT_CPU && G.state == ST_TURN && G.card_t > 0.35f) {
    /* the prompt on a dark strip, as the setup and results cards have theirs */
    const char *line = "{throw}: go!";
    cw_vec2 sz = cw_prompt_text_size(font, line, up, 32 * s);
    cw_r2d_round_rect(cw_rect_make(cx + 70 * s - sz.x * 0.5f - 22 * s, cy + 58 * s, sz.x + 44 * s, 48 * s), 16 * s, 6, rgba(0.03f, 0.05f, 0.09f, 0.88f * a));
    prompt(line, up, cw_v2(cx + 70 * s, cy + 62 * s), 32 * s, rgba(QUIET.r, QUIET.g, QUIET.b, a), CW_ALIGN_CENTER);
  }
}

/* ── the setup card ────────────────────────────────────────────────── */

static cw_rect setup_row_rect(int row) {
  int rows = SETUP_ROWS(G.players);
  float h = 96, gap = 14, total = (float)rows * h + (float)(rows - 1) * gap, y0 = 600 - total * 0.5f + 30;
  return cw_rect_make(560, y0 + (float)row * (h + gap), 800, h);
}
int hud_setup_row_at(float x, float y) {
  for (int r = 0; r < SETUP_ROWS(G.players); r++) {
    cw_rect q = setup_row_rect(r);
    if (x >= q.x && x <= q.x + q.w && y >= q.y && y <= q.y + q.h) return r;
  }
  return -1;
}
/* a picture of the bumpers: two candy-cane rails either side of a little lane */
static void bumper_icon(float cx, float cy, bool on) {
  cw_r2d_round_rect(cw_rect_make(cx - 34, cy - 30, 68, 60), 6, 4, rgba(0.78f, 0.58f, 0.36f, 1));
  for (int s = -1; s <= 1; s += 2) {
    float x = cx + (float)s * 42;
    if (on) {
      cw_r2d_round_rect(cw_rect_make(x - 8, cy - 32, 16, 64), 8, 4, rgba(0.98f, 0.96f, 0.94f, 1));
      for (int k = 0; k < 4; k++) {
        cw_vec2 q[4] = { cw_v2(x - 8, cy - 26 + (float)k * 16), cw_v2(x + 8, cy - 32 + (float)k * 16), cw_v2(x + 8, cy - 24 + (float)k * 16), cw_v2(x - 8, cy - 18 + (float)k * 16) };
        cw_r2d_polygon(q, 4, rgba(0.85f, 0.08f, 0.12f, 1));
      }
    } else cw_r2d_rect(cw_rect_make(x - 8, cy - 30, 16, 60), rgba(0.25f, 0.27f, 0.32f, 1));
  }
  cw_r2d_circle(cw_v2(cx, cy + 12), 13, 20, rgba(0.89f, 0.16f, 0.18f, 1));
}
/* the setup card: a cream card with dark ink like the score cards and the results, a red band with the title */
static void setup_card(void) {
  cw_r2d_rect(cw_rect_make(0, 0, 1920, 1080), rgba(0.01f, 0.02f, 0.04f, 0.30f));
  int rows = SETUP_ROWS(G.players);
  cw_rect first = setup_row_rect(0), last = setup_row_rect(rows - 1);
  card(cw_rect_make(520, first.y - 130, 880, last.y + last.h - first.y + 196), 34, 1);
  cw_r2d_round_rect(cw_rect_make(538, first.y - 112, 844, 94), 22, 8, rgba(0.80f, 0.10f, 0.12f, 1));
  for (int k = 0; k < 9; k++)
    if (k != 3 && k != 4 && k != 5) snowflake(580 + (float)k * 95, first.y - 65 + 6 * sinf(T * 1.4f + (float)k), 12, T * 0.3f + (float)k, rgba(1, 1, 1, 0.45f));
  text_over("Get ready!", 960, first.y - 104, 64, GOLD);
  for (int r = 0; r < rows; r++) {
    cw_rect q = setup_row_rect(r);
    bool cur = r == G.setup_cursor;
    float cy = q.y + q.h * 0.5f;
    if (r < G.players + 1) {
      cw_r2d_round_rect(q, 18, 6, cur ? CARD_LIVE : CARD_BOX);
      if (cur) cw_r2d_round_rect_lines(q, 18, 4, 6, rgba(0.85f, 0.55f, 0.0f, 0.75f + 0.25f * sinf(T * 5)));
    }
    if (r < G.players) {
      ornament(q.x + 56, cy + 4, 30, r);
      ink_text(seat_name(r), q.x + 104, cy - 26, 46, deep(r), CW_ALIGN_LEFT);
      if (G.seat[r].kind == SEAT_CPU) ink_text(G.seat[r].level == 0 ? "CPU Easy" : G.seat[r].level == 1 ? "CPU" : "CPU Hard", q.x + 260, cy - 18, 32, CARD_SOFT, CW_ALIGN_LEFT);
      bumper_icon(q.x + 480, cy, G.seat[r].helper);
      ink_text(G.seat[r].helper ? "Bumpers" : "No bumpers", q.x + 780, cy - 20, 34, G.seat[r].helper ? CARD_INK : CARD_SOFT, CW_ALIGN_RIGHT);
    } else if (r == G.players) {
      ink_text("Game", q.x + 40, cy - 26, 46, CARD_INK, CW_ALIGN_LEFT);
      for (int k = 0; k < 2; k++) {
        bool on = (k == 0) == (G.nframes == 5);
        cw_rect chip = cw_rect_make(q.x + 300 + (float)k * 240, q.y + 16, 210, q.h - 32);
        cw_r2d_round_rect(chip, 14, 5, on ? rgba(0.80f, 0.10f, 0.12f, 1) : CARD);
        if (!on) cw_r2d_round_rect_lines(chip, 14, 2, 5, CARD_LINE);
        ink_text(k == 0 ? "Short: 5" : "Full: 10", chip.x + chip.w * 0.5f, chip.y + 10, 38, on ? SNOW : CARD_SOFT, CW_ALIGN_CENTER);
      }
    } else {
      /* the Bowl! button: green, gold-edged when picked */
      cw_r2d_round_rect(q, 18, 6, cur ? rgba(0.13f, 0.52f, 0.25f, 1) : rgba(0.20f, 0.42f, 0.27f, 1));
      if (cur) cw_r2d_round_rect_lines(q, 18, 5, 6, rgba(GOLD.r, GOLD.g, GOLD.b, 0.75f + 0.25f * sinf(T * 5)));
      text("Bowl!", 960, cy - 34, 62, cur ? GOLD : SNOW, CW_ALIGN_CENTER);
    }
  }
  int hp = -1; /* the prompts follow the first player's pad */
  const char *line = "{ui_up|ui_down}: pick    {ui_accept}: change    on Bowl!: {ui_accept}";
  /* the prompts on a dark strip at the card's foot, as the results card has them (the engine's glyphs are drawn for a
   * dark ground) */
  cw_vec2 sz = cw_prompt_text_size(font, line, hp, 32);
  float py = last.y + last.h + 16;
  cw_r2d_round_rect(cw_rect_make(960 - sz.x * 0.5f - 30, py - 6, sz.x + 60, 52), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.88f));
  prompt(line, hp, cw_v2(960, py), 32, QUIET, CW_ALIGN_CENTER);
}

/* ── the results ───────────────────────────────────────────────────── */

static void results(void) {
  float a = fminf(1, G.state_t / 0.6f);
  a = a * a * (3 - 2 * a);
  if (a <= 0.01f) return;
  static const char *const AWARD[5] = { "Top score!", "Star catcher!", "Strike star!", "Spare hero!", "Super bowler!" };
  int n = G.players;
  /* the card at the left, the elves cheering under the winner's ornament to its right; it slides in from the left */
  const float W = 700, RH = 132, X = 60 - (1 - a) * 120;
  /* the prompt follows the first person at the table; a game of computer bowlers alone (a demo) has nobody to ask */
  int hp = -1;
  for (int p = G.players - 1; p >= 0; p--)
    if (G.seat[p].kind != SEAT_CPU) hp = p;
  float h = 150 + (float)n * RH + (hp >= 0 ? 70 : 10), top = 540 - h * 0.5f + 20;
  card(cw_rect_make(X, top, W, h), 30, a);
  cw_r2d_round_rect(cw_rect_make(X + 18, top + 18, W - 36, 104), 22, 8, rgba(0.80f, 0.10f, 0.12f, a));
  for (int k = 0; k < 9; k++) {
    float sx = X + 50 + (float)k * 75, sy = top + 70 + 6 * sinf(T * 1.4f + (float)k);
    if (k != 4) snowflake(sx, sy, 12, T * 0.3f + (float)k, rgba(1, 1, 1, 0.45f * a));
  }
  text_over("Great game!", X + W * 0.5f, top + 26, 70, rgba(GOLD.r, GOLD.g, GOLD.b, a));
  /* best first */
  int order[4] = { 0, 1, 2, 3 };
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      if (total_of(order[j]) > total_of(order[i])) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  for (int i = 0; i < n; i++) {
    int p = order[i];
    float y = top + 140 + (float)i * RH;
    /* each row arrives a moment after the one above it */
    float ra = CW_CLAMP((G.state_t - 0.4f - 0.18f * (float)i) / 0.35f, 0, 1);
    ra = ra * ra * (3 - 2 * ra) * a;
    if (ra <= 0.01f) continue;
    bool win = (G.winner_mask >> p) & 1;
    cw_r2d_round_rect(cw_rect_make(X + 24, y, W - 48, RH - 14), 20, 6, win ? rgba(1.0f, 0.90f, 0.55f, ra) : rgba(CARD_BOX.r, CARD_BOX.g, CARD_BOX.b, ra));
    ornament(X + 84, y + 62, 38, p);
    if (win) {
      /* a gold crown on the winner's ornament */
      float cx = X + 84, cy = y + 8;
      cw_vec2 cr[7] = { cw_v2(cx - 30, cy + 22), cw_v2(cx - 30, cy - 6), cw_v2(cx - 15, cy + 10), cw_v2(cx, cy - 12), cw_v2(cx + 15, cy + 10), cw_v2(cx + 30, cy - 6), cw_v2(cx + 30, cy + 22) };
      cw_r2d_polygon(cr, 7, rgba(GOLD.r, GOLD.g, GOLD.b, ra));
      cw_r2d_polygon_lines(cr, 7, 2, rgba(0.6f, 0.38f, 0.0f, ra));
    }
    cw_color nc = deep(p);
    nc.a = ra;
    ink_text(seat_name(p), X + 144, y + 10, 50, nc, CW_ALIGN_LEFT);
    ink_text(AWARD[G.award[p] < 0 ? 4 : G.award[p]], X + 146, y + 66, 32, rgba(CARD_INK.r, CARD_INK.g, CARD_INK.b, 0.85f * ra), CW_ALIGN_LEFT);
    for (int k = 0; k < G.seat[p].stars && k < 6; k++) {
      star_shape(X + 380 + (float)k * 30, y + 82, 13, 0, rgba(GOLD.r, GOLD.g, GOLD.b, ra));
      star_lines(X + 380 + (float)k * 30, y + 82, 13);
    }
    char b[16];
    snprintf(b, sizeof b, "%d", total_of(p));
    ink_text(b, X + W - 46, y + 16, 80, rgba(CARD_INK.r, CARD_INK.g, CARD_INK.b, ra), CW_ALIGN_RIGHT);
    /* and beside the row, the bowler's whole card: every frame's boxes and totals to the last ball of the last frame */
    sheet_at(p, (X + W + 1920) * 0.5f, y + 18, ra);
  }
  if (G.state_t > 1.2f && hp >= 0) {
    const char *line = "{throw}: play again    {ui_back}: setup";
    cw_vec2 sz = cw_prompt_text_size(font, line, hp, 34);
    cw_r2d_round_rect(cw_rect_make(X + W * 0.5f - sz.x * 0.5f - 30, top + h - 66, sz.x + 60, 56), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.88f * a));
    prompt(line, hp, cw_v2(X + W * 0.5f, top + h - 60), 34, QUIET, CW_ALIGN_CENTER);
  }
}

/* ── particles ─────────────────────────────────────────────────────── */

static float rnd(void) {
  static uint32_t s = 0x1234567u;
  s = s * 1664525u + 1013904223u;
  return (float)(s >> 8) / 16777216.0f;
}
void hud_burst(int kind) {
  /* from over the rack: snowflakes and confetti for a strike or a spare, gold stars for the star elf */
  cw_vec2 o = to_screen(0, BW_PIN_H * 0.8f, BW_PIN_ROW_Z + BW_PIN_SPACING);
  int n = kind == 2 ? 90 : kind == 1 ? 50 : 24;
  static const cw_color CONF[5] = { { 0.95f, 0.2f, 0.22f, 1 }, { 0.25f, 0.8f, 0.35f, 1 }, { 0.98f, 0.8f, 0.3f, 1 }, { 0.35f, 0.6f, 1, 1 }, { 1, 1, 1, 1 } };
  for (int i = 0; i < n && G.nfx < NFX; i++) {
    fx *f = &G.fx[G.nfx++];
    float a = rnd() * 6.2831853f, sp = (kind == 2 ? 520 : 380) * (0.35f + rnd());
    f->x = o.x + cosf(a) * 10, f->y = o.y + sinf(a) * 10;
    f->vx = cosf(a) * sp, f->vy = sinf(a) * sp - (kind == 3 ? 260 : 340);
    f->life = (kind == 2 ? 2.4f : 1.9f) * (0.7f + 0.5f * rnd()), f->age = 0;
    f->kind = kind == 3 ? 2 : (i % 3 == 0 ? 0 : 1);
    f->size = f->kind == 0 ? 12 + 10 * rnd() : f->kind == 2 ? 14 + 8 * rnd() : 7 + 5 * rnd();
    f->rot = rnd() * 6.28f, f->spin = (rnd() - 0.5f) * 8;
    f->c = f->kind == 2 ? GOLD : CONF[i % 5];
  }
}
void hud_puff(float x, float y, float z, float power) {
  /* a little puff, a few snowflakes and a sparkle or two flung out from the hit, the harder the more */
  cw_vec2 o = to_screen(x, y, z);
  int n = 3 + (int)(power * 6);
  for (int i = 0; i < n && G.nfx < NFX; i++) {
    fx *f = &G.fx[G.nfx++];
    float a = rnd() * 6.2831853f, sp = (110 + 240 * power) * (0.4f + rnd());
    f->x = o.x + cosf(a) * 6, f->y = o.y + sinf(a) * 6;
    f->vx = cosf(a) * sp, f->vy = sinf(a) * sp - 120;
    f->life = 0.55f + 0.4f * rnd(), f->age = 0;
    f->kind = i % 3 == 2 ? 2 : 0;
    f->size = f->kind == 0 ? 6 + 6 * rnd() : 6 + 4 * rnd();
    f->rot = rnd() * 6.28f, f->spin = (rnd() - 0.5f) * 10;
    f->c = f->kind == 2 ? GOLD : (cw_color){ 1, 1, 1, 0.9f };
  }
}
void hud_tick(float dt) {
  T += dt;
  /* the results: confetti falls from the top of the screen the whole time, a few pieces a frame */
  if (G.state == ST_DONE && G.state_t > 0.3f) {
    static const cw_color CONF[6] = { { 0.95f, 0.2f, 0.22f, 1 }, { 0.25f, 0.8f, 0.35f, 1 }, { 0.98f, 0.8f, 0.3f, 1 }, { 0.35f, 0.6f, 1, 1 }, { 1, 1, 1, 1 }, { 0.75f, 0.4f, 1, 1 } };
    static float acc;
    for (acc += dt * 26; acc >= 1 && G.nfx < NFX; acc -= 1) {
      fx *f = &G.fx[G.nfx++];
      f->x = rnd() * 1920, f->y = -20 - rnd() * 40;
      f->vx = (rnd() - 0.5f) * 30, f->vy = 110 + 90 * rnd();
      f->life = 14, f->age = 0, f->kind = 3;
      f->size = 7 + 6 * rnd(), f->rot = rnd() * 6.28f, f->spin = (rnd() - 0.5f) * 5;
      f->c = CONF[G.nfx % 6];
    }
  }
  for (int i = 0; i < G.nfx;) {
    fx *f = &G.fx[i];
    f->age += dt;
    if (f->age >= f->life || f->y > 1140) { G.fx[i] = G.fx[--G.nfx]; continue; }
    f->x += f->vx * dt, f->y += f->vy * dt, f->rot += f->spin * dt;
    if (f->kind == 3) {
      /* the results' confetti: it drifts down, swaying, at its own pace */
      f->x += sinf(T * 1.7f + f->size * 3) * 40 * dt;
      i++;
      continue;
    }
    f->vy += (f->kind == 1 ? 380 : 240) * dt;
    float drag = f->kind == 1 ? 2.2f : 1.4f;
    f->vx *= 1 - dt * drag, f->vy *= 1 - dt * drag * 0.6f;
    i++;
  }
}
static void particles(void) {
  for (int i = 0; i < G.nfx; i++) {
    const fx *f = &G.fx[i];
    float k = f->age / f->life;
    /* swell in over the first tenth, fade over the last half */
    float a = f->kind == 3 ? fminf(1, f->age / 0.6f) : fminf(1, k / 0.1f) * fminf(1, (1 - k) / 0.5f);
    cw_color c = f->c;
    c.a *= a;
    if (f->kind == 0) snowflake(f->x, f->y, f->size, f->rot, c);
    else if (f->kind == 2) star_shape(f->x, f->y, f->size, f->rot, c);
    else {
      /* confetti: a little paper rectangle turning over (its width changes smoothly; its brightness does not) */
      float ca = cosf(f->rot), sa = sinf(f->rot), w = f->size, h = f->size * 0.5f * (0.4f + 0.6f * fabsf(sinf(f->rot * 1.7f)));
      cw_vec2 q[4] = { cw_v2(f->x + ca * w - sa * h, f->y + sa * w + ca * h), cw_v2(f->x - ca * w - sa * h, f->y - sa * w + ca * h),
                       cw_v2(f->x - ca * w + sa * h, f->y - sa * w - ca * h), cw_v2(f->x + ca * w + sa * h, f->y + sa * w - ca * h) };
      cw_r2d_polygon(q, 4, c);
    }
  }
}
/* little stars circling the dizzy elves' heads */
static void dizzy(void) {
  float h[10][3];
  int n = elves_dizzy_heads(h, 10);
  for (int i = 0; i < n; i++)
    for (int k = 0; k < 3; k++) {
      float a = T * 4 + (float)k * 2.094f + (float)i;
      cw_vec2 p = to_screen(h[i][0] + cosf(a) * 16, h[i][1] + 2 * sinf(a * 2), h[i][2] + sinf(a) * 16);
      star_shape(p.x, p.y, 6.5f, a, rgba(1, 0.9f, 0.35f, 0.9f));
    }
}

/* a seat on the keyboard or the mouse reads the pad's glyphs (every host maps the keyboard to pad 0, and the mouse has
 * no binding for the aim or the throw): its prompt device is forced to the pad, each frame, from its last-used device */
static void prompts_pad(void) {
  for (int p = 0; p < 4; p++) {
    cw_prompt_force_device(p, CW_PROMPT_NONE);
    cw_prompt_device d = cw_prompt_device_of(p);
    if (d == CW_PROMPT_KEYBOARD || d == CW_PROMPT_MOUSE) cw_prompt_force_device(p, CW_PROMPT_PAD);
  }
}

void hud_draw(void) {
  memset(hud_prompt_text, 0, sizeof hud_prompt_text);
  prompts_pad();
  if (G.state == ST_SETUP) {
    setup_card();
    audit_publish();
    return;
  }
  dizzy();
  if (G.state == ST_AIM && (G.seat[G.match.up].kind != SEAT_CPU || G.shot.charging)) aim_arrow();
  nudge_hud();
  if (G.state != ST_DONE) cards();
  /* the bowler's sheet: on their turn card and for the count; while they aim the rack has the top of the screen */
  if (G.state == ST_TURN || G.state == ST_ROLL) sheet(G.match.up, 124);
  /* the power meter: while a person aims (empty until the button is held, so it is there to be read), while anyone
   * holds it, and a moment after the release */
  if ((G.state == ST_AIM && (G.seat[G.match.up].kind != SEAT_CPU || G.shot.charging)) || (G.state == ST_ROLL && G.power_shown > 0)) power_meter();
  help_line();
  hurry_line();
  if (G.turn_card && (G.state == ST_TURN || (G.state == ST_AIM && G.state_t < 0.3f))) turn_card();
  particles();
  if (G.msg_t > 0) {
    /* the banner swells in over a fifth of a second and fades over its last second */
    float age = G.msg_len - G.msg_t, in = fminf(1, age / 0.2f), a = fminf(1, G.msg_t);
    float size = 160 * (0.85f + 0.15f * in * in * (3 - 2 * in));
    cw_color c = G.msg_c;
    c.a = a * in;
    text_over(G.msg, 960, 470 - size * 0.5f, size, c);
  } else if (G.state == ST_DONE) results();
  audit_publish();
}

/* the title's page: how to play, in pictures and few words */
void hud_page(cw_vec2 canvas) {
  float s = canvas.y / 1080.0f, x = canvas.x * 0.5f, y = 150 * s;
  cw_text_style st = { .size = 64 * s, .color = GOLD };
  cw_text_metrics m = cw_font_measure(font, "HOW TO PLAY", &st);
  AUDIT_TEXT("HOW TO PLAY", cw_v2(x - m.width * 0.5f, y), &st);
  y += 120 * s;
  static const char *const L[] = {
    "{aim_left|aim_right}: aim at the elves.",
    "Hold {throw}: the power meter fills. Let go to roll!",
    "Rolling? {aim_left|aim_right} steers the spin: hook it in!",
    "{step_left|step_right} steps across. Bumpers keep it out of the gutters.",
    "The gold star hat hops along the back: knock it down for a star!",
    "All ten in one ball: a STRIKE! In two: a SPARE!",
  };
  for (int i = 0; i < 6; i++) {
    audit_prompt(L[i], -1, cw_v2(x, y), 40 * s, QUIET, CW_ALIGN_CENTER, __LINE__);
    y += 86 * s;
  }
  star_shape(x - 520 * s, 690 * s, 22 * s, 0, GOLD);
  audit_publish();
}
