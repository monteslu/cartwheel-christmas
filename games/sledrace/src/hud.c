/* The screens drawn over play: the hill picker, the line-up, each person's race HUD (place, presents, where everyone
 * is on the hill, the countdown, the trick prompts in the air, a word for each good moment), the results, and the
 * title pages (how to play, credits). Text names actions, the engine's prompts draw each player's buttons. Every
 * flash swells and fades (the flash meters in flash.c measure what is drawn). */
#include "game.h"

extern float g_cue_arrow[MAX_PLAYERS], g_cue_trick[MAX_PLAYERS];
static cw_font F, FT; /* Fredoka Bold (HUD, prompts), Titan One (the place, the countdown, the words that pop up) */
static flash_meter fm_count, fm_toast, fm_boost, fm_speed;
typedef struct { char text[40]; uint32_t color; int t; } toast;
/* a word pops in (TOAST_IN frames, from half its size, overshooting a little), stays solid, and pops out (TOAST_OUT
 * frames, a small swell, then shrinking to half its size and gone): never see-through, never a ghost of itself mid-fade,
 * never so small its letters cannot be read */
#define TOAST_LEN 100
#define TOAST_IN 12
#define TOAST_OUT 9
static toast TO[MAX_PLAYERS];
static cw_texture hill_img[HILLS + 1];

/* The HUD in three calls under the loading screen: hud_init_fonts, then hud_glyphs_step until it is done (the two
 * fonts' printable glyphs, a glyph at a time in the order one go bakes them: the same atlas), then hud_init_rest. */
void hud_init_fonts(void) {
  const cw_font_desc fd = { .mode = CW_FONT_SDF, .sdf_padding = 10 };
  F = cw_font_load("fonts/Fredoka-Bold.ttf", &fd);
  FT = cw_font_load("fonts/TitanOne-Regular.ttf", &fd);
  if (!F.id || !FT.id) CW_FATAL("sledrace: a font did not load");
  cw_prompt_set_font(F);
}
bool hud_glyphs_step(double budget_ms, int *done, int *total) {
  CW_PROFILE_SCOPE("sled.hud_glyphs");
  enum { FIRST = 32, LAST = 126, PER = LAST - FIRST + 1, ALL = 2 * PER };
  static int next;
  uint64_t t0 = cw_profile_now_ns();
  while (next < ALL) {
    int c = FIRST + next % PER;
    cw_font_preload_range(next < PER ? F : FT, c, c);
    next++;
    if ((double)(cw_profile_now_ns() - t0) / 1e6 >= budget_ms) break;
  }
  if (done) *done = next;
  if (total) *total = ALL;
  return next >= ALL;
}
void hud_init_rest(void) {
  flash_init(&fm_count, "countdown");
  flash_init(&fm_toast, "toast");
  flash_init(&fm_boost, "boost");
  flash_init(&fm_speed, "speed");
  static const char *const IMG[HILLS + 1] = { "textures/hill_0.jpg", "textures/hill_1.jpg", "textures/hill_2.jpg", "textures/hill_cup.jpg" };
  for (int i = 0; i <= HILLS; i++) {
    hill_img[i] = cw_texture_load(IMG[i], NULL);
  }
}

void hud_toast(int racer, const char *text, uint32_t color) {
  if (racer < 0 || racer >= MAX_PLAYERS) return;
  toast *t = &TO[racer];
  bool showing = t->text[0] && t->t < TOAST_LEN;
  snprintf(t->text, sizeof t->text, "%s", text);
  t->color = color;
  /* a word on screen at full size takes the new text where it stands (a run of presents never pulses the words); one
   * already shrinking away gives way to a fresh pop */
  if (!showing) t->t = 0;
  else if (t->t >= TOAST_IN) t->t = t->t < TOAST_LEN - TOAST_OUT ? TOAST_IN : 0;
}

/* the text audit (tests/sledrace-contrast.mjs): with SLED_CONTRAST_AUDIT=1, every text this file draws is noted in the
 * debug field sled.contrast (JSON, rewritten each frame): its box as a share of the canvas, its colour, its outline (and
 * the outline's width as a share of the size), its size at 1080 lines and its words. The frame's pixels say what it sits
 * on. Off (the default) it costs a flag test a text. */
