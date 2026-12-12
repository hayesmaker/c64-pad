/*
 * The Screen Worksheet (the app's editor/map/map-designer.tsx): a map of
 * screen codes drawn with its charset.
 *
 *   left:   tool rail (paint, erase, fill, pick, select, hand, grid, zoom)
 *   middle: the map view, with scroll bars when the map is bigger
 *   bottom: the brush and blank char, then the charset's sheet to pick from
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
#include "core/sprites.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"
#include "os/menu_ids.h"
#include "os/ws.h"

#define RP (app.win->RPort)
#define MV (app.mv)
#define wide ws_wide

enum { TOOL_PAINT, TOOL_ERASE, TOOL_FILL, TOOL_PICK, TOOL_SELECT, TOOL_HAND };

enum {
  RAIL_PAINT,
  RAIL_ERASE,
  RAIL_FILL,
  RAIL_PICK,
  RAIL_SELECT,
  RAIL_HAND,
  RAIL_GRID,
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
  H_RAIL = HIT_SHEET + 60 /* + RAIL_* */
};

static const WsTool tools[RAIL_COUNT] = {
    {{".....##", "....###", "...###.", "..###..", ".###...", "##.....", "#......"},
     "Paint with the brush (D)", 0},
    {{".......", "...####", "..#..##", ".#..##.", "####.#.", "#..##..", "####..."},
     "Erase: writes the blank char (E, or the right button)", 0},
    {{"..#....", ".#.#...", "#...#..", ".#...#.", "..#.##.", "...#.#.", ".....#."},
     "Fill with the brush char (F)", 0},
    {{".....##", "....###", "...###.", "..#.#..", ".#.#...", "#.#....", "##....."},
     "Pick a char from the map (K)", 0},
    {{"##.#.##", "#.....#", ".......", "#.....#", ".......", "#.....#", "##.#.##"},
     "Select an area (S)", 0},
    {{"...#...", "..###..", ".#.#.#.", "#######", ".#.#.#.", "..###..", "...#..."},
     "Hand: drag to move around the map (H)", 0},
    {{"#######", "#..#..#", "#..#..#", "#######", "#..#..#", "#..#..#", "#######"},
     "Grid between cells (G)", 1},
    {{".###...", "#.#.#..", "#####..", "#.#.#..", ".###...", ".....#.", "......#"}, "Zoom in (+)", 0},
    {{".###...", "#...#..", "#####..", "#...#..", ".###...", ".....#.", "......#"}, "Zoom out (-)", 0},
};

#define MAX_ZOOM 4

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

void map_view_reset(void) {
  memset(&app.mv, 0, sizeof app.mv);
  MV.brush = 1;
  MV.zoom = 0; /* chosen for the screen on first show */
}

static int view_shown(void) { return !L.narrow || !MV.chars_view; }
static int chars_shown(void) { return !L.narrow || MV.chars_view; }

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
  if (MV.zoom < 1) MV.zoom = L.unit;
  L.narrow = L.x1 - L.x0 < 400;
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
    /* fewer sheet rows (paged with ^ and v) if the map would get too short */
    for (;;) {
      L.sh_y = (WORD)(L.status_y - 6 - L.vis_rows * L.spitch_y);
      L.br_y = (WORD)(L.sh_y - 6 - L.lh - 4);
      view_h = (WORD)(L.br_y - 6 - L.sb - 2 - L.content_y);
      if (L.vis_rows <= 2 || view_h >= 12 * 8 * L.unit) break;
      L.vis_rows /= 2;
    }
  }
  L.sh_x = (WORD)(L.x0 + L.label_w);
  L.arrows_x = (WORD)(L.sh_x + L.scols * L.spitch_x + 4);

  /* the view, right of the rail, above the brush row (narrow: to the status) */
  L.vy0 = L.content_y;
  L.vy1 = (WORD)((L.narrow ? L.status_y - 6 : L.br_y - 6) - L.sb - 3);
  view_h = (WORD)(L.vy1 - L.vy0);
  rail.tools = tools;
  rail.n = RAIL_COUNT;
  rail.hit_base = H_RAIL;
  rail.x = L.x0;
  rail.y = L.vy0;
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
  L.vx0 = (WORD)(rail.x + rail.cols * (rail.w + 2) + 6);
  L.vx1 = (WORD)(L.x1 - wide(L.sb) - 3);

  L.cell_h = (WORD)(8 * MV.zoom);
  L.cell_w = (WORD)(8 * (wide((WORD)MV.zoom) > 0 ? wide((WORD)MV.zoom) : 1));
  L.pitch_x = (WORD)(L.cell_w + (MV.grid ? 1 : 0));
  L.pitch_y = (WORD)(L.cell_h + (MV.grid ? 1 : 0));
  L.cols = (L.vx1 - L.vx0) / L.pitch_x;
  L.rows = (L.vy1 - L.vy0) / L.pitch_y;
  if (L.cols < 1) L.cols = 1;
  if (L.rows < 1) L.rows = 1;
  clamp_view();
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

