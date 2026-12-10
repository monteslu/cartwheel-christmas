/* the painted surfaces, made at start up (no image files; from the elfbowl game): RGBA8, sRGB, row 0 first. Each returns
 * malloc'd pixels the caller frees once the texture holds them. */
#ifndef ORNAMENTS_TEX_H
#define ORNAMENTS_TEX_H

#include <stdbool.h>
#include <stdint.h>

#define BW_BALL_TEX_W 1024
#define BW_BALL_TEX_H 512
#define BW_PANEL_TEX_W 1024
#define BW_PANEL_TEX_H 256


/* the workshop at Christmas: a glass ornament ball (its colour, linear 0..1, gold bands, snowflakes), the candy-stripe
 * rails, the plank floor, the crowd's rug and the night scene on the masking panel */
uint8_t *bw_tex_ornament(float r, float g, float b, int seed);
#define BW_CANDY_TEX 256
uint8_t *bw_tex_candy(void);
#define BW_FLOOR_TEX 512
uint8_t *bw_tex_floor(void);
#define BW_RUG_TEX 512
uint8_t *bw_tex_rug(void);
uint8_t *bw_tex_night(void);
/* the workshop's wall (one bay: wainscot, rail, wallpaper) and the view out of its windows */
#define BW_WALL_TEX 1024
uint8_t *bw_tex_wall(void);
#define BW_WINDOW_TEX_W 384
#define BW_WINDOW_TEX_H 448
uint8_t *bw_tex_window(void);
/* the room: the cream board ceiling (tiles), and the view out of the big windows */
#define BW_CEIL_TEX 512
uint8_t *bw_tex_ceiling(void);
#define BW_VIEW_TEX_W 1024
#define BW_VIEW_TEX_H 640
uint8_t *bw_tex_view(void);
#define BW_CURTAIN_TEX 512
uint8_t *bw_tex_curtain(void);

/* the room's slowest textures made ahead, about budget_ms a call under the loading screen, until true (tex.c) */
bool bw_tex_prebake_step(double budget_ms);

#endif
