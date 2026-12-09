/* sleigh: every sound and both songs, synthesised at start (no audio files). The songs are our own arrangements of
 * two traditional carols in the public domain: a music box plays the slow one on the title and the town map, and a
 * celesta, plucked bass, a soft pad and sleigh bells play the quick one over the streets. */
#include "audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/profile.h"
#include "cartwheel/shell.h"

#define RATE 32000
#define TAU 6.28318531f

static uint32_t nz = 0x1234567u;
static float noise(void) {
  nz = nz * 1664525u + 1013904223u;
  return (float)(nz >> 8) / 8388608.0f - 1.0f;
}
static float midi_hz(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }

typedef struct buf { float *s; int n; } buf;
static buf mk(float seconds) {
  buf b = { calloc((size_t)(seconds * RATE) + 1, sizeof(float)), (int)(seconds * RATE) };
  return b;
}

/* a bell-like note: a few partials, each decaying, the upper ones faster */
static void bell(buf *b, float at, float hz, float gain, float decay, float bright) {
  static const float P[5] = { 1.0f, 2.0f, 3.0f, 4.2f, 5.4f }, A[5] = { 1.0f, 0.45f, 0.18f, 0.12f, 0.06f };
  int i0 = (int)(at * RATE), len = (int)(decay * 5 * RATE);
  for (int k = 0; k < 5; k++) {
    float f = hz * P[k], a = A[k] * (k ? bright : 1.0f) * gain, d = decay / (1.0f + k * 0.8f);
    if (f > RATE * 0.45f) continue;
    for (int i = 0; i < len && i0 + i < b->n; i++) {
      float t = (float)i / RATE;
      float env = expf(-t / d) * fminf(1.0f, t * 400.0f);
      b->s[i0 + i] += a * env * sinf(TAU * f * t);
    }
  }
}
/* a plucked bass note */
static void pluck(buf *b, float at, float hz, float gain) {
  int i0 = (int)(at * RATE), len = (int)(0.6f * RATE);
  for (int i = 0; i < len && i0 + i < b->n; i++) {
    float t = (float)i / RATE, env = expf(-t / 0.22f) * fminf(1.0f, t * 300.0f);
    b->s[i0 + i] += gain * env * (sinf(TAU * hz * t) + 0.35f * sinf(TAU * 2 * hz * t) + 0.12f * sinf(TAU * 3 * hz * t));
  }
}
/* a soft pad chord: slow in, slow out */
static void pad(buf *b, float at, float len_s, const float *midi, int n, float gain) {
  int i0 = (int)(at * RATE), len = (int)(len_s * RATE);
  for (int i = 0; i < len && i0 + i < b->n; i++) {
    float t = (float)i / RATE, env = fminf(1.0f, t / 0.25f) * fminf(1.0f, (len_s - t) / 0.3f);
    float v = 0;
    for (int k = 0; k < n; k++) {
      float f = midi_hz(midi[k]);
      v += sinf(TAU * f * t) + 0.2f * sinf(TAU * f * 2.003f * t);
    }
    b->s[i0 + i] += gain * env * v / (float)n;
  }
}
/* a shake of sleigh bells: a cluster of high metallic partials and a little hiss */
static void jingle(buf *b, float at, float gain) {
  static const float F[6] = { 2637, 3520, 4186, 5274, 6272, 7040 };
  int i0 = (int)(at * RATE), len = (int)(0.25f * RATE);
  for (int k = 0; k < 6; k++)
    for (int i = 0; i < len && i0 + i < b->n; i++) {
      float t = (float)i / RATE, env = expf(-t / (0.05f + 0.01f * k)) * fminf(1.0f, t * 2000.0f);
      b->s[i0 + i] += gain * 0.12f * env * sinf(TAU * F[k] * (1.0f + 0.002f * k) * t + k);
    }
  float lp = 0;
  for (int i = 0; i < len / 2 && i0 + i < b->n; i++) {
    float t = (float)i / RATE, x = noise();
    lp += (x - lp) * 0.6f;
    b->s[i0 + i] += gain * 0.08f * (x - lp) * expf(-t / 0.03f);
  }
}

static void normalize(buf *b, float peak) {
  float m = 1e-6f;
  for (int i = 0; i < b->n; i++) m = fmaxf(m, fabsf(b->s[i]));
  for (int i = 0; i < b->n; i++) b->s[i] *= peak / m;
}
static cw_sound to_sound(buf *b, bool loop) {
  cw_sound s = cw_sound_from_pcm(b->s, b->n, 1, RATE, NULL);
  if (loop) cw_sound_set_loop(s, true, 0, 0);
  free(b->s);
  b->s = NULL;
  return s;
}

