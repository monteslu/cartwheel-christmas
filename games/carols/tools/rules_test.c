/* carols: the rules, headless (tests/carols-rules.mjs runs this; CI too). Every carol, both charts:
 *   - a singer pressing on every note's time sings every note Great, every house gets three stars and its door opens;
 *   - an idle person misses every note: no warmth, no stars, no door (the computer's Together notes cannot open it);
 *   - 120 ms late is Good, 200 ms late is a miss plus a stray press; a star note rung with the bell button is Good;
 *   - a hold let go halfway keeps the note and half its hold;
 *   - four computer carolers at every level open every door (they never miss a Together note);
 *   - the "few" charts have at most one melody note a beat; every part has the same Together notes in a house;
 *   - the same seed gives the same game.
 * --control: the "perfect" singer presses 250 ms late; this run must fail. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/sim.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int late_ms;

/* play the whole carol: part 0 by a person who presses each note `late` ms after its time (or never: idle), the
 * buttons it wants (or `wrong`), holding a hold for `hold_share` of it */
static void play(cn_game *g, int song, bool few, int people, int level, bool idle, int late, bool wrong, float hold_share) {
  cn_start_simple(g, song, few, true, people, level, 7);
  const cn_song *S = g->song;
  int held_until[CN_PARTS] = { 0 }, held_btn[CN_PARTS] = { 0 };
  for (int32_t t = -500; t <= S->total_ms + 2000; t += 16) {
    int pr[CN_PARTS] = { 0 }, hd[CN_PARTS] = { 0 };
    for (int p = 0; p < people; p++) {
      if (idle) continue;
      const cn_singer *s = &g->s[p];
      for (int k = s->next; k < s->n; k++) {
        const cn_note *n = cn_note_of(g, p, k);
        int at = n->t + late;
        if (at > t) break;
        if (at > t - 16 && s->res[k] == R_PENDING) {
          int want = cn_note_kind(g, n) == CN_BELL ? CN_RING : CN_SING;
          pr[p] = wrong ? (want == CN_SING ? CN_RING : CN_SING) : want;
          held_btn[p] = pr[p];
          held_until[p] = (n->flags & CN_HOLD) ? n->t + (int)((float)n->len * hold_share) : t;
          break;
        }
      }
      if (t <= held_until[p]) hd[p] = held_btn[p];
    }
    cn_tick(g, t, pr, hd);
  }
}

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "--control")) late_ms = 250;
  cn_game *g = calloc(1, sizeof *g), *g2 = calloc(1, sizeof *g2);
  for (int song = 0; song < CN_SONGS; song++) {
    for (int few = 0; few < 2; few++) {
      const char *id = CN_SONG[song].id;
      /* perfect */
      play(g, song, few, 1, CPU_NORMAL, false, late_ms, false, 1.0f);
      CHECK(g->finished, "%s few=%d: never finished", id, few);
      CHECK(g->s[0].great == g->s[0].n && g->s[0].miss == 0, "%s few=%d: perfect sang %d great of %d (%d missed)", id, few, g->s[0].great, g->s[0].n, g->s[0].miss);
      for (int h = 0; h < CN_HOUSES; h++) CHECK(g->stars[h] == 3 && g->door[h], "%s few=%d house %d: %d stars door %d", id, few, h, g->stars[h], g->door[h]);
      int notes0 = g->s[0].n;
      /* idle */
      play(g, song, few, 1, CPU_GREAT, true, 0, false, 1);
      CHECK(g->s[0].miss == notes0 && cn_total_stars(g) == 0, "%s few=%d idle: %d missed of %d, %d stars", id, few, g->s[0].miss, notes0, cn_total_stars(g));
      for (int h = 0; h < CN_HOUSES; h++) CHECK(!g->door[h], "%s idle: door %d opened", id, h);
      /* late, very late, wrong button */
      play(g, song, few, 1, CPU_NORMAL, false, 120, false, 1);
      CHECK(g->s[0].good == notes0 && g->s[0].great == 0, "%s 120 ms late: %d good of %d", id, g->s[0].good, notes0);
      play(g, song, few, 1, CPU_NORMAL, false, -120, false, 1);
      CHECK(g->s[0].good == notes0, "%s 120 ms early: %d good of %d", id, g->s[0].good, notes0);
      play(g, song, few, 1, CPU_NORMAL, false, 200, false, 1);
      CHECK(g->s[0].miss == notes0, "%s 200 ms late: %d missed of %d", id, g->s[0].miss, notes0);
      play(g, song, few, 1, CPU_NORMAL, false, 0, true, 1);
      CHECK(g->s[0].good == notes0 && g->s[0].miss == 0, "%s wrong button: %d good of %d", id, g->s[0].good, notes0);
      /* holds let go halfway */
      play(g, song, few, 1, CPU_NORMAL, false, 0, false, 0.5f);
      int holds = 0, half = 0;
      for (int k = 0; k < g->s[0].n; k++)
        if (cn_note_of(g, 0, k)->flags & CN_HOLD) {
          holds++;
          float got = g->s[0].hold_got[k];
          half += got > 0.35f && got < 0.65f;
        }
      CHECK(holds > 0 && half == holds && g->s[0].great == notes0, "%s holds halfway: %d of %d kept about half", id, half, holds);
      /* the computer alone, every level */
      for (int lv = 0; lv < 3; lv++) {
        play(g, song, few, 0, lv, false, 0, false, 1);
        for (int h = 0; h < CN_HOUSES; h++) CHECK(g->door[h] && g->stars[h] >= 2, "%s cpu level %d house %d: %d stars door %d", id, lv, h, g->stars[h], g->door[h]);
      }
      /* charts */
      cn_start_simple(g, song, few, true, 1, 1, 1);
      if (few) {
        const cn_singer *s = &g->s[0];
        int beat = 60000 / CN_SONG[song].bpm;
        for (int k = 1; k < s->n; k++) CHECK(cn_note_of(g, 0, k)->t - cn_note_of(g, 0, k - 1)->t >= beat - 2, "%s few: melody notes %d ms apart", id, cn_note_of(g, 0, k)->t - cn_note_of(g, 0, k - 1)->t);
      }
      for (int h = 0; h < CN_HOUSES; h++) {
        CHECK(g->together_n[h] >= 3, "%s house %d: %d Together chords", id, h, g->together_n[h]);
        for (int p = 1; p < CN_PARTS; p++) CHECK(g->tog_n[p][h] == g->tog_n[0][h], "%s house %d part %d: %d Together notes, melody %d", id, h, p, g->tog_n[p][h], g->tog_n[0][h]);
      }
      /* the same seed, the same game */
      play(g, song, few, 2, CPU_GENTLE, false, 40, false, 1);
      play(g2, song, few, 2, CPU_GENTLE, false, 40, false, 1);
      CHECK(cn_hash(g) == cn_hash(g2), "%s: two runs differ", id);
    }
  }
  printf("%s: %d failure(s)\n", fails ? "FAIL" : "ok", fails);
  return fails ? 1 : 0;
}