#define AUD_BYTES 16384
static char aud[AUD_BYTES], aud_next[AUD_BYTES];
static int aud_len, aud_on = -1, aud_n;
static void aud_begin(void) {
  if (aud_on < 0) { const char *e = cw_test_env("SLED_CONTRAST_AUDIT"); aud_on = e && atoi(e) ? 1 : 0; if (aud_on) cw_debug_bytes("sled.contrast", aud, AUD_BYTES); }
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
/* text with a thick dark outline and a soft drop shadow, so it reads over bright snow from across a room */
static void textf(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.13f, .outline_color = { 0.04f, 0.07f, 0.2f, 0.95f * c.a * c.a } }; /* the outline fades ahead of the text, so a fading word thins out instead of going muddy */
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  cw_text_style sh = st;
  sh.color = (cw_color){ 0.02f, 0.04f, 0.14f, 0.45f * c.a * c.a * c.a }, sh.outline_color = sh.color;
  cw_r2d_text(f, s, cw_v2(x + ox + size * 0.05f, y + size * 0.08f), &sh);
  cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
  aud_text(s, x + ox, y, m.width, size * 1.25f, c, st.outline_color, 0.13f, size);
}
/* plain text with no outline and no shadow: dark ink on a light pill (an outline would fill the strokes in) */
static void text_plainf(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
  aud_text(s, x + ox, y, m.width, size * 1.25f, c, (cw_color){ 0, 0, 0, 0 }, 0, size);
}
static void text_plain(const char *s, float x, float y, float size, cw_color c, cw_text_align al) { text_plainf(F, s, x, y, size, c, al); }
/* a kid's colour lifted toward white, so a name in it reads on the dark name tags */
static cw_color light_of(uint32_t h, float a) {
  cw_color c = hexc(h, a);
  return (cw_color){ c.r + (1 - c.r) * 0.45f, c.g + (1 - c.g) * 0.45f, c.b + (1 - c.b) * 0.45f, a };
}
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) { textf(F, s, x, y, size, c, al); }
/* a prompt line (words and the engine's glyphs, drawn in the engine's white with its outline), noted for the audit */
static void prompt_at(const char *s, int player, cw_vec2 p, float size) {
  cw_prompt_text(F, s, player, p, size, (cw_color){ 0 }, CW_ALIGN_CENTER);
  cw_vec2 sz = cw_prompt_text_size(F, s, player, size);
  aud_text(s, p.x - sz.x * 0.5f, p.y, sz.x, sz.y, (cw_color){ 1, 1, 1, 1 }, (cw_color){ 0, 0, 0, 0 }, 0, size);
}
/* a prompt line (words and the engine's button glyphs) on a rounded backing, centred at x */
static void prompt_pill(const char *s, int player, float x, float y, float size, float a) {
  cw_vec2 sz = cw_prompt_text_size(F, s, player, size);
  cw_r2d_round_rect((cw_rect){ x - sz.x * 0.5f - size * 0.6f, y - size * 0.25f, sz.x + size * 1.2f, sz.y + size * 0.5f }, (sz.y + size * 0.5f) * 0.5f, 12, cw_rgba(0.05f, 0.09f, 0.26f, 0.62f * a));
  cw_prompt_text(F, s, player, cw_v2(x, y), size, (cw_color){ 0 }, CW_ALIGN_CENTER);
  if (a > 0.3f) aud_text(s, x - sz.x * 0.5f, y, sz.x, sz.y, (cw_color){ 1, 1, 1, 1 }, (cw_color){ 0, 0, 0, 0 }, 0, size);
}
static float smooth01(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static const char *ord(int p) { static const char *const O[] = { "", "1st", "2nd", "3rd", "4th", "5th", "6th" }; return O[p < 1 || p > 6 ? 0 : p]; }

/* a present icon: a box and its ribbon */
static void gift(float x, float y, float s, uint32_t col) {
  cw_r2d_round_rect((cw_rect){ x - s * 0.5f, y - s * 0.35f, s, s * 0.8f }, s * 0.08f, 4, hexc(col, 1));
  cw_r2d_rect((cw_rect){ x - s * 0.08f, y - s * 0.35f, s * 0.16f, s * 0.8f }, hexc(0xfff2c0, 1));
  cw_r2d_rect((cw_rect){ x - s * 0.5f, y - s * 0.02f, s, s * 0.14f }, hexc(0xfff2c0, 1));
  cw_r2d_circle(cw_v2(x - s * 0.16f, y - s * 0.45f), s * 0.14f, 10, hexc(0xfff2c0, 1));
  cw_r2d_circle(cw_v2(x + s * 0.16f, y - s * 0.45f), s * 0.14f, 10, hexc(0xfff2c0, 1));
}

/* a chequered flag on a pole, its foot at (x, y) */
static void flag(float x, float y, float s) {
  cw_r2d_line(cw_v2(x, y), cw_v2(x, y - s), s * 0.08f, hexc(0x303848, 1));
  for (int k = 0; k < 8; k++) cw_r2d_rect((cw_rect){ x + (float)(k % 4) * s * 0.16f, y - s + (float)(k / 4) * s * 0.16f, s * 0.16f, s * 0.16f }, (k + k / 4) % 2 ? hexc(0x101010, 1) : hexc(0xffffff, 1));
}

/* where everyone is on the hill: a snowy strip with a dot per racer, mine bigger and ringed */
static void course_strip(const sim_race *R, int me, cw_rect r, float size) {
  float x0 = fmaxf(r.x + r.w * 0.24f, r.x + size * 7.2f), x1 = fminf(r.x + r.w * 0.74f, r.x + r.w - size * 6.0f), y = r.y + size * 1.1f; /* clear of the place and the presents */
  cw_r2d_round_rect((cw_rect){ x0 - size * 0.6f, y - size * 0.6f, x1 - x0 + size * 1.5f, size * 1.2f }, size * 0.6f, 10, cw_rgba(0.05f, 0.09f, 0.26f, 0.6f));
  cw_r2d_line(cw_v2(x0, y), cw_v2(x1, y), size * 0.26f, cw_rgba(1, 1, 1, 0.9f));
  /* the finish flag */
  for (int k = 0; k < 4; k++) cw_r2d_rect((cw_rect){ x1 + (k % 2) * size * 0.18f, y - size * 0.32f + (k / 2) * size * 0.18f, size * 0.18f, size * 0.18f }, k % 3 ? cw_rgba(0.1f, 0.1f, 0.1f, 1) : cw_rgba(1, 1, 1, 1));
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < RACERS; i++) {
      if ((i == me) != (pass == 1)) continue;
      float t = R->r[i].finished ? 1 : fmaxf(0, fminf(1, R->r[i].s / R->hill->len));
      float px = x0 + (x1 - x0) * t, rad = i == me ? size * 0.5f : size * 0.3f;
      cw_r2d_circle(cw_v2(px, y), rad + size * (i == me ? 0.12f : 0.06f), 20, i == me ? cw_rgba(1, 1, 1, 1) : cw_rgba(0.05f, 0.09f, 0.26f, 0.9f));
      cw_r2d_circle(cw_v2(px, y), rad, 16, hexc(KIDS[R->r[i].kid].color, 1));
    }
}

