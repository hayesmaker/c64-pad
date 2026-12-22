/*
 * The Screen Worksheet (the app's editor/map/map-designer.tsx), as on the
 * Amiga (amiga/src/os/map_page.c): a map of screen codes drawn with its
 * charset.
 *
 *   bottom: the map, zoomed 1-4 times (at 1, a whole 40-column screen
 *           across); a bar of tools, zoom, grid, undo, redo, the brush and
 *           the menu. Select (or the brush) swaps the map for the charset,
 *           to tap the brush char in.
 *   top:    map and charset, the brush, the cell under the cursor, and the
 *           navigator: the whole map small, the part shown framed.
 *
 * The stylus uses the tool; the buttons work too: the d-pad moves a cursor,
 * A uses the tool, B erases, the circle pad scrolls, L/R zoom, ZL/ZR change
 * the brush, X/Y undo/redo. A stroke is one undo step.
 *
 * The map is drawn into a texture each frame at its own size, a cell at a
 * time from the chars rendered (once a frame) for the codes in view, and
 * the texture drawn scaled.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/bitmap.h"
#include "core/charmap.h"
#include "core/charset.h"
#include "core/model.h"
#include "core/palette.h"
#include "core/sprites.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"
#include "os/tex.h"
#include "os/trace.h"

#define MV (app.mv)

enum { MT_PAINT, MT_ERASE, MT_FILL, MT_PICK, MT_SELECT, MT_HAND, MT_COLOUR };

/* the stroke's value when it isn't a screen code */
#define STROKE_BLOCK (-2L)
#define STROKE_COLOUR (-3L)
#define STROKE_OWN (-4L)

/* New maps and resizes stop at 256x256, as on the Amiga; bigger maps from
   the app still open and edit. */
#define PORT_MAX_MAP 256

/* ---- the bar's buttons, left to right */

enum {
  B_PAINT,
  B_ERASE,
  B_FILL,
  B_PICK,
  B_SELECT,
  B_HAND,
  B_COLOUR,
  B_ZOOM_OUT,
  B_ZOOM_IN,
  B_GRID,
  B_UNDO,
  B_REDO,
  B_BRUSH,
  B_MENU,
  B_COUNT
};

static const char *const icons[B_COUNT][7] = {
    {".....##", "....###", "...###.", "..###..", ".###...", "##.....", "#......"},
    {".......", "...####", "..#..##", ".#..##.", "####.#.", "#..##..", "####..."},
    {"..#....", ".#.#...", "#...#..", ".#...#.", "..#.##.", "...#.#.", ".....#."},
    {".....##", "....###", "...###.", "..#.#..", ".#.#...", "#.#....", "##....."},
    {"##.#.##", "#.....#", ".......", "#.....#", ".......", "#.....#", "##.#.##"},
    {"...#...", "..###..", ".#.#.#.", "#######", ".#.#.#.", "..###..", "...#..."},
    {"...#...", "..#.#..", ".#...#.", "#.....#", "#.###.#", "#.###.#", ".#####."},
    {".###...", "#...#..", "#####..", "#...#..", ".###...", ".....#.", "......#"},
    {".###...", "#.#.#..", "#####..", "#.#.#..", ".###...", ".....#.", "......#"},
    {"#######", "#..#..#", "#..#..#", "#######", "#..#..#", "#..#..#", "#######"},
    {"..#....", ".##....", "######.", ".##...#", "..#...#", "......#", "..####."},
    {"....#..", "....##.", ".######", "#...##.", "#...#..", "#......", ".####.."},
    {NULL},
    {".......", "#######", ".......", "#######", ".......", "#######", "......."},
};

/* ---- layout */

#define VIEW_H 212
#define BAR_Y 214
#define BAR_H (SCREEN_H - BAR_Y - 2)
#define BTN_W 22
#define BTN_GAP 1

/* the charset on the bottom screen, as on the char page */
#define SHEET_X 30
#define SHEET_Y 6
#define SHEET_COLS 16
#define SHEET_PITCH 18
#define SHEET_ROWS 11

/* the navigator on the top screen */
#define NAV_W 368
#define NAV_X 16

#define BIG_NAV 0
#define BIG_VIEW 1
#define TEX_BRUSH 0

/* ---- the selection */

static JNode *cur_map(void) {
  return app.project && MV.map >= 0 ? c64_map_at(app.project, (size_t)MV.map) : NULL;
}

static const JNode *cur_cs(void) { return c64_map_charset(app.project, cur_map()); }

static const char *id_of(const JNode *n) {
  const JNode *id = j_get(n, "id");
  return id && id->type == J_STRING ? id->u.text.s : "";
}

static long map_w(void) { return c64_map_width(cur_map()); }
static long map_h(void) { return c64_map_height(cur_map()); }

/* The screen shown, for tracing paper (in C64 pixels). */
static TraceTarget trace_target(void) {
  TraceTarget t;
  t.id = cur_map() ? id_of(cur_map()) : NULL;
  t.w = map_w() * 8;
  t.h = map_h() * 8;
  return t;
}
static int code_count(void) { return cur_cs() ? (int)c64_code_count(cur_cs()) : 0; }
static int is_bitmap(void) { return c64_charset_mode(cur_cs()) == CS_BITMAP; }
static int is_ecm(void) { return c64_charset_mode(cur_cs()) == CS_ECM; }
static const uint32_t *rgb(void) {
  return c64_palette_find(c64_text(app.project, "palette", NULL))->rgb;
}

static int cell_px(void) { return 8 * MV.zoom; }
/* whole cells that fit the view */
static int view_cols(void) { return BOTTOM_W / cell_px(); }
static int view_rows(void) { return VIEW_H / cell_px(); }

static void clamp_view(void) {
  long mw = map_w(), mh = map_h();
  if (MV.vx > mw - view_cols()) MV.vx = (int)(mw - view_cols());
  if (MV.vy > mh - view_rows()) MV.vy = (int)(mh - view_rows());
  if (MV.vx < 0) MV.vx = 0;
  if (MV.vy < 0) MV.vy = 0;
}

static void brush_drop_block(void) {
  free(MV.blk);
  MV.blk = NULL;
  MV.blk_w = MV.blk_h = 0;
}

static void clamp_selection(void) {
  size_t n = c64_count(app.project, "maps");
  if (MV.map < 0 || (size_t)MV.map >= n) MV.map = n ? (int)n - 1 : 0;
  if (MV.brush >= code_count()) MV.brush = 0;
  if (MV.has_sel && (MV.sel_x + MV.sel_w > map_w() || MV.sel_y + MV.sel_h > map_h())) MV.has_sel = 0;
  if (MV.cur_x >= map_w()) MV.cur_x = (int)map_w() - 1;
  if (MV.cur_y >= map_h()) MV.cur_y = (int)map_h() - 1;
  if (MV.cur_x < 0) MV.cur_x = 0;
  if (MV.cur_y < 0) MV.cur_y = 0;
  if (MV.tool == MT_COLOUR && !is_bitmap()) MV.tool = MT_PAINT;
  if (MV.zoom < 1 || MV.zoom > 4) MV.zoom = 2;
  clamp_view();
}

/* runStart: how far through its scroll range the view is, as a 40x25 screen. */
static long run_start(long first, long shown, long cells, long screen) {
  long range = cells - shown, span = cells - screen;
  if (range <= 0 || span <= 0) return 0;
  if (first > range) first = range;
  return (first * span * 2 + range) / (range * 2);
}

void map_view_start(long *x, long *y) {
  *x = run_start(MV.vx, view_cols(), map_w(), 40);
  *y = run_start(MV.vy, view_rows(), map_h(), 25);
}

void map_view_reset(void) {
  free(MV.blk);
  memset(&app.mv, 0, sizeof app.mv);
  MV.brush = 1;
  MV.zoom = 2;
  MV.cc_slot = 3;
  MV.cc_color = 1;
}

