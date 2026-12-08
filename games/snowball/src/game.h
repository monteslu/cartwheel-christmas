/* snowball: the rules (sim.c), the computer snowmen (cpu.c) and what the view reads.
 *
 * The simulation is plain C floats on the fixed 60 Hz tick (built with -ffp-contract=off and the engine's
 * deterministic sin/cos/atan2), one seeded random stream, and one input per player per tick: every host replays it
 * bit for bit. The 3D side only reads it, through the state and the events of each tick.
 *
 * World: metres, x to the right on screen, z toward the camera (down the screen), y up. */
#ifndef SNOWBALL_GAME_H
#define SNOWBALL_GAME_H

#include <stdbool.h>
#include <stdint.h>

#define MAXP 4
#define MAXB 64        /* snowballs in the air */
#define MAXF 8         /* fort walls */
#define MAXS 6         /* gold stars */
#define MAXG 3         /* gifts */
#define MAXEV 96
#define TICK_HZ 60

#define HX 7.2f        /* the yard: x in [-HX, HX], z in [-HZ, HZ] (snug, so the camera can stay close) */
#define HZ 4.4f
#define POND_RX 1.7f   /* the frozen pond, an ellipse in the middle */
#define POND_RZ 1.05f
#define MAXT 2         /* little firs in the yard: round cover */

#define BODY_R 0.5f    /* a snowman's footprint */
#define MAX_AMMO 3
#define FLOP_HITS 3
#define WINDUP_TAP 7   /* a throw's wind-up, ticks before the ball leaves the mitten (a tap; a big ball, already wound up) */
#define WINDUP_BIG 4
#define KNOCK_TICKS 20 /* knocked back by a big ball */

#define ROUND_TICKS (90 * TICK_HZ)
#define STORM_TICKS (20 * TICK_HZ)   /* the last 20 s */
#define COUNT_TICKS (3 * TICK_HZ)    /* 3, 2, 1 */
#define END_TICKS (2 * TICK_HZ)      /* "Time!" before the awards */

enum { ST_COUNT, ST_PLAY, ST_END };
enum { GIFT_TRIPLE, GIFT_GIANT, GIFT_BOOTS, GIFT_SHIELD, GIFT_CANNON, GIFT_KINDS };
enum { AWARD_THROWER, AWARD_STARS, AWARD_DODGER, AWARD_GIFTS, AWARD_FLOPPER, AWARD_SPIRIT, AWARD_BUILDER, AWARD_KINDS };

typedef struct sb_input {
  float mx, mz;      /* move, -1..1 (z toward the camera) */
  float ax, az;      /* the aim stick, 0 when not aiming */
  bool throw_held;   /* the throw button is down */
  bool slide;        /* the slide button went down this tick */
} sb_input;

typedef struct snowman {
  bool on;           /* in the match */
  float x, z, vx, vz;
  float face;        /* facing, radians (atan2(z, x)) */
  int ammo, reload;  /* snowballs held; ticks until the next one */
  int charge;        /* ticks the throw button has been held (0: not charging) */
  bool was_held;
  int hits_taken;    /* this life, 0..FLOP_HITS-1 */
  int flop;          /* ticks left lying in a pile (0: standing) */
  int shield;        /* ticks of the sparkle shield after a rebuild */
  int slow;          /* ticks slowed after a hit */
  int slide, slide_cd; /* ticks of slide left; ticks until the next */
  float sdx, sdz;    /* the slide's direction */
  int wobble;        /* ticks since the last hit (for the view; large = calm) */
  int throw_anim;    /* ticks since the last throw (the ball left the mitten) */
  int windup;        /* ticks left of the wind-up before the ball leaves the mitten (0: none) */
  bool wind_big;     /* the wound-up throw is a big ball */
  float wind_ax, wind_az; /* the aim stick when the wind-up began */
  float hdx, hdz;    /* the way the last snowball that hit was flying (unit) */
  int knock;         /* ticks left knocked back by a big ball (it slides, its feet barely grip) */
  int target;        /* the snowman auto-aim marks now (-1 none) */
  bool aim_help;     /* big aim help (else small) */
  bool exact_aim;    /* a computer snowman: the aim stick throws exactly where it points (no snap to a target) */
  int gift;          /* the gift held (GIFT_*), -1 none */
  int gift_ticks;    /* ticks the gift has left */
  bool ice_shield;   /* the snow shield's ring is up */
  int last_hit_by;   /* who hit it last (-1) */
  int stride;        /* distance walked, in cm (footsteps) */
  int build;         /* ticks spent packing a broken wall back up (walking into it) */
  int build_anim;    /* ticks since the last pat of snow (for the view) */
  /* the score and this round's tallies (the awards) */
  int stars, hits, stars_caught, dodges, gifts_opened, flops_given, flopped, throws, fort_hits, built;
} snowman;

