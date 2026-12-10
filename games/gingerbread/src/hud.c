/* Everything drawn over the picture: the mode card, the round card (its targets in pictures), the countdown, the
 * play HUD (a panel per baker along the top: name, stars, the next piece, pieces left, icing bags; the clock on the
 * counter's front; under each person's board the buttons and the words that pop up), the target lines behind each
 * house (one, two and three stars), the twinkle over a good spot (the builder's help), the judges' cards (height,
 * candy, style) filling with stars, the podium's awards, and the title pages. Text names actions; the engine's
 * prompts draw each player's buttons. Nothing flashes: what swells fades as slowly (flash meters, flash.c). Words
 * never sit over the houses or the pieces coming down: the panels have the band over the houses the camera keeps
 * clear, the words the counter's front under the boards. */
#include "game.h"

t3_vec3 elves_card(int k);
extern float elves_judge_gap;
void fx_confetti(bool on);
static cw_font F, FT;
static flash_meter fm_count, fm_toast, fm_star, fm_warn;
typedef struct { char text[24]; uint32_t color; int t; } toast;
#define TOAST_LEN 90
#define TOAST_IN 10
#define TOAST_OUT 9
static toast TO[SEATS];

void hud_init(void) {
  const cw_font_desc fd = { .mode = CW_FONT_SDF, .sdf_padding = 10 };
  F = cw_font_load("fonts/Fredoka-Bold.ttf", &fd);
  FT = cw_font_load("fonts/TitanOne-Regular.ttf", &fd);
  if (!F.id || !FT.id) CW_FATAL("gingerbread: a font did not load");
  cw_prompt_set_font(F);
  flash_init(&fm_count, "countdown");
  flash_init(&fm_toast, "toast");
  flash_init(&fm_star, "star");
  flash_init(&fm_warn, "warn");
}

/* the fonts' printable glyphs, a glyph at a time in the order one go bakes them (the same atlas), about budget_ms a
 * call: true once all are baked (under the loading screen: all at once held the window still for a second) */
bool hud_glyphs_step(double budget_ms) {
  enum { FIRST = 32, LAST = 126, PER = LAST - FIRST + 1, ALL = 2 * PER };
  static int next;
  uint64_t t0 = cw_profile_now_ns();
  while (next < ALL) {
    int c = FIRST + next % PER;
    cw_font_preload_range(next < PER ? F : FT, c, c);
    next++;
    if ((double)(cw_profile_now_ns() - t0) / 1e6 >= budget_ms) break;
  }
  return next >= ALL;
}
void hud_toast(int seat, const char *text, uint32_t color) {
  if (seat < 0 || seat >= SEATS) return;
  toast *t = &TO[seat];
  bool showing = t->text[0] && t->t < TOAST_LEN;
  snprintf(t->text, sizeof t->text, "%s", text);
  t->color = color;
  if (!showing) t->t = 0;
  else if (t->t >= TOAST_IN) t->t = t->t < TOAST_LEN - TOAST_OUT ? TOAST_IN : 0;
}
void hud_round_reset(void) { memset(TO, 0, sizeof TO); }

/* the text audit (tests/gingerbread-contrast.mjs): with GB_CONTRAST_AUDIT=1 every text drawn here is noted in the debug
 * field gb.contrast (JSON, rewritten each frame): its box as a share of the canvas, colour, outline, size at 1080
 * lines, words. sledrace's (src/hud.c). */
#define AUD_BYTES 16384
static char aud[AUD_BYTES], aud_next[AUD_BYTES];
static int aud_len, aud_on = -1, aud_n;
static void aud_begin(void) {
  if (aud_on < 0) { const char *e = cw_test_env("GB_CONTRAST_AUDIT"); aud_on = e && atoi(e) ? 1 : 0; if (aud_on) cw_debug_bytes("gb.contrast", aud, AUD_BYTES); }
  if (aud_on <= 0) return;
  aud_len = snprintf(aud_next, AUD_BYTES, "{\"texts\":["), aud_n = 0;
}
static void aud_text(const char *s, float x, float y, float w, float h, cw_color c, cw_color o, float ow, float size) {
  if (aud_on <= 0 || aud_len > AUD_BYTES - 400) return;
  cw_vec2 cv = cw_r2d_canvas_size();
  char t[40];
  int k = 0;
  for (; s[k] && k < 32; k++) t[k] = s[k] == '"' || s[k] == '\\' || (unsigned char)s[k] < 32 ? ' ' : s[k];
  t[k] = 0;
  aud_len += snprintf(aud_next + aud_len, AUD_BYTES - aud_len, "%s{\"t\":\"%s\",\"box\":[%.4f,%.4f,%.4f,%.4f],\"c\":[%.3f,%.3f,%.3f,%.3f],\"o\":[%.3f,%.3f,%.3f,%.3f],\"ow\":%.3f,\"px\":%.1f}",
                      aud_n++ ? "," : "", t, x / cv.x, y / cv.y, (x + w) / cv.x, (y + h) / cv.y, c.r, c.g, c.b, c.a, o.r, o.g, o.b, o.a, ow, size * 1080.0f / cv.y);
}
static void aud_end(void) {
  if (aud_on <= 0) return;
  snprintf(aud_next + aud_len, AUD_BYTES - aud_len, "]}");
  memcpy(aud, aud_next, AUD_BYTES);
}

