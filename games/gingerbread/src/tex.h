/* gingerbread's painted surfaces, made at start up (no image files): RGBA8, row 0 first; each returns malloc'd pixels
 * the caller frees once the texture holds them (normal maps are linear, the rest sRGB). */
#ifndef GINGERBREAD_TEX_H
#define GINGERBREAD_TEX_H

#include <stdint.h>

#define GT_GINGER 512
#define GT_SHINGLE 512
#define GT_PANEL_W 512
#define GT_PANEL_H 256
#define GT_MINT 256
#define GT_CANE_W 64
#define GT_CANE_H 256
#define GT_BAG 128
#define GT_COUNTER 512
#define GT_TILES 512
#define GT_WALLPAPER 512
#define GT_CABINET 256
#define GT_FROST 256
#define GT_VIEW_W 1024
#define GT_VIEW_H 640

void gt_ginger(uint8_t **albedo, uint8_t **normal);
void gt_shingles(uint8_t **albedo, uint8_t **normal);
void gt_panel(uint8_t **albedo, uint8_t **normal);
uint8_t *gt_mint(void);
uint8_t *gt_cane(void);
uint8_t *gt_bag(void);
void gt_counter(uint8_t **albedo, uint8_t **normal);
void gt_tiles(uint8_t **albedo, uint8_t **normal);
uint8_t *gt_wallpaper(void);
void gt_cabinet(uint8_t **albedo, uint8_t **normal);
void gt_frosting(uint8_t **albedo, uint8_t **normal);
uint8_t *gt_view(void);
uint8_t *gt_window_view(void);
#include <stdbool.h>
bool gt_prepare_step(void); /* the start's surfaces, one a call, made ahead (under the loading screen) until true */

#endif
