/*
 * The Screen Worksheet (the app's editor/map/map-designer.tsx): a map of
 * screen codes drawn with its charset.
 *
 *   left:   tool rail (paint, erase, fill, pick, select, hand, colour, grid,
 *           rulers, navigator, zoom)
 *   middle: the map view, with rulers and scroll bars; or the navigator,
 *           the whole map small, to click a place to go to
 *   bottom: the brush (a char, or a block from a selection) and blank char,
 *           then the charset's sheet to pick from (the Colour tool's
 *           colours in its place)
 *   title row: map name and size, undo, redo
 *
 * The left mouse button uses the tool, the right one erases over the map.
 * A stroke is one undo step, begun on the button going down and committed
 * when it comes up, so a big map is copied once a stroke, not once a cell.
 *
 * Cells are drawn from a cache: each screen code is rendered once into an
 * off-screen bitmap at the zoom shown, then blitted. Without the memory for
 * it, cells are drawn pixel run by pixel run.
 */
#include <devices/inputevent.h>
#include <graphics/gfx.h>
#include <graphics/gfxmacros.h>
#include <graphics/rastport.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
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
#include "os/menu_ids.h"
#include "os/pad.h"
#include "os/trace.h"
#include "os/ws.h"

#define RP (app.win->RPort)
#define MV (app.mv)
#define wide ws_wide

enum { TOOL_PAINT, TOOL_ERASE, TOOL_FILL, TOOL_PICK, TOOL_SELECT, TOOL_HAND, TOOL_COLOUR };

enum {
  RAIL_PAINT,
  RAIL_ERASE,
  RAIL_FILL,
  RAIL_PICK,
  RAIL_SELECT,
  RAIL_HAND,
  RAIL_COLOUR,
  RAIL_GRID,
  RAIL_RULERS,
  RAIL_NAV,
  RAIL_ZOOM_IN,
  RAIL_ZOOM_OUT,
  RAIL_COUNT
};

enum {
  H_VIEWAREA = HIT_SHEET,
  H_CHARS,
  H_PAGE_UP,
  H_PAGE_DOWN,
  H_HBAR,
  H_VBAR,
  H_BLANK,
  H_UNDO, /* the title row: H_UNDO..H_SET */
  H_REDO,
  H_VIEW,
  H_SET,
  H_SEL_BRUSH, /* the brush row, with a selection: H_SEL_BRUSH..H_SEL_INSERT */
  H_SEL_CLEAR,
  H_SEL_DROP,
  H_SEL_INSERT,
  H_SLOT1, /* the Colour tool: H_SLOT1..H_OWN */
  H_SLOT2,
  H_SLOT3,
  H_OWN,
  H_RAIL = HIT_SHEET + 60,     /* + RAIL_* */
  H_PALETTE = HIT_SHEET + 100, /* + colour */
};

static const WsTool tools[RAIL_COUNT] = {
    {{".....##", "....###", "...###.", "..###..", ".###...", "##.....", "#......"},
     "Paint with the brush (D)", 0},
    {{".......", "...####", "..#..##", ".#..##.", "####.#.", "#..##..", "####..."},
     "Erase: writes the blank char (E, or the right button)", 0},
    {{"..#....", ".#.#...", "#...#..", ".#...#.", "..#.##.", "...#.#.", ".....#."},
     "Fill with the brush char (F)", 0},
    {{".....##", "....###", "...###.", "..#.#..", ".#.#...", "#.#....", "##....."},
     "Pick a char from the screen (K)", 0},
    {{"##.#.##", "#.....#", ".......", "#.....#", ".......", "#.....#", "##.#.##"},
     "Select an area (S)", 0},
    {{"...#...", "..###..", ".#.#.#.", "#######", ".#.#.#.", "..###..", "...#..."},
     "Hand: drag to move around the screen (H)", 0},
    {{"...#...", "..#.#..", ".#...#.", "#.....#", "#.###.#", "#.###.#", ".#####."},
     "Colour: a bitmap cell's own colours (C)", 0},
    {{"#######", "#..#..#", "#..#..#", "#######", "#..#..#", "#..#..#", "#######"},
     "Grid between cells (G)", 1},
    {{"#######", "##.#.#.", "#......", "##.....", "#......", "##.....", "#......"},
     "Rulers: column and row numbers (R)", 0},
    {{"#######", "#.....#", "#.###.#", "#.#.#.#", "#.###.#", "#.....#", "#######"},
     "Navigator: the whole screen, click to go there (N)", 0},
    {{".###...", "#.#.#..", "#####..", "#.#.#..", ".###...", ".....#.", "......#"}, "Zoom in (+)", 0},
    {{".###...", "#...#..", "#####..", "#...#..", ".###...", ".....#.", "......#"}, "Zoom out (-)", 0},
};

/* Zoom in half steps: screen rows per C64 pixel times two. 1 is half a
   row, so a 40-column screen fits across a PAL hires view. */
#define MAX_ZOOM 8

/* ---- layout */

typedef struct MapLayout {
  WORD x0, y0, x1, y1, status_y, content_y, lh, unit;
  int narrow;
  /* the view: cells of cell_w x cell_h at a pitch (one more with the grid) */
  WORD vx0, vy0, vx1, vy1, cell_w, cell_h, pitch_x, pitch_y;
  int cols, rows; /* whole cells that fit */
  WORD sb;        /* scroll bar thickness (height; the vertical one is wide(sb)) */
  /* the brush row and the sheet, as on the char page */
  WORD br_y, sh_x, sh_y, cw, chh, spitch_x, spitch_y, label_w, arrows_x;
  int scols, vis_rows;
  WORD rl_w, rl_h; /* the row numbers' width and column numbers' height (0: no rulers) */
  /* the navigator: the whole map in nav_w x nav_h at (nav_x, nav_y) */
  WORD nav_x, nav_y, nav_w, nav_h;
} MapLayout;

static MapLayout L;
static WsRail rail;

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
static int is_ecm(void) { return c64_charset_mode(cur_cs()) == CS_ECM; }
static int code_count(void) { return cur_cs() ? (int)c64_code_count(cur_cs()) : 0; }

/* runStart: how far through its scroll range the view is, as a 40x25 screen. */
static long run_start(long first, long shown, long cells, long screen) {
  long range = cells - shown, span = cells - screen;
  if (range <= 0 || span <= 0) return 0;
  if (first > range) first = range;
  return (first * span * 2 + range) / (range * 2);
}

void map_view_start(long *x, long *y) {
  *x = run_start(MV.vx, L.cols, map_w(), 40);
  *y = run_start(MV.vy, L.rows, map_h(), 25);
}

void map_view_reset(void) {
  free(MV.blk);
  memset(&app.mv, 0, sizeof app.mv);
  MV.brush = 1;
  MV.zoom = 0; /* chosen for the screen on first show */
  MV.cc_slot = 3;
  MV.cc_color = 1;
}

static void brush_drop_block(void) {
  free(MV.blk);
  MV.blk = NULL;
  MV.blk_w = MV.blk_h = 0;
}

/* The sheet entry framed as the brush: none for a block. */
static int brush_entry(void) { return MV.blk ? -1 : MV.brush; }

static int view_shown(void) { return !L.narrow || !MV.chars_view; }
static int chars_shown(void) { return !L.narrow || MV.chars_view; }
static int is_bitmap(void) { return c64_charset_mode(cur_cs()) == CS_BITMAP; }
/* the Colour tool's panel in place of the sheet */
static int colouring(void) { return MV.tool == TOOL_COLOUR && is_bitmap(); }
static int sheet_rows(void);

static void clamp_view(void) {
  long mw = map_w(), mh = map_h();
  if (MV.vx > mw - L.cols) MV.vx = (int)(mw - L.cols);
  if (MV.vy > mh - L.rows) MV.vy = (int)(mh - L.rows);
  if (MV.vx < 0) MV.vx = 0;
  if (MV.vy < 0) MV.vy = 0;
}

static void clamp_selection(void) {
  size_t n = c64_count(app.project, "maps");
  if (MV.map < 0 || (size_t)MV.map >= n) MV.map = n ? (int)n - 1 : 0;
  if (MV.brush >= code_count()) MV.brush = 0;
  if (MV.has_sel && (MV.sel_x + MV.sel_w > map_w() || MV.sel_y + MV.sel_h > map_h())) MV.has_sel = 0;
}

static void layout_sheet(WORD width) {
  static const int cols[2] = {32, 16};
  int c, gap, lab;
  WORD lw = (WORD)(text_width("$000") + 6), aw = (WORD)(text_width("^") + 8);
  L.chh = (WORD)(8 * L.unit);
  L.cw = (WORD)(8 * (wide(L.unit) > 0 ? wide(L.unit) : 1));
  for (c = 0; c < 2; c++) {
    for (gap = 1; gap >= 0; gap--) {
      for (lab = 1; lab >= 0; lab--) {
        WORD need = (WORD)(cols[c] * (L.cw + gap) + (lab ? lw : 0) + aw);
        if (need <= width || (c == 1 && gap == 0 && lab == 0)) {
          L.scols = cols[c];
          L.spitch_x = (WORD)(L.cw + gap);
          L.spitch_y = (WORD)(L.chh + gap);
          L.label_w = lab ? lw : 0;
          return;
        }
      }
    }
  }
}

static int sheet_rows(void) { return (code_count() + L.scols - 1) / L.scols; }

static void layout(void) {
  WORD rail_need, view_h;
  int max_rows;
  page_frame(&L.x0, &L.y0, &L.x1, &L.y1, &L.status_y);
  L.lh = line_height();
  L.unit = (WORD)(app.tall ? 2 : 1);
  L.narrow = L.x1 - L.x0 < 400;
  if (MV.zoom < 1) {
    /* first shown: rulers too, if there is room for them */
    MV.zoom = 2 * L.unit;
    MV.rulers = !L.narrow;
  }
  L.content_y = ws_content_y(L.narrow, L.y0);
  L.sb = (WORD)(L.lh / 2 + 2);

  /* the sheet along the bottom (narrow: on its own under the title) */
  layout_sheet((WORD)(L.x1 - L.x0));
  max_rows = sheet_rows() < 256 / L.scols ? sheet_rows() : 256 / L.scols;
  if (max_rows < 1) max_rows = 1;
  L.vis_rows = max_rows;
  if (L.narrow) {
    L.br_y = (WORD)(L.content_y + 2);
    L.sh_y = (WORD)(L.br_y + L.lh + 8);
    while (L.vis_rows > 1 && L.sh_y + L.vis_rows * L.spitch_y > L.status_y - 6) L.vis_rows--;
  } else {
    /* fewer sheet rows (paged with ^ and v) if the map would get too short:
       a row at a time, keeping 3 while the map still shows 8 char rows */
    for (;;) {
      L.sh_y = (WORD)(L.status_y - 6 - L.vis_rows * L.spitch_y);
      L.br_y = (WORD)(L.sh_y - 6 - L.lh - 4);
      view_h = (WORD)(L.br_y - 6 - L.sb - 2 - L.content_y);
      if (L.vis_rows <= 1 || view_h >= 12 * 8 * L.unit) break;
      if (L.vis_rows <= 3 && view_h >= 8 * 8 * L.unit) break;
      L.vis_rows--;
    }
  }
  L.sh_x = (WORD)(L.x0 + L.label_w);
  L.arrows_x = (WORD)(L.sh_x + L.scols * L.spitch_x + 4);

  /* the view, right of the rail, above the brush row (narrow: to the status) */
  L.rl_h = (WORD)(MV.rulers ? RP->TxHeight + 3 : 0);
  L.rl_w = (WORD)(MV.rulers ? text_width("1023") + 5 : 0);
  L.vy0 = (WORD)(L.content_y + L.rl_h);
  L.vy1 = (WORD)((L.narrow ? L.status_y - 6 : L.br_y - 6) - L.sb - 3);
  view_h = (WORD)(L.vy1 - L.content_y);
  rail.tools = tools;
  rail.n = RAIL_COUNT;
  rail.hit_base = H_RAIL;
  rail.x = L.x0;
  rail.y = L.content_y;
  rail.cols = 1;
  rail.h = (WORD)(L.lh + 4);
  rail_need = ws_rail_height(tools, RAIL_COUNT, rail.h, 1);
  if (rail_need > view_h) {
    rail.cols = 2;
    rail.h = (WORD)(view_h / ((RAIL_COUNT + 1) / 2) - 2);
    if (rail.h > L.lh + 4) rail.h = (WORD)(L.lh + 4);
    if (rail.h < 9) rail.h = 9;
  }
  rail.w = (WORD)(wide((WORD)(rail.h - 2)) + 2);
  rail.bottom = (WORD)(rail.y + ws_rail_height(tools, RAIL_COUNT, rail.h, rail.cols));
  L.vx0 = (WORD)(rail.x + rail.cols * (rail.w + 2) + 6 + L.rl_w);
  L.vx1 = (WORD)(L.x1 - wide(L.sb) - 3);

  L.cell_h = (WORD)(4 * MV.zoom);
  L.cell_w = (WORD)(4 * wide((WORD)MV.zoom));
  if (L.cell_w < 2) L.cell_w = 2;
  L.pitch_x = (WORD)(L.cell_w + (MV.grid ? 1 : 0));
  L.pitch_y = (WORD)(L.cell_h + (MV.grid ? 1 : 0));
  L.cols = (L.vx1 - L.vx0) / L.pitch_x;
  L.rows = (L.vy1 - L.vy0) / L.pitch_y;
  if (L.cols < 1) L.cols = 1;
  if (L.rows < 1) L.rows = 1;
  clamp_view();

  /* the navigator: the map's shape, as big as fits (square cells) */
  {
    long mw = map_w(), mh = map_h(), vw = L.vx1 - L.vx0, vh = L.vy1 - L.vy0, h = vh, w;
    if (mw < 1 || mh < 1) mw = mh = 1;
    /* ws_wide, in longs: a 1024x1 map is very wide */
    w = h * mw / mh * app.aspect_x100 / 100;
    if (w > vw) {
      h = h * vw / w;
      w = h * mw / mh * app.aspect_x100 / 100;
      if (w > vw) w = vw;
    }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    L.nav_w = (WORD)w;
    L.nav_h = (WORD)h;
    L.nav_x = (WORD)(L.vx0 + (vw - w) / 2);
    L.nav_y = (WORD)(L.vy0 + (vh - h) / 2);
  }
}

