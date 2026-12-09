/* A carol playing (game.h), on the audio clock: beatsync's method (even-more-cartwheel-examples, MIT, same author).
 *
 * The five stems (the band and the four parts, assets/audio/<carol>_band.ogg, _p0.._p3.ogg) start on one mixer frame
 * (cw_play_desc.start_frame), so they stay sample-locked. The song clock is the band's cw_voice_frames_played over its
 * rate: exact to the sample as of the last mixed block, so between blocks it runs on by the tick's time and is pulled
 * a little toward the audio at each new block (a jump past RESYNC_MS snaps it). Before the song starts it counts the
 * mixer's frames up to the start frame, so the count-in runs smoothly into the song.
 *
 * Each part has a bus: sung, it plays at full; missed, it drops to MISS_LEVEL with a low-pass and comes back at the
 * next note sung (a caroler who stops singing is heard to stop). */
#include "game.h"

#define RESYNC_MS 120.0
#define PULL 0.12
#define MISS_LEVEL 0.18f
#define NSTEMS (NP + 1)

static struct {
  cw_bus song_bus, part_bus[NP];
  int lp[NP];
  cw_sound snd[NSTEMS];
  cw_voice v[NSTEMS];
  int song;
  int64_t start_frame;
  int rate;
  double clock, raw;
  int64_t last_seen;
  bool playing, paused, ended, started;
  float level[NP], want[NP], vol, vol_want, vol_rate;
  float cut[NP];
} M;

void music_init(void) {
  M.song_bus = cw_bus_create("carol", cw_shell_music_bus());
  static const char *const N[NP] = { "melody", "harmony", "bells", "low" };
  for (int p = 0; p < NP; p++) {
    M.part_bus[p] = cw_bus_create(N[p], M.song_bus);
    M.lp[p] = cw_bus_add_fx(M.part_bus[p], &(cw_fx_desc){ .type = CW_FX_LOWPASS, .filter = { .cutoff_hz = 20000 } });
    cw_bus_set_fx_bypass(M.part_bus[p], M.lp[p], true);
    M.level[p] = M.want[p] = 1, M.cut[p] = 20000;
  }
  M.song = -1;
  M.vol = M.vol_want = 1;
}

static struct { bool on; int song, lead_ms; float volume; } pending;
void music_stop(float fade_s) {
  for (int t = 0; t < NSTEMS; t++) cw_voice_stop(M.v[t], fade_s); /* (the handles kept: a new carol waits for them to end) */
  M.playing = false;
  pending.on = false;
}

/* A carol's five stems are five streams: the old carol's must be gone before the new one's start (the mixer streams
 * only so many at once), so a play while the last carol's voices are still fading waits for them (music_tick) */
static bool any_voice(void) {
  for (int t = 0; t < NSTEMS; t++)
    if (M.v[t].id && cw_voice_is_playing(M.v[t])) return true;
  return false;
}
static void play_now(int song, int lead_ms, float volume);
void music_play(int song, int lead_ms, float volume) {
  if (any_voice()) {
    for (int t = 0; t < NSTEMS; t++) cw_voice_stop(M.v[t], 0.02f);
    M.playing = false;
    pending.on = true, pending.song = song, pending.lead_ms = lead_ms, pending.volume = volume;
    M.clock = M.raw = -(double)lead_ms - 100; /* (the count-in shows from the start) */
    return;
  }
  play_now(song, lead_ms, volume);
}
static void play_now(int song, int lead_ms, float volume) {
  pending.on = false;
  for (int t = 0; t < NSTEMS; t++) M.v[t] = (cw_voice){ 0 };
  if (song < 0 || song >= CN_SONGS) song = 0;
  if (M.song != song) {
    for (int t = 0; t < NSTEMS; t++) {
      cw_sound_free(M.snd[t]);
      char path[64];
      if (t == 0) snprintf(path, sizeof path, "audio/%s_band.ogg", CN_SONG[song].id);
      else snprintf(path, sizeof path, "audio/%s_p%d.ogg", CN_SONG[song].id, t - 1);
      M.snd[t] = cw_sound_load(path, &(cw_sound_desc){ .mode = CW_SOUND_STREAM });
      if (!M.snd[t].id) CW_FATAL("carols: %s did not load", path);
    }
    M.song = song;
  }
  int mix = cw_audio_sample_rate() > 0 ? cw_audio_sample_rate() : 48000;
  M.rate = cw_sound_source_rate(M.snd[0]);
  if (M.rate <= 0) M.rate = mix;
  int64_t lead = (int64_t)lead_ms * mix / 1000;
  if (lead < 4 * CW_AUDIO_BLOCK) lead = 4 * CW_AUDIO_BLOCK;
  M.start_frame = cw_audio_mixed_frames() + lead;
  for (int p = 0; p < NP; p++) {
    M.level[p] = M.want[p] = 1, M.cut[p] = 20000;
    cw_bus_set_volume(M.part_bus[p], 1);
    cw_bus_set_fx_bypass(M.part_bus[p], M.lp[p], true);
  }
  M.vol = M.vol_want = volume;
  cw_bus_set_volume(M.song_bus, volume);
  static const float PAN[NP] = { -0.35f, -0.12f, 0.12f, 0.35f };
  for (int t = 0; t < NSTEMS; t++)
    M.v[t] = cw_audio_play(M.snd[t], &(cw_play_desc){ .bus = t == 0 ? M.song_bus : M.part_bus[t - 1], .start_frame = M.start_frame, .priority = 10,
                                                      .volume = 1, .pan = t == 0 ? 0 : PAN[t - 1] });
  M.clock = M.raw = -(double)lead * 1000 / mix;
  M.last_seen = -1;
  M.playing = true;
  M.paused = M.ended = M.started = false;
}

