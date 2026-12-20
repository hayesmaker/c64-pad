/*
 * Tracing paper on the 3DS: pictures (PNG, JPEG, BMP, GIF) loaded with
 * stb_image from sdmc:/3ds/C64-Pad/Pictures, the tracings file
 * (C64-Pad.traces, as the Amiga's), the Tracing menu, nudging, and the
 * picture drawn over a grid or the map view as a texture with alpha.
 * core/tracing.c does the sums, as on the Amiga.
 */
#ifndef C64PAD_3DS_TRACE_H
#define C64PAD_3DS_TRACE_H

#include <stddef.h>
#include <stdint.h>

#include "core/json.h"
#include "core/tracing.h"

/* What a page traces on: a sprite (24 x 21) or a map (w*8 x h*8). */
typedef struct TraceTarget {
  const char *id;
  long w, h; /* in C64 pixels */
} TraceTarget;

/* ---- drawing (between ui_begin and ui_end) */

/* A grid of the target's whole size, px screen pixels per C64 pixel, at
   (x, y). `when` says which pass this is: TRACE_UNDER is called before the
   drawing (only see-through pixels let it show, so a sprite), TRACE_OVER
   after it; the picture is drawn in the pass its setting asks for. With
   mask (one byte per C64 pixel, w x h, 1 where the picture may show),
   "under" is drawn in the TRACE_OVER pass through the mask instead (a
   char, whose pixels are all solid). */
enum { TRACE_UNDER, TRACE_OVER };
void trace_draw_grid(const TraceTarget *t, float x, float y, int px, int when, const uint8_t *mask);

/* The map view: cells from (vx, vy), cols x rows of them, 8*zoom screen
   pixels each, at (0, 0). blank_mask (cols x rows, 1 where the cell holds
   the blank char) is where "under" lets the picture show. */
void trace_draw_map_view(const TraceTarget *t, long vx, long vy, int zoom, int cols, int rows,
                         const uint8_t *blank_mask);
/* Over the navigator: nw x nh pixels, each a cell of every step-th, at
   (x, y), scaled by s. */
void trace_draw_map_nav(const TraceTarget *t, float x, float y, int nw, int nh, int step, float s);

/* "Tracing: Fit inside, 50%, over" for the top screen; "" when none. */
void trace_describe(const TraceTarget *t, char *out, size_t size);

/* ---- the Tracing menu, on the sprite and map pages */
void trace_menu(const TraceTarget *t);

/* Nudging: started from the menu. While it's on, the page calls
   trace_nudge_frame first each frame, with its grid's place and screen
   pixels per C64 pixel; it takes the stylus (drag the picture), the d-pad
   (1 C64 pixel, R held: 8) and A/B (done) and returns 1. */
int trace_nudging(void);
int trace_nudge_frame(const TraceTarget *t, float px);
/* The hint while nudging, for the top screen; NULL when not. */
const char *trace_nudge_hint(void);

/* A map's resize (content moved by dx, dy cells) or dropped rows. */
void trace_map_resized(const char *map_id, long from_w, long from_h, long to_w, long to_h, long dx, long dy);
void trace_map_rows_dropped(const char *map_id, long y, long count, int undo);
/* Pins the chars of the region (w x h cells) to the cells they cover at
   (x, y) on map. */
void trace_pin_region(const JNode *map, int ecm, long w, long h, const uint16_t *cells, long x, long y);

/* ---- the char page: the char's cell on a traced map of its charset */

typedef struct CharTrace {
  CharTraceSpot spots[MAX_TRACE_SPOTS + 1];
  size_t n, index;
  long ch;            /* the char the spots are for (-1: stale) */
  const JNode *cs;
} CharTrace;

/* The sources for char ch of charset cs, worked out again when the char
   changes or after trace_char_stale. */
void trace_char_update(CharTrace *ct, const JNode *cs, long ch, int ecm);
void trace_char_stale(CharTrace *ct);
/* The grid's tracing, drawn after the char (mask: 64 bytes, 1 where the
   char's pixel is the background, for "under"). */
void trace_char_draw(const CharTrace *ct, const JNode *cs, float x, float y, int px, const uint8_t *mask);
/* "Traced from Round 8-1 (12, 3), 2 of 17, pinned"; "" when none. */
void trace_char_status(const CharTrace *ct, char *out, size_t size);
/* The char page's Tracing menu. */
void trace_char_menu(CharTrace *ct, const JNode *cs, long ch);
/* Steps to the next (+1) or previous (-1) cell. */
void trace_char_step(CharTrace *ct, int dir);

/* The project closes: drop the pictures (the tracings file stays). */
void trace_flush(void);

#endif
