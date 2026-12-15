/* C64 bitmap pixels (see bitmap.h), ported from src/c64/bitmap.ts. */
#include "bitmap.h"

#include <string.h>

const BitmapShape SPRITE_SHAPE = {3, 21};
const BitmapShape CHAR_SHAPE = {1, 8};

size_t bm_bytes(BitmapShape shape) { return (size_t)(shape.bytes_per_row * shape.rows); }

int bm_width(BitmapShape shape, int mc) { return shape.bytes_per_row * (mc ? 4 : 8); }

int bm_max_value(int mc) { return mc ? 3 : 1; }

static int in_range(BitmapShape shape, int mc, int x, int y) {
  return x >= 0 && x < bm_width(shape, mc) && y >= 0 && y < shape.rows;
}

int bm_get(const uint8_t *bytes, BitmapShape shape, int mc, int x, int y) {
  int bpp = mc ? 2 : 1, bit = x * bpp;
  if (!in_range(shape, mc, x, y)) return 0;
  return (bytes[y * shape.bytes_per_row + (bit >> 3)] >> (8 - bpp - (bit & 7))) &
         ((1 << bpp) - 1);
}

int bm_set(uint8_t *bytes, BitmapShape shape, int mc, int x, int y, int value) {
  int bpp = mc ? 2 : 1, bit = x * bpp, offset = 8 - bpp - (bit & 7);
  int mask = (1 << bpp) - 1;
  uint8_t *b, next;
  if (!in_range(shape, mc, x, y) || value < 0 || value > mask) return 0;
  b = &bytes[y * shape.bytes_per_row + (bit >> 3)];
  next = (uint8_t)((*b & ~(mask << offset)) | (value << offset));
  if (next == *b) return 0;
  *b = next;
  return 1;
}

void bm_read(const uint8_t *bytes, BitmapShape shape, int mc, uint8_t *pixels) {
  int w = bm_width(shape, mc), x, y;
  for (y = 0; y < shape.rows; y++) {
    for (x = 0; x < w; x++) pixels[y * w + x] = (uint8_t)bm_get(bytes, shape, mc, x, y);
  }
}

void bm_write(const uint8_t *pixels, BitmapShape shape, int mc, uint8_t *bytes) {
  int w = bm_width(shape, mc), bpp = mc ? 2 : 1, x, y;
  memset(bytes, 0, bm_bytes(shape));
  for (y = 0; y < shape.rows; y++) {
    for (x = 0; x < w; x++) {
      int bit = x * bpp;
      bytes[y * shape.bytes_per_row + (bit >> 3)] |=
          (uint8_t)((pixels[y * w + x] & ((1 << bpp) - 1)) << (8 - bpp - (bit & 7)));
    }
  }
}

/* dst(x, y) = src(map(x, y)), as the app's mapPixels. */
static void map_pixels(uint8_t *bytes, BitmapShape shape, int mc,
                       void (*map)(int x, int y, int w, int h, int a, int b, int *sx,
                                   int *sy),
                       int a, int b) {
  uint8_t src[BITMAP_MAX_PIXELS], dst[BITMAP_MAX_PIXELS];
  int w = bm_width(shape, mc), x, y;
  bm_read(bytes, shape, mc, src);
  for (y = 0; y < shape.rows; y++) {
    for (x = 0; x < w; x++) {
      int sx, sy;
      map(x, y, w, shape.rows, a, b, &sx, &sy);
      dst[y * w + x] = src[sy * w + sx];
    }
  }
  bm_write(dst, shape, mc, bytes);
}

static void map_flip_h(int x, int y, int w, int h, int a, int b, int *sx, int *sy) {
  (void)h, (void)a, (void)b;
  *sx = w - 1 - x;
  *sy = y;
}

static void map_flip_v(int x, int y, int w, int h, int a, int b, int *sx, int *sy) {
  (void)w, (void)a, (void)b;
  *sx = x;
  *sy = h - 1 - y;
}

static int wrap(int n, int m) { return ((n % m) + m) % m; }

static void map_shift(int x, int y, int w, int h, int dx, int dy, int *sx, int *sy) {
  *sx = wrap(x - dx, w);
  *sy = wrap(y - dy, h);
}

void bm_flip_h(uint8_t *bytes, BitmapShape shape, int mc) {
  map_pixels(bytes, shape, mc, map_flip_h, 0, 0);
}

void bm_flip_v(uint8_t *bytes, BitmapShape shape, int mc) {
  map_pixels(bytes, shape, mc, map_flip_v, 0, 0);
}

void bm_shift(uint8_t *bytes, BitmapShape shape, int mc, int dx, int dy) {
  map_pixels(bytes, shape, mc, map_shift, dx, dy);
}

void bm_invert(uint8_t *bytes, size_t n) {
  size_t i;
  for (i = 0; i < n; i++) bytes[i] = (uint8_t)~bytes[i];
}

int bm_fill(uint8_t *bytes, BitmapShape shape, int mc, int x, int y, int value) {
  /* Each pixel is pushed at most once per neighbour: 4 per pixel, plus one. */
  static int16_t stack[BITMAP_MAX_PIXELS * 4 + 1];
  uint8_t pixels[BITMAP_MAX_PIXELS];
  int w = bm_width(shape, mc), n = w * shape.rows, top = 0, target;
  if (!in_range(shape, mc, x, y) || value < 0 || value > bm_max_value(mc)) return 0;
  target = bm_get(bytes, shape, mc, x, y);
  if (target == value) return 0;
  bm_read(bytes, shape, mc, pixels);
  stack[top++] = (int16_t)(y * w + x);
  while (top) {
    int i = stack[--top], px = i % w;
    if (pixels[i] != target) continue;
    pixels[i] = (uint8_t)value;
    if (px > 0) stack[top++] = (int16_t)(i - 1);
    if (px < w - 1) stack[top++] = (int16_t)(i + 1);
    if (i >= w) stack[top++] = (int16_t)(i - w);
    if (i + w < n) stack[top++] = (int16_t)(i + w);
  }
  bm_write(pixels, shape, mc, bytes);
  return 1;
}

void bm_line(int x0, int y0, int x1, int y1, int (*cell)(int x, int y, void *ctx),
             void *ctx) {
  int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
  int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy, x = x0, y = y0;
  for (;;) {
    if (!cell(x, y, ctx)) return;
    if (x == x1 && y == y1) return;
    {
      int e2 = 2 * err;
      if (e2 >= dy) {
        err += dy;
        x += sx;
      }
      if (e2 <= dx) {
        err += dx;
        y += sy;
      }
    }
  }
}