void music_pause(bool paused) {
  if (!M.playing || paused == M.paused) return;
  M.paused = paused;
  for (int t = 0; t < NSTEMS; t++) cw_voice_set_paused(M.v[t], paused);
}

void music_part(int p, float level) {
  if (p >= 0 && p < NP) M.want[p] = level;
}
void music_set_volume(float v, float seconds) {
  M.vol_want = v;
  M.vol_rate = seconds > 0 ? fabsf(M.vol - v) / seconds : 1000;
}

static int64_t audio_pos(double *ms) {
  int64_t fp = cw_voice_frames_played(M.v[0]);
  if (fp < 0) return -1;
  if (fp > 0) {
    M.started = true;
    *ms = (double)fp * 1000.0 / M.rate;
    return fp;
  }
  int mix = cw_audio_sample_rate() > 0 ? cw_audio_sample_rate() : 48000;
  int64_t mf = cw_audio_mixed_frames();
  *ms = (double)(mf - M.start_frame) * 1000.0 / mix;
  if (*ms > 0) *ms = 0;
  return -2 - mf;
}

void music_tick(float dt) {
  if (pending.on && !any_voice()) play_now(pending.song, pending.lead_ms, pending.volume);
  for (int p = 0; p < NP; p++) {
    float v = M.level[p], t = M.want[p];
    v = t < v ? fmaxf(t, v - dt / 0.12f) : fminf(t, v + dt / 0.03f);
    if (v != M.level[p]) {
      M.level[p] = v;
      cw_bus_set_volume(M.part_bus[p], MISS_LEVEL + (1 - MISS_LEVEL) * v);
      float cut = 700.0f * powf(20000.0f / 700.0f, v);
      bool open = cut > 19000;
      cw_bus_set_fx_bypass(M.part_bus[p], M.lp[p], open);
      if (!open) cw_bus_set_fx(M.part_bus[p], M.lp[p], &(cw_fx_desc){ .type = CW_FX_LOWPASS, .filter = { .cutoff_hz = cut } });
    }
  }
  if (M.vol != M.vol_want) {
    float s = M.vol_rate * dt;
    M.vol = M.vol_want < M.vol ? fmaxf(M.vol_want, M.vol - s) : fminf(M.vol_want, M.vol + s);
    cw_bus_set_volume(M.song_bus, M.vol);
  }
  if (!M.playing || M.paused) return;
  M.clock += dt * 1000.0;
  double ms;
  int64_t pos = audio_pos(&ms);
  if (pos == -1) { M.ended = true; return; }
  M.raw = ms;
  if (pos != M.last_seen) {
    M.last_seen = pos;
    double err = ms - M.clock;
    if (fabs(err) > RESYNC_MS) M.clock = ms;
    else M.clock += err * PULL;
  }
}

double music_ms(void) { return M.clock; }
bool music_playing(void) { return M.playing && !M.ended; }

/* `solo <band|p0..p3|off>`: one stem alone (the sync check records a part by itself) */
static void cmd_solo(int argc, const char **argv, cw_reply *r) {
  int pick = -2;
  if (argc > 1 && !strcmp(argv[1], "off")) pick = -1;
  else if (argc > 1 && !strcmp(argv[1], "band")) pick = 0;
  else if (argc > 1 && argv[1][0] == 'p' && argv[1][1] >= '0' && argv[1][1] <= '3') pick = argv[1][1] - '0' + 1;
  if (pick == -2) { cw_reply_error(r, "usage: solo band|p0|p1|p2|p3|off"); return; }
  for (int t = 0; t < NSTEMS; t++) if (M.v[t].id) cw_voice_set_volume(M.v[t], pick < 0 || pick == t ? 1.0f : 0.0f);
  cw_reply_printf(r, "{\"solo\":\"%s\"}", argv[1]);
}
static int32_t d_raw;
void music_debug(void);
void music_debug(void) {
  cw_debug_command("solo", "solo band|p0|p1|p2|p3|off: hear one stem alone (the sync check)", cmd_solo);
  cw_debug_i32("music.raw_ms", &d_raw);
}
void music_debug_tick(void);
void music_debug_tick(void) { d_raw = (int32_t)M.raw; }
