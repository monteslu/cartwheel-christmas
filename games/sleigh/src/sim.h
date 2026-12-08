/* sleigh: the rules, in plain C (no engine calls), so tests/sleigh-rules.mjs runs them headless.
 *
 * The world is a side view: x runs along the street (the town flows by as the scroll grows), y is up. The sleighs fly
 * in the plane z = 0, each at an offset from the scroll (sx, sy); presents fall in that plane with gravity and wind.
 * Targets: each house's chimney top (3 stars), its doorstep (1 star: a present on the roof slides off onto it, and one
 * in the yard counts too), stockings hung on lines between houses (2 stars), the star on a big tree (flown through: 5)
 * and shooting stars floating in the air (2 and a few glowing presents that home to chimneys). Nothing fails: a bump
 * only wobbles a sleigh, a present in the street just goes poof. */
#ifndef SLEIGH_SIM_H
#define SLEIGH_SIM_H
#include <stdbool.h>
#include <stdint.h>

#define SL_MAXP 4
#define SL_MAX_HOUSES 32
#define SL_MAX_BG 96
#define SL_MAX_PRESENTS 64
#define SL_MAX_STOCKINGS 48
#define SL_MAX_TREES 40
#define SL_MAX_LAMPS 40
#define SL_MAX_GEESE 24
#define SL_MAX_CLOUDS 10
#define SL_MAX_WIND 6
#define SL_MAX_STARS 16
#define SL_MAX_EVENTS 32
#define SL_STREETS 5
#define SL_DT (1.0f / 60.0f)

/* the sleigh and its reindeer as drawn (src/world.c scales the models by it) and as they bump: big enough to read
 * across a room */
#define SL_SLEIGH_K 1.5f
/* the whole drawn sleigh and reindeer (sleigh.glb and reindeer.glb as world.c places them: the deer's nose and antlers,
 * the driver's hat), from the origin: two sleighs never come closer than this, so none ever covers another on screen.
 * SL_APART_X / SL_APART_Y: room left between them for the bob and the climb's tilt */
#define SL_DRAW_X0 (-1.55f * SL_SLEIGH_K)
#define SL_DRAW_X1 (4.62f * SL_SLEIGH_K)
#define SL_DRAW_Y0 (-0.06f * SL_SLEIGH_K)
#define SL_DRAW_Y1 (3.0f * SL_SLEIGH_K)
#define SL_APART_X 0.3f
#define SL_APART_Y 0.4f
/* flight band (the sleigh's runners), the screen band of the sleigh's offset from the scroll: tall enough for one
 * sleigh to pass over another (two rows), its top keeping the highest sleigh clear of the house bar at the top */
#define SL_Y_MIN 9.6f
#define SL_Y_MAX (SL_Y_MIN + SL_DRAW_Y1 - SL_DRAW_Y0 + SL_APART_Y + 0.05f)
#define SL_X_MIN -13.0f
#define SL_X_MAX 7.0f
/* where a present leaves the sleigh (the sack), from the sleigh's origin */
#define SL_DROP_DX (-0.4f * SL_SLEIGH_K)
#define SL_DROP_DY (0.3f * SL_SLEIGH_K)
/* the sleigh and reindeer's box for bumps and pickups, from the origin: x from SL_BOX_X0 to SL_BOX_X1, y from SL_BOX_Y0
 * to SL_BOX_Y1 */
#define SL_BOX_X0 (-1.2f * SL_SLEIGH_K)
#define SL_BOX_X1 (4.0f * SL_SLEIGH_K)
#define SL_BOX_Y0 (0.2f * SL_SLEIGH_K)
#define SL_BOX_Y1 (2.4f * SL_SLEIGH_K)
#define SL_GRAVITY 14.0f
#define SL_GROUND 0.3f

typedef enum { HK_COTTAGE, HK_TWOSTORY, HK_AFRAME, HK_SHOP, HK_DORMER, HK_TOWN, HK_BARN, HK_COUNT } sl_house_kind;

/* each model's measures (games/sleigh/tools/blender/models.py; the game checks them against the model's empties) */
typedef struct sl_house_dims {
  float half_w;           /* half the roof's width, eave to eave */
  float peak_y;           /* the ridge's top */
  float chim_dx, chim_y;  /* the chimney's top: offset from the house's centre, height */
  float chim_dz;          /* the chimney's depth offset (the model's -Y), for drawing */
  float door_dx, door_z;  /* the doorstep, for drawing */
  float yard;             /* half the yard's width (a present in it is on the doorstep) */
  float eave_y, eave_z;   /* the front eave's snow (height, depth toward the camera): where a present sliding off the roof leaves it */
} sl_house_dims;
extern const sl_house_dims SL_DIMS[HK_COUNT];

typedef struct sl_house {
  int kind, palette;
  float x;
  int delivered;      /* 0, or the tick it first got a present */
  int chimney_hits;   /* presents down its chimney */
  int doorstep_hits;
  int by;             /* the player whose present lit it (-1 none) */
} sl_house;