void open_map(int i) {
  if (!app.project || i < 0 || (size_t)i >= c64_count(app.project, "maps")) return;
  if (i != MV.map) {
    MV.vx = MV.vy = MV.cur_x = MV.cur_y = 0;
    MV.has_sel = 0;
    brush_drop_block();
  }
  MV.map = i;
  MV.sheet = 0;
  clamp_selection();
  app.page = PAGE_MAP;
}

/* ---- the chars, rendered once a frame as needed */

#define MAX_CODES 1024
static struct {
  uint8_t px[64];
  uint8_t major; /* its commonest colour, for the navigator */
  unsigned stamp;
} looks[MAX_CODES];
static unsigned frame_stamp = 1;

/* The colours of a cell's 8x8 hires pixels: the char's own, or (bitmap)
   with the cell's own colours over them. */
static void cell_pixels(const JNode *cs, long code, const uint8_t *own, uint8_t out[64]) {
  int col[4], k, x, y;
  const uint8_t *d;
  if (!own) {
    int ecm = c64_charset_mode(cs) == CS_ECM;
    c64_render_char(cs, (size_t)(ecm ? code & 63 : code), ecm ? (int)(code >> 6) : 0, out);
    return;
  }
  c64_char_pixel_colors(cs, (size_t)code, 0, col);
  for (k = 0; k < 3; k++) {
    if (own[k] != CELL_COLOR_NONE) col[k + 1] = own[k];
  }
  d = c64_char_data(cs, (size_t)code);
  for (y = 0; y < 8; y++) {
    for (x = 0; x < 4; x++) {
      int v = d ? bm_get(d, CHAR_SHAPE, 1, x, y) : 0;
      out[y * 8 + 2 * x] = out[y * 8 + 2 * x + 1] = (uint8_t)col[v];
    }
  }
}

static const uint8_t *look(long code) {
  static uint8_t none[64];
  int count[16], i, best = 0;
  if (code < 0 || code >= MAX_CODES || code >= code_count()) return none;
  if (looks[code].stamp == frame_stamp) return looks[code].px;
  cell_pixels(cur_cs(), code, NULL, looks[code].px);
  memset(count, 0, sizeof count);
  for (i = 0; i < 64; i++) count[looks[code].px[i] & 15]++;
  for (i = 1; i < 16; i++) {
    if (count[i] > count[best]) best = i;
  }
  looks[code].major = (uint8_t)best;
  looks[code].stamp = frame_stamp;
  return looks[code].px;
}

/* A cell's own colours, or NULL when it has none. */
static const uint8_t *own_colors(const uint8_t *cc, long i) {
  const uint8_t *o;
  if (!cc) return NULL;
  o = cc + i * 3;
  return o[0] == CELL_COLOR_NONE && o[1] == CELL_COLOR_NONE && o[2] == CELL_COLOR_NONE ? NULL : o;
}

/* ---- edits, through undo */

static int edit_begin(void) {
  JNode *map = cur_map();
  if (!map) return 0;
  undo_close_group(&app.undo, id_of(map));
  return undo_begin(&app.undo, app.project, "maps", id_of(map), NULL);
}

static int edit_end(int began, const char *group) {
  int r = began ? undo_commit(&app.undo, app.project, group) : 1;
  if (r < 0) set_status("Not enough memory to undo that change.");
  if (r != 0) project_changed();
  return r != 0;
}

/* Resizes that moved the content, row drops and row inserts, by undo step:
   tracing paper and pins (kept outside the project) follow them through undo
   and redo, as in the app (map-shift.ts) and on the Amiga. */
#define SHIFT_LOG 32
static struct {
  unsigned long seq;
  int drop; /* 1 rows dropped, 2 inserted: a drop the other way */
  long from_w, from_h, to_w, to_h, dx, dy; /* drop: dy = y, dx = count */
} shift_log[SHIFT_LOG];
static int shift_next;

static void note_shift(const char *aid, unsigned long before, int drop, long from_w, long from_h, long to_w,
                       long to_h, long dx, long dy) {
  unsigned long seq = undo_step_seq(&app.undo, aid, 0);
  if (!seq || seq == before) return;
  shift_log[shift_next].seq = seq;
  shift_log[shift_next].drop = drop;
  shift_log[shift_next].from_w = from_w;
  shift_log[shift_next].from_h = from_h;
  shift_log[shift_next].to_w = to_w;
  shift_log[shift_next].to_h = to_h;
  shift_log[shift_next].dx = dx;
  shift_log[shift_next].dy = dy;
  shift_next = (shift_next + 1) % SHIFT_LOG;
}

static void follow_step(const char *aid, unsigned long seq, int redo) {
  int i;
  if (!seq) return;
  for (i = 0; i < SHIFT_LOG; i++) {
    if (shift_log[i].seq != seq) continue;
    if (shift_log[i].drop) {
      trace_map_rows_dropped(aid, shift_log[i].dy, shift_log[i].dx, shift_log[i].drop == 2 ? redo : !redo);
    } else if (redo) {
      trace_map_resized(aid, shift_log[i].from_w, shift_log[i].from_h, shift_log[i].to_w, shift_log[i].to_h,
                        shift_log[i].dx, shift_log[i].dy);
      MV.vx += (int)shift_log[i].dx;
      MV.vy += (int)shift_log[i].dy;
    } else {
      trace_map_resized(aid, shift_log[i].to_w, shift_log[i].to_h, shift_log[i].from_w, shift_log[i].from_h,
                        -shift_log[i].dx, -shift_log[i].dy);
      MV.vx -= (int)shift_log[i].dx;
      MV.vy -= (int)shift_log[i].dy;
    }
    MV.has_sel = 0;
    clamp_view();
    return;
  }
}

static void do_undo(int redo) {
  char aid[64];
  unsigned long seq;
  c64_copy_cut(aid, sizeof aid, id_of(cur_map()));
  undo_cancel(&app.undo);
  MV.stroking = 0;
  MV.dragging = 0;
  seq = undo_step_seq(&app.undo, aid, redo);
  if (redo ? undo_redo(&app.undo, app.project, aid) : undo_undo(&app.undo, app.project, aid)) {
    follow_step(aid, seq, redo);
    project_changed();
    clamp_selection();
  } else {
    set_status(redo ? "Nothing to redo." : "Nothing to undo.");
  }
}

/* The brush becomes code (dropping a block); with to_paint, a tool that
   doesn't use the brush gives way to Paint. */
static void choose_brush(int code, int to_paint) {
  if (code < 0 || code >= code_count()) return;
  brush_drop_block();
  MV.brush = code;
  if (to_paint && MV.tool != MT_PAINT && MV.tool != MT_FILL) MV.tool = MT_PAINT;
}

static void set_zoom(int z) {
  /* the middle of the view stays put */
  int cx = MV.vx + view_cols() / 2, cy = MV.vy + view_rows() / 2;
  if (z < 1 || z > 4 || z == MV.zoom) return;
  MV.zoom = z;
  MV.vx = cx - view_cols() / 2;
  MV.vy = cy - view_rows() / 2;
  clamp_view();
}

/* The cursor in view: the view follows it. */
static void reveal(int x, int y) {
  if (x < MV.vx) MV.vx = x;
  if (x >= MV.vx + view_cols()) MV.vx = x - view_cols() + 1;
  if (y < MV.vy) MV.vy = y;
  if (y >= MV.vy + view_rows()) MV.vy = y - view_rows() + 1;
  clamp_view();
}

/* ---- strokes */

