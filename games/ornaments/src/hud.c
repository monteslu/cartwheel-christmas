/* The screens drawn over the room: each tree's name tag and its row of lights (the star and seven branches, lit as
 * the tree is), the count in, the words that pop up at the tree's foot (never over the branches the player watches),
 * the button prompts under each person's tree, the night's results and the final awards, and the title pages. Text
 * names actions; the engine's prompts draw each player's buttons. Every word that swells in also fades (the flash
 * meters in flash.c measure what is drawn). */
#include "game.h"

static cw_font F, FT; /* Fredoka Bold (the HUD, prompts), Titan One (the count, the words that pop up) */
static flash_meter fm_count, fm_toast;
typedef struct { char text[32]; uint32_t color; int t; } toast;
#define TOAST_LEN 96
#define TOAST_IN 12
#define TOAST_OUT 10
static toast TO[ORN_SEATS];

void hud_init(void) {
  const cw_font_desc fd = { .mode = CW_FONT_SDF, .sdf_padding = 10 };
  F = cw_font_load("fonts/Fredoka-Bold.ttf", &fd);
  FT = cw_font_load("fonts/TitanOne-Regular.ttf", &fd);
  if (!F.id || !FT.id) CW_FATAL("ornaments: a font did not load");
  cw_prompt_set_font(F);
  flash_init(&fm_count, "countdown");
  flash_init(&fm_toast, "toast");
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
void hud_new_night(void) { memset(TO, 0, sizeof TO); }

void hud_toast(int tree, const char *text, uint32_t color) {
  if (tree < 0 || tree >= ORN_SEATS) return;
  toast *t = &TO[tree];
  bool showing = t->text[0] && t->t < TOAST_LEN;
  snprintf(t->text, sizeof t->text, "%s", text);
  t->color = color;
  if (!showing) t->t = 0;
  else if (t->t >= TOAST_IN) t->t = t->t < TOAST_LEN - TOAST_OUT ? TOAST_IN : 0;
}

/* ── the text audit (tests/ornaments-contrast.mjs): with ORN_CONTRAST_AUDIT=1 every text drawn is noted in the debug
 * field orn.contrast (its box, colour, outline and size); the frame's pixels say what it sits on ── */
#define AUD_BYTES 16384
static char aud[AUD_BYTES], aud_next[AUD_BYTES];
static int aud_len, aud_on = -1, aud_n;
static void aud_begin(void) {
  if (aud_on < 0 && cw_frame_index() >= 3) { aud_on = env_int("ORN_CONTRAST_AUDIT", 0) ? 1 : 0; if (aud_on) cw_debug_bytes("orn.contrast", aud, AUD_BYTES); }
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
static float sm(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
/* text with a thick dark outline and a soft shadow: reads over the room's lights from across a room */
static void textf(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  static int plain = -1; /* ORN_TEXT_PLAIN=1: no outline and no shadow (the contrast gate's control) */
  if (plain < 0 && cw_frame_index() >= 3) plain = env_int("ORN_TEXT_PLAIN", 0);
  cw_text_style st = { .size = size, .color = c, .outline_width = plain > 0 ? 0 : size * 0.14f, .outline_color = { 0.12f, 0.03f, 0.06f, plain > 0 ? 0 : 0.96f * c.a * c.a } };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  float ox = al == CW_ALIGN_CENTER ? -m.width * 0.5f : al == CW_ALIGN_RIGHT ? -m.width : 0;
  cw_text_style sh = st;
  sh.color = (cw_color){ 0.08f, 0.02f, 0.04f, 0.45f * c.a * c.a * c.a }, sh.outline_color = sh.color;
  if (plain <= 0) cw_r2d_text(f, s, cw_v2(x + ox + size * 0.05f, y + size * 0.08f), &sh);
  cw_r2d_text(f, s, cw_v2(x + ox, y), &st);
  aud_text(s, x + ox, y, m.width, size * 1.25f, c, st.outline_color, 0.14f, size);
}
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) { textf(F, s, x, y, size, c, al); }
static cw_color light_of(uint32_t h, float a) {
  cw_color c = hexc(h, a);
  return (cw_color){ c.r + (1 - c.r) * 0.5f, c.g + (1 - c.g) * 0.5f, c.b + (1 - c.b) * 0.5f, a };
}
/* a prompt line (words and the engine's glyphs) on a dark rounded backing, centred at x */
static void prompt_pill(const char *s, int player, float x, float y, float size, float a) {
  if (a <= 0.01f) return;
  cw_vec2 sz = cw_prompt_text_size(F, s, player, size);
  cw_r2d_round_rect((cw_rect){ x - sz.x * 0.5f - size * 0.6f, y - size * 0.25f, sz.x + size * 1.2f, sz.y + size * 0.5f }, (sz.y + size * 0.5f) * 0.5f, 12, cw_rgba(0.16f, 0.03f, 0.06f, 0.82f * a));
  cw_prompt_text(F, s, player, cw_v2(x, y), size, (cw_color){ 1, 1, 1, a }, CW_ALIGN_CENTER);
  if (a > 0.5f) aud_text(s, x - sz.x * 0.5f, y, sz.x, sz.y, (cw_color){ 1, 1, 1, 1 }, (cw_color){ 0, 0, 0, 0 }, 0, size);
}
/* a five-pointed star, filled */
static void star_shape(cw_vec2 c, float r, cw_color col) {
  cw_vec2 p[10];
  for (int k = 0; k < 10; k++) {
    float a = -1.5707963f + (float)k * 0.6283185f, rr = k % 2 ? r * 0.45f : r;
    p[k] = cw_v2(c.x + cosf(a) * rr, c.y + sinf(a) * rr);
  }
  cw_r2d_fan(c, p, 10, true, col);
}
static const char *ord(int p) { static const char *const O[] = { "", "1st", "2nd", "3rd", "4th" }; return O[p < 1 || p > 4 ? 0 : p]; }

/* ── a tree's tag: the name in its seat's colour, its lights in a row (the star and seven bulbs) ── */
static void tree_tag(int i, float size) {
  const orn_night *N = &GS.N;
  const orn_tree *t = &N->t[i];
  cw_vec2 cv = cw_r2d_canvas_size();
  float colw = cv.x / (float)GS.trees, cx = colw * ((float)i + 0.5f);
  float y = size * 0.45f;
  float w = fminf(colw - size * 0.8f, size * 11.5f), h = size * 2.35f;
  cw_rect box = { cx - w * 0.5f, y, w, h };
  cw_r2d_round_rect(box, h * 0.3f, 12, cw_rgba(0.16f, 0.03f, 0.06f, 0.85f));
  cw_r2d_round_rect_lines(box, h * 0.3f, size * 0.12f, 12, hexc(SEATS[i].color, 1));
  char name[40];
  bool person = i < GS.players;
  snprintf(name, sizeof name, "%s%s", SEATS[i].name, person ? "" : " (CPU)");
  text(name, cx, y + size * 0.12f, size * 0.95f, light_of(SEATS[i].color, 1), CW_ALIGN_CENTER);
  /* the lights: the star, then seven bulbs, lit as the tree is */
  int lit = g_stage_lit[i];
  float step = fminf(size * 1.15f, (w - size * 0.8f) / 8.0f), x0 = cx - step * 3.5f, by = y + size * 1.62f;
  for (int s = 0; s < ORN_STAGES; s++) {
    cw_vec2 p = cw_v2(x0 + step * (float)s, by);
    bool on = s < lit;
    static const uint32_t BC[8] = { 0xffd65a, 0xff4a3a, 0xffb830, 0x40e070, 0x4a8cff, 0xff4a3a, 0xffb830, 0x40e070 };
    if (s == 0) star_shape(p, size * 0.42f, on ? hexc(BC[0], 1) : cw_rgba(0.42f, 0.34f, 0.22f, 1));
    else {
      if (on) cw_r2d_circle(p, size * 0.36f, 16, hexc(BC[s], 0.35f));
      cw_r2d_circle(p, size * 0.24f, 14, on ? hexc(BC[s], 1) : cw_rgba(0.32f, 0.26f, 0.24f, 1));
    }
  }
  if (t->done && N->state != NIGHT_COUNT) {
    /* the place it was lit in, on a gold seal at the tag's corner */
    int place = 1;
    for (int j = 0; j < N->trees; j++)
      if (j != i && N->t[j].done && N->t[j].done_tick < t->done_tick) place++;
    cw_vec2 c = cw_v2(box.x + box.w - size * 0.2f, y + size * 0.2f);
    cw_r2d_circle(c, size * 0.78f, 24, hexc(0x7a1010, 1));
    cw_r2d_circle(c, size * 0.68f, 24, hexc(0xffd24a, 1));
    cw_text_style st = { .size = size * 0.7f, .color = hexc(0x3a0808, 1) };
    cw_text_metrics m = cw_font_measure(F, ord(place), &st);
    cw_r2d_text(F, ord(place), cw_v2(c.x - m.width * 0.5f, c.y - size * 0.42f), &st);
    aud_text(ord(place), c.x - m.width * 0.5f, c.y - size * 0.42f, m.width, size * 0.85f, st.color, (cw_color){ 0, 0, 0, 0 }, 0, size * 0.7f);
  }
}

/* the words that pop up, at the tree's foot */
static float toast_draw(int i, float size) {
  toast *t = &TO[i];
  if (!t->text[0] || t->t >= TOAST_LEN) return 0;
  float k;
  if (t->t < TOAST_IN) { float u = (float)t->t / TOAST_IN; k = 0.5f + 0.5f * u + 0.15f * sinf(u * 3.14159f); }
  else if (t->t > TOAST_LEN - TOAST_OUT) { float u = (float)(TOAST_LEN - t->t) / TOAST_OUT; k = 0.5f + 0.5f * u; }
  else k = 1;
  cw_vec2 cv = cw_r2d_canvas_size();
  float colw = cv.x / (float)GS.trees, cx = colw * ((float)i + 0.5f);
  float s = size * (GS.trees > 2 ? 1.55f : 1.9f) * k;
  /* under the bottom branch's ornaments, over the elf and the presents: never over the branches */
  float by = scene_screen_of(i, ORN_ROWS - 1, 3).y + size * 2.4f;
  textf(FT, t->text, cx, by, s, hexc(t->color, 1), CW_ALIGN_CENTER);
  return k;
}

static void night_hud(float size) {
  const orn_night *N = &GS.N;
  cw_vec2 cv = cw_r2d_canvas_size();
  for (int i = 0; i < GS.trees; i++) tree_tag(i, size);
  float tk = 0;
  for (int i = 0; i < GS.trees; i++) tk = fmaxf(tk, toast_draw(i, size)), TO[i].t++;
  flash_feed(&fm_toast, tk); /* (once a frame: the biggest word on screen) */
  /* the prompts under each person's tree: at the start of the first night, and for anyone who has not dropped for a while
   * (none with Settings, Show controls off) */
  for (int i = 0; i < GS.players; i++) {
    const orn_tree *t = &N->t[i];
    if (t->done || N->state != NIGHT_PLAY || !cw_shell_prompts_shown()) continue;
    float show = (GS.night == 0 && N->tick < 25 * 60) ? 1.0f : sm(((float)t->since_drop - 360.0f) / 30.0f);
    float colw = cv.x / (float)GS.trees, cx = colw * ((float)i + 0.5f), ps = GS.trees > 2 ? size * 0.78f : size * 0.95f;
    prompt_pill(GS.trees > 2 ? "{move_left|move_right} move  {drop} drop\n{swap} swap" : "{move_left|move_right} move   {drop} drop   {swap} swap", i, cx, cv.y - ps * (GS.trees > 2 ? 2.75f : 1.5f), ps, show);
  }
  /* the count in: the night's number, then 3, 2, 1, each swelling in and easing away */
  if (N->state == NIGHT_COUNT || (N->state == NIGHT_PLAY && N->tick < 50)) {
    char w[16];
    float a;
    if (N->state == NIGHT_COUNT) {
      int left = N->count_ticks, n = (left + 59) / 60;
      float u = 1 - (float)((left - 1) % 60) / 60.0f;
      snprintf(w, sizeof w, "%d", n);
      /* each number swells from where the last eased to: the light rises and falls once a second, never a blink */
      a = left > ORN_COUNT_TICKS - 60 ? sm(u / 0.25f) * (1 - sm((u - 0.75f) / 0.25f) * 0.6f) : 0.4f + 0.6f * sm(u / 0.25f) - 0.6f * sm((u - 0.75f) / 0.25f);
      char night[24];
      snprintf(night, sizeof night, "Night %d", GS.night + 1);
      text(night, cv.x * 0.5f, cv.y * 0.3f, size * 1.6f, hexc(0xfff0c0, 1), CW_ALIGN_CENTER);
    } else {
      snprintf(w, sizeof w, "Go!");
      a = 1 - sm(((float)N->tick - 20.0f) / 30.0f);
    }
    a = flash_feed(&fm_count, a);
    /* solid always (a see-through number loses its outline against the room): it swells and eases in size only */
    if (a > 0.02f) textf(FT, w, cv.x * 0.5f, cv.y * 0.38f, size * (2.2f + 1.6f * a), (cw_color){ 1, 0.85f, 0.3f, 1 }, CW_ALIGN_CENTER);
  } else flash_feed(&fm_count, 0);
}

static int stars_for(int place) { return place == 1 ? 3 : place == 2 ? 2 : 1; }

static void results_card(float size, bool final) {
  cw_vec2 cv = cw_r2d_canvas_size();
  const orn_night *N = &GS.N;
  float w = size * (final ? 27 : 22), rowh = size * 2.1f, h = size * 5.4f + rowh * (float)GS.trees;
  cw_rect box = { cv.x * 0.5f - w * 0.5f, cv.y * 0.5f - h * 0.5f, w, h };
  cw_r2d_round_rect(box, size * 0.8f, 16, cw_rgba(0.16f, 0.03f, 0.06f, 0.9f));
  cw_r2d_round_rect_lines(box, size * 0.8f, size * 0.12f, 16, hexc(0xffd24a, 1));
  char title[40];
  if (final) snprintf(title, sizeof title, "The best trees!");
  else snprintf(title, sizeof title, "Night %d", GS.night + 1);
  textf(FT, title, cv.x * 0.5f, box.y + size * 0.6f, size * 1.6f, hexc(0xffe07a, 1), CW_ALIGN_CENTER);
  /* each tree: its colour, its name, its place (or its total), its stars */
  int order[ORN_SEATS];
  for (int i = 0; i < GS.trees; i++) order[i] = i;
  for (int a = 0; a < GS.trees; a++)
    for (int b = a + 1; b < GS.trees; b++) {
      int ka = final ? -GS.stars[order[a]] : N->place[order[a]], kb = final ? -GS.stars[order[b]] : N->place[order[b]];
      if (kb < ka) { int t = order[a]; order[a] = order[b], order[b] = t; }
    }
  for (int k = 0; k < GS.trees; k++) {
    int i = order[k];
    float y = box.y + size * 3.0f + rowh * (float)k;
    cw_r2d_circle(cw_v2(box.x + size * 1.6f, y + size * 0.6f), size * 0.5f, 20, hexc(SEATS[i].color, 1));
    char name[40];
    snprintf(name, sizeof name, "%s%s", SEATS[i].name, i < GS.players ? "" : " (CPU)");
    text(name, box.x + size * 2.6f, y, size * 1.05f, light_of(SEATS[i].color, 1), CW_ALIGN_LEFT);
    int place = final ? 1 : N->place[i];
    if (final)
      for (int j = 0; j < GS.trees; j++) place += GS.stars[j] > GS.stars[i];
    text(ord(place), box.x + size * 11.5f, y, size * 1.05f, hexc(0xffffff, 1), CW_ALIGN_LEFT);
    int st = final ? GS.stars[i] : stars_for(N->place[i]);
    if (final) {
      static const char *const AWARD[6] = { "Tree Topper", "Chain Champ", "Big Pop", "Speedy Lights", "Sparkle Star", "Merry Maker" };
      int a = GS.award[i] < 0 || GS.award[i] > 5 ? 5 : GS.award[i];
      text(AWARD[a], box.x + size * 18.2f, y + size * 0.12f, size * 0.85f, hexc(0xffe07a, 1), CW_ALIGN_LEFT);
      char n[16];
      snprintf(n, sizeof n, "%d", st);
      star_shape(cw_v2(box.x + size * 15.0f, y + size * 0.62f), size * 0.6f, hexc(0xffd24a, 1));
      text(n, box.x + size * 16.0f, y, size * 1.05f, hexc(0xffffff, 1), CW_ALIGN_LEFT);
    } else
      for (int s = 0; s < st; s++) star_shape(cw_v2(box.x + size * (15.0f + 1.4f * (float)s), y + size * 0.62f), size * 0.6f, hexc(0xffd24a, 1));
  }
  if (GS.ph_t > 90) prompt_pill(final ? "{ui_accept} play again" : GS.night + 1 < ORN_NIGHTS ? "{ui_accept} next night" : "{ui_accept} see the best trees", -1, cv.x * 0.5f, box.y + box.h - size * 1.6f, size * 0.95f, sm((float)(GS.ph_t - 90) / 20.0f));
}

void hud_draw(void) {
  if (!cw_shell_hud_shown()) return;
  if (env_int("ORN_NO_HUD", 0)) return; /* the art script's clean frames */
  cw_r2d_begin(NULL);
  aud_begin();
  float size = cw_r2d_canvas_size().y * 0.034f;
  for (int i = 0; i < GS.players; i++) cw_prompt_force_device(i, CW_PROMPT_PAD);
  switch (GS.ph) {
    case PH_NIGHT: night_hud(size); break;
    case PH_NIGHT_RESULTS: for (int i = 0; i < GS.trees; i++) tree_tag(i, size); results_card(size, false); break;
    case PH_FINAL: results_card(size, true); break;
    default: break;
  }
  aud_end();
  cw_r2d_end();
}

void hud_draw_page(int index, cw_vec2 cv) {
  float size = cv.y * 0.034f;
  if (index == 0) {
    text("How to play", cv.x * 0.5f, cv.y * 0.1f, size * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Hang ornaments on your tree!",
      "{move_left|move_right} move the hook    {drop} drop it",
      "Three the same in a row pop with glitter.",
      "Every pop lights your tree, from the star down.",
      "{swap} swap it for the one your elf holds.",
      "Light the whole tree first to win the night!",
    };
    for (int k = 0; k < 6; k++) cw_prompt_text(F, L[k], -1, cw_v2(cv.x * 0.5f, cv.y * (0.25f + (float)k * 0.09f)), size * 1.05f, (cw_color){ 0 }, CW_ALIGN_CENTER);
  } else {
    text("Credits", cv.x * 0.5f, cv.y * 0.1f, size * 2, cw_rgba(1, 0.9f, 0.5f, 1), CW_ALIGN_CENTER);
    static const char *const L[] = {
      "Made with cartwheel-engine.",
      "Trees, ornaments, the room and every sound made in code for this game.",
      "Elves, presents and the garland from this repository's elfbowl game.",
      "Music: O Christmas Tree and Joy to the World (traditional), arranged here.",
      "Fonts: Fredoka and Titan One (SIL Open Font License).",
    };
    for (int k = 0; k < 5; k++) text(L[k], cv.x * 0.5f, cv.y * (0.26f + (float)k * 0.09f), size * 0.9f, cw_rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
}
