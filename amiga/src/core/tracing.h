/*
 * Tracing paper (src/editor/tracing/placement.ts and char-tracing.ts): a
 * reference image shown on a sprite, map or char grid to draw from. These
 * are the parts without a screen: where the image lands, which image pixel
 * each grid pixel shows, and the chars' pins. Sizes and positions are in C64
 * (hires) pixels.
 */
#ifndef C64PAD_TRACING_H
#define C64PAD_TRACING_H

#include <stddef.h>
#include <stdint.h>

#include "json.h"

typedef enum { TS_ONE, TS_WIDTH, TS_HEIGHT, TS_FIT, TS_STRETCH, TS_CUSTOM } TraceSize;

typedef struct TraceCrop {
  long top, bottom, left, right;
} TraceCrop;

typedef struct TraceSettings {
  TraceCrop crop;
  TraceSize size;
  long custom_percent; /* for TS_CUSTOM */
  int anchor;          /* 0-8: top left ... bottom right */
  long nudge_x, nudge_y;
  int opacity; /* percent, 10-100 (the app's 0.1-1) */
  int under;   /* only where the grid is still empty */
  int visible;
} TraceSettings;

typedef struct TracePlacement {
  /* the part of the image used (after cropping), in image pixels */
  long sx, sy, sw, sh;
  /* where it goes, in C64 pixels of the target (may stick out) */
  double tx, ty, tw, th;
  double scale_x, scale_y;
} TracePlacement;

void c64_trace_defaults(TraceSettings *s);
/* clampCrop: inside the image, leaving at least 1 x 1 pixel. */
TraceCrop c64_trace_clamp_crop(TraceCrop crop, long image_w, long image_h);
/* placeTracing */
void c64_trace_place(long image_w, long image_h, long target_w, long target_h, const TraceSettings *s,
                     TracePlacement *out);
/* followShift: the nudge that keeps the image over the same content after
   the target goes from from_w x from_h to to_w x to_h with its content moved
   by (dx, dy) C64 pixels. */
void c64_trace_follow_shift(TraceSettings *s, long image_w, long image_h, long from_w, long from_h, long to_w,
                            long to_h, long dx, long dy);
/* sizeCheck: the cropped size and how much wider / taller than the target. */
void c64_trace_size_check(long image_w, long image_h, long target_w, long target_h, TraceCrop crop, long *w,
                          long *h, long *wider, long *taller);
/* shiftToCell: a map's placement moved so cell (x, y) sits at the origin. */
void c64_trace_shift_to_cell(TracePlacement *p, long x, long y);

/*
 * Which image column (or row) each of n screen pixels shows, -1 where the
 * image isn't. The grid has px screen pixels per C64 pixel (0.5 at zoom 1/2
 * rows) and starts at C64 pixel `first`; each screen pixel's centre is
 * sampled, nearest
 * neighbour (the app's imageSmoothingEnabled = false). Worked out once per
 * redraw, so drawing needs no floating point.
 */
/* The image column (or row) at C64 coordinate u, or -1. */
long c64_trace_sample(double u, double t_origin, double t_size, double scale, long s_origin, long s_size);
void c64_trace_axis(double t_origin, double t_size, double scale, long s_origin, long s_size, long first,
                    double px, long n, long *out);

/* ---- the image: 8-bit grey, w x h */

typedef struct TraceImage {
  long w, h;
  uint8_t *grey;
} TraceImage;

/* Grey of an RGB colour (0xRRGGBB): Rec. 601 luma, rounded. */
int c64_trace_grey(uint32_t rgb);
/* The grey level 0..levels-1 for grey g (0 dark). */
int c64_trace_level(int g, int levels);
/* Whether a trace pixel shows at screen (x, y) for opacity percent: a 4x4
   ordered dither. 100% shows everywhere, 50% every other pixel. */
int c64_trace_dither(long x, long y, int opacity);

/* ---- char tracing */

