/* bowling's view: the alley in 3D, built in code at start up and moved from the simulation every frame. Render only:
 * nothing here reaches the simulation.
 *
 *   our lane    polished boards (maple, pine, maple: tex.c), the arrows and dots inlaid, gutters, capping, kickbacks,
 *               the pit and its curtain, the pinsetter's sweep and table, a masking panel lit from below
 *   the alley   lanes either side with their racks standing, ball returns with house balls, carpet behind the
 *               approaches, all fading into a dim room
 *   lights      a row of lamps over each lane, the deck lamp under the masking panel (the pins' shadows), a warm light
 *               that swells over the deck on a strike or a spare and fades
 *   the ball    a reactive shell with three finger holes, lacquered; the pins lacquered maple with their red stripes */
#ifndef ELFBOWL_VIEW_H
#define ELFBOWL_VIEW_H

#include <stdbool.h>

#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "sim.h"

void view_init(cw_node root);
/* builds the alley a step at a time (under the loading screen): true when done */
bool view_build_step(void);

/* moves the ball, the pins and the pinsetter to the simulation's state; dt for the lights' swells */
void view_sync(const bw_sim *s, float dt);
/* a strike (2) or a spare (1): the deck's light swells and fades */
void view_celebrate(int kind);
/* the ball is the bowler's ornament: seat 0..3 */
void view_ball_seat(int seat);
/* the aiming shot: behind and above the bowler, looking down the lane */
void view_camera(cw_node camera);
/* every tick: the camera follows the ball and closes in on the rack as it arrives, holds there for the count and
 * eases back to the aiming shot behind the bowler for the next ball */
void view_camera_update(cw_node camera, const bw_sim *s, float dt);
/* a turn begins: the camera looks at the rack for secs, then eases back to the ball */
void view_camera_show_rack(float secs);
/* the bowler is up: back to the ball now */
void view_camera_release(void);
/* the results: the camera goes to the rack, where the elves cheer under the winner's ornament (false: back to play) */
void view_camera_party(bool on);
/* the results: the winners' ornaments (a bit a seat) hang over the rack until the party ends */
void view_trophy(int winner_mask);

/* the grounding gate (tests/bowling-ground.mjs). Environment: ELFBOWL_GROUND_CAM=1 (a low camera behind the rack) or 2
 * (low, looking back at the ball and the ball return), ELFBOWL_GROUND_HIDE=1 (those props left out: the reference
 * picture), ELFBOWL_GROUND_RAISE=1 (our props drawn 5 cm up: the control), ELFBOWL_SHADOW_BIAS /
 * ELFBOWL_SHADOW_NORMAL_BIAS (the lamps' shadow biases: a large one is the shadow check's control). */
void view_ground_setup(void);
int view_ground_cam(void);
/* the largest gap between a placed prop and what it stands on (px; n props looked at, what the worst is) */
float view_ground_worst(const bw_sim *s, int *n, const char **what);
/* the low camera for ELFBOWL_GROUND_CAM (false: the game's own) */
bool view_ground_camera(cw_node camera);
/* the bases the shadow check measures by: world px x, y, z of the base's point nearest the camera, and its radius */
int view_ground_bases(const bw_sim *s, float (*out)[4], int cap);

/* render units: the simulation's px over BW_PPM */
#define VW(px) ((px) / 90.0f)

#endif