/* ---- the cell cache, and the strip a row of cells is put together in
   (so a row costs one blit to the window, not one per cell) */

static struct BitMap *cache, *strip;
static struct RastPort cache_rp, strip_rp;
static long *cache_tag; /* the code in each slot, -1 for none */
static int cache_slots;
static WORD cache_w, cache_h, strip_w, strip_h;
#define CACHE_COLS 16
#define CACHE_BYTES 98304L

static void cache_free(void) {
  if (cache || strip) WaitBlit();
  if (cache) FreeBitMap(cache);
  if (strip) FreeBitMap(strip);
  cache = strip = NULL;
  free(cache_tag);
  cache_tag = NULL;
  cache_slots = 0;
  strip_w = strip_h = 0;
}

static void cache_invalidate(void) {
  int i;
  for (i = 0; i < cache_slots; i++) cache_tag[i] = -1;
}

static void strip_ensure(void) {
  WORD w = (WORD)(L.cols * L.pitch_x), h = L.pitch_y;
  if (strip && strip_w == w && strip_h == h) return;
  if (strip) {
    WaitBlit();
    FreeBitMap(strip);
  }
  strip = AllocBitMap((ULONG)w, (ULONG)h, SCREEN_DEPTH, 0, RP->BitMap);
  strip_w = strip ? w : 0;
  strip_h = strip ? h : 0;
  if (strip) {
    InitRastPort(&strip_rp);
    strip_rp.BitMap = strip;
  }
}

/* A cache for the zoom shown, if there is memory for one. */
static void cache_ensure(void) {
  long per, slots;
  int rows;
  strip_ensure();
  if (cache && cache_w == L.cell_w && cache_h == L.cell_h && cache_slots >= 1) return;
  if (cache) {
    WaitBlit();
    FreeBitMap(cache);
    cache = NULL;
  }
  free(cache_tag);
  cache_tag = NULL;
  cache_slots = 0;
  per = (long)L.cell_w * L.cell_h * SCREEN_DEPTH / 8;
  slots = per > 0 ? CACHE_BYTES / per : 0;
  if (slots > MAX_BITMAP_TILES) slots = MAX_BITMAP_TILES;
  if (slots < CACHE_COLS) return;
  rows = (int)((slots + CACHE_COLS - 1) / CACHE_COLS);
  cache_tag = malloc((size_t)slots * sizeof *cache_tag);
  if (!cache_tag) return;
  cache = AllocBitMap((ULONG)(CACHE_COLS * L.cell_w), (ULONG)(rows * L.cell_h), SCREEN_DEPTH, 0,
                      RP->BitMap);
  if (!cache) {
    free(cache_tag);
    cache_tag = NULL;
    return;
  }
  InitRastPort(&cache_rp);
  cache_rp.BitMap = cache;
  cache_slots = (int)slots;
  cache_w = L.cell_w;
  cache_h = L.cell_h;
  cache_invalidate();
}

/* ---- drawing cells */

/* What drawing cells needs, looked up once per drawing rather than per cell. */
typedef struct {
  JNode *map;
  const JNode *cs;
  const uint16_t *cells;
  const uint8_t *cc;
  long mw, mh, ncodes;
} Ctx;

static int ctx_get(Ctx *c) {
  c->map = cur_map();
  if (!c->map) return 0;
  c->cs = cur_cs();
  c->cells = c64_map_cells(c->map);
  c->cc = c64_map_cell_colors(c->map);
  c->mw = c64_map_width(c->map);
  c->mh = c64_map_height(c->map);
  c->ncodes = c->cs ? (long)c64_code_count(c->cs) : 0;
  return c->cells != NULL;
}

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

/* A cell's 8x8 pixels into cell_w x cell_h: whole blocks per pixel, or
   (zoomed out below a pixel a row) every other row or column. */
static void fill_runs(struct RastPort *rp, const uint8_t *c, WORD x, WORD y) {
  WORD sx = (WORD)(L.cell_w / 8), sy = (WORD)(L.cell_h / 8);
  int row, col;
  if (sx * 8 != L.cell_w || sy * 8 != L.cell_h) {
    int r, xx;
    for (r = 0; r < L.cell_h; r++) {
      const uint8_t *src = c + (r * 8 / L.cell_h) * 8;
      xx = 0;
      while (xx < L.cell_w) {
        int v = src[xx * 8 / L.cell_w], end = xx + 1;
        while (end < L.cell_w && src[end * 8 / L.cell_w] == v) end++;
        SetAPen(rp, (ULONG)PEN_C64(v));
        RectFill(rp, (WORD)(x + xx), (WORD)(y + r), (WORD)(x + end - 1), (WORD)(y + r));
        xx = end;
      }
    }
    return;
  }
  for (row = 0; row < 8; row++) {
    col = 0;
    while (col < 8) {
      int v = c[row * 8 + col], end = col + 1;
      while (end < 8 && c[row * 8 + end] == v) end++;
      SetAPen(rp, (ULONG)PEN_C64(v));
      RectFill(rp, (WORD)(x + col * sx), (WORD)(y + row * sy), (WORD)(x + end * sx - 1),
               (WORD)(y + (row + 1) * sy - 1));
      col = end;
    }
  }
}

/* draw_stipple's texture, into any rastport */
static void stipple(struct RastPort *rp, WORD x0, WORD y0, WORD x1, WORD y1) {
  static UWORD pattern[4] = {0xAAAA, 0xAAAA, 0x5555, 0x5555};
  UBYTE mode = rp->DrawMode, bpen = rp->BgPen;
  SetAPen(rp, PEN_RULE);
  SetBPen(rp, PEN_PAPER);
  SetDrMd(rp, JAM2);
  SetAfPt(rp, pattern, 2);
  RectFill(rp, x0, y0, x1, y1);
  SetAfPt(rp, NULL, 0);
  SetDrMd(rp, mode);
  SetBPen(rp, bpen);
}

/* Cell (cx, cy) at (x, y): into the strip's bitmap bm, or with bm NULL
   into the window. */
static void put_cell(const Ctx *c, long cx, long cy, struct RastPort *rp, struct BitMap *bm, WORD x,
                     WORD y) {
  long code = c->cells[cy * c->mw + cx];
  const uint8_t *own = NULL;
  uint8_t px[64];
  if (!c->cs || code >= c->ncodes) {
    /* a code the charset doesn't have */
    stipple(rp, x, y, (WORD)(x + L.cell_w - 1), (WORD)(y + L.cell_h - 1));
    return;
  }
  if (c->cc) {
    const uint8_t *o = c->cc + (cy * c->mw + cx) * 3;
    if (o[0] != CELL_COLOR_NONE || o[1] != CELL_COLOR_NONE || o[2] != CELL_COLOR_NONE) own = o;
  }
  if (!own && cache) {
    int slot = (int)(code % cache_slots);
    WORD bx = (WORD)((slot % CACHE_COLS) * L.cell_w), by = (WORD)((slot / CACHE_COLS) * L.cell_h);
    if (cache_tag[slot] != code) {
      cell_pixels(c->cs, code, NULL, px);
      fill_runs(&cache_rp, px, bx, by);
      cache_tag[slot] = code;
    }
    if (bm) BltBitMap(cache, bx, by, bm, x, y, L.cell_w, L.cell_h, 0xC0, 0xFF, NULL);
    else BltBitMapRastPort(cache, bx, by, rp, x, y, L.cell_w, L.cell_h, 0xC0);
    return;
  }
  cell_pixels(c->cs, code, own, px);
  fill_runs(rp, px, x, y);
}

/* ---- tracing paper over the view */

static WsTrace trace_wt;
static int traced;

static TraceTarget trace_target(void) {
  TraceTarget t;
  t.id = id_of(cur_map());
  t.w = map_w() * 8;
  t.h = map_h() * 8;
  return t;
}

/* The view's tables, after it scrolls, zooms or the tracing changes. */
static void trace_tables(void) {
  TraceTarget t = trace_target();
  traced = cur_map() && view_shown() && !MV.nav &&
           trace_map_view(&trace_wt, &t, L.vx0, L.vy0, L.cell_w, L.cell_h, L.pitch_x, L.pitch_y, MV.vx, MV.vy,
                          L.cols, L.rows);
}

/* Under the drawing: only on cells holding the blank char. */
static int trace_may(WORD x, WORD y, void *ctx) {
  JNode *map = ctx;
  long cx = MV.vx + (x - L.vx0) / L.pitch_x, cy = MV.vy + (y - L.vy0) / L.pitch_y;
  return c64_map_cell(map, cx, cy) == c64_map_blank(map);
}

/* The cells x0..x1, y0..y1 (ends exclusive) that are in view. A row of
   more than one cell is put together in the strip (grid lines included)
   and blitted to the window in one go. */
static void draw_cells(long x0, long y0, long x1, long y1) {
  Ctx c;
  long cx, cy;
  if (!view_shown() || MV.nav || !ctx_get(&c)) return;
  if (x0 < MV.vx) x0 = MV.vx;
  if (y0 < MV.vy) y0 = MV.vy;
  if (x1 > MV.vx + L.cols) x1 = MV.vx + L.cols;
  if (y1 > MV.vy + L.rows) y1 = MV.vy + L.rows;
  if (x1 > c.mw) x1 = c.mw;
  if (y1 > c.mh) y1 = c.mh;
  if (x0 >= x1 || y0 >= y1) return;
  for (cy = y0; cy < y1; cy++) {
    WORD x = (WORD)(L.vx0 + (x0 - MV.vx) * L.pitch_x), y = (WORD)(L.vy0 + (cy - MV.vy) * L.pitch_y);
    if (strip && x1 - x0 > 1) {
      WORD w = (WORD)((x1 - x0) * L.pitch_x);
      if (MV.grid) {
        SetAPen(&strip_rp, PEN_GRID_MINOR);
        RectFill(&strip_rp, 0, 0, (WORD)(w - 1), (WORD)(L.pitch_y - 1));
      }
      for (cx = x0; cx < x1; cx++) put_cell(&c, cx, cy, &strip_rp, strip, (WORD)((cx - x0) * L.pitch_x), 0);
      BltBitMapRastPort(strip, 0, 0, RP, x, y, w, L.pitch_y, 0xC0);
    } else {
      for (cx = x0; cx < x1; cx++) put_cell(&c, cx, cy, RP, NULL, (WORD)(x + (cx - x0) * L.pitch_x), y);
    }
  }
  if (traced) {
    ws_trace_area(&trace_wt, (WORD)(L.vx0 + (x0 - MV.vx) * L.pitch_x), (WORD)(L.vy0 + (y0 - MV.vy) * L.pitch_y),
                  (WORD)(L.vx0 + (x1 - MV.vx) * L.pitch_x - 1), (WORD)(L.vy0 + (y1 - MV.vy) * L.pitch_y - 1),
                  trace_wt.under ? trace_may : NULL, cur_map());
  }
}

