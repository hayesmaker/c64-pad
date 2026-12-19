/* Small textures for C64 pictures (tex.h). */
#include "os/tex.h"

#include <math.h>
#include <string.h>

#include "core/sprites.h"

#define TEX_SIZE 32

static PicTex pool[TEX_POOL];
static int made;

int tex_init(void) {
  int i;
  if (made) return 1;
  for (i = 0; i < TEX_POOL; i++) {
    if (!C3D_TexInit(&pool[i].tex, TEX_SIZE, TEX_SIZE, GPU_RGBA8)) {
      while (i-- > 0) C3D_TexDelete(&pool[i].tex);
      return 0;
    }
    C3D_TexSetFilter(&pool[i].tex, GPU_NEAREST, GPU_NEAREST);
    memset(pool[i].tex.data, 0, pool[i].tex.size);
    pool[i].img.tex = &pool[i].tex;
    pool[i].img.subtex = &pool[i].sub;
  }
  made = 1;
  return 1;
}

void tex_exit(void) {
  int i;
  if (!made) return;
  for (i = 0; i < TEX_POOL; i++) C3D_TexDelete(&pool[i].tex);
  made = 0;
}

PicTex *tex_get(int i) { return made && i >= 0 && i < TEX_POOL ? &pool[i] : NULL; }

/* Where pixel (x, y), counted from the top left, goes in the GPU's tiled
   layout: 8x8 tiles, Z-order inside each. */
static inline unsigned tiled(unsigned x, unsigned y) {
  unsigned tile = ((y >> 3) * (TEX_SIZE >> 3) + (x >> 3)) << 6;
  unsigned z = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) |
               ((y & 4) << 3);
  return tile + z;
}

void tex_fill(PicTex *t, const int8_t *pixels, int w, int h, const uint32_t rgb[16]) {
  u32 *data = (u32 *)t->tex.data;
  int x, y;
  if (!t) return;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      int c = pixels[y * w + x];
      /* RGBA8: 0xRRGGBBAA */
      data[tiled((unsigned)x, (unsigned)y)] = c < 0 ? 0 : (rgb[c & 15] << 8) | 0xff;
    }
  }
  C3D_TexFlush(&t->tex);
  t->sub.width = (u16)w;
  t->sub.height = (u16)h;
  t->sub.left = 0.0f;
  t->sub.top = 1.0f;
  t->sub.right = (float)w / TEX_SIZE;
  t->sub.bottom = 1.0f - (float)h / TEX_SIZE;
  t->ready = 1;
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