typedef struct sl_stocking { float x, y; int filled, by; float swing; } sl_stocking;
typedef enum { TREE_PINE, TREE_TALL, TREE_BIG } sl_tree_kind;
typedef struct sl_tree { float x, z, scale; int kind; int lit; float top_y; } sl_tree;
typedef struct sl_goose { float x, y, vx; int active; float flap; } sl_goose;
typedef struct sl_cloud { float x, y, w, h; } sl_cloud;
typedef struct sl_wind { float x0, x1, force; } sl_wind;
typedef struct sl_star { float x, y; int taken; } sl_star;
typedef struct sl_bg { int kind, palette; float x, z, scale; } sl_bg;

typedef enum { PS_FREE, PS_FALL, PS_SLIDE, PS_CHIMNEY, PS_STOCKING, PS_DOOR, PS_POOF } sl_present_state;
typedef struct sl_present {
  int state, owner, house, stocking, age, glow;
  int lock;      /* dropped over a gold marker: it keeps to that chimney or stocking (house / stocking) */
  float x, y, vx, vy;
  float z;       /* drawn depth (slides toward the camera off a roof) */
  float spin;
} sl_present;

typedef struct sl_sleigh {
  int active, cpu, cpu_level;
  float sx, sy;      /* offset from the scroll, height */
  float vx, vy;      /* screen velocity */
  int cooldown, hold;
  int wobble, frost, power;   /* ticks of a happy spin, of frost; glowing presents left */
  /* the landing marker: where a present dropped now lands, and on what */
  float mark_x, mark_y, mark_z;
  int mark_kind;     /* PS_* of the outcome (PS_POOF: the street) */
  int mark_target;   /* house or stocking index */
  float arc[12][2];  /* points along the predicted fall, for the dotted arc */
  int gold_kind, gold_target, gold_age; /* the chimney or stocking the marker last showed gold over, ticks since */
  int narc;
  /* tallies */
  int score, chimneys, stockings, doorsteps, stars, dropped, streak, best_streak;
  /* the CPU's thinking */
  int think, react, target;
  float aim_err;
} sl_sleigh;

/* EV_ROOF: a present touched a roof; it counts (a doorstep, 1 star) and lights the house at once, then slides down and
 * hops onto the doorstep, where EV_DOOR marks its arrival (a present landing in a yard gives EV_DOOR alone) */
typedef enum { EV_CHIMNEY, EV_STOCKING, EV_DOOR, EV_POOF, EV_DROP, EV_BUMP_TREE, EV_BUMP_GOOSE, EV_CLOUD, EV_STAR, EV_TREE_STAR, EV_HOUSE_LIT, EV_STREET_DONE, EV_PERFECT, EV_ROOF } sl_event_kind;
/* arrived: an EV_DOOR of a present that slid down from the roof (counted at EV_ROOF) */
typedef struct sl_event { int kind, player, index, streak, arrived; float x, y, z; } sl_event;

/* the pad as the rules read it, one seat, one tick */
typedef struct sl_input { float mx, my; int drop; } sl_input;

typedef struct sl_world {
  int street, seed, players, friendly, help; /* help: 0 off, 1 small, 2 big */
  float scroll, speed, end_x;
  int ticks, done, done_tick;
  sl_house houses[SL_MAX_HOUSES]; int nhouses;
  sl_bg bg[SL_MAX_BG]; int nbg;
  sl_stocking stockings[SL_MAX_STOCKINGS]; int nstockings;
  sl_tree trees[SL_MAX_TREES]; int ntrees;
  float lamps[SL_MAX_LAMPS]; int nlamps;
  sl_goose geese[SL_MAX_GEESE]; int ngeese;
  sl_cloud clouds[SL_MAX_CLOUDS]; int nclouds;
  sl_wind wind[SL_MAX_WIND]; int nwind;
  sl_star stars[SL_MAX_STARS]; int nstars;
  sl_present presents[SL_MAX_PRESENTS];
  sl_sleigh sleighs[SL_MAXP];
  sl_event events[SL_MAX_EVENTS]; int nevents;
  int team_score, team_streak, team_best, lit, chimney_houses;
  uint32_t rng, hash;
} sl_world;

/* street names and their look (neighbourhoods across one night) */
extern const char *const SL_STREET_NAME[SL_STREETS];

void sl_start(sl_world *w, int street, int players, uint32_t seed, int friendly, int help);
/* one tick: in[] for each seat (CPU seats are filled by sl_cpu first) */
void sl_tick(sl_world *w, const sl_input *in);
/* what a CPU seat presses this tick */
sl_input sl_cpu(sl_world *w, int p);
/* where a present dropped now from sleigh p lands; fills the sleigh's mark_* */
void sl_predict(sl_world *w, int p);
/* stars for the street (1..3): finished, three quarters of the houses, every house with half of them by chimney */
int sl_stars(const sl_world *w);
/* the medal each player earns in a friendly street: an index into SL_MEDAL (everyone gets one, none twice where it can) */
extern const char *const SL_MEDAL[6];
void sl_medals(const sl_world *w, int out[SL_MAXP]);
float sl_wind_at(const sl_world *w, float x);
/* 1: sleighs only ease apart and may still cover one another (the rules test's control) */
extern int sl_apart_soft_only;
/* 1: a present dropped over a gold marker is not kept to its target (the rules test's control) */
extern int sl_gold_lock_off;
#endif
