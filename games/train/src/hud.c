/* The screens drawn over play: the map of the six stops, and in a round the track left (a stack of rails and a
 * number), the route strip (the whole board small: the river, the mountains, the stations, the goal, the track laid
 * and the train on it), the stars to win (the station, every wagon, on time), the "ready, go" before the train sets
 * off, the words for each good moment, the buttons along the bottom; the round's end (the stars swell in one by one,
 * an award for each kid); the title's pages. Text names actions, the engine's prompts draw the buttons. Everything
 * sits in the bands above and below the board, never over the tiles the kids are working on. Every flash swells and
 * fades (the flash meters measure what is drawn). */
#include "game.h"

static cw_font F, FT, FL; /* FL: the title logo, with room in its glyphs for the wide edge */
static cw_texture stop_img[LEVELS];
static flash_meter fm_count, fm_toast, fm_star, fm_low;
typedef struct { char text[40]; uint32_t color; int t; } toast;
#define TOAST_LEN 110
#define TOAST_IN 12
#define TOAST_OUT 10
#define TOOT_LEN 90 /* ticks "Toot toot!" shows as the train sets off */
static toast TO[2]; /* two lanes in the top band, either side of the route strip: the train's words, the kids' */

/* the word font, for the shell's menus too (loaded before the shell starts) */
cw_font hud_font(void) {
  if (!F.id) F = cw_font_load("fonts/Fredoka-Bold.ttf", &(cw_font_desc){ .mode = CW_FONT_SDF, .sdf_padding = 10 });
  return F;
}

void hud_init(void) {
  const cw_font_desc fd = { .mode = CW_FONT_SDF, .sdf_padding = 10 };
  hud_font();
  FT = cw_font_load("fonts/TitanOne-Regular.ttf", &fd);
  FL = cw_font_load("fonts/TitanOne-Regular.ttf", &(cw_font_desc){ .mode = CW_FONT_SDF, .bake_size = 64, .sdf_padding = 22 });
  if (!F.id || !FT.id || !FL.id) CW_FATAL("train: a font did not load");
  cw_prompt_set_font(F);
  for (int l = 0; l < LEVELS; l++) {
    char p[40];
    snprintf(p, sizeof p, "textures/stop_%d.jpg", l);
    stop_img[l] = cw_texture_load(p, NULL);
    if (!stop_img[l].id) CW_FATAL("train: %s did not load", p);
  }
  flash_init(&fm_count, "countdown");
  flash_init(&fm_toast, "toast");
  flash_init(&fm_star, "star");
  flash_init(&fm_low, "low");
}

/* the fonts' printable glyphs, a glyph at a time in the order one go bakes them (the same atlas), about budget_ms a
 * call: true once all are baked (under the loading screen: all at once held the window still for a second) */
bool hud_glyphs_step(double budget_ms) {
  enum { FIRST = 32, LAST = 126, PER = LAST - FIRST + 1, ALL = 3 * PER };
  static int next;
  uint64_t t0 = cw_profile_now_ns();
  while (next < ALL) {
    int c = FIRST + next % PER;
    const cw_font fonts[3] = { F, FT, FL };
    cw_font_preload_range(fonts[next / PER], c, c);
    next++;
    if ((double)(cw_profile_now_ns() - t0) / 1e6 >= budget_ms) break;
  }
  return next >= ALL;
}
/* a word for a moment: seat -1 is everyone's (the train's) */
void hud_toast(int seat, const char *text, uint32_t color) {
  int k = seat < 0 || seat >= SEATS ? 0 : 1;
  toast *t = &TO[k];
  bool showing = t->text[0] && t->t < TOAST_LEN;
  snprintf(t->text, sizeof t->text, "%s", text);
  t->color = color;
  if (!showing) t->t = 0;
  else if (t->t >= TOAST_IN) t->t = t->t < TOAST_LEN - TOAST_OUT ? TOAST_IN : 0;
}

