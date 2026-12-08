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

#define CARD_H 118.0f
static void cards(void) {
  int n = G.players;
  float w = fminf(470, 1840.0f / (float)n), x0 = 960 - w * (float)n * 0.5f;
  for (int p = 0; p < n; p++) {
    bool up = p == G.match.up && G.state != ST_DONE;
    float x = x0 + (float)p * w + 6, y = 10, cw = w - 12;
    cw_color sc = seat_color(p);
    cw_r2d_round_rect(cw_rect_make(x, y, cw, CARD_H), 18, 8, up ? rgba(0.06f, 0.09f, 0.16f, 0.94f) : PANEL);
    if (up) {
      float k = 0.65f + 0.35f * sinf(T * 3.0f);
      cw_r2d_round_rect_lines(cw_rect_make(x - 2, y - 2, cw + 4, CARD_H + 4), 20, 4, 8, rgba(GOLD.r, GOLD.g, GOLD.b, k));
    }
    cw_r2d_rect(cw_rect_make(x + 16, y + CARD_H - 8, cw - 32, 4), rgba(sc.r, sc.g, sc.b, 0.9f));
    ornament(x + 52, y + 58, 30, p);
    text(seat_name(p), x + 96, y + 10, 40, ink(p), CW_ALIGN_LEFT);
    const char *kind = G.seat[p].kind == 2 ? (G.seat[p].level == 0 ? "CPU Easy" : G.seat[p].level == 1 ? "CPU" : "CPU Hard") : "";
    if (*kind) text(kind, x + 96, y + 58, 26, rgba(0.8f, 0.82f, 0.9f, 0.9f), CW_ALIGN_LEFT);
    char b[16];
    snprintf(b, sizeof b, "%d", total_of(p));
    text(b, x + cw - 22, y + 14, 70, SNOW, CW_ALIGN_RIGHT);
    /* stars earned */
    int st = G.seat[p].stars;
    for (int k = 0; k < st && k < 6; k++) star_shape(x + 110 + (float)k * 30 + (*kind ? 140 : 0), y + 86, 13, 0, GOLD);
    if (st > 6) {
      snprintf(b, sizeof b, "x%d", st);
      text(b, x + 110 + 6 * 30 + (*kind ? 140 : 0), y + 70, 28, GOLD, CW_ALIGN_LEFT);
    }
  }
}

static void sheet(int p, float y) {
  int nf = G.nframes;
  bw_sheet_frame sh[BW_MAX_FRAMES];
  bw_sheet(G.match.games[p].rolls, G.match.games[p].nrolls, nf, sh);
  const float FW = nf == 5 ? 150 : 112, LAST = FW + (nf == 5 ? 40 : 50), H = 96;
  float w = FW * (float)(nf - 1) + LAST, x0 = 960 - w * 0.5f;
  cw_r2d_round_rect(cw_rect_make(x0 - 8, y - 6, w + 16, H + 12), 14, 6, PANEL);
  for (int f = 0; f < nf; f++) {
    float fw = f == nf - 1 ? LAST : FW, x = x0 + (float)f * FW;
    bool live = f + 1 == G.match.games[p].frame && !G.match.games[p].done;
    if (live) cw_r2d_round_rect(cw_rect_make(x + 2, y, fw - 4, H), 10, 5, rgba(0.13f, 0.28f, 0.20f, 0.95f));
    if (f) cw_r2d_rect(cw_rect_make(x, y + 6, 2, H - 12), rgba(0.35f, 0.38f, 0.45f, 0.9f));
    char b[16];
    snprintf(b, sizeof b, "%d", f + 1);
    text(b, x + 14, y + 4, 22, rgba(1, 1, 1, live ? 0.95f : 0.6f), CW_ALIGN_LEFT);
    int nb = f == nf - 1 ? 3 : 2;
    const float BS = 38;
    for (int r = 0; r < nb; r++) {
      float bx = x + fw - 8 - (float)(nb - r) * BS;
      cw_rect box = cw_rect_make(bx, y + 6, BS - 4, BS - 4);
      cw_r2d_round_rect(box, 5, 4, rgba(0.08f, 0.09f, 0.13f, 0.95f));
      const char *m = sh[f].marks[r];
      if (m[0]) {
        cw_color c = m[0] == 'X' ? rgba(1.0f, 0.45f, 0.35f, 1) : m[0] == '/' ? rgba(0.5f, 0.85f, 1.0f, 1) : rgba(1, 1, 1, 0.92f);
        text(m, bx + (BS - 4) * 0.5f, y + 5, 30, c, CW_ALIGN_CENTER);
      }
    }
    if (sh[f].total >= 0) {
      snprintf(b, sizeof b, "%d", sh[f].total);
      text(b, x + fw * 0.5f, y + 44, 46, SNOW, CW_ALIGN_CENTER);
    }
  }
}