static long floor_div(long a, long b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

static int paint_cell(int x, int y, void *ctx) {
  JNode *map = cur_map();
  long code = MV.stroke_value, old = c64_map_cell(map, x, y);
  (void)ctx;
  if (code == STROKE_BLOCK) {
    /* blocks tile on a grid from where the stroke started (use-map-strokes.ts) */
    long sx = MV.anchor_x + floor_div(x - MV.anchor_x, MV.blk_w) * MV.blk_w;
    long sy = MV.anchor_y + floor_div(y - MV.anchor_y, MV.blk_h) * MV.blk_h;
    MapRegion r;
    if (sx == MV.tile_x && sy == MV.tile_y) return 1;
    MV.tile_x = (int)sx;
    MV.tile_y = (int)sy;
    r.width = MV.blk_w;
    r.height = MV.blk_h;
    r.cells = MV.blk;
    c64_map_paste_region(map, &r, sx, sy);
    return 1;
  }
  if (code == STROKE_COLOUR || code == STROKE_OWN) {
    int want = code == STROKE_OWN ? -1 : MV.cc_color;
    if (old < 0 || c64_map_cell_color(map, x, y, MV.cc_slot) == want) return 1;
    if (c64_map_set_cell_color(map, x, y, MV.cc_slot, want, 1, 1) != 1) {
      set_status("Not enough memory for cell colours.");
    }
    return 1;
  }
  if (old >= 0 && old != code) c64_map_set_cell(map, x, y, code);
  return 1;
}

static void stroke_start(int erase, int cx, int cy, int by) {
  JNode *map = cur_map();
  int began;
  if (MV.stroking || MV.dragging) return;
  if (!erase && MV.tool == MT_FILL) {
    began = edit_begin();
    if (c64_map_flood_fill(map, cx, cy, MV.brush) == 0) set_status("Not enough memory to fill all of it.");
    edit_end(began, NULL);
    return;
  }
  if (!erase && MV.tool == MT_PICK) {
    long code = c64_map_cell(map, cx, cy);
    if (code >= 0 && code < code_count()) choose_brush((int)code, 0);
    MV.tool = MT_PAINT;
    return;
  }
  if (!erase && MV.tool == MT_SELECT) {
    MV.dragging = by == 1 ? 1 : 2;
    MV.has_sel = 1;
    MV.anchor_x = MV.sel_x = cx;
    MV.anchor_y = MV.sel_y = cy;
    MV.sel_w = MV.sel_h = 1;
    return;
  }
  if (!erase && MV.tool == MT_HAND) return;
  edit_begin();
  MV.stroking = by;
  if (MV.tool == MT_COLOUR && is_bitmap()) MV.stroke_value = erase ? STROKE_OWN : STROKE_COLOUR;
  else if (erase || MV.tool == MT_ERASE) MV.stroke_value = c64_map_blank(map);
  else MV.stroke_value = MV.blk ? STROKE_BLOCK : MV.brush;
  MV.anchor_x = MV.last_x = cx;
  MV.anchor_y = MV.last_y = cy;
  MV.tile_x = MV.tile_y = -32000;
  paint_cell(cx, cy, NULL);
}

static void stroke_to(int x, int y) {
  if (MV.dragging == 1 || MV.dragging == 2) {
    MV.sel_x = x < MV.anchor_x ? x : MV.anchor_x;
    MV.sel_y = y < MV.anchor_y ? y : MV.anchor_y;
    MV.sel_w = abs(x - MV.anchor_x) + 1;
    MV.sel_h = abs(y - MV.anchor_y) + 1;
    return;
  }
  if (!MV.stroking || (x == MV.last_x && y == MV.last_y)) return;
  bm_line(MV.last_x, MV.last_y, x, y, paint_cell, NULL);
  MV.last_x = x;
  MV.last_y = y;
}

static void stroke_end(void) {
  if (MV.dragging) {
    if (MV.dragging <= 2) {
      char t[80];
      snprintf(t, sizeof t, "Selected %dx%d at %d,%d: Menu has what to do with it.", MV.sel_w, MV.sel_h,
               MV.sel_x, MV.sel_y);
      set_status(t);
    }
    MV.dragging = 0;
    return;
  }
  if (!MV.stroking) return;
  MV.stroking = 0;
  edit_end(app.undo.pending.active, NULL);
}

/* The cell at a point on the bottom screen; with clamp, a point off the
   view or map gives the nearest. 0 when off. */
static int view_cell(int px, int py, int clamp, int *cx, int *cy) {
  long x, y;
  if (!clamp && (py < 0 || py >= VIEW_H)) return 0;
  x = MV.vx + px / cell_px();
  y = MV.vy + py / cell_px();
  if (!clamp && (x >= map_w() || y >= map_h() || px < 0)) return 0;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x >= map_w()) x = map_w() - 1;
  if (y >= map_h()) y = map_h() - 1;
  *cx = (int)x;
  *cy = (int)y;
  return 1;
}

/* ---- the selection and the brush */

static int need_selection(void) {
  if (MV.has_sel) return 1;
  message("Select an area first: the Select tool, then drag over the screen.");
  return 0;
}

static void selection_as_brush(int keep) {
  MapRegion r;
  char t[80];
  if (!need_selection()) return;
  if (c64_map_copy_region(cur_map(), MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h, &r) != 1 || !r.cells) {
    set_status("Not enough memory for a brush that big.");
    return;
  }
  if (r.width == 1 && r.height == 1) {
    int code = r.cells[0];
    c64_map_region_free(&r);
    choose_brush(code, 0);
  } else {
    brush_drop_block();
    MV.blk = r.cells;
    MV.blk_w = (int)r.width;
    MV.blk_h = (int)r.height;
    MV.brush = MV.blk[0];
    snprintf(t, sizeof t, keep ? "Copied %dx%d as the brush: Paste puts it at the selection."
                               : "Brush: a %dx%d block. It tiles as you drag.",
             MV.blk_w, MV.blk_h);
    set_status(t);
  }
  if (!keep) {
    MV.has_sel = 0;
    MV.tool = MT_PAINT;
  }
}

static void clear_selection(void) {
  JNode *map = cur_map();
  int began;
  if (!need_selection()) return;
  began = edit_begin();
  c64_map_fill_rect(map, MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h, c64_map_blank(map));
  edit_end(began, NULL);
  MV.has_sel = 0;
}

static void drop_selected_rows(void) {
  int began, r;
  char t[64], aid[64];
  unsigned long before;
  if (!need_selection()) return;
  began = edit_begin();
  c64_copy_cut(aid, sizeof aid, id_of(cur_map()));
  before = undo_step_seq(&app.undo, aid, 0);
  r = c64_map_drop_rows(cur_map(), MV.sel_y, MV.sel_h);
  if (r == 0) set_status("Not enough memory.");
  MV.has_sel = 0;
  if (edit_end(began, NULL) && r > 0) {
    trace_map_rows_dropped(aid, MV.sel_y, MV.sel_h, 0);
    note_shift(aid, before, 1, 0, 0, 0, 0, MV.sel_h, MV.sel_y);
    snprintf(t, sizeof t, MV.sel_h == 1 ? "Dropped row %d." : "Dropped rows %d-%d.", MV.sel_y,
             MV.sel_y + MV.sel_h - 1);
    set_status(t);
  }
}

/* The reverse: as many blank rows as are selected come in at the selection,
   the rows there and above move up over blank rows at the top. */
static int can_insert_rows(void) {
  return MV.has_sel && c64_map_can_insert_rows(cur_map(), MV.sel_y, MV.sel_h);
}

static void insert_selected_rows(void) {
  int began, r;
  char t[64], aid[64];
  unsigned long before;
  if (!need_selection()) return;
  if (!can_insert_rows()) return;
  began = edit_begin();
  c64_copy_cut(aid, sizeof aid, id_of(cur_map()));
  before = undo_step_seq(&app.undo, aid, 0);
  r = c64_map_insert_rows(cur_map(), MV.sel_y, MV.sel_h);
  MV.has_sel = 0;
  if (edit_end(began, NULL) && r > 0) {
    trace_map_rows_dropped(aid, MV.sel_y, MV.sel_h, 1);
    note_shift(aid, before, 2, 0, 0, 0, 0, MV.sel_h, MV.sel_y);
    snprintf(t, sizeof t, MV.sel_h == 1 ? "Inserted row %d." : "Inserted rows %d-%d.", MV.sel_y,
             MV.sel_y + MV.sel_h - 1);
    set_status(t);
  }
}