/* the text audit (tests/train-contrast.mjs): with TRAIN_CONTRAST_AUDIT=1 every text drawn is noted in train.contrast */
#define AUD_BYTES 16384
static char aud[AUD_BYTES], aud_next[AUD_BYTES];
static int aud_len, aud_on = -1, aud_n;
static void aud_begin(void) {
  if (aud_on < 0) { const char *e = cw_test_env("TRAIN_CONTRAST_AUDIT"); aud_on = e && atoi(e) ? 1 : 0; if (aud_on) cw_debug_bytes("train.contrast", aud, AUD_BYTES); }
  if (aud_on <= 0) return;
  aud_len = snprintf(aud_next, AUD_BYTES, "{\"texts\":["), aud_n = 0;
}
static void aud_text(const char *s, float x, float y, float w, float h, cw_color c, cw_color o, float ow, float size) {
  if (aud_on <= 0 || aud_len > AUD_BYTES - 400) return;
  cw_vec2 cv = cw_r2d_canvas_size();
  char t[40];
  int k = 0;
  for (; s[k] && k < 32; k++) t[k] = s[k] == '"' || s[k] == '\\' ? ' ' : s[k];
  t[k] = 0;
  aud_len += snprintf(aud_next + aud_len, AUD_BYTES - aud_len, "%s{\"t\":\"%s\",\"box\":[%.4f,%.4f,%.4f,%.4f],\"c\":[%.3f,%.3f,%.3f,%.3f],\"o\":[%.3f,%.3f,%.3f,%.3f],\"ow\":%.3f,\"px\":%.1f}",
                      aud_n++ ? "," : "", t, x / cv.x, y / cv.y, (x + w) / cv.x, (y + h) / cv.y, c.r, c.g, c.b, c.a, o.r, o.g, o.b, o.a, ow, size * 1080.0f / cv.y);
}
static void aud_end(void) {
  if (aud_on <= 0) return;
  snprintf(aud_next + aud_len, AUD_BYTES - aud_len, "]}");
  memcpy(aud, aud_next, AUD_BYTES);
}