/* ── the aim ───────────────────────────────────────────────────────── */

static void aim_arrow(void) {
  const bw_shot *s = &G.shot;
  const seat_info *st = &G.seat[G.match.up];
  float frac = s->power_set ? s->power : s->pull / BW_MAX_PULL;
  float live_spin = s->spin_set ? s->spin : bw_spin_value(s->spin_pos);
  float bx, by, bz;
  bw_sim_ball_pos(&G.sim, &bx, &by, &bz);
  bz = BW_FOUL_Z + BW_BALL_R;
  /* where the ball will go: a dotted line of little lights down the lane (straight, or bending the meter's way) */
  {
    float len = st->helper ? BW_PIN_ROW_Z - bz : 1500;
    int n = st->helper ? 30 : 18;
    for (int i = 1; i <= n; i++) {
      float f = (float)i / (float)n, dz = f * len;
      float dx = sinf(s->aim) * dz / fmaxf(0.2f, cosf(s->aim)) * cosf(s->aim) - (s->power_set ? live_spin : 0) * 190 * f * f;
      float x = bx + dx;
      if (st->helper) x = CW_CLAMP(x, -BW_LANE_W * 0.5f + BW_BALL_R, BW_LANE_W * 0.5f - BW_BALL_R);
      cw_vec2 q = to_screen(x, 4, bz + dz);
      float a = (0.85f - 0.4f * f) * (0.75f + 0.25f * sinf(T * 6 - (float)i * 0.5f));
      cw_r2d_circle(q, 7 - 2.5f * f, 12, rgba(1, 0.92f, 0.55f, a));
    }
  }
  if (frac < 0.001f) return;
  cw_vec2 bp = to_screen(bx, BW_BALL_R, bz);
  float back = frac * BW_PULL_WORLD;
  cw_vec2 pp = to_screen(bx - sinf(s->aim) * back, BW_BALL_R, bz - cosf(s->aim) * back);
  float ux = bp.x - pp.x, uy = bp.y - pp.y, ul = sqrtf(ux * ux + uy * uy);
  if (ul < 1) return;
  ux /= ul, uy /= ul;
  float nx = -uy, ny = ux, head = fminf(ul * 0.34f, 78), hw = 30, sw = 13;
  cw_vec2 j = cw_v2(bp.x - ux * head, bp.y - uy * head);
  cw_color c = rgba(1, 0.95f - 0.65f * frac, 0.75f - 0.7f * frac, s->power_set ? 0.95f : 0.88f);
  cw_vec2 shaft[4] = { cw_v2(pp.x + nx * sw, pp.y + ny * sw), cw_v2(j.x + nx * sw, j.y + ny * sw), cw_v2(j.x - nx * sw, j.y - ny * sw), cw_v2(pp.x - nx * sw, pp.y - ny * sw) };
  cw_vec2 tip[3] = { bp, cw_v2(j.x + nx * hw, j.y + ny * hw), cw_v2(j.x - nx * hw, j.y - ny * hw) };
  cw_r2d_polygon_lines(shaft, 4, 3, rgba(0, 0, 0, 0.5f));
  cw_r2d_polygon(shaft, 4, c);
  cw_r2d_polygon(tip, 3, c);
  cw_r2d_polygon_lines(tip, 3, 3, rgba(0, 0, 0, 0.55f));
}

static void hook_arrow(float cx, float cy, float len, float vdir, cw_color c) {
  const int N = 18;
  cw_vec2 prev = cw_v2(cx, cy);
  for (int i = 1; i <= N; i++) {
    float t = (float)i / N;
    cw_vec2 p = cw_v2(cx + t * len, cy - vdir * powf(t, 2.6f) * len * 0.46f);
    cw_r2d_line(prev, p, 5 + t * 6, rgba(c.r, c.g, c.b, 0.42f + t * 0.55f));
    prev = p;
  }
  float t = 1 - 1.0f / N;
  cw_vec2 b = cw_v2(cx + t * len, cy - vdir * powf(t, 2.6f) * len * 0.46f);
  float a = atan2f(prev.y - b.y, prev.x - b.x), s = 26;
  cw_vec2 tri[3] = { cw_v2(prev.x + cosf(a) * s * 0.6f, prev.y + sinf(a) * s * 0.6f), cw_v2(prev.x + cosf(a + 2.5f) * s, prev.y + sinf(a + 2.5f) * s),
                     cw_v2(prev.x + cosf(a - 2.5f) * s, prev.y + sinf(a - 2.5f) * s) };
  cw_r2d_polygon(tri, 3, c);
}

