/* elfbowl's rules (rules.h): games-for-dad bowling's, ported from its original Lua game, generalised to a game of nf frames
 * (5 or 10), the last frame with its fill balls. */
#include "rules.h"

#include <stdio.h>
#include <string.h>

bool bw_rules_broken;

int bw_score(const int *rs, int n, int nf, int frames[BW_MAX_FRAMES]) {
  int total = 0, i = 0;
  for (int f = 0; f < BW_MAX_FRAMES; f++) frames[f] = -1;
  for (int f = 0; f < nf; f++) {
    if (i >= n) break;
    int a = rs[i];
#ifdef ELFBOWL_RULES_BROKEN
    bw_rules_broken = true;
#endif
    /* the rules checks' control: a strike's bonus forgets its second ball (tests/elfbowl-rules.mjs, tests/elfbowl-card.mjs) */
    if (bw_rules_broken && a == 10 && f < nf - 1) {
      bool hb = i + 1 < n;
      total += 10 + (hb ? rs[i + 1] : 0);
      frames[f] = hb && i + 2 < n ? total : -1;
      i += 1;
      continue;
    }
    if (a == 10) { /* strike */
      bool hb = i + 1 < n, hc = i + 2 < n;
      total += 10 + (hb ? rs[i + 1] : 0) + (hc ? rs[i + 2] : 0);
      frames[f] = hb && hc ? total : -1;
      i += 1;
    } else {
      if (i + 1 >= n) break;
      int b = rs[i + 1];
      if (a + b == 10) { /* spare */
        bool hc = i + 2 < n;
        total += 10 + (hc ? rs[i + 2] : 0);
        frames[f] = hc ? total : -1;
      } else {
        total += a + b;
        frames[f] = total;
      }
      i += 2;
    }
  }
  return total;
}

static void mark(char *m, int v) {
  if (v == 10) strcpy(m, "X");
  else if (v == 0) strcpy(m, "-");
  else snprintf(m, 3, "%d", v);
}

void bw_sheet(const int *rs, int n, int nf, bw_sheet_frame out[BW_MAX_FRAMES]) {
  memset(out, 0, sizeof(bw_sheet_frame) * BW_MAX_FRAMES);
  for (int f = 0; f < BW_MAX_FRAMES; f++) out[f].total = -1;
  int i = 0, total = 0;
  for (int f = 0; f < nf; f++) {
    if (i >= n) break;
    int a = rs[i];
    bw_sheet_frame *e = &out[f];
    if (f < nf - 1) {
      if (a == 10) {
        strcpy(e->marks[0], "X");
        bool hb = i + 1 < n, hc = i + 2 < n;
        total += 10 + (hb ? rs[i + 1] : 0) + (hc && !bw_rules_broken ? rs[i + 2] : 0);
        if (hb && hc) e->total = total;
        i += 1;
      } else {
        mark(e->marks[0], a);
        if (i + 1 >= n) break;
        int b = rs[i + 1];
        if (a + b == 10) {
          strcpy(e->marks[1], "/");
          bool hc = i + 2 < n;
          total += 10 + (hc ? rs[i + 2] : 0);
          if (hc) e->total = total;
        } else {
          mark(e->marks[1], b);
          total += a + b;
          e->total = total;
        }
        i += 2;
      }
    } else {
      /* the last frame: three boxes in delivery order; a strike is an X wherever it lands, a spare a / against the ball
       * before it in that pair */
      bool hb = i + 1 < n, hc = i + 2 < n;
      int b = hb ? rs[i + 1] : 0, c = hc ? rs[i + 2] : 0;
      mark(e->marks[0], a);
      if (hb) {
        if (a == 10) mark(e->marks[1], b);
        else if (a + b == 10) strcpy(e->marks[1], "/");
        else mark(e->marks[1], b);
      }
      if (hc) {
        /* after a strike and a short second ball the third closes a spare, even when the second took nothing */
        if (a == 10 && b < 10 && b + c == 10) strcpy(e->marks[2], "/");
        else if (c == 10) strcpy(e->marks[2], "X");
        else mark(e->marks[2], c);
      }
      int needs = (a == 10 || (hb && a + b == 10)) ? 3 : 2;
      int have = 1 + (hb ? 1 : 0) + (hc ? 1 : 0);
      if (have >= needs) {
        total += a + b + c;
        e->total = total;
      }
    }
  }
}