typedef struct ball {
  bool live;
  int owner, target;  /* target: who it homes on (-1 none) */
  bool big, giant, homing;
  float x, z, vx, vz, y, vy; /* y: height (the view and the fort's top) */
  float r;            /* hit radius */
  int age, life;
  uint8_t hitmask;    /* a giant ball: who it has hit already */
  bool dodged;        /* counted as a dodge once */
} ball;

typedef struct fort {
  float x0, z0, x1, z1; /* a wall from (x0, z0) to (x1, z1) */
  float r;              /* half thickness */
  int hp, hp_max;       /* 0: a pile you can walk over */
  int regrow;           /* ticks until it grows a step */
  int seed;
} fort;

typedef struct tree {
  float x, z, r;        /* a fir in the yard: balls splat on it, snowmen walk round it */
} tree;

typedef struct star {
  bool live;
  float x, z, y;        /* y: height while it falls */
  int age, worth;
} star;

typedef struct gift {
  bool live;
  float x, z;
  int kind, age, near; /* near: the player it came up near */
} gift;

typedef struct sb_event { int kind, a, b; float x, z; int c; } sb_event;
enum {
  EV_THROW,   /* a: who, b: 1 big 2 giant */
  EV_HIT,     /* a: who was hit, b: by whom; x z */
  EV_FLOP,    /* a: who flopped, b: by whom */
  EV_REBUILD, /* a: who */
  EV_SPLAT,   /* a ball hit the snow (or a wall): x z, a: 1 wall */
  EV_FORT,    /* a: the fort, b: its hp now */
  EV_FORT_GROW,
  EV_STAR_LAND, EV_STAR_PICK, /* a: who picked it, b: worth */
  EV_GIFT_POP, EV_GIFT_OPEN,  /* a: who, b: kind */
  EV_SLIDE,   /* a: who */
  EV_DODGE,   /* a: who slid past a ball */
  EV_STEP,    /* a: who (a footstep) */
  EV_BUILD,   /* a: who packed snow on a wall, b: the wall; x z */
  EV_SHIELD,  /* a: who: the snow shield took a hit */
  EV_CROWN,   /* a: the new leader (-1 none) */
  EV_STORM, EV_GO, EV_TIME, EV_TICK_DOWN /* b: seconds left */
};

typedef struct sim {
  int tick, state, state_ticks, clock; /* clock: ticks of play left */
  uint32_t rng;
  int players;
  snowman p[MAXP];
  ball b[MAXB];
  fort f[MAXF];
  int nforts;
  tree t[MAXT];
  int ntrees;
  star s[MAXS];
  gift g[MAXG];
  int next_star, next_gift;
  int leader;       /* the crown (-1 none) */
  bool storm;
  bool hold;        /* ST_COUNT waits (the ready card is up): snowmen walk, nobody throws, the count does not start */
  bool no_leash;    /* test switch (the framing check's control): the snowmen may walk as far apart as they like */
  bool old_throw;   /* test switch (the throw check's control): the 0.6.0 throw: no wind-up, a flat flight of fixed length
                     * aimed along the facing, no turn to the nearest snowman, no knock-back */
  int award[MAXP];  /* ST_END: each player's award (AWARD_*) */
  int winner;       /* -1 a tie */
  int ev_n;
  sb_event ev[MAXEV];
  uint32_t hash;
} sim;

void sim_init(sim *s, int players, uint32_t seed);
void sim_step(sim *s, const sb_input in[MAXP]);
uint32_t sim_rand(sim *s);
float sim_randf(sim *s); /* 0..1 */
bool sim_on_ice(float x, float z);
/* the closest point of a wall to (x, z), the distance to its centre line */
float sim_fort_dist(const fort *f, float x, float z);
bool sim_fort_solid(const fort *f); /* stops balls and snowmen */
/* the yard's firs: true when (x, z) is within room of a trunk's cover */
bool sim_tree_near(const sim *s, float x, float z, float room);
int sim_charge_ticks_big(void);      /* hold this long for a big ball */
const char *sim_award_name(int a);
const char *sim_gift_name(int g);
int sim_place(const sim *s, int who);  /* 1 = most stars (ties share) */

/* cpu.c: one brain at every level (0 easy, 1 normal, 2 hard); all its state is here */
typedef struct cpu_mem {
  int next_think;
  sb_input held;
  int target, last_target;
  float gx, gz;     /* where it walks */
  int mode;
  int hold_ticks;   /* charging: release after this */
  int easier;       /* it leads a person by a lot: plays a level lower */
  uint32_t rng;
} cpu_mem;
void cpu_reset(cpu_mem *m, int me, uint32_t seed);
sb_input cpu_think(const sim *s, int me, int level, cpu_mem *m, const bool human[MAXP]);

#endif
