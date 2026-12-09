/* elfbowl's rules: ten-pin scoring over a game of 5 or 10 frames, the score sheet's marks and the order of balls and
 * frames. Pure: no engine, no physics, so the native rules check (tools/rules_check.c, tests/elfbowl-rules.mjs) runs it. */
#ifndef ELFBOWL_RULES_H
#define ELFBOWL_RULES_H

#include <stdbool.h>

#define BW_MAX_FRAMES 10
#define BW_MAX_ROLLS 21

/* the running total and each frame's total once it can be known (-1 while it cannot: a strike waits for two more
 * balls, a spare for one) */
int bw_score(const int *rolls, int n, int nframes, int frames[BW_MAX_FRAMES]);
/* the scoring checks' control (ELFBOWL_SCORE_BROKEN=1, or the rules check built with ELFBOWL_RULES_BROKEN): a strike
 * before the last frame forgets its second bonus ball, on the score and the sheet */
extern bool bw_rules_broken;

/* what each frame's boxes say, as a real alley's monitor shows it: "X" a strike, "/" a spare, "-" a ball that took
 * nothing, a digit, or "" not bowled yet (blank and a dash are different things). Frames 1-9 have two boxes, the
 * tenth three. total is -1 until the frame can be scored. */
typedef struct bw_sheet_frame { char marks[3][3]; int total; } bw_sheet_frame;
void bw_sheet(const int *rolls, int n, int nframes, bw_sheet_frame out[BW_MAX_FRAMES]);

/* the game's place: which frame and ball, how many pins stood when this frame's rack was set, every ball's count */
typedef struct bw_game {
  int nframes;                /* the game's length: 5 or 10 (the last has the fill balls) */
  int frame, ball;            /* 1..nframes, 1..3 */
  int standing_at_frame_start;
  int rolls[BW_MAX_ROLLS], nrolls;
  bool done;
} bw_game;

void bw_game_new(bw_game *g, int nframes);

/* What the pinsetter does after a ball. */
typedef enum bw_rack { BW_RACK_CLEAR_DEADWOOD, BW_RACK_NEW, BW_RACK_DONE } bw_rack;
typedef struct bw_ball_result {
  int knocked;                /* this ball's count */
  bool strike, spare;         /* for the celebration */
  bw_rack rack;
} bw_ball_result;

/* A ball has settled with `down` pins down of the rack as it was set (10 - standing_at_frame_start of them were
 * already down before it). Records the roll and moves to the next ball, as the original's endOfBall did. */
bw_ball_result bw_end_of_ball(bw_game *g, int down);

/* A match: up to four players on one lane, each bowling a whole frame before the next player takes the lane (as league
 * play does). bw_match_end_of_ball records the ball for the bowler up and, when that bowler's frame is over, passes the
 * lane to the next player who still has frames to bowl. done once every game is. */
#define BW_MAX_PLAYERS 4
typedef struct bw_match {
  int players, nframes;
  bw_game games[BW_MAX_PLAYERS];
  int up;                     /* the bowler on the lane */
  bool done;
} bw_match;
void bw_match_new(bw_match *m, int players, int nframes);
/* the ball's result for the bowler who threw it; *turn_over says the lane passes (a fresh rack for the next bowler) */
bw_ball_result bw_match_end_of_ball(bw_match *m, int down, bool *turn_over);

#endif