static bool old_pill(void) {
  static int v = -1; /* TRAIN_PILL_OLD=1: the contrast gate's control (pale words on the light pills) */
  if (v < 0) { const char *e = cw_test_env("TRAIN_PILL_OLD"); v = e && atoi(e) ? 1 : 0; }
  return v;
}
/* text with a thick dark outline and a soft shadow, so it reads over bright snow */
static void textf(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.13f, .outline_color = { 0.04f, 0.07f, 0.2f, 0.95f * c.a * c.a } };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  cw_text_style sh = st;
  sh.color = (cw_color){ 0.02f, 0.04f, 0.14f, 0.45f * c.a * c.a * c.a }, sh.outline_color = sh.color;
  cw_r2d_text(f, s, cw_v2(x + ox + size * 0.05f, y + size * 0.08f), &sh);
  cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
  aud_text(s, x + ox, y, m.width, size * 1.25f, c, st.outline_color, 0.13f, size);
}
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) { textf(F, s, x, y, size, c, al); }
static void text_plain(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
  aud_text(s, x + ox, y, m.width, size * 1.25f, c, (cw_color){ 0, 0, 0, 0 }, 0, size);
}
static void prompt_pill(const char *s, int player, float x, float y, float size, float a) {
  cw_vec2 sz = cw_prompt_text_size(F, s, player, size);
  cw_r2d_round_rect((cw_rect){ x - sz.x * 0.5f - size * 0.6f, y - size * 0.25f, sz.x + size * 1.2f, sz.y + size * 0.5f }, (sz.y + size * 0.5f) * 0.5f, 12, cw_rgba(0.05f, 0.09f, 0.26f, 0.72f * a));
  cw_prompt_text(F, s, player, cw_v2(x, y), size, (cw_color){ 0 }, CW_ALIGN_CENTER);
  if (a > 0.3f) aud_text(s, x - sz.x * 0.5f, y, sz.x, sz.y, (cw_color){ 1, 1, 1, 1 }, (cw_color){ 0, 0, 0, 0 }, 0, size);
}
static float smooth01(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static cw_color light_of(uint32_t h, float a) {
  cw_color c = hexc(h, a);
  return (cw_color){ c.r + (1 - c.r) * 0.45f, c.g + (1 - c.g) * 0.45f, c.b + (1 - c.b) * 0.45f, a };
}
static const cw_color PANEL = { 0.05f, 0.08f, 0.22f, 0.72f };

/* a star: five points (filled, or an outline for one still to win) */
static void star(float x, float y, float r, cw_color fill, bool outline) {
  cw_vec2 p[11];
  for (int k = 0; k < 10; k++) {
    float a = -1.5708f + (float)k * 0.6283f, rr = k % 2 ? r * 0.45f : r;
    p[k] = cw_v2(x + cw_cos(a) * rr, y + cw_sin(a) * rr);
  }
  p[10] = p[0];
  if (outline) {
    cw_r2d_polyline(p, 11, r * 0.16f, false, fill);
    return;
  }
  cw_r2d_fan(cw_v2(x, y), p, 10, true, fill);
}
/* a little piece of track: two rails across five sleepers */
static void track_icon(float x, float y, float s, cw_color c) {
  for (int k = 0; k < 5; k++) cw_r2d_round_rect((cw_rect){ x - s * 0.5f + (float)k * s * 0.24f, y - s * 0.38f, s * 0.13f, s * 0.76f }, s * 0.04f, 4, hexc(0x9a6a3a, c.a));
  cw_r2d_rect((cw_rect){ x - s * 0.62f, y - s * 0.24f, s * 1.24f, s * 0.08f }, c);
  cw_r2d_rect((cw_rect){ x - s * 0.62f, y + s * 0.16f, s * 1.24f, s * 0.08f }, c);
}
/* a toy wagon icon: a box on two wheels in its colour */
static const uint32_t WAGON_COL[W_KINDS] = { 0x2457c8, 0xd8202c, 0x1f8a4a, 0xf2c230, 0x7a3ac8 };
static void wagon_icon(float x, float y, float s, int kind, float a, bool got) {
  cw_color c = got ? hexc(WAGON_COL[kind], a) : cw_rgba(0.75f, 0.8f, 0.9f, 0.55f * a);
  cw_r2d_round_rect((cw_rect){ x - s * 0.6f, y - s * 0.45f, s * 1.2f, s * 0.6f }, s * 0.12f, 6, c);
  cw_r2d_circle(cw_v2(x - s * 0.32f, y + s * 0.2f), s * 0.18f, 12, cw_rgba(0.12f, 0.12f, 0.16f, a));
  cw_r2d_circle(cw_v2(x + s * 0.32f, y + s * 0.2f), s * 0.18f, 12, cw_rgba(0.12f, 0.12f, 0.16f, a));
  if (got) cw_r2d_round_rect((cw_rect){ x - s * 0.3f, y - s * 0.78f, s * 0.6f, s * 0.38f }, s * 0.08f, 6, hexc(0xffd040, a)); /* its load */
}
/* the engine, small: for the route strip and the map */
static void engine_icon(float x, float y, float s, float a) {
  cw_r2d_round_rect((cw_rect){ x - s * 0.7f, y - s * 0.3f, s * 1.0f, s * 0.5f }, s * 0.2f, 8, hexc(0x0e5a34, a));
  cw_r2d_rect((cw_rect){ x + s * 0.1f, y - s * 0.62f, s * 0.5f, s * 0.82f }, hexc(0xb3121e, a));
  cw_r2d_rect((cw_rect){ x - s * 0.62f, y - s * 0.62f, s * 0.18f, s * 0.34f }, cw_rgba(0.1f, 0.1f, 0.12f, a));
  cw_r2d_circle(cw_v2(x - s * 0.4f, y + s * 0.3f), s * 0.2f, 12, cw_rgba(0.1f, 0.1f, 0.12f, a));
  cw_r2d_circle(cw_v2(x + s * 0.3f, y + s * 0.3f), s * 0.2f, 12, cw_rgba(0.1f, 0.1f, 0.12f, a));
}

/* the route strip: the board small, the train's way through it */
static void route_strip(const sim_game *G, float x0, float y0, float w, float h) {
  const sim_level *L = &G->L;
  float cs = fminf(w / (float)L->w, h / (float)ROWS);
  float ox = x0 + (w - cs * (float)L->w) * 0.5f, oy = y0 + (h - cs * ROWS) * 0.5f;
  cw_r2d_round_rect((cw_rect){ ox - cs * 0.5f, oy - cs * 0.5f, cs * ((float)L->w + 1), cs * (ROWS + 1) }, cs * 0.6f, 10, PANEL);
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < L->w; c++) {
      const sim_tile *t = &L->t[r][c];
      uint32_t col = 0xe8eef8;
      switch (t->terrain) {
        case T_TREE: col = 0x2e7d4a; break;
        case T_HOUSE: col = 0xb04a3a; break;
        case T_ROCK: col = 0x9aa0aa; break;
        case T_RIVER: col = 0x3a7ad0; break;
        case T_MOUNT: col = 0x7a7880; break;
        case T_STATION: col = 0xf2d040; break;
        case T_GOAL: col = 0xffc040; break;
        case T_BUNDLE: col = t->taken ? 0xe8eef8 : 0xd98a3a; break;
      }
      cw_r2d_rect((cw_rect){ ox + (float)c * cs + 0.5f, oy + (float)r * cs + 0.5f, cs - 1, cs - 1 }, hexc(col, 1));
      if (t->mask) {
        float cx = ox + ((float)c + 0.5f) * cs, cy = oy + ((float)r + 0.5f) * cs;
        for (int p = 0; p < PAIRS; p++) {
          if (!(t->mask & (1 << p))) continue;
          if (sim_is_switch(t) && p != sim_pair_of_state(t)) continue;
          int a = PAIR_SIDES[p][0], b = PAIR_SIDES[p][1];
          cw_vec2 pa = cw_v2(cx + SIDE_DC[a] * cs * 0.5f, cy + SIDE_DR[a] * cs * 0.5f), pb = cw_v2(cx + SIDE_DC[b] * cs * 0.5f, cy + SIDE_DR[b] * cs * 0.5f);
          cw_vec2 pts[3] = { pa, cw_v2(cx, cy), pb };
          cw_r2d_polyline(pts, 3, cs * 0.28f, false, hexc(0x5a3a22, 1));
        }
      }
    }
  /* the columns the camera shows */
  float vx = ox + (float)G->view_c * cs;
  cw_r2d_round_rect((cw_rect){ vx - 2, oy - 3, cs * VIEW_COLS + 4, cs * ROWS + 6 }, 6, 8, cw_rgba(1, 1, 1, 0.0f));
  cw_vec2 fr[5] = { cw_v2(vx, oy - 2), cw_v2(vx + cs * VIEW_COLS, oy - 2), cw_v2(vx + cs * VIEW_COLS, oy + cs * ROWS + 2), cw_v2(vx, oy + cs * ROWS + 2), cw_v2(vx, oy - 2) };
  cw_r2d_polyline(fr, 5, 2.5f, false, cw_rgba(1, 1, 1, 0.8f));
  /* the goal: a gold star; the stations' wagons; the train */
  for (int r = 0; r < ROWS; r++)
    for (int c = 0; c < L->w; c++) {
      const sim_tile *t = &L->t[r][c];
      float cx = ox + ((float)c + 0.5f) * cs, cy = oy + ((float)r + 0.5f) * cs;
      if (t->terrain == T_GOAL) star(cx, cy, cs * 0.9f, hexc(0xffd040, 1), false), star(cx, cy, cs * 0.9f, cw_rgba(0.3f, 0.15f, 0, 1), true);
      if (t->terrain == T_STATION && t->wagon >= 0) wagon_icon(cx, cy, cs * 1.1f, t->wagon, 1, true);
    }
  float hx, hz, hh;
  sim_train_point(G, 0, &hx, &hz, &hh);
  engine_icon(ox + hx / TILE * cs - cs * 0.3f, oy + hz / TILE * cs, cs * 1.3f, 1);
}