/* Each char in the selection traced from its cell there. */
static void pin_selection(void) {
  MapRegion r;
  if (!need_selection()) return;
  if (c64_map_copy_region(cur_map(), MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h, &r) <= 0) {
    set_status("Not enough memory.");
    return;
  }
  trace_pin_region(cur_map(), is_ecm(), r.width, r.height, r.cells, MV.sel_x, MV.sel_y);
  c64_map_region_free(&r);
}

/* Paste: the brush at the selection's top-left, else at the cursor. */
static void paste_brush(void) {
  JNode *map = cur_map();
  long x = MV.has_sel ? MV.sel_x : MV.cur_x, y = MV.has_sel ? MV.sel_y : MV.cur_y;
  int began = edit_begin();
  if (MV.blk) {
    MapRegion r;
    r.width = MV.blk_w;
    r.height = MV.blk_h;
    r.cells = MV.blk;
    c64_map_paste_region(map, &r, x, y);
  } else {
    c64_map_set_cell(map, x, y, MV.brush);
  }
  edit_end(began, NULL);
}

static void code_text(char *out, size_t size, long code) {
  if (code_count() > 256) snprintf(out, size, "$%03X", (unsigned)(code & 0xfff));
  else snprintf(out, size, "$%02X", (unsigned)(code & 0xff));
}

static void use_brush_as_blank(void) {
  int began;
  char t[64], c[8];
  if (MV.blk) {
    message("The blank char is one char: pick one from the charset first.");
    return;
  }
  if (MV.brush == c64_map_blank(cur_map())) {
    set_status("The brush is already the blank char.");
    return;
  }
  began = edit_begin();
  c64_map_set_blank(cur_map(), MV.brush);
  if (!edit_end(began, NULL)) return;
  code_text(c, sizeof c, MV.brush);
  snprintf(t, sizeof t, "Blank char is %s: the eraser writes it.", c);
  set_status(t);
}

/* The Colour tool: which of a bitmap cell's colours, and to what. */
static void choose_cell_colour(void) {
  static const char *const slots[] = {"Screen colour 1 (pixels 01)", "Screen colour 2 (pixels 10)",
                                      "Colour RAM (pixels 11)"};
  int s = choose("Colour tool: recolour which?", slots, 3, MV.cc_slot - 1), c;
  if (s < 0) return;
  c = choose_colour("Paint cells in", rgb(), MV.cc_color, 16, "The char's own");
  if (c < 0) return;
  MV.cc_slot = s + 1;
  MV.cc_color = c == COLOUR_NONE ? -1 : c;
  MV.tool = MT_COLOUR;
}

/* ---- maps */

/* "40x25", "40 25" or "40,25", each 1 to max_w / max_h. */
static int parse_size(const char *s, long *w, long *h, long max_w, long max_h) {
  char *end;
  *w = strtol(s, &end, 10);
  while (*end == ' ' || *end == 'x' || *end == 'X' || *end == ',' || *end == '*') end++;
  *h = strtol(end, &end, 10);
  while (*end == ' ') end++;
  return *end == 0 && *w >= 1 && *h >= 1 && *w <= max_w && *h <= max_h;
}

static int choose_from(const char *kind, const char *title, int current, int skip, int *index) {
  JNode *list = j_get(app.project, kind);
  const char **names;
  int n = list && list->type == J_ARRAY ? (int)list->u.arr.n : 0, i, k = 0, pick, at = 0;
  if (n == 0) return -1;
  names = malloc((size_t)n * sizeof *names);
  if (!names) return -1;
  for (i = 0; i < n; i++) {
    const char *s = c64_text(list->u.arr.items[i], "name", NULL);
    if (i == skip) continue;
    if (i == current) at = k;
    names[k] = s[0] ? s : "Untitled";
    index[k++] = i;
  }
  pick = k ? choose(title, names, k, at) : -1;
  free(names);
  return pick >= 0 ? index[pick] : -1;
}

void map_new_map(void) {
  char name[256], size[32], t[96];
  long w, h;
  int n, cs = 0, k, *index;
  if (!app.project) return;
  if (!free_limit_ok((int)c64_count(app.project, "maps"), "screens")) return;
  n = (int)c64_count(app.project, "charsets");
  if (n == 0) {
    message("A screen needs a charset: make one first (Menu > New charset...).");
    return;
  }
  {
    /* nextName('Map', maps) */
    size_t count = c64_count(app.project, "maps"), i;
    int taken;
    k = (int)count + 1;
    do {
      snprintf(t, sizeof t, "Map %d", k);
      taken = 0;
      for (i = 0; i < count; i++) {
        if (j_is_string(j_get(c64_map_at(app.project, i), "name"), t)) taken = 1;
      }
      if (taken) k++;
    } while (taken);
  }
  if (!prompt("New screen: name", t, name, sizeof name, 64, 0)) return;
  snprintf(t, sizeof t, "40x25");
  for (;;) {
    if (!prompt("Size in chars, width x height (a C64 screen is 40x25)", t, size, sizeof size, 12, 0)) return;
    if (parse_size(size, &w, &h, PORT_MAX_MAP, PORT_MAX_MAP)) break;
    message("The size is width x height, each 1-256 (e.g. 40x25).");
    c64_copy_cut(t, sizeof t, size);
  }
  if (n > 1) {
    index = malloc((size_t)n * sizeof *index);
    if (!index) return;
    cs = choose_from("charsets", "Draw it with which charset?", 0, -1, index);
    free(index);
    if (cs < 0) return;
  }
  k = c64_add_map(app.project, name, w, h, (size_t)cs);
  if (k <= 0) {
    message(k == 0 ? "Not enough memory for a screen that big." : "That name or size can't be used.");
    return;
  }
  project_changed();
  open_map((int)c64_count(app.project, "maps") - 1);
}

static void duplicate_map(void) {
  if (!free_limit_ok((int)c64_count(app.project, "maps"), "screens")) return;
  if (c64_duplicate_asset(app.project, "maps", (size_t)MV.map) <= 0) {
    set_status("Not enough memory to copy this screen.");
    return;
  }
  project_changed();
  open_map(MV.map + 1);
}

static void rename_map(void) {
  char buf[256];
  int began;
  if (!prompt("Screen name", c64_text(cur_map(), "name", NULL), buf, sizeof buf, 64, 0)) return;
  began = edit_begin();
  c64_set_text(cur_map(), "name", buf);
  edit_end(began, NULL);
}

/* Resize: a new size, and where the content stays (map-dialogs.tsx). */
static void resize_map(void) {
  static const char *const anchors[9] = {"Top left",    "Top",    "Top right",
                                         "Left",        "Middle", "Right",
                                         "Bottom left", "Bottom", "Bottom right"};
  JNode *map = cur_map();
  char size[32], init[32], t[96];
  /* a map from the app may be bigger already: it can shrink, not grow */
  long w, h, ax, ay, from_w, from_h, max_w = map_w() > PORT_MAX_MAP ? map_w() : PORT_MAX_MAP;
  unsigned long before;
  long max_h = map_h() > PORT_MAX_MAP ? map_h() : PORT_MAX_MAP;
  int anchor, began, r;
  snprintf(init, sizeof init, "%ldx%ld", map_w(), map_h());
  for (;;) {
    if (!prompt("New size in chars, width x height", init, size, sizeof size, 12, 0)) return;
    if (parse_size(size, &w, &h, max_w, max_h)) break;
    snprintf(t, sizeof t, "The size is width x height, up to %ldx%ld (e.g. 80x25).", max_w, max_h);
    message(t);
    c64_copy_cut(init, sizeof init, size);
  }
  if (w == map_w() && h == map_h()) return;
  anchor = choose("The content stays at", anchors, 9, 0);
  if (anchor < 0) return;
  c64_map_anchor_offset(anchor, map_w(), map_h(), w, h, &ax, &ay);
  from_w = map_w();
  from_h = map_h();
  began = edit_begin();
  before = undo_step_seq(&app.undo, id_of(map), 0);
  r = c64_map_resize(map, w, h, ax, ay, c64_map_blank(map));
  if (r <= 0) {
    undo_cancel(&app.undo);
    message(r == 0 ? "Not enough memory for a screen that big." : "That size can't be used.");
    return;
  }
  if (!edit_end(began, NULL)) return;
  map = cur_map();
  trace_map_resized(id_of(map), from_w, from_h, w, h, ax, ay);
  note_shift(id_of(map), before, 0, from_w, from_h, w, h, ax, ay);
  MV.has_sel = 0;
  MV.vx += (int)ax;
  MV.vy += (int)ay;
  clamp_selection();
  snprintf(t, sizeof t, "Screen is %ldx%ld chars (Undo puts it back).", w, h);
  set_status(t);
}

