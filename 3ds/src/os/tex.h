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
/* Big textures (512x256): 0 and 1 for the pages' sheets and views, then
   tracing paper over a grid or view, and over the map's navigator. */
#define TEX_BIG 4
#define TEX_BIG_TRACE 2
#define TEX_BIG_TRACE_NAV 3

typedef struct PicTex {
  C3D_Tex tex; /* RGBA8, tw x th */
  int tw, th;
  Tex3DS_SubTexture sub;
  C2D_Image img;
  int ready;
} PicTex;

/* Makes the pool (once; 0 if out of linear memory). */
int tex_init(void);
void tex_exit(void);
PicTex *tex_get(int i);
PicTex *tex_big(int i);

/* Fills a w x h picture from C64 colours per pixel (-1: transparent) in
   the palette's RGB. Call between ui_begin() and drawing. */
void tex_fill(PicTex *t, const int8_t *pixels, int w, int h, const uint32_t rgb[16]);
/* A sprite as c64_render_sprite draws it. */
void tex_sprite(PicTex *t, const JNode *set, const JNode *sprite, int with_overlay,
                const uint32_t rgb[16]);
/* Char i of a charset (8x8) as c64_render_char draws it. */
void tex_char(PicTex *t, const JNode *cs, size_t i, int ecm_bg, const uint32_t rgb[16]);
/* n sheet entries from `first`, `cols` a row, `pitch` pixels apart (8 and
   a see-through gap). In ECM an entry is a screen code: char e & 63 on
   background e >> 6. For a big texture. */
void tex_sheet(PicTex *t, const JNode *cs, int first, int n, int cols, int pitch, int ecm,
               const uint32_t rgb[16]);
/* Building a picture: clear the top h rows (see-through), write 8x8
   blocks of C64 colours or single 0xRRGGBB pixels, then tex_done with the
   size to draw. */
void tex_clear(PicTex *t, int h);
void tex_block8(PicTex *t, int x, int y, const uint8_t px[64], const uint32_t rgb[16]);
void tex_pixel(PicTex *t, int x, int y, uint32_t rgb);
void tex_done(PicTex *t, int w, int h);
/* For writing many pixels fast: the texture's RGBA8 words (0xRRGGBBAA),
   pixel (x, y) at tex_tiled(x, y, t->tw). Then tex_done. */
static inline unsigned tex_tiled(unsigned x, unsigned y, unsigned tw) {
  unsigned tile = ((y >> 3) * (tw >> 3) + (x >> 3)) << 6;
  unsigned z = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) |
               ((y & 4) << 3);
  return tile + z;
}
static inline uint32_t *tex_pixels(PicTex *t) { return (uint32_t *)t->tex.data; }
/* Drawn at (x, y) with each pixel sx x sy screen pixels. */
void tex_draw(const PicTex *t, float x, float y, float sx, float sy);
/* The same, see-through: alpha 0 (invisible) to 1. */
void tex_draw_alpha(const PicTex *t, float x, float y, float sx, float sy, float alpha);

#endif
