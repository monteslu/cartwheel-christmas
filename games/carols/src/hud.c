/* The screens over the street: each caroler's lane (a soft beam of light rising from their lantern, notes floating
 * down it into a ring round the lantern), the houses' stars along the top, a word over each lantern for a sung note,
 * the count-in, the carol pick, the results, and the title pages. Text names actions; the engine's prompts draw each
 * player's buttons. Every flash swells and fades (the flash meters in flash.c measure what is drawn). */
#include "game.h"

static cw_font F, FT;
static flash_meter fm_ring, fm_house;
float g_cue_y[NP], g_cue_ring_y[NP], g_cue_hold[NP];
int32_t g_cue_kind[NP];
static cw_action a_sing, a_ring;
typedef struct { int kind; float t; } word;
static word W[NP];
static float house_pop[CN_HOUSES];

void hud_init(void) {
  const cw_font_desc fd = { .mode = CW_FONT_SDF, .sdf_padding = 10 };
  F = cw_font_load("fonts/Fredoka-Bold.ttf", &fd);
  FT = cw_font_load("fonts/Fredoka-Bold.ttf", &(cw_font_desc){ .mode = CW_FONT_SDF, .bake_size = 64, .sdf_padding = 22 });
  if (!F.id || !FT.id) CW_FATAL("carols: a font did not load");
  cw_prompt_set_font(F);
  flash_init(&fm_ring, "ring");
  flash_init(&fm_house, "house");
  a_sing = cw_action_find("sing"), a_ring = cw_action_find("ring");
  for (int p = 0; p < NP; p++) W[p].t = 99;
}
/* the two fonts' printable glyphs, a glyph at a time in the order one go bakes them (the same atlas), about budget_ms a
 * call: true once all are baked */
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
void hud_word(int p, int kind) { if (p >= 0 && p < NP) W[p] = (word){ kind, 0 }; }
void hud_house(int h, int stars) { (void)stars; if (h >= 0 && h < CN_HOUSES) house_pop[h] = 1; }

/* ── the text audit (tests/carols-contrast.mjs): with CAROLS_CONTRAST_AUDIT=1 every text drawn is noted in cn.contrast
 * (JSON, rewritten each frame): its box as a share of the canvas, colour, outline, size at 1080 lines, words ── */
#define AUD_BYTES 16384
static char aud[AUD_BYTES], aud_next[AUD_BYTES];
static int aud_len, aud_on = -1, aud_n;
static void aud_begin(void) {
  if (aud_on < 0) {
    const char *e = cw_test_env("CAROLS_CONTRAST_AUDIT");
    if (!e) return; /* (the switches arrive with frame 2) */
    aud_on = atoi(e) ? 1 : 0;
    if (aud_on) cw_debug_bytes("cn.contrast", aud, AUD_BYTES);
  }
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

static cw_color hexc(uint32_t h, float a) { return (cw_color){ ((h >> 16) & 255) / 255.0f, ((h >> 8) & 255) / 255.0f, (h & 255) / 255.0f, a }; }
static cw_color lighter(uint32_t h, float k, float a) {
  cw_color c = hexc(h, a);
  return (cw_color){ c.r + (1 - c.r) * k, c.g + (1 - c.g) * k, c.b + (1 - c.b) * k, a };
}
/* text with a thick dark outline and a soft shadow: it reads over snow, sky and lit windows alike */
static void textf(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.14f, .outline_color = { 0.04f, 0.05f, 0.16f, 0.95f * c.a * c.a } };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  cw_text_style sh = st;
  sh.color = (cw_color){ 0.02f, 0.03f, 0.12f, 0.45f * c.a * c.a * c.a }, sh.outline_color = sh.color;
  cw_r2d_text(f, s, cw_v2(x + ox + size * 0.05f, y + size * 0.08f), &sh);
  cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
  aud_text(s, x + ox, y, m.width, size * 1.25f, c, st.outline_color, 0.14f, size);
}
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) { textf(F, s, x, y, size, c, al); }
static void prompt_pill(const char *s, int player, float x, float y, float size, float a) {
  cw_vec2 sz = cw_prompt_text_size(F, s, player, size);
  cw_r2d_round_rect((cw_rect){ x - sz.x * 0.5f - size * 0.6f, y - size * 0.25f, sz.x + size * 1.2f, sz.y + size * 0.5f }, (sz.y + size * 0.5f) * 0.5f, 12, cw_rgba(0.04f, 0.05f, 0.2f, 0.72f * a));
  cw_prompt_text(F, s, player, cw_v2(x, y), size, (cw_color){ 0 }, CW_ALIGN_CENTER);
  if (a > 0.3f) aud_text(s, x - sz.x * 0.5f, y, sz.x, sz.y, (cw_color){ 1, 1, 1, 1 }, (cw_color){ 0, 0, 0, 0 }, 0, size);
}
static bool contrast_control(void) { const char *e = cw_test_env("CAROLS_CONTRAST_CONTROL"); return e && atoi(e); }
static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float smooth01(float x) { x = clamp01(x); return x * x * (3 - 2 * x); }