/* ── the songs ──────────────────────────────────────────────────────── */

typedef struct note { float midi, beats; } note;

/* the quick carol (1857, public domain), its chorus in G: melody, then the chord of each bar */
static const note QUICK[] = {
  { 71, 1 }, { 71, 1 }, { 71, 2 }, { 71, 1 }, { 71, 1 }, { 71, 2 }, { 71, 1 }, { 74, 1 }, { 67, 1.5f }, { 69, 0.5f }, { 71, 4 },
  { 72, 1 }, { 72, 1 }, { 72, 1.5f }, { 72, 0.5f }, { 72, 1 }, { 71, 1 }, { 71, 1 }, { 71, 0.5f }, { 71, 0.5f },
  { 71, 1 }, { 69, 1 }, { 69, 1 }, { 71, 1 }, { 69, 2 }, { 74, 2 },
  { 71, 1 }, { 71, 1 }, { 71, 2 }, { 71, 1 }, { 71, 1 }, { 71, 2 }, { 71, 1 }, { 74, 1 }, { 67, 1.5f }, { 69, 0.5f }, { 71, 4 },
  { 72, 1 }, { 72, 1 }, { 72, 1.5f }, { 72, 0.5f }, { 72, 1 }, { 71, 1 }, { 71, 1 }, { 71, 0.5f }, { 71, 0.5f },
  { 74, 1 }, { 74, 1 }, { 72, 1 }, { 69, 1 }, { 67, 4 },
};
static const int QUICK_CHORDS[16] = { 0, 0, 0, 0, 1, 0, 3, 2, 0, 0, 0, 0, 1, 0, 2, 0 }; /* G C D A */
/* the slow carol (traditional), in G and three-four: a pickup, then eight bars */
static const note SLOW[] = {
  { 62, 1 }, { 67, 1 }, { 67, 0.5f }, { 69, 0.5f }, { 67, 0.5f }, { 66, 0.5f }, { 64, 1 }, { 64, 1 }, { 64, 1 },
  { 69, 1 }, { 69, 0.5f }, { 71, 0.5f }, { 69, 0.5f }, { 67, 0.5f }, { 66, 1 }, { 62, 1 }, { 62, 1 },
  { 71, 1 }, { 71, 0.5f }, { 72, 0.5f }, { 71, 0.5f }, { 69, 0.5f }, { 67, 1 }, { 64, 1 }, { 62, 0.5f }, { 62, 0.5f },
  { 64, 1 }, { 69, 1 }, { 66, 1 }, { 67, 2 },
};
static const int SLOW_CHORDS[8] = { 0, 1, 3, 2, 4, 5, 2, 0 }; /* G C A D B Em D G */

static const float CHORD[6][3] = { { 55, 59, 62 }, { 60, 64, 67 }, { 62, 66, 69 }, { 57, 61, 64 }, { 59, 63, 66 }, { 52, 55, 59 } };
static const float ROOT[6] = { 43, 48, 50, 45, 47, 40 };

/* A song is made in pieces (its buffer, each note of the tune, each bar of the accompaniment, the end), so that
 * audio_init_step can spread it over the loading screen's frames: the same pieces in the same order as one go. */
