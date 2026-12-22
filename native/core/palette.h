/* C64 colour palettes, mirrored from src/c64/palette.ts (see palette_data.c). */
#ifndef C64PAD_PALETTE_H
#define C64PAD_PALETTE_H

#include <stdint.h>

#define C64_PALETTE_COUNT 7

typedef struct C64Palette {
  const char *id;
  const char *name;
  uint32_t rgb[16]; /* 0xRRGGBB by colour index */
} C64Palette;

extern const char *const c64_color_names[16];
extern const C64Palette c64_palettes[C64_PALETTE_COUNT];
/* New projects' palette, and the one for files without a (known) palette:
   DEFAULT_PALETTE_ID and LEGACY_PALETTE_ID in the app. */
extern const int c64_default_palette;
extern const int c64_legacy_palette;

/* The palette with this id, or the default palette if it is unknown. */
const C64Palette *c64_palette_find(const char *id);

#endif