/* ── shapes ── */
static void star_shape(cw_vec2 c, float r, float rot, cw_color col) {
  cw_vec2 pts[12];
  pts[0] = c;
  for (int k = 0; k <= 10; k++) {
    float a = rot - PI / 2 + (float)k * PI / 5, rr = k % 2 ? r * 0.45f : r;
    pts[k + 1] = cw_v2(c.x + cosf(a) * rr, c.y + sinf(a) * rr);
  }
  cw_r2d_polygon(pts, 12, col);
}
static void glow(cw_vec2 c, float r, cw_color col) {
  cw_r2d_set_blend(CW_BLEND_ADD);
  for (int k = 4; k >= 1; k--) {
    float f = (float)k / 4;
    cw_r2d_circle(c, r * f, 28, (cw_color){ col.r * 0.12f, col.g * 0.12f, col.b * 0.12f, 0 });
  }
  cw_r2d_set_blend(CW_BLEND_ALPHA);
}
/* a handbell: a round crown, a flared skirt and its rim, the clapper under it and a wooden handle on top (each piece
 * convex), swinging a little */
static void bell_shape(cw_vec2 c, float r, float swing, cw_color col) {
  float s = sinf(swing), co = cosf(swing);
#define P(u, v) cw_v2(c.x + ((u) * co - (v) * s) * r, c.y + ((u) * s + (v) * co) * r)
  cw_color dark = (cw_color){ col.r * 0.55f, col.g * 0.45f, col.b * 0.3f, col.a };
  cw_r2d_line(P(0, -0.55f), P(0, -1.12f), r * 0.26f, hexc(0x7A4A24, col.a));
  cw_r2d_circle(P(0, -1.16f), r * 0.2f, 14, hexc(0x9A6A34, col.a));
  cw_r2d_circle(P(0, 0.82f), r * 0.2f, 14, dark);
  cw_vec2 skirt[4] = { P(-0.42f, -0.35f), P(0.42f, -0.35f), P(0.86f, 0.58f), P(-0.86f, 0.58f) };
  cw_r2d_polygon(skirt, 4, col);
  cw_r2d_circle(P(0, -0.38f), r * 0.43f, 20, col);
  cw_vec2 rim[4] = { P(-0.95f, 0.5f), P(0.95f, 0.5f), P(0.95f, 0.72f), P(-0.95f, 0.72f) };
  cw_r2d_polygon(rim, 4, lighter(0xFFD36A, 0.35f, col.a));
  cw_r2d_line(P(-0.22f, -0.45f), P(-0.48f, 0.42f), r * 0.12f, cw_rgba(1, 1, 1, 0.6f * col.a));
#undef P
}