#define QUICK_BPM 132
#define QUICK_BARS 16
#define QUICK_NOTES ((int)(sizeof QUICK / sizeof QUICK[0]))
static buf quick_begin(void) {
  float bpm = QUICK_BPM, beat = 60.0f / bpm;
  int bars = QUICK_BARS;
  return mk(bars * 4 * beat + 0.02f);
}
static void quick_note(buf *bp, float *tp, int i) {
  buf b = *bp;
  float t = *tp, bpm = QUICK_BPM, beat = 60.0f / bpm;
  {
    bell(&b, t, midi_hz(QUICK[i].midi + 12), 0.34f, 0.55f, 0.8f);
    bell(&b, t, midi_hz(QUICK[i].midi), 0.18f, 0.4f, 0.3f);
    t += QUICK[i].beats * beat;
  }
  *tp = t;
}
static void quick_bar(buf *bp, int bar) {
  buf b = *bp;
  float bpm = QUICK_BPM, beat = 60.0f / bpm;
  {
    int c = QUICK_CHORDS[bar];
    float at = bar * 4 * beat;
    pad(&b, at, 4 * beat, CHORD[c], 3, 0.07f);
    /* oom-pah bass: root, fifth */
    pluck(&b, at, midi_hz(ROOT[c]), 0.32f);
    pluck(&b, at + 2 * beat, midi_hz(ROOT[c] + 7), 0.26f);
    for (int k = 0; k < 4; k++) bell(&b, at + (k + 0.5f) * beat, midi_hz(CHORD[c][k % 3] + 12), 0.06f, 0.18f, 0.5f);
    for (int k = 0; k < 8; k++) jingle(&b, at + k * 0.5f * beat, k % 2 ? 0.5f : 0.9f);
  }
}
static cw_sound quick_end(buf *bp) {
  normalize(bp, 0.75f);
  return to_sound(bp, true);
}
#define SLOW_BPM 96
#define SLOW_BARS 8
#define SLOW_NOTES ((int)(sizeof SLOW / sizeof SLOW[0]))
static buf slow_begin(void) {
  float bpm = SLOW_BPM, beat = 60.0f / bpm;
  int bars = SLOW_BARS;
  return mk((bars * 3 + 1) * beat + 1.5f);
}
static void slow_note(buf *bp, float *tp, int i) {
  buf b = *bp;
  float t = *tp, bpm = SLOW_BPM, beat = 60.0f / bpm;
  {
    bell(&b, t, midi_hz(SLOW[i].midi + 12), 0.4f, 0.9f, 0.6f);
    t += SLOW[i].beats * beat;
  }
  *tp = t;
}
static void slow_bar(buf *bp, int bar) {
  buf b = *bp;
  float bpm = SLOW_BPM, beat = 60.0f / bpm;
  {
    int c = SLOW_CHORDS[bar];
    float at = (1 + bar * 3) * beat;
    pad(&b, at, 3 * beat, CHORD[c], 3, 0.09f);
    pluck(&b, at, midi_hz(ROOT[c]), 0.2f);
    for (int k = 1; k < 3; k++) bell(&b, at + k * beat, midi_hz(CHORD[c][k] + 12), 0.08f, 0.5f, 0.4f);
  }
}
static cw_sound slow_end(buf *bp) {
  normalize(bp, 0.6f);
  return to_sound(bp, true);
}

/* ── effects ────────────────────────────────────────────────────────── */

static cw_sound sfx_drop, sfx_chime[12], sfx_door, sfx_poof, sfx_honk, sfx_boing, sfx_cloud, sfx_star, sfx_tree, sfx_done, sfx_bells,
  sfx_stocking, sfx_move, sfx_select, sfx_back;
static cw_sound music_quick, music_slow;
static cw_voice music_voice, bells_voice;
static int music_now = -1;

