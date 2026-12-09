/* carols: the rules, plain C with no engine calls (tests/carols-rules.mjs runs them headless through carols_test).
 *
 * A carol is sung at three houses. Four parts (0 melody, 1 harmony, 2 handbells, 3 low voice), one a caroler; each
 * part a chart of notes in ms of song time (songs.gen.h, written with the audio by tools/make-music.mjs). A person's
 * press is judged against the nearest note of their part not yet judged: Great within CN_GREAT_MS, Good within
 * CN_GOOD_MS; a bell note wants Ring, a star note Sing (the other button still counts, as a Good at best). A hold is
 * held to its end for its full warmth. A note that passes CN_GOOD_MS unplayed is missed. Nothing fails: a miss only
 * dims that caroler's lantern and drops their voice from the song until their next note.
 *
 * Each house warms with the people's notes (the computer's with no people): stars at 50% and 80% warmth; the third
 * star, and the door opening, when every caroler sings the house's last Together chord. Computer carolers sing every
 * part nobody takes, a little late or early by their level, and never miss a Together note. */
#ifndef CAROLS_SIM_H
#define CAROLS_SIM_H
#include <stdbool.h>
#include <stdint.h>

#define CN_PARTS 4
#define CN_HOUSES 3
#define CN_MAX_NOTES 768
#define CN_GREAT_MS 80
#define CN_GOOD_MS 160
#define CN_MAX_EVENTS 48

enum { CN_HOLD = 1, CN_TOGETHER = 2, CN_FEW = 4 };
enum { CN_STAR = 0, CN_BELL = 1 };
enum { CN_SING = 1, CN_RING = 2 };                         /* the buttons, as bits */
enum { R_PENDING, R_MISS, R_GOOD, R_GREAT };               /* a note's result */
enum { CPU_GENTLE, CPU_NORMAL, CPU_GREAT };

typedef struct { int32_t t, len; uint8_t kind, flags; int8_t midi, house; } cn_note;
typedef struct {
  const char *id, *title;
  int bpm, meter, bells;
  int32_t total_ms, intro_ms;
  int32_t house[CN_HOUSES][2]; /* each house's first note (with a pickup) and its end */
  const cn_note *part[CN_PARTS];
  int count[CN_PARTS];
} cn_song;
#include "songs.gen.h"

typedef enum { EV_GREAT, EV_GOOD, EV_MISS, EV_HOLD_DONE, EV_HOLD_DROP, EV_TOGETHER, EV_STAR, EV_DOOR, EV_HOUSE_DONE, EV_STRAY } cn_ev_kind;
typedef struct { uint8_t kind, singer, house, value; int32_t t; } cn_event;

typedef struct {
  int cpu, level;                 /* computer caroler, its level */
  int n, idx[CN_MAX_NOTES];       /* the notes it sings (the song's part filtered by the chart), indexes into the part */
  uint8_t res[CN_MAX_NOTES];      /* each note's result */
  int16_t err[CN_MAX_NOTES];      /* how early (-) or late (+) it was sung, ms */
  float hold_got[CN_MAX_NOTES];   /* share of a hold held */
  int next;                       /* first note not yet judged */
  int holding;                    /* the note held now (-1) */
  int buttons_held;
  int cpu_press_t[CN_MAX_NOTES];  /* when the computer will press each note (song ms), CPU only */
  int cpu_drop[CN_MAX_NOTES];     /* the computer lets this note go */
  int great, good, miss, streak, best_streak, holds, bells_rung, score, together;
  int32_t last_hit_t, last_miss_t;
  float abs_err_sum; int err_n;
} cn_singer;

typedef struct {
  const cn_song *song;
  int song_i, few, bells, people;
  uint32_t rng;
  int32_t t;                       /* song time judged to, ms */
  cn_singer s[CN_PARTS];
  float warmth[CN_HOUSES];         /* 0..1 */
  float warm_got[CN_HOUSES], warm_max[CN_HOUSES];
  int stars[CN_HOUSES], door[CN_HOUSES], done[CN_HOUSES];
  int together_n[CN_HOUSES], together_all[CN_HOUSES]; /* Together beats, and those every caroler sang */
  int16_t tog[CN_PARTS][CN_HOUSES][8]; int8_t tog_n[CN_PARTS][CN_HOUSES], tog_done[CN_HOUSES][8];
  int house_now;                   /* the house being sung to (or walked toward) */
  cn_event ev[CN_MAX_EVENTS];
  int nev;
  bool finished;
} cn_game;

/* a carol: song i, "few" charts (at most a note a beat), bells on, each part's singer (-1 a person, else the
 * computer at that level), a seed */
void cn_start(cn_game *g, int song_i, bool few, bool bells, const int who[CN_PARTS], uint32_t seed);
/* the same with the first `people` parts sung by people and the computer at one level for the rest */
void cn_start_simple(cn_game *g, int song_i, bool few, bool bells, int people, int cpu_level, uint32_t seed);
/* every tick: the song time now (ms, the audio's clock less the sound delay); each part's buttons pressed this tick
 * (edges) and held. The events of this tick are g->ev[0..nev). */
void cn_tick(cn_game *g, int32_t t, const int pressed[CN_PARTS], const int held[CN_PARTS]);
/* the note of part p a lantern shows: its kind as the person must press it (a bell is a star with the bells off) */
int cn_note_kind(const cn_game *g, const cn_note *n);
const cn_note *cn_note_of(const cn_game *g, int p, int k); /* singer p's k-th note */
int cn_total_stars(const cn_game *g);
uint32_t cn_hash(const cn_game *g);
#endif
