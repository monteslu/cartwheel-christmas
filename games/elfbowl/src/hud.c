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

/* the prompts drawn this frame, for the newcomer gate (hud.prompt); ELFBOWL_NO_PROMPTS (its control) draws none */
char hud_prompt_text[240];
static cw_vec2 prompt(const char *text_, int player, cw_vec2 pos, float size, cw_color c, cw_text_align al) {
  const char *np = cw_test_env("ELFBOWL_NO_PROMPTS");
  if (np && atoi(np)) return cw_v2(0, 0);
  size_t n = strlen(hud_prompt_text);
  snprintf(hud_prompt_text + n, sizeof hud_prompt_text - n, "%s%s", n ? " | " : "", text_);
  return cw_prompt_text(font, text_, player, pos, size, c, al);
}

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static const cw_color GOLD = { 0.98f, 0.80f, 0.30f, 1 }, QUIET = { 0.92f, 0.92f, 0.88f, 1 }, SNOW = { 1, 1, 1, 1 };
static const cw_color PANEL = { 0.03f, 0.05f, 0.09f, 0.88f };
/* the score cards and the sheet: cream card with dark ink, the seat's colour on its edge, so they read as part of a
 * bright workshop rather than a dark overlay */
static const cw_color CARD = { 0.995f, 0.975f, 0.93f, 0.96f }, CARD_INK = { 0.17f, 0.10f, 0.09f, 1 }, CARD_SOFT = { 0.47f, 0.38f, 0.34f, 1 };
static const cw_color CARD_LINE = { 0.80f, 0.72f, 0.60f, 1 }, CARD_BOX = { 0.93f, 0.89f, 0.81f, 1 }, CARD_LIVE = { 0.84f, 0.95f, 0.84f, 1 };
static const cw_color MARK_X = { 0.84f, 0.10f, 0.12f, 1 }, MARK_SPARE = { 0.12f, 0.38f, 0.86f, 1 };

