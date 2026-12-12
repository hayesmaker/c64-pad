#include <string.h>

#include "../src/core/palette.h"
#include "test.h"

void test_palette(void) {
  const C64Palette *p = c64_palette_find("colodore");

  /* Colodore is the app's default, with C64 blue as the design's accent. */
  CHECK(strcmp(c64_palettes[c64_default_palette].id, "colodore") == 0);
  CHECK(p == &c64_palettes[c64_default_palette]);
  CHECK_EQ_UINT(p->rgb[0], 0x000000);
  CHECK_EQ_UINT(p->rgb[6], 0x2e2c9b);
  CHECK_EQ_UINT(p->rgb[14], 0x706deb);

  CHECK_EQ_UINT(c64_palette_find("pepto")->rgb[6], 0x40318d);
  CHECK(c64_palette_find("nope") == p);
  CHECK(c64_palette_find(NULL) == p);

  CHECK(strcmp(c64_color_names[0], "Black") == 0);
  CHECK(strcmp(c64_color_names[15], "Light Grey") == 0);
}