static void delete_map(void) {
  char msg[160], id[64];
  snprintf(msg, sizeof msg, "Delete the screen \"%.60s\"?\n\nThis cannot be undone.", c64_text(cur_map(), "name", NULL));
  if (ask(msg, "Delete|Keep it") != 1) return;
  c64_copy_cut(id, sizeof id, id_of(cur_map()));
  if (c64_remove_map(app.project, (size_t)MV.map) <= 0) return;
  undo_forget(&app.undo, id);
  project_changed();
  if (c64_count(app.project, "maps") == 0) {
    MV.map = 0;
    app.page = PAGE_PROJECT;
    return;
  }
  if (MV.map > 0 && (size_t)MV.map >= c64_count(app.project, "maps")) MV.map--;
  MV.vx = MV.vy = 0;
  MV.has_sel = 0;
  clamp_selection();
}

static void switch_charset(void) {
  const JNode *now = cur_cs();
  JNode *list = j_get(app.project, "charsets");
  int n = list && list->type == J_ARRAY ? (int)list->u.arr.n : 0, i, skip = -1, pick, began, r, *index;
  for (i = 0; i < n; i++) {
    if (list->u.arr.items[i] == now) skip = i;
  }
  if (n < 2) {
    set_status("This project has one charset.");
    return;
  }
  index = malloc((size_t)n * sizeof *index);
  if (!index) return;
  pick = choose_from("charsets", "Draw this screen with", -1, skip, index);
  free(index);
  if (pick < 0) return;
  began = edit_begin();
  r = c64_switch_map_charset(app.project, (size_t)MV.map, (size_t)pick);
  if (r < 0) {
    undo_cancel(&app.undo);
    message("The screen uses screen codes that charset doesn't have.");
    return;
  }
  if (r == 0) set_status("Not enough memory.");
  if (edit_end(began, NULL)) {
    brush_drop_block();
    clamp_selection();
  }
}

/* The screen's own actions, in a list of their own. */
static void screen_menu(void) {
  static const char *const items[] = {"Resize screen...", "Rename screen...",  "New screen...",
                                      "Duplicate screen", "Switch charset...", "Choose screen...",
                                      "Delete screen..."};
  int pick = choose("Screen", items, 7, 0);
  switch (pick) {
    case 0: resize_map(); break;
    case 1: rename_map(); break;
    case 2: map_new_map(); break;
    case 3: duplicate_map(); break;
    case 4: switch_charset(); break;
    case 5: {
      int *index = malloc(c64_count(app.project, "maps") * sizeof *index + 1), k;
      if (!index) break;
      k = choose_from("maps", "Screen", MV.map, -1, index);
      free(index);
      if (k >= 0) open_map(k);
      break;
    }
    case 6: delete_map(); break;
  }
}

static void map_menu(void) {
  enum {
    M_BACK,
    M_CHARSET,
    M_SEL_BRUSH,
    M_SEL_COPY,
    M_SEL_CLEAR,
    M_SEL_DROP,
    M_SEL_INSERT,
    M_SEL_NONE,
    M_SEL_PIN,
    M_TRACE,
    M_PASTE,
    M_BLANK,
    M_COLOUR,
    M_GRID,
    M_SCREEN,
    M_EXPORT,
    M_RUN_C64,
    M_SAVE,
    M_SETTINGS
  };
  const char *items[24];
  unsigned char off[24] = {0};
  char insert[48];
  int ids[24], n = 0, pick;
#define ITEM(id, text) (items[n] = (text), ids[n++] = (id))
  if (MV.has_sel) {
    ITEM(M_SEL_BRUSH, "Selection: use as the brush");
    ITEM(M_SEL_COPY, "Selection: copy as the brush, keep it");
    ITEM(M_SEL_CLEAR, "Selection: clear to the blank char");
    ITEM(M_SEL_DROP, "Selection: drop its rows");
    if (!can_insert_rows()) {
      off[n] = 1;
      snprintf(insert, sizeof insert, "Selection: insert rows (no room above)");
    } else {
      snprintf(insert, sizeof insert, MV.sel_h == 1 ? "Selection: insert a blank row" : "Selection: insert %d blank rows",
               MV.sel_h);
    }
    ITEM(M_SEL_INSERT, insert);
    ITEM(M_SEL_PIN, "Selection: pin its chars for tracing");
    ITEM(M_SEL_NONE, "Selection: deselect");
  }
  ITEM(M_SCREEN, "Screen: resize, rename, new, delete...");
  ITEM(M_CHARSET, "Pick the brush from the charset");
  ITEM(M_PASTE, MV.has_sel ? "Paste the brush at the selection" : "Paste the brush at the cursor");
  ITEM(M_BLANK, "Use the brush as the blank char");
  if (is_bitmap()) ITEM(M_COLOUR, "Colour tool: choose colour...");
  ITEM(M_GRID, MV.grid ? "Hide the grid" : "Show the grid");
  ITEM(M_TRACE, "Tracing...");
  ITEM(M_EXPORT, "Export...");
  ITEM(M_RUN_C64, PRO_LABEL("Run on C64"));
  ITEM(M_SAVE, "Save project");
  ITEM(M_SETTINGS, "Settings");
  ITEM(M_BACK, "Back to the project");
#undef ITEM
  pick = choose_enabled("Screen Worksheet", items, off, n, 0);
  if (pick < 0) return;
  switch (ids[pick]) {
    case M_BACK: app.page = PAGE_PROJECT; break;
    case M_CHARSET: MV.sheet = 1; break;
    case M_SEL_BRUSH: selection_as_brush(0); break;
    case M_SEL_COPY: selection_as_brush(1); break;
    case M_SEL_CLEAR: clear_selection(); break;
    case M_SEL_DROP: drop_selected_rows(); break;
    case M_SEL_INSERT: insert_selected_rows(); break;
    case M_SEL_NONE: MV.has_sel = 0; break;
    case M_SEL_PIN: pin_selection(); break;
    case M_TRACE: {
      TraceTarget t = trace_target();
      trace_menu(&t);
      break;
    }
    case M_PASTE: paste_brush(); break;
    case M_BLANK: use_brush_as_blank(); break;
    case M_COLOUR: choose_cell_colour(); break;
    case M_GRID: MV.grid = !MV.grid; break;
    case M_SCREEN: screen_menu(); break;
    case M_EXPORT: export_dialog(); break;
    case M_RUN_C64: run_on_c64(); break;
    case M_SAVE: project_save_now(); break;
    case M_SETTINGS: settings_dialog(); break;
  }
}

/* ---- drawing */

static void draw_icon(const char *const icon[7], float x, float y, UiColour c) {
  int r, k;
  for (r = 0; r < 7; r++) {
    for (k = 0; k < 7; k++) {
      if (icon[r][k] == '#') ui_rect(x + k * 2, y + r * 2, 2, 2, c);
    }
  }
}

/* The navigator's picture: a pixel a cell (every step-th cell of a big
   map), in each char's commonest colour. Rebuilt every few frames. */
static int nav_step(int max_h) {
  long s = 1;
  while ((map_w() + s - 1) / s > NAV_W || (map_h() + s - 1) / s > max_h) s++;
  return (int)s;
}