static uint32_t icon_wall;
static void house_icon(cw_vec2 c, float s, float lit, bool open, bool now) {
  cw_color wall = icon_wall ? hexc(icon_wall, 1) : lit > 0 ? cw_rgba(0.95f, 0.62f, 0.36f, 1) : cw_rgba(0.38f, 0.42f, 0.6f, 1);
  cw_vec2 roof[3] = { cw_v2(c.x - s * 0.62f, c.y - s * 0.1f), cw_v2(c.x, c.y - s * 0.62f), cw_v2(c.x + s * 0.62f, c.y - s * 0.1f) };
  cw_r2d_rect((cw_rect){ c.x - s * 0.46f, c.y - s * 0.12f, s * 0.92f, s * 0.6f }, wall);
  cw_r2d_polygon(roof, 3, lit > 0 ? cw_rgba(0.75f, 0.2f, 0.22f, 1) : cw_rgba(0.28f, 0.3f, 0.45f, 1));
  cw_color win = lit > 0 ? cw_rgba(1, 0.9f, 0.45f, 1) : cw_rgba(0.12f, 0.14f, 0.28f, 1);
  cw_r2d_rect((cw_rect){ c.x - s * 0.36f, c.y + s * 0.0f, s * 0.2f, s * 0.18f }, win);
  cw_r2d_rect((cw_rect){ c.x + s * 0.16f, c.y + s * 0.0f, s * 0.2f, s * 0.18f }, win);
  cw_r2d_rect((cw_rect){ c.x - s * 0.1f, c.y + s * 0.16f, s * 0.2f, s * 0.32f }, open ? cw_rgba(1, 0.85f, 0.4f, 1) : cw_rgba(0.45f, 0.14f, 0.16f, 1));
  if (now) cw_r2d_round_rect_lines((cw_rect){ c.x - s * 0.8f, c.y - s * 0.8f, s * 1.6f, s * 1.45f }, s * 0.25f, s * 0.07f, 10, cw_rgba(1, 0.86f, 0.4f, 0.9f));
}

/* ── the lanes ── */
#define LEAD_BEATS 4.0f
typedef struct { cw_vec2 ring; float top, r, w; } lane;
static lane lane_of(int p, cw_vec2 cv) {
  cw_vec2 l;
  world_project(choir_lantern(p), &l, NULL);
  lane L = { l, cv.y * 0.12f, cv.y * 0.045f, cv.y * 0.088f };
  return L;
}
static float note_y(const lane *L, float dt_ms, float lead_ms) { return L->ring.y - (dt_ms / lead_ms) * (L->ring.y - L->top); }

