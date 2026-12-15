#include <string.h>

#include "../src/core/palette.h"
#include "test.h"

void test_palette(void) {
  const C64Palette *p = c64_palette_find("colodore");
  const C64Palette *def = &c64_palettes[c64_default_palette];

  /* C64HQ for new projects; Colodore for files from before palettes. */
  CHECK(strcmp(def->id, "c64hq") == 0);
  CHECK(strcmp(c64_palettes[c64_legacy_palette].id, "colodore") == 0);
  CHECK_EQ_UINT(p->rgb[0], 0x000000);
  CHECK_EQ_UINT(p->rgb[6], 0x2e2c9b);
  CHECK_EQ_UINT(p->rgb[14], 0x706deb);

  CHECK_EQ_UINT(c64_palette_find("pepto")->rgb[6], 0x40318d);
  CHECK(c64_palette_find("nope") == def);
  CHECK(c64_palette_find(NULL) == def);

  CHECK(strcmp(c64_color_names[0], "Black") == 0);
  CHECK(strcmp(c64_color_names[15], "Light Grey") == 0);
}
