/* elfbowl's elves: the ten on the pin spots (each the physics pin's body, sim.c) and the cheering crowd beside the lane.
 * One sculpted model (assets/models/elf.glb, tools/elf/make-elf.mjs) instanced per elf, each with its own colours,
 * and moved every frame from the simulation, with what an elf feels on top:
 *
 *   stand   breathes and blinks, smiles; waves at the bowler when a turn begins
 *   brace   the ball is coming: eyes wide, mouth an O, arms up, a squeak
 *   tumble  knocked: eyes squeezed shut, laughing, arms and legs flailing, a "whee"; tossed into the air, wilder still,
 *           its hat knocked off to flutter down and pop back on when it hops up
 *   down    lying on the deck, dizzy eyes and a dazed grin
 *   hop up  while the pinsetter sweeps: up on its feet, giggling, hopping away into the pit (kind slapstick: an elf
 *           is never hurt; the next rack hops back in fresh)
 *   the crowd jumps and cheers a strike or a spare, claps any pins, and says "aww" (kindly) at a miss
 *
 * Render only: nothing here reaches the simulation. */
#ifndef ELFBOWL_ELVES_H
#define ELFBOWL_ELVES_H

#include <stdbool.h>

#include "cartwheel/scene.h"
#include "sim.h"

#define ELVES_CROWD 5

/* loads the model and builds the ten and the crowd under parent (at start up, under the loading screen) */
void elves_init(cw_node parent);
/* every frame, after the simulation: moves and animates every elf. dt seconds. */
void elves_sync(const bw_sim *s, float dt);
/* a turn begins: the standing elves wave at the bowler; star is the rack's star elf (-1: none) */
void elves_turn(int star);
/* the crowd's reaction to a ball: 2 a strike, 1 a spare, 0 some pins, -1 none (a gutter or a miss) */
void elves_crowd(int kind);
/* elf i was popped (sim.h's THE POP) this step with power 0..1: it flails, says "whee", and a hard pop knocks its hat
 * off to flutter down (it pops back on as the elf hops up) */
void elves_pop(int i, float power);
/* debug: hats off heads right now */
int elves_hats_off(void);
/* a new ball is on its way: the elves' squeaks reset */
void elves_ball(void);
/* the star elf's index this rack (-1 none) and whether it went down (read after the ball) */
int elves_star(void);
/* the star hat hops to elf star (-1: none), which jumps for joy as it lands */
void elves_set_star(int star);
/* the results: every elf on the deck and in the crowd jumps and cheers (false: back to normal) */
void elves_party(bool on);
/* debug: elf i's mood (0 stand, 1 brace, 2 tumble, 3 down, 4 hop up), the crowd's cheers so far, voices played */
int elves_mood(int i);
int elves_cheers(void);
int elves_voices(void);
/* the screen spots of the dizzy elves' heads, for the HUD's twirling stars: world px, count */
int elves_dizzy_heads(float (*out)[3], int cap);
/* elf i's model node (the grounding gate), and the crowd's */
cw_node elves_node(int i);
cw_node elves_crowd_node(int i);
/* BOWLING_GROUND_RAISE's lift for the elves (px) */
void elves_set_raise(float px);
/* the launcher art: the rack turns to face a camera at (x, z) px */
void elves_face(float x, float z);

#endif