#define TRACE_MAP_ID 48
#define MAX_TRACE_SPOTS 999

typedef struct CharTraceSpot {
  char map_id[TRACE_MAP_ID];
  long x, y;
  int pinned;
} CharTraceSpot;

typedef struct CharPin {
  long ch;
  char map_id[TRACE_MAP_ID];
  long x, y;
} CharPin;

/* A charset's char tracing: pins (by char, ascending) and how it shows. */
typedef struct CharTracePrefs {
  CharPin *pins;
  size_t n_pins;
  int opacity; /* percent */
  int under;
  int visible;
} CharTracePrefs;

void c64_char_trace_defaults(CharTracePrefs *p);
void c64_char_trace_free(CharTracePrefs *p);
/* The pin of char ch, or NULL. */
const CharPin *c64_char_pin(const CharTracePrefs *p, long ch);
/* Pin ch to (map_id, x, y), or unpin it with map_id NULL. 0: no memory. */
int c64_char_set_pin(CharTracePrefs *p, long ch, const char *map_id, long x, long y);

/* charOfCode */
long c64_char_of_code(long code, int ecm);
/* traceSources: the pin first (if its map is among maps and holds the
   cell), then the cells holding ch, in map order then row by row, the Blank
   Char's cells skipped; at most MAX_TRACE_SPOTS cells. Returns how many were
   written to out (room for MAX_TRACE_SPOTS + 1). */
size_t c64_char_trace_sources(JNode *const *maps, size_t n_maps, long ch, int ecm, const CharPin *pin,
                              CharTraceSpot *out);
/* shiftPins: pins on map_id moved by (dx, dy) cells; off the map, dropped. */
void c64_char_shift_pins(CharTracePrefs *p, const char *map_id, long dx, long dy, long width, long height);
/* dropPinRows (undo: the other way). */
void c64_char_drop_pin_rows(CharTracePrefs *p, const char *map_id, long y, long count, int undo);
/* pinBrush: the brush's chars pinned to the cells it covers at (x, y).
   pinned (room for w * h) gets the chars, first time each; *n their count.
   0: no memory. */
int c64_char_pin_brush(CharTracePrefs *p, const JNode *map, long bw, long bh, const uint16_t *cells, long x,
                       long y, int ecm, long *pinned, size_t *n);

/* ---- the tracings file (ENVARC:C64-Pad.traces, one for all projects: asset
   ids are unique, and the app too keeps tracings on the device): JSON
   { "version": 1,
     "assets": { "<sprite or map id>": { "image": "path", settings... } },
     "chars": { "<charset id>": { "pins": { "<char>": [mapId, x, y] }, ... } } } */

/* An asset's tracing: the image file and its settings. */
typedef struct TraceEntry {
  char *image; /* malloc'd path */
  TraceSettings settings;
} TraceEntry;

/* Reads an entry from the sidecar's "assets"[id]; 0 when there is none.
   Anything unreadable falls back to the defaults. */
int c64_trace_entry_get(const JNode *doc, const char *id, TraceEntry *out);
/* Writes it (image NULL removes the entry). 0: no memory. */
int c64_trace_entry_put(JNode *doc, const char *id, const TraceEntry *e);
void c64_trace_entry_free(TraceEntry *e);
/* A charset's prefs from "chars"[id] (defaults when none). 0: no memory. */
int c64_char_trace_get(const JNode *doc, const char *id, CharTracePrefs *out);
int c64_char_trace_put(JNode *doc, const char *id, const CharTracePrefs *p);
/* Every charset's prefs: shift or drop rows of map_id's pins (the app does
   this for all charsets on the device). 0: no memory. */
int c64_char_trace_shift_all(JNode *doc, const char *map_id, long dx, long dy, long width, long height);
int c64_char_trace_drop_rows_all(JNode *doc, const char *map_id, long y, long count, int undo);
/* A new, empty sidecar. */
JNode *c64_trace_doc_new(void);

#endif