/* speed lines: thin streaks drawn in from the view's edges, swelling in with speed and a boost and easing out (the
 * flash meter "speed" measures their strength each frame) */

static float speed_k[MAX_PLAYERS];
static void speed_lines(int i, const sim_racer *r) {
  cw_rect rc = cw_shell_player_rect(i);
  float want = smooth01((r->v - 17.0f) / 8.0f) * 0.6f + (r->boost_t > 0 || r->start_boost_t > 0 ? 0.4f : 0);
  if (r->air || r->finished) want *= 0.3f;
  speed_k[i] += (want - speed_k[i]) * 0.035f;
  float k = i == 0 ? flash_feed(&fm_speed, speed_k[i]) : speed_k[i];
  if (k < 0.02f) return;
  float cx = rc.x + rc.w * 0.5f, cy = rc.y + rc.h * 0.45f, R0 = fminf(rc.w, rc.h) * 0.42f;
  static float ph[MAX_PLAYERS];
  ph[i] += 0.07f + r->v * 0.004f;
  cw_r2d_push_clip(rc);
  for (int n = 0; n < 28; n++) {
    float a = (float)n * 0.2244f + 0.37f * (float)(n % 3), u = fmodf(ph[i] + (float)n * 0.137f, 1.0f);
    float r0 = R0 * (1.05f + u * 0.9f), r1 = r0 + R0 * (0.25f + 0.2f * u);
    float al = k * 0.35f * cw_sin(u * 3.14159f);
    cw_vec2 p0 = cw_v2(cx + cw_cos(a) * r0 * (rc.w / rc.h > 1 ? 1.6f : 1.0f), cy + cw_sin(a) * r0);
    cw_vec2 p1 = cw_v2(cx + cw_cos(a) * r1 * (rc.w / rc.h > 1 ? 1.6f : 1.0f), cy + cw_sin(a) * r1);
    cw_r2d_line(p0, p1, 2.5f + 2.0f * k, cw_rgba(1, 1, 1, al));
  }
  cw_r2d_pop_clip();
}