static void build_nav(int step, int nw, int nh) {
  PicTex *t = tex_big(BIG_NAV);
  JNode *map = cur_map();
  const uint16_t *cells = c64_map_cells(map);
  const uint8_t *cc = c64_map_cell_colors(map);
  const uint32_t *pal = rgb();
  long mw = map_w();
  int x, y;
  if (!cells) return;
  tex_clear(t, nh);
  for (y = 0; y < nh; y++) {
    for (x = 0; x < nw; x++) {
      long i = (long)y * step * mw + (long)x * step;
      const uint8_t *own = own_colors(cc, i);
      int c;
      if (own) {
        uint8_t px[64];
        int count[16] = {0}, k;
        cell_pixels(cur_cs(), cells[i], own, px);
        for (k = 0; k < 64; k++) count[px[k] & 15]++;
        for (c = 0, k = 1; k < 16; k++) {
          if (count[k] > count[c]) c = k;
        }
      } else {
        look(cells[i]);
        c = cells[i] < MAX_CODES ? looks[cells[i]].major : 0;
      }
      tex_pixel(t, x, y, pal[c & 15]);
    }
  }
  tex_done(t, nw, nh);
}

void map_page_draw_top(void) {
  static int nav_wait;
  JNode *map = cur_map();
  const JNode *cs = cur_cs();
  const uint32_t *pal = rgb();
  char t[200], c[8], b[8];
  float y;
  ui_sheet(TOP_W);
  if (!map || !cs) return;
  snprintf(t, sizeof t, "%ldx%ld chars", map_w(), map_h());
  ui_text(TOP_W - 16, 18, TS_SMALL, UI_MUTED, UI_RIGHT, 0, t);
  y = ui_title(16, 12, TOP_W - 130, c64_text(map, "name", NULL));
  code_text(b, sizeof b, c64_map_blank(map));
  snprintf(t, sizeof t, "Charset: %s (%s)    Blank char %s", c64_text(cs, "name", NULL),
           c64_charset_mode_name(c64_charset_mode(cs)), b);
  ui_text(16, y - 2, TS_SMALL, UI_TEXT, UI_LEFT, TOP_W - 32, t);
  y += 16;

  /* the brush, and the cell at the cursor */
  ui_text(16, y + 4, TS_SMALL, UI_MUTED, UI_LEFT, 0, MV.tool == MT_COLOUR ? "Colour" : "Brush");
  if (MV.tool == MT_COLOUR) {
    static const char *const slot_names[] = {"", "screen colour 1", "screen colour 2", "colour RAM"};
    if (MV.cc_color >= 0) ui_rect_rgb(64, y, 24, 24, ui_rgb(pal[MV.cc_color & 15]));
    ui_frame(64, y, 24, 24, UI_RULE);
    snprintf(t, sizeof t, "%s in %s", MV.cc_color >= 0 ? c64_color_names[MV.cc_color & 15] : "The char's own",
             slot_names[MV.cc_slot & 3]);
  } else {
    PicTex *pt = tex_get(TEX_BRUSH);
    uint8_t px[64];
    int8_t s[64], k;
    cell_pixels(cs, MV.brush, NULL, px);
    for (k = 0; k < 64; k++) s[k] = (int8_t)px[k];
    tex_fill(pt, s, 8, 8, pal);
    tex_draw(pt, 64, y, 3, 3);
    ui_frame(63, y - 1, 26, 26, UI_RULE);
    code_text(c, sizeof c, MV.brush);
    if (MV.blk) snprintf(t, sizeof t, "A %dx%d block", MV.blk_w, MV.blk_h);
    else if (is_ecm()) snprintf(t, sizeof t, "%s: char $%02X on B%d", c, MV.brush & 63, MV.brush >> 6);
    else snprintf(t, sizeof t, "%s", c);
  }
  ui_text(96, y + 4, TS_SMALL, UI_TEXT, UI_LEFT, 120, t);
  {
    long code = c64_map_cell(map, MV.cur_x, MV.cur_y);
    code_text(c, sizeof c, code < 0 ? 0 : code);
    snprintf(t, sizeof t, "Cell %d,%d: %s", MV.cur_x, MV.cur_y, c);
    if (MV.has_sel) {
      size_t o = strlen(t);
      snprintf(t + o, sizeof t - o, "    Selection %dx%d", MV.sel_w, MV.sel_h);
    }
    ui_text(TOP_W - 16, y + 4, TS_SMALL, UI_TEXT, UI_RIGHT, 170, t);
  }
  y += 32;

  /* the navigator: the whole map, scaled to fit, the view framed */
  {
    float area_h = SCREEN_H - 42 - y, s = 1;
    int step = nav_step((int)area_h), nw = (int)((map_w() + step - 1) / step);
    int nh = (int)((map_h() + step - 1) / step);
    float ox, oy;
    while ((s + 1) * nw <= NAV_W && (s + 1) * nh <= area_h) s++;
    if (nav_wait-- <= 0 || MV.stroking) {
      build_nav(step, nw, nh);
      nav_wait = map_w() * map_h() > 128 * 128 ? 6 : 2;
    }
    ox = NAV_X + (NAV_W - s * nw) / 2;
    oy = y + (area_h - s * nh) / 2;
    ui_frame(ox - 1, oy - 1, s * nw + 2, s * nh + 2, UI_RULE);
    tex_draw(tex_big(BIG_NAV), ox, oy, s, s);
    {
      TraceTarget tt = trace_target();
      trace_draw_map_nav(&tt, ox, oy, nw, nh, step, s);
    }
    {
      float fx = ox + s * MV.vx / step, fy = oy + s * MV.vy / step;
      float fw = s * view_cols() / step, fh = s * view_rows() / step;
      if (fw > s * nw) fw = s * nw;
      if (fh > s * nh) fh = s * nh;
      ui_frame(fx - 1, fy - 1, fw + 2, fh + 2, UI_PRIMARY);
      ui_frame(fx - 2, fy - 2, fw + 4, fh + 4, UI_ON_PRIMARY);
    }
  }
  if (app.status[0]) {
    ui_text(16, SCREEN_H - 38, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, app.status);
  } else {
    TraceTarget tt = trace_target();
    trace_describe(&tt, t, sizeof t);
    if (t[0]) ui_text(16, SCREEN_H - 38, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, t);
  }
  if (trace_nudging()) ui_hints("Drag or d-pad: move the picture  R held: 8 at a time  A done");
  else if (MV.sheet) ui_hints("Tap the brush char  D-pad move  A pick  B back  L/R page  Start menu");
  else ui_hints("A tool  B erase  Pad scroll  L/R zoom  ZL/ZR brush  X undo  Y redo  Select chars");
}

/* What was tapped, acted on after the frame is drawn. */
enum { A_NONE, A_BAR, A_ENTRY, A_BLANK, A_BACK, A_MENU };