static void draw_cell(long cx, long cy) { draw_cells(cx, cy, cx + 1, cy + 1); }

/* The selection's outline, over the cells along its edges. */
static void draw_sel_frame(void) {
  long x0, y0, x1, y1;
  WORD sx0, sy0, sx1, sy1;
  if (!MV.has_sel || !view_shown() || MV.nav) return;
  x0 = MV.sel_x > MV.vx ? MV.sel_x : MV.vx;
  y0 = MV.sel_y > MV.vy ? MV.sel_y : MV.vy;
  x1 = MV.sel_x + MV.sel_w < MV.vx + L.cols ? MV.sel_x + MV.sel_w : MV.vx + L.cols;
  y1 = MV.sel_y + MV.sel_h < MV.vy + L.rows ? MV.sel_y + MV.sel_h : MV.vy + L.rows;
  if (x0 >= x1 || y0 >= y1) return;
  sx0 = (WORD)(L.vx0 + (x0 - MV.vx) * L.pitch_x);
  sy0 = (WORD)(L.vy0 + (y0 - MV.vy) * L.pitch_y);
  sx1 = (WORD)(L.vx0 + (x1 - MV.vx) * L.pitch_x - 1 - (MV.grid ? 1 : 0));
  sy1 = (WORD)(L.vy0 + (y1 - MV.vy) * L.pitch_y - 1 - (MV.grid ? 1 : 0));
  draw_frame(sx0, sy0, sx1, sy1, PEN_PRIMARY);
  if (sx1 - sx0 > 3 && sy1 - sy0 > 3) {
    draw_frame((WORD)(sx0 + 1), (WORD)(sy0 + 1), (WORD)(sx1 - 1), (WORD)(sy1 - 1), PEN_PAPER);
  }
}

/* Redraws the cells along a selection's edges (taking its outline away). */
static void redraw_sel_edges(int x, int y, int w, int h) {
  draw_cells(x, y, x + w, y + 1);
  if (h > 1) draw_cells(x, y + h - 1, x + w, y + h);
  draw_cells(x, y + 1, x + 1, y + h - 1);
  if (w > 1) draw_cells(x + w - 1, y + 1, x + w, y + h - 1);
}

/* Scroll bars: a track with a knob, when the map is bigger than the view. */
static void bar_geometry(int vertical, WORD *t0, WORD *t1, WORD *k0, WORD *k1) {
  long total = vertical ? map_h() : map_w(), shown = vertical ? L.rows : L.cols;
  long first = vertical ? MV.vy : MV.vx;
  WORD len, klen;
  *t0 = vertical ? L.vy0 : L.vx0;
  *t1 = vertical ? L.vy1 : L.vx1;
  len = (WORD)(*t1 - *t0);
  klen = total > 0 ? (WORD)(len * (shown < total ? shown : total) / total) : len;
  if (klen < 8) klen = 8;
  *k0 = (WORD)(*t0 + (total > shown ? (len - klen) * first / (total - shown) : 0));
  *k1 = (WORD)(*k0 + klen);
}

static void draw_bars(void) {
  WORD t0, t1, k0, k1, bx0 = (WORD)(L.vx1 + 2), bx1 = (WORD)(L.vx1 + 2 + wide(L.sb));
  WORD by0 = (WORD)(L.vy1 + 2), by1 = (WORD)(L.vy1 + 2 + L.sb);
  remove_hits(H_HBAR, H_VBAR);
  if (!view_shown()) return;
  draw_fill(L.vx0, by0, bx1, by1, PEN_PAPER);
  draw_fill(bx0, L.vy0, bx1, by1, PEN_PAPER);
  if (MV.nav) return;
  if (map_w() > L.cols) {
    bar_geometry(0, &t0, &t1, &k0, &k1);
    draw_frame(t0, by0, t1, by1, PEN_RULE_SOFT);
    draw_fill(k0, (WORD)(by0 + 1), k1, (WORD)(by1 - 1), PEN_MUTED);
    add_hit(t0, by0, t1, by1, H_HBAR);
  }
  if (map_h() > L.rows) {
    bar_geometry(1, &t0, &t1, &k0, &k1);
    draw_frame(bx0, t0, bx1, t1, PEN_RULE_SOFT);
    draw_fill((WORD)(bx0 + 1), k0, (WORD)(bx1 - 1), k1, PEN_MUTED);
    add_hit(bx0, t0, bx1, t1, H_VBAR);
  }
}

/* ---- rulers: column numbers above the view, row numbers left of it */

/* The step between numbers so each has `need` pixels at `pitch` a cell. */
static long ruler_step(WORD pitch, WORD need) {
  static const long steps[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};
  int i;
  for (i = 0; i < 9; i++) {
    if (steps[i] * pitch >= need) return steps[i];
  }
  return steps[9];
}

static void draw_rulers(void) {
  long mw = map_w(), mh = map_h(), step, c, end;
  WORD lx0 = (WORD)(L.vx0 - L.rl_w), x, y, th = RP->TxHeight;
  char t[16];
  if (!L.rl_w || !view_shown()) return;
  draw_fill(lx0, L.content_y, L.vx1, (WORD)(L.vy0 - 1), PEN_PAPER);
  draw_fill(lx0, L.vy0, (WORD)(L.vx0 - 1), L.vy1, PEN_PAPER);
  if (MV.nav) return;
  /* columns: the number starts at its cell's left edge */
  snprintf(t, sizeof t, "%ld", mw - 1);
  step = ruler_step(L.pitch_x, (WORD)(text_width(t) + 6));
  end = MV.vx + L.cols < mw ? MV.vx + L.cols : mw;
  for (c = (MV.vx + step - 1) / step * step; c < end; c += step) {
    x = (WORD)(L.vx0 + (c - MV.vx) * L.pitch_x);
    snprintf(t, sizeof t, "%ld", c);
    if (x + text_width(t) > L.vx1 + wide(L.sb)) break;
    draw_text(x, (WORD)(L.content_y + 1), PEN_MUTED, t);
    draw_fill(x, (WORD)(L.vy0 - 2), x, (WORD)(L.vy0 - 1), PEN_RULE_SOFT);
  }
  /* rows: right-aligned, at the cell's top (centred when there is room) */
  step = ruler_step(L.pitch_y, (WORD)(th + 1));
  end = MV.vy + L.rows < mh ? MV.vy + L.rows : mh;
  for (c = (MV.vy + step - 1) / step * step; c < end; c += step) {
    y = (WORD)(L.vy0 + (c - MV.vy) * L.pitch_y);
    if (L.pitch_y > th) y = (WORD)(y + (L.pitch_y - th) / 2);
    if (y + th > L.vy1 + L.sb) break;
    snprintf(t, sizeof t, "%ld", c);
    draw_text_right((WORD)(L.vx0 - 3), y, PEN_MUTED, t);
  }
}

/* ---- the navigator */

/* Each screen code's commonest colour, as a pen (n entries). */
static UBYTE *nav_pens(int n) {
  const JNode *cs = cur_cs();
  UBYTE *pens = malloc((size_t)(n > 0 ? n : 1));
  uint8_t px[64];
  int count[16], code, i, best;
  if (!pens) return NULL;
  for (code = 0; code < n; code++) {
    cell_pixels(cs, code, NULL, px);
    memset(count, 0, sizeof count);
    for (i = 0; i < 64; i++) count[px[i] & 15]++;
    best = 0;
    for (i = 1; i < 16; i++) {
      if (count[i] > count[best]) best = i;
    }
    pens[code] = (UBYTE)PEN_C64(best);
  }
  return pens;
}

/* The box round the part of the map the view shows: drawn by flipping the
   pixels, so drawing it again takes it away. */
static void nav_box(void) {
  long mw = map_w(), mh = map_h(), cols = L.cols < mw ? L.cols : mw, rows = L.rows < mh ? L.rows : mh;
  WORD x0, y0, x1, y1;
  int k;
  if (!MV.nav || !view_shown() || mw < 1 || mh < 1) return;
  x0 = (WORD)(L.nav_x + MV.vx * L.nav_w / mw);
  y0 = (WORD)(L.nav_y + MV.vy * L.nav_h / mh);
  x1 = (WORD)(L.nav_x + (MV.vx + cols) * L.nav_w / mw - 1);
  y1 = (WORD)(L.nav_y + (MV.vy + rows) * L.nav_h / mh - 1);
  SetDrMd(RP, COMPLEMENT);
  for (k = 0; k < 2; k++) {
    if (x1 < x0 || y1 < y0) break;
    RectFill(RP, x0, y0, x1, y0);
    if (y1 > y0) RectFill(RP, x0, y1, x1, y1);
    if (y1 - y0 > 1) {
      RectFill(RP, x0, (WORD)(y0 + 1), x0, (WORD)(y1 - 1));
      if (x1 > x0) RectFill(RP, x1, (WORD)(y0 + 1), x1, (WORD)(y1 - 1));
    }
    /* a second, inner ring when the box is big enough to keep a hole */
    if (x1 - x0 < 6 || y1 - y0 < 6) break;
    x0++;
    y0++;
    x1--;
    y1--;
  }
  SetDrMd(RP, JAM1);
}

/* Under the drawing, on the navigator: the cell under the pixel is blank. */
static int nav_may(WORD x, WORD y, void *ctx) {
  JNode *map = ctx;
  return c64_map_cell(map, (long)(x - L.nav_x) * map_w() / L.nav_w, (long)(y - L.nav_y) * map_h() / L.nav_h) ==
         c64_map_blank(map);
}

/* The whole map, a pixel showing the commonest colour of the cell under it. */
static void draw_nav(void) {
  Ctx c;
  WORD w = L.nav_w, bw = (WORD)((w + 15) & ~15), px, py;
  struct BitMap *tmp_bm;
  struct RastPort tmp;
  UBYTE *line, *pens;
  UWORD *col;
  long row, last = -1;
  draw_fill(L.vx0, L.vy0, L.vx1, L.vy1, PEN_RULE_SOFT);
  if (!ctx_get(&c)) return;
  pens = nav_pens((int)c.ncodes);
  line = malloc((size_t)bw);
  col = malloc((size_t)w * sizeof *col);
  tmp_bm = AllocBitMap((ULONG)bw, 1, SCREEN_DEPTH, 0, RP->BitMap);
  if (pens && line && col && tmp_bm) {
    tmp = *RP;
    tmp.Layer = NULL;
    tmp.BitMap = tmp_bm;
    for (px = 0; px < w; px++) col[px] = (UWORD)(px * c.mw / w);
    for (py = 0; py < L.nav_h; py++) {
      row = py * c.mh / L.nav_h;
      if (row != last) {
        const uint16_t *cells = c.cells + row * c.mw;
        for (px = 0; px < w; px++) {
          long code = cells[col[px]];
          line[px] = code < c.ncodes ? pens[code] : (UBYTE)PEN_RULE;
        }
        last = row;
      }
      WritePixelLine8(RP, (UWORD)L.nav_x, (UWORD)(L.nav_y + py), (UWORD)w, line, &tmp);
    }
  } else {
    draw_fill(L.nav_x, L.nav_y, (WORD)(L.nav_x + w - 1), (WORD)(L.nav_y + L.nav_h - 1), PEN_MUTED);
    set_status("Not enough memory to draw the whole screen.");
  }
  if (tmp_bm) {
    WaitBlit();
    FreeBitMap(tmp_bm);
  }
  free(col);
  free(line);
  free(pens);
  {
    /* the tables are the navigator's now: the view makes its own again */
    TraceTarget t = trace_target();
    traced = 0;
    if (trace_map_scaled(&trace_wt, &t, L.nav_x, L.nav_y, L.nav_w, L.nav_h))
      ws_trace_area(&trace_wt, L.nav_x, L.nav_y, (WORD)(L.nav_x + L.nav_w - 1), (WORD)(L.nav_y + L.nav_h - 1),
                    trace_wt.under ? nav_may : NULL, cur_map());
  }
  nav_box();
}