static void fill_runs(struct RastPort *rp, const uint8_t *c, WORD x, WORD y, WORD sx, WORD sy) {
  int row, col;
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
      fill_runs(&cache_rp, px, bx, by, (WORD)(L.cell_w / 8), (WORD)(L.cell_h / 8));
      cache_tag[slot] = code;
    }
    if (bm) BltBitMap(cache, bx, by, bm, x, y, L.cell_w, L.cell_h, 0xC0, 0xFF, NULL);
    else BltBitMapRastPort(cache, bx, by, rp, x, y, L.cell_w, L.cell_h, 0xC0);
    return;
  }
  cell_pixels(c->cs, code, own, px);
  fill_runs(rp, px, x, y, (WORD)(L.cell_w / 8), (WORD)(L.cell_h / 8));
}

/* The cells x0..x1, y0..y1 (ends exclusive) that are in view. A row of
   more than one cell is put together in the strip (grid lines included)
   and blitted to the window in one go. */
static void draw_cells(long x0, long y0, long x1, long y1) {
  Ctx c;
  long cx, cy;
  if (!view_shown() || !ctx_get(&c)) return;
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
}

static void draw_cell(long cx, long cy) { draw_cells(cx, cy, cx + 1, cy + 1); }

/* The selection's outline, over the cells along its edges. */
static void draw_sel_frame(void) {
  long x0, y0, x1, y1;
  WORD sx0, sy0, sx1, sy1;
  if (!MV.has_sel || !view_shown()) return;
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

static void draw_view(void) {
  long mw = map_w(), mh = map_h();
  WORD ex, ey;
  remove_hits(H_VIEWAREA, H_VIEWAREA);
  if (!view_shown()) return;
  cache_ensure();
  /* past the map's edges: the desk colour */
  ex = (WORD)(L.vx0 + (mw - MV.vx < L.cols ? mw - MV.vx : L.cols) * L.pitch_x);
  ey = (WORD)(L.vy0 + (mh - MV.vy < L.rows ? mh - MV.vy : L.rows) * L.pitch_y);
  draw_fill(L.vx0, L.vy0, L.vx1, L.vy1, PEN_RULE_SOFT);
  if (MV.grid) draw_fill(L.vx0, L.vy0, (WORD)(ex - 1), (WORD)(ey - 1), PEN_GRID_MINOR);
  draw_cells(MV.vx, MV.vy, MV.vx + L.cols, MV.vy + L.rows);
  draw_sel_frame();
  draw_bars();
  add_hit(L.vx0, L.vy0, (WORD)(ex - 1), (WORD)(ey - 1), H_VIEWAREA);
}

/* The map cell under the mouse; with clamp, the nearest one in view. */
static int view_cell(WORD mx, WORD my, int clamp, int *cx, int *cy) {
  long x, y, mw = map_w(), mh = map_h();
  if (!cur_map() || !view_shown()) return 0;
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

static void draw_brush_row(void) {
  const JNode *cs = cur_cs();
  WORD x = L.x0, y = L.br_y, sx = wide(L.unit) > 0 ? wide(L.unit) : 1, bx;
  char t[48], label[24];
  int ecm = is_ecm();
  remove_hits(H_BLANK, H_BLANK);
  if (!chars_shown() || !cs) return;
  draw_fill(L.x0, (WORD)(y - 2), L.x1, (WORD)(y + L.lh + 2), PEN_PAPER);
  draw_text(x, (WORD)(y + 2), PEN_MUTED, "Brush");
  x = (WORD)(x + text_width("Brush") + 6);
  if (MV.brush < code_count()) {
    ws_char_image(cs, (size_t)(ecm ? MV.brush & 63 : MV.brush), ecm ? MV.brush >> 6 : 0, x,
                  (WORD)(y + (L.lh - L.chh) / 2), sx, L.unit);
    draw_frame((WORD)(x - 1), (WORD)(y + (L.lh - L.chh) / 2 - 1), (WORD)(x + L.cw),
               (WORD)(y + (L.lh - L.chh) / 2 + L.chh), PEN_RULE);
  }
  x = (WORD)(x + L.cw + 6);
  code_text(t, sizeof t, MV.brush);
  snprintf(label, sizeof label, code_count() > 256 ? "Blank $%03X" : "Blank $%02X",
           c64_map_blank(cur_map()));
  bx = ws_button(L.x1, y, label, 0, 1, H_BLANK);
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
      if (n != e && n == MV.brush) draw_entry_frame(n);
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

static void draw_chars(void) {
  int r, c;
  char t[8];
  WORD bottom = (WORD)(L.sh_y + L.vis_rows * L.spitch_y);
  remove_hits(H_CHARS, H_PAGE_DOWN);
  if (!chars_shown() || !cur_cs()) return;
  draw_fill(L.x0, (WORD)(L.sh_y - 5), L.x1, (WORD)(L.status_y - 4), PEN_PAPER);
  draw_hline(L.x0, L.x1, (WORD)(L.sh_y - 4), PEN_RULE_SOFT);
  for (r = 0; r < L.vis_rows; r++) {
    int row = MV.sheet_top + r;
    if (row >= sheet_rows()) break;
    if (L.label_w) {
      snprintf(t, sizeof t, code_count() > 256 ? "$%03X" : "$%02X", row * L.scols);
      draw_text(L.x0, (WORD)(L.sh_y + r * L.spitch_y + (L.chh - RP->TxHeight) / 2), PEN_MUTED, t);
    }
    for (c = 0; c < L.scols; c++) draw_entry(row * L.scols + c);
  }
  draw_entry_frame(MV.brush);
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
  return (i <= RAIL_HAND && i == MV.tool) || (i == RAIL_GRID && MV.grid);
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
    bx = ws_button(L.x1, y, MV.chars_view ? "Map" : "Chars", 1, 1, H_VIEW);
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
    code_text(c, sizeof c, c64_map_cell(cur_map(), cx, cy));
    snprintf(t, sizeof t, "%d,%d \267 %s", cx, cy, c);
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
  cache_free(); /* the charset may have changed elsewhere */
  show_summary();
  map_page_draw();
}

void map_page_leave(void) {
  ws_tip_reset();
  MV.stroking = 0;
  MV.dragging = 0;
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

static void choose_brush(int code) {
  int old = MV.brush, top = MV.sheet_top;
  if (code < 0 || code >= code_count()) return;
  MV.brush = code;
  if (MV.tool != TOOL_PAINT && MV.tool != TOOL_FILL) {
    MV.tool = TOOL_PAINT;
    draw_rail();
  }
  sheet_scroll_to_brush();
  draw_brush_row();
  if (MV.sheet_top != top) {
    draw_chars();
  } else {
    redraw_around(old);
    draw_entry_frame(MV.brush);
  }
}

static void set_tool(int tool) {
  if (tool != TOOL_SELECT && MV.has_sel) {
    MV.has_sel = 0;
    redraw_sel_edges(MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h);
  }
  MV.tool = tool;
  draw_rail();
}

static void set_zoom(int z) {
  long cx, cy;
  if (z < 1 || z > MAX_ZOOM || z == MV.zoom) return;
  /* keep the middle of the view in the middle */
  cx = MV.vx + L.cols / 2;
  cy = MV.vy + L.rows / 2;
  MV.zoom = z;
  layout();
  MV.vx = (int)(cx - L.cols / 2);
  MV.vy = (int)(cy - L.rows / 2);
  clamp_view();
  draw_view();
  {
    char t[32];
    snprintf(t, sizeof t, "Zoom %d", z);
    set_status(t);
  }
}

static void toggle_grid(void) {
  MV.grid = !MV.grid;
  layout();
  draw_rail();
  draw_view();
  set_status(MV.grid ? "Grid on (G hides it)." : "Grid off (G shows it).");
}

/* Scrolling moves the cells still in view with one blit and draws only
   the ones coming into view. */
static void scroll_to(long vx, long vy) {
  int ox = MV.vx, oy = MV.vy;
  long dx, dy, adx, ady, sc, sr, mw = map_w(), mh = map_h();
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
  ClipBlit(RP, (WORD)(L.vx0 + (dx > 0 ? dx : 0) * L.pitch_x), (WORD)(L.vy0 + (dy > 0 ? dy : 0) * L.pitch_y), RP,
           (WORD)(L.vx0 + (dx < 0 ? adx : 0) * L.pitch_x), (WORD)(L.vy0 + (dy < 0 ? ady : 0) * L.pitch_y),
           (WORD)((sc - adx) * L.pitch_x), (WORD)((sr - ady) * L.pitch_y), 0xC0);
  if (dx > 0) draw_cells(MV.vx + sc - dx, MV.vy, MV.vx + sc, MV.vy + sr);
  else if (dx < 0) draw_cells(MV.vx, MV.vy, MV.vx + adx, MV.vy + sr);
  if (dy > 0) draw_cells(MV.vx, MV.vy + sr - dy, MV.vx + sc, MV.vy + sr);
  else if (dy < 0) draw_cells(MV.vx, MV.vy, MV.vx + sc, MV.vy + ady);
  draw_sel_frame();
  draw_bars();
}

static int paint_cell(int x, int y, void *ctx) {
  JNode *map = cur_map();
  long code = MV.stroke_value, old = c64_map_cell(map, x, y);
  (void)ctx;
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
    if (code >= 0 && code < code_count()) choose_brush((int)code);
    MV.tool = TOOL_PAINT;
    draw_rail();
    return;
  }
  if (!erase && MV.tool == TOOL_SELECT) {
    if (MV.has_sel) redraw_sel_edges(MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h);
    MV.has_sel = 1;
    MV.anchor_x = cx;
    MV.anchor_y = cy;
    MV.sel_x = cx;
    MV.sel_y = cy;
    MV.sel_w = MV.sel_h = 1;
    MV.dragging = 1;
    draw_sel_frame();
    show_readout(cx, cy);
    return;
  }
  edit_begin();
  MV.stroking = 1;
  MV.stroke_value = erase || MV.tool == TOOL_ERASE ? c64_map_blank(map) : MV.brush;
  MV.last_x = cx;
  MV.last_y = cy;
  paint_cell(cx, cy, NULL);
}

static void stroke_end(void) {
  if (MV.dragging) {
    MV.dragging = 0;
    return;
  }
  if (!MV.stroking) return;
  MV.stroking = 0;
  if (edit_end(app.undo.pending.active, NULL)) draw_title_row();
}

static void do_undo(int redo) {
  const char *aid = id_of(cur_map());
  undo_cancel(&app.undo);
  if (redo ? undo_redo(&app.undo, app.project, aid) : undo_undo(&app.undo, app.project, aid)) {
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

/* ---- maps */

static void map_name(const JNode *map, char *out, size_t size) {
  const JNode *nm = j_get(map, "name");
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, out, size, 1);
}

/* "40x25", "40 25" or "40,25". */
static int parse_size(const char *s, long *w, long *h) {
  char *end;
  *w = strtol(s, &end, 10);
  while (*end == ' ' || *end == 'x' || *end == 'X' || *end == ',' || *end == (char)0xd7) end++;
  *h = strtol(end, &end, 10);
  while (*end == ' ') end++;
  return *end == 0 && *w >= 1 && *h >= 1 && *w <= MAX_MAP_SIZE && *h <= MAX_MAP_SIZE;
}

void map_new_map(void) {
  JNode *charsets;
  char name[64], size[24];
  long w, h;
  int cs = 0, n, k;
  char *utf8;
  if (!app.project) return;
  charsets = j_get(app.project, "charsets");
  n = charsets && charsets->type == J_ARRAY ? (int)charsets->u.arr.n : 0;
  if (n == 0) {
    message("A map needs a charset: make one first (Charset > New charset...).");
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
  if (prompt_text("New map", "Name", name, sizeof name, 0) != 1) return;
  strcpy(size, "40x25");
  for (;;) {
    if (prompt_text("New map", "Size in chars (one screen is 40x25)", size, sizeof size, 0) != 1) return;
    if (parse_size(size, &w, &h)) break;
    message("The size is width x height, each 1-1024 (e.g. 40x25).");
  }
  if (n > 1) {
    static char rows[64][48];
    const char *items[64];
    for (k = 0; k < n && k < 64; k++) {
      map_name(charsets->u.arr.items[k], rows[k], sizeof rows[k]);
      items[k] = rows[k];
    }
    cs = choose_item("New map", "Charset", items, k, 0, "Create");
    if (cs < 0) return;
  }
  utf8 = c64_from_latin1(name);
  if (!utf8) return;
  k = c64_add_map(app.project, utf8, w, h, (size_t)cs);
  free(utf8);
  if (k <= 0) {
    message(k == 0 ? "Not enough memory for a map that big." : "That name or size can't be used.");
    return;
  }
  mark_dirty();
  open_map((int)c64_count(app.project, "maps") - 1);
}

static void duplicate_map(void) {
  if (c64_duplicate_asset(app.project, "maps", (size_t)MV.map) <= 0) {
    set_status("Not enough memory to copy this map.");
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
  if (prompt_text("Rename map", "Name", name, sizeof name, 0) != 1) return;
  utf8 = c64_from_latin1(name);
  if (!utf8) return;
  began = edit_begin();
  c64_set_text(cur_map(), "name", utf8);
  free(utf8);
  if (edit_end(began, NULL)) draw_title_row();
}

static void delete_map(void) {
  char name[48], msg[120], id[64];
  map_name(cur_map(), name, sizeof name);
  snprintf(msg, sizeof msg, "Delete the map \"%s\"?\nThis cannot be undone.", name);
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
  pick = choose_item("Switch charset", "Draw this map with", items, n, 0, "Switch");
  if (pick < 0) return;
  began = edit_begin();
  r = c64_switch_map_charset(app.project, (size_t)MV.map, (size_t)index[pick]);
  if (r < 0) {
    undo_cancel(&app.undo);
    message("The map uses screen codes that charset doesn't have.");
    return;
  }
  if (r == 0) set_status("Not enough memory.");
  if (edit_end(began, NULL)) {
    cache_free();
    clamp_selection();
    map_page_draw();
    show_summary();
  }
}

static void next_map(int delta) {
  int n = (int)c64_count(app.project, "maps");
  if (n < 2) {
    set_status("This project has one map. Map > New map... makes another.");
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
    if (r <= RAIL_HAND) set_tool(r);
    else if (r == RAIL_GRID) toggle_grid();
    else if (r == RAIL_ZOOM_IN) set_zoom(MV.zoom + 1);
    else set_zoom(MV.zoom - 1);
    if (r <= RAIL_HAND) set_status(tools[r].name);
    return;
  }
  switch (hit) {
    case H_CHARS: {
      int e = sheet_hit(x, y);
      if (e < 0) break;
      choose_brush(e);
      if (L.narrow && MV.chars_view) toggle_view();
      break;
    }
    case H_PAGE_UP:
    case H_PAGE_DOWN:
      MV.sheet_top += hit == H_PAGE_UP ? -L.vis_rows : L.vis_rows;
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

void map_page_key(UWORD raw, UWORD qual) {
  int shift = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
  int sx = shift ? L.cols - 1 : 1, sy = shift ? L.rows - 1 : 1;
  ws_tip_dismiss();
  if (!cur_map()) return;
  switch (raw) {
    case 0x4f: scroll_to(MV.vx - sx, MV.vy); break; /* left */
    case 0x4e: scroll_to(MV.vx + sx, MV.vy); break; /* right */
    case 0x4c: scroll_to(MV.vx, MV.vy - sy); break; /* up */
    case 0x4d: scroll_to(MV.vx, MV.vy + sy); break; /* down */
    case 0x7a: /* wheel */
    case 0x7b:
      if (shift) scroll_to(MV.vx + (raw == 0x7a ? -3 : 3), MV.vy);
      else scroll_to(MV.vx, MV.vy + (raw == 0x7a ? -3 : 3));
      break;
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
    case 'g': toggle_grid(); break;
    case '+':
    case '=': set_zoom(MV.zoom + 1); break;
    case '-': set_zoom(MV.zoom - 1); break;
  }
}

int map_page_escape(void) {
  if (!MV.has_sel) return 0;
  MV.has_sel = 0;
  redraw_sel_edges(MV.sel_x, MV.sel_y, MV.sel_w, MV.sel_h);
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
  switch (id) {
    case M_UNDO: do_undo(0); break;
    case M_REDO: do_undo(1); break;
    case M_MAP_DUP: duplicate_map(); break;
    case M_MAP_RENAME: rename_map(); break;
    case M_MAP_DELETE: delete_map(); break;
    case M_MAP_SWITCH: switch_charset(); break;
    case M_MAP_BLANK: use_brush_as_blank(); break;
    case M_MAP_GRID: toggle_grid(); break;
    case M_MAP_ZOOM_IN: set_zoom(MV.zoom + 1); break;
    case M_MAP_ZOOM_OUT: set_zoom(MV.zoom - 1); break;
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
  OnMenu(app.win, FULLMENUNUM(MENU_EDIT, NOITEM, NOSUB));
  OnMenu(app.win, FULLMENUNUM(MENU_MAP, NOITEM, NOSUB));
  enable(MENU_EDIT, ITEM_COPY, 0);
  enable(MENU_EDIT, ITEM_PASTE, 0);
  for (i = 0; i <= ITEM_MAP_NEXT; i++) enable(MENU_MAP, i, 1);
  enable(MENU_MAP, ITEM_MAP_SWITCH, c64_count(app.project, "charsets") > 1);
  enable(MENU_MAP, ITEM_MAP_NEXT, c64_count(app.project, "maps") > 1);
}
