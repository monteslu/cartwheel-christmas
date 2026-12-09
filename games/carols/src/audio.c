/* The sounds over the carol (tools/make-music.mjs makes every file): the menus, a house's star, the bells of a Together
 * chord every caroler sang, the cheer when a door opens, the cheer of the results. The singing itself is the carol's
 * part stems (music.c). */
#include "game.h"

enum { S_MOVE, S_SELECT, S_BACK, S_STAR, S_TOGETHER, S_DOOR, S_RESULTS, S_N };
static const char *const FILES[S_N] = { "ui_move", "ui_select", "ui_back", "star", "together", "door", "results" };
static cw_sound S[S_N];

void audio_init(void) {
  for (int i = 0; i < S_N; i++) {
    char p[64];
    snprintf(p, sizeof p, "audio/%s.ogg", FILES[i]);
    S[i] = cw_sound_load(p, NULL);
    if (!S[i].id) CW_FATAL("carols: %s did not load", p);
  }
}
static void play(int s, float vol) { cw_audio_play(S[s], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol }); }

void audio_ui(int which) {
  if (which == UI_MOVE) play(S_MOVE, 0.5f);
  else if (which == UI_SELECT) play(S_SELECT, 0.6f);
  else if (which == UI_BACK) play(S_BACK, 0.5f);
  else if (which == 10) play(S_RESULTS, 0.7f);
}

void audio_event(const cn_event *e) {
  switch (e->kind) {
    case EV_STAR: play(S_STAR, 0.45f); break;
    case EV_TOGETHER: play(S_TOGETHER, 0.3f); break;
    case EV_DOOR: play(S_DOOR, 0.6f); break;
    default: break;
  }
}
