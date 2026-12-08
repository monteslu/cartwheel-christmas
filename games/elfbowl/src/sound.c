/* elfbowl's sounds (sound.h) */
#include "sound.h"

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/shell.h"

static const char *const FILES[SND_COUNT] = {
  "sounds/clack.ogg", "sounds/gutter.ogg", "sounds/pinclack.ogg", "sounds/pinhit.ogg", "sounds/roll.ogg",
  "sounds/spare.ogg", "sounds/strike.ogg", "sounds/whee.ogg", "sounds/eek.ogg", "sounds/giggle.ogg", "sounds/yay.ogg", "sounds/aww.ogg",
  "sounds/boing.ogg", "sounds/hop.ogg", "sounds/star.ogg", "sounds/turn.ogg", "sounds/jingle.ogg", "music/workshop.ogg",
};
static cw_sound S[SND_COUNT];
static cw_voice roll, music;
int bw_sound_count[SND_COUNT];

void bw_sound_init(void) {
  for (int i = 0; i < SND_COUNT; i++) {
    int voices = i == SND_PINCLACK || i == SND_WHEE || i == SND_GIGGLE || i == SND_HOP ? 6 : i == SND_MUSIC ? 1 : 3;
    S[i] = cw_sound_load(FILES[i], &(cw_sound_desc){ .max_voices = voices, .loop = i == SND_MUSIC });
    if (CW_HANDLE_IS_NULL(S[i])) CW_FATAL("elfbowl: no sound %s", FILES[i]);
  }
}

void bw_sound_play(bw_snd s, float volume, float pitch) {
  bw_sound_count[s]++;
  cw_voice v = cw_audio_play(S[s], &(cw_play_desc){ .volume = volume, .pitch = pitch, .bus = cw_shell_sfx_bus() });
  if (s == SND_ROLL) roll = v;
}

void bw_sound_stop(bw_snd s) {
  if (s == SND_ROLL) cw_voice_stop(roll, 0.12f);
  if (s == SND_MUSIC) cw_voice_stop(music, 0.8f), music = (cw_voice){ 0 };
}

void bw_music(float volume) {
  if (!CW_HANDLE_IS_NULL(music)) {
    cw_voice_set_volume(music, volume);
    return;
  }
  bw_sound_count[SND_MUSIC]++;
  music = cw_audio_play(S[SND_MUSIC], &(cw_play_desc){ .volume = volume, .fade_in = 1.5f, .bus = cw_shell_music_bus() });
}