/* the flash meters see one value a frame: the brightest ring and the biggest word of the last frame (flash.c) */
static float ring_max, ring_shown;
static void draw_lane(int p, cw_vec2 cv, const cn_game *g, float ms, float S) {
  const cn_singer *s = &g->s[p];
  lane L = lane_of(p, cv);
  uint32_t col = CAROLER[p].color;
  float lead = LEAD_BEATS * 60000.0f / (float)g->song->bpm;
  /* the beam: a dark glass strip so the notes read over lit windows, its edges in the caroler's colour, bright at the
   * lantern and fading up into the sky */
  float x0 = L.ring.x - L.w * 0.5f, h = L.ring.y - L.top;
  for (int k = 0; k < 8; k++) {
    float a = (float)k / 8, y = L.top + h * a;
    cw_r2d_rect((cw_rect){ x0, y, L.w, h / 8 + 1 }, cw_rgba(0.03f, 0.04f, 0.14f, 0.32f + 0.18f * a));
    cw_color e = lighter(col, 0.3f, 0.2f + 0.55f * a);
    cw_r2d_rect((cw_rect){ x0 - 2, y, 4, h / 8 + 1 }, e);
    cw_r2d_rect((cw_rect){ x0 + L.w - 2, y, 4, h / 8 + 1 }, e);
  }
  /* beat lines across the lane, coming down with the notes */
  float beat = 60000.0f / (float)g->song->bpm;
  for (float b = ceilf(ms / beat) * beat; b < ms + lead; b += beat) {
    float y = note_y(&L, b - ms, lead);
    if (y < L.top || y > L.ring.y - L.r) continue;
    int bar = (int)lroundf(b / beat) % g->song->meter == 0;
    cw_r2d_rect((cw_rect){ x0 + 4, y - (bar ? 2 : 1), L.w - 8, bar ? 4 : 2 }, cw_rgba(1, 1, 1, bar ? 0.22f : 0.1f));
  }
  /* the ring round the lantern: the caroler's colour, a soft swell on a sung note (never a flash) */
  /* the ring's glow: the lantern's flare smoothed over most of a second, so a caroler singing along keeps a steady
   * glow that swells as they sing and fades when they stop (never a blink a note) */
  static float glow_s[NP];
  glow_s[p] += (clamp01((choir_glow(p) - 1) / 1.2f) - glow_s[p]) * (TICK / 0.6f);
  float flare = clamp01(glow_s[p] * 1.6f);
  ring_max += flare * 0.8f; /* (the four lanterns' light together) */
  float fl = fm_ring.strobe ? ring_shown : flare * 0.8f; /* (the flash control strobes every ring) */
  glow(L.ring, L.r * (1.8f + 0.8f * fl), lighter(col, 0.5f, 1));
  cw_r2d_circle_lines(L.ring, L.r, L.r * 0.16f, 40, lighter(col, 0.15f, 0.95f));
  cw_r2d_circle_lines(L.ring, L.r * 1.18f, L.r * 0.05f, 40, cw_rgba(1, 1, 1, 0.35f + 0.4f * fl));
  /* the notes: from the oldest still on screen (a held one keeps its tail) */
  g_cue_y[p] = -1, g_cue_kind[p] = 0, g_cue_hold[p] = -1;
  g_cue_ring_y[p] = L.ring.y * 1080.0f / cv.y;
  bool cue_set = false;
  for (int k = s->next > 0 ? s->next - 1 : 0; k < s->n; k++) {
    const cn_note *n = cn_note_of(g, p, k);
    float dt = (float)n->t - ms;
    if (dt > lead) break;
    bool held_now = s->holding == k;
    int r = s->res[k];
    float end_dt = dt + (float)n->len;
    if (r != R_PENDING && !held_now && !(r == R_MISS && dt > -260)) {
      if (!(n->flags & CN_HOLD) || end_dt < -60 || r == R_MISS) continue;
    }
    float y = note_y(&L, dt, lead);
    bool bell = cn_note_kind(g, n) == CN_BELL, tog = n->flags & CN_TOGETHER;
    float nr = L.r * (tog ? 0.82f : 0.7f);
    float fade = r == R_MISS ? clamp01(1 + dt / 260) : 1;
    /* a hold's tail up the lane to its end */
    if (n->flags & CN_HOLD) {
      float ye = note_y(&L, end_dt, lead), yh = held_now ? L.ring.y : y;
      if (ye < L.top) ye = L.top;
      if (yh > ye) {
        cw_color tc = lighter(col, held_now ? 0.45f : 0.1f, (held_now ? 0.95f : 0.7f) * fade);
        cw_r2d_round_rect((cw_rect){ L.ring.x - nr * 0.38f, ye, nr * 0.76f, yh - ye }, nr * 0.38f, 8, tc);
        cw_r2d_circle(cw_v2(L.ring.x, ye), nr * 0.42f, 16, lighter(col, 0.6f, fade));
      }
      if (held_now) continue;
    }
    if (r != R_PENDING && r != R_MISS) continue;
    if (y > L.ring.y + L.r * 2.2f) continue;
    cw_vec2 c = cw_v2(L.ring.x, y);
    if (r == R_MISS) c.x += sinf(dt * 0.05f) * nr * 0.1f;
    if (tog) {
      glow(c, nr * 2.4f, cw_rgba(1, 0.8f, 0.35f, 1));
      cw_r2d_circle_lines(c, nr * 1.3f, nr * 0.16f, 32, cw_rgba(1, 0.84f, 0.32f, fade));
    } else glow(c, nr * 2.0f, lighter(col, 0.4f, 1));
    if (bell) {
      cw_r2d_circle(c, nr * 1.15f, 24, cw_rgba(0.04f, 0.05f, 0.16f, 0.55f * fade));
      bell_shape(c, nr * 0.95f, 0.25f * sinf(ms * 0.012f), hexc(0xF2C14E, fade));
    } else {
      star_shape(cw_v2(c.x, c.y + nr * 0.06f), nr * 1.08f, 0, cw_rgba(0.04f, 0.05f, 0.16f, 0.8f * fade));
      star_shape(c, nr, 0.15f * sinf(ms * 0.004f + (float)k), lighter(col, 0.25f, fade));
      star_shape(c, nr * 0.5f, 0.15f * sinf(ms * 0.004f + (float)k), cw_rgba(1, 1, 0.92f, fade));
    }
    /* the button glyph on a person's notes: on every note of the first house, then only on bells (the other button) */
    if (!s->cpu && r == R_PENDING && (bell || n->house == 0)) {
      cw_prompt_action(bell ? a_ring : a_sing, p, cw_v2(c.x + nr * 1.15f, c.y - nr * 0.5f), nr * 0.95f, (cw_color){ 0 });
    }
    if (!cue_set && r == R_PENDING) {
      cue_set = true;
      g_cue_y[p] = y * 1080.0f / cv.y, g_cue_kind[p] = bell ? 2 : 1;
      if (n->flags & CN_HOLD) g_cue_hold[p] = note_y(&L, end_dt, lead) * 1080.0f / cv.y;
    }
  }
  if (s->holding >= 0) {
    const cn_note *n = cn_note_of(g, p, s->holding);
    g_cue_kind[p] = 3, g_cue_hold[p] = note_y(&L, (float)n->t + (float)n->len - ms, lead) * 1080.0f / cv.y;
  }
  /* the word for the last sung note: pops in, holds, shrinks away (beside the lantern, under the lane) */
  word *w = &W[p];
  if (w->t < 0.75f) {
    float t = w->t, sc = t < 0.12f ? 0.6f + 0.5f * smooth01(t / 0.12f) : t > 0.6f ? 1.1f - 0.5f * smooth01((t - 0.6f) / 0.15f) : 1.1f - 0.1f * smooth01((t - 0.12f) / 0.1f);
    static const char *const WT[3] = { "Great!", "Good", "Together!" };
    static const uint32_t WC[3] = { 0xFFE27A, 0xBFE6FF, 0xFFD24A };
    if (contrast_control()) { /* the contrast gate's control: dark words with no outline over the night */
      cw_text_style st = { .size = S * 1.15f * sc, .color = hexc(0x1A2A5A, 1) };
      cw_text_metrics m = cw_font_measure(F, WT[w->kind], &st);
      cw_r2d_text(F, WT[w->kind], cw_v2(L.ring.x - m.width * 0.5f, L.ring.y + L.r * 1.45f), &st);
      aud_text(WT[w->kind], L.ring.x - m.width * 0.5f, L.ring.y + L.r * 1.45f, m.width, st.size * 1.25f, st.color, (cw_color){ 0 }, 0, st.size);
    } else text(WT[w->kind], L.ring.x, L.ring.y + L.r * 1.45f, S * 1.15f * sc, hexc(WC[w->kind], 1), CW_ALIGN_CENTER);
  }
}