void hud_init(cw_font f) { font = f; }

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
  cw_r2d_text(font, s, cw_v2(x, y), &st);
  return m.width;
}
/* text on the cream cards: ink, no drop shadow */
static float ink_text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c };
  cw_text_metrics m = cw_font_measure(font, s, &st);
  if (al == CW_ALIGN_CENTER) x -= m.width * 0.5f;
  else if (al == CW_ALIGN_RIGHT) x -= m.width;
  cw_r2d_text(font, s, cw_v2(x, y), &st);
  return m.width;
}
/* a seat's colour deep enough to read as ink on the cream cards */
static cw_color deep(int seat) {
  cw_color c = seat_color(seat);
  return seat % 4 == 3 ? rgba(0.72f, 0.46f, 0.0f, 1) : rgba(c.r * 0.82f, c.g * 0.82f, c.b * 0.82f, 1);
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
  cw_r2d_text(font, s, cw_v2(x - m.width * 0.5f, y), &st);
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

static void sheet(int p, float y) {
  int nf = G.nframes;
  bw_sheet_frame sh[BW_MAX_FRAMES];
  bw_sheet(G.match.games[p].rolls, G.match.games[p].nrolls, nf, sh);
  const float FW = nf == 5 ? 136 : 102, LAST = FW + (nf == 5 ? 36 : 44), H = 82;
  float w = FW * (float)(nf - 1) + LAST, x0 = 960 - w * 0.5f;
  card(cw_rect_make(x0 - 8, y - 6, w + 16, H + 12), 14, 1);
  for (int f = 0; f < nf; f++) {
    float fw = f == nf - 1 ? LAST : FW, x = x0 + (float)f * FW;
    bool live = f + 1 == G.match.games[p].frame && !G.match.games[p].done;
    if (live) cw_r2d_round_rect(cw_rect_make(x + 2, y, fw - 4, H), 10, 5, CARD_LIVE);
    if (f) cw_r2d_rect(cw_rect_make(x, y + 6, 2, H - 12), CARD_LINE);
    char b[16];
    snprintf(b, sizeof b, "%d", f + 1);
    ink_text(b, x + 12, y + 4, 20, live ? CARD_INK : CARD_SOFT, CW_ALIGN_LEFT);
    int nb = f == nf - 1 ? 3 : 2;
    const float BS = 34;
    for (int r = 0; r < nb; r++) {
      float bx = x + fw - 8 - (float)(nb - r) * BS;
      cw_rect box = cw_rect_make(bx, y + 6, BS - 4, BS - 4);
      cw_r2d_round_rect(box, 5, 4, CARD_BOX);
      const char *m = sh[f].marks[r];
      if (m[0]) ink_text(m, bx + (BS - 4) * 0.5f, y + 5, 27, m[0] == 'X' ? MARK_X : m[0] == '/' ? MARK_SPARE : CARD_INK, CW_ALIGN_CENTER);
    }
    if (sh[f].total >= 0) {
      snprintf(b, sizeof b, "%d", sh[f].total);
      ink_text(b, x + fw * 0.5f, y + 38, 40, CARD_INK, CW_ALIGN_CENTER);
    }
  }
}

/* ── the aim ───────────────────────────────────────────────────────── */

/* the hook's pull across the lane for a full curve (spin 1) at power p, px, at z: read off the simulation itself
 * (tools/simcheck.c path 0 <power> 0.25, scaled up) for powers 0.3 to 1.0, at 16 points from the foul line to the head
 * pin. The path is very nearly linear in the curve, so a curve c moves the ball c times as far. */
static float hook_dx(float power, float z) {
  static const float D[8][16] = {
    { 0, 1, 1, 1, 1, 1, 1, 0, -1, -3, -6, -10, -15, -15, -15, -15 },        { 0, 1, 2, 2, 3, 3, 3, 2, 0, -3, -7, -14, -24, -38, -60, -92 },
    { 0, 1, 3, 4, 5, 6, 6, 6, 4, 0, -6, -16, -30, -51, -85, -133 },        { 0, 1, 3, 6, 8, 10, 11, 10, 9, 4, -3, -14, -32, -59, -107, -175 },
    { 0, 1, 3, 6, 9, 13, 15, 16, 14, 10, 2, -11, -32, -66, -118, -190 },   { 0, 2, 4, 6, 10, 14, 18, 20, 19, 15, 7, -7, -31, -65, -113, -180 },
    { 0, 2, 4, 7, 10, 13, 16, 19, 19, 16, 7, -7, -29, -59, -98, -153 },    { 0, 1, 3, 5, 7, 9, 10, 9, 7, 1, -9, -25, -50, -85, -134, -203 },
  };
  float pi = CW_CLAMP((power - 0.3f) / 0.1f, 0, 6.999f), zi = CW_CLAMP((z - (BW_FOUL_Z + BW_BALL_R)) / (BW_PIN_ROW_Z - BW_FOUL_Z - BW_BALL_R) * 16 - 1, -1, 14.999f);
  int p0 = (int)pi, z0 = (int)floorf(zi);
  float pf = pi - (float)p0, zf = zi - (float)z0;
  float a0 = z0 < 0 ? 0 : D[p0][z0], a1 = D[p0][z0 + 1], b0 = z0 < 0 ? 0 : D[p0 + 1][z0], b1 = D[p0 + 1][z0 + 1];
  return (a0 + (a1 - a0) * zf) * (1 - pf) + (b0 + (b1 - b0) * zf) * pf;
}

static void aim_arrow(void) {
  const bw_shot *s = &G.shot;
  const seat_info *st = &G.seat[G.match.up];
  float frac = s->power_set ? s->power : s->pull / BW_MAX_PULL;
  float live_spin = s->spin_set ? s->spin : bw_spin_value(s->spin_pos);
  float bx, by, bz;
  bw_sim_ball_pos(&G.sim, &bx, &by, &bz);
  bz = BW_FOUL_Z + BW_BALL_R;
  /* the ball's outline on screen: from the camera high behind, the ball covers the boards for a way in front of it, and
   * the line and the arrow start past it */
  float rx, ry, rz;
  bw_sim_ball_pos(&G.sim, &rx, &ry, &rz);
  cw_vec2 bc = to_screen(rx, ry, rz), btop = to_screen(rx, ry + BW_BALL_R, rz), bside = to_screen(rx + BW_BALL_R, ry, rz);
  float rad = fmaxf(fabsf(btop.y - bc.y), fabsf(bside.x - bc.x));
  /* where the ball will go: a dotted line of little lights down the lane to the rack, straight along the line, and once
   * the curve meter runs bending the way (and as far) the meter would curve it now */
  {
    float len = BW_PIN_ROW_Z - bz;
    float curve = !st->helper && s->power_set ? live_spin * BW_CURVE_MAX : 0;
    const int n = 32;
    for (int i = 1; i <= n; i++) {
      float f = (float)i / (float)n, dz = f * len;
      float x = bx + tanf(s->aim) * dz + curve * hook_dx(frac, bz + dz);
      if (st->helper) x = CW_CLAMP(x, -BW_LANE_W * 0.5f + BW_BALL_R, BW_LANE_W * 0.5f - BW_BALL_R);
      cw_vec2 q = to_screen(x, 4, bz + dz);
      if (hypotf(q.x - bc.x, q.y - bc.y) < rad + 8) continue;
      float a = (0.9f - 0.35f * f) * (0.75f + 0.25f * sinf(T * 6 - (float)i * 0.5f));
      cw_r2d_circle(q, 7.5f - 3.5f * f, 12, rgba(1, 0.92f, 0.55f, a));
    }
  }
  if (frac < 0.001f) return;
  /* the power: an arrow from the front of the ball up the line, longer and redder the harder the throw (seen from
   * behind the bowler, a pull drawn back toward the camera would leave the picture), from just past the ball's outline */
  float r1 = BW_BALL_R + 420 + frac * 800;
  cw_vec2 bp = to_screen(bx + sinf(s->aim) * r1, 6, bz + cosf(s->aim) * r1);
  float ux = bp.x - bc.x, uy = bp.y - bc.y, ul = sqrtf(ux * ux + uy * uy);
  if (ul < 1) return;
  ux /= ul, uy /= ul;
  float lead = rad + 14;
  /* never shorter than its head and a stub of shaft: a gentle pull still reads as an arrow */
  if (ul < lead + 70) bp = cw_v2(bc.x + ux * (lead + 70), bc.y + uy * (lead + 70)), ul = lead + 70;
  cw_vec2 pp = cw_v2(bc.x + ux * lead, bc.y + uy * lead);
  ul -= lead;
  float nx = -uy, ny = ux, head = fminf(ul * 0.4f, 60), hw = 24, sw = 9;
  cw_vec2 j = cw_v2(bp.x - ux * head, bp.y - uy * head);
  cw_color c = rgba(1, 0.84f - 0.6f * frac, 0.22f - 0.16f * frac, s->power_set ? 0.97f : 0.92f);
  cw_vec2 shaft[4] = { cw_v2(pp.x + nx * sw, pp.y + ny * sw), cw_v2(j.x + nx * sw, j.y + ny * sw), cw_v2(j.x - nx * sw, j.y - ny * sw), cw_v2(pp.x - nx * sw, pp.y - ny * sw) };
  cw_vec2 tip[3] = { bp, cw_v2(j.x + nx * hw, j.y + ny * hw), cw_v2(j.x - nx * hw, j.y - ny * hw) };
  cw_r2d_polygon_lines(shaft, 4, 3, rgba(0, 0, 0, 0.5f));
  cw_r2d_polygon(shaft, 4, c);
  cw_r2d_polygon(tip, 3, c);
  cw_r2d_polygon_lines(tip, 3, 3, rgba(0, 0, 0, 0.55f));
}

/* the ball's path as the bowler sees it from behind: up the lane from (cx, cy + ht / 2), bending side (-1 left, 1 right,
 * 0 straight) by the end */
static void hook_arrow(float cx, float cy, float ht, float side, cw_color c) {
  const int N = 16;
  float w = ht * 0.75f;
  cw_vec2 prev = cw_v2(cx - side * w * 0.3f, cy + ht * 0.5f);
  for (int i = 1; i <= N; i++) {
    float t = (float)i / N;
    cw_vec2 p = cw_v2(cx - side * w * 0.3f + side * powf(t, 2.4f) * w, cy + ht * 0.5f - t * ht);
    cw_r2d_line(prev, p, 4 + t * 4, rgba(c.r, c.g, c.b, 0.5f + t * 0.5f));
    prev = p;
  }
  float t = 1 - 1.0f / N;
  cw_vec2 b = cw_v2(cx - side * w * 0.3f + side * powf(t, 2.4f) * w, cy + ht * 0.5f - t * ht);
  float an = atan2f(prev.y - b.y, prev.x - b.x), s = 18;
  cw_vec2 tri[3] = { cw_v2(prev.x + cosf(an) * s * 0.7f, prev.y + sinf(an) * s * 0.7f), cw_v2(prev.x + cosf(an + 2.5f) * s, prev.y + sinf(an + 2.5f) * s),
                     cw_v2(prev.x + cosf(an - 2.5f) * s, prev.y + sinf(an - 2.5f) * s) };
  cw_r2d_polygon(tri, 3, c);
}

static void curve_meter(void) {
  const bw_shot *s = &G.shot;
  const float W = 900, X = (1920 - W) * 0.5f, Y = 990, H = 62;
  const cw_color HL = { 0.55f, 0.85f, 1.0f, 1 }, HR = { 1.0f, 0.62f, 0.45f, 1 };
  cw_r2d_round_rect(cw_rect_make(X - 22, Y - 52, W + 44, H + 66), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.88f));
  int up = G.match.up;
  if (G.seat[up].kind == SEAT_CPU) text("Curve!", 960, Y - 48, 30, QUIET, CW_ALIGN_CENTER);
  else if (cw_prompt_device_of(up) == CW_PROMPT_TOUCH) text("Tap: curve!", 960, Y - 48, 30, QUIET, CW_ALIGN_CENTER);
  else prompt("{throw}: curve and roll", up, cw_v2(960, Y - 50), 30, QUIET, CW_ALIGN_CENTER);
  const int SEG = 40;
  for (int i = 0; i < SEG; i++) {
    float t = (float)i / (SEG - 1) * 2 - 1, k = fabsf(t);
    cw_color c = t < 0 ? HL : HR;
    cw_r2d_rect(cw_rect_make(X + (float)i * (W / SEG), Y, W / SEG + 1, H), rgba(c.r * k + 0.16f * (1 - k), c.g * k + 0.18f * (1 - k), c.b * k + 0.22f * (1 - k), 0.30f + k * 0.30f));
  }
  float dw = W * BW_SPIN_DEAD;
  cw_r2d_rect(cw_rect_make(X + W * 0.5f - dw, Y, dw * 2, H), rgba(0.82f, 0.84f, 0.90f, 0.22f));
  cw_r2d_rect_lines(cw_rect_make(X + W * 0.5f - dw, Y, dw * 2, H), 2, rgba(1, 1, 1, 0.3f));
  /* the ends curve that way, the middle rolls straight: small paths up the lane, as the ball will go */
  for (int k = 0; k < 3; k++) {
    float x = X + W * (0.12f + 0.12f * (float)k);
    hook_arrow(x, Y + H * 0.5f, H - 14, -1, HL);
    hook_arrow(X + W - (x - X), Y + H * 0.5f, H - 14, 1, HR);
  }
  hook_arrow(960, Y + H * 0.5f, H - 14, 0, rgba(1, 1, 1, 0.9f));
  float mx = X + (s->spin_pos * 0.5f + 0.5f) * W;
  cw_r2d_rect(cw_rect_make(mx - 30, Y - 16, 60, H + 32), rgba(1, 1, 1, 0.18f));
  cw_r2d_rect(cw_rect_make(mx - 14, Y - 12, 28, H + 24), s->spin_set ? GOLD : rgba(1, 1, 1, 1));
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
  if (cw_prompt_device_of(who) == CW_PROMPT_TOUCH) return;
  const char *line = "{throw}: faster";
  cw_vec2 sz = cw_prompt_text_size(font, line, who, 36);
  cw_r2d_round_rect(cw_rect_make(960 - (sz.x + 70) * 0.5f, y - 10, sz.x + 70, 62), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.75f));
  prompt(line, who, cw_v2(960, y), 36, QUIET, CW_ALIGN_CENTER);
}