void bw_game_new(bw_game *g, int nframes) {
  memset(g, 0, sizeof *g);
  g->nframes = nframes < 1 ? 1 : nframes > BW_MAX_FRAMES ? BW_MAX_FRAMES : nframes;
  g->frame = 1, g->ball = 1, g->standing_at_frame_start = 10;
}

bw_ball_result bw_end_of_ball(bw_game *g, int down) {
  bw_ball_result r = { 0 };
  int knocked = down - (10 - g->standing_at_frame_start);
  if (knocked < 0) knocked = 0;
  r.knocked = knocked;
  if (g->nrolls < BW_MAX_ROLLS) g->rolls[g->nrolls++] = knocked;
  if (knocked == 10 && g->ball == 1) r.strike = true;
  else if (down == 10) {
    /* the whole rack down: a strike on the first ball (handled above), a spare after it; in the tenth a fill ball
     * that clears a fresh rack is a strike too */
    if (g->ball == 1) r.strike = true;
    else if (g->frame == g->nframes && g->standing_at_frame_start == 10) r.strike = true;
    else r.spare = true;
  }
  if (g->frame == g->nframes) {
    /* the last frame runs on its own rules: a strike or a spare earns fill balls, and the rack is reset for them */
    if (down == 10) r.rack = BW_RACK_NEW, g->standing_at_frame_start = 10;
    else r.rack = BW_RACK_CLEAR_DEADWOOD, g->standing_at_frame_start = 10 - down;
    g->ball++;
    /* has the tenth earned a third ball? its first ball a strike, or its first two a spare. (The original asked
     * whether the last two rolls made ten, which ended the game after a strike and a short second ball, and could
     * read the ninth frame's last ball as part of the tenth.) */
    int first = g->nrolls - (g->ball - 1);
    int t0 = g->rolls[first], t1 = g->ball - 1 >= 2 ? g->rolls[first + 1] : -1;
    bool earned = t0 == 10 || (t1 >= 0 && t0 + t1 == 10);
    if (g->ball > (earned ? 3 : 2)) {
      g->done = true;
      r.rack = BW_RACK_DONE;
    }
  } else if (g->ball == 1 && down < 10) {
    g->ball = 2;
    g->standing_at_frame_start = 10 - down;
    r.rack = BW_RACK_CLEAR_DEADWOOD;
  } else {
    g->frame++;
    g->ball = 1;
    g->standing_at_frame_start = 10;
    r.rack = BW_RACK_NEW;
  }
  return r;
}

void bw_match_new(bw_match *m, int players, int nframes) {
  memset(m, 0, sizeof *m);
  m->players = players < 1 ? 1 : players > BW_MAX_PLAYERS ? BW_MAX_PLAYERS : players;
  m->nframes = nframes;
  for (int p = 0; p < m->players; p++) bw_game_new(&m->games[p], nframes);
}

bw_ball_result bw_match_end_of_ball(bw_match *m, int down, bool *turn_over) {
  bw_game *g = &m->games[m->up];
  int frame = g->frame;
  bw_ball_result r = bw_end_of_ball(g, down);
  *turn_over = g->done || g->frame != frame;
  if (*turn_over) {
    /* the next player round the table who still has frames to bowl */
    for (int k = 1; k <= m->players; k++) {
      int p = (m->up + k) % m->players;
      if (!m->games[p].done) {
        m->up = p;
        return r;
      }
    }
    m->done = true;
  }
  return r;
}
