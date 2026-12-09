/* Sound (tools/make-audio.mjs makes every file): the music of each screen (our own arrangements of public-domain
 * carols) and an effect for every moment: a piece landing (a soft thump, harder from higher), a turn, a piece
 * crumbling off the board, the icing (a squeeze), a piping bag caught, candy, a roof, the mixer's hum, the judges'
 * cards and stars, cheers. With several people each one's effects lean toward their side of the screen. */
#include "game.h"

static const char *const FILES[SND_COUNT] = { "land", "thud", "turn", "crumble", "ice", "got_icing", "candy", "roof", "mixer", "star", "card", "cheer",
                                              "aww", "slide", "whoosh", "tick", "fanfare" };
static const char *const UI_FILES[5] = { "ui_move", "ui_select", "ui_back", "count", "go" };
static cw_sound S[SND_COUNT], UI[5], MUS[4];
static cw_voice v_music, v_mixer;
static int music_now = -1;

void audio_init(void) {
  char p[64];
  for (int i = 0; i < SND_COUNT; i++) {
    snprintf(p, sizeof p, "audio/%s.ogg", FILES[i]);
    S[i] = cw_sound_load(p, NULL);
  }
  for (int i = 0; i < 5; i++) {
    snprintf(p, sizeof p, "audio/%s.ogg", UI_FILES[i]);
    UI[i] = cw_sound_load(p, NULL);
  }
  MUS[MUS_TITLE] = cw_sound_load("audio/music_title.ogg", NULL);
  MUS[MUS_PLAY] = cw_sound_load("audio/music_play.ogg", NULL);
  MUS[MUS_RESULTS] = cw_sound_load("audio/music_results.ogg", NULL);
  audio_music(MUS_TITLE);
}

void audio_play(int which, float vol, float pitch) {
  if (which < 0 || which >= SND_COUNT) return;
  cw_audio_play(S[which], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch });
}
static void play_pan(int which, float vol, float pitch, float pan) {
  cw_audio_play(S[which], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch, .pan = pan });
}

void audio_music(int which) {
  if (which == music_now) return;
  if (cw_voice_is_playing(v_music)) cw_voice_stop(v_music, 0.6f);
  music_now = which;
  if (which > MUS_NONE) v_music = cw_audio_play(MUS[which], &(cw_play_desc){ .bus = cw_shell_music_bus(), .loop = true, .volume = 0.5f, .fade_in = 0.5f });
}

void audio_ui(int which) {
  if (which < 0 || which >= 5) return;
  cw_audio_play(UI[which], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = which >= UI_COUNT ? 0.75f : 0.55f });
}

void audio_events(const sim_game *g) {
  /* the countdown's beeps on 3, 2, 1 */
  if (g->state == R_COUNT) {
    int t = (int)(g->count_t * 60 + 0.5f);
    if (t == 1 || t == 60 || t == 120) audio_ui(UI_COUNT);
  }
  if (g->state == R_PLAY && g->time_left < 10.05f && g->time_left > 0 && fmodf(g->time_left, 1.0f) > 1 - TICK * 1.01f) audio_play(SND_TICK, 0.45f, 1);
  for (int s = 0; s < g->seats; s++) {
    const sim_seat *st = &g->s[s];
    uint32_t e = st->events;
    if (!e) continue;
    bool person = st->human;
    float pan = g->mode == MODE_TOGETHER ? 0 : ((float)st->board - (float)(g->boards - 1) * 0.5f) * 0.4f;
    float k = person ? 1.0f : 0.45f;
    if (e & EV_LAND) play_pan(e & EV_BIG_LAND ? SND_THUD : SND_LAND, 0.7f * k, 0.9f + 0.05f * (float)(st->placed % 5), pan);
    if (e & EV_TURN) play_pan(SND_TURN, 0.4f * k, 1, pan);
    if (e & EV_LOST) play_pan(SND_CRUMBLE, 0.8f * k, 1, pan), play_pan(SND_AWW, 0.5f * k, 1 + 0.05f * (float)s, pan);
    if (e & EV_ICED) play_pan(SND_ICE, 0.8f * k, 1, pan);
    if (e & EV_ICING_GOT) play_pan(SND_GOT_ICING, 0.8f * k, 1, pan);
    if (e & EV_CANDY) play_pan(SND_CANDY, 0.7f * k, 1 + 0.04f * (float)(st->candy_placed % 5), pan);
    if (e & EV_ROOF) play_pan(SND_ROOF, 0.8f * k, 1, pan), play_pan(SND_CHEER, 0.5f * k, 1.1f, pan);
    if ((e & EV_SPAWN) && person) play_pan(SND_WHOOSH, 0.25f, 1, pan);
  }
  for (int b = 0; b < g->boards; b++)
    if (g->b[b].events & EV_SLIDE) {
      static int cool;
      if (cool-- <= 0) play_pan(SND_SLIDE, 0.35f, 1, 0), cool = 30;
    }
  /* the mixer's hum, swelling as it starts to shake */
  if (g->mixer_on && !cw_voice_is_playing(v_mixer)) v_mixer = cw_audio_play(S[SND_MIXER], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .loop = true, .volume = 0.01f });
  if (cw_voice_is_playing(v_mixer)) {
    if (!g->mixer_on) cw_voice_stop(v_mixer, 0.3f);
    else cw_voice_set_volume(v_mixer, g->mixer_on == 2 ? 0.75f : 0.3f), cw_voice_set_pitch(v_mixer, g->mixer_on == 2 ? 1.2f : 0.8f);
  }
}

void audio_quiet(void) {
  if (cw_voice_is_playing(v_mixer)) cw_voice_stop(v_mixer, 0.3f);
}
