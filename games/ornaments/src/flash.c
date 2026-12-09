/* The flash meters: every effect that changes the light on screen feeds the value it draws each frame; a flash is a
 * pair of opposing changes of 0.1 or more, and the meter keeps the most flashes in any one second (fl.<name>_peak).
 * tests/ornaments-flash.mjs holds each to at most 3 a second; ORN_STROBE=1 (its control) turns each effect into an
 * 8 Hz strobe, which must fail. */
#include "game.h"

void flash_init(flash_meter *m, const char *name) {
  memset(m, 0, sizeof *m);
  m->name = name;
  char f[48];
  snprintf(f, sizeof f, "fl.%s_flashes", name);
  cw_debug_i32(cw_strdup(f, CW_MEM_GAME), &m->flashes);
  snprintf(f, sizeof f, "fl.%s_peak", name);
  cw_debug_i32(cw_strdup(f, CW_MEM_GAME), &m->peak);
}

/* returns the value to draw (the control's strobe when switched on) */
float flash_feed(flash_meter *m, float v) {
  if (!m->env_read && cw_frame_index() >= 3) { const char *s = cw_test_env("ORN_STROBE"); m->strobe = s && atoi(s) != 0, m->env_read = true; } /* (the test switches arrive with frame 2) */
  if (m->strobe) m->tick++;
  if (m->strobe) v = ((m->tick / 4) % 2) ? 1.0f : 0.0f;
  float dv = v - m->last;
  int dir = dv > 0.1f ? 1 : dv < -0.1f ? -1 : 0;
  int flash = 0;
  if (dir) {
    if (m->dir && dir != m->dir) flash = 1;
    m->dir = dir;
    m->last = v;
  }
  m->window[m->wi] = flash;
  m->wi = (m->wi + 1) % 60;
  if (flash) m->flashes++;
  int n = 0;
  for (int k = 0; k < 60; k++) n += m->window[k];
  if (n > m->peak) m->peak = n;
  return v;
}