static void curve_meter(void) {
  const bw_shot *s = &G.shot;
  const float W = 1000, X = (1920 - W) * 0.5f, Y = 900, H = 120;
  const cw_color HL = { 0.55f, 0.85f, 1.0f, 1 }, HR = { 1.0f, 0.62f, 0.45f, 1 };
  cw_r2d_round_rect(cw_rect_make(X - 26, Y - 60, W + 52, H + 84), 18, 6, rgba(0.03f, 0.05f, 0.09f, 0.9f));
  int up = G.match.up;
  if (G.seat[up].kind == SEAT_CPU) text("Curve!", 960, Y - 54, 34, QUIET, CW_ALIGN_CENTER);
  else if (cw_prompt_device_of(up) == CW_PROMPT_TOUCH) text("Tap: curve!", 960, Y - 54, 34, QUIET, CW_ALIGN_CENTER);
  else prompt("{throw}: curve and roll", up, cw_v2(960, Y - 56), 34, QUIET, CW_ALIGN_CENTER);
  const int SEG = 40;
  for (int i = 0; i < SEG; i++) {
    float t = (float)i / (SEG - 1) * 2 - 1, k = fabsf(t);
    cw_color c = t < 0 ? HL : HR;
    cw_r2d_rect(cw_rect_make(X + (float)i * (W / SEG), Y, W / SEG + 1, H), rgba(c.r * k + 0.16f * (1 - k), c.g * k + 0.18f * (1 - k), c.b * k + 0.22f * (1 - k), 0.30f + k * 0.30f));
  }
  float dw = W * BW_SPIN_DEAD;
  cw_r2d_rect(cw_rect_make(X + W * 0.5f - dw, Y, dw * 2, H), rgba(0.82f, 0.84f, 0.90f, 0.22f));
  cw_r2d_rect_lines(cw_rect_make(X + W * 0.5f - dw, Y, dw * 2, H), 2, rgba(1, 1, 1, 0.3f));
  hook_arrow(X + W * 0.5f - dw - 30 - 170, Y + H * 0.5f + 30, 170, -1, HL);
  hook_arrow(X + W * 0.5f + dw + 30, Y + H * 0.5f - 30, 170, 1, HR);
  /* straight: an arrow with no bend */
  cw_r2d_line(cw_v2(960 - 60, Y + H * 0.5f), cw_v2(960 + 50, Y + H * 0.5f), 9, rgba(1, 1, 1, 0.85f));
  cw_vec2 tri[3] = { cw_v2(960 + 72, Y + H * 0.5f), cw_v2(960 + 44, Y + H * 0.5f - 18), cw_v2(960 + 44, Y + H * 0.5f + 18) };
  cw_r2d_polygon(tri, 3, rgba(1, 1, 1, 0.85f));
  float mx = X + (s->spin_pos * 0.5f + 0.5f) * W;
  cw_r2d_rect(cw_rect_make(mx - 30, Y - 16, 60, H + 32), rgba(1, 1, 1, 0.18f));
  cw_r2d_rect(cw_rect_make(mx - 14, Y - 12, 28, H + 24), s->spin_set ? GOLD : rgba(1, 1, 1, 1));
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

/* the turn card: whose ball it is, in their colour, over the lane's near end (the elves stay in view, waving) */
static void turn_card(void) {
  float t = G.state == ST_TURN ? G.card_t : G.state_t, in = G.state == ST_TURN ? fminf(1, t / 0.25f) : 1, out = G.state == ST_TURN ? 1 : fmaxf(0, 1 - t / 0.3f);
  float a = in * out;
  if (a <= 0.01f) return;
  int up = G.match.up;
  float s = 0.85f + 0.15f * in * in * (3 - 2 * in), cx = 560, cy = 560;
  cw_r2d_round_rect(cw_rect_make(cx - 300 * s, cy - 100 * s, 600 * s, 220 * s), 30, 8, rgba(0.03f, 0.05f, 0.09f, 0.82f * a));
  ornament(cx - 190 * s, cy + 6 * s, 52 * s, up);
  char b[48];
  snprintf(b, sizeof b, "%s!", seat_name(up));
  cw_color c = ink(up);
  c.a = a;
  text_over(b, cx + 70 * s, cy - 92 * s, 100 * s, c);
  const bw_game *g = &G.match.games[up];
  snprintf(b, sizeof b, "Frame %d of %d", g->frame, G.nframes);
  text(b, cx + 70 * s, cy + 18 * s, 34 * s, rgba(1, 1, 1, 0.85f * a), CW_ALIGN_CENTER);
  if (G.seat[up].kind != SEAT_CPU && G.state == ST_TURN && G.card_t > 0.35f) prompt("{throw}: go!", up, cw_v2(cx + 70 * s, cy + 62 * s), 32 * s, rgba(1, 1, 1, 0.9f * a), CW_ALIGN_CENTER);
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
static void setup_card(void) {
  cw_r2d_rect(cw_rect_make(0, 0, 1920, 1080), rgba(0.01f, 0.02f, 0.04f, 0.45f));
  int rows = SETUP_ROWS(G.players);
  cw_rect first = setup_row_rect(0), last = setup_row_rect(rows - 1);
  cw_r2d_round_rect(cw_rect_make(520, first.y - 130, 880, last.y + last.h - first.y + 170), 34, 8, rgba(0.04f, 0.07f, 0.12f, 0.94f));
  for (int k = 0; k < 7; k++) snowflake(560 + (float)k * 133, first.y - 100 + 8 * sinf(T * 1.5f + (float)k), 14, T * 0.3f + (float)k, rgba(1, 1, 1, 0.35f));
  text("Get ready!", 960, first.y - 96, 68, GOLD, CW_ALIGN_CENTER);
  for (int r = 0; r < rows; r++) {
    cw_rect q = setup_row_rect(r);
    bool cur = r == G.setup_cursor;
    cw_r2d_round_rect(q, 18, 6, cur ? rgba(0.16f, 0.30f, 0.22f, 0.98f) : rgba(0.09f, 0.12f, 0.18f, 0.95f));
    if (cur) cw_r2d_round_rect_lines(q, 18, 4, 6, rgba(GOLD.r, GOLD.g, GOLD.b, 0.75f + 0.25f * sinf(T * 5)));
    float cy = q.y + q.h * 0.5f;
    if (r < G.players) {
      ornament(q.x + 56, cy + 4, 30, r);
      text(seat_name(r), q.x + 104, cy - 26, 46, ink(r), CW_ALIGN_LEFT);
      if (G.seat[r].kind == SEAT_CPU) text(G.seat[r].level == 0 ? "CPU Easy" : G.seat[r].level == 1 ? "CPU" : "CPU Hard", q.x + 260, cy - 18, 32, QUIET, CW_ALIGN_LEFT);
      bumper_icon(q.x + 480, cy, G.seat[r].helper);
      text(G.seat[r].helper ? "Bumpers" : "No bumpers", q.x + 780, cy - 20, 34, G.seat[r].helper ? SNOW : rgba(0.7f, 0.72f, 0.78f, 1), CW_ALIGN_RIGHT);
    } else if (r == G.players) {
      text("Game", q.x + 40, cy - 26, 46, QUIET, CW_ALIGN_LEFT);
      for (int k = 0; k < 2; k++) {
        bool on = (k == 0) == (G.nframes == 5);
        cw_rect chip = cw_rect_make(q.x + 300 + (float)k * 240, q.y + 16, 210, q.h - 32);
        cw_r2d_round_rect(chip, 14, 5, on ? rgba(0.85f, 0.15f, 0.18f, 1) : rgba(0.18f, 0.2f, 0.26f, 1));
        text(k == 0 ? "Short: 5" : "Full: 10", chip.x + chip.w * 0.5f, chip.y + 10, 38, on ? SNOW : rgba(0.75f, 0.77f, 0.82f, 1), CW_ALIGN_CENTER);
      }
    } else {
      text("Bowl!", 960, cy - 34, 62, cur ? GOLD : SNOW, CW_ALIGN_CENTER);
    }
  }
  int hp = -1; /* the prompts follow the first player's pad */
  prompt("{ui_up|ui_down}: pick    {ui_accept}: change    on Bowl!: {ui_accept}", hp, cw_v2(960, last.y + last.h + 22), 32, QUIET, CW_ALIGN_CENTER);
}

/* ── the results ───────────────────────────────────────────────────── */

static void results(void) {
  float a = fminf(1, G.state_t / 0.4f);
  a = a * a * (3 - 2 * a);
  if (a <= 0.01f) return;
  static const char *const AWARD[5] = { "Top score!", "Star catcher!", "Strike star!", "Spare hero!", "Super bowler!" };
  int n = G.players;
  float h = 150, top = 540 - ((float)n * h) * 0.5f - 40;
  cw_r2d_round_rect(cw_rect_make(380, top - 90, 1160, (float)n * h + 200), 34, 8, rgba(0.04f, 0.07f, 0.12f, 0.94f * a));
  text("Great game!", 960, top - 76, 66, rgba(GOLD.r, GOLD.g, GOLD.b, a), CW_ALIGN_CENTER);
  /* best first */
  int order[4] = { 0, 1, 2, 3 };
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      if (total_of(order[j]) > total_of(order[i])) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  for (int i = 0; i < n; i++) {
    int p = order[i];
    float y = top + 20 + (float)i * h;
    bool win = (G.winner_mask >> p) & 1;
    cw_r2d_round_rect(cw_rect_make(420, y, 1080, h - 16), 20, 6, win ? rgba(0.18f, 0.16f, 0.06f, 0.95f * a) : rgba(0.09f, 0.12f, 0.18f, 0.95f * a));
    if (a > 0.6f) ornament(500, y + 70, 40, p);
    if (win) {
      /* a gold crown on the winner's ornament */
      cw_vec2 cr[7] = { cw_v2(470, y + 24), cw_v2(470, y - 4), cw_v2(485, y + 12), cw_v2(500, y - 10), cw_v2(515, y + 12), cw_v2(530, y - 4), cw_v2(530, y + 24) };
      cw_r2d_polygon(cr, 7, rgba(GOLD.r, GOLD.g, GOLD.b, a));
    }
    cw_color nc = ink(p);
    nc.a = a;
    text(seat_name(p), 570, y + 16, 54, nc, CW_ALIGN_LEFT);
    text(AWARD[G.award[p] < 0 ? 4 : G.award[p]], 570, y + 76, 36, rgba(1, 1, 1, 0.9f * a), CW_ALIGN_LEFT);
    for (int k = 0; k < G.seat[p].stars && k < 8; k++) star_shape(940 + (float)k * 34, y + 66, 15, 0, rgba(GOLD.r, GOLD.g, GOLD.b, a));
    char b[16];
    snprintf(b, sizeof b, "%d", total_of(p));
    text(b, 1460, y + 22, 84, rgba(1, 1, 1, a), CW_ALIGN_RIGHT);
  }
  if (G.state_t > 1.2f) {
    int hp = -1;
    prompt("{throw}: play again    {ui_back}: setup", hp, cw_v2(960, top + (float)n * h + 50), 38, QUIET, CW_ALIGN_CENTER);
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
  for (int i = 0; i < G.nfx;) {
    fx *f = &G.fx[i];
    f->age += dt;
    if (f->age >= f->life) { G.fx[i] = G.fx[--G.nfx]; continue; }
    f->x += f->vx * dt, f->y += f->vy * dt, f->rot += f->spin * dt;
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
    float a = fminf(1, k / 0.1f) * fminf(1, (1 - k) / 0.5f);
    cw_color c = f->c;
    c.a *= a;
    if (f->kind == 0) snowflake(f->x, f->y, f->size, f->rot, c);
    else if (f->kind == 2) star_shape(f->x, f->y, f->size, f->rot, c);
    else {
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
  cards();
  if (G.state != ST_DONE) sheet(G.match.up, 140);
  if (G.state == ST_AIM && G.shot.power_set && !G.seat[G.match.up].helper) curve_meter();
  help_line();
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
    "Knock down the elf in the gold star hat to win a star.",
    "All ten in one ball: a STRIKE! In two: a SPARE!",
  };
  for (int i = 0; i < 6; i++) {
    cw_prompt_text(font, L[i], -1, cw_v2(x, y), 40 * s, QUIET, CW_ALIGN_CENTER);
    y += (i == 2 ? 62 : 86) * s;
  }
  star_shape(x - 520 * s, 690 * s, 22 * s, 0, GOLD);
}
