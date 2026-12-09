/* workshop: the game's models, built from code at start up (models.c, with the mesh builder mesh.c and elfbowl's
 * procedural textures tex.c). Metres, y up, each standing on y = 0 about its cell's middle unless said.
 *
 * Toys are made of parts so the parts can hop into place under the hammer: a body, and five parts that a hammer hit
 * each puts on. Each part has a "paint" mesh (raw wood or undyed fur until painted, then the booth's colour) and a
 * "trim" mesh (wheels, eyes, gold bands: never painted). A wrapped toy is a box in its paint colour's paper with a
 * ribbon and a bow, its shape the toy's (a long box for a train, a tall one for a teddy, a flat one for a car, a tube
 * for a rocket). */
#ifndef WORKSHOP_MODELS_H
#define WORKSHOP_MODELS_H

#include <stdbool.h>

#include "cartwheel/render3d.h"
#include "game.h"

/* heights of the stations' tops (where a toy sits) */
#define TOP_COUNTER 0.86f
#define TOP_BENCH 0.84f
#define TOP_WRAP 0.82f
#define TOP_BELT 0.70f
#define TOP_SLEIGH 0.60f
#define BOOTH_TURN 0.52f

#define TOY_PARTS 6 /* the body, then the five a hammer puts on */
typedef struct toy_part {
  t3_geometry *paint, *trim;  /* either may be NULL */
  float at[3], yaw;           /* assembled: its offset from the toy's middle on the surface */
  float tray[3], tray_yaw, tray_roll; /* in the tray, loose */
} toy_part;
typedef struct toy_kind {
  toy_part part[TOY_PARTS];
  t3_geometry *box, *ribbon, *bow; /* the present */
  float box_h;
  bool fur;                   /* a teddy: fur, not wood */
} toy_kind;
extern toy_kind TOYS[TOY_KINDS];
extern t3_geometry *TRAY_GEO;

void models_init(void);

/* linear colours: the paints (red, blue, yellow), the seats (red, blue, green, gold) */
extern const float PAINT_LIN[COL_N][3];
extern const uint32_t PAINT_HEX[COL_N];
extern const float SEAT_LIN[MAXP][3];
extern const uint32_t SEAT_HEX[MAXP];
extern const char *const SEAT_NAME[MAXP];

/* shared materials */
typedef struct mats {
  t3_material *wood, *paint, *metal, *rubber, *brass, *glow_warm, *glass, *candy, *cloth, *sack, *trim, *fur_trim, *ribbon;
  t3_material *belt;          /* each belt clones it (its own scroll) */
  t3_material *booth_glow[COL_N], *paint_pot[COL_N];
  t3_texture *grain, *paper, *belt_tex, *candy_tex;
} mats;
extern mats MAT;

/* per toy view: the paint material (raw -> the colour), the paper; made per slot so each can blend on its own */
t3_material *mat_toy_paint(bool fur);
t3_material *mat_paper(void);
/* raw wood / undyed fur, or a paint colour, blended (k 0 raw .. 1 painted) */
void mat_toy_set(t3_material *m, bool fur, int color_from, int color_to, float k);
void mat_paper_set(t3_material *m, int color);

/* the stations: a group each, about its cell's middle (the belt: a run of cells, in world metres) */
t3_object *model_counter(int seed);
t3_object *model_bench(int seed);
t3_object *model_wrap(int seed);
t3_object *model_shelf(int seed);
t3_object *model_booth(int color);
t3_object *model_rail(int ncells);              /* along +x from 0, one cell deep */
t3_object *model_belt(const sim *s, int belt, t3_material **belt_mat); /* world placed */
t3_object *model_chute(float drop_x, float drop_z, float box_x, float box_z, t3_object **lamp, t3_object **flap);
t3_object *model_sleigh(void);
t3_object *model_dock(int ncells);              /* along z from 0 */
t3_object *model_reindeer(void);
t3_object *model_hammer(void);
t3_object *model_lantern(void);
t3_object *model_seat_ring(int seat);
t3_object *model_arrow(int seat);

#endif
