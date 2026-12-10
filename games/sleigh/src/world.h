/* sleigh: the town, the sleighs and everything that moves, drawn from the rules' state (src/world.c). */
#ifndef SLEIGH_WORLD_H
#define SLEIGH_WORLD_H
#include "cartwheel/scene.h"
#include "sim.h"

/* the players' colours and marker shapes (a star, a heart, a tree, a bell: told apart by shape as well as colour) */
extern const uint32_t PLAYER_COLOR[SL_MAXP];
extern const char *const PLAYER_SHAPE[SL_MAXP];

bool world_preload_step(int *done, int *total); /* the models' files read, one a call under the loading screen, until true */
void world_init(void);                 /* once: models, materials, the sky (after the scene loads) */
void world_build(const sl_world *w);   /* a street: the houses, trees, lamps and the air */
void world_tick(const sl_world *w);    /* after each rules tick: events (bursts, lights) and animation */
void world_view(const sl_world *w, float scroll); /* the camera and what follows it (snow, sky), every tick and in menus */
cw_node world_camera(void);
/* the launcher art's staging: a camera of its own, x relative to the scroll (off: the game's side view) */
void world_set_camera(bool on, t3_vec3 pos, t3_vec3 at);
void world_set_markers(bool show); /* the landing markers and arcs (hidden for a cover) */
cw_node world_node(const char *name); /* a node of main.cwscene by name */
/* the light each effect draws now (0..1), for the flash meters (src/main.c) */
float world_glow_level(void);
float world_tree_level(void);
/* the grounding check: every house, tree, lamp, fence and post stands on the ground; returns how many float, and fills
 * worst with the largest gap (m) */
int world_grounding(float *worst);
/* the measures of each house model read from its empties, against the table the rules use; returns how many differ */
int world_dims_check(char *report, int cap);
void world_set_lift(float lift); /* a test switch: lifts one house (the grounding control) */
/* a present as drawn while it falls: the model (a 0.7 m box) scaled up so it reads across a room */
#define WORLD_PRESENT_K 1.85f
#define WORLD_PRESENT_SIZE (0.7f * WORLD_PRESENT_K)
/* the delivery gate: ticks from the latest present landing on a house to the house glowing full (lit and its swell at
 * the top), and how many landings have been seen through */
int world_celebrate_delay(void);
int world_celebrate_count(void);
#endif
