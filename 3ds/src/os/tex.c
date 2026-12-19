/* Small textures for C64 pictures (tex.h). */
#include "os/tex.h"

#include <math.h>
#include <string.h>

#include "core/charset.h"
#include "core/sprites.h"

#define TEX_SIZE 32
/* the sheet textures: 256 chars with gaps, 32 a row, or a scrolling part
   of a bigger bitmap charset */
#define BIG_W 512
#define BIG_H 256

static PicTex pool[TEX_POOL];
static PicTex big[TEX_BIG];
static int made;

static int make(PicTex *t, int w, int h) {
  if (!C3D_TexInit(&t->tex, (u16)w, (u16)h, GPU_RGBA8)) return 0;
  C3D_TexSetFilter(&t->tex, GPU_NEAREST, GPU_NEAREST);
  memset(t->tex.data, 0, t->tex.size);
  t->tw = w;
  t->th = h;
  t->img.tex = &t->tex;
  t->img.subtex = &t->sub;
  return 1;
}

int tex_init(void) {
  int i;
  if (made) return 1;
  for (i = 0; i < TEX_POOL; i++) {
    if (!make(&pool[i], TEX_SIZE, TEX_SIZE)) return 0;
  }
  for (i = 0; i < TEX_BIG; i++) {
    if (!make(&big[i], BIG_W, BIG_H)) return 0;
  }
  made = 1;
  return 1;
}

void tex_exit(void) {
  int i;
  if (!made) return;
  for (i = 0; i < TEX_POOL; i++) C3D_TexDelete(&pool[i].tex);
  for (i = 0; i < TEX_BIG; i++) C3D_TexDelete(&big[i].tex);
  made = 0;
}

PicTex *tex_get(int i) { return made && i >= 0 && i < TEX_POOL ? &pool[i] : NULL; }
PicTex *tex_big(int i) { return made && i >= 0 && i < TEX_BIG ? &big[i] : NULL; }

/* Where pixel (x, y), counted from the top left, goes in the GPU's tiled
   layout: 8x8 tiles, Z-order inside each. */
static inline unsigned tiled(unsigned x, unsigned y, unsigned tw) {
  unsigned tile = ((y >> 3) * (tw >> 3) + (x >> 3)) << 6;
  unsigned z = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) |
               ((y & 4) << 3);
  return tile + z;
}

static void set_sub(PicTex *t, int w, int h) {
  t->sub.width = (u16)w;
  t->sub.height = (u16)h;
  t->sub.left = 0.0f;
  t->sub.top = 1.0f;
  t->sub.right = (float)w / t->tw;
  t->sub.bottom = 1.0f - (float)h / t->th;
  t->ready = 1;
}

void tex_fill(PicTex *t, const int8_t *pixels, int w, int h, const uint32_t rgb[16]) {
  u32 *data;
  int x, y;
  if (!t) return;
  data = (u32 *)t->tex.data;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      int c = pixels[y * w + x];
      /* RGBA8: 0xRRGGBBAA */
      data[tiled((unsigned)x, (unsigned)y, (unsigned)t->tw)] = c < 0 ? 0 : (rgb[c & 15] << 8) | 0xff;
    }
  }
  C3D_TexFlush(&t->tex);
  set_sub(t, w, h);
}

void tex_char(PicTex *t, const JNode *cs, size_t i, int ecm_bg, const uint32_t rgb[16]) {
  uint8_t px[64];
  int8_t out[64];
  int k;
  if (!t) return;
  c64_render_char(cs, i, ecm_bg, px);
  for (k = 0; k < 64; k++) out[k] = (int8_t)px[k];
  tex_fill(t, out, 8, 8, rgb);
}

void tex_sheet(PicTex *t, const JNode *cs, int first, int n, int cols, int pitch, int ecm,
               const uint32_t rgb[16]) {
  u32 *data;
  int rows, w, h, e;
  if (!t || cols <= 0) return;
  rows = (n + cols - 1) / cols;
  w = cols * pitch;
  h = rows * pitch;
  if (w > t->tw) w = t->tw;
  if (h > t->th) h = t->th;
  data = (u32 *)t->tex.data;
  memset(data, 0, (size_t)t->tw * (size_t)((h + 7) & ~7) * 4); /* the gaps: see-through */
  for (e = 0; e < n; e++) {
    int entry = first + e, ox = (e % cols) * pitch, oy = (e / cols) * pitch, x, y;
    uint8_t px[64];
    if (oy + 8 > h) break;
    c64_render_char(cs, ecm ? (size_t)(entry & 63) : (size_t)entry, ecm ? entry >> 6 : 0, px);
    for (y = 0; y < 8; y++) {
      for (x = 0; x < 8; x++) {
        data[tiled((unsigned)(ox + x), (unsigned)(oy + y), (unsigned)t->tw)] =
            (rgb[px[y * 8 + x] & 15] << 8) | 0xff;
      }
    }
  }
  C3D_TexFlush(&t->tex);
  set_sub(t, w, h);
}

void tex_sprite(PicTex *t, const JNode *set, const JNode *sprite, int with_overlay,
                const uint32_t rgb[16]) {
  int8_t px[SPRITE_WIDTH * SPRITE_HEIGHT];
  if (!t) return;
  if (sprite) c64_render_sprite(set, sprite, with_overlay, px);
  else memset(px, -1, sizeof px);
  tex_fill(t, px, SPRITE_WIDTH, SPRITE_HEIGHT, rgb);
}

void tex_draw_alpha(const PicTex *t, float x, float y, float sx, float sy, float alpha) {
  C2D_ImageTint tint;
  if (!t || !t->ready) return;
  C2D_AlphaImageTint(&tint, alpha);
  C2D_DrawImageAt(t->img, floorf(x + 0.5f), floorf(y + 0.5f), 0.5f, &tint, sx, sy);
}

void tex_draw(const PicTex *t, float x, float y, float sx, float sy) {
  if (!t || !t->ready) return;
  /* on whole pixels: at half a pixel, nearest sampling makes some C64
     pixels a screen pixel wider or taller than others */
  C2D_DrawImageAt(t->img, floorf(x + 0.5f), floorf(y + 0.5f), 0.5f, NULL, sx, sy);
}

/* ---- writing pixels directly, for pictures built each frame */

void tex_clear(PicTex *t, int h) {
  if (!t) return;
  if (h > t->th) h = t->th;
  memset(t->tex.data, 0, (size_t)t->tw * (size_t)((h + 7) & ~7) * 4);
}

void tex_block8(PicTex *t, int x, int y, const uint8_t px[64], const uint32_t rgb[16]) {
  u32 *data;
  int i, k;
  if (!t || x < 0 || y < 0 || x + 8 > t->tw || y + 8 > t->th) return;
  data = (u32 *)t->tex.data;
  for (i = 0; i < 8; i++) {
    for (k = 0; k < 8; k++) {
      data[tiled((unsigned)(x + k), (unsigned)(y + i), (unsigned)t->tw)] = (rgb[px[i * 8 + k] & 15] << 8) | 0xff;
    }
  }
}

void tex_pixel(PicTex *t, int x, int y, uint32_t rgb) {
  if (!t || x < 0 || y < 0 || x >= t->tw || y >= t->th) return;
  ((u32 *)t->tex.data)[tiled((unsigned)x, (unsigned)y, (unsigned)t->tw)] = (rgb << 8) | 0xff;
}

void tex_done(PicTex *t, int w, int h) {
  if (!t) return;
  if (w > t->tw) w = t->tw;
  if (h > t->th) h = t->th;
  C3D_TexFlush(&t->tex);
  set_sub(t, w, h);
}