/* hold_train: "Toot toot!" has the train's lane; its words wait there, their time held */
static void draw_toasts(float size, float y, bool hold_train) {
  cw_vec2 cv = cw_r2d_canvas_size();
  for (int k = 0; k < 2; k++) {
    toast *t = &TO[k];
    if (!t->text[0] || t->t >= TOAST_LEN || (k == 0 && hold_train)) continue;
    float in = t->t < TOAST_IN ? (float)t->t / TOAST_IN : 1;
    float out = t->t > TOAST_LEN - TOAST_OUT ? (float)(TOAST_LEN - t->t) / TOAST_OUT : 1;
    float sc = (0.5f + 0.5f * smooth01(in) + 0.08f * cw_sin(in * 3.14159f)) * (0.5f + 0.5f * out);
    float vis = k == 0 ? flash_feed(&fm_toast, sc) : sc;
    /* in the band: the left lane between the track count and the route strip, the right lane before the stars */
    float x = k == 0 ? cv.x * 0.275f : cv.x * 0.72f, sz = size * 1.35f * vis;
    textf(FT, t->text, x, y - sz * 0.62f, sz, light_of(t->color, 1), CW_ALIGN_CENTER);
  }
  for (int k = 0; k < 2; k++) if (TO[k].text[0] && !(k == 0 && hold_train)) TO[k].t++;
}