static void draw_view(void) {
  long mw = map_w(), mh = map_h();
  WORD ex, ey;
  remove_hits(H_VIEWAREA, H_VIEWAREA);
  if (!view_shown()) return;
  draw_rulers();
  if (MV.nav) {
    draw_nav();
    draw_bars();
    add_hit(L.vx0, L.vy0, L.vx1, L.vy1, H_VIEWAREA);
    return;
  }
  cache_ensure();
  /* past the map's edges: the desk colour */
  ex = (WORD)(L.vx0 + (mw - MV.vx < L.cols ? mw - MV.vx : L.cols) * L.pitch_x);
  ey = (WORD)(L.vy0 + (mh - MV.vy < L.rows ? mh - MV.vy : L.rows) * L.pitch_y);
  draw_fill(L.vx0, L.vy0, L.vx1, L.vy1, PEN_RULE_SOFT);
  if (MV.grid) draw_fill(L.vx0, L.vy0, (WORD)(ex - 1), (WORD)(ey - 1), PEN_GRID_MINOR);
  trace_tables();
  draw_cells(MV.vx, MV.vy, MV.vx + L.cols, MV.vy + L.rows);
  draw_sel_frame();
  draw_bars();
  add_hit(L.vx0, L.vy0, (WORD)(ex - 1), (WORD)(ey - 1), H_VIEWAREA);
}

/* The map cell under the mouse; with clamp, the nearest one in view. */
static int view_cell(WORD mx, WORD my, int clamp, int *cx, int *cy) {
  long x, y, mw = map_w(), mh = map_h();
  if (!cur_map() || !view_shown() || MV.nav) return 0;
  if (!clamp && (mx < L.vx0 || my < L.vy0 || mx > L.vx1 || my > L.vy1)) return 0;
  x = MV.vx + (mx >= L.vx0 ? (mx - L.vx0) / L.pitch_x : -1);
  y = MV.vy + (my >= L.vy0 ? (my - L.vy0) / L.pitch_y : -1);
  if (!clamp && (x >= MV.vx + L.cols || y >= MV.vy + L.rows || x >= mw || y >= mh)) return 0;
  if (x < MV.vx) x = MV.vx;
  if (y < MV.vy) y = MV.vy;
  if (x >= MV.vx + L.cols) x = MV.vx + L.cols - 1;
  if (y >= MV.vy + L.rows) y = MV.vy + L.rows - 1;
  if (x >= mw) x = mw - 1;
  if (y >= mh) y = mh - 1;
  *cx = (int)x;
  *cy = (int)y;
  return 1;
}

/* ---- the brush row and the sheet */

static void code_text(char *out, size_t size, long code) {
  if (is_ecm()) snprintf(out, size, "$%02lX (char $%02lX on B%ld)", code, code & 63, code >> 6);
  else snprintf(out, size, code_count() > 256 ? "$%03lX" : "$%02lX", code);
}

/* The selection's buttons show in the brush row once it is dragged out. */
static int sel_actions_shown(void) { return MV.has_sel && MV.tool == TOOL_SELECT && MV.dragging != 1; }

static const char *const slot_names[4] = {"", "screen colour 1", "screen colour 2", "colour RAM"};

static int can_insert_rows(void) {
  return MV.has_sel && c64_map_can_insert_rows(cur_map(), MV.sel_y, MV.sel_h);
}

/* Screen > Insert rows is off while a selection has no room above it. */
static void insert_menu_update(void) {
  if (!app.win || !app.menus || MV.dragging == 1) return;
  if (!MV.has_sel || can_insert_rows()) OnMenu(app.win, FULLMENUNUM(MENU_MAP, ITEM_MAP_SEL_INSERT, NOSUB));
  else OffMenu(app.win, FULLMENUNUM(MENU_MAP, ITEM_MAP_SEL_INSERT, NOSUB));
}

/* The width of the row's buttons with Insert rows: left out where they'd
   leave no room for the brush (the menu has it). */
static int insert_button_fits(const char *blank) {
  return L.x1 - L.x0 >= text_width(blank) + text_width("Insert rows") + text_width("Drop rows") +
                            text_width("Clear") + text_width("Use as brush") + 5 * 16 + 26 + 90;
}

static void draw_brush_row(void) {
  const JNode *cs = cur_cs();
  WORD x = L.x0, y = L.br_y, sx = wide(L.unit) > 0 ? wide(L.unit) : 1, bx, iy;
  char t[64], label[24];
  int ecm = is_ecm();
  remove_hits(H_BLANK, H_BLANK);
  remove_hits(H_SEL_BRUSH, H_SEL_INSERT);
  insert_menu_update();
  if (!chars_shown() || !cs) return;
  draw_fill(L.x0, (WORD)(y - 2), L.x1, (WORD)(y + L.lh + 2), PEN_PAPER);
  snprintf(label, sizeof label, code_count() > 256 ? "Blank $%03X" : "Blank $%02X",
           c64_map_blank(cur_map()));
  bx = ws_button(L.x1, y, label, 0, 1, H_BLANK);
  if (sel_actions_shown()) {
    bx = (WORD)(bx - 6);
    if (insert_button_fits(label)) bx = ws_button((WORD)(bx - 4), y, "Insert rows", 0, can_insert_rows(), H_SEL_INSERT);
    bx = ws_button((WORD)(bx - 4), y, "Drop rows", 0, 1, H_SEL_DROP);
    bx = ws_button((WORD)(bx - 4), y, "Clear", 0, 1, H_SEL_CLEAR);
    bx = ws_button((WORD)(bx - 4), y, "Use as brush", 1, 1, H_SEL_BRUSH);
  }
  if (colouring()) {
    snprintf(t, sizeof t, "Colour sets %s to %s", slot_names[MV.cc_slot],
             MV.cc_color < 0 ? "the char's own" : c64_color_names[MV.cc_color]);
    draw_text_fit(x, (WORD)(y + 2), (WORD)(bx - x - 6), PEN_TEXT, t);
    return;
  }
  draw_text(x, (WORD)(y + 2), PEN_MUTED, "Brush");
  x = (WORD)(x + text_width("Brush") + 6);
  iy = (WORD)(y + (L.lh - L.chh) / 2);
  if (MV.brush < code_count()) {
    ws_char_image(cs, (size_t)(ecm ? MV.brush & 63 : MV.brush), ecm ? MV.brush >> 6 : 0, x, iy, sx,
                  L.unit);
    draw_frame((WORD)(x - 1), (WORD)(iy - 1), (WORD)(x + L.cw), (WORD)(iy + L.chh), PEN_RULE);
    /* a block: its first char, stacked on a second frame */
    if (MV.blk) draw_frame((WORD)(x + 1), (WORD)(iy + 1), (WORD)(x + L.cw + 2), (WORD)(iy + L.chh + 2), PEN_RULE);
  }
  x = (WORD)(x + L.cw + 8);
  if (MV.blk) snprintf(t, sizeof t, "Block %d\327%d (tiles as you drag)", MV.blk_w, MV.blk_h);
  else code_text(t, sizeof t, MV.brush);
  if (sel_actions_shown()) snprintf(t, sizeof t, "Selection %d\327%d", MV.sel_w, MV.sel_h);
  draw_text_fit(x, (WORD)(y + 2), (WORD)(bx - x - 6), PEN_TEXT, t);
}

static int entry_at(int e, WORD *x, WORD *y) {
  int row = e / L.scols - MV.sheet_top;
  if (!chars_shown()) return 0;
  if (e < 0 || e >= code_count() || row < 0 || row >= L.vis_rows) return 0;
  *x = (WORD)(L.sh_x + (e % L.scols) * L.spitch_x);
  *y = (WORD)(L.sh_y + row * L.spitch_y);
  return 1;
}

static void draw_entry(int e) {
  WORD x, y, sx = wide(L.unit) > 0 ? wide(L.unit) : 1;
  int ecm = is_ecm();
  if (!entry_at(e, &x, &y)) return;
  ws_char_image(cur_cs(), (size_t)(ecm ? e & 63 : e), ecm ? e >> 6 : 0, x, y, sx, L.unit);
}

static void draw_entry_frame(int e) {
  WORD x, y;
  if (!entry_at(e, &x, &y)) return;
  draw_frame((WORD)(x - 1), (WORD)(y - 1), (WORD)(x + L.cw), (WORD)(y + L.chh), PEN_PRIMARY);
}

/* Entry e and those around it, where its frame may have been. */
static void redraw_around(int e) {
  int dx, dy;
  WORD x, y;
  if (entry_at(e, &x, &y)) {
    draw_fill((WORD)(x - 1), (WORD)(y - 1), (WORD)(x + L.cw), (WORD)(y + L.chh), PEN_PAPER);
  }
  for (dy = -1; dy <= 1; dy++) {
    for (dx = -1; dx <= 1; dx++) {
      int col = e % L.scols + dx, n = e + dy * L.scols + dx;
      if (col < 0 || col >= L.scols) continue;
      draw_entry(n);
      if (n != e && n == brush_entry()) draw_entry_frame(n);
    }
  }
}

static void sheet_scroll_to_brush(void) {
  int row = MV.brush / L.scols, max_top = sheet_rows() - L.vis_rows;
  if (row < MV.sheet_top) MV.sheet_top = row;
  if (row >= MV.sheet_top + L.vis_rows) MV.sheet_top = row - L.vis_rows + 1;
  if (MV.sheet_top > max_top) MV.sheet_top = max_top;
  if (MV.sheet_top < 0) MV.sheet_top = 0;
}

/* The Colour tool's panel, where the sheet goes: which of a cell's colours
   to set, and to what (cell-colour-panel.tsx). */
static void draw_colour_panel(void) {
  static const char *const labels[3] = {"01 Scr 1", "10 Scr 2", "11 RAM"};
  WORD x = L.x0, y = L.sh_y, h = (WORD)(line_height() + 1), px, py, ch, cw, w;
  int k;
  for (k = 0; k < 3; k++) {
    w = (WORD)(text_width(labels[k]) + 12);
    ws_toggle(x, y, (WORD)(x + w), labels[k], MV.cc_slot == k + 1, H_SLOT1 + k);
    x = (WORD)(x + w + 4);
  }
  w = (WORD)(text_width("Char's own") + 12);
  ws_toggle((WORD)(x + 6), y, (WORD)(x + 6 + w), "Char's own", MV.cc_color < 0, H_OWN);
  x = (WORD)(x + 6 + w + 10);
  /* the palette, right of the buttons if it fits, else under them */
  ch = (WORD)(L.status_y - 6 - L.sh_y) / 2;
  if (ch > L.lh + 2) ch = (WORD)(L.lh + 2);
  cw = (WORD)(wide(ch) > ch ? wide(ch) : ch);
  if (x + 8 * cw <= L.x1 && ch >= 6) {
    px = x;
    py = y;
  } else {
    px = L.x0;
    py = (WORD)(y + h + 4);
    ch = (WORD)((L.status_y - 6 - py) / 2);
    if (ch > L.lh + 2) ch = (WORD)(L.lh + 2);
    if (ch < 4) ch = 4;
    cw = (WORD)(wide(ch) > ch ? wide(ch) : ch);
  }
  ws_palette_draw(px, py, cw, ch, MV.cc_color, 16, H_PALETTE);
  if (py == y && y + h + 4 + L.lh <= L.status_y - 4) {
    draw_text_fit(L.x0, (WORD)(y + h + 4), (WORD)(px - L.x0 - 8), PEN_MUTED, "Right button: the char's own.");
  }
}

