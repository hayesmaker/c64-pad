#include <string.h>

#include "palette.h"

const C64Palette *c64_palette_find(const char *id) {
  int i;
  if (id) {
    for (i = 0; i < C64_PALETTE_COUNT; i++) {
      if (strcmp(c64_palettes[i].id, id) == 0) return &c64_palettes[i];
    }
  }
  return &c64_palettes[c64_default_palette];
}