static void play_hud(float size) {
  const sim_game *G = &GS.game;
  cw_vec2 cv = cw_r2d_canvas_size();
  /* the top band: supply on the left, the route in the middle, the stars on the right */
  float top = size * 0.45f, bh = size * 3.0f;
  bool toot_on = false;
  /* track left */
  cw_r2d_round_rect((cw_rect){ size * 0.6f, top, size * 7.2f, bh }, size * 0.9f, 12, PANEL);
  track_icon(size * 2.4f, top + bh * 0.5f, size * 2.2f, cw_rgba(0.85f, 0.87f, 0.92f, 1));
  char s[48];
  snprintf(s, sizeof s, "%d", G->supply);
  float low = G->supply <= 3 ? flash_feed(&fm_low, 0.5f + 0.5f * cw_sin((float)GS.play_t * 0.07f)) : 0;
  cw_color nc = G->supply == 0 ? cw_rgba(1, 0.55f + 0.2f * low, 0.5f + 0.2f * low, 1) : G->supply <= 3 ? cw_rgba(1, 0.8f + 0.1f * low, 0.45f, 1) : cw_rgba(1, 1, 1, 1);
  textf(FT, s, size * 5.4f, top + bh * 0.5f - size * 1.15f, size * 2.0f, nc, CW_ALIGN_CENTER);
  /* the route */
  route_strip(G, size * 9.0f, top + size * 0.1f, cv.x - size * 18.4f, bh - size * 0.2f);
  /* the stars: the station, the wagons, on time */
  float sx = cv.x - size * 8.4f;
  cw_r2d_round_rect((cw_rect){ sx, top, size * 7.8f, bh }, size * 0.9f, 12, PANEL);
  float cy = top + bh * 0.5f;
  bool won = G->state == RS_WON;
  star(sx + size * 1.3f, cy, size * 0.85f, hexc(0xffd040, won ? 1 : 0.9f), !won);
  int got = G->wagons, all = G->L.wagons_total;
  for (int k = 0; k < all; k++) {
    int kind = -1;
    if (k < got) kind = G->wagon_kind[k];
    else { /* the kinds still waiting */
      int n = 0;
      for (int r = 0; r < ROWS && kind < 0; r++)
        for (int c = 0; c < G->L.w && kind < 0; c++)
          if (G->L.t[r][c].terrain == T_STATION && G->L.t[r][c].wagon >= 0 && n++ == k - got) kind = G->L.t[r][c].wagon;
      if (kind < 0) kind = 0;
    }
    wagon_icon(sx + size * (2.9f + 1.4f * (float)k), cy + size * 0.2f, size * 1.0f, kind, 1, k < got);
  }
  /* on time: a ring that empties while the train waits */
  float left = clampf(1 - G->wait_t / 8.0f, 0, 1);
  float rx = sx + size * 6.6f;
  cw_r2d_circle(cw_v2(rx, cy), size * 0.85f, 24, cw_rgba(0.2f, 0.25f, 0.4f, 1));
  if (left > 0) cw_r2d_arc(cw_v2(rx, cy), size * 0.5f, size * 0.82f, -1.5708f, -1.5708f + 6.2832f * left, 24, left > 0.35f ? hexc(0x7fe08a, 1) : hexc(0xffb050, 1));
  cw_r2d_line(cw_v2(rx, cy), cw_v2(rx, cy - size * 0.45f), size * 0.12f, cw_rgba(1, 1, 1, 1));
  cw_r2d_line(cw_v2(rx, cy), cw_v2(rx + size * 0.3f, cy), size * 0.12f, cw_rgba(1, 1, 1, 1));
  /* ready, go: the countdown before the train sets off */
  if (G->state == RS_LOOK) {
    int t = G->look_t, n = 3 - (t - 60) / 60;
    const char *w = t < 60 ? "Ready?" : n >= 1 ? (n == 3 ? "3" : n == 2 ? "2" : "1") : "Go!";
    float ph = (float)((t < 60 ? t : (t - 60) % 60)) / 60.0f;
    float k = flash_feed(&fm_count, smooth01(ph * 4) * (1 - smooth01((ph - 0.8f) * 5)));
    float sz = size * (1.5f + 0.3f * k);
    textf(FT, w, cv.x * 0.275f, top + bh * 0.5f - sz * 0.62f, sz, cw_rgba(1, 0.92f, 0.55f, 1), CW_ALIGN_CENTER); /* full strength: a half-faded word cannot be read; it swells in size only */
  } else if (G->state == RS_RUN && GS.game.ticks < 240 + TOOT_LEN) {
    /* the train sets off: swells in, holds, then shrinks away at full strength (never a see-through word on the snow);
     * the train's words wait in their lane till it is gone */
    float rt = (float)(GS.game.ticks - 240), in = smooth01(rt / 12.0f), out = 1 - smooth01((rt - (TOOT_LEN - 30)) / 30.0f);
    float k = flash_feed(&fm_count, in * out);
    float sz = size * 1.6f * (0.35f + 0.65f * k + 0.08f * cw_sin(in * 3.14159f));
    toot_on = true;
    if (k > 0.02f) textf(FT, "Toot toot!", cv.x * 0.275f, top + bh * 0.5f - sz * 0.62f, sz, cw_rgba(1, 0.92f, 0.55f, 1), CW_ALIGN_CENTER);
  } else flash_feed(&fm_count, 0);
  draw_toasts(size, top + bh * 0.5f, toot_on);
  /* the buttons along the bottom (Settings, Show controls) */
  if (cw_shell_prompts_shown())
    prompt_pill("{build} build   {shape} turn   {take} take back   {whistle} toot   {to_end} to the end", -1, cv.x * 0.5f, cv.y - size * 1.9f, size * 1.05f, 1);
}

/* the map of the stops: six postcards along a line of track, each the stop as it looks, the stars won under it; the
 * stops not reached yet grey with a padlock */