static void draw_houses_bar(const cn_game *g, cw_vec2 cv, float S) {
  float iw = S * 2.3f, gap = S * 1.6f, total = CN_HOUSES * iw + (CN_HOUSES - 1) * gap;
  float x0 = cv.x * 0.5f - total * 0.5f, y = S * 1.7f;
  cw_r2d_round_rect((cw_rect){ x0 - S * 1.0f, y - S * 1.35f, total + S * 2.0f, S * 3.05f }, S * 0.8f, 12, cw_rgba(0.04f, 0.05f, 0.18f, 0.62f));
  float swell = 0;
  for (int h = 0; h < CN_HOUSES; h++) {
    float cx = x0 + h * (iw + gap) + iw * 0.5f;
    house_pop[h] = fmaxf(0, house_pop[h] - TICK * 1.6f);
    float pop = smooth01(house_pop[h]);
    swell = fmaxf(swell, pop);
    house_icon(cw_v2(cx - S * 0.55f, y), S * 1.6f * (1 + 0.15f * pop), g->warmth[h] > 0.05f, g->door[h], h == g->house_now);
    for (int k = 0; k < 3; k++) {
      cw_vec2 sc = cw_v2(cx + S * 0.75f, y - S * 0.75f + k * S * 0.72f);
      bool got = g->stars[h] > k;
      star_shape(sc, S * 0.36f, 0, got ? cw_rgba(1, 0.84f, 0.3f, 1) : cw_rgba(0.3f, 0.33f, 0.5f, 0.9f));
    }
  }
  flash_feed(&fm_house, swell * 0.6f);
}

