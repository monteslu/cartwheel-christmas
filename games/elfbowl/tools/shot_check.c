/* elfbowl_shot_check: the throw's rules without a window, for tests/elfbowl-rules.mjs (src/shot.c alone, so CI compiles
 * it with the system's C compiler before any build). One JSON line per check:
 *
 *   {"kind":"power", ...}  the throw button held for `frames` frames (60 a second) then let go, from the full throw's
 *                          floor and the helper's: the power let go at, the launch speed, whether it was in the sweet band
 *   {"kind":"nudge", ...}  the stick held right for 3 s, then left for 3 s, then right again: the spin wound and the
 *                          budget spent after each
 *   {"kind":"bend", ...}   where the nudge's bend takes a ball from the middle at the head pin, by the spin wound
 *
 * ELFBOWL_SHOT_BROKEN (elfbowl_shot_check_broken, the control): the release ignores the meter. */
#include <stdio.h>

#include "../src/bowl.h"
#include "../src/shot.h"

#define DT (1.0f / 60.0f)

int main(void) {
  static const int FRAMES[] = { 1, 3, 15, 30, 45, 60, 63, 80, 100, 126, 150 };
  for (int h = 0; h < 2; h++)
    for (int i = 0; i < (int)(sizeof FRAMES / sizeof FRAMES[0]); i++) {
      bw_shot s;
      bw_shot_reset(&s);
      bw_shot_charge_begin(&s, h ? BW_POWER_FLOOR_HELPER : BW_POWER_FLOOR);
      for (int k = 0; k < FRAMES[i]; k++) bw_shot_charge_tick(&s, DT);
      float fill = s.fill;
      bw_shot_charge_release(&s);
      float vx = 0, vz = 0;
      bool goes = bw_shot_launch(&s, &vx, &vz);
      printf("{\"kind\":\"power\",\"helper\":%d,\"frames\":%d,\"fill\":%.4f,\"power\":%.4f,\"speed\":%.1f,\"goes\":%s,\"sweet\":%s}\n", h, FRAMES[i], fill,
             s.power, goes ? vz : 0, goes ? "true" : "false", s.sweet ? "true" : "false");
    }
  bw_shot s;
  bw_shot_reset(&s);
  static const float LEGS[3] = { 1, -1, 1 };
  for (int l = 0; l < 3; l++) {
    for (int k = 0; k < 180; k++) bw_shot_nudge(&s, LEGS[l], DT);
    printf("{\"kind\":\"nudge\",\"leg\":%d,\"curve\":%.4f,\"used\":%.4f}\n", l, s.curve, s.nudge_used);
  }
  for (int c = -2; c <= 2; c++) {
    float curve = (float)c * 0.5f, end = BW_PIN_ROW_Z - BW_PIN_SPACING;
    printf("{\"kind\":\"bend\",\"curve\":%.2f,\"x\":%.2f,\"acc\":%.2f}\n", curve, bw_nudge_predict(0, BW_FOUL_Z + BW_BALL_R, 0, 2000, curve, end),
           bw_nudge_acc(curve, 2000));
  }
  return 0;
}
