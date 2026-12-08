/* elfbowl_rules_check: the C rules against roll sequences, for tests/elfbowl-rules.mjs (which scores the same rolls with
 * its own scorer and compares). One game a line on stdin: "F<frames>" then the rolls, separated by spaces; prints, a
 * line each:
 *   score <total> frames <f1> .. <f10> marks <m1a>|<m1b>|... sheet <t1> .. <t10> played <n> done <0|1> ends <states>
 * where a frame total that cannot be known yet is -1 and a blank mark is "_"; the state after each ball is
 * frame.ball.standing.done.kind, so the test checks the order of balls (fill balls in the last frame) too.
 * A line "M<players> F<frames>" then "|"-separated roll lists, one a player, plays a match through bw_match and prints
 *   match <the bowler of each ball, in order> totals <t1> .. done <0|1> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/rules.h"

static void game_line(char *line) {
  int rolls[64], n = 0, nf = 10;
  for (char *t = strtok(line, " \t\r\n"); t && n < 64; t = strtok(NULL, " \t\r\n")) {
    if (t[0] == 'F') nf = atoi(t + 1);
    else rolls[n++] = atoi(t);
  }
  bw_game g;
  bw_game_new(&g, nf);
  char ends[2048] = "";
  int played = 0;
  for (int i = 0; i < n && !g.done; i++) {
    int down = (10 - g.standing_at_frame_start) + rolls[i];
    bw_ball_result r = bw_end_of_ball(&g, down);
    char b[64];
    snprintf(b, sizeof b, "%s%d.%d.%d.%d.%c", played ? "," : "", g.frame, g.ball, g.standing_at_frame_start, g.done ? 1 : 0,
             r.strike ? 'X' : r.spare ? '/' : 'o');
    strncat(ends, b, sizeof ends - strlen(ends) - 1);
    played++;
  }
  int frames[BW_MAX_FRAMES];
  int total = bw_score(g.rolls, g.nrolls, nf, frames);
  printf("score %d frames", total);
  for (int f = 0; f < BW_MAX_FRAMES; f++) printf(" %d", frames[f]);
  bw_sheet_frame sh[BW_MAX_FRAMES];
  bw_sheet(g.rolls, g.nrolls, nf, sh);
  printf(" marks ");
  for (int f = 0; f < BW_MAX_FRAMES; f++)
    for (int k = 0; k < 3; k++) printf("%s%s", (f || k) ? "|" : "", sh[f].marks[k][0] ? sh[f].marks[k] : "_");
  printf(" sheet");
  for (int f = 0; f < BW_MAX_FRAMES; f++) printf(" %d", sh[f].total);
  printf(" played %d done %d ends %s\n", played, g.done ? 1 : 0, ends[0] ? ends : "-");
}

static void match_line(char *line) {
  int players = atoi(line + 1), nf = 10;
  char *p = strchr(line, 'F');
  if (p) nf = atoi(p + 1);
  int rolls[BW_MAX_PLAYERS][64], n[BW_MAX_PLAYERS] = { 0 }, at[BW_MAX_PLAYERS] = { 0 };
  char *lists = strchr(p ? p : line, ' ');
  for (int k = 0; k < players && lists; k++) {
    char *bar = strchr(lists, '|');
    if (bar) *bar = 0;
    for (char *t = strtok(lists, " \t\r\n"); t && n[k] < 64; t = strtok(NULL, " \t\r\n")) rolls[k][n[k]++] = atoi(t);
    lists = bar ? bar + 1 : NULL;
  }
  bw_match m;
  bw_match_new(&m, players, nf);
  printf("match");
  for (int guard = 0; guard < 400 && !m.done; guard++) {
    int up = m.up;
    if (at[up] >= n[up]) break;
    bw_game *g = &m.games[up];
    int down = (10 - g->standing_at_frame_start) + rolls[up][at[up]++];
    bool over;
    bw_match_end_of_ball(&m, down, &over);
    printf(" %d", up);
  }
  printf(" totals");
  for (int k = 0; k < players; k++) {
    int fr[BW_MAX_FRAMES];
    printf(" %d", bw_score(m.games[k].rolls, m.games[k].nrolls, nf, fr));
  }
  printf(" done %d\n", m.done ? 1 : 0);
}

int main(void) {
  char line[4096];
  while (fgets(line, sizeof line, stdin)) {
    if (line[0] == 'M') match_line(line);
    else game_line(line);
  }
  return 0;
}
