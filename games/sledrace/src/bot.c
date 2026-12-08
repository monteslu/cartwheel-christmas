/* The newcomer bot (SLED_BOT=1 in the _auto build): plays only from what the screen shows, as a child might. It
 * steers toward the arrow at the foot of its view a third of a second late, a little wrong and wobbly; when the
 * trick prompt shows in the air it presses the trick it shows first, missing one press in five. SLED_BOT=2 is its
 * control: a player who steers the wrong way from the arrow (it must do worse). */
#include "game.h"

extern float g_cue_arrow[MAX_PLAYERS], g_cue_trick[MAX_PLAYERS];
#define DELAY 20
static float hist[MAX_PLAYERS][DELAY], trick_hist[MAX_PLAYERS][DELAY];
static int head[MAX_PLAYERS];
static uint32_t rs = 0x2545f491u;
static float rnd(void) { rs ^= rs << 13, rs ^= rs >> 17, rs ^= rs << 5; return (float)(rs >> 8) / 16777216.0f; }

void bot_input(int i, sim_input *in) {
  const char *m = cw_test_env("SLED_BOT");
  int mode = m ? atoi(m) : 1;
  memset(in, 0, sizeof *in);
  hist[i][head[i]] = g_cue_arrow[i];
  trick_hist[i][head[i]] = g_cue_trick[i];
  head[i] = (head[i] + 1) % DELAY;
  float seen = hist[i][head[i]], trick = trick_hist[i][head[i]]; /* what the screen showed DELAY ticks ago */
  float steer = seen * (0.8f + 0.4f * rnd()) + (rnd() - 0.5f) * 0.3f;
  if (mode == 2) steer = -steer * 1.5f;
  in->steer = steer > 1 ? 1 : steer < -1 ? -1 : steer;
  in->tuck = fabsf(seen) < 0.3f;
  if (trick > 0.5f && rnd() < 0.08f) in->spin = true;
}