static void draw_sing(cw_vec2 cv) {
  const cn_game *g = &GS.game;
  if (!g->song) return;
  float S = cv.y * 0.032f, ms = GS.ms;
  int walking = 0;
  world_choir_x(g, ms, &walking);
  ring_shown = flash_feed(&fm_ring, ring_max / NP);
  ring_max = 0;
  for (int p = 0; p < NP; p++) {
    W[p].t += TICK;
    if (!walking) draw_lane(p, cv, g, ms, S);
  }
  if (!GS.attract) draw_houses_bar(g, cv, S);
  /* the count-in: the carol's name, then a dot a beat over the choir (no reading needed: the dots are the beats) */
  float beat = 60000.0f / (float)g->song->bpm, first = (float)g->song->house[0][0];
  if (!GS.attract && ms < first && ms > -2500) {
    float lead = LEAD_BEATS * beat;
    float a = smooth01((first - lead - ms) / 400), ad = smooth01((first - ms) / 250); /* the name goes as the notes come */
    int beats = (int)lroundf(first / beat), now = (int)floorf(ms / beat);
    float pw = fmaxf(S * 11.5f, (float)beats * S * 1.15f + S * 2), cy = cv.y * 0.2f;
    cw_r2d_round_rect((cw_rect){ cv.x * 0.5f - pw * 0.5f, cy - S * 0.5f, pw, S * 4.4f }, S * 1.2f, 12, cw_rgba(0.04f, 0.05f, 0.2f, 0.8f * a));
    text(g->song->title, cv.x * 0.5f, cy, S * 1.45f, cw_rgba(1, 0.9f, 0.55f, a), CW_ALIGN_CENTER);
    for (int k = 0; k < beats; k++) {
      cw_vec2 c = cw_v2(cv.x * 0.5f + ((float)k - (beats - 1) * 0.5f) * S * 0.95f, cy + S * 2.9f);
      bool lit = k <= now && ms >= 0;
      cw_r2d_circle(c, S * 0.5f, 20, cw_rgba(0.04f, 0.05f, 0.2f, 0.7f * ad));
      cw_r2d_circle(c, S * (lit ? 0.4f : 0.28f), 20, lit ? cw_rgba(1, 0.85f, 0.4f, ad) : cw_rgba(0.6f, 0.65f, 0.85f, 0.8f * ad));
    }
  }
  /* what to press, for a person, all through the first house (unless Settings, Show controls is off): at the foot of the screen between the carolers, under
   * no lane */
  if (!GS.attract && ms < (float)g->song->house[0][1]) {
    bool any_person = false;
    for (int p = 0; p < NP; p++) any_person = any_person || !g->s[p].cpu;
    if (any_person && cw_shell_prompts_shown()) prompt_pill("{sing} sing on the stars!", -1, cv.x * 0.5f, cv.y - S * 2.1f, S * 1.05f, 1);
  }
  /* between houses: the next house's number of stars to light shows in the bar; a note over the walk */
  if (walking && !GS.attract) {
    int h = g->house_now < CN_HOUSES ? g->house_now : CN_HOUSES - 1;
    char t[32];
    snprintf(t, sizeof t, "House %d", h + 1);
    text(t, cv.x * 0.5f, cv.y * 0.22f, S * 1.6f, cw_rgba(1, 0.92f, 0.6f, 1), CW_ALIGN_CENTER);
  }
}

