/* snowball: the 3D side. models.c builds the game's own models from code (mesh.c); world.c puts the yard in the
 * scene and moves everything from the simulation each frame; fx.c is the particles, sounds and rumble. */
#ifndef SNOWBALL_WORLD_H
#define SNOWBALL_WORLD_H

#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "game.h"

/* the seats' colours, linear (red, blue, green, gold) and as sRGB for the HUD */
extern const float SEAT_LIN[MAXP][3];
extern const uint32_t SEAT_HEX[MAXP];
extern const char *const SEAT_NAME[MAXP];

static inline t3_color lin3(const float c[3]) { return (t3_color){ c[0], c[1], c[2] }; }

/* ── models.c ── */
typedef struct snowman_model {
  t3_object *root;        /* on the snow at the snowman's feet, turned to its facing */
  t3_object *body;        /* squash and stretch, wobble */
  t3_object *ball[3];     /* bottom, middle, head (the head carries the face and the hat) */
  t3_object *arm[2];      /* left, right: twig and mitten, from the shoulder */
  t3_object *hand_ball;   /* the snowball in the right mitten (grows as it charges) */
  t3_object *crown;       /* on the hat: the leader's */
  t3_object *shield;      /* the snow shield's ring of ice */
  t3_object *sparkle;     /* the rebuild shield's glow */
  t3_object *scarf_tail;
  t3_object *eye[2];      /* the coal eyes (they open wide when hit) */
  t3_object *mouth[3];    /* the smile, the "oh!", the grin */
  float crown_y;          /* the crown's height on its hat */
  t3_material *glow;      /* the soft white of a hit (emissive, fades) */
  t3_material *snow;      /* this snowman's own snow (the hit glow lives on it) */
} snowman_model;

void models_init(void);
void model_snowman(snowman_model *m, int seat);
t3_object *model_snowball(float r, int seed);
t3_object *model_brick(float hx, float hy, float hz, int seed);
t3_object *model_snow_pile(float len, float height, int seed);
t3_object *model_gift(int kind);
t3_object *model_star(void);
t3_object *model_seat_ring(int seat);
t3_object *model_fence(float len, int posts);
t3_object *model_lamp(void);
t3_object *model_sled(void);
t3_object *model_light_string(const float *pts, int n, int bulbs, int seed);
t3_object *model_tree_decor(float height, int seed); /* ornaments and a star for a fir of this height */
t3_object *model_present_pile(int seed);
t3_object *model_snow_drift(float len, float height, float depth, int seed);
t3_object *model_footprint_disc(void);
t3_object *model_ball_shadow(void); /* a unit disc (radius 0.5) */
t3_object *model_trail_puff(void);  /* a unit puff (radius 0.5) */
t3_object *model_candy_cane(float height, int seed);
t3_object *model_fort_decor(int kind, float len, int seed);
t3_object *model_yard_fir_skirt(float radius, int seed);
t3_material *models_snow_material(void);
t3_material *models_ice_material(void);
t3_material *models_ground_material(void);

/* ── world.c ── */
/* the yard, a step a call (one a frame under the loading screen): true once it is built */
bool world_init_step(cw_node root);
void world_reset(const sim *s);
void world_update(const sim *s, const sim *prev, float alpha, float dt);
void world_events(const sim *s);
void world_debug_fields(void); /* the throw check's fields: throw.track, throw.path, hit.react */
/* where a snowman's head is on the screen (canvas units), for the HUD; false when off screen */
bool world_head_on_screen(int who, cw_vec2 canvas, cw_vec2 *out);
bool world_feet_on_screen(int who, cw_vec2 canvas, cw_vec2 *out);
/* a snowman's feet and the top of its hat on the screen (canvas units, unclamped); false when behind the camera */
bool world_snowman_screen(int who, cw_vec2 canvas, cw_vec2 *feet, cw_vec2 *top);
bool world_point_on_screen(t3_vec3 p, cw_vec2 canvas, cw_vec2 *out);
void world_cover_pose(int pose);
void world_set_awards(const sim *s, bool on); /* the snowmen hop onto the podium (on), or back to the round */
bool world_awards_on(void);
bool world_awards_burst(const sim *s, float dt, t3_vec3 *at); /* fx: where the next burst of confetti goes, if now */
bool world_awards_slot(int who, cw_vec2 canvas, cw_vec2 *out); /* the foot of a snowman's podium block on the screen */ /* art: a staged pose for the cover and the title (0 off) */
extern int32_t g_world_stats[8]; /* debug: drawn snowmen, balls, stars, gifts, footprints, -, the camera's distance (cm), - */

/* ── fx.c ── */
void fx_init(cw_node root);
void fx_events(const sim *s);
void fx_update(const sim *s, float dt);
void fx_sounds_init(void);
void fx_music(int which); /* 0 none, 1 title, 2 play, 3 storm, 4 the end */
cw_sound fx_menu_sound(int which); /* 0 move, 1 select, 2 back */
extern int32_t g_fx_rumbles, g_fx_flash_max;

#endif