static cw_sound make_drop(void) {
  buf b = mk(0.3f);
  float ph = 0;
  for (int i = 0; i < b.n; i++) {
    float t = (float)i / RATE, f = 900 - 1600 * t;
    ph += TAU * f / RATE;
    b.s[i] = 0.3f * sinf(ph) * expf(-t / 0.1f) * fminf(1, t * 300);
  }
  jingle(&b, 0, 0.6f);
  normalize(&b, 0.5f);
  return to_sound(&b, false);
}
static cw_sound make_chime(int step, bool sparkle) {
  static const int PENTA[5] = { 0, 2, 4, 7, 9 };
  float m = 84 + 12 * (step / 5) + PENTA[step % 5];
  buf b = mk(1.6f);
  bell(&b, 0, midi_hz(m), 0.5f, 0.6f, 0.7f);
  if (sparkle) {
    bell(&b, 0.07f, midi_hz(m + 4), 0.25f, 0.4f, 0.6f);
    bell(&b, 0.14f, midi_hz(m + 7), 0.25f, 0.4f, 0.6f);
  }
  normalize(&b, 0.55f);
  return to_sound(&b, false);
}
static cw_sound make_noise_puff(float seconds, float cutoff, float gain) {
  buf b = mk(seconds);
  float lp = 0;
  for (int i = 0; i < b.n; i++) {
    float t = (float)i / RATE;
    lp += (noise() - lp) * cutoff;
    b.s[i] = lp * expf(-t / (seconds * 0.3f)) * fminf(1, t * 200);
  }
  normalize(&b, gain);
  return to_sound(&b, false);
}
static cw_sound make_honk(void) {
  buf b = mk(0.7f);
  for (int h = 0; h < 2; h++) {
    float at = h * 0.28f, ph = 0, lp = 0;
    for (int i = 0; i < (int)(0.22f * RATE); i++) {
      float t = (float)i / RATE, f = 420 - 80 * t / 0.22f;
      ph += f / RATE;
      float saw = 2 * (ph - floorf(ph)) - 1;
      lp += (saw - lp) * 0.18f;
      int j = (int)(at * RATE) + i;
      if (j < b.n) b.s[j] += lp * sinf(3.14159265f * t / 0.22f);
    }
  }
  normalize(&b, 0.4f);
  return to_sound(&b, false);
}
static cw_sound make_boing(void) {
  buf b = mk(0.6f);
  float ph = 0;
  for (int i = 0; i < b.n; i++) {
    float t = (float)i / RATE, f = 220 + 160 * sinf(t * 30) * expf(-t / 0.2f) + 120 * t;
    ph += TAU * f / RATE;
    b.s[i] = sinf(ph) * expf(-t / 0.18f) * fminf(1, t * 300);
  }
  jingle(&b, 0.02f, 0.8f);
  normalize(&b, 0.45f);
  return to_sound(&b, false);
}
static cw_sound make_arp(const float *m, int n, float step, float gain) {
  buf b = mk(step * n + 1.2f);
  for (int i = 0; i < n; i++) bell(&b, i * step, midi_hz(m[i]), 0.4f, 0.6f, 0.7f);
  normalize(&b, gain);
  return to_sound(&b, false);
}
static cw_sound make_bells_loop(void) {
  float beat = 60.0f / 132;
  buf b = mk(beat * 4);
  for (int k = 0; k < 8; k++) jingle(&b, k * 0.5f * beat, k % 2 ? 0.45f : 0.8f);
  normalize(&b, 0.5f);
  return to_sound(&b, true);
}
static cw_sound make_blip(float hz, float hz2, float s) {
  buf b = mk(s);
  float ph = 0;
  for (int i = 0; i < b.n; i++) {
    float t = (float)i / RATE, f = hz + (hz2 - hz) * t / s;
    ph += TAU * f / RATE;
    b.s[i] = sinf(ph) * (1 - t / s) * fminf(1, t * 400);
  }
  normalize(&b, 0.3f);
  return to_sound(&b, false);
}

/* the effects, one a piece of audio_init_step, in the order they were always made (noise() runs on through them) */
static const float STAR[] = { 84, 88, 91, 96 }, TREE[] = { 72, 76, 79, 84, 88, 91, 96, 100 }, DONE[] = { 67, 71, 74, 79, 83, 86, 91 },
                   STOCK[] = { 79, 86 };
enum { SFX_COUNT = 1 + 12 + 13 };
static void make_sfx(int k) {
  if (k == 0) sfx_drop = make_drop();
  else if (k < 13) sfx_chime[k - 1] = make_chime(k - 1, k - 1 >= 3);
  else switch (k - 13) {
    case 0: sfx_door = make_chime(0, false); break;
    case 1: sfx_poof = make_noise_puff(0.35f, 0.08f, 0.25f); break;
    case 2: sfx_honk = make_honk(); break;
    case 3: sfx_boing = make_boing(); break;
    case 4: sfx_cloud = make_noise_puff(0.9f, 0.04f, 0.3f); break;
    case 5: sfx_star = make_arp(STAR, 4, 0.06f, 0.5f); break;
    case 6: sfx_tree = make_arp(TREE, 8, 0.07f, 0.55f); break;
    case 7: sfx_done = make_arp(DONE, 7, 0.11f, 0.6f); break;
    case 8: sfx_stocking = make_arp(STOCK, 2, 0.09f, 0.5f); break;
    case 9: sfx_bells = make_bells_loop(); break;
    case 10: sfx_move = make_blip(660, 660, 0.05f); break;
    case 11: sfx_select = make_blip(520, 1040, 0.12f); break;
    case 12: sfx_back = make_blip(520, 260, 0.12f); break;
  }
}

/* Everything is made in pieces (a note of a tune, a bar of its accompaniment, an effect), as many a call as fit in
 * budget_ms, so the loading screen is drawn between calls (one call a frame, the app's warm-up) instead of the window
 * standing still for a second; a test's warm-up makes them all in its first frame. The pieces run in the one order
 * they always had, so every sample comes out the same. *done and *total: the pieces made so far, for the bar. */