static void map_screen(float size) {
  cw_vec2 cv = cw_r2d_canvas_size();
  save_data *sv = cw_shell_game_save();
  int reached = sv ? sv->reached : 0;
  float cw = cv.x * 0.135f, ch = cw * 9.0f / 16.0f, gap = cv.x * 0.018f;
  float x0 = (cv.x - (cw * LEVELS + gap * (LEVELS - 1))) * 0.5f, y = cv.y * 0.42f;
  cw_r2d_round_rect((cw_rect){ x0 - size * 1.2f, y - ch * 0.5f - size * 4.6f, cw * LEVELS + gap * (LEVELS - 1) + size * 2.4f, ch + size * 11.6f }, size * 1.5f, 12, PANEL);
  text("Pick a stop", cv.x * 0.5f, y - ch * 0.5f - size * 3.9f, size * 1.7f, cw_rgba(1, 0.92f, 0.6f, 1), CW_ALIGN_CENTER);
  /* the line under the cards: sleepers and two rails */
  float ly = y + ch * 0.5f + size * 1.6f;
  for (float x = x0; x < x0 + cw * LEVELS + gap * (LEVELS - 1); x += size * 0.9f) cw_r2d_rect((cw_rect){ x, ly - size * 0.55f, size * 0.35f, size * 1.1f }, hexc(0x8a5a32, 1));
  cw_r2d_rect((cw_rect){ x0, ly - size * 0.42f, cw * LEVELS + gap * (LEVELS - 1), size * 0.15f }, hexc(0xc8ccd4, 1));
  cw_r2d_rect((cw_rect){ x0, ly + size * 0.27f, cw * LEVELS + gap * (LEVELS - 1), size * 0.15f }, hexc(0xc8ccd4, 1));
  for (int l = 0; l < LEVELS; l++) {
    bool open = l <= reached, sel = l == GS.pick;
    float cx = x0 + (cw + gap) * (float)l + cw * 0.5f, k = sel ? 1.12f : 1.0f;
    cw_rect r = { cx - cw * 0.5f * k, y - ch * 0.5f * k, cw * k, ch * k };
    if (sel) cw_r2d_round_rect((cw_rect){ r.x - 6, r.y - 6, r.w + 12, r.h + 12 }, size * 0.6f, 10, cw_rgba(1, 0.85f, 0.3f, 1));
    cw_r2d_sprite(&(cw_sprite){ .texture = stop_img[l], .pos = { r.x, r.y }, .size = { r.w, r.h }, .color = open ? (cw_color){ 1, 1, 1, 1 } : (cw_color){ 0.35f, 0.38f, 0.48f, 1 } });
    /* its number on a round badge in the card's corner (the North Pole a star) */
    cw_vec2 b = cw_v2(r.x + size * 1.1f, r.y + size * 1.1f);
    cw_r2d_circle(b, size * 0.95f, 24, hexc(l == LEVELS - 1 ? 0xd8202c : 0x1e6a4a, 1));
    if (l == LEVELS - 1) star(b.x, b.y, size * 0.7f, hexc(0xffd040, 1), false);
    else { char s[4]; snprintf(s, sizeof s, "%d", l + 1); text_plain(FT, s, b.x, b.y - size * 0.72f, size * 1.15f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER); }
    if (!open) { /* a padlock */
      cw_r2d_round_rect((cw_rect){ cx - size * 0.7f, y - size * 0.2f, size * 1.4f, size * 1.1f }, size * 0.15f, 6, cw_rgba(0.92f, 0.94f, 1, 1));
      cw_r2d_arc(cw_v2(cx, y - size * 0.2f), size * 0.35f, size * 0.55f, 3.14159f, 6.2832f, 12, cw_rgba(0.92f, 0.94f, 1, 1));
    }
    /* the stars won, on the line */
    int st = sv ? sv->stars[l] : 0;
    for (int q = 0; q < 3; q++) {
      float sx2 = cx + ((float)q - 1) * size * 1.3f, sy = ly + size * 2.0f;
      if (q < st) star(sx2, sy, size * 0.6f, hexc(0xffd040, 1), false);
      else star(sx2, sy, size * 0.6f, cw_rgba(0.8f, 0.85f, 0.95f, 0.75f), true);
    }
  }
  float sx = x0 + (cw + gap) * (float)GS.pick + cw * 0.5f;
  text(sim_level_name(GS.pick), sx, ly + size * 3.1f, size * 1.15f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  prompt_pill("{ui_left|ui_right} pick   {ui_accept} go!", -1, cv.x * 0.5f, cv.y - size * 2.4f, size * 1.1f, 1);
}

/* the round's end: the stars swell in one by one, each kid's award; or out of track: try again */
static void end_screen(float size) {
  const sim_game *G = &GS.game;
  cw_vec2 cv = cw_r2d_canvas_size();
  float t = (float)GS.end_t;
  float u = smooth01(t / 30.0f);
  bool won = G->state == RS_WON;
  const char *head = won ? (GS.level == LEVELS - 1 ? "The North Pole!" : "All aboard!") : G->supply > 0 ? "A dead end!" : "Out of track!";
  cw_text_style hs = { .size = size * 2.0f };
  float hw = cw_font_measure(FT, head, &hs).width;
  cw_r2d_round_rect((cw_rect){ cv.x * 0.5f - hw * 0.5f - size * 1.2f, size * 0.5f, hw + size * 2.4f, size * 3.0f }, size, 12, cw_rgba(0.05f, 0.08f, 0.22f, 0.75f * u));
  textf(FT, head, cv.x * 0.5f, size * 0.75f, size * 2.0f, cw_rgba(1, 0.9f, 0.55f, u), CW_ALIGN_CENTER);
  if (won) {
    float y = size * 5.6f;
    for (int k = 0; k < 3; k++) {
      float a = smooth01((t - 40 - (float)k * 30) / 20.0f);
      bool has = k == 0 || (k == 1 && G->wagons >= G->L.wagons_total) || (k == 2 && G->wait_t < 8.0f);
      float x = cv.x * 0.5f + ((float)k - 1) * size * 3.6f;
      float sw = has ? (k == 0 ? flash_feed(&fm_star, a) : a) : 1;
      star(x, y, size * 1.5f, cw_rgba(0.12f, 0.15f, 0.3f, 0.8f * u), false);
      if (has) star(x, y, size * (1.25f + 0.35f * (1 - sw) * sw * 4 * 0.25f) * sw, hexc(0xffd040, 1), false);
      else star(x, y, size * 1.25f, cw_rgba(0.8f, 0.85f, 0.95f, 0.8f * u), true);
    }
  }
  /* each kid: their award on a pill at their feet, on the snow in front of them (never over the train) */
  for (int i = 0; i < SEATS; i++) {
    if (!(i < G->seats || G->cpu_seat[i]) || GS.award[i] < 0) continue;
    if (!kid_settled(i)) continue; /* a kid still running to the lineup gets its award when it is there */
    float a = smooth01((t - 120 - (float)i * 12) / 20.0f);
    if (a <= 0) continue;
    t3_vec3 hp = kid_pos(i);
    cw_vec2 p;
    if (!view_project(hp, &p)) continue;
    const char *aw = AWARD_NAME[GS.award[i]];
    cw_text_style bs = { .size = size * 0.95f };
    float bw = cw_font_measure(F, aw, &bs).width + size * 1.4f;
    float x = fminf(fmaxf(p.x, bw * 0.5f + 8), cv.x - bw * 0.5f - 8), y = fminf(p.y + size * (0.5f + 1.7f * (float)(i % 2)), cv.y - size * 5.2f);
    cw_r2d_round_rect((cw_rect){ x - bw * 0.5f, y, bw, size * 1.5f }, size * 0.75f, 8, old_pill() ? cw_rgba(1, 0.95f, 0.75f, a) : hexc(KIDS[i].color, a));
    cw_r2d_round_rect((cw_rect){ x - bw * 0.5f + 3, y + 3, bw - 6, size * 1.5f - 6 }, size * 0.7f, 8, old_pill() ? cw_rgba(1, 0.95f, 0.75f, a) : cw_rgba(0.06f, 0.09f, 0.24f, 0.92f * a));
    if (a > 0.3f) text_plain(F, aw, x, y + size * 0.2f, size * 0.95f, old_pill() ? cw_rgba(1, 1, 1, 1) : cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
  if (GS.end_t > 150) {
    const char *nx = !won ? "{ui_accept} try again" : GS.level < LEVELS - 1 ? "{ui_accept} next stop" : "{ui_accept} ride again";
    prompt_pill(nx, -1, cv.x * 0.5f, cv.y - size * 2.4f, size * 1.1f, 1);
  }
}

void hud_draw(void) {
  if (!cw_shell_hud_shown()) return;
  const char *nh = cw_test_env("TRAIN_NO_HUD");
  if (nh && atoi(nh)) return;
  cw_r2d_begin(NULL);
  aud_begin();
  float size = cw_r2d_canvas_size().y * 0.032f;
  for (int i = 0; i < GS.players; i++) cw_prompt_force_device(i, CW_PROMPT_PAD);
  switch (GS.ph) {
    case PH_MAP: map_screen(size); break;
    case PH_PLAY: play_hud(size); break;
    case PH_END: end_screen(size); break;
    default: break;
  }
  aud_end();
  cw_r2d_end();
}

void hud_draw_page(int index, cw_vec2 cv) {
  float size = cv.y * 0.032f;
  if (index == 0) {
    text("How to play", cv.x * 0.5f, cv.y * 0.08f, size * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Lay track for the toy train all the way to the station!",
      "{ui_up|ui_down} {ui_left|ui_right} walk to a tile    {build} lay a piece",
      "{shape} turn the piece    {take} take a piece back",
      "Go round the trees. A river needs a bridge, a mountain a tunnel.",
      "Pass a station to pick up its toy wagon. {build} on a switch throws it.",
      "The gold tile shows where the track can go next.",
      "Do not run out of track! Crates give you more.",
    };
    for (int k = 0; k < 7; k++) cw_prompt_text(F, L[k], -1, cw_v2(cv.x * 0.5f, cv.y * (0.2f + (float)k * 0.09f)), size * 1.05f, (cw_color){ 0 }, CW_ALIGN_CENTER);
  } else {
    text("Credits", cv.x * 0.5f, cv.y * 0.08f, size * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Made with cartwheel-engine.",
      "Train, wagons, stations, track, kids and music made in code for this game.",
      "Tunes: Jingle Bells, Up on the Housetop, We Wish You a Merry Christmas (public domain).",
      "Fir trees: EZ-Tree by Daniel Greenheck (MIT), textures CC0 (ambientCG, Poly Haven).",
      "Snow textures: ambientCG and Poly Haven (CC0). Fonts: Titan One, Fredoka (OFL).",
    };
    for (int k = 0; k < 5; k++) text(L[k], cv.x * 0.5f, cv.y * (0.24f + (float)k * 0.09f), size * 0.95f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
}

/* the title: the game's name as the launcher's logo sets it (Titan One, cream with a red rim on a deep blue edge, a
 * soft shadow), on a line of track that the little engine runs along, the line under it in the game's word font */
void hud_draw_title(cw_vec2 cv, float t) {
  float size = cv.y * 0.13f;
  const char *name = "TINSEL TRACKS";
  cw_text_style st = { .size = size, .color = cw_rgba(1, 0.953f, 0.863f, 1), .outline_width = size * 0.16f, .outline_color = hexc(0x152a5c, 1),
                       .shadow_color = cw_rgba(0.02f, 0.04f, 0.14f, 0.7f), .shadow_offset = { size * 0.05f, size * 0.09f }, .shadow_softness = size * 0.06f,
                       .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(FL, name, &st);
  float x = cv.x * 0.5f - m.width * 0.5f, y = cv.y * 0.05f;
  cw_r2d_text(FL, name, cw_v2(x, y), &st); /* the deep blue edge and the shadow */
  cw_text_style rim = st;
  rim.outline_width = size * 0.075f, rim.outline_color = hexc(0xd8202c, 1), rim.shadow_color = (cw_color){ 0 };
  cw_r2d_text(FL, name, cw_v2(x, y), &rim); /* the red rim and the cream letters */
  /* the line of track under the name, the engine chugging along it */
  float ly = y + size * 1.46f, x0 = x - size * 0.2f, x1 = x + m.width + size * 0.2f, s = size * 0.22f;
  for (float sx = x0; sx < x1 - s * 0.3f; sx += s * 0.9f) cw_r2d_round_rect((cw_rect){ sx, ly - s * 0.55f, s * 0.38f, s * 1.1f }, s * 0.08f, 4, hexc(0x8a5a32, 1));
  cw_r2d_rect((cw_rect){ x0 - s * 0.3f, ly - s * 0.38f, x1 - x0 + s * 0.6f, s * 0.2f }, hexc(0xc8ccd4, 1));
  cw_r2d_rect((cw_rect){ x0 - s * 0.3f, ly + s * 0.2f, x1 - x0 + s * 0.6f, s * 0.2f }, hexc(0xc8ccd4, 1));
  float run = fmodf(t * 0.09f, 1.0f), ex = x1 - (x1 - x0) * run; /* chimney first, right to left */
  float fade = smooth01(run * 12) * smooth01((1 - run) * 12); /* in at the line's start, out at its end */
  if (fade > 0.01f) engine_icon(ex, ly - s * 0.4f, s * 1.9f * (0.4f + 0.6f * fade), 1);
  cw_text_style sub = { .size = size * 0.3f, .color = cw_rgba(1, 1, 1, 1), .outline_width = size * 0.045f, .outline_color = hexc(0x152a5c, 1), .fixed_size = true, .own_backdrop = true };
  const char *line = "lay the track to the North Pole";
  float sw = cw_font_measure(F, line, &sub).width;
  cw_r2d_text(F, line, cw_v2(cv.x * 0.5f - sw * 0.5f, ly + s * 1.1f), &sub);
}
