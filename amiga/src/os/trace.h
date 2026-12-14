/*
 * Tracing paper on the Amiga: pictures loaded with datatypes, the tracings
 * file (ENVARC:C64-Pad.traces), the Trace menu, and the tables a page needs
 * to draw it (core/tracing.c does the sums).
 */
#ifndef C64PAD_TRACE_H
#define C64PAD_TRACE_H

#include <exec/types.h>

#include "core/tracing.h"
#include "os/ws.h"

/* What a page traces on: a sprite (24 x 21) or a map (w*8 x h*8). */
typedef struct TraceTarget {
  const char *id;
  long w, h; /* in C64 pixels */
} TraceTarget;

/* The sprite or map page's tracing, ready to draw: wt set up for a grid of
   cw x ch screen pixels per C64 pixel at gx, gy, w x h C64 pixels. Returns
   0 when there's nothing to show. */
int trace_grid(WsTrace *wt, const TraceTarget *t, WORD gx, WORD gy, WORD cw, WORD ch, int w, int h);

/* The map view: columns and rows of cells (cell_w x cell_h at a pitch)
   from map cell (vx, vy), cols x rows of them, at screen (x0, y0). */
int trace_map_view(WsTrace *wt, const TraceTarget *t, WORD x0, WORD y0, WORD cell_w, WORD cell_h, WORD pitch_x,
                   WORD pitch_y, long vx, long vy, int cols, int rows);
/* The same over the navigator: the whole map scaled to nx x ny pixels at
   x0, y0. */
int trace_map_scaled(WsTrace *wt, const TraceTarget *t, WORD x0, WORD y0, long nx, long ny);

/* The Trace menu on the sprite and map pages, and Alt+cursor nudging.
   Return 1 when the view must be redrawn. */
int trace_menu(int id, const TraceTarget *t);
int trace_key(UWORD raw, UWORD qual, const TraceTarget *t);
/* A map's resize (content moved by dx, dy cells) or dropped rows. */
void trace_map_resized(const char *map_id, long from_w, long from_h, long to_w, long to_h, long dx, long dy);
void trace_map_rows_dropped(const char *map_id, long y, long count, int undo);
/* Pins the brush's chars to the cells it covers at (x, y) (map page). */
void trace_pin_brush(const struct JNode *map, int ecm, long bw, long bh, const uint16_t *cells, long x, long y);

/* ---- the char page: the char's cell on a traced map of its charset */

typedef struct CharTrace {
  CharTraceSpot spots[MAX_TRACE_SPOTS + 1];
  size_t n, index;
} CharTrace;

/* The sources for char ch of charset cs (index kept if it still fits). */
void trace_char_sources(CharTrace *ct, const struct JNode *cs, long ch, int ecm);
/* The grid's tracing for the current source. */
int trace_char_grid(WsTrace *wt, const CharTrace *ct, const struct JNode *cs, WORD gx, WORD gy, WORD cw, WORD ch);
/* The char page's Trace menu and Alt+cursor (step through the cells). */
int trace_char_menu(int id, CharTrace *ct, const struct JNode *cs, long ch);
int trace_char_key(UWORD raw, UWORD qual, CharTrace *ct);
/* "Map (12, 3), 2 of 17, pinned" for the status line; "" when none. */
void trace_char_status(const CharTrace *ct, char *out, size_t size);
/* Whether the char page shows it under the drawing (its prefs). */
int trace_char_under(const struct JNode *cs);

/* The page's asset for the Trace menu (t NULL: none), or the charset on
   the char page and whether the char is pinned. Then trace_menus_update. */
void trace_menu_target(const TraceTarget *t, const struct JNode *cs, int pinned);
/* Ticks and checks in the Trace menu for the page shown. */
void trace_menus_update(void);
/* The screen is closing, or the project changes: drop pictures. */
void trace_flush(void);

#endif