enum { P_QUICK = 1 + QUICK_NOTES + QUICK_BARS + 1, P_SLOW = 1 + SLOW_NOTES + SLOW_BARS + 1, P_ALL = P_QUICK + P_SLOW + SFX_COUNT };
static int made;
static buf song;
static float song_t;
static void make_piece(int p) {
  if (p < P_QUICK) {
    if (p == 0) song = quick_begin(), song_t = 0;
    else if (p <= QUICK_NOTES) quick_note(&song, &song_t, p - 1);
    else if (p <= QUICK_NOTES + QUICK_BARS) quick_bar(&song, p - 1 - QUICK_NOTES);
    else music_quick = quick_end(&song);
    return;
  }
  p -= P_QUICK;
  if (p < P_SLOW) {
    if (p == 0) song = slow_begin(), song_t = 0;
    else if (p <= SLOW_NOTES) slow_note(&song, &song_t, p - 1);
    else if (p <= SLOW_NOTES + SLOW_BARS) slow_bar(&song, p - 1 - SLOW_NOTES);
    else music_slow = slow_end(&song);
    return;
  }
  make_sfx(p - P_SLOW);
}
bool audio_init_step(double budget_ms, int *done, int *total) {
  uint64_t t0 = cw_profile_now_ns();
  while (made < P_ALL) {
    make_piece(made++);
    if ((double)(cw_profile_now_ns() - t0) / 1e6 >= budget_ms) break;
  }
  if (done) *done = made;
  if (total) *total = P_ALL;
  return made >= P_ALL;
}

static void play(cw_sound s, float vol, float pitch) {
  cw_audio_play(s, &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch });
}

void audio_menu(int which) {
  play(which == 0 ? sfx_move : which == 1 ? sfx_select : sfx_back, 1, 1);
}

void audio_event(const sl_event *e) {
  int streak = e->streak > 0 ? e->streak - 1 : 0;
  switch (e->kind) {
  case EV_DROP: play(sfx_drop, 0.7f, 1.0f + 0.04f * (e->player & 3)); break;
  case EV_CHIMNEY: play(sfx_chime[streak < 11 ? streak : 11], 1, 1); play(sfx_star, 0.6f, 1.25f); break;
  case EV_ROOF: play(sfx_chime[streak < 11 ? streak : 11], 0.85f, 1); play(sfx_poof, 0.45f, 1.4f); break;
  case EV_STOCKING: play(sfx_stocking, 0.9f, 1); play(sfx_chime[streak < 11 ? streak : 11], 0.6f, 1); break;
  case EV_DOOR:
    /* down from a roof (its chime rang when it touched the roof): a soft thump and a twinkle as it lands at the door */
    if (e->arrived) { play(sfx_poof, 0.5f, 1.3f); play(sfx_star, 0.45f, 1); break; }
    play(sfx_door, 0.8f, 1); play(sfx_poof, 0.5f, 1.3f); play(sfx_star, 0.4f, 1);
    break;
  case EV_POOF: play(sfx_poof, 0.6f, 1); break;
  case EV_BUMP_GOOSE: play(sfx_honk, 0.9f, 1); break;
  case EV_BUMP_TREE: play(sfx_boing, 0.8f, 1); break;
  case EV_CLOUD: play(sfx_cloud, 0.7f, 1); break;
  case EV_STAR: play(sfx_star, 0.9f, 1); break;
  case EV_TREE_STAR: play(sfx_tree, 1, 1); break;
  case EV_STREET_DONE: play(sfx_done, 1, 1); break;
  default: break;
  }
}

void audio_music(int which) {
  if (which == music_now) return;
  if (cw_voice_is_playing(music_voice)) cw_voice_stop(music_voice, 0.6f);
  music_now = which;
  if (which < 0) return;
  music_voice = cw_audio_play(which ? music_quick : music_slow, &(cw_play_desc){ .bus = cw_shell_music_bus(), .loop = true, .fade_in = 0.6f, .volume = which ? 0.7f : 0.8f });
}

void audio_bells(float level) {
  if (level > 0 && !cw_voice_is_playing(bells_voice))
    bells_voice = cw_audio_play(sfx_bells, &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .loop = true, .volume = 0.001f });
  if (cw_voice_is_playing(bells_voice)) cw_voice_set_volume(bells_voice, 0.25f * level);
}
