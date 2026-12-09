/* Sound (tools/make-audio.mjs makes every file): the music of each screen, a sound for everything a kid does (a piece
 * laid, taken back, a switch thrown, a crate, nothing fits) panned toward where they are on the board, and the
 * train's own: a chuff on each beat of the drivers, the whistle, a question toot when it waits at the end of the
 * track, the bridge's rumble, the tunnel's whoosh, a wagon's clank, the fanfare at the station. */
#include "game.h"

enum { S_PLACE, S_TAKE, S_CANT, S_SWITCH, S_CRATE, S_COUPLE, S_WHISTLE, S_ASK, S_CHUFF, S_BRIDGE, S_TUNNEL, S_ARRIVE, S_SAD, S_STAR,
       S_COUNT, S_UI_MOVE, S_UI_SELECT, S_UI_BACK, S_STEP, S_N };
static const char *const FILES[S_N] = { "place", "take", "cant", "switch", "crate", "couple", "whistle", "ask", "chuff", "bridge", "tunnel",
                                        "arrive", "sad", "star", "count", "ui_move", "ui_select", "ui_back", "step" };
static cw_sound S[S_N], MUS[4];
static cw_voice v_music;
static int music_now = -1;
static float chuff_d;

void audio_init(void) {
  char p[64];
  for (int i = 0; i < S_N; i++) {
    snprintf(p, sizeof p, "audio/%s.ogg", FILES[i]);
    S[i] = cw_sound_load(p, NULL);
  }
  MUS[MUS_TITLE] = cw_sound_load("audio/music_title.ogg", NULL);
  MUS[MUS_PLAY] = cw_sound_load("audio/music_play.ogg", NULL);
  MUS[MUS_END] = cw_sound_load("audio/music_end.ogg", NULL);
  audio_music(MUS_TITLE);
}

static void play(int s, float vol, float pitch, float pan) {
  cw_audio_play(S[s], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch, .pan = pan });
}

void audio_music(int which) {
  if (which == music_now) return;
  if (cw_voice_is_playing(v_music)) cw_voice_stop(v_music, 0.6f);
  music_now = which;
  if (which > MUS_NONE) v_music = cw_audio_play(MUS[which], &(cw_play_desc){ .bus = cw_shell_music_bus(), .loop = true, .volume = which == MUS_PLAY ? 0.42f : 0.55f, .fade_in = 0.5f });
}

void audio_ui(int which) {
  switch (which) {
    case UI_MOVE: play(S_UI_MOVE, 0.5f, 1, 0); break;
    case UI_SELECT: play(S_UI_SELECT, 0.6f, 1, 0); break;
    case UI_BACK: play(S_UI_BACK, 0.5f, 1, 0); break;
    case UI_COUNT: play(S_COUNT, 0.6f, 1, 0); break;
    case UI_GO: play(S_WHISTLE, 0.75f, 1, 0); break;
    case UI_STAR: play(S_STAR, 0.7f, 1, 0); break;
    case UI_CHEER: play(S_ARRIVE, 0.85f, 1, 0); break;
    case UI_SAD: play(S_SAD, 0.6f, 1, 0); break;
  }
}

void audio_quiet(void) { chuff_d = 0; }

/* a sound's pan from where it happens across the view (-1 left, 1 right) */
static float pan_of(float x, const sim_game *G) {
  float l = (float)G->view_c * TILE, w = (float)VIEW_COLS * TILE;
  return clampf(((x - l) / w - 0.5f) * 1.4f, -0.8f, 0.8f);
}

void audio_events(const sim_game *G) {
  for (int i = 0; i < SEATS; i++) {
    const sim_seat *s = &G->s[i];
    uint32_t e = s->ev;
    if (!e) continue;
    float pan = pan_of(((float)s->c + 0.5f) * TILE, G);
    float k = i < G->seats ? 1.0f : 0.6f; /* the computer kids a little quieter */
    if (e & EV_PLACE) play(S_PLACE, 0.75f * k, 0.95f + 0.04f * (float)(s->placed % 4), pan);
    if (e & EV_TAKE) play(S_TAKE, 0.6f * k, 1, pan);
    if (e & EV_SWITCH) play(S_SWITCH, 0.8f * k, 1, pan);
    if (e & EV_BUNDLE) play(S_CRATE, 0.75f * k, 1, pan);
    if ((e & EV_CANT) && i < G->seats) play(S_CANT, 0.5f, 1, pan);
    if (e & EV_WHISTLE) play(S_WHISTLE, 0.7f, 1, pan_of(train3d_engine_pos().x, G));
  }
  uint32_t t = G->tev;
  float tp = pan_of(train3d_engine_pos().x, G);
  if (t & TE_COUPLE) play(S_COUPLE, 0.85f, 1, tp);
  if (t & TE_STOP) play(S_ASK, 0.6f, 1, tp);
  if (t & TE_BRIDGE) play(S_BRIDGE, 0.55f, 1, tp);
  if (t & TE_TUNNEL) play(S_TUNNEL, 0.6f, 1, tp);
  if (t & TE_ARRIVE) play(S_ARRIVE, 0.9f, 1, tp);
  if (t & TE_OUT) play(S_SAD, 0.6f, 1, tp);
  /* a chuff each quarter turn of the drivers */
  if (G->state == RS_RUN && G->v > 0.2f) {
    chuff_d += G->v * TICK;
    if (chuff_d > 0.57f) chuff_d = 0, play(S_CHUFF, 0.18f + 0.06f * G->v, 0.9f + 0.05f * G->v, tp);
  }
}
