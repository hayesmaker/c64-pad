/*
 * Pixel access for C64 bitmaps stored as raw bytes, as the VIC-II reads them
 * (ported from src/c64/bitmap.ts): rows of bytes, most significant bit is the
 * leftmost pixel. Hires is 1 bit per pixel; multicolour is 2 bits per pixel
 * at half the width. Switching mode never changes the bytes.
 *
 * Unlike the TypeScript functions these change the bytes in place; callers
 * keep a copy when they need the old ones (undo does).
 */
#ifndef C64PAD_BITMAP_H
#define C64PAD_BITMAP_H

#include <stddef.h>
#include <stdint.h>

typedef struct BitmapShape {
  int bytes_per_row, rows;
} BitmapShape;

extern const BitmapShape SPRITE_SHAPE; /* 24x21, 63 bytes */
extern const BitmapShape CHAR_SHAPE;   /* 8x8, 8 bytes */

/* The most pixels any shape has (a sprite's 24x21). */
#define BITMAP_MAX_PIXELS (24 * 21)

size_t bm_bytes(BitmapShape shape);
/* Width in pixels: 8 per byte in hires, 4 in multicolour. */
int bm_width(BitmapShape shape, int mc);
int bm_max_value(int mc);

int bm_get(const uint8_t *bytes, BitmapShape shape, int mc, int x, int y);
/* Returns 1 if the pixel changed. Out-of-range input changes nothing. */
int bm_set(uint8_t *bytes, BitmapShape shape, int mc, int x, int y, int value);

/* All pixels row by row, in the mode's resolution, and back. */
void bm_read(const uint8_t *bytes, BitmapShape shape, int mc, uint8_t *pixels);
void bm_write(const uint8_t *pixels, BitmapShape shape, int mc, uint8_t *bytes);

/* Whole-image changes. In multicolour, bit pairs move as one pixel. */
void bm_flip_h(uint8_t *bytes, BitmapShape shape, int mc);
void bm_flip_v(uint8_t *bytes, BitmapShape shape, int mc);
/* Scroll with wrap-around by whole pixels of the mode. */
void bm_shift(uint8_t *bytes, BitmapShape shape, int mc, int dx, int dy);
/* Every bit flipped (hires 0<->1; multicolour 00<->11, 01<->10). */
void bm_invert(uint8_t *bytes, size_t n);
/* Fills the 4-connected area of same-valued pixels at (x, y); 1 if changed. */
int bm_fill(uint8_t *bytes, BitmapShape shape, int mc, int x, int y, int value);

/* Grid cells on the line between two cells, inclusive (Bresenham, as the
   app's editor/line.ts). Calls cell() for each; stops early if it returns 0. */
void bm_line(int x0, int y0, int x1, int y1, int (*cell)(int x, int y, void *ctx),
             void *ctx);

#endif
