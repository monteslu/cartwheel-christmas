/* Sound (tools/make-audio.mjs makes every file): the music of each screen, the sleigh bells and the hiss of the
 * runners that follow each person's speed, and an effect for every moment a person's sled has (presents, gates,
 * jumps, tricks, snowmen, the countdown, the finish). With several people the effects of each are panned toward
 * their side of the screen. */
#include "game.h"

enum { S_BELLS, S_SNOW, S_PRESENT, S_GATE, S_POOF, S_LAND, S_LAUNCH, S_TRICK, S_TRICK_LAND, S_WOBBLE, S_BUMP, S_COUNT, S_GO, S_FINISH,
       S_UI_MOVE, S_UI_SELECT, S_UI_BACK, S_BERM, S_COUNTN };
static const char *const FILES[S_COUNTN] = { "bells_loop", "snow_loop", "present", "gate", "poof", "land", "launch", "trick", "trick_land", "wobble", "bump",
                                             "count", "go", "finish", "ui_move", "ui_select", "ui_back", "berm" };
static cw_sound S[S_COUNTN], MUS[4];
static cw_voice v_bells[MAX_PLAYERS], v_snow[MAX_PLAYERS], v_music;
static int music_now = -1;

void audio_init(void) {
  char p[64];
  for (int i = 0; i < S_COUNTN; i++) {
    snprintf(p, sizeof p, "audio/%s.ogg", FILES[i]);
    S[i] = cw_sound_load(p, NULL);
  }
  MUS[MUS_TITLE] = cw_sound_load("audio/music_title.ogg", NULL);
  MUS[MUS_RACE] = cw_sound_load("audio/music_race.ogg", NULL);
  MUS[MUS_RESULTS] = cw_sound_load("audio/music_results.ogg", NULL);
  audio_music(MUS_TITLE);
}

static void play(int s, float vol, float pitch, float pan) {
  cw_audio_play(S[s], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch, .pan = pan });
}

void audio_music(int which) {
  if (which == music_now) return;
  if (cw_voice_is_playing(v_music)) cw_voice_stop(v_music, 0.6f);
  music_now = which;
  if (which > MUS_NONE) v_music = cw_audio_play(MUS[which], &(cw_play_desc){ .bus = cw_shell_music_bus(), .loop = true, .volume = 0.55f, .fade_in = 0.5f });
}

void audio_ui(int which) {
  switch (which) {
    case UI_MOVE: play(S_UI_MOVE, 0.5f, 1, 0); break;
    case UI_SELECT: play(S_UI_SELECT, 0.6f, 1, 0); break;
    case UI_BACK: play(S_UI_BACK, 0.5f, 1, 0); break;
    case UI_COUNT: play(S_COUNT, 0.7f, 1, 0); break;
    case UI_GO: play(S_GO, 0.8f, 1, 0); break;
    case UI_CHEER: play(S_FINISH, 0.8f, 1, 0); break;
  }
}

void audio_events(const sim_race *R) {
  int n = GS.players;
  /* the countdown's beeps on 3, 2, 1 */
  if (R->state == RACE_COUNT && (R->ticks - 30) % 60 == 0 && R->ticks >= 30 && R->ticks < COUNT_TICKS) audio_ui(UI_COUNT);
  for (int i = 0; i < n; i++) {
    const sim_racer *r = &R->r[i];
    float pan = n == 1 ? 0 : (n == 2 ? (i ? 0.5f : -0.5f) : (i % 2 ? 0.5f : -0.5f));
    float k = 1.0f / (float)(n > 1 ? n : 1) + 0.25f;
    uint32_t e = r->ev;
    if (e & EV_PRESENT) play(S_PRESENT, 0.7f * k, 1 + 0.05f * (float)(r->presents % 4), pan);
    if (e & EV_GATE) play(S_GATE, 0.8f * k, 1, pan);
    if (e & EV_SNOWMAN) play(S_POOF, 0.9f * k, 1, pan);
    if (e & EV_LAUNCH) play(S_LAUNCH, 0.6f * k, 1, pan);
    if (e & EV_LAND) play(S_LAND, (0.5f + 0.2f * fminf(r->air_t, 2)) * k, 1, pan);
    if (e & EV_TRICK_START) play(S_TRICK, 0.5f * k, 1 + 0.08f * (float)r->tricks_air, pan);
    if ((e & EV_LAND) && r->tricks_air > 0 && !(e & EV_WOBBLE)) play(S_TRICK_LAND, 0.7f * k, 1, pan);
    if (e & EV_WOBBLE) play(S_WOBBLE, 0.6f * k, 1, pan);
    if (e & EV_BUMP) play(S_BUMP, 0.6f * k, 1, pan);
    if (e & EV_BERM) play(S_BERM, 0.4f * k, 1, pan);
    if (e & EV_FINISH) play(S_FINISH, 0.8f * k, 1, pan);
    if (e & EV_GOOD_START) play(S_PRESENT, 0.6f * k, 1.25f, pan);
    /* the bells and the runners, with speed */
    bool racing = R->state != RACE_LINEUP && !(r->finished && r->v < 1);
    float sp = fminf(r->v / 20.0f, 1.2f);
    float bells = racing ? sp * (r->air ? 0.5f : 1.0f) * 0.35f * k : 0, snow = racing && !r->air ? sp * 0.45f * k : 0;
    if (bells > 0.01f && !cw_voice_is_playing(v_bells[i])) v_bells[i] = cw_audio_play(S[S_BELLS], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .loop = true, .volume = 0.01f, .pan = pan });
    if (snow > 0.01f && !cw_voice_is_playing(v_snow[i])) v_snow[i] = cw_audio_play(S[S_SNOW], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .loop = true, .volume = 0.01f, .pan = pan });
    if (cw_voice_is_playing(v_bells[i])) cw_voice_set_volume(v_bells[i], bells), cw_voice_set_pitch(v_bells[i], 0.8f + 0.5f * sp);
    if (cw_voice_is_playing(v_snow[i])) cw_voice_set_volume(v_snow[i], snow), cw_voice_set_pitch(v_snow[i], 0.7f + 0.6f * sp);
  }
  for (int i = n; i < MAX_PLAYERS; i++) {
    if (cw_voice_is_playing(v_bells[i])) cw_voice_stop(v_bells[i], 0.2f);
    if (cw_voice_is_playing(v_snow[i])) cw_voice_stop(v_snow[i], 0.2f);
  }
}

/* quiet the loops (results, title) */
void audio_quiet(void);
void audio_quiet(void) {
  for (int i = 0; i < MAX_PLAYERS; i++) {
    if (cw_voice_is_playing(v_bells[i])) cw_voice_stop(v_bells[i], 0.4f);
    if (cw_voice_is_playing(v_snow[i])) cw_voice_stop(v_snow[i], 0.4f);
  }
}
