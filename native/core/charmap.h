/*
 * Maps (src/c64/charmap.ts, plus the map parts of project.ts): a grid of
 * screen codes, width x height up to MAX_MAP_SIZE, with the bitmap-mode
 * cell colours (3 per cell, CELL_COLOR_NONE where the char's own shows).
 *
 * Edits work in place on the map's JSON node and return 1 when done, 0 when
 * out of memory and -1 when the app would refuse (out of range).
 */
#ifndef C64PAD_CHARMAP_H
#define C64PAD_CHARMAP_H

#include <stddef.h>
#include <stdint.h>

#include "json.h"

/* A rectangle of screen codes (Region), cells malloc'd. */
typedef struct MapRegion {
  long width, height;
  uint16_t *cells;
} MapRegion;

long c64_map_width(const JNode *map);
long c64_map_height(const JNode *map);
uint16_t *c64_map_cells(const JNode *map);
/* NULL until a cell is recoloured. */
uint8_t *c64_map_cell_colors(const JNode *map);
int c64_map_blank(const JNode *map);
/* The code at (x, y), or -1 outside the map. */
long c64_map_cell(const JNode *map, long x, long y);

int c64_map_set_cell(JNode *map, long x, long y, long code);
/* fillRect, clipped to the map. */
int c64_map_fill_rect(JNode *map, long x, long y, long w, long h, long code);
/* floodFillMap: the 4-connected area of equal codes at (x, y). */
int c64_map_flood_fill(JNode *map, long x, long y, long code);
/* copyRegion (clipped; may be empty). */
int c64_map_copy_region(const JNode *map, long x, long y, long w, long h, MapRegion *out);
void c64_map_region_free(MapRegion *r);
/* pasteRegion: top-left at (x, y); parts outside the map are dropped. */
int c64_map_paste_region(JNode *map, const MapRegion *r, long x, long y);
/* dropRows: rows y..y+count-1 out, the rows above move down, blank rows
   come in at the top. Sprites placed on the map move with their rows (as in
   insertRows and resize), or go with them. */
int c64_map_drop_rows(JNode *map, long y, long count);
/* canInsertRows: there are rows above y to push up, and the top `count`
   rows, pushed off the map, hold only the blank char and
   no placed sprites. */
int c64_map_can_insert_rows(const JNode *map, long y, long count);
/* insertRows, the reverse of dropRows: blank rows come in at y..y+count-1,
   the rows there and above move up. -1 when there's no room. */
int c64_map_insert_rows(JNode *map, long y, long count);
/* resizeCharmap: the old top-left cell lands at (at_x, at_y); new cells
   get `fill` and no cell colours. */
int c64_map_resize(JNode *map, long width, long height, long at_x, long at_y, long fill);
/* anchorOffset: where the old top-left lands for anchor 0-8 (top left to
   bottom right). */
void c64_map_anchor_offset(int anchor, long from_w, long from_h, long to_w, long to_h, long *x,
                           long *y);
int c64_map_set_blank(JNode *map, long code);
/* getCellColor: slot 1-3; -1 for the char's own. */
int c64_map_cell_color(const JNode *map, long x, long y, int slot);
/* setCellColor on a rectangle (clipped); color -1 goes back to the char's own. */
int c64_map_set_cell_color(JNode *map, long x, long y, int slot, int color, long w, long h);

/* highestCode: the largest code in the cells or the blank. */
long c64_map_highest_code(const JNode *map);
/* mapFitsCharset */
int c64_map_fits_charset(const JNode *map, const JNode *cs);

/* ECM screen codes: char 0-63 in the low bits, background 0-3 above. */
int c64_encode_ecm(int ch, int background);
int c64_ecm_char(long code);
int c64_ecm_background(long code);

/* ---- maps in a project */

JNode *c64_map_at(const JNode *project, size_t i);
/* "New map": createCharmap({ name, width, height, charsetId }) added last.
   name NULL picks nextName('Map', ...); otherwise it is trimmed (empty is
   refused). cs is the charset's index. */
int c64_add_map(JNode *project, const char *name_utf8, long width, long height, size_t cs);
int c64_remove_map(JNode *project, size_t i);

#endif