static cw_color hexc(uint32_t h, float a) { return (cw_color){ ((h >> 16) & 255) / 255.0f, ((h >> 8) & 255) / 255.0f, (h & 255) / 255.0f, a }; }
static const cw_color INK = { 0.24f, 0.11f, 0.04f, 1 };      /* dark chocolate: words on cream */
static const cw_color CREAM = { 1.0f, 0.97f, 0.9f, 1 };
/* text with a thick chocolate outline and a soft shadow, so it reads over anything */
static void textf(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.13f, .outline_color = { 0.2f, 0.08f, 0.03f, 0.95f * c.a * c.a } };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  cw_text_style sh = st;
  sh.color = (cw_color){ 0.12f, 0.05f, 0.02f, 0.45f * c.a * c.a * c.a }, sh.outline_color = sh.color;
  cw_r2d_text(f, s, cw_v2(x + ox + size * 0.05f, y + size * 0.08f), &sh);
  cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
  aud_text(s, x + ox, y, m.width, size * 1.25f, c, st.outline_color, 0.13f, size);
}
/* plain text: dark ink on a light panel */
static float text_plainf(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
  aud_text(s, x + ox, y, m.width, size * 1.25f, c, (cw_color){ 0, 0, 0, 0 }, 0, size);
  return m.width;
}
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) { textf(F, s, x, y, size, c, al); }
/* a prompt line on a rounded chocolate backing, centred at x */
static void prompt_pill(const char *s, int player, float x, float y, float size, float a) {
  cw_vec2 sz = cw_prompt_text_size(F, s, player, size);
  cw_r2d_round_rect((cw_rect){ x - sz.x * 0.5f - size * 0.6f, y - size * 0.25f, sz.x + size * 1.2f, sz.y + size * 0.5f }, (sz.y + size * 0.5f) * 0.5f, 12, cw_rgba(0.2f, 0.09f, 0.04f, 0.78f * a));
  cw_prompt_text(F, s, player, cw_v2(x, y), size, (cw_color){ 0 }, CW_ALIGN_CENTER);
  if (a > 0.3f) aud_text(s, x - sz.x * 0.5f, y, sz.x, sz.y, (cw_color){ 1, 1, 1, 1 }, (cw_color){ 0, 0, 0, 0 }, 0, size);
}
static void cw_r2d_triangle(cw_vec2 a, cw_vec2 b, cw_vec2 c, cw_color col) { cw_vec2 p[3] = { a, b, c }; cw_r2d_polygon(p, 3, col); }
static float smooth01(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

/* ── little pictures ───────────────────────────────────────────────────── */

static void star(float x, float y, float r, cw_color c) {
  cw_vec2 p[10];
  for (int k = 0; k < 10; k++) {
    float a = -1.5707964f + (float)k * 0.6283185f, rr = k % 2 ? r * 0.45f : r;
    p[k] = cw_v2(x + cosf(a) * rr, y + sinf(a) * rr);
  }
  for (int k = 0; k < 10; k++) cw_r2d_triangle(cw_v2(x, y), p[k], p[(k + 1) % 10], c);
}
static void star_outlined(float x, float y, float r, bool full, float glow) {
  if (glow > 0.01f) cw_r2d_circle(cw_v2(x, y), r * (1.3f + 0.3f * glow), 24, cw_rgba(1, 0.85f, 0.3f, 0.25f * glow));
  star(x, y, r * 1.18f, cw_rgba(0.35f, 0.16f, 0.04f, 1));
  star(x, y, r, full ? cw_rgba(1, 0.8f, 0.18f, 1) : cw_rgba(0.95f, 0.88f, 0.74f, 1));
}
/* a piece's outline (the simulation's shape) as a filled silhouette, centred at (x, y), s pixels a metre */
static void piece_icon(int kind, int variant, float x, float y, float s) {
  float pts[16][2];
  int n = sim_outline(kind, 0, 0, 0, pts);
  cw_color fill = cw_rgba(0.72f, 0.42f, 0.18f, 1), edge = cw_rgba(1, 0.98f, 0.94f, 1);
  static const uint32_t GUM[5] = { 0xe8233a, 0x2fb24a, 0xf6c21d, 0x8e3fd0, 0xff7a1a };
  if (kind == PK_GUMDROP) fill = hexc(GUM[variant % 5], 1);
  if (kind == PK_MINT) fill = cw_rgba(0.95f, 0.2f, 0.25f, 1);
  if (kind == PK_CANE) fill = cw_rgba(0.95f, 0.25f, 0.28f, 1);
  if (kind == PK_ICING) fill = cw_rgba(0.95f, 0.93f, 0.88f, 1), edge = cw_rgba(0.85f, 0.2f, 0.25f, 1);
  float cxp = 0, cyp = 0;
  for (int k = 0; k < n; k++) cxp += pts[k][0], cyp += pts[k][1];
  cxp /= (float)n, cyp /= (float)n;
  for (int k = 0; k < n; k++) {
    int j = (k + 1) % n;
    cw_vec2 a = cw_v2(x + (pts[k][0] - cxp) * s, y - (pts[k][1] - cyp) * s), b = cw_v2(x + (pts[j][0] - cxp) * s, y - (pts[j][1] - cyp) * s);
    cw_r2d_triangle(cw_v2(x, y), a, b, fill);
  }
  for (int k = 0; k < n; k++) {
    int j = (k + 1) % n;
    cw_r2d_line(cw_v2(x + (pts[k][0] - cxp) * s, y - (pts[k][1] - cyp) * s), cw_v2(x + (pts[j][0] - cxp) * s, y - (pts[j][1] - cyp) * s), fmaxf(2, s * 0.05f), edge);
  }
  if (kind == PK_MINT) cw_r2d_circle(cw_v2(x, y), s * 0.07f, 10, cw_rgba(1, 1, 1, 1));
}
/* a piping bag (the icing count) */
static void bag_icon(float x, float y, float s, float a) {
  /* a piping bag: a cream cone outlined in chocolate, red ticking, a steel nozzle, a curl of icing over its top */
  cw_r2d_triangle(cw_v2(x - s * 0.44f, y - s * 0.46f), cw_v2(x + s * 0.44f, y - s * 0.46f), cw_v2(x, y + s * 0.56f), cw_rgba(0.35f, 0.16f, 0.05f, a));
  cw_r2d_triangle(cw_v2(x - s * 0.34f, y - s * 0.38f), cw_v2(x + s * 0.34f, y - s * 0.38f), cw_v2(x, y + s * 0.4f), cw_rgba(0.98f, 0.95f, 0.88f, a));
  cw_r2d_line(cw_v2(x - s * 0.1f, y - s * 0.38f), cw_v2(x - s * 0.02f, y + s * 0.3f), s * 0.07f, cw_rgba(0.85f, 0.2f, 0.25f, a));
  cw_r2d_line(cw_v2(x + s * 0.12f, y - s * 0.38f), cw_v2(x + s * 0.03f, y + s * 0.3f), s * 0.07f, cw_rgba(0.85f, 0.2f, 0.25f, a));
  cw_r2d_triangle(cw_v2(x - s * 0.08f, y + s * 0.42f), cw_v2(x + s * 0.08f, y + s * 0.42f), cw_v2(x, y + s * 0.62f), cw_rgba(0.62f, 0.66f, 0.72f, a));
  cw_r2d_circle(cw_v2(x, y - s * 0.55f), s * 0.17f, 12, cw_rgba(0.35f, 0.16f, 0.05f, a));
  cw_r2d_circle(cw_v2(x, y - s * 0.55f), s * 0.11f, 12, cw_rgba(0.85f, 0.2f, 0.25f, a));
}
/* a little house: walls, a roof, a door (the mode and round cards) */
static void house_icon(float x, float y, float w, float h, uint32_t roof) {
  cw_r2d_round_rect((cw_rect){ x - w * 0.5f, y - h * 0.6f, w, h * 0.6f }, w * 0.05f, 6, cw_rgba(0.72f, 0.42f, 0.18f, 1));
  cw_r2d_triangle(cw_v2(x - w * 0.62f, y - h * 0.58f), cw_v2(x + w * 0.62f, y - h * 0.58f), cw_v2(x, y - h), hexc(roof, 1));
  cw_r2d_round_rect((cw_rect){ x - w * 0.12f, y - h * 0.32f, w * 0.24f, h * 0.32f }, w * 0.1f, 6, cw_rgba(0.75f, 0.1f, 0.12f, 1));
  cw_r2d_rect((cw_rect){ x - w * 0.38f, y - h * 0.48f, w * 0.18f, h * 0.14f }, cw_rgba(1, 0.8f, 0.35f, 1));
  cw_r2d_rect((cw_rect){ x + w * 0.2f, y - h * 0.48f, w * 0.18f, h * 0.14f }, cw_rgba(1, 0.8f, 0.35f, 1));
  cw_r2d_line(cw_v2(x - w * 0.62f, y - h * 0.58f), cw_v2(x, y - h), fmaxf(2, w * 0.04f), cw_rgba(1, 1, 1, 1));
  cw_r2d_line(cw_v2(x + w * 0.62f, y - h * 0.58f), cw_v2(x, y - h), fmaxf(2, w * 0.04f), cw_rgba(1, 1, 1, 1));
}
static void gum_icon(float x, float y, float r, uint32_t c) {
  cw_r2d_circle(cw_v2(x, y), r, 20, hexc(c, 1));
  cw_r2d_rect((cw_rect){ x - r, y, r * 2, r }, hexc(c, 1));
  cw_r2d_circle(cw_v2(x - r * 0.35f, y - r * 0.35f), r * 0.2f, 8, cw_rgba(1, 1, 1, 0.6f));
}
static void ruler_icon(float x, float y, float s) {
  cw_r2d_rect((cw_rect){ x - s * 0.14f, y - s * 0.5f, s * 0.28f, s }, cw_rgba(0.96f, 0.8f, 0.3f, 1));
  for (int k = 0; k < 5; k++) cw_r2d_rect((cw_rect){ x - s * 0.14f, y - s * 0.4f + (float)k * s * 0.2f, s * (k % 2 ? 0.1f : 0.16f), s * 0.03f }, cw_rgba(0.3f, 0.15f, 0.05f, 1));
  cw_r2d_triangle(cw_v2(x + s * 0.3f, y - s * 0.5f), cw_v2(x + s * 0.2f, y - s * 0.3f), cw_v2(x + s * 0.4f, y - s * 0.3f), cw_rgba(0.3f, 0.15f, 0.05f, 1));
}
static void bow_icon(float x, float y, float s) {
  cw_r2d_triangle(cw_v2(x, y), cw_v2(x - s * 0.45f, y - s * 0.3f), cw_v2(x - s * 0.45f, y + s * 0.3f), cw_rgba(0.85f, 0.15f, 0.25f, 1));
  cw_r2d_triangle(cw_v2(x, y), cw_v2(x + s * 0.45f, y - s * 0.3f), cw_v2(x + s * 0.45f, y + s * 0.3f), cw_rgba(0.85f, 0.15f, 0.25f, 1));
  cw_r2d_circle(cw_v2(x, y), s * 0.12f, 10, cw_rgba(0.95f, 0.75f, 0.2f, 1));
}

/* ── play ──────────────────────────────────────────────────────────────── */

static bool project(t3_vec3 p, cw_vec2 *out) {
  cw_vec2 s;
  if (!view_project(p, &s)) return false;
  cw_vec2 cv = cw_r2d_canvas_size();
  *out = cw_v2(s.x * cv.x / 1920.0f, s.y * cv.y / 1080.0f);
  return true;
}

/* the target lines behind each house: a dotted line at each star's height with its stars at the right end */
static void target_lines(const sim_game *g, float size) {
  float H[3];
  int C[3];
  sim_targets(g, H, C);
  for (int b = 0; b < g->boards; b++) {
    float bx = board_x(g, b), hw = g->b[b].half_w;
    for (int k = 0; k < 3; k++) {
      cw_vec2 a, c;
      if (!project((t3_vec3){ bx - hw, BOARD_TOP + H[k], -0.7f }, &a) || !project((t3_vec3){ bx + hw, BOARD_TOP + H[k], -0.7f }, &c)) continue;
      bool reached = g->b[b].height >= H[k];
      float al = reached ? 0.85f : 0.5f;
      for (float t = 0; t < 1; t += 0.04f) {
        cw_vec2 p0 = cw_v2(a.x + (c.x - a.x) * t, a.y + (c.y - a.y) * t), p1 = cw_v2(a.x + (c.x - a.x) * (t + 0.022f), a.y + (c.y - a.y) * (t + 0.022f));
        cw_r2d_line(p0, p1, size * 0.12f, reached ? cw_rgba(1, 0.85f, 0.3f, al) : cw_rgba(1, 1, 1, al));
      }
      for (int s = 0; s <= k; s++) star_outlined(c.x + size * (0.55f + 0.75f * (float)s), c.y, size * 0.32f, reached, 0);
    }
  }
}

/* a baker's panel at the top, over its board (Together: in a row) */
static void panel(const sim_game *g, int s, float x, float w, float size) {
  const sim_seat *st = &g->s[s];
  float y = size * 0.35f, h = size * 2.4f;
  cw_r2d_round_rect((cw_rect){ x - w * 0.5f, y, w, h }, size * 0.6f, 12, cw_rgba(1.0f, 0.96f, 0.88f, 0.96f));
  cw_r2d_round_rect((cw_rect){ x - w * 0.5f, y, size * 3.2f, h }, size * 0.6f, 12, hexc(BAKERS[s].color, 1));
  /* the name (CPU for a computer elf), dark ink on the cream for the stars */
  const char *name = st->human ? BAKERS[s].name : "CPU";
  {
    float ny = y + size * (st->human && strlen(name) > 5 ? 0.62f : 0.5f), ns = size * (st->human && strlen(name) > 5 ? 0.85f : 1.05f);
    static int old = -1;
    if (old < 0) { const char *e = cw_test_env("GB_TEXT_OLD"); old = e && atoi(e) ? 1 : 0; }
    if (old) text_plainf(F, name, x - w * 0.5f + size * 1.6f, ny, ns, CREAM, CW_ALIGN_CENTER); /* the contrast gate's control: no outline */
    else textf(F, name, x - w * 0.5f + size * 1.6f, ny, ns, CREAM, CW_ALIGN_CENTER);
  }
  int total = GS.mode == MODE_TOGETHER ? GS.stars[0] : GS.stars[s];
  char t[16];
  float sx = x - w * 0.5f + size * 4.0f;
  star_outlined(sx, y + h * 0.5f, size * 0.62f, true, 0);
  snprintf(t, sizeof t, "%d", total);
  text_plainf(FT, t, sx + size * 0.8f, y + h * 0.5f - size * 0.72f, size * 1.15f, INK, CW_ALIGN_LEFT);
  /* the next piece, in a round window ringed in chocolate */
  float nx = x - w * 0.5f + size * 7.4f, cy = y + h * 0.5f;
  cw_r2d_circle(cw_v2(nx, cy), size * 1.02f, 28, cw_rgba(0.42f, 0.2f, 0.08f, 1));
  cw_r2d_circle(cw_v2(nx, cy), size * 0.88f, 28, cw_rgba(0.99f, 0.9f, 0.74f, 1));
  if (st->left > 0 || st->piece >= 0) {
    float pts[16][2], ext = 0.1f;
    int pn = sim_outline(st->next_kind, 0, 0, 0, pts);
    for (int k = 0; k < pn; k++) for (int j = 0; j < pn; j++) ext = fmaxf(ext, fmaxf(fabsf(pts[k][0] - pts[j][0]), fabsf(pts[k][1] - pts[j][1])));
    piece_icon(st->next_kind, s, nx, cy, size * 1.45f / ext);
  }
  /* pieces left: a little stack of gingerbread and the count */
  float lx = nx + size * 1.5f;
  for (int k = 0; k < 3; k++) cw_r2d_round_rect((cw_rect){ lx, cy + size * (0.25f - 0.32f * (float)k), size * 0.75f, size * 0.26f }, size * 0.08f, 4, k % 2 ? cw_rgba(0.72f, 0.42f, 0.18f, 1) : cw_rgba(0.62f, 0.34f, 0.13f, 1));
  snprintf(t, sizeof t, "%d", st->left);
  text_plainf(F, t, lx + size * 0.95f, cy - size * 0.6f, size * 0.95f, INK, CW_ALIGN_LEFT);
  /* the icing bags it has */
  for (int k = 0; k < st->icing && k < 3; k++) bag_icon(x + w * 0.5f - size * (0.55f + 0.7f * (float)k), cy, size * 0.8f, 1);
}

static void toasts(const sim_game *g, int s, float size, float y) {
  toast *t = &TO[s];
  if (!t->text[0] || t->t >= TOAST_LEN) return;
  float x;
  cw_vec2 p;
  float bx = g->mode == MODE_TOGETHER ? board_x(g, 0) - g->b[0].half_w + (2 * g->b[0].half_w) * ((float)s + 0.5f) / (float)g->seats : seat_board_x(g, s);
  if (!project((t3_vec3){ bx, 0, 1.9f }, &p)) return;
  x = p.x;
  float k = t->t < TOAST_IN ? smooth01((float)t->t / TOAST_IN) : t->t > TOAST_LEN - TOAST_OUT ? 1 - smooth01((float)(t->t - (TOAST_LEN - TOAST_OUT)) / TOAST_OUT) : 1;
  float sc = 0.5f + 0.5f * k + (t->t < TOAST_IN ? 0.12f * sinf(k * 3.14159f) : 0);
  float v = s == 0 ? flash_feed(&fm_toast, k) : k;
  if (v < 0.02f) return;
  textf(FT, t->text, x, y, size * 1.5f * sc, hexc(t->color, 1), CW_ALIGN_CENTER);
}

static void play_hud(const sim_game *g, float size) {
  cw_vec2 cv = cw_r2d_canvas_size();
  target_lines(g, size);
  /* panels */
  float w = fminf(cv.x / (float)(g->seats > 2 ? g->seats : 2) - size, size * 13);
  float px[SEATS];
  bool even = g->mode != MODE_CONTEST;
  for (int s = 0; s < g->seats; s++) {
    float x = cv.x * ((float)s + 0.5f) / (float)g->seats;
    if (g->mode == MODE_CONTEST) {
      cw_vec2 p = cw_v2(x, 0);
      project((t3_vec3){ seat_board_x(g, s), 3, 0 }, &p);
      x = p.x;
    }
    if (x - w * 0.5f < size * 0.3f) x = size * 0.3f + w * 0.5f;
    if (x + w * 0.5f > cv.x - size * 0.3f) x = cv.x - size * 0.3f - w * 0.5f;
    px[s] = x;
    if (s > 0 && px[s] - px[s - 1] < w + size * 0.3f) even = true; /* the camera pulled back: panels side by side, never over each other */
  }
  for (int s = 0; s < g->seats; s++) panel(g, s, even ? cv.x * ((float)s + 0.5f) / (float)g->seats : px[s], w, size);
  /* the counter's front: the clock in the middle, under each person's board the buttons and the words */
  cw_vec2 front = cw_v2(0, cv.y * 0.85f);
  project((t3_vec3){ 0, 0, 1.9f }, &front);
  float fy = front.y + size * 0.5f;
  if (g->time_left < 1000) { /* (the wobble gate's stage has no clock) */
    char t[16];
    int sec = (int)ceilf(g->time_left);
    snprintf(t, sizeof t, "%d:%02d", sec / 60, sec % 60);
    float cx = cv.x * 0.5f, cy = cv.y - size * 1.9f;
    cw_r2d_round_rect((cw_rect){ cx - size * 3.4f, cy - size * 0.3f, size * 6.8f, size * 1.9f }, size * 0.8f, 12, cw_rgba(1.0f, 0.96f, 0.88f, 0.96f));
    bool late = g->time_left < 10 && g->state == R_PLAY;
    text_plainf(FT, t, cx, cy - size * 0.05f, size * 1.25f, late ? cw_rgba(0.62f, 0.06f, 0.08f, 1) : INK, CW_ALIGN_CENTER);
    char r[24];
    snprintf(r, sizeof r, "Round %d", GS.round + 1);
    textf(F, r, cx, cy - size * 1.5f, size * 0.85f, CREAM, CW_ALIGN_CENTER);
  }
  for (int s = 0; s < g->seats; s++) {
    const sim_seat *st = &g->s[s];
    float bx = g->mode == MODE_TOGETHER ? -g->b[0].half_w + (2 * g->b[0].half_w) * ((float)s + 0.5f) / (float)g->seats : seat_board_x(g, s);
    cw_vec2 p;
    if (!project((t3_vec3){ bx, 0, 1.9f }, &p)) continue;
    toasts(g, s, size, fy + size * 0.2f);
    TO[s].t++;
    if (!st->human) continue;
    /* the buttons: all of them early in the first round (unless Settings, Show controls is off), then only what
     * matters now */
    float py = cv.y - size * 1.4f;
    if (fabsf(p.x - cv.x * 0.5f) < size * 7.5f) py -= size * 2.3f; /* (clear of the clock) */
    if (GS.round == 0 && g->time < 14 && cw_shell_prompts_shown())
      prompt_pill(g->players > 2 ? "{move_left|move_right} {turn_right} {drop}" : "{move_left|move_right} move  {turn_right} turn  {drop} drop", s, p.x, py, size * 0.8f, 1);
    else if (st->icing > 0 && g->b[st->board].height > 1.4f)
      prompt_pill(g->players > 2 ? "{ice} ice" : "{ice} ice it!", s, p.x, py, size * 0.8f, 1);
    /* the twinkle over a good spot for the piece coming down, and the turn hint */
    if (g_cue_x[s] < 90 && st->piece >= 0) {
      const sim_board *bd = &g->b[st->board];
      const sim_piece *pc = &bd->p[st->piece];
      float ly = sim_land_at(g, s, g_cue_x[s], pc->turn);
      cw_vec2 q;
      if (ly > -5 && project((t3_vec3){ board_x(g, st->board) + g_cue_x[s], BOARD_TOP + ly + 0.05f, 0.7f }, &q)) {
        float tw = 0.5f + 0.5f * sinf((float)g->ticks * 0.08f);
        cw_r2d_circle(q, size * (0.7f + 0.15f * tw), 24, cw_rgba(1, 0.9f, 0.5f, 0.22f));
        star(q.x, q.y, size * (0.42f + 0.06f * tw), cw_rgba(1, 0.86f, 0.3f, 0.95f));
        star(q.x, q.y, size * 0.18f, cw_rgba(1, 1, 1, 0.95f));
      }
      if (g_cue_turn[s] > 0.5f) {
        cw_vec2 pp;
        if (project((t3_vec3){ board_x(g, st->board) + pc->x, BOARD_TOP + pc->y + 0.9f, 0 }, &pp)) prompt_pill("{turn_right} turn", s, pp.x, pp.y - size, size * 0.75f, 1);
      }
    }
  }
  /* the mixer's warning */
  if (g->mixer_on) {
    float k = g->mixer_on == 1 ? 0.6f + 0.4f * sinf(g->mixer_t * 3.14159f) : 1;
    k = flash_feed(&fm_warn, k);
    textf(FT, "Hold on!", cv.x * 0.5f, cv.y - size * 5.3f, size * 1.6f * (0.9f + 0.1f * k), cw_rgba(1, 0.9f, 0.4f, 1), CW_ALIGN_CENTER);
  } else flash_feed(&fm_warn, 0);
  /* the countdown: each number swells in and fades out over its whole second */
  if (g->state == R_COUNT) {
    int n = 3 - (int)g->count_t;
    float f = g->count_t - floorf(g->count_t);
    float k = f < 0.25f ? smooth01(f / 0.25f) : 1 - smooth01((f - 0.6f) / 0.4f);
    float v = flash_feed(&fm_count, k);
    char t[16];
    snprintf(t, sizeof t, "%d", n);
    textf(FT, t, cv.x * 0.5f, cv.y * 0.3f, size * 5 * (0.7f + 0.3f * v), cw_rgba(1, 0.92f, 0.6f, fmaxf(0.0f, v)), CW_ALIGN_CENTER);
  } else if (g->state == R_PLAY && g->time < 1.2f) {
    float k = 1 - smooth01((g->time - 0.5f) / 0.7f);
    float v = flash_feed(&fm_count, k);
    textf(FT, "Build!", cv.x * 0.5f, cv.y * 0.3f, size * 4.2f, cw_rgba(1, 0.92f, 0.6f, v), CW_ALIGN_CENTER);
  } else if (g->state == R_SETTLE) {
    float k = smooth01(g->settle_t / 0.4f) * (1 - smooth01((g->settle_t - 2.6f) / 0.6f));
    float v = flash_feed(&fm_count, k);
    textf(FT, "Hands off!", cv.x * 0.5f, cv.y * 0.3f, size * 3.4f, cw_rgba(1, 0.92f, 0.6f, v), CW_ALIGN_CENTER);
  } else flash_feed(&fm_count, 0);
}

/* the round card: its number and what earns the stars, in pictures */
static void intro_card(float size) {
  cw_vec2 cv = cw_r2d_canvas_size();
  float k = smooth01((float)GS.t / 20.0f);
  float w = size * 26, h = size * 15, x = cv.x * 0.5f - w * 0.5f, y = cv.y * 0.5f - h * 0.5f + (1 - k) * size * 4;
  cw_r2d_round_rect((cw_rect){ x, y, w, h }, size * 1.2f, 16, cw_rgba(1.0f, 0.96f, 0.88f, 0.97f * k));
  cw_r2d_round_rect((cw_rect){ x, y, w, size * 3.0f }, size * 1.2f, 16, cw_rgba(0.62f, 0.12f, 0.12f, k));
  char t[24];
  snprintf(t, sizeof t, "Round %d", GS.round + 1);
  textf(FT, t, cv.x * 0.5f, y + size * 0.4f, size * 1.9f, cw_rgba(1, 0.92f, 0.6f, k), CW_ALIGN_CENTER);
  float H[3];
  int C[3];
  sim_targets(&GS.g, H, C);
  /* three columns: taller, more candy, a roof and walls */
  float cy = y + size * 8.4f;
  float cols[3] = { x + w * 0.2f, x + w * 0.5f, x + w * 0.8f };
  for (int i = 0; i < 3; i++) house_icon(cols[0] - size * 2.0f + (float)i * size * 2.0f, cy, size * 1.3f, size * (1.6f + 1.2f * (float)i), 0xd04050);
  ruler_icon(cols[0] + size * 3.0f, cy - size * 2.0f, size * 2.5f);
  for (int i = 0; i < 4; i++) gum_icon(cols[1] - size * 2.4f + (float)i * size * 1.6f, cy - size * 0.6f - (float)(i % 2) * size * 0.8f, size * 0.6f, (uint32_t[]){ 0xe8233a, 0x2fb24a, 0xf6c21d, 0x8e3fd0 }[i]);
  house_icon(cols[2], cy, size * 3.2f, size * 4.0f, 0x2fb24a);
  bow_icon(cols[2], cy - size * 4.3f, size * 1.4f);
  static const char *const L[3] = { "Tall", "Sweet", "Pretty" };
  for (int i = 0; i < 3; i++) {
    text_plainf(F, L[i], cols[i], cy + size * 0.6f, size * 1.1f, INK, CW_ALIGN_CENTER);
    for (int s = 0; s < 3; s++) star_outlined(cols[i] - size * 1.0f + (float)s * size * 1.0f, cy + size * 2.6f, size * 0.42f, true, 0);
  }
  if (GS.round == 2) text_plainf(F, "The mixer shakes!", cv.x * 0.5f, y + size * 3.35f, size * 0.95f, cw_rgba(0.62f, 0.06f, 0.08f, k), CW_ALIGN_CENTER);
  if (GS.t > 40) prompt_pill("{ui_accept} Go!", -1, cv.x * 0.5f, y + h - size * 1.55f, size * 0.95f, k);
}

/* the mode card: Contest (a board each) or Together (one big board) */
static void mode_card(float size) {
  cw_vec2 cv = cw_r2d_canvas_size();
  textf(FT, "How shall we bake?", cv.x * 0.5f, cv.y * 0.12f, size * 2.0f, cw_rgba(1, 0.92f, 0.6f, 1), CW_ALIGN_CENTER);
  for (int m = 0; m < 2; m++) {
    bool sel = GS.pick == m;
    float w = size * 15, h = size * 15, x = cv.x * 0.5f + (m ? size * 1.0f : -size * 1.0f - w), y = cv.y * 0.3f;
    if (sel) cw_r2d_round_rect((cw_rect){ x - size * 0.4f, y - size * 0.4f, w + size * 0.8f, h + size * 0.8f }, size * 1.4f, 16, cw_rgba(1, 0.8f, 0.3f, 1));
    cw_r2d_round_rect((cw_rect){ x, y, w, h }, size * 1.2f, 16, cw_rgba(1.0f, 0.96f, 0.88f, 1));
    if (m == 0) {
      static const uint32_t R[4] = { 0xe23a3a, 0x2f7fe0, 0x2fb04a, 0xf2b51f };
      for (int i = 0; i < 4; i++) house_icon(x + w * (0.17f + 0.22f * (float)i), y + h * 0.62f, size * 2.0f, size * (2.6f + 0.5f * (float)(i % 2)), R[i]);
      text_plainf(FT, "Contest", x + w * 0.5f, y + h * 0.72f, size * 1.5f, INK, CW_ALIGN_CENTER);
      text_plainf(F, "a house each", x + w * 0.5f, y + h * 0.84f, size * 0.95f, INK, CW_ALIGN_CENTER);
    } else {
      house_icon(x + w * 0.5f, y + h * 0.62f, size * 6.0f, size * 6.4f, 0xc8202c);
      text_plainf(FT, "Together", x + w * 0.5f, y + h * 0.72f, size * 1.5f, INK, CW_ALIGN_CENTER);
      text_plainf(F, "one big house", x + w * 0.5f, y + h * 0.84f, size * 0.95f, INK, CW_ALIGN_CENTER);
    }
  }
  /* the best game so far (stars over three rounds), something to beat */
  {
    extern int game_best_stars(void);
    int best = game_best_stars();
    if (best > 0) {
      char t[24];
      snprintf(t, sizeof t, "Best: %d", best);
      star_outlined(cv.x * 0.5f - size * 2.2f, cv.y * 0.81f + size * 0.75f, size * 0.6f, true, 0);
      textf(FT, t, cv.x * 0.5f - size * 1.4f, cv.y * 0.81f, size * 1.2f, CREAM, CW_ALIGN_LEFT);
    }
  }
  prompt_pill("{ui_left|ui_right} pick   {ui_accept} go", -1, cv.x * 0.5f, cv.y * 0.9f, size, 1);
}

/* the judges: three cards over the judges' heads, each a picture and its stars filling in turn */
static int last_star_seen[3];
static void judging(float size) {
  const sim_game *g = &GS.g;
  const sim_board *bd = &g->b[GS.judge_board];
  float t = (float)GS.judge_t / 60.0f;
  /* one warm glow behind the stars while they fill, swelling in and easing out slowly (never a blink per star) */
  static float glow;
  float want = 0;
  {
    /* the judges stand far enough apart for their cards to sit side by side at this camera */
    cw_vec2 a, c;
    t3_vec3 m = elves_card(1);
    if (project(m, &a) && project((t3_vec3){ m.x + 1, m.y, m.z }, &c) && c.x - a.x > 1) {
      float need = (size * 1.35f * (3.1f + 0.24f) + size * 0.5f) / (c.x - a.x);
      elves_judge_gap += (need - elves_judge_gap) * (elves_judge_gap > 0 ? 0.2f : 1);
    }
  }
  for (int k = 0; k < 3; k++) {
    cw_vec2 p;
    if (!project(elves_card(k), &p)) continue;
    float appear = fminf(1, fmaxf(0, (t - 0.5f - 0.35f * (float)k) / 0.3f));
    if (appear <= 0) continue;
    float s = size * 1.35f;
    /* the card itself, big enough to read from the sofa: cream in a gold frame, held up where the judge holds it */
    float cw = s * 3.1f, ch = s * 2.5f, gy = p.y - s * 0.2f;
    float pop = smooth01(appear) * (1 + 0.08f * sinf(fminf(1, appear) * 3.14159f));
    cw *= pop, ch *= pop;
    cw_r2d_round_rect((cw_rect){ p.x - cw * 0.5f - s * 0.12f, gy - ch * 0.5f - s * 0.12f, cw + s * 0.24f, ch + s * 0.24f }, s * 0.3f, 12, cw_rgba(0.85f, 0.62f, 0.2f, 1));
    cw_r2d_round_rect((cw_rect){ p.x - cw * 0.5f, gy - ch * 0.5f, cw, ch }, s * 0.25f, 12, cw_rgba(1.0f, 0.96f, 0.88f, 1));
    /* its picture and three empty stars from the moment it shows (a card is never blank), growing with it */
    float ps = s * pop;
    if (k == 0) ruler_icon(p.x, gy + (p.y - s * 0.5f - gy) * pop, ps * 1.3f);
    else if (k == 1) gum_icon(p.x, gy + (p.y - s * 0.5f - gy) * pop, ps * 0.5f, 0xe8233a);
    else bow_icon(p.x, gy + (p.y - s * 0.5f - gy) * pop, ps * 1.1f);
    int n = bd->stars[k];
    for (int i = 0; i < 3; i++) {
      float at = 0.85f + 0.35f * (float)k + 0.3f * (float)i; /* (the first star as soon as the card is up) */
      bool full = i < n && t > at;
      if (full && t - at < 0.9f) want = 1;
      float gl = full ? glow : 0;

      star_outlined(p.x + (-0.9f + (float)i * 0.9f) * ps, gy + (p.y + s * 0.45f - gy) * pop, ps * 0.38f, full, gl);
      if (full && last_star_seen[k] <= i) {
        last_star_seen[k] = i + 1;
        audio_play(SND_STAR, 0.7f, 1.0f + 0.12f * (float)(k * 3 + i));
        fx_burst(FXB_STARS, (t3_vec3){ board_x(g, GS.judge_board), BOARD_TOP + bd->height + 0.3f, 0.4f });
      }
    }
  }
  glow += (want - glow) * 0.025f;
  flash_feed(&fm_star, glow);
  /* the total, and a word, once every card is up */
  int total = bd->stars[0] + bd->stars[1] + bd->stars[2];
  if (t > 2.3f) {
    cw_vec2 cv = cw_r2d_canvas_size();
    char w[32];
    static const char *const WORDS[10] = { "Good try!", "Nice!", "Nice!", "Lovely!", "Lovely!", "Super!", "Super!", "Amazing!", "Amazing!", "Perfect!" };
    snprintf(w, sizeof w, "%s", WORDS[total]);
    float k = smooth01((t - 2.3f) / 0.3f);
    textf(FT, w, cv.x * 0.5f, cv.y * 0.13f, size * 2.4f * (0.8f + 0.2f * k), cw_rgba(1, 0.92f, 0.6f, k), CW_ALIGN_CENTER);
    int seat = 0;
    for (int s = 0; s < g->seats; s++)
      if (g->s[s].board == GS.judge_board) { seat = s; break; }
    static const char *const ELF[SEATS] = { "The red elf", "The blue elf", "The green elf", "The gold elf" };
    const char *who = g->mode == MODE_TOGETHER ? "Our house" : g->s[seat].human ? BAKERS[seat].name : ELF[seat];
    textf(F, who, cv.x * 0.5f, cv.y * 0.05f, size * 1.2f, hexc(g->mode == MODE_TOGETHER ? 0xffe6b0 : BAKERS[seat].color, 1), CW_ALIGN_CENTER);
  }
  if (GS.judge_t == 1) memset(last_star_seen, 0, sizeof last_star_seen), audio_play(SND_CARD, 0.7f, 1);
}

static const char *const AWARD[7] = { "Star Baker", "Tallest House", "Sweetest House", "Tidy Baker", "Icing Champ", "Busy Baker", "Great Baker!" };
static void results(float size) {
  cw_vec2 cv = cw_r2d_canvas_size();
  const sim_game *g = &GS.g;
  int best = 0;
  for (int s = 1; s < g->seats; s++)
    if (GS.stars[s] > GS.stars[best]) best = s;
  char t[48];
  if (GS.mode == MODE_TOGETHER) snprintf(t, sizeof t, "%d stars together!", GS.stars[0]);
  else {
    static const char *const ELF[SEATS] = { "The red elf", "The blue elf", "The green elf", "The gold elf" };
    snprintf(t, sizeof t, "%s wins!", g->s[best].human ? BAKERS[best].name : ELF[best]);
  }
  textf(FT, t, cv.x * 0.5f, cv.y * 0.06f, size * 2.3f, cw_rgba(1, 0.92f, 0.6f, 1), CW_ALIGN_CENTER);
  for (int s = 0; s < g->seats; s++) {
    cw_vec2 p;
    if (!project(elves_head(s), &p)) continue;
    const char *a = AWARD[GS.award[s] >= 0 && GS.award[s] < 7 ? GS.award[s] : 6];
    cw_text_style st = { .size = size * 0.85f };
    float w = cw_font_measure(F, a, &st).width + size * 1.4f;
    float y = p.y - size * 3.6f - (float)(s % 2) * size * 1.4f;
    cw_r2d_round_rect((cw_rect){ p.x - w * 0.5f, y, w, size * 1.5f }, size * 0.7f, 12, cw_rgba(1.0f, 0.96f, 0.88f, 0.97f));
    cw_r2d_round_rect((cw_rect){ p.x - w * 0.5f, y + size * 1.32f, w, size * 0.18f }, size * 0.09f, 6, hexc(BAKERS[s].color, 1));
    text_plainf(F, a, p.x, y + size * 0.22f, size * 0.85f, INK, CW_ALIGN_CENTER);
    snprintf(t, sizeof t, "%d", GS.mode == MODE_TOGETHER ? GS.stars[0] : GS.stars[s]);
    star_outlined(p.x - size * 0.6f, y - size * 0.75f, size * 0.5f, true, 0);
    textf(FT, t, p.x - size * 0.05f, y - size * 1.4f, size * 1.0f, CREAM, CW_ALIGN_LEFT);
  }
  if (GS.t > 120) prompt_pill("{ui_accept} Bake again", -1, cv.x * 0.5f, cv.y * 0.92f, size, 1);
}

void hud_draw(void) {
  if (!cw_shell_hud_shown()) return;
  const char *nh = cw_test_env("GB_NO_HUD");
  if (nh && atoi(nh)) return;
  cw_r2d_begin(NULL);
  aud_begin();
  float size = cw_r2d_canvas_size().y * 0.032f;
  for (int i = 0; i < GS.players; i++) cw_prompt_force_device(i, CW_PROMPT_PAD);
  static bool conf;
  bool want_conf = GS.ph == PH_RESULTS;
  if (want_conf != conf) fx_confetti(want_conf), conf = want_conf;
  switch (GS.ph) {
    case PH_MODE: mode_card(size); break;
    case PH_INTRO: intro_card(size); break;
    case PH_PLAY: play_hud(&GS.g, size); break;
    case PH_JUDGE: judging(size); break;
    case PH_RESULTS: results(size); break;
    default: break;
  }
  if (GS.ph != PH_PLAY) flash_feed(&fm_count, 0), flash_feed(&fm_toast, 0), flash_feed(&fm_warn, 0);
  if (GS.ph != PH_JUDGE) flash_feed(&fm_star, 0);
  aud_end();
  cw_r2d_end();
}

void hud_draw_page(int index, cw_vec2 cv) {
  float size = cv.y * 0.032f;
  if (index == 0) {
    text("How to play", cv.x * 0.5f, cv.y * 0.08f, size * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Gingerbread pieces drop from the top. Stack them into a house!",
      "{move_left|move_right} move it   {turn_right} turn it   {drop} drop it fast",
      "The see-through piece shows where it will land. The gold star shows a good spot.",
      "{ice} ice your house so it sticks together (catch a piping bag for more icing)",
      "A crooked piece slides off: build it straight!",
      "When the pieces run out, the judges give stars:",
      "a tall house, lots of candy, and a roof on top with walls that stand up.",
    };
    for (int k = 0; k < 7; k++) cw_prompt_text(F, L[k], -1, cw_v2(cv.x * 0.5f, cv.y * (0.22f + (float)k * 0.085f)), size * 1.0f, (cw_color){ 0 }, CW_ALIGN_CENTER);
  } else {
    text("Credits", cv.x * 0.5f, cv.y * 0.08f, size * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Made with cartwheel-engine.",
      "Kitchen, pieces, candy, sounds and music made in code for this game.",
      "Elves and the workshop's tree, garland, wreath and presents: from Jingle Pins.",
      "Music: our own arrangements of carols in the public domain.",
      "Fonts: Fredoka and Titan One (SIL Open Font License).",
    };
    for (int k = 0; k < 5; k++) text(L[k], cv.x * 0.5f, cv.y * (0.24f + (float)k * 0.09f), size * 1.0f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
}
