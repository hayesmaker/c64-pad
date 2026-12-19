/*
 * Small textures for C64 pictures (a sprite's 24x21, a char's 8x8): filled
 * from C64 colours each frame and drawn scaled, so a grid or a strip of
 * thumbnails is one image each instead of hundreds of rectangles.
 */
#ifndef C64PAD_TEX_H
#define C64PAD_TEX_H

#include <citro2d.h>
#include <stdint.h>

#include "core/json.h"

/* Textures in the pool: the grid, the preview and a strip of thumbnails. */
#define TEX_POOL 32

typedef struct PicTex {
  C3D_Tex tex; /* 32x32 RGBA8 */
  Tex3DS_SubTexture sub;
  C2D_Image img;
  int ready;
} PicTex;

/* Makes the pool (once; 0 if out of linear memory). */
int tex_init(void);
void tex_exit(void);
PicTex *tex_get(int i);

/* Fills a w x h picture from C64 colours per pixel (-1: transparent) in
   the palette's RGB. Call between ui_begin() and drawing. */
void tex_fill(PicTex *t, const int8_t *pixels, int w, int h, const uint32_t rgb[16]);
/* A sprite as c64_render_sprite draws it. */
void tex_sprite(PicTex *t, const JNode *set, const JNode *sprite, int with_overlay,
                const uint32_t rgb[16]);
/* Drawn at (x, y) with each pixel sx x sy screen pixels. */
void tex_draw(const PicTex *t, float x, float y, float sx, float sy);
/* The same, see-through: alpha 0 (invisible) to 1. */
void tex_draw_alpha(const PicTex *t, float x, float y, float sx, float sy, float alpha);

#endif