static void draw_chars(void) {
  int r, c;
  char t[8];
  WORD bottom = (WORD)(L.sh_y + L.vis_rows * L.spitch_y);
  remove_hits(H_CHARS, H_PAGE_DOWN);
  remove_hits(H_SLOT1, H_OWN);
  remove_hits(H_PALETTE, H_PALETTE + 15);
  if (!chars_shown() || !cur_cs()) return;
  draw_fill(L.x0, (WORD)(L.sh_y - 5), L.x1, (WORD)(L.status_y - 4), PEN_PAPER);
  draw_hline(L.x0, L.x1, (WORD)(L.sh_y - 4), PEN_RULE_SOFT);
  if (colouring()) {
    draw_colour_panel();
    return;
  }
  for (r = 0; r < L.vis_rows; r++) {
    int row = MV.sheet_top + r;
    if (row >= sheet_rows()) break;
    if (L.label_w) {
      snprintf(t, sizeof t, code_count() > 256 ? "$%03X" : "$%02X", row * L.scols);
      draw_text(L.x0, (WORD)(L.sh_y + r * L.spitch_y + (L.chh - RP->TxHeight) / 2), PEN_MUTED, t);
    }
    for (c = 0; c < L.scols; c++) draw_entry(row * L.scols + c);
  }
  draw_entry_frame(brush_entry());
  if (sheet_rows() > L.vis_rows) {
    if (MV.sheet_top > 0) {
      draw_text(L.arrows_x, L.sh_y, PEN_TEXT, "^");
      add_hit((WORD)(L.arrows_x - 3), L.sh_y, L.x1, (WORD)(L.sh_y + L.lh), H_PAGE_UP);
    }
    if (MV.sheet_top + L.vis_rows < sheet_rows()) {
      draw_text(L.arrows_x, (WORD)(bottom - RP->TxHeight), PEN_TEXT, "v");
      add_hit((WORD)(L.arrows_x - 3), (WORD)(bottom - L.lh), L.x1, bottom, H_PAGE_DOWN);
    }
  }
  add_hit(L.sh_x, L.sh_y, (WORD)(L.sh_x + L.scols * L.spitch_x), bottom, H_CHARS);
}

static int sheet_hit(WORD mx, WORD my) {
  int col = (mx - L.sh_x) / L.spitch_x, row = (my - L.sh_y) / L.spitch_y, e;
  if (mx < L.sh_x || my < L.sh_y || col >= L.scols || row >= L.vis_rows) return -1;
  e = (MV.sheet_top + row) * L.scols + col;
  return e < code_count() ? e : -1;
}

/* ---- the rail, title row and status */

static int tool_on(int i) {
  return (i <= RAIL_COLOUR && i == MV.tool) || (i == RAIL_GRID && MV.grid) ||
         (i == RAIL_RULERS && MV.rulers) || (i == RAIL_NAV && MV.nav);
}

static void draw_rail(void) {
  if (view_shown()) ws_rail_draw(&rail, tool_on);
}

static WORD button_w(const char *label) { return (WORD)(text_width(label) + 16); }

static void draw_title_row(void) {
  JNode *map = cur_map();
  const JNode *nm = j_get(map, "name");
  WORD y = ws_button_row_y(L.narrow, L.y0), bx;
  char name[64], suffix[24], title[96];
  const char *aid = id_of(map);
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                sizeof name, 1);
  snprintf(suffix, sizeof suffix, " [%ld\327%ld]", map_w(), map_h());
  remove_hits(H_UNDO, H_SET);
  if (L.narrow) {
    WORD undo_w = (WORD)(button_w("Undo") + button_w("Redo") + 14);
    draw_fill(L.x0, (WORD)(L.y0 - 3), L.x1, (WORD)(L.content_y - 5), PEN_PAPER);
    ws_title_fit(title, sizeof title, name, suffix, (WORD)(L.x1 - L.x0));
    ws_title_two_rows(L.x0, L.x1, L.y0, title);
    bx = ws_button(L.x1, y, MV.chars_view ? "Screen" : "Chars", 1, 1, H_VIEW);
    if (bx - L.x0 >= undo_w) {
      bx = ws_button((WORD)(bx - 10), y, "Redo", 0, undo_can_redo(&app.undo, aid), H_REDO);
      ws_button((WORD)(bx - 4), y, "Undo", 0, undo_can_undo(&app.undo, aid), H_UNDO);
    }
    add_hit(L.x0, (WORD)(L.y0 - 1), (WORD)(L.x0 + text_width(title) + 2),
            (WORD)(L.y0 + RP->TxHeight + 1), H_SET);
    return;
  }
  draw_fill(L.x0, y, L.x1, (WORD)(L.y0 + RP->TxHeight + 1), PEN_PAPER);
  bx = ws_button(L.x1, y, "Redo", 0, undo_can_redo(&app.undo, aid), H_REDO);
  bx = ws_button((WORD)(bx - 4), y, "Undo", 0, undo_can_undo(&app.undo, aid), H_UNDO);
  ws_title_fit(title, sizeof title, name, suffix, (WORD)(bx - 12 - L.x0));
  draw_title(L.x0, L.x1, L.y0, title);
  /* click the title for the next map */
  add_hit(L.x0, y, (WORD)(L.x0 + text_width(title) + 2), (WORD)(L.y0 + RP->TxHeight + 1), H_SET);
}

static void show_summary(void) {
  const JNode *cs = cur_cs();
  const JNode *nm = j_get(cs, "name");
  char name[40], t[96];
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                sizeof name, 1);
  snprintf(t, sizeof t, "Charset %s \267 %s", name,
           c64_charset_mode_name(c64_charset_mode(cs)));
  set_status(t);
}

/* Where the pointer is over the map, or the selection's size. */
static void show_readout(int cx, int cy) {
  char t[96], c[40];
  if (MV.has_sel && (MV.tool == TOOL_SELECT || MV.stroking)) {
    snprintf(t, sizeof t, "Selection %d\327%d at %d,%d", MV.sel_w, MV.sel_h, MV.sel_x, MV.sel_y);
  } else {
    long off = cx + 40L * cy;
    code_text(c, sizeof c, c64_map_cell(cur_map(), cx, cy));
    if (cx < 40 && cy < 25) {
      /* where it lives on the first screen, as the paper worksheet says */
      snprintf(t, sizeof t, "%d,%d \267 %s \267 screen %ld ($%04lX)", cx, cy, c, 1024 + off,
               1024 + off);
    } else {
      snprintf(t, sizeof t, "%d,%d \267 %s", cx, cy, c);
    }
    if (is_bitmap() && (c64_map_cell_color(cur_map(), cx, cy, 1) >= 0 ||
                        c64_map_cell_color(cur_map(), cx, cy, 2) >= 0 ||
                        c64_map_cell_color(cur_map(), cx, cy, 3) >= 0)) {
      size_t n = strlen(t);
      snprintf(t + n, sizeof t - n, " \267 own colours");
    }
  }
  set_status(t);
}

static void tip_track(WORD x, WORD y) {
  int h = MV.stroking ? -1 : hit_at(x, y);
  if (h >= H_RAIL && h < H_RAIL + RAIL_COUNT) {
    int r = h - H_RAIL;
    ws_tip_hover(r, tools[r].name, WS_TIP_RIGHT, (WORD)(rail.x + rail.cols * (rail.w + 2) + 4),
                 (WORD)((rail.top[r] + rail.bot[r] + 1) / 2), L.x1);
  } else {
    ws_tip_hover(-1, NULL, 0, 0, 0, 0);
  }
}

/* ---- the whole page */

void map_page_draw(void) {
  ws_tip_hide();
  if (!cur_map()) return;
  layout();
  sheet_scroll_to_brush();
  remove_hits(HIT_SHEET, HIT_SHEET + 499);
  draw_fill(L.x0, L.content_y, L.x1, (WORD)(L.status_y - 4), PEN_PAPER);
  draw_title_row();
  draw_rail();
  draw_view();
  draw_brush_row();
  draw_chars();
  draw_status();
}

void map_page_show(void) {
  clamp_selection();
  if (MV.tool == TOOL_COLOUR && !is_bitmap()) MV.tool = TOOL_PAINT;
  cache_free(); /* the charset may have changed elsewhere */
  show_summary();
  map_page_draw();
}

void map_page_leave(void) {
  ws_tip_reset();
  MV.stroking = 0;
  MV.dragging = 0;
  MV.nav = 0;
  ws_rmb_trap(0);
  undo_cancel(&app.undo);
  cache_free();
}

/* ---- editing */

static int edit_begin(void) {
  JNode *map = cur_map();
  if (!map) return 0;
  undo_close_group(&app.undo, id_of(map));
  return undo_begin(&app.undo, app.project, "maps", id_of(map), NULL);
}

static int edit_end(int began, const char *group) {
  int r = began ? undo_commit(&app.undo, app.project, group) : 1;
  if (r < 0) set_status("Not enough memory to undo that change.");
  if (r != 0) mark_dirty();
  return r != 0;
}

/* The brush becomes code (dropping a block); with to_paint, a tool that
   doesn't use the brush gives way to Paint. */
static void choose_brush(int code, int to_paint) {
  int old = brush_entry(), top = MV.sheet_top, colour = colouring();
  if (code < 0 || code >= code_count()) return;
  brush_drop_block();
  MV.brush = code;
  if (to_paint && MV.tool != TOOL_PAINT && MV.tool != TOOL_FILL) {
    MV.tool = TOOL_PAINT;
    draw_rail();
  }
  sheet_scroll_to_brush();
  draw_brush_row();
  if (MV.sheet_top != top || colour != colouring()) {
    draw_chars();
  } else {
    if (old >= 0) redraw_around(old);
    draw_entry_frame(MV.brush);
  }
}

static void drop_selection(void) {
  if (!MV.has_sel) return;
  MV.has_sel = 0;
  redraw_sel_edges(MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h);
  draw_brush_row();
}

static void set_tool(int tool) {
  int was = colouring();
  if (tool == TOOL_COLOUR && !is_bitmap()) {
    set_status("The Colour tool is for bitmap charsets: their cells have colours of their own.");
    return;
  }
  if (tool != TOOL_SELECT) drop_selection();
  MV.tool = tool;
  draw_rail();
  draw_brush_row();
  if (was != colouring()) draw_chars();
}

static int zoom_step(int dir);

/* Zoom to z with the cell at screen (ax, ay) staying under it. */
static void set_zoom_at(int z, WORD ax, WORD ay) {
  long cx, cy, px = ax - L.vx0, py = ay - L.vy0;
  if (z < 1 || z > MAX_ZOOM || z == MV.zoom) return;
  cx = MV.vx + px / L.pitch_x;
  cy = MV.vy + py / L.pitch_y;
  MV.zoom = z;
  layout();
  MV.vx = (int)(cx - (ax - L.vx0) / L.pitch_x);
  MV.vy = (int)(cy - (ay - L.vy0) / L.pitch_y);
  clamp_view();
  draw_view();
  {
    char t[48];
    if (z == 1) snprintf(t, sizeof t, "Zoom 1/2: %d columns in view", L.cols);
    else snprintf(t, sizeof t, "Zoom %d: %d columns in view", z / 2, L.cols);
    set_status(t);
  }
}

/* In: 1/2, 1, 2, 3, 4. Out: the other way. */
/* Zoom keeping the middle of the view in the middle. */
static void set_zoom(int z) {
  set_zoom_at(z, (WORD)(L.vx0 + L.cols / 2 * L.pitch_x + L.pitch_x / 2),
              (WORD)(L.vy0 + L.rows / 2 * L.pitch_y + L.pitch_y / 2));
}

static int zoom_step(int dir) {
  if (dir > 0) return MV.zoom < 2 ? 2 : MV.zoom + 2;
  return MV.zoom <= 2 ? 1 : MV.zoom - 2;
}

static void toggle_grid(void) {
  MV.grid = !MV.grid;
  layout();
  draw_rail();
  draw_view();
  set_status(MV.grid ? "Grid on (G hides it)." : "Grid off (G shows it).");
}

static void toggle_rulers(void) {
  MV.rulers = !MV.rulers;
  map_page_draw();
  set_status(MV.rulers ? "Rulers on (R hides them)." : "Rulers off (R shows them).");
}

static void toggle_nav(void) {
  if (L.narrow && MV.chars_view) MV.chars_view = 0;
  MV.nav = !MV.nav;
  MV.dragging = 0;
  map_page_draw();
  set_status(MV.nav ? "Click or drag to choose the part of the screen to show." : "");
  if (!MV.nav) show_summary();
}