static void draw_view(void) {
  JNode *map = cur_map();
  const uint16_t *cells = c64_map_cells(map);
  const uint8_t *cc = c64_map_cell_colors(map);
  const uint32_t *pal = rgb();
  PicTex *t = tex_big(BIG_VIEW);
  long mw = map_w(), mh = map_h();
  int px = cell_px(), cols = (BOTTOM_W + px - 1) / px, rows = (VIEW_H + px - 1) / px, x, y, i;
  if (!cells) return;
  if (MV.vx + cols > mw) cols = (int)(mw - MV.vx);
  if (MV.vy + rows > mh) rows = (int)(mh - MV.vy);
  if (cols * 8 > 512) cols = 64;
  if (rows * 8 > 256) rows = 32;
  tex_clear(t, rows * 8);
  for (y = 0; y < rows; y++) {
    for (x = 0; x < cols; x++) {
      long k = (MV.vy + y) * mw + MV.vx + x;
      const uint8_t *own = own_colors(cc, k);
      if (own) {
        uint8_t p[64];
        cell_pixels(cur_cs(), cells[k], own, p);
        tex_block8(t, x * 8, y * 8, p, pal);
      } else {
        tex_block8(t, x * 8, y * 8, look(cells[k]), pal);
      }
    }
  }
  tex_done(t, cols * 8, rows * 8);
  tex_draw(t, 0, 0, MV.zoom, MV.zoom);
  if (MV.grid && MV.zoom >= 2) {
    for (i = 1; i < cols; i++) ui_rect(i * px, 0, 1, rows * px, UI_RULE_SOFT);
    for (i = 1; i < rows; i++) ui_rect(0, i * px, cols * px, 1, UI_RULE_SOFT);
  }
  /* tracing paper; "under" shows only on cells holding the blank char */
  {
    static uint8_t blank_mask[64 * 32];
    TraceTarget tt = trace_target();
    int blank = c64_map_blank(map);
    for (y = 0; y < rows; y++) {
      for (x = 0; x < cols; x++) blank_mask[y * cols + x] = cells[(MV.vy + y) * mw + MV.vx + x] == blank;
    }
    trace_draw_map_view(&tt, MV.vx, MV.vy, MV.zoom, cols, rows, blank_mask);
  }
  /* the map's edge, when it ends inside the view */
  if (cols * px < BOTTOM_W) ui_rect(cols * px, 0, 1, rows * px, UI_RULE);
  if (rows * px < VIEW_H) ui_rect(0, rows * px, cols * px + 1, 1, UI_RULE);

  if (MV.has_sel) {
    float sx = (MV.sel_x - MV.vx) * px, sy = (MV.sel_y - MV.vy) * px;
    ui_frame(sx - 1, sy - 1, MV.sel_w * px + 2, MV.sel_h * px + 2, UI_ON_PRIMARY);
    ui_frame(sx, sy, MV.sel_w * px, MV.sel_h * px, UI_PRIMARY);
  }
  if (MV.cursor_shown) {
    float cx = (MV.cur_x - MV.vx) * px, cy = (MV.cur_y - MV.vy) * px;
    int w = MV.blk && MV.tool == MT_PAINT ? MV.blk_w : 1, h = MV.blk && MV.tool == MT_PAINT ? MV.blk_h : 1;
    ui_frame(cx - 1, cy - 1, w * px + 2, h * px + 2, UI_PRIMARY);
    ui_frame(cx, cy, w * px, h * px, UI_ON_PRIMARY);
  }
}

static int bar_shown(int b) { return b != B_COLOUR || is_bitmap(); }

static void draw_bar(int *act, int *arg) {
  const uint32_t *pal = rgb();
  float x = 3;
  int b;
  ui_rect(0, BAR_Y - 2, BOTTOM_W, SCREEN_H - BAR_Y + 2, UI_PAPER);
  ui_hline(0, BOTTOM_W, BAR_Y - 2, UI_RULE);
  for (b = 0; b < B_COUNT; b++) {
    int on = (b <= B_COLOUR && MV.tool == b) || (b == B_GRID && MV.grid);
    float w = b == B_BRUSH ? 30 : BTN_W;
    if (!bar_shown(b)) continue;
    if (b == B_ZOOM_OUT || b == B_UNDO || b == B_BRUSH) x += 4;
    if (b == B_MENU) x = BOTTOM_W - 3 - BTN_W;
    if (on) ui_rect(x, BAR_Y, w, BAR_H, UI_PRIMARY);
    if (b == B_BRUSH) {
      /* the brush char (or the colour, with the Colour tool) */
      if (MV.tool == MT_COLOUR) {
        if (MV.cc_color >= 0) ui_rect_rgb(x + 4, BAR_Y + 2, w - 8, BAR_H - 4, ui_rgb(pal[MV.cc_color & 15]));
      } else {
        tex_draw(tex_get(TEX_BRUSH), x + 7, BAR_Y + (BAR_H - 16) / 2, 2, 2);
      }
      ui_frame(x + 3, BAR_Y + 1, w - 6, BAR_H - 2, UI_RULE);
    } else {
      UiColour c = on ? UI_ON_PRIMARY : UI_TEXT;
      if ((b == B_ZOOM_OUT && MV.zoom <= 1) || (b == B_ZOOM_IN && MV.zoom >= 4)) c = UI_MUTED;
      draw_icon(icons[b], x + (w - 14) / 2, BAR_Y + (BAR_H - 14) / 2, c);
    }
    if (ui_tap(x, BAR_Y - 2, w, BAR_H + 4)) {
      *act = A_BAR;
      *arg = b;
    }
    x += w + BTN_GAP;
  }
}

static int sheet_rows(void) { return (code_count() + SHEET_COLS - 1) / SHEET_COLS; }

static void sheet_reveal(int e) {
  int row = e / SHEET_COLS;
  if (row < MV.sheet_top) MV.sheet_top = row;
  if (row >= MV.sheet_top + SHEET_ROWS) MV.sheet_top = row - SHEET_ROWS + 1;
}

static void draw_sheet(int *act, int *arg) {
  static float drag_from;
  static int drag_top;
  const JNode *cs = cur_cs();
  int total = code_count(), rows = sheet_rows(), first, n, i;
  char t[24];

  if (ui_in.down & KEY_TOUCH) {
    drag_from = ui_in.ty;
    drag_top = MV.sheet_top;
  } else if (ui_in.touching && ui_in.dragged && ui_in.press_y < BAR_Y) {
    MV.sheet_top = drag_top - (int)((ui_in.ty - drag_from) / SHEET_PITCH);
  }
  if (MV.sheet_top > rows - SHEET_ROWS) MV.sheet_top = rows - SHEET_ROWS;
  if (MV.sheet_top < 0) MV.sheet_top = 0;

  first = MV.sheet_top * SHEET_COLS;
  n = total - first;
  if (n > SHEET_ROWS * SHEET_COLS) n = SHEET_ROWS * SHEET_COLS;
  tex_sheet(tex_big(BIG_VIEW), cs, first, n, SHEET_COLS, SHEET_PITCH / 2, is_ecm(), rgb());
  tex_draw(tex_big(BIG_VIEW), SHEET_X, SHEET_Y, 2, 2);
  for (i = 0; i < SHEET_ROWS && MV.sheet_top + i < rows; i++) {
    code_text(t, sizeof t, first + i * SHEET_COLS);
    ui_text(SHEET_X - 3, SHEET_Y + i * SHEET_PITCH + 1, TS_SMALL * 0.8f, UI_MUTED, UI_RIGHT, 0, t + 1);
  }
  for (i = 0; i < n; i++) {
    int e = first + i;
    float x = SHEET_X + (i % SHEET_COLS) * SHEET_PITCH, y = SHEET_Y + (i / SHEET_COLS) * SHEET_PITCH;
    if (e == MV.brush && !MV.blk) {
      ui_frame(x - 2, y - 2, 20, 20, UI_PRIMARY);
      ui_frame(x - 1, y - 1, 18, 18, UI_PRIMARY);
    } else if (e == c64_map_blank(cur_map())) {
      ui_frame(x - 1, y - 1, 18, 18, UI_RULE);
    }
    if (ui_tap(x - 1, y - 1, SHEET_PITCH, SHEET_PITCH)) {
      *act = A_ENTRY;
      *arg = e;
    }
  }
  if (rows > SHEET_ROWS) {
    float h = SHEET_ROWS * SHEET_PITCH, bar_h = h * SHEET_ROWS / rows;
    float bar_y = SHEET_Y + (h - bar_h) * MV.sheet_top / (rows - SHEET_ROWS);
    ui_rect(BOTTOM_W - 5, bar_y, 2, bar_h, UI_RULE);
  }
  ui_text(8, BAR_Y + 4, TS_SMALL * 0.85f, UI_MUTED, UI_LEFT, 120, "Framed grey: the blank char");
  if (ui_button(130, BAR_Y - 2, 90, BAR_H + 2, "Brush = blank", 0)) *act = A_BLANK;
  if (ui_button(224, BAR_Y - 2, 46, BAR_H + 2, "Menu", 0)) *act = A_MENU;
  if (ui_button(274, BAR_Y - 2, BOTTOM_W - 4 - 274, BAR_H + 2, "Map", 1)) *act = A_BACK;
}

