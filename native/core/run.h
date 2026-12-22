/*
 * Run on C64: the viewer programs, ported from the app's
 * src/emulator/sprite-viewer.ts, charmap-viewer.ts, bitmap-viewer.ts and
 * map-sprites.ts.
 * Each is a prebuilt stub (the stubs folder's .asm files, embedded by tools/gen-stubs.mjs)
 * with the asset's data and a configuration patched in, so no assembler is
 * needed. The .prg must be byte for byte the app's (tests/test_export.c).
 *
 * Each returns 1 with the .prg in out, 0 when out of memory and -1 when
 * the app would refuse (it throws).
 */
#ifndef C64PAD_RUN_H
#define C64PAD_RUN_H

#include <stddef.h>

#include "export.h"
#include "json.h"

extern const unsigned char c64_sprite_viewer_stub[];
extern const size_t c64_sprite_viewer_stub_len;
extern const unsigned char c64_charmap_viewer_stub[];
extern const size_t c64_charmap_viewer_stub_len;
extern const unsigned char c64_bitmap_viewer_stub[];
extern const size_t c64_bitmap_viewer_stub_len;
extern const unsigned char c64_map_sprites_stub[];
extern const size_t c64_map_sprites_stub_len;

/* spriteSetShowcase + buildViewerPrg: sprite `selected` (index in the set)
   large in the middle with its overlay, or animation `animation` (index,
   -1 for none) playing there, the rest along the bottom, on `background`
   with a border of 14. */
int c64_run_sprites(const JNode *set, long selected, long animation, int background, ExportBuf *out);

/* charsetViewerPrg: all codes as a 16 x 16 grid (bitmap: the tiles). */
int c64_run_charset(const JNode *cs, ExportBuf *out);

/* mapViewerPrg: the map from (start_x, start_y) (its top-left cell; with
   has_start 0, the top-left screen), scrolling with joystick port 2, with the
   sprites placed on it (from the project's sets and spriteOffset; NULL for none).
   *rows and *first_row say which rows fit in the C64's memory, *left_out how
   many placed sprites don't (each may be NULL). */
int c64_run_map(const JNode *map, const JNode *cs, const JNode *project, int has_start, long start_x,
                long start_y, ExportBuf *out, long *rows, long *first_row, long *left_out);

#endif