/* The navigator: the view's middle goes to the map cell under (x, y). */
static void scroll_to(long vx, long vy);
static void nav_go(WORD x, WORD y) {
  long mw = map_w(), mh = map_h(), cx, cy;
  if (L.nav_w < 1 || L.nav_h < 1) return;
  cx = (long)(x - L.nav_x) * mw / L.nav_w;
  cy = (long)(y - L.nav_y) * mh / L.nav_h;
  scroll_to(cx - L.cols / 2, cy - L.rows / 2);
}

/* Scrolling moves the cells still in view with one blit and draws only
   the ones coming into view. */
static void scroll_to(long vx, long vy) {
  int ox = MV.vx, oy = MV.vy;
  long dx, dy, adx, ady, sc, sr, mw = map_w(), mh = map_h();
  if (MV.nav) {
    /* only the box moves */
    nav_box();
    MV.vx = (int)vx;
    MV.vy = (int)vy;
    clamp_view();
    nav_box();
    return;
  }
  MV.vx = (int)vx;
  MV.vy = (int)vy;
  clamp_view();
  dx = MV.vx - ox;
  dy = MV.vy - oy;
  if (!dx && !dy) return;
  if (!view_shown()) return;
  /* the cells shown across and down (the same before and after: a map
     wider than the view always fills it) */
  sc = mw - MV.vx < L.cols ? mw - MV.vx : L.cols;
  sr = mh - MV.vy < L.rows ? mh - MV.vy : L.rows;
  adx = dx < 0 ? -dx : dx;
  ady = dy < 0 ? -dy : dy;
  if (adx >= sc || ady >= sr) {
    draw_view();
    return;
  }
  if (MV.has_sel) {
    /* take the outline away where it was: it is clipped to the view */
    int nx = MV.vx, ny = MV.vy;
    MV.vx = ox;
    MV.vy = oy;
    redraw_sel_edges(MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h);
    MV.vx = nx;
    MV.vy = ny;
  }
  trace_tables();
  ClipBlit(RP, (WORD)(L.vx0 + (dx > 0 ? dx : 0) * L.pitch_x), (WORD)(L.vy0 + (dy > 0 ? dy : 0) * L.pitch_y), RP,
           (WORD)(L.vx0 + (dx < 0 ? adx : 0) * L.pitch_x), (WORD)(L.vy0 + (dy < 0 ? ady : 0) * L.pitch_y),
           (WORD)((sc - adx) * L.pitch_x), (WORD)((sr - ady) * L.pitch_y), 0xC0);
  if (dx > 0) draw_cells(MV.vx + sc - dx, MV.vy, MV.vx + sc, MV.vy + sr);
  else if (dx < 0) draw_cells(MV.vx, MV.vy, MV.vx + adx, MV.vy + sr);
  if (dy > 0) draw_cells(MV.vx, MV.vy + sr - dy, MV.vx + sc, MV.vy + sr);
  else if (dy < 0) draw_cells(MV.vx, MV.vy, MV.vx + sc, MV.vy + ady);
  draw_sel_frame();
  draw_bars();
  draw_rulers();
}

/* What a stroke writes: a screen code, or one of these. */
enum { STROKE_BLOCK = -1, STROKE_COLOUR = -2, STROKE_OWN = -3 };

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
    if (c64_map_paste_region(map, &r, sx, sy) == 1) {
      draw_cells(sx, sy, sx + MV.blk_w, sy + MV.blk_h);
      if (MV.has_sel) draw_sel_frame();
    }
    return 1;
  }
  if (code == STROKE_COLOUR || code == STROKE_OWN) {
    int want = code == STROKE_OWN ? -1 : MV.cc_color;
    if (old < 0 || c64_map_cell_color(map, x, y, MV.cc_slot) == want) return 1;
    if (c64_map_set_cell_color(map, x, y, MV.cc_slot, want, 1, 1) == 1) draw_cell(x, y);
    else set_status("Not enough memory for cell colours.");
    return 1;
  }
  if (old >= 0 && old != code && c64_map_set_cell(map, x, y, code) == 1) {
    draw_cell(x, y);
    if (MV.has_sel) draw_sel_frame();
  }
  return 1;
}

static void stroke_start(int erase, int cx, int cy) {
  JNode *map = cur_map();
  int began;
  if (!erase && MV.tool == TOOL_FILL) {
    began = edit_begin();
    if (c64_map_flood_fill(map, cx, cy, MV.brush) == 0) set_status("Not enough memory to fill all of it.");
    if (edit_end(began, NULL)) {
      draw_view();
      draw_title_row();
    }
    return;
  }
  if (!erase && MV.tool == TOOL_PICK) {
    long code = c64_map_cell(map, cx, cy);
    if (code >= 0 && code < code_count()) choose_brush((int)code, 0);
    MV.tool = TOOL_PAINT;
    draw_rail();
    return;
  }
  if (!erase && MV.tool == TOOL_SELECT) {
    if (MV.has_sel) redraw_sel_edges(MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h);
    MV.dragging = 1;
    if (MV.has_sel) draw_brush_row(); /* the selection's buttons go while dragging */
    MV.has_sel = 1;
    MV.anchor_x = cx;
    MV.anchor_y = cy;
    MV.sel_x = cx;
    MV.sel_y = cy;
    MV.sel_w = MV.sel_h = 1;
    draw_sel_frame();
    show_readout(cx, cy);
    return;
  }
  edit_begin();
  MV.stroking = 1;
  if (MV.tool == TOOL_COLOUR && is_bitmap()) MV.stroke_value = erase ? STROKE_OWN : STROKE_COLOUR;
  else if (erase || MV.tool == TOOL_ERASE) MV.stroke_value = c64_map_blank(map);
  else MV.stroke_value = MV.blk ? STROKE_BLOCK : MV.brush;
  MV.anchor_x = MV.last_x = cx;
  MV.anchor_y = MV.last_y = cy;
  MV.tile_x = MV.tile_y = -32000;
  paint_cell(cx, cy, NULL);
}

static void stroke_end(void) {
  if (MV.dragging) {
    int was = MV.dragging;
    MV.dragging = 0;
    if (was == 1) draw_brush_row();
    if (was == 5) toggle_nav(); /* back to the map, at the place chosen */
    return;
  }
  if (!MV.stroking) return;
  MV.stroking = 0;
  if (edit_end(app.undo.pending.active, NULL)) draw_title_row();
}

/* Resizes that moved the content, row drops and row inserts, by undo step:
   tracing paper and pins (kept outside the project) follow them through undo
   and redo, as in the app (map-shift.ts). */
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
    return;
  }
}

static void do_undo(int redo) {
  char aid[UNDO_ID_MAX];
  unsigned long seq;
  strncpy(aid, id_of(cur_map()), sizeof aid - 1);
  aid[sizeof aid - 1] = 0;
  undo_cancel(&app.undo);
  seq = undo_step_seq(&app.undo, aid, redo);
  if (redo ? undo_redo(&app.undo, app.project, aid) : undo_undo(&app.undo, app.project, aid)) {
    follow_step(aid, seq, redo);
    mark_dirty();
    clamp_selection();
    map_page_draw();
    map_menus_update();
  } else {
    DisplayBeep(app.scr);
  }
}

static void use_brush_as_blank(void) {
  int began;
  char t[64];
  if (MV.blk) {
    set_status("The blank char is one char: pick one from the sheet first.");
    return;
  }
  if (MV.brush == c64_map_blank(cur_map())) {
    set_status("The brush is already the blank char.");
    return;
  }
  began = edit_begin();
  c64_map_set_blank(cur_map(), MV.brush);
  if (!edit_end(began, NULL)) return;
  draw_brush_row();
  draw_title_row();
  snprintf(t, sizeof t, code_count() > 256 ? "Blank char is $%03X: the eraser writes it." : "Blank char is $%02X: the eraser writes it.",
           MV.brush);
  set_status(t);
}

/* ---- the selection */

static int need_selection(void) {
  if (MV.has_sel) return 1;
  set_status("Select an area first (S, then drag over the screen).");
  return 0;
}

/* The selection becomes the brush: a block, or one char. With keep (Edit >
   Copy) the selection stays; otherwise it goes and Paint is chosen. */
static void selection_as_brush(int keep) {
  MapRegion r;
  char t[80];
  int old = brush_entry();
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
    if (old >= 0) redraw_around(old);
  }
  if (!keep) {
    drop_selection();
    MV.tool = TOOL_PAINT;
    draw_rail();
  }
  draw_brush_row();
  if (MV.blk) {
    snprintf(t, sizeof t, keep ? "Copied %d\327%d as the brush: Edit > Paste puts it at the selection."
                               : "Brush: a %d\327%d block. It tiles as you drag.",
             MV.blk_w, MV.blk_h);
    set_status(t);
  }
}

static void clear_selection(void) {
  JNode *map = cur_map();
  int began;
  if (!need_selection()) return;
  began = edit_begin();
  c64_map_fill_rect(map, MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h, c64_map_blank(map));
  if (edit_end(began, NULL)) {
    draw_cells(MV.sel_x, MV.sel_y, MV.sel_x + MV.sel_w, MV.sel_y + MV.sel_h);
    draw_title_row();
  }
  drop_selection();
}

/* dropRows: the selected rows go, the rows above move down and blank rows
   come in at the top. */
static void drop_selected_rows(void) {
  int began, r;
  char aid[UNDO_ID_MAX];
  unsigned long before;
  char t[64];
  if (!need_selection()) return;
  began = edit_begin();
  strncpy(aid, id_of(cur_map()), sizeof aid - 1);
  aid[sizeof aid - 1] = 0;
  before = undo_step_seq(&app.undo, aid, 0);
  r = c64_map_drop_rows(cur_map(), MV.sel_y, MV.sel_h);
  if (r == 0) set_status("Not enough memory.");
  MV.has_sel = 0;
  if (edit_end(began, NULL)) {
    if (r > 0) {
      trace_map_rows_dropped(aid, MV.sel_y, MV.sel_h, 0);
      note_shift(aid, before, 1, 0, 0, 0, 0, MV.sel_h, MV.sel_y);
    }
    draw_view();
    draw_title_row();
    snprintf(t, sizeof t, MV.sel_h == 1 ? "Dropped row %d." : "Dropped rows %d-%d.", MV.sel_y,
             MV.sel_y + MV.sel_h - 1);
    set_status(t);
  }
  draw_brush_row();
}

/* insertRows, the reverse: as many blank rows as are selected come in at the
   selection, the rows there and above move up over blank rows at the top. */
static void insert_selected_rows(void) {
  int began, r;
  char aid[UNDO_ID_MAX];
  unsigned long before;
  char t[64];
  if (!need_selection()) return;
  if (!can_insert_rows()) {
    set_status(MV.sel_y == 0 ? "No rows above the selection to push up."
                             : "No room: the screen's top rows must be blank to push rows up.");
    return;
  }
  began = edit_begin();
  strncpy(aid, id_of(cur_map()), sizeof aid - 1);
  aid[sizeof aid - 1] = 0;
  before = undo_step_seq(&app.undo, aid, 0);
  r = c64_map_insert_rows(cur_map(), MV.sel_y, MV.sel_h);
  MV.has_sel = 0;
  if (edit_end(began, NULL)) {
    if (r > 0) {
      trace_map_rows_dropped(aid, MV.sel_y, MV.sel_h, 1);
      note_shift(aid, before, 2, 0, 0, 0, 0, MV.sel_h, MV.sel_y);
    }
    draw_view();
    draw_title_row();
    snprintf(t, sizeof t, MV.sel_h == 1 ? "Inserted row %d." : "Inserted rows %d-%d.", MV.sel_y,
             MV.sel_y + MV.sel_h - 1);
    set_status(t);
  }
  draw_brush_row();
}

/* Trace > Pin chars in the selection: each char traced from its cell. */
static void pin_selection(void) {
  MapRegion r;
  if (!need_selection()) return;
  if (c64_map_copy_region(cur_map(), MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h, &r) <= 0) {
    set_status("Not enough memory.");
    return;
  }
  trace_pin_brush(cur_map(), is_ecm(), r.width, r.height, r.cells, MV.sel_x, MV.sel_y);
  c64_map_region_free(&r);
}

