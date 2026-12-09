/* Sound (tools/make-audio.mjs makes every file): the music of each screen and an effect for every moment of a tree
 * (the hook moving, a drop, a landing clink, a pop with glitter, a chain, a light stage, a lit tree, a swap, a bonk, the
 * bottom branch letting go). With several trees the effects of each are panned toward its side of the room, and the
 * computer kids' trees play softer than the people's. */
#include "game.h"

static const char *const FILES[SFX_N] = { "move", "drop", "land", "pop", "chain", "light", "lit", "swap", "bonk", "dump", "count", "go",
                                          "ui_move", "ui_select", "ui_back", "cheer" };
static cw_sound S[SFX_N], MUS[3];
static cw_voice v_music;
static int music_now = -2;

void audio_init(void) {
  char p[64];
  for (int i = 0; i < SFX_N; i++) {
    snprintf(p, sizeof p, "audio/%s.ogg", FILES[i]);
    S[i] = cw_sound_load(p, NULL);
  }
  MUS[MUS_TITLE] = cw_sound_load("audio/music_title.ogg", NULL);
  MUS[MUS_PLAY] = cw_sound_load("audio/music_play.ogg", NULL);
  MUS[MUS_RESULTS] = cw_sound_load("audio/music_results.ogg", NULL);
  audio_music(MUS_TITLE);
}

void audio_music(int which) {
  if (which == music_now) return;
  if (cw_voice_is_playing(v_music)) cw_voice_stop(v_music, 0.6f);
  music_now = which;
  if (which > MUS_NONE) v_music = cw_audio_play(MUS[which], &(cw_play_desc){ .bus = cw_shell_music_bus(), .loop = true, .volume = 0.5f, .fade_in = 0.5f });
}

void audio_sfx(int which, float vol, float pitch, int tree) {
  if (which < 0 || which >= SFX_N) return;
  float pan = 0;
  int n = GS.ph == PH_ATTRACT ? 2 : GS.trees;
  if (tree >= 0 && n > 1) pan = ((float)tree - (float)(n - 1) * 0.5f) / (float)(n - 1) * 0.8f;
  if (tree >= 0 && (GS.ph == PH_ATTRACT || tree >= GS.players)) vol *= GS.ph == PH_ATTRACT ? 0.25f : 0.55f;
  cw_audio_play(S[which], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch, .pan = pan });
}