static void race_hud(int i, float size) {
  const sim_race *R = &GS.race;
  const sim_racer *r = &R->r[i];
  cw_rect rc = cw_shell_player_rect(i);
  uint32_t col = KIDS[r->kid].color;
  bool small = GS.players > 1;
  speed_lines(i, r);
  float S = small ? size * 1.0f : size * 1.15f;
  /* the place: big, in the kid's colour */
  char s[48];
  int place = r->finished ? r->place : sim_place_of(R, i);
  float px = rc.x + S * 0.5f, py = rc.y + S * 0.4f;
  cw_r2d_round_rect((cw_rect){ px, py, S * 5.0f, S * 2.7f }, S * 0.8f, 12, cw_rgba(0.05f, 0.09f, 0.26f, 0.62f));
  if (place <= 3) { /* a medal for the top three */
    static const uint32_t MEDAL[3] = { 0xffc830, 0xd8e0ea, 0xe08a48 };
    cw_r2d_circle(cw_v2(px + S * 1.05f, py + S * 1.35f), S * 0.78f, 24, cw_rgba(1, 1, 1, 1));
    cw_r2d_circle(cw_v2(px + S * 1.05f, py + S * 1.35f), S * 0.66f, 24, hexc(MEDAL[place - 1], 1));
    snprintf(s, sizeof s, "%d", place);
    text_plainf(FT, s, px + S * 1.05f, py + S * 0.8f, S * 1.0f, cw_rgba(0.16f, 0.08f, 0.01f, 1), CW_ALIGN_CENTER); /* dark ink on the medal, no outline */
  }
  textf(FT, ord(place), px + S * (place <= 3 ? 2.0f : 0.5f), py + S * 0.15f, S * 2.1f, hexc(col, 1), CW_ALIGN_LEFT);
  /* presents */
  float gx = rc.x + rc.w - S * 4.0f, gy = rc.y + S * 1.6f;
  cw_r2d_round_rect((cw_rect){ gx - S * 1.1f, gy - S * 1.2f, S * 4.6f, S * 2.5f }, S * 0.8f, 12, cw_rgba(0.05f, 0.09f, 0.26f, 0.62f));
  gift(gx + S * 0.1f, gy + S * 0.05f, S * 1.4f, 0xe33b2e);
  snprintf(s, sizeof s, "%d", r->presents);
  textf(FT, s, gx + S * 1.2f, gy - S * 1.05f, S * 1.9f, cw_rgba(1, 1, 1, 1), CW_ALIGN_LEFT);
  course_strip(R, i, (cw_rect){ rc.x, rc.y + S * 0.6f, rc.w, S * 2 }, S);
  /* the countdown: each number swells in and fades (never a flash) */
  if (R->state == RACE_COUNT || (R->state == RACE_GO && R->time < 1.2f)) {
    int tk = R->state == RACE_COUNT ? R->ticks : COUNT_TICKS + (int)(R->time * 60);
    int beat = (tk - 30) / 60; /* 3 2 1 at 30, 90, 150; GO at 210 */
    float u = (float)((tk - 30) % 60) / 60.0f;
    if (tk >= 30) {
      const char *w = beat >= 3 ? "GO!" : beat == 2 ? "1" : beat == 1 ? "2" : "3";
      /* the numbers keep their strength and grow in (a pulse of size, not of light); GO stays solid, swells a little and
       * pops away (shrinking to half and gone, never a see-through ghost of itself) */
      float ug = (float)(tk - 210) / 60.0f;
      if (beat >= 3) u = fminf(ug, 1.0f);
      float a = beat >= 3 ? (ug < 0.78f ? 1.0f : 0.0f) : 1.0f;
      float out = beat >= 3 ? (ug < 0.5f ? 1.0f : ug < 0.6f ? 1 + 0.12f * (ug - 0.5f) / 0.1f : 1.12f - 0.62f * smooth01((ug - 0.6f) / 0.18f)) : 1.0f;
      /* (each view draws the same; the meter watches the first, and with its control on draws its strobe) */
      if (beat >= 3) {
        float v = out * a;
        if (i == 0) v = flash_feed(&fm_count, v);
        a = v > 0.02f ? 1.0f : 0.0f, out = v;
      } else if (i == 0) a = flash_feed(&fm_count, a);
      float sz = S * (3.5f + 1.2f * smooth01(u * 3)) * (beat >= 3 ? 1.2f * out : 1);
      if (a <= 0) sz = 0;
      if (sz > 0) textf(FT, w, rc.x + rc.w * 0.5f, rc.y + rc.h * 0.3f - sz * 0.5f, sz, beat >= 3 ? cw_rgba(0.4f, 1, 0.5f, a) : cw_rgba(1, 0.95f, 0.6f, a), CW_ALIGN_CENTER);
    }
    if (R->state == RACE_COUNT)
      prompt_pill(small ? "on GO: {tuck} push!" : "on GO press {tuck} to push off!", i, rc.x + rc.w * 0.5f, rc.y + rc.h * 0.52f, S * 1.25f, 1);
  }
  /* in the air: the tricks */
  if (r->air && r->air_peak > 0.5f && !r->finished && cw_shell_prompts_shown())
    prompt_pill(small ? "{spin} spin {flip} flip" : "{spin} spin   {flip} flip   {grab} grab", i, rc.x + rc.w * 0.5f, rc.y + rc.h * 0.8f, S * 1.3f, 1);
  /* the controls for the first seconds */
  if (R->state == RACE_GO && R->time > 1.0f && R->time < 9.0f && !r->air && cw_shell_prompts_shown())
    prompt_pill(small ? "{steer_left|steer_right} steer  {tuck} faster" : "{steer_left|steer_right} steer      {tuck} hold to go faster", i, rc.x + rc.w * 0.5f, rc.y + rc.h - S * 2.4f, S * 1.25f,
                smooth01((R->time - 1.0f) * 2) * (1 - smooth01((R->time - 8.0f) * 1.5f)));
  /* the words of the ride sit in a band just under the top bar, above the hill ahead, so they never cover where the
   * rider is going: a ramp's sign on one row, a word for the moment on the row under it */
  const float band = rc.y + S * 3.5f;
  /* a ramp ahead: a sign (a word for the moment then pops up under it, not over it) */
  bool sign = false;
  for (int k = 0; k < R->hill->ramps; k++) {
    float ds = R->hill->ramp[k].s - r->s;
    if (ds > 10 && ds < 60 && !r->air && R->state == RACE_GO && R->time < 70) {
      /* a jump sign on one row: a ramp, the word, and what to press in the air; it pops up and away by its size (from its
       * middle), solid while it shows */
      float k = smooth01((60 - ds) / 8) * smooth01((ds - 10) / 6), cx = rc.x + rc.w * 0.5f;
      if (k < 0.03f) break;
      float a = 1, S0 = S, q = 0.5f + 0.5f * k;
      S *= q;
      const char *hint = "in the air: {spin}";
      cw_text_style js = { .size = S * 2.0f };
      float jw = cw_font_measure(FT, "Jump!", &js).width, ph = S * 1.2f;
      bool hinted = cw_shell_prompts_shown(); /* (Settings, Show controls off: the ramp and the word alone) */
      cw_vec2 pz = cw_prompt_text_size(F, hint, i, ph);
      float gap = S * 0.9f, iw = S * 1.9f, row = iw + jw + (hinted ? gap + pz.x + ph * 1.2f : 0), x0 = cx - row * 0.5f;
      float y = band + S0 * 1.3f * (1 - q); /* the row's top, kept centred on its line as it grows */
      cw_vec2 tri[3] = { cw_v2(x0, y + S * 2.0f), cw_v2(x0 + S * 1.6f, y + S * 2.0f), cw_v2(x0 + S * 1.6f, y + S * 1.1f) };
      cw_r2d_polyline(tri, 3, S * 0.3f, true, cw_rgba(0.05f, 0.09f, 0.26f, 0.8f * a));
      cw_r2d_polyline(tri, 3, S * 0.16f, true, cw_rgba(0.5f, 0.8f, 1, a));
      textf(FT, "Jump!", x0 + iw, y, S * 2.0f, cw_rgba(1, 0.86f, 0.3f, a), CW_ALIGN_LEFT);
      if (hinted) prompt_pill(hint, i, x0 + iw + jw + gap + ph * 0.6f + pz.x * 0.5f, y + S * 1.25f - pz.y * 0.5f, ph, a);
      S = S0;
      sign = true;
      break;
    }
  }
  /* the word for the moment */
  toast *t = &TO[i];
  /* a word that comes while GO is still up waits for it to pop away, then pops in where the others do */
  if (t->text[0] && t->t < TOAST_IN && R->state == RACE_GO && R->time < 0.8f) t->t = -1;
  if (t->text[0] && t->t >= 0 && t->t < TOAST_LEN) {
    float u = (float)t->t / (float)TOAST_LEN, pop;
    if (t->t < TOAST_IN) { /* in: an ease out with a little overshoot */
      float q = (float)t->t / (float)TOAST_IN - 1;
      pop = 0.5f + 0.5f * (1 + 2.7f * q * q * q + 1.7f * q * q);
    } else if (t->t >= TOAST_LEN - TOAST_OUT) { /* out: a small swell, then gone */
      float q = (float)(t->t - (TOAST_LEN - TOAST_OUT)) / (float)TOAST_OUT;
      pop = q < 0.3f ? 1 + 0.12f * q / 0.3f : 1.12f - 0.62f * smooth01((q - 0.3f) / 0.6f);
      if (q >= 0.9f) pop = 0; /* gone */
    } else pop = 1;
    if (i == 0) pop = flash_feed(&fm_toast, pop);
    float a = pop > 0.02f ? 1.0f : 0.0f; /* solid while it is there */
    if (a > 0) {
    float sz = S * 2.3f * pop, cx = rc.x + rc.w * 0.5f, y = (sign ? band + S * 3.0f : band) - u * S * 0.6f + S * 2.3f * (1 - pop) * 0.5f;
    cw_text_style ms = { .size = sz };
    float tw = cw_font_measure(FT, t->text, &ms).width;
    if (!strcmp(t->text, "Present!")) gift(cx - tw * 0.5f - sz * 0.6f, y + sz * 0.62f, sz * 0.9f, 0xe33b2e);
    else if (!strcmp(t->text, "Candy gate!")) { for (int k = 0; k < 2; k++) cw_r2d_line(cw_v2(cx - tw * 0.5f - sz * (0.9f - k * 0.4f), y + sz * 1.1f), cw_v2(cx - tw * 0.5f - sz * (0.9f - k * 0.4f), y + sz * 0.2f), sz * 0.14f, k ? cw_rgba(1, 1, 1, a) : cw_rgba(0.9f, 0.15f, 0.2f, a)); }
    textf(FT, t->text, cx, y, sz, hexc(t->color, a), CW_ALIGN_CENTER);
    }
  }
  /* finished: the place, big and warm */
  if (r->finished && GS.finish_t[i] > 30) {
    /* it pops in solid (from half its size, overshooting a little), never fading in through the scene */
    float q = fminf((float)(GS.finish_t[i] - 30) / 14.0f, 1.0f) - 1, u = 0.5f + 0.5f * (1 + 2.7f * q * q * q + 1.7f * q * q);
    snprintf(s, sizeof s, "%s!", r->place == 1 ? "You won" : ord(r->place));
    textf(FT, s, rc.x + rc.w * 0.5f, rc.y + rc.h * 0.38f, S * 2.6f * u, hexc(col, 1), CW_ALIGN_CENTER);
    text("Great ride!", rc.x + rc.w * 0.5f, rc.y + rc.h * 0.38f + S * 2.8f, S * 1.2f * u, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
}

/* the arrow toward the good line: chevrons at the foot of the view, fading in as the sled drifts off it */
static void cue_arrow(int i, float S) {
  float c = g_cue_arrow[i], a = smooth01((fabsf(c) - 0.3f) * 3.0f);
  if (a <= 0.01f) return;
  cw_rect rc = cw_shell_player_rect(i);
  float cx = rc.x + rc.w * 0.5f, cy = rc.y + rc.h * 0.6f, dir = c > 0 ? 1.0f : -1.0f;
  for (int k = 0; k < 3; k++) {
    float x = cx + dir * (S * 1.4f + (float)k * S * 1.0f), h = S * 0.9f, w = S * 0.55f;
    cw_vec2 p[3] = { cw_v2(x - dir * w * 0.5f, cy - h * 0.5f), cw_v2(x + dir * w * 0.5f, cy), cw_v2(x - dir * w * 0.5f, cy + h * 0.5f) };
    cw_r2d_polyline(p, 3, S * 0.28f, false, cw_rgba(0.05f, 0.1f, 0.25f, 0.5f * a));
    cw_r2d_polyline(p, 3, S * 0.16f, false, cw_rgba(1, 0.95f, 0.7f, a * (0.55f + 0.15f * (float)k)));
  }
}

static void card(cw_rect c, int idx, bool sel, float size) {
  static const char *const NAME[HILLS + 1] = { "Cocoa Bend", "Pinewood Run", "Lantern Ridge", "Holiday Cup" };
  static const char *const SUB[HILLS + 1] = { "gentle and wide", "through the pines", "the giant jump", "all three hills" };
  static const uint32_t TOP[HILLS + 1] = { 0x5aa8f0, 0xf0b060, 0xf08aa8, 0x7a5ad8 };
  float lift = sel ? size * 0.4f : 0;
  c.y -= lift;
  cw_r2d_round_rect((cw_rect){ c.x - 6, c.y - 6, c.w + 12, c.h + 12 }, size * 0.6f, 10, sel ? cw_rgba(1, 0.85f, 0.3f, 1) : cw_rgba(1, 1, 1, 0.35f));
  cw_r2d_round_rect(c, size * 0.5f, 10, hexc(TOP[idx], 1));
  cw_rect img = { c.x + size * 0.3f, c.y + size * 0.3f, c.w - size * 0.6f, c.h * 0.58f };
  if (hill_img[idx].id) cw_r2d_sprite(&(cw_sprite){ .texture = hill_img[idx], .pos = { img.x, img.y }, .size = { img.w, img.h } });
  else cw_r2d_rect(img, cw_rgba(0.9f, 0.95f, 1, 1));
  text(NAME[idx], c.x + c.w * 0.5f, c.y + c.h * 0.66f, size * 1.15f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  text(SUB[idx], c.x + c.w * 0.5f, c.y + c.h * 0.66f + size * 1.4f, size * 0.85f, cw_rgba(1, 1, 1, 0.95f), CW_ALIGN_CENTER);
  /* how hard: snowflake stars */
  int stars = idx == HILLS ? 3 : idx + 1;
  for (int k = 0; k < 3; k++) {
    float sx = c.x + c.w * 0.5f + (float)(k - 1) * size * 1.0f, sy = c.y + c.h - size * 0.8f;
    cw_color sc = k < stars ? cw_rgba(1, 1, 1, 1) : cw_rgba(1, 1, 1, 0.3f);
    for (int a = 0; a < 3; a++) {
      float an = (float)a * 1.0472f;
      cw_r2d_line(cw_v2(sx - cw_cos(an) * size * 0.35f, sy - cw_sin(an) * size * 0.35f), cw_v2(sx + cw_cos(an) * size * 0.35f, sy + cw_sin(an) * size * 0.35f), size * 0.1f, sc);
    }
  }
}

static void pick_screen(float size) {
  cw_vec2 cv = cw_r2d_canvas_size();
  cw_r2d_rect((cw_rect){ 0, 0, cv.x, cv.y }, cw_rgba(0.04f, 0.08f, 0.2f, 0.35f));
  text("Pick a hill", cv.x * 0.5f, cv.y * 0.08f, size * 2.0f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  float cw_ = cv.x * 0.2f, gap = cv.x * 0.03f, x0 = cv.x * 0.5f - (cw_ * 4 + gap * 3) * 0.5f;
  for (int i = 0; i <= HILLS; i++) card((cw_rect){ x0 + (cw_ + gap) * (float)i, cv.y * 0.26f, cw_, cv.y * 0.5f }, i, GS.pick == i, size);
  prompt_at("{ui_left|ui_right} choose     {ui_accept} go!", -1, cw_v2(cv.x * 0.5f, cv.y * 0.86f), size * 1.1f);
}

static void lineup_hud(int i, float size) {
  cw_rect rc = cw_shell_player_rect(i);
  const sim_racer *r = &GS.race.r[i];
  float S = GS.players > 1 ? size * 0.9f : size;
  char s[64];
  float cx = rc.x + rc.w * 0.5f, y = rc.y + rc.h * 0.68f;
  cw_r2d_round_rect((cw_rect){ cx - S * 8.5f, y - S * 0.5f, S * 17, S * 5.6f }, S * 0.6f, 10, cw_rgba(0.05f, 0.08f, 0.2f, 0.6f));
  text(KIDS[r->kid].name, cx, y - S * 0.2f, S * 1.5f, hexc(KIDS[r->kid].color, 1), CW_ALIGN_CENTER);
  snprintf(s, sizeof s, "{ui_left|ui_right} %s", sim_sled_name(GS.racer_sled[i]));
  if (!GS.ready[i]) {
    prompt_at(s, i, cw_v2(cx, y + S * 1.7f), S * 1.1f);
    prompt_at("{ui_accept} ready!", i, cw_v2(cx, y + S * 3.3f), S * 1.1f);
  } else {
    text(sim_sled_name(GS.racer_sled[i]), cx, y + S * 1.4f, S * 1.1f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
    text("Ready!", cx, y + S * 2.9f, S * 1.3f, cw_rgba(0.5f, 1, 0.6f, 1), CW_ALIGN_CENTER);
  }
  if (i == 0) {
    static const char *const NAME[HILLS] = { "Cocoa Bend", "Pinewood Run", "Lantern Ridge" };
    if (GS.cup) snprintf(s, sizeof s, "Holiday Cup %d/3: %s", GS.cup_round + 1, NAME[GS.hill]);
    else snprintf(s, sizeof s, "%s", NAME[GS.hill]);
    text(s, rc.x + rc.w * 0.5f, rc.y + S * 0.6f, S * 1.4f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
}

/* the results: a tag over each kid on the podium (place, name, time, award), the hill's line at the top, the cup's
 * points down the side in a cup; everything fades in one kid after another */
static void results(float size) {
  const sim_race *R = &GS.race;
  cw_vec2 cv = cw_r2d_canvas_size();
  static const char *const NAME[HILLS] = { "Cocoa Bend", "Pinewood Run", "Lantern Ridge" };
  char s[80];
  float u = smooth01((float)GS.results_t / 40.0f);
  if (GS.cup && GS.cup_round == HILLS - 1) {
    int best = 0;
    for (int i = 1; i < RACERS; i++)
      if (GS.cup_points[i] > GS.cup_points[best]) best = i;
    snprintf(s, sizeof s, "Holiday Cup champion: %s!", KIDS[R->r[best].kid].name);
  } else snprintf(s, sizeof s, "%s: everyone made it!", NAME[GS.hill]);
  cw_text_style hs = { .size = size * 1.7f };
  float hw = cw_font_measure(F, s, &hs).width;
  cw_r2d_round_rect((cw_rect){ cv.x * 0.5f - hw * 0.5f - size, size * 0.5f, hw + size * 2, size * 2.6f }, size * 0.8f, 10, cw_rgba(0.05f, 0.08f, 0.22f, 0.7f * u));
  textf(FT, s, cv.x * 0.5f, size * 0.75f, size * 1.7f, cw_rgba(1, 0.92f, 0.6f, u), CW_ALIGN_CENTER);
  cw_node cam = view_camera(0);
  cw_rect full = { 0, 0, cv.x, cv.y };
  for (int k = 0; k < RACERS; k++) {
    int i = -1;
    for (int j = 0; j < RACERS; j++)
      if (R->r[j].place == k + 1) i = j;
    if (i < 0) continue;
    const sim_racer *r = &R->r[i];
    float a = smooth01(((float)GS.results_t - 20 - (RACERS - 1 - k) * 10) / 25.0f);
    t3_vec3 head = racer_pos(i);
    head.y += 1.75f;
    float depth = 0;
    cw_vec2 p = cw_camera3d_world_to_screen(cam, full, head, &depth);
    if (depth <= 0) continue;
    uint32_t col = KIDS[r->kid].color;
    float S = size * 0.78f, w = S * 6.4f, h = S * 3.3f;
    float x = fminf(fmaxf(p.x, w * 0.5f + 8), cv.x - w * 0.5f - 8), y = p.y - h - S * (k % 2 ? 2.6f : 0.4f); /* alternate heights so tags never overlap */
    cw_r2d_round_rect((cw_rect){ x - w * 0.5f, y, w, h }, S * 0.6f, 10, cw_rgba(0.05f, 0.08f, 0.22f, 0.78f * a));
    cw_r2d_round_rect((cw_rect){ x - w * 0.5f, y, w, S * 0.3f }, S * 0.15f, 6, hexc(col, a));
    snprintf(s, sizeof s, "%s %s", ord(r->place), KIDS[r->kid].name);
    text(s, x, y + S * 0.35f, S * 1.25f, light_of(col, a), CW_ALIGN_CENTER);
    int t = (int)(r->finish_time * 100);
    if (r->human) snprintf(s, sizeof s, "P%d  %d:%02d.%d", i + 1, t / 6000, t / 100 % 60, t / 10 % 10);
    else snprintf(s, sizeof s, "%d:%02d.%d", t / 6000, t / 100 % 60, t / 10 % 10);
    text(s, x, y + S * 1.6f, S * 0.9f, cw_rgba(1, 1, 1, a), CW_ALIGN_CENTER);
    /* the award under the tag, gold */
    int aw = GS.award[i][0] > AW_THIRD || GS.award[i][1] < 0 ? GS.award[i][0] : GS.award[i][1];
    if (aw >= 0 && aw != AW_FIRST && aw != AW_SECOND && aw != AW_THIRD) {
      /* dark ink with no outline on a solid gold pill (an outline in the ink's own dark fills the strokes in) */
      cw_text_style bs = { .size = S * 1.05f };
      float bw = cw_font_measure(F, AWARD_NAME[aw], &bs).width + S * 1.3f;
      cw_r2d_round_rect((cw_rect){ x - bw * 0.5f, y + h + S * 0.15f, bw, S * 1.5f }, S * 0.75f, 8, cw_rgba(1, 0.82f, 0.3f, a));
      static int old_pill = -1; /* SLED_PILL_OLD=1: the contrast check's control, the award as it was drawn (an outlined dark word) */
      if (old_pill < 0) { const char *e = cw_test_env("SLED_PILL_OLD"); old_pill = e && atoi(e) ? 1 : 0; }
      if (a > 0.3f && old_pill) text(AWARD_NAME[aw], x, y + h + S * 0.3f, S * 0.95f, cw_rgba(0.25f, 0.12f, 0.02f, 1), CW_ALIGN_CENTER);
      else if (a > 0.3f) text_plain(AWARD_NAME[aw], x, y + h + S * 0.3f, S * 1.05f, cw_rgba(0.13f, 0.06f, 0.0f, 1), CW_ALIGN_CENTER);
    }
  }
  if (GS.cup) { /* the cup so far, down the left */
    float y = size * 4.2f;
    text("Holiday Cup", size * 1.2f, y, size * 1.1f, cw_rgba(1, 0.9f, 0.5f, u), CW_ALIGN_LEFT);
    int order[RACERS];
    for (int i = 0; i < RACERS; i++) order[i] = i;
    for (int i = 0; i < RACERS; i++)
      for (int j = i + 1; j < RACERS; j++)
        if (GS.cup_points[order[j]] > GS.cup_points[order[i]]) { int t = order[i]; order[i] = order[j], order[j] = t; }
    for (int k = 0; k < RACERS; k++) {
      int i = order[k];
      snprintf(s, sizeof s, "%s  %d", KIDS[R->r[i].kid].name, GS.cup_points[i]);
      text(s, size * 1.2f, y + size * (1.5f + 1.3f * k), size * 1.0f, light_of(KIDS[R->r[i].kid].color, u), CW_ALIGN_LEFT);
    }
  }
  if (GS.results_t > 90) {
    const char *nx = GS.cup && GS.cup_round < HILLS - 1 ? "{ui_accept} next hill" : "{ui_accept} race again";
    prompt_pill(nx, -1, cv.x * 0.5f, cv.y - size * 2.4f, size * 1.1f, 1); /* on a backing: under it is bright snow */
  }
}

/* three players: the spare quadrant shows the whole hill from above, a winter map: the course as a candy-striped ribbon
 * on blue snow, the finish flag, and every racer a dot in their coat's colour (the people ringed in white) */
static void course_map(float size) {
  const sim_race *R = &GS.race;
  const sim_hill *h = R->hill;
  if (!h) return;
  cw_vec2 cv = cw_r2d_canvas_size();
  cw_rect q = { cv.x * 0.5f, cv.y * 0.5f, cv.x * 0.5f, cv.y * 0.5f };
  cw_r2d_rect(q, hexc(0x2a4a86, 1));
  cw_r2d_round_rect((cw_rect){ q.x + size * 0.5f, q.y + size * 0.5f, q.w - size, q.h - size }, size * 0.8f, 10, hexc(0xdfeaf8, 1));
  float pad = size * 2.2f, top = size * 3.4f;
  cw_rect m = { q.x + pad, q.y + top, q.w - pad * 2, q.h - top - pad };
  float span_x = h->maxx - h->minx, span_z = h->maxz - h->minz;
  /* down the hill runs left to right across the map (its long side) */
  float k = fminf(m.w / (span_z + 1), m.h / (span_x + 1));
  float ox = m.x + (m.w - span_z * k) * 0.5f, oy = m.y + (m.h - span_x * k) * 0.5f;
  #define MAPP(X, Z) cw_v2(ox + ((Z) - h->minz) * k, oy + ((X) - h->minx) * k)
  /* the course: a wide white ribbon edged in red */
  enum { NP = 96 };
  cw_vec2 pts[NP];
  for (int j = 0; j < NP; j++) {
    float s = -PRE_S + (h->len + PRE_S + 30) * (float)j / (NP - 1), x, z;
    sim_world(h, s, 0, &x, &z);
    pts[j] = MAPP(x, z);
  }
  /* little firs scattered over the snow, clear of the course */
  for (int t = 0; t < 70; t++) {
    uint32_t hsh = (uint32_t)t * 2654435761u + (uint32_t)h->id * 40503u;
    float u = (float)((hsh >> 8) & 1023) / 1023.0f, v = (float)((hsh >> 18) & 1023) / 1023.0f;
    cw_vec2 p = cw_v2(m.x + u * m.w, m.y + v * m.h);
    bool clear = true;
    for (int j = 0; j < NP && clear; j++) clear = (pts[j].x - p.x) * (pts[j].x - p.x) + (pts[j].y - p.y) * (pts[j].y - p.y) > size * size * 2.2f;
    if (!clear) continue;
    cw_vec2 tri[3] = { cw_v2(p.x, p.y - size * 0.55f), cw_v2(p.x - size * 0.32f, p.y + size * 0.15f), cw_v2(p.x + size * 0.32f, p.y + size * 0.15f) };
    cw_r2d_polyline(tri, 3, size * 0.25f, true, cw_rgba(0.35f, 0.6f, 0.48f, 0.75f));
  }
  cw_r2d_polyline(pts, NP, size * 0.95f, false, hexc(0xd8202c, 1));
  cw_r2d_polyline(pts, NP, size * 0.6f, false, hexc(0xffffff, 1));
  /* the finish flag */
  { float x, z; sim_world(h, h->len, 0, &x, &z); cw_vec2 f = MAPP(x, z); flag(f.x, f.y - size * 0.2f, size * 1.2f); }
  /* the racers, the back ones first so the leaders sit on top */
  for (int pass = 0; pass < 2; pass++)
    for (int i = RACERS - 1; i >= 0; i--) {
      const sim_racer *r = &R->r[i];
      bool person = i < GS.players;
      if ((pass == 1) != person) continue;
      float x, z;
      sim_world(h, fminf(r->s, h->len + 25), r->d, &x, &z);
      cw_vec2 p = MAPP(x, z);
      float rr = size * (person ? 0.55f : 0.4f);
      cw_r2d_circle(p, rr + size * 0.12f, 16, person ? hexc(0xffffff, 1) : hexc(0x203050, 1));
      cw_r2d_circle(p, rr, 16, hexc(KIDS[r->kid].color, 1));
    }
  #undef MAPP
  text_plainf(FT, sim_hill_name(h->id), q.x + q.w * 0.5f, q.y + size * 1.1f, size * 1.35f, cw_rgba(0.08f, 0.13f, 0.32f, 1), CW_ALIGN_CENTER);
}

void hud_draw(void) {
  if (!cw_shell_hud_shown()) return;
  const char *nh = cw_test_env("SLED_NO_HUD"); /* the art script's clean frames */
  if (nh && atoi(nh)) return;
  cw_r2d_begin(NULL);
  aud_begin();
  float size = cw_r2d_canvas_size().y * 0.032f;
  for (int i = 0; i < GS.players; i++) cw_prompt_force_device(i, CW_PROMPT_PAD);
  switch (GS.ph) {
    case PH_PICK: pick_screen(size); break;
    case PH_LINEUP:
      for (int i = 0; i < GS.players; i++) lineup_hud(i, size);
      break;
    case PH_RACE:
      for (int i = 0; i < GS.players; i++) {
        race_hud(i, size);
        cue_arrow(i, GS.players > 1 ? size * 0.85f : size);
        TO[i].t++;
      }
      if (GS.players == 3) course_map(size);
      break;
    case PH_RESULTS: results(size); break;
    default: break;
  }
  aud_end();
  cw_r2d_end();
}

void hud_draw_page(int index, cw_vec2 cv) {
  float size = cv.y * 0.032f;
  if (index == 0) {
    text("How to play", cv.x * 0.5f, cv.y * 0.1f, size * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Race your sled down the hill to the finish arch!",
      "{steer_left|steer_right} steer       {tuck} hold to tuck and go faster",
      "Off a jump: {spin} spin   {flip} flip   {grab} grab",
      "Land your tricks for a burst of speed.",
      "Grab presents and ride through candy-cane gates to go faster.",
      "Bump a snowman and you slow down: steer round it!",
      "Let go of the stick and the sled steers itself.",
    };
    for (int k = 0; k < 7; k++) cw_prompt_text(F, L[k], -1, cw_v2(cv.x * 0.5f, cv.y * (0.24f + k * 0.085f)), size * 1.1f, (cw_color){ 0 }, CW_ALIGN_CENTER);
  } else {
    text("Credits", cv.x * 0.5f, cv.y * 0.1f, size * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Made with cartwheel-engine.",
      "Kids, sleds, snowmen, presents and music made in code for this game.",
      "Fir trees: EZ-Tree by Daniel Greenheck (MIT), textures CC0 (ambientCG, Poly Haven).",
      "Snow textures: ambientCG and Poly Haven (CC0).",
    };
    for (int k = 0; k < 4; k++) text(L[k], cv.x * 0.5f, cv.y * (0.26f + k * 0.09f), size * 1.0f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
}