/* Edit > Paste: the brush at the selection's top-left, else at the cell
   under the pointer, else at the view's top-left. */
static void paste_brush(void) {
  JNode *map = cur_map();
  long x = MV.vx, y = MV.vy;
  int began, w = MV.blk ? MV.blk_w : 1, h = MV.blk ? MV.blk_h : 1;
  if (MV.has_sel) {
    x = MV.sel_x;
    y = MV.sel_y;
  } else if (MV.hover_x >= 0 && MV.hover_y >= 0 && MV.hover_x < map_w() && MV.hover_y < map_h()) {
    x = MV.hover_x;
    y = MV.hover_y;
  }
  began = edit_begin();
  if (MV.blk) {
    MapRegion r;
    r.width = MV.blk_w;
    r.height = MV.blk_h;
    r.cells = MV.blk;
    c64_map_paste_region(map, &r, x, y);
  } else {
    c64_map_set_cell(map, x, y, MV.brush);
  }
  if (edit_end(began, NULL)) {
    draw_cells(x, y, x + w, y + h);
    draw_sel_frame();
    draw_title_row();
  }
}

/* ---- maps */

static void map_name(const JNode *map, char *out, size_t size) {
  const JNode *nm = j_get(map, "name");
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, out, size, 1);
}

/* New maps and resizes stop at 256x256 here: a bigger map is slow to save
   and scroll on a 68020/030, and far more than a C64 can hold (64KB of
   screen codes). Bigger maps made in the app still open and edit. */
#define AMIGA_MAX_MAP 256

/* "40x25", "40 25" or "40,25", each 1 to max_w / max_h. */
static int parse_size(const char *s, long *w, long *h, long max_w, long max_h) {
  char *end;
  *w = strtol(s, &end, 10);
  while (*end == ' ' || *end == 'x' || *end == 'X' || *end == ',' || *end == (char)0xd7) end++;
  *h = strtol(end, &end, 10);
  while (*end == ' ') end++;
  return *end == 0 && *w >= 1 && *h >= 1 && *w <= max_w && *h <= max_h;
}

void map_new_map(void) {
  JNode *charsets;
  char name[64], size[24];
  long w, h;
  int cs = 0, n, k;
  char *utf8;
  if (!app.project) return;
  if (!free_limit_ok((int)c64_count(app.project, "maps"), "screens")) return;
  charsets = j_get(app.project, "charsets");
  n = charsets && charsets->type == J_ARRAY ? (int)charsets->u.arr.n : 0;
  if (n == 0) {
    message("A screen needs a charset: make one first (Charset > New charset...).");
    return;
  }
  {
    /* nextName('Map', maps) */
    size_t count = c64_count(app.project, "maps"), i;
    int taken;
    k = (int)count + 1;
    do {
      snprintf(name, sizeof name, "Map %d", k);
      taken = 0;
      for (i = 0; i < count; i++) {
        if (j_is_string(j_get(c64_map_at(app.project, i), "name"), name)) taken = 1;
      }
      if (taken) k++;
    } while (taken);
  }
  if (prompt_text("New screen", "Name", name, sizeof name, 0) != 1) return;
  strcpy(size, "40x25");
  for (;;) {
    if (prompt_text("New screen", "Size in chars (one screen is 40x25)", size, sizeof size, 0) != 1) return;
    if (parse_size(size, &w, &h, AMIGA_MAX_MAP, AMIGA_MAX_MAP)) break;
    message("The size is width x height, each 1-256 (e.g. 40x25).");
  }
  if (n > 1) {
    static char rows[64][48];
    const char *items[64];
    for (k = 0; k < n && k < 64; k++) {
      map_name(charsets->u.arr.items[k], rows[k], sizeof rows[k]);
      items[k] = rows[k];
    }
    cs = choose_item("New screen", "Charset", items, k, 0, "Create");
    if (cs < 0) return;
  }
  utf8 = c64_from_latin1(name);
  if (!utf8) return;
  k = c64_add_map(app.project, utf8, w, h, (size_t)cs);
  free(utf8);
  if (k <= 0) {
    message(k == 0 ? "Not enough memory for a screen that big." : "That name or size can't be used.");
    return;
  }
  mark_dirty();
  open_map((int)c64_count(app.project, "maps") - 1);
}

static void duplicate_map(void) {
  if (!free_limit_ok((int)c64_count(app.project, "maps"), "screens")) return;
  if (c64_duplicate_asset(app.project, "maps", (size_t)MV.map) <= 0) {
    set_status("Not enough memory to copy this screen.");
    return;
  }
  mark_dirty();
  open_map(MV.map + 1);
}

static void rename_map(void) {
  char name[64];
  char *utf8;
  int began;
  map_name(cur_map(), name, sizeof name);
  if (prompt_text("Rename screen", "Name", name, sizeof name, 0) != 1) return;
  utf8 = c64_from_latin1(name);
  if (!utf8) return;
  began = edit_begin();
  c64_set_text(cur_map(), "name", utf8);
  free(utf8);
  if (edit_end(began, NULL)) draw_title_row();
}

/* Resize map...: a new size, and where the content stays (map-dialogs.tsx). */
static void resize_map(void) {
  static const char *const anchors[9] = {"Top left",    "Top",    "Top right",
                                         "Left",        "Middle", "Right",
                                         "Bottom left", "Bottom", "Bottom right"};
  JNode *map = cur_map();
  char size[24], t[96];
  /* a map from the app may be bigger already: it can shrink, not grow */
  long w, h, ax, ay, max_w = map_w() > AMIGA_MAX_MAP ? map_w() : AMIGA_MAX_MAP;
  long max_h = map_h() > AMIGA_MAX_MAP ? map_h() : AMIGA_MAX_MAP, from_w, from_h;
  int anchor = 0, began, r;
  unsigned long before;
  snprintf(size, sizeof size, "%ldx%ld", map_w(), map_h());
  for (;;) {
    if (prompt_text("Resize screen", "New size in chars (width x height)", size, sizeof size, 0) != 1)
      return;
    if (parse_size(size, &w, &h, max_w, max_h)) break;
    snprintf(t, sizeof t, "The size is width x height, up to %ldx%ld (e.g. 80x25).", max_w, max_h);
    message(t);
  }
  if (w == map_w() && h == map_h()) return;
  anchor = choose_item("Resize screen", "The content stays at", anchors, 9, 0, "Resize");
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
  /* keep the same content in view */
  MV.vx += (int)ax;
  MV.vy += (int)ay;
  map_page_draw();
  snprintf(t, sizeof t, "Screen is %ld\327%ld chars (Undo puts it back).", w, h);
  set_status(t);
}

static void delete_map(void) {
  char name[48], msg[120], id[64];
  map_name(cur_map(), name, sizeof name);
  snprintf(msg, sizeof msg, "Delete the screen \"%s\"?\nThis cannot be undone.", name);
  if (ask(msg, "Delete|Keep it") != 1) return;
  strncpy(id, id_of(cur_map()), sizeof id - 1);
  id[sizeof id - 1] = 0;
  if (c64_remove_map(app.project, (size_t)MV.map) <= 0) return;
  undo_forget(&app.undo, id);
  mark_dirty();
  if (c64_count(app.project, "maps") == 0) {
    MV.map = 0;
    page_show(PAGE_PROJECT);
    return;
  }
  if (MV.map > 0 && (size_t)MV.map >= c64_count(app.project, "maps")) MV.map--;
  MV.vx = MV.vy = 0;
  MV.has_sel = 0;
  page_show(PAGE_MAP);
}

static void switch_charset(void) {
  JNode *charsets = j_get(app.project, "charsets");
  const JNode *now = cur_cs();
  static char rows[64][48];
  const char *items[64];
  long index[64];
  int n = 0, pick, began, r;
  size_t i;
  for (i = 0; charsets && i < charsets->u.arr.n && n < 64; i++) {
    if (charsets->u.arr.items[i] == now) continue;
    map_name(charsets->u.arr.items[i], rows[n], sizeof rows[n]);
    items[n] = rows[n];
    index[n++] = (long)i;
  }
  if (n == 0) {
    set_status("This project has one charset.");
    return;
  }
  pick = choose_item("Switch charset", "Draw this screen with", items, n, 0, "Switch");
  if (pick < 0) return;
  began = edit_begin();
  r = c64_switch_map_charset(app.project, (size_t)MV.map, (size_t)index[pick]);
  if (r < 0) {
    undo_cancel(&app.undo);
    message("The screen uses screen codes that charset doesn't have.");
    return;
  }
  if (r == 0) set_status("Not enough memory.");
  if (edit_end(began, NULL)) {
    cache_free();
    clamp_selection();
    if (MV.tool == TOOL_COLOUR && !is_bitmap()) MV.tool = TOOL_PAINT;
    brush_drop_block();
    map_page_draw();
    show_summary();
  }
}

static void next_map(int delta) {
  int n = (int)c64_count(app.project, "maps");
  if (n < 2) {
    set_status("This project has one screen. Screen > New screen... makes another.");
    return;
  }
  open_map(((MV.map + delta) % n + n) % n);
}

/* ---- events */

static void toggle_view(void) {
  if (!L.narrow) return;
  MV.chars_view = !MV.chars_view;
  map_page_draw();
  if (MV.chars_view) set_status("Click a char to paint with it.");
  else show_summary();
}

static void update_rmb_trap(WORD mx, WORD my) {
  int x, y;
  ws_rmb_trap(view_cell(mx, my, 0, &x, &y) || MV.stroking);
}

/* A click on a scroll bar: page, or start dragging the knob. */
static void bar_click(int vertical, WORD mx, WORD my) {
  WORD t0, t1, k0, k1, at = vertical ? my : mx;
  bar_geometry(vertical, &t0, &t1, &k0, &k1);
  if (at < k0) {
    if (vertical) scroll_to(MV.vx, MV.vy - L.rows + 1);
    else scroll_to(MV.vx - L.cols + 1, MV.vy);
  } else if (at > k1) {
    if (vertical) scroll_to(MV.vx, MV.vy + L.rows - 1);
    else scroll_to(MV.vx + L.cols - 1, MV.vy);
  } else {
    MV.dragging = vertical ? 3 : 2;
    MV.drag_from = at;
    MV.drag_first = vertical ? MV.vy : MV.vx;
  }
}

static void bar_drag(WORD mx, WORD my) {
  int vertical = MV.dragging == 3;
  WORD t0, t1, k0, k1;
  long total = vertical ? map_h() : map_w(), shown = vertical ? L.rows : L.cols, first;
  bar_geometry(vertical, &t0, &t1, &k0, &k1);
  if (t1 - t0 - (k1 - k0) <= 0) return;
  first = MV.drag_first +
          ((vertical ? my : mx) - MV.drag_from) * (total - shown) / (t1 - t0 - (k1 - k0));
  if (vertical) scroll_to(MV.vx, first);
  else scroll_to(first, MV.vy);
}