static void help_line(void) {
  int up = G.match.up;
  const seat_info *st = &G.seat[up];
  if (G.state != ST_AIM || G.shot.power_set || st->kind == SEAT_CPU) return;
  const float y = 1004;
  bool touch = cw_prompt_device_of(up) == CW_PROMPT_TOUCH;
  const char *line = touch ? (st->helper ? "Pull back from the ball and let go!" : "Pull back from the ball: the angle aims, the length is power")
                           : st->helper ? "{aim_left|aim_right}: aim    {throw}: roll!"
                                        : "{aim_left|aim_right}: aim    {step_left|step_right}: step    {pull_back}: power    {throw}: go";
  cw_vec2 sz = touch ? cw_v2(0, 0) : cw_prompt_text_size(font, line, up, 40);
  float w = touch ? 1300 : sz.x + 80;
  cw_r2d_round_rect(cw_rect_make(960 - w * 0.5f, y - 12, w, 66), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.8f));
  if (touch) text(line, 960, y, 40, QUIET, CW_ALIGN_CENTER);
  else prompt(line, up, cw_v2(960, y), 40, QUIET, CW_ALIGN_CENTER);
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

void hud_draw(void) {
  memset(hud_prompt_text, 0, sizeof hud_prompt_text);
  if (G.state == ST_SETUP) {
    setup_card();
    return;
  }
  dizzy();
  if (G.state == ST_AIM && G.seat[G.match.up].kind != SEAT_CPU) aim_arrow();
  if (G.state == ST_AIM && G.seat[G.match.up].kind == SEAT_CPU && G.shot.pull > 0) aim_arrow();
  if (G.state != ST_DONE) cards();
  /* the bowler's sheet: on their turn card and for the count; while they aim the rack has the top of the screen */
  if (G.state == ST_TURN || G.state == ST_ROLL) sheet(G.match.up, 124);
  if (G.state == ST_AIM && G.shot.power_set && !G.seat[G.match.up].helper) curve_meter();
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
}

/* the title's page: how to play, in pictures and few words */
void hud_page(cw_vec2 canvas) {
  float s = canvas.y / 1080.0f, x = canvas.x * 0.5f, y = 150 * s;
  cw_text_style st = { .size = 64 * s, .color = GOLD };
  cw_text_metrics m = cw_font_measure(font, "HOW TO PLAY", &st);
  cw_r2d_text(font, "HOW TO PLAY", cw_v2(x - m.width * 0.5f, y), &st);
  y += 120 * s;
  static const char *const L[] = {
    "{aim_left|aim_right}: aim at the elves. {throw}: roll!",
    "Bumpers keep the ball out of the gutters.",
    "No bumpers? Then {pull_back} draws the ball back for power,",
    "{step_left|step_right} steps across, and a meter sets the curve.",
    "The gold star hat hops along the back: knock it down for a star!",
    "All ten in one ball: a STRIKE! In two: a SPARE!",
  };
  for (int i = 0; i < 6; i++) {
    cw_prompt_text(font, L[i], -1, cw_v2(x, y), 40 * s, QUIET, CW_ALIGN_CENTER);
    y += (i == 2 ? 62 : 86) * s;
  }
  star_shape(x - 520 * s, 690 * s, 22 * s, 0, GOLD);
}