/* ---- each frame */

static void move_cursor(int dx, int dy) {
  MV.cursor_shown = 1;
  MV.cur_x += dx;
  MV.cur_y += dy;
  if (MV.cur_x < 0) MV.cur_x = 0;
  if (MV.cur_y < 0) MV.cur_y = 0;
  if (MV.cur_x >= map_w()) MV.cur_x = (int)map_w() - 1;
  if (MV.cur_y >= map_h()) MV.cur_y = (int)map_h() - 1;
  reveal(MV.cur_x, MV.cur_y);
  if (MV.stroking >= 2 || MV.dragging == 2) stroke_to(MV.cur_x, MV.cur_y);
}

static void sheet_buttons(void) {
  u32 down = ui_in.down, rep = ui_in.repeat;
  int n = code_count(), e = MV.brush;
  if (rep & KEY_LEFT) e--;
  if (rep & KEY_RIGHT) e++;
  if (rep & KEY_UP) e -= SHEET_COLS;
  if (rep & KEY_DOWN) e += SHEET_COLS;
  if (e != MV.brush && e >= 0 && e < n) {
    choose_brush(e, 0);
    sheet_reveal(e);
  }
  if (rep & KEY_L) MV.sheet_top -= SHEET_ROWS;
  if (rep & KEY_R) MV.sheet_top += SHEET_ROWS;
  if (down & KEY_A) {
    choose_brush(MV.brush, 1);
    MV.sheet = 0;
  }
  if (down & (KEY_B | KEY_SELECT)) MV.sheet = 0;
}

static void buttons(void) {
  u32 down = ui_in.down, rep = ui_in.repeat;
  circlePosition cp;
  if (MV.sheet) {
    sheet_buttons();
    return;
  }
  if (rep & KEY_DLEFT) move_cursor(-1, 0);
  if (rep & KEY_DRIGHT) move_cursor(1, 0);
  if (rep & KEY_DUP) move_cursor(0, -1);
  if (rep & KEY_DDOWN) move_cursor(0, 1);
  /* the circle pad scrolls, quicker the further it's pushed */
  hidCircleRead(&cp);
  if (abs(cp.dx) > 40 || abs(cp.dy) > 40) {
    if (MV.pad_wait > 0) {
      MV.pad_wait--;
    } else {
      int far = abs(cp.dx) > 120 || abs(cp.dy) > 120;
      MV.vx += cp.dx > 40 ? 1 : cp.dx < -40 ? -1 : 0;
      MV.vy += cp.dy > 40 ? -1 : cp.dy < -40 ? 1 : 0;
      clamp_view();
      MV.pad_wait = far ? 1 : 5;
    }
  } else {
    MV.pad_wait = 0;
  }
  if (down & KEY_A && !MV.stroking && !MV.dragging) {
    MV.cursor_shown = 1;
    stroke_start(0, MV.cur_x, MV.cur_y, 2);
  }
  if (down & KEY_B && !MV.stroking && !MV.dragging) {
    MV.cursor_shown = 1;
    if (MV.tool == MT_SELECT && MV.has_sel) MV.has_sel = 0;
    else stroke_start(1, MV.cur_x, MV.cur_y, 3);
  }
  if ((MV.stroking == 2 || MV.dragging == 2) && !(ui_in.held & KEY_A)) stroke_end();
  if (MV.stroking == 3 && !(ui_in.held & KEY_B)) stroke_end();
  if (MV.stroking || MV.dragging) return;
  if (down & KEY_L) set_zoom(MV.zoom - 1);
  if (down & KEY_R) set_zoom(MV.zoom + 1);
  if (down & KEY_X) do_undo(0);
  if (down & KEY_Y) do_undo(1);
  if (down & KEY_ZL) choose_brush(((MV.blk ? MV.brush : MV.brush) - 1 + code_count()) % code_count(), 0);
  if (down & KEY_ZR) choose_brush((MV.brush + 1) % code_count(), 0);
  if (down & KEY_SELECT) {
    MV.sheet = 1;
    sheet_reveal(MV.brush);
  }
}

static void bar_action(int b) {
  switch (b) {
    case B_COLOUR:
      if (MV.tool == MT_COLOUR) choose_cell_colour();
      else MV.tool = MT_COLOUR;
      break;
    case B_ZOOM_OUT: set_zoom(MV.zoom - 1); break;
    case B_ZOOM_IN: set_zoom(MV.zoom + 1); break;
    case B_GRID: MV.grid = !MV.grid; break;
    case B_UNDO: do_undo(0); break;
    case B_REDO: do_undo(1); break;
    case B_BRUSH:
      if (MV.tool == MT_COLOUR) {
        choose_cell_colour();
      } else {
        MV.sheet = 1;
        sheet_reveal(MV.brush);
      }
      break;
    case B_MENU: map_menu(); break;
    default:
      if (b <= B_HAND) {
        if (b == MT_SELECT && MV.tool == MT_SELECT && MV.has_sel) MV.has_sel = 0;
        MV.tool = b;
      }
  }
}

void map_page_frame(void) {
  int act = A_NONE, arg = 0, x, y;
  clamp_selection();
  if (!cur_map() || !cur_cs() || code_count() == 0) {
    if (cur_map()) message("This screen's charset is missing.");
    app.page = PAGE_PROJECT;
    return;
  }
  frame_stamp++;
  if (trace_nudging()) {
    TraceTarget tt = trace_target();
    MV.sheet = 0;
    if (trace_nudge_frame(&tt, MV.zoom)) {
      ui_begin();
      ui_top();
      map_page_draw_top();
      ui_bottom();
      ui_sheet(BOTTOM_W);
      draw_view();
      draw_bar(&act, &arg);
      ui_end();
      return;
    }
  }
  if (ui_in.down & KEY_START && !MV.stroking && !MV.dragging) {
    map_menu();
    return;
  }
  /* the stylus on the map uses the tool */
  if (!MV.sheet && ui_in.down & KEY_TOUCH && !MV.stroking && !MV.dragging) {
    if (ui_in.ty < VIEW_H && MV.tool == MT_HAND) {
      MV.dragging = 4;
      MV.drag_x = ui_in.tx;
      MV.drag_y = ui_in.ty;
      MV.drag_vx = MV.vx;
      MV.drag_vy = MV.vy;
    } else if (view_cell(ui_in.tx, ui_in.ty, 0, &x, &y)) {
      MV.cursor_shown = 0;
      MV.cur_x = x;
      MV.cur_y = y;
      stroke_start(0, x, y, 1);
    }
  } else if (MV.dragging == 4) {
    if (ui_in.touching) {
      MV.vx = MV.drag_vx - (ui_in.tx - MV.drag_x) / cell_px();
      MV.vy = MV.drag_vy - (ui_in.ty - MV.drag_y) / cell_px();
      clamp_view();
    } else {
      MV.dragging = 0;
    }
  } else if (MV.stroking == 1 || MV.dragging == 1) {
    if (ui_in.touching) {
      view_cell(ui_in.tx, ui_in.ty, 1, &x, &y);
      MV.cur_x = x;
      MV.cur_y = y;
      stroke_to(x, y);
    } else {
      stroke_end();
    }
  }
  buttons();

  ui_begin();
  ui_top();
  map_page_draw_top();
  ui_bottom();
  ui_sheet(BOTTOM_W);
  if (MV.sheet) {
    draw_sheet(&act, &arg);
  } else {
    draw_view();
    draw_bar(&act, &arg);
  }
  ui_end();

  if (MV.stroking || MV.dragging) return;
  switch (act) {
    case A_BAR: bar_action(arg); break;
    case A_ENTRY:
      choose_brush(arg, 1);
      MV.sheet = 0;
      break;
    case A_BLANK: use_brush_as_blank(); break;
    case A_BACK: MV.sheet = 0; break;
    case A_MENU: map_menu(); break;
  }
}