void map_page_button(UWORD code, WORD x, WORD y) {
  int hit, cx, cy;
  if (code == SELECTDOWN || code == MENUDOWN) ws_tip_dismiss();
  update_rmb_trap(x, y);
  switch (code) {
    case SELECTUP:
    case MENUUP:
      stroke_end();
      update_rmb_trap(x, y);
      return;
    case MENUDOWN:
      if (app.rmb_trapped && !MV.stroking && view_cell(x, y, 0, &cx, &cy)) stroke_start(1, cx, cy);
      return;
    case SELECTDOWN: break;
    default: return;
  }
  if (MV.stroking || MV.dragging) return;
  if (MV.nav && view_shown() && x >= L.vx0 && x <= L.vx1 && y >= L.vy0 && y <= L.vy1) {
    MV.dragging = 5;
    nav_go(x, y);
    return;
  }
  if (view_cell(x, y, 0, &cx, &cy)) {
    if (MV.tool == TOOL_HAND) {
      MV.dragging = 4;
      MV.drag_from = x;
      MV.drag_from_y = y;
      MV.drag_first = MV.vx;
      MV.drag_first_y = MV.vy;
      return;
    }
    stroke_start(0, cx, cy);
    return;
  }
  hit = hit_at(x, y);
  if (hit < HIT_SHEET) return;
  if (hit >= H_RAIL && hit < H_RAIL + RAIL_COUNT) {
    int r = hit - H_RAIL;
    if (r <= RAIL_COLOUR) {
      int was = MV.tool;
      set_tool(r);
      if (MV.tool == r && was != r) set_status(tools[r].name);
    } else if (r == RAIL_GRID) toggle_grid();
    else if (r == RAIL_RULERS) toggle_rulers();
    else if (r == RAIL_NAV) toggle_nav();
    else if (r == RAIL_ZOOM_IN) set_zoom(zoom_step(1));
    else set_zoom(zoom_step(-1));
    return;
  }
  if (hit >= H_PALETTE && hit < H_PALETTE + 16) {
    MV.cc_color = hit - H_PALETTE;
    draw_chars();
    draw_brush_row();
    return;
  }
  switch (hit) {
    case H_SLOT1:
    case H_SLOT2:
    case H_SLOT3:
      MV.cc_slot = hit - H_SLOT1 + 1;
      draw_chars();
      draw_brush_row();
      break;
    case H_OWN:
      MV.cc_color = -1;
      draw_chars();
      draw_brush_row();
      break;
    case H_SEL_BRUSH: selection_as_brush(0); break;
    case H_SEL_CLEAR: clear_selection(); break;
    case H_SEL_DROP: drop_selected_rows(); break;
    case H_SEL_INSERT: insert_selected_rows(); break;
    case H_CHARS: {
      int e = sheet_hit(x, y);
      if (e < 0) break;
      choose_brush(e, 1);
      if (L.narrow && MV.chars_view) toggle_view();
      break;
    }
    case H_PAGE_UP:
    case H_PAGE_DOWN:
      MV.sheet_top += hit == H_PAGE_UP ? -L.vis_rows : L.vis_rows;
      if (MV.sheet_top > sheet_rows() - L.vis_rows) MV.sheet_top = sheet_rows() - L.vis_rows;
      if (MV.sheet_top < 0) MV.sheet_top = 0;
      draw_chars();
      break;
    case H_HBAR: bar_click(0, x, y); break;
    case H_VBAR: bar_click(1, x, y); break;
    case H_BLANK: use_brush_as_blank(); break;
    case H_VIEW: toggle_view(); break;
    case H_SET: next_map(1); break;
    case H_UNDO: do_undo(0); break;
    case H_REDO: do_undo(1); break;
  }
}

void map_page_move(WORD x, WORD y) {
  int cx, cy;
  update_rmb_trap(x, y);
  if (MV.dragging == 2 || MV.dragging == 3) {
    bar_drag(x, y);
    return;
  }
  if (MV.dragging == 4) {
    scroll_to(MV.drag_first - (x - MV.drag_from) / L.pitch_x, MV.drag_first_y - (y - MV.drag_from_y) / L.pitch_y);
    return;
  }
  if (MV.dragging == 5) {
    nav_go(x, y);
    return;
  }
  if (MV.dragging == 1 && view_cell(x, y, 1, &cx, &cy)) {
    int ox = MV.sel_x, oy = MV.sel_y, ow = MV.sel_w, oh = MV.sel_h;
    MV.sel_x = cx < MV.anchor_x ? cx : MV.anchor_x;
    MV.sel_y = cy < MV.anchor_y ? cy : MV.anchor_y;
    MV.sel_w = (cx > MV.anchor_x ? cx - MV.anchor_x : MV.anchor_x - cx) + 1;
    MV.sel_h = (cy > MV.anchor_y ? cy - MV.anchor_y : MV.anchor_y - cy) + 1;
    if (ox != MV.sel_x || oy != MV.sel_y || ow != MV.sel_w || oh != MV.sel_h) {
      redraw_sel_edges(ox, oy, ow, oh);
      draw_sel_frame();
      show_readout(cx, cy);
    }
    return;
  }
  if (MV.stroking) {
    if (view_cell(x, y, 1, &cx, &cy) && (cx != MV.last_x || cy != MV.last_y)) {
      bm_line(MV.last_x, MV.last_y, cx, cy, paint_cell, NULL);
      MV.last_x = cx;
      MV.last_y = cy;
    }
    return;
  }
  if (view_cell(x, y, 0, &cx, &cy)) {
    if (cx != MV.hover_x || cy != MV.hover_y) {
      MV.hover_x = cx;
      MV.hover_y = cy;
      show_readout(cx, cy);
    }
  } else {
    MV.hover_x = MV.hover_y = -1;
  }
  tip_track(x, y);
}

/* The wheel: over the chars it scrolls them a row; over the map it
   scrolls (Shift: sideways), and with Ctrl zooms at the pointer. */
static void wheel(int dir, UWORD qual) {
  WORD mx = app.win->MouseX, my = app.win->MouseY;
  if (chars_shown() && !colouring() && my >= L.sh_y - 4 && my < L.status_y - 4) {
    int top = MV.sheet_top + dir, max_top = sheet_rows() - L.vis_rows;
    if (top > max_top) top = max_top;
    if (top < 0) top = 0;
    if (top != MV.sheet_top) {
      MV.sheet_top = top;
      draw_chars();
    }
    return;
  }
  if (qual & IEQUALIFIER_CONTROL) {
    int z = zoom_step(-dir);
    if (view_shown() && mx >= L.vx0 && mx <= L.vx1 && my >= L.vy0 && my <= L.vy1) set_zoom_at(z, mx, my);
    else set_zoom(z);
    return;
  }
  if (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) scroll_to(MV.vx + 3 * dir, MV.vy);
  else scroll_to(MV.vx, MV.vy + 3 * dir);
}

void map_page_key(UWORD raw, UWORD qual) {
  int shift = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
  int sx = shift ? L.cols - 1 : 1, sy = shift ? L.rows - 1 : 1;
  ws_tip_dismiss();
  if (!cur_map()) return;
  {
    TraceTarget t = trace_target();
    if (trace_key(raw, qual, &t)) {
      draw_view();
      return;
    }
  }
  switch (raw) {
    case 0x4f: scroll_to(MV.vx - sx, MV.vy); break; /* left */
    case 0x4e: scroll_to(MV.vx + sx, MV.vy); break; /* right */
    case 0x4c: scroll_to(MV.vx, MV.vy - sy); break; /* up */
    case 0x4d: scroll_to(MV.vx, MV.vy + sy); break; /* down */
    case 0x7a: /* wheel */
    case 0x7b: wheel(raw == 0x7a ? -1 : 1, qual); break;
  }
}

void map_page_vanilla(UWORD ch, UWORD qual) {
  (void)qual;
  ws_tip_dismiss();
  if (!cur_map()) return;
  switch (ch) {
    case 9: toggle_view(); break;
    case 'd': set_tool(TOOL_PAINT); break;
    case 'e': set_tool(TOOL_ERASE); break;
    case 'f': set_tool(TOOL_FILL); break;
    case 'k': set_tool(TOOL_PICK); break;
    case 's': set_tool(TOOL_SELECT); break;
    case 'h': set_tool(TOOL_HAND); break;
    case 'c': set_tool(TOOL_COLOUR); break;
    case 'g': toggle_grid(); break;
    case 'r': toggle_rulers(); break;
    case 'n': toggle_nav(); break;
    case 'b': selection_as_brush(0); break;
    case 8:
    case 127: clear_selection(); break;
    case '+':
    case '=': set_zoom(zoom_step(1)); break;
    case '-': set_zoom(zoom_step(-1)); break;
  }
}

int map_page_escape(void) {
  if (MV.nav) {
    toggle_nav();
    return 1;
  }
  if (!MV.has_sel) return 0;
  drop_selection();
  show_summary();
  return 1;
}

void map_page_tick(void) { ws_tip_tick(); }

void map_page_menu(int id) {
  ws_tip_dismiss();
  if (id == M_MAP_NEW) {
    map_new_map();
    return;
  }
  if (!cur_map()) return;
  if (id == M_TR_PIN_BRUSH) {
    pin_selection();
    return;
  }
  if (id >= M_TR_LOAD && id <= M_TR_PIN_BRUSH) {
    TraceTarget t = trace_target();
    if (trace_menu(id, &t)) draw_view();
    return;
  }
  switch (id) {
    case M_UNDO: do_undo(0); break;
    case M_REDO: do_undo(1); break;
    case M_COPY: selection_as_brush(1); break;
    case M_PASTE: paste_brush(); break;
    case M_MAP_RESIZE: resize_map(); break;
    case M_MAP_SEL_BRUSH: selection_as_brush(0); break;
    case M_MAP_SEL_CLEAR: clear_selection(); break;
    case M_MAP_SEL_DROP: drop_selected_rows(); break;
    case M_MAP_SEL_INSERT: insert_selected_rows(); break;
    case M_MAP_RULERS: toggle_rulers(); break;
    case M_MAP_NAV: toggle_nav(); break;
    case M_MAP_DUP: duplicate_map(); break;
    case M_MAP_RENAME: rename_map(); break;
    case M_MAP_DELETE: delete_map(); break;
    case M_MAP_SWITCH: switch_charset(); break;
    case M_MAP_BLANK: use_brush_as_blank(); break;
    case M_MAP_GRID: toggle_grid(); break;
    case M_MAP_ZOOM_IN: set_zoom(zoom_step(1)); break;
    case M_MAP_ZOOM_OUT: set_zoom(zoom_step(-1)); break;
    case M_MAP_NEXT: next_map(1); break;
  }
}

static void enable(int menu, int item, int on) {
  if (on) OnMenu(app.win, FULLMENUNUM(menu, item, NOSUB));
  else OffMenu(app.win, FULLMENUNUM(menu, item, NOSUB));
}

void map_menus_update(void) {
  int on = app.page == PAGE_MAP && app.project && cur_map(), i;
  if (!app.win || !app.menus) return;
  if (!on) {
    /* the project page can still make a map */
    if (app.page == PAGE_PROJECT && app.project) {
      OnMenu(app.win, FULLMENUNUM(MENU_MAP, NOITEM, NOSUB));
      for (i = 0; i <= ITEM_MAP_NEXT; i++) enable(MENU_MAP, i, i == ITEM_MAP_NEW);
    } else {
      OffMenu(app.win, FULLMENUNUM(MENU_MAP, NOITEM, NOSUB));
    }
    return;
  }
  {
    TraceTarget t = trace_target();
    trace_menu_target(&t, NULL, 0);
    trace_menus_update();
  }
  OnMenu(app.win, FULLMENUNUM(MENU_EDIT, NOITEM, NOSUB));
  OnMenu(app.win, FULLMENUNUM(MENU_MAP, NOITEM, NOSUB));
  enable(MENU_EDIT, ITEM_COPY, 1);
  enable(MENU_EDIT, ITEM_PASTE, 1);
  for (i = 0; i <= ITEM_MAP_NEXT; i++) enable(MENU_MAP, i, 1);
  enable(MENU_MAP, ITEM_MAP_SWITCH, c64_count(app.project, "charsets") > 1);
  enable(MENU_MAP, ITEM_MAP_NEXT, c64_count(app.project, "maps") > 1);
  insert_menu_update();
}

/* ---- the CD32 pad */

int map_page_pad_grid(PadGrid *g) {
  long mw = map_w(), mh = map_h();
  if (!cur_map() || !view_shown() || MV.nav) return 0;
  g->x0 = L.vx0;
  g->y0 = L.vy0;
  g->sx = L.pitch_x;
  g->sy = L.pitch_y;
  g->cols = (int)(mw - MV.vx < L.cols ? mw - MV.vx : L.cols);
  g->rows = (int)(mh - MV.vy < L.rows ? mh - MV.vy : L.rows);
  return 1;
}

int map_page_pad_scroll(int dx, int dy) {
  int ox = MV.vx, oy = MV.vy;
  if (!cur_map() || MV.nav) return 0;
  scroll_to(MV.vx + dx, MV.vy + dy);
  return MV.vx != ox || MV.vy != oy;
}

void map_page_pad_pen(int dir) {
  int n = code_count(), to = MV.brush + dir;
  if (!cur_map() || n < 1) return;
  if (to < 0) to = n - 1;
  if (to >= n) to = 0;
  choose_brush(to, 1);
}