static void draw_pick(cw_vec2 cv) {
  float S = cv.y * 0.032f;
  text("Pick a carol", cv.x * 0.5f, cv.y * 0.1f, S * 2.0f, cw_rgba(1, 0.9f, 0.55f, 1), CW_ALIGN_CENTER);
  extern int g_best_stars[CN_SONGS];
  float cw_ = cv.x * 0.19f, ch = cv.y * 0.42f, gap = cv.x * 0.02f, x0 = cv.x * 0.5f - (CN_SONGS * cw_ + (CN_SONGS - 1) * gap) * 0.5f;
  for (int i = 0; i < CN_SONGS; i++) {
    int song = song_order(i);
    bool on = GS.pick == i;
    float x = x0 + i * (cw_ + gap), y = cv.y * 0.27f - (on ? S * 0.5f : 0);
    cw_r2d_round_rect((cw_rect){ x, y, cw_, ch }, S * 0.9f, 12, on ? cw_rgba(0.12f, 0.1f, 0.32f, 0.94f) : cw_rgba(0.05f, 0.06f, 0.2f, 0.82f));
    if (on) cw_r2d_round_rect_lines((cw_rect){ x - S * 0.15f, y - S * 0.15f, cw_ + S * 0.3f, ch + S * 0.3f }, S * 1.0f, S * 0.22f, 12, cw_rgba(1, 0.84f, 0.36f, 1));
    /* the carol's picture: its first house, lit or dark, and a lantern per level of busy-ness */
    static const uint32_t WALL[CN_SONGS] = { 0x2F8F9D, 0xE07A5F, 0xB3443A, 0xEFE3C8 };
    icon_wall = WALL[song];
    house_icon(cw_v2(x + cw_ * 0.5f, y + ch * 0.3f), S * 3.2f, 1, g_best_stars[song] >= 9, false);
    icon_wall = 0;
    /* how busy the carol is: a music note for each step, one to four */
    for (int k = 0; k <= i; k++) {
      cw_vec2 n = cw_v2(x + cw_ * 0.5f + ((float)k - i * 0.5f) * S * 1.0f, y + ch * 0.55f);
      cw_r2d_circle(cw_v2(n.x - S * 0.12f, n.y + S * 0.2f), S * 0.24f, 14, cw_rgba(0.75f, 0.88f, 1, 1));
      cw_r2d_line(cw_v2(n.x + S * 0.1f, n.y + S * 0.2f), cw_v2(n.x + S * 0.1f, n.y - S * 0.45f), S * 0.09f, cw_rgba(0.75f, 0.88f, 1, 1));
      cw_r2d_line(cw_v2(n.x + S * 0.1f, n.y - S * 0.45f), cw_v2(n.x + S * 0.38f, n.y - S * 0.25f), S * 0.09f, cw_rgba(0.75f, 0.88f, 1, 1));
    }
    /* the title, in two lines when long */
    const char *t = CN_SONG[song].title;
    char a[40], b[40];
    snprintf(a, sizeof a, "%s", t), b[0] = 0;
    if (strlen(t) > 14) {
      const char *sp = strchr(t + 8, ' ');
      if (sp) { snprintf(a, sizeof a, "%.*s", (int)(sp - t), t); snprintf(b, sizeof b, "%s", sp + 1); }
    }
    text(a, x + cw_ * 0.5f, y + ch * 0.63f, S * 0.95f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
    if (b[0]) text(b, x + cw_ * 0.5f, y + ch * 0.63f + S * 1.25f, S * 0.95f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
    /* the stars won (of nine) */
    for (int k = 0; k < 9; k++) {
      cw_vec2 c = cw_v2(x + cw_ * 0.5f + ((float)(k % 9) - 4) * S * 0.62f, y + ch * 0.9f);
      star_shape(c, S * 0.27f, 0, g_best_stars[song] > k ? cw_rgba(1, 0.84f, 0.3f, 1) : cw_rgba(0.3f, 0.33f, 0.5f, 1));
    }
  }
  prompt_pill("{ui_left|ui_right} choose     {ui_accept} sing!", -1, cv.x * 0.5f, cv.y * 0.8f, S * 1.1f, 1);
}

/* the results: the carol's name and its three houses' stars along the top, each caroler's name and award on a tag over
 * their head while they cheer, what to press at the foot */
static void draw_results(cw_vec2 cv) {
  const cn_game *g = &GS.game;
  float S = cv.y * 0.032f, t = (float)GS.results_t / 60.0f, a = 1; /* (everything pops in at full strength: a half-faded word is a word that cannot be read) */
  if (t < 1.2f) return;
  float pw = cv.x * 0.5f, ph = S * 7.4f, px = cv.x * 0.5f - pw * 0.5f, py = S * 0.8f;
  cw_r2d_round_rect((cw_rect){ px, py, pw, ph }, S * 1.2f, 14, cw_rgba(0.04f, 0.05f, 0.18f, 0.82f * a));
  text(g->song->title, cv.x * 0.5f, py + S * 0.5f, S * 1.45f, cw_rgba(1, 0.9f, 0.55f, a), CW_ALIGN_CENTER);
  for (int h = 0; h < CN_HOUSES; h++) {
    float cx = cv.x * 0.5f + (h - 1) * pw * 0.3f, cy = py + S * 3.6f;
    house_icon(cw_v2(cx, cy), S * 1.9f, g->warmth[h] > 0.05f, g->door[h], false);
    for (int k = 0; k < 3; k++) {
      float st = smooth01((t - 1.7f - h * 0.45f - k * 0.15f) / 0.25f);
      if (st <= 0) continue;
      bool got = g->stars[h] > k;
      star_shape(cw_v2(cx + (k - 1) * S * 1.15f, cy + S * 2.4f), S * 0.5f * (0.6f + 0.4f * st), 0, got ? cw_rgba(1, 0.84f, 0.3f, a) : cw_rgba(0.3f, 0.33f, 0.5f, a));
    }
  }
  for (int p = 0; p < NP; p++) {
    float st = smooth01((t - 3.0f - p * 0.2f) / 0.3f);
    if (st <= 0) continue;
    S = cv.y * 0.032f * (0.7f + 0.3f * st); /* the tag pops in from smaller */
    cw_vec2 hp;
    if (!world_project(choir_head(p), &hp, NULL)) continue;
    const cn_singer *s = &g->s[p];
    const char *aw = AWARD_NAME[GS.award[p]];
    cw_text_style ts = { .size = S * 0.8f };
    float w = fmaxf(cw_font_measure(F, aw, &ts).width, S * 4) + S * 1.4f, ty = hp.y - S * (p % 2 ? 5.4f : 9.4f);
    cw_r2d_round_rect((cw_rect){ hp.x - w * 0.5f, ty - S * 0.3f, w, S * 3.6f }, S * 0.7f, 12, cw_rgba(0.04f, 0.05f, 0.18f, 0.86f * a));
    cw_r2d_round_rect((cw_rect){ hp.x - w * 0.5f, ty - S * 0.3f, w, S * 0.22f }, S * 0.1f, 4, hexc(CAROLER[p].color, a));
    text(CAROLER[p].name, hp.x, ty, S * 0.95f, lighter(CAROLER[p].color, 0.4f, a), CW_ALIGN_CENTER);
    text(aw, hp.x, ty + S * 1.2f, S * 0.8f, cw_rgba(1, 0.92f, 0.6f, a), CW_ALIGN_CENTER);
    char line[16];
    snprintf(line, sizeof line, "%d", s->great + s->good);
    star_shape(cw_v2(hp.x - S * 0.55f, ty + S * 2.62f), S * 0.34f, 0, lighter(CAROLER[p].color, 0.3f, a));
    text(line, hp.x - S * 0.05f, ty + S * 2.15f, S * 0.8f, cw_rgba(1, 1, 1, a), CW_ALIGN_LEFT);
  }
  S = cv.y * 0.032f;
  if (t > 4.2f) prompt_pill("{ui_accept} next", -1, cv.x * 0.5f, cv.y - S * 2.1f, S * 1.05f, a);
}

void hud_draw(void) {
  aud_begin();
  cw_r2d_begin(NULL);
  cw_vec2 cv = cw_r2d_canvas_size();
  extern int g_art;
  if (cw_shell_hud_shown() && !g_art) {
    if (GS.ph == PH_SING) draw_sing(cv);
    else if (GS.ph == PH_PICK) draw_pick(cv);
    else if (GS.ph == PH_RESULTS) draw_results(cv);
  }
  cw_r2d_end();
  aud_end();
}

void hud_draw_page(int index, cw_vec2 cv) {
  float S = cv.y * 0.032f;
  if (index == 0) {
    text("How to play", cv.x * 0.5f, cv.y * 0.1f, S * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Sing carols from house to house with your lantern!",
      "Stars float down to your lantern: {sing} sing when one reaches the ring.",
      "A star with a tail: hold {sing} until the tail ends.",
      "A bell: {ring} ring it.",
      "A gold ring: everyone sings together!",
      "Sing well to light up the house: windows, lights, three stars.",
      "Sing the last chord together and the door opens!",
    };
    for (int k = 0; k < 7; k++) cw_prompt_text(F, L[k], -1, cw_v2(cv.x * 0.5f, cv.y * (0.24f + k * 0.085f)), S * 1.05f, (cw_color){ 0 }, CW_ALIGN_CENTER);
  } else {
    text("Credits", cv.x * 0.5f, cv.y * 0.1f, S * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Made with cartwheel-engine.",
      "Carols (public domain): Jingle Bells, Deck the Halls,",
      "Joy to the World, We Wish You a Merry Christmas.",
      "Arranged and sung by code made for these games.",
      "Kids, houses, lanterns and sounds made in code.",
      "Font: Fredoka (SIL Open Font License).",
    };
    for (int k = 0; k < 6; k++) text(L[k], cv.x * 0.5f, cv.y * (0.24f + k * 0.085f), S * 1.0f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
}
