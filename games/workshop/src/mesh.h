/* a small mesh builder (from snowball) for the game's own models (models.c). Every shape is built here from code: lumpy
 * snow (a sphere pushed about by smooth noise), lathed profiles (a carrot, a top hat, a lamp post), tubes swept along
 * a path (twigs, a scarf, a wire), rounded boxes (bricks, gifts, a cottage) and extruded outlines (a star). Each
 * vertex carries a colour, so one draw can hold several tints and a baked crevice shade. */
#ifndef WORKSHOP_MESH_H
#define WORKSHOP_MESH_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/render3d.h"

typedef struct mb {
  float *pos, *nrm, *col, *uv;
  uint32_t *idx;
  int nv, ni, cap_v, cap_i;
  float r, g, b; /* the colour new vertices take (linear) */
} mb;

void mb_init(mb *m);
void mb_free(mb *m);
void mb_color(mb *m, float r, float g, float b);
int mb_vertex(mb *m, float x, float y, float z, float nx, float ny, float nz, float u, float v);
void mb_tri(mb *m, int a, int b, int c);
/* the vertices from `first` on: scaled, turned (radians about x, then y, then z), then moved */
void mb_xform(mb *m, int first, float sx, float sy, float sz, float rx, float ry, float rz, float tx, float ty, float tz);
/* t3 geometry with positions, normals, uvs and colours; normals recomputed from the faces when smooth is true */
t3_geometry *mb_geometry(const mb *m, bool smooth);

/* a ball of radius r with smooth lumps of `lump` (share of r, at noise frequency freq), `seg` around; shade darkens
 * the hollows toward `shade_col` (snow goes a little blue in its dents). Returns its first vertex. */
int mb_lumpy(mb *m, float r, float lump, float freq, int seed, int seg, float shade, const float shade_col[3]);
/* a surface of revolution of the profile (radius, height) pairs, `seg` around, about the y axis */
int mb_lathe(mb *m, const float *rh, int n, int seg);
/* a tube through n points (x, y, z) with a radius at each, `seg` around; ends capped when caps */
int mb_tube(mb *m, const float *pts, const float *radius, int n, int seg, bool caps);
/* a box of half sizes (hx, hy, hz) with edges rounded to `round` (0..1 of the smallest half size), `seg` per face */
int mb_rbox(mb *m, float hx, float hy, float hz, float round, int seg);
/* an outline (x, y pairs, counter-clockwise, convex about its centre or star-shaped) extruded `depth` with a bevel */
int mb_extrude(mb *m, const float *xy, int n, float depth, float bevel);

/* value noise in 3D, -1..1, smooth */
float mb_noise3(float x, float y, float z, int seed);

#endif

/* workshop: a sphere; a cylinder standing on y = 0 to h with bevelled rims; texture coordinates projected from the
 * world (each vertex from the axis its normal is nearest, `scale` repeats a metre); the vertices from first recoloured */
int mb_sphere(mb *m, float r, int seg);
int mb_cyl(mb *m, float r, float h, float bevel, int seg);
void mb_uv_world(mb *m, int first, float scale);
void mb_paint(mb *m, int first, float r, float g, float b);
