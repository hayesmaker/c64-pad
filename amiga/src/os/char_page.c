/*
 * The Character Worksheet (the app's editor/charset/charset-designer.tsx):
 * one char of a charset at a time.
 *
 *   left:   the char's mode or the ECM backgrounds, pens, palette, preview
 *   middle: tool rail, the 8x8 grid with bit and row labels, data bytes
 *   bottom: the whole charset, 32 (or 16) chars a row
 *   title row: charset name and the char's number, undo, redo
 *
 * The left mouse button draws with the tool, the right one erases over the
 * grid. Every edit goes through undo, as whole-charset steps.
 */
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/bitmap.h"
#include "core/charset.h"
#include "core/model.h"
#include "core/sprites.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"
#include "os/menu_ids.h"
#include "os/pad.h"
#include "os/trace.h"
#include "os/ws.h"

#define RP (app.win->RPort)
#define CV (app.cv)
#define wide ws_wide

enum { TOOL_DRAW, TOOL_ERASE, TOOL_FILL };

/* the rail, in pairs */
enum {
  RAIL_DRAW,
  RAIL_ERASE,
  RAIL_FILL,
  RAIL_ROTATE,
  RAIL_FLIP_H,
  RAIL_FLIP_V,
  RAIL_UP,
  RAIL_DOWN,
  RAIL_LEFT,
  RAIL_RIGHT,
  RAIL_INVERT,
  RAIL_CLEAR,
  RAIL_COUNT
};

enum {
  H_MODE_HI = HIT_SHEET, /* this char's mode, in a multicolour set */
  H_MODE_MC,
  H_DATA,
  H_SHEET,
  H_PAGE_UP,
  H_PAGE_DOWN,
  H_UNDO, /* the title row: H_UNDO..H_SET */
  H_REDO,
  H_ATTR,
  H_VIEW,
  H_SET,
  H_ECM = HIT_SHEET + 20,   /* + background 0-3 */
  H_PEN = HIT_SHEET + 30,   /* + pen value */
  H_COLOR = HIT_SHEET + 40, /* + C64 colour */
  H_RAIL = HIT_SHEET + 60   /* + RAIL_* */
};

static const WsTool tools[RAIL_COUNT] = {
    {{".....##", "....###", "...###.", "..###..", ".###...", "##.....", "#......"}, "Draw (D)", 0},
    {{".......", "...####", "..#..##", ".#..##.", "####.#.", "#..##..", "####..."},
     "Erase (E, or the right button)", 0},
    {{"..#....", ".#.#...", "#...#..", ".#...#.", "..#.##.", "...#.#.", ".....#."}, "Fill (F)", 0},
    {{".###.#.", "#...##.", "#..###.", "#......", "#.....#", ".#...#.", "..###.."},
     "Rotate clockwise (R, hires chars)", 0},
    {{"...#...", "#.....#", "##.#.##", "###.###", "##.#.##", "#.....#", "...#..."},
     "Flip horizontally (H)", 0},
    {{"#######", ".#####.", "..###..", "#.#.#.#", "..###..", ".#####.", "#######"},
     "Flip vertically (V)", 0},
    {{"...#...", "..###..", ".#####.", "...#...", "...#...", "...#...", "......."},
     "Shift up, wrapping (Shift+cursor up)", 0},
    {{".......", "...#...", "...#...", "...#...", ".#####.", "..###..", "...#..."},
     "Shift down, wrapping (Shift+cursor down)", 0},
    {{".......", "..#....", ".##....", "#######", ".##....", "..#....", "......."},
     "Shift left, wrapping (Shift+cursor left)", 0},
    {{".......", "....#..", "....##.", "#######", "....##.", "....#..", "......."},
     "Shift right, wrapping (Shift+cursor right)", 0},
    {{"#######", "#...###", "#...###", "#...###", "#...###", "#...###", "#######"}, "Invert (I)", 0},
    {{"..###..", "#######", ".#####.", ".#.#.#.", ".#.#.#.", ".#.#.#.", "..###.."},
     "Clear the character", 0},
};

/* ---- layout */

typedef struct ChLayout {
  WORD x0, y0, x1, y1, status_y, content_y, lh, unit;
  WORD left_w, row_y, pens_y, pen_h, pal_y, pal_cw, pal_ch, prev_y, prev_h;
  /* the sheet: chars of cw x chh at a pitch, label_w for "$00" labels */
  WORD sh_x, sh_y, cw, chh, pitch_x, pitch_y, label_w, arrows_x;
  int cols, vis_rows;
  WORD rows_bottom; /* the grid area ends above here */
  /* narrow screens (low resolution): the editor and the sheet in turn,
     the pens as swatches beside the grid, mode row and palette below it */
  int narrow;
  WORD pc_x, pc_w, pc_h;
} ChLayout;

static ChLayout L;
static WsRail rail;
static WsGrid G;
static uint8_t px[64]; /* the selected char, as C64 colours */

static JNode *cur_cs(void) {
  JNode *list = j_get(app.project, "charsets");
  if (!list || list->type != J_ARRAY || CV.cs < 0 || (size_t)CV.cs >= list->u.arr.n) return NULL;
  return list->u.arr.items[CV.cs];
}

static const char *id_of(const JNode *n) {
  const JNode *id = j_get(n, "id");
  return id && id->type == J_STRING ? id->u.text.s : "";
}

static CharsetMode cur_mode(void) { return c64_charset_mode(cur_cs()); }

static int count(void) { return (int)c64_char_count(cur_cs()); }

static int edit_shown(void);
static int sheet_shown(void);

static int cur_mc(void) { return c64_char_mc(cur_cs(), (size_t)CV.sel); }

/* The sheet's entries: in ECM, all 256 screen codes (64 chars on each of
   the four backgrounds); otherwise the chars. */
static int sheet_count(void) { return cur_mode() == CS_ECM ? 256 : count(); }

static int *pen_store(void) { return cur_mc() ? &CV.pen_mc : &CV.pen_hires; }

static int pen_count(void) { return cur_mode() == CS_BITMAP || cur_mc() ? 4 : 2; }

static int cur_pen(void) {
  int p = *pen_store(), n = pen_count();
  return p < n ? p : n - 1;
}

void char_view_reset(void) {
  memset(&app.cv, 0, sizeof app.cv);
  CV.pen_hires = 1;
  CV.pen_mc = 3;
  CV.ecm_target = -1;
  CV.hex = 1;
}

static void clamp_selection(void) {
  size_t n = c64_count(app.project, "charsets");
  if (CV.cs < 0 || (size_t)CV.cs >= n) CV.cs = n ? (int)n - 1 : 0;
  if (CV.sel < 0) CV.sel = 0;
  if (cur_cs() && CV.sel >= count()) CV.sel = count() - 1;
  if (cur_mode() != CS_ECM) CV.ecm_target = -1;
}

/* Sheet columns, gaps and labels: the most chars a row that fit. */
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
          L.cols = cols[c];
          L.pitch_x = (WORD)(L.cw + gap);
          L.pitch_y = (WORD)(L.chh + gap);
          L.label_w = lab ? lw : 0;
          return;
        }
      }
    }
  }
}

/* Narrow screens, the editor: rail, pen swatches, grid and bytes, with the
   mode row and palette across the bottom. */
static void narrow_layout(void) {
  struct RastPort *rp = RP;
  WORD avail_h, avail_w, ch, rows_w = (WORD)(text_width("7") + 8);
  L.left_w = (WORD)(L.x1 - L.x0);
  L.pen_h = (WORD)(L.lh + 1);
  L.pal_cw = (WORD)(L.left_w / 8);
  L.pal_ch = (WORD)((LONG)L.pal_cw * 100 / app.aspect_x100);
  if (L.pal_ch > L.lh) L.pal_ch = L.lh;
  if (L.pal_ch < 6) L.pal_ch = 6;
  L.pal_y = (WORD)(L.status_y - 6 - 2 * L.pal_ch);
  L.row_y = (WORD)(L.pal_y - L.lh - 8);
  L.pens_y = L.row_y;
  L.prev_h = 0;
  L.rows_bottom = (WORD)(L.row_y - 6);
  G.gy = (WORD)(L.content_y + L.lh);
  avail_h = (WORD)(L.rows_bottom - G.gy);
  ch = (WORD)(avail_h / 8);
  rail.cols = 2;
  rail.h = (WORD)(avail_h / 6 - 2);
  if (rail.h > L.lh + 4) rail.h = (WORD)(L.lh + 4);
  if (rail.h < 9) rail.h = 9;
  rail.w = (WORD)(wide((WORD)(rail.h - 2)) + 2);
  rail.x = L.x0;
  rail.y = G.gy;
  rail.tools = tools;
  rail.n = RAIL_COUNT;
  rail.hit_base = H_RAIL;
  rail.bottom = (WORD)(rail.y + ws_rail_height(tools, RAIL_COUNT, rail.h, rail.cols));
  L.pc_x = (WORD)(rail.x + rail.cols * (rail.w + 2) + 4);
  L.pc_h = (WORD)(L.lh + 2);
  L.pc_w = wide(L.pc_h);
  G.rows_x = (WORD)(L.pc_x + L.pc_w + 6);
  G.gx = (WORD)(G.rows_x + rows_w);
  G.data_w = (WORD)(text_width("$FF") + 14);
  avail_w = (WORD)(L.x1 - G.gx - G.data_w - 10);
  while (ch > 2 && wide(ch) * 8 > avail_w) ch--;
  if (ch < 2) ch = 2;
  G.ch = ch;
  G.cw = wide(ch);
  if (G.cw < 2) G.cw = 2;
  G.data_x = (WORD)(G.gx + G.cw * 8 + 10);
  if (G.ch < rp->TxHeight || G.data_x + G.data_w > L.x1) G.data_w = 0;
  G.w = G.h = 8;
  G.bytes_per_row = 1;
  G.heavy_rows = G.heavy_cols = 4;
  G.row_first = 0;
  G.label_h = L.lh;
}

static void layout(void) {
  struct RastPort *rp = RP;
  WORD sheet_h, avail_h, avail_w, ch, rows_w, rail_rows_h;
  page_frame(&L.x0, &L.y0, &L.x1, &L.y1, &L.status_y);
  L.lh = line_height();
  L.unit = (WORD)(app.tall ? 2 : 1);
  L.content_y = (WORD)(L.y0 + rp->TxHeight + 14);

  /* the sheet along the bottom: room for 256 entries */
  L.left_w = (WORD)(text_width("Multicolour 1 \267 Light") + wide(L.lh) + 10);
  L.narrow = L.x1 - L.x0 < L.left_w + 12 + 260;
  L.content_y = ws_content_y(L.narrow, L.y0);
  layout_sheet((WORD)(L.x1 - L.x0));
  L.vis_rows = 256 / L.cols;
  sheet_h = (WORD)(L.vis_rows * L.pitch_y);
  L.sh_y = (WORD)(L.status_y - 6 - sheet_h);
  if (L.narrow) {
    /* the sheet on its own, under the title */
    L.sh_y = (WORD)(L.content_y + 4);
    if (L.sh_y + sheet_h > L.status_y - 6) {
      L.vis_rows = (L.status_y - 6 - L.sh_y) / L.pitch_y;
      if (L.vis_rows < 1) L.vis_rows = 1;
    }
  }
  L.sh_x = (WORD)(L.x0 + L.label_w);
  L.arrows_x = (WORD)(L.sh_x + L.cols * L.pitch_x + 4);
  L.rows_bottom = (WORD)(L.sh_y - 6);
  if (L.narrow) narrow_layout();
  if (L.narrow) return;

  /* left column */
  L.row_y = L.content_y;
  L.pen_h = (WORD)(L.lh + 1);
  L.pens_y = (WORD)(L.row_y + L.lh + 6);
  L.pal_cw = (WORD)(L.left_w / 8);
  L.pal_ch = (WORD)((LONG)L.pal_cw * 100 / app.aspect_x100);
  if (L.pal_ch > L.lh) L.pal_ch = L.lh;
  if (L.pal_ch < 6) L.pal_ch = 6;
  L.pal_y = (WORD)(L.pens_y + 4 * L.pen_h + 4);
  /* two rows of the palette in what is left above the sheet */
  if (L.pal_y + 2 * L.pal_ch > L.rows_bottom) L.pal_ch = (WORD)((L.rows_bottom - L.pal_y) / 2);
  if (L.pal_ch < 5) L.pal_ch = 5;
  L.prev_y = (WORD)(L.pal_y + 2 * L.pal_ch + 6);
  L.prev_h = (WORD)(L.rows_bottom - L.prev_y);
  if (L.prev_h < 2 * L.chh + 8) L.prev_h = 0;
  if (L.prev_h > 2 * L.chh + 8 + L.lh) L.prev_h = (WORD)(2 * L.chh + 8 + L.lh);

  /* the grid: square cells, as big as fit */
  rows_w = (WORD)(text_width("7") + 8);
  G.gy = (WORD)(L.content_y + L.lh);
  avail_h = (WORD)(L.rows_bottom - G.gy);
  ch = (WORD)(avail_h / 8);
  /* tools in pairs, or threes if pairs don't fit at a usable size */
  rail.cols = 2;
  rail.h = (WORD)(avail_h / 6 - 2);
  if (rail.h < 10) {
    rail.cols = 3;
    rail.h = (WORD)(avail_h / 4 - 2);
  }
  if (rail.h > L.lh + 4) rail.h = (WORD)(L.lh + 4);
  if (rail.h < 9) rail.h = 9;
  rail.w = (WORD)(wide((WORD)(rail.h - 2)) + 2);
  rail.x = (WORD)(L.x0 + L.left_w + 12);
  rail.y = G.gy;
  rail.tools = tools;
  rail.n = RAIL_COUNT;
  rail.hit_base = H_RAIL;
  rail_rows_h = ws_rail_height(tools, RAIL_COUNT, rail.h, rail.cols);
  rail.bottom = (WORD)(rail.y + rail_rows_h);
  G.rows_x = (WORD)(rail.x + rail.cols * (rail.w + 2) + 6);
  G.gx = (WORD)(G.rows_x + rows_w);
  G.data_w = (WORD)(text_width("$FF") + 14);
  avail_w = (WORD)(L.x1 - G.gx - G.data_w - 10);
  while (ch > 2 && wide(ch) * 8 > avail_w) ch--;
  if (ch < 2) ch = 2;
  G.ch = ch;
  G.cw = wide(ch);
  if (G.cw < 2) G.cw = 2;
  G.data_x = (WORD)(G.gx + G.cw * 8 + 10);
  if (G.ch < rp->TxHeight || G.data_x + G.data_w > L.x1) G.data_w = 0;
  G.w = G.h = 8;
  G.bytes_per_row = 1;
  G.heavy_rows = G.heavy_cols = 4;
  G.row_first = 0;
  G.label_h = L.lh;
}

/* ---- the grid */

static int edit_shown(void) { return !L.narrow || !CV.sheet_view; }
static int sheet_shown(void) { return !L.narrow || CV.sheet_view; }

static int ecm_bg(void) { return CV.ecm_target >= 0 ? CV.ecm_target : 0; }

static int grid_color(int hx, int y) { return px[y * 8 + hx]; }

/* Tracing: the char's cell on a screen with tracing paper. The cells are
   found again when the char or charset changes, or the page is shown. */
static CharTrace char_trace;
static WsTrace char_wt;
static long trace_ch = -1;
static const JNode *trace_cs;

static void trace_stale(void) { trace_ch = -1; }

static void trace_show_status(void) {
  char t[128];
  trace_char_status(&char_trace, t, sizeof t);
  if (t[0]) set_status(t);
}

static void trace_update(void) {
  JNode *cs = cur_cs();
  if (trace_ch == CV.sel && trace_cs == cs) return;
  trace_ch = CV.sel;
  trace_cs = cs;
  trace_char_sources(&char_trace, cs, CV.sel, cur_mode() == CS_ECM);
  trace_show_status();
}

/* The grid's view of the selected char, before drawing on it. */
static void prepare_cells(void) {
  JNode *cs = cur_cs();
  c64_render_char(cs, (size_t)CV.sel, ecm_bg(), px);
  G.mc = cur_mc();
  G.data = c64_char_data(cs, (size_t)CV.sel);
  G.color = grid_color;
  G.other = NULL;
  G.bg = -1;
  G.no_minor = CV.no_minor;
  G.hex = CV.hex;
  trace_update();
  G.trace = trace_char_grid(&char_wt, &char_trace, cs, G.gx, G.gy, G.cw, G.ch) ? &char_wt : NULL;
  G.trace_empty = (int)c64_int(cs, "background", 0);
}

static void draw_grid(void) {
  if (!edit_shown()) return;
  prepare_cells();
  ws_grid_draw(&G);
}

static void draw_data(void) {
  if (!edit_shown()) return;
  prepare_cells();
  ws_data_draw(&G, H_DATA);
}

/* ---- chars as pictures */

/* Char i on ECM background k at (x, y), sx x sy screen pixels a pixel. */
static void draw_char_image(size_t i, int k, WORD x, WORD y, WORD sx, WORD sy) {
  ws_char_image(cur_cs(), i, k, x, y, sx, sy);
}

/* The char tiled, or in ECM on each of the four backgrounds. */
static void draw_preview(void) {
  WORD x0 = L.x0, x1 = (WORD)(L.x0 + L.left_w), y = L.prev_y;
  WORD sx = wide(L.unit) > 0 ? wide(L.unit) : 1, sy = L.unit, cw = (WORD)(8 * sx);
  int n, i, r;
  if (!L.prev_h) return;
  draw_fill(x0, y, x1, (WORD)(y + L.prev_h - 1), PEN_PAPER);
  if (cur_mode() == CS_ECM) {
    char t[8];
    for (i = 0; i < 4; i++) {
      WORD cx = (WORD)(x0 + i * (cw + 10));
      int code = (i << 6) | CV.sel;
      draw_char_image((size_t)CV.sel, i, cx, y, sx, sy);
      draw_frame((WORD)(cx - 1), (WORD)(y - 1), (WORD)(cx + cw), (WORD)(y + 8 * sy), PEN_RULE_SOFT);
      snprintf(t, sizeof t, "$%02X", code);
      if (L.prev_h >= 8 * sy + L.lh + 2) draw_text(cx, (WORD)(y + 8 * sy + 2), PEN_MUTED, t);
    }
    return;
  }
  n = (L.left_w - 8) / cw;
  if (n > 6) n = 6;
  draw_fill(x0, y, (WORD)(x0 + n * cw + 7), (WORD)(y + 2 * 8 * sy + 7), PEN_C64(14));
  for (r = 0; r < 2; r++) {
    for (i = 0; i < n; i++) {
      draw_char_image((size_t)CV.sel, 0, (WORD)(x0 + 4 + i * cw), (WORD)(y + 4 + r * 8 * sy), sx, sy);
    }
  }
}

/* ---- the sheet */

/* Chars > Show attributes, as ticked in the menu. */
static int show_attributes(void) {
  struct MenuItem *it;
  if (!app.menus) return 0;
  it = ItemAddress(app.menus, FULLMENUNUM(MENU_CHARS, ITEM_CH_SHOW_ATTRIBUTES, NOSUB));
  return it && (it->Flags & CHECKED);
}

static int sheet_rows(void) { return (sheet_count() + L.cols - 1) / L.cols; }

static int is_selected(int e) { return cur_mode() == CS_ECM ? (e & 63) == CV.sel : e == CV.sel; }

/* Sheet entry e: where it is on screen, or 0 if scrolled away. */
static int entry_at(int e, WORD *x, WORD *y) {
  int row = e / L.cols - CV.sheet_top;
  if (!sheet_shown()) return 0;
  if (e < 0 || e >= sheet_count() || row < 0 || row >= L.vis_rows) return 0;
  *x = (WORD)(L.sh_x + (e % L.cols) * L.pitch_x);
  *y = (WORD)(L.sh_y + row * L.pitch_y);
  return 1;
}

static void draw_entry(int e) {
  WORD x, y, sx = wide(L.unit) > 0 ? wide(L.unit) : 1;
  int ecm = cur_mode() == CS_ECM;
  size_t i = ecm ? (size_t)(e & 63) : (size_t)e;
  if (!entry_at(e, &x, &y)) return;
  draw_char_image(i, ecm ? e >> 6 : 0, x, y, sx, L.unit);
  if (show_attributes()) {
    /* the attribute's hex digit in a box at the right */
    int a = c64_char_attribute(cur_cs(), i);
    char t[2];
    if (a) {
      WORD tw = (WORD)(text_width("0") + 1), th = RP->TxHeight;
      WORD bx = (WORD)(x + L.cw - tw - 1), by = (WORD)(y + (L.chh - th) / 2);
      snprintf(t, sizeof t, "%X", a);
      draw_fill(bx, by, (WORD)(x + L.cw - 1), (WORD)(by + th - 1), PEN_TEXT);
      draw_text((WORD)(bx + 1), by, PEN_PAPER, t);
    }
  }
}

static void draw_entry_frame(int e) {
  WORD x, y;
  if (!entry_at(e, &x, &y)) return;
  draw_frame((WORD)(x - 1), (WORD)(y - 1), (WORD)(x + L.cw), (WORD)(y + L.chh),
             CV.swapping ? PEN_TEXT : PEN_PRIMARY);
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
      int col = e % L.cols + dx, n = e + dy * L.cols + dx;
      if (col < 0 || col >= L.cols) continue;
      draw_entry(n);
      if (n != e && is_selected(n)) draw_entry_frame(n);
    }
  }
}

/* Every entry showing the selected char (four in ECM). */
static void draw_selected_entries(int frames) {
  int e;
  for (e = CV.sel; e < sheet_count(); e += cur_mode() == CS_ECM ? 64 : sheet_count()) {
    draw_entry(e);
    if (frames) draw_entry_frame(e);
  }
}

static int reveal_on_draw;

void char_page_reveal_selection(void) { reveal_on_draw = 1; }

static void sheet_scroll_to_selection(void) {
  int row = CV.sel / L.cols, max_top = sheet_rows() - L.vis_rows;
  if (cur_mode() == CS_ECM) row = 0;
  if (row < CV.sheet_top) CV.sheet_top = row;
  if (row >= CV.sheet_top + L.vis_rows) CV.sheet_top = row - L.vis_rows + 1;
  if (CV.sheet_top > max_top) CV.sheet_top = max_top;
  if (CV.sheet_top < 0) CV.sheet_top = 0;
}

/* The charset's mode and use, for the status line. */
static void show_summary(void) {
  JNode *cs = cur_cs();
  size_t users = c64_maps_using_charset(app.project, cs);
  CharsetMode m = cur_mode();
  static const char *const mode_names[] = {"Hires", "Multicolour", "ECM", "Bitmap"};
  char t[96];
  snprintf(t, sizeof t, "%s \267 %lu %s%s \267 ", mode_names[m], (unsigned long)c64_char_count(cs),
           m == CS_BITMAP ? "tiles" : "chars", m == CS_ECM ? " on 4 backgrounds" : "");
  if (users == 0) strcat(t, "not used by a screen yet");
  else snprintf(t + strlen(t), sizeof t - strlen(t), "used by %lu screen%s", (unsigned long)users,
                users == 1 ? "" : "s");
  set_status(t);
}

/* A rule above the sheet; bitmap tiles past 256 page with ^ and v beside it. */
static void draw_chars_frame(void) {
  WORD bottom = (WORD)(L.sh_y + L.vis_rows * L.pitch_y);
  remove_hits(H_PAGE_UP, H_PAGE_DOWN);
  draw_hline(L.x0, L.x1, (WORD)(L.sh_y - 4), PEN_RULE_SOFT);
  if (sheet_rows() <= L.vis_rows) return;
  if (CV.sheet_top > 0) {
    draw_text(L.arrows_x, L.sh_y, PEN_TEXT, "^");
    add_hit((WORD)(L.arrows_x - 3), L.sh_y, L.x1, (WORD)(L.sh_y + L.lh), H_PAGE_UP);
  }
  if (CV.sheet_top + L.vis_rows < sheet_rows()) {
    draw_text(L.arrows_x, (WORD)(bottom - RP->TxHeight), PEN_TEXT, "v");
    add_hit((WORD)(L.arrows_x - 3), (WORD)(bottom - L.lh), L.x1, bottom, H_PAGE_DOWN);
  }
}

static void draw_chars(void) {
  int r, c;
  char t[8];
  WORD x1 = (WORD)(L.sh_x + L.cols * L.pitch_x);
  sheet_scroll_to_selection();
  if (!sheet_shown()) return;
  remove_hits(H_SHEET, H_SHEET);
  draw_fill(L.x0, (WORD)(L.sh_y - 5), L.x1, (WORD)(L.status_y - 4), PEN_PAPER);
  draw_chars_frame();
  for (r = 0; r < L.vis_rows; r++) {
    int row = CV.sheet_top + r;
    if (row >= sheet_rows()) break;
    if (L.label_w) {
      snprintf(t, sizeof t, sheet_count() > 256 ? "$%03X" : "$%02X", row * L.cols);
      draw_text(L.x0, (WORD)(L.sh_y + r * L.pitch_y + (L.chh - RP->TxHeight) / 2), PEN_MUTED, t);
    }
    for (c = 0; c < L.cols; c++) draw_entry(row * L.cols + c);
  }
  for (r = 0; r < sheet_count(); r++) {
    if (is_selected(r)) draw_entry_frame(r);
  }
  add_hit(L.sh_x, L.sh_y, x1, (WORD)(L.sh_y + L.vis_rows * L.pitch_y), H_SHEET);
}

static int sheet_hit(WORD mx, WORD my) {
  int col = (mx - L.sh_x) / L.pitch_x, row = (my - L.sh_y) / L.pitch_y;
  int e;
  if (mx < L.sh_x || my < L.sh_y || col >= L.cols || row >= L.vis_rows) return -1;
  e = (CV.sheet_top + row) * L.cols + col;
  return e < sheet_count() ? e : -1;
}

/* ---- the left column */

static const char *color_name(int c) { return c64_color_names[c & 15]; }

/* The pens for the selected char: what each pixel value means. */
static int make_pens(WsPen *p) {
  JNode *cs = cur_cs();
  size_t i = (size_t)CV.sel;
  CharsetMode m = cur_mode();
  int cc = c64_char_color(cs, i), bg = c64_charset_register(cs, SLOT_BACKGROUND);
  if (m == CS_ECM) {
    snprintf(p[0].label, sizeof p[0].label, "Background \267 B0-B3 per cell");
    p[0].color = c64_charset_register(cs, (CharSlot)(CV.ecm_target <= 0 ? SLOT_BACKGROUND
                                                     : SLOT_ECM1 + CV.ecm_target - 1));
    snprintf(p[1].label, sizeof p[1].label, "Char colour \267 %s", color_name(cc));
    p[1].color = cc;
    return 2;
  }
  snprintf(p[0].label, sizeof p[0].label, "Background \267 %s", color_name(bg));
  p[0].color = bg;
  if (m == CS_BITMAP) {
    int s1, s2;
    c64_char_screen_colors(cs, i, &s1, &s2);
    snprintf(p[1].label, sizeof p[1].label, "Screen colour 1 \267 %s", color_name(s1));
    p[1].color = s1;
    snprintf(p[2].label, sizeof p[2].label, "Screen colour 2 \267 %s", color_name(s2));
    p[2].color = s2;
    snprintf(p[3].label, sizeof p[3].label, "Colour RAM \267 %s", color_name(cc));
    p[3].color = cc;
    return 4;
  }
  if (!cur_mc()) {
    snprintf(p[1].label, sizeof p[1].label, "Char colour \267 %s", color_name(cc));
    p[1].color = cc;
    return 2;
  }
  snprintf(p[1].label, sizeof p[1].label, "Multicolour 1 \267 %s",
           color_name(c64_charset_register(cs, SLOT_MULTICOLOR1)));
  p[1].color = c64_charset_register(cs, SLOT_MULTICOLOR1);
  snprintf(p[2].label, sizeof p[2].label, "Multicolour 2 \267 %s",
           color_name(c64_charset_register(cs, SLOT_MULTICOLOR2)));
  p[2].color = c64_charset_register(cs, SLOT_MULTICOLOR2);
  snprintf(p[3].label, sizeof p[3].label, "Char colour \267 %s", color_name(cc));
  p[3].color = cc;
  return 4;
}

/* The colour slot the palette recolours, or -1 (the ECM background pen
   stands for four: choose one of them first). */
static int target_slot(void) {
  CharsetMode m = cur_mode();
  int pen = cur_pen();
  if (m == CS_ECM) {
    if (CV.ecm_target >= 0) return CV.ecm_target == 0 ? SLOT_BACKGROUND : SLOT_ECM1 + CV.ecm_target - 1;
    return pen == 0 ? -1 : SLOT_CHAR;
  }
  if (pen == 0) return SLOT_BACKGROUND;
  if (m == CS_BITMAP) return pen == 1 ? SLOT_SCREEN1 : pen == 2 ? SLOT_SCREEN2 : SLOT_CHAR;
  if (!cur_mc()) return SLOT_CHAR;
  return pen == 1 ? SLOT_MULTICOLOR1 : pen == 2 ? SLOT_MULTICOLOR2 : SLOT_CHAR;
}

static int color_limit(void) {
  return target_slot() == SLOT_CHAR && cur_mode() == CS_MULTICOLOR ? 8 : 16;
}

/* Narrow screens: the pens as swatches beside the grid. */
static void draw_pen_column(const WsPen *pens, int n, int sel) {
  int v;
  remove_hits(H_PEN, H_PEN + 3);
  draw_fill((WORD)(L.pc_x - 2), (WORD)(G.gy - 2), (WORD)(L.pc_x + L.pc_w + 2),
            (WORD)(G.gy + 4 * (L.pc_h + 4)), PEN_PAPER);
  for (v = 0; v < n; v++) {
    WORD y = (WORD)(G.gy + v * (L.pc_h + 4)), x1 = (WORD)(L.pc_x + L.pc_w - 1);
    WORD y1 = (WORD)(y + L.pc_h - 1);
    draw_fill(L.pc_x, y, x1, y1, (ULONG)PEN_C64(pens[v].color));
    draw_frame(L.pc_x, y, x1, y1, PEN_RULE);
    if (v == sel) {
      draw_frame((WORD)(L.pc_x - 1), (WORD)(y - 1), (WORD)(x1 + 1), (WORD)(y1 + 1), PEN_PRIMARY);
      draw_frame((WORD)(L.pc_x - 2), (WORD)(y - 2), (WORD)(x1 + 2), (WORD)(y1 + 2), PEN_PRIMARY);
    }
    add_hit(L.pc_x, y, x1, y1, H_PEN + v);
  }
}

static void draw_pens(void) {
  WsPen pens[4];
  int n = make_pens(pens);
  if (!edit_shown()) return;
  if (L.narrow) {
    draw_pen_column(pens, n, CV.ecm_target >= 0 ? -1 : cur_pen());
    return;
  }
  /* while an ECM background is chosen, no pen shows as the one recoloured */
  ws_pens_draw(L.x0, (WORD)(L.x0 + L.left_w), L.pens_y, L.pen_h, pens, n,
               CV.ecm_target >= 0 ? 0 : cur_pen(), H_PEN, 4);
}

static void draw_palette(void) {
  int slot = target_slot();
  if (!edit_shown()) return;
  ws_palette_draw(L.x0, L.pal_y, L.pal_cw, L.pal_ch,
                  slot >= 0 ? c64_slot_color(cur_cs(), (size_t)CV.sel, (CharSlot)slot) : -1,
                  slot >= 0 ? color_limit() : 0, H_COLOR);
}

/* The row above the pens: this char's mode in a multicolour set, the four
   ECM backgrounds, or what the set is. */
static void draw_mode_row(void) {
  JNode *cs = cur_cs();
  WORD x0 = L.x0, x1 = (WORD)(L.x0 + L.left_w), half = (WORD)(L.left_w / 2);
  CharsetMode m = cur_mode();
  if (!edit_shown()) return;
  remove_hits(H_MODE_HI, H_MODE_MC);
  remove_hits(H_ECM, H_ECM + 3);
  draw_fill(x0, L.row_y, x1, (WORD)(L.row_y + L.lh + 2), PEN_PAPER);
  if (m == CS_MULTICOLOR) {
    int mc = cur_mc();
    ws_toggle(x0, L.row_y, (WORD)(x0 + half - 2), "Hires", !mc, H_MODE_HI);
    ws_toggle((WORD)(x0 + half + 2), L.row_y, x1, "Multicolour", mc, H_MODE_MC);
  } else if (m == CS_ECM) {
    int k;
    WORD w = (WORD)((L.left_w - 12) / 4);
    for (k = 0; k < 4; k++) {
      WORD bx = (WORD)(x0 + k * (w + 4)), sw = wide(6);
      char t[4];
      int c = k == 0 ? c64_charset_register(cs, SLOT_BACKGROUND)
                     : c64_charset_register(cs, (CharSlot)(SLOT_ECM1 + k - 1));
      snprintf(t, sizeof t, "B%d", k);
      ws_toggle(bx, L.row_y, (WORD)(bx + w), "", CV.ecm_target == k, H_ECM + k);
      draw_fill((WORD)(bx + 4), (WORD)(L.row_y + 3), (WORD)(bx + 4 + sw), (WORD)(L.row_y + L.lh - 2),
                (ULONG)PEN_C64(c));
      draw_frame((WORD)(bx + 4), (WORD)(L.row_y + 3), (WORD)(bx + 4 + sw),
                 (WORD)(L.row_y + L.lh - 2), PEN_RULE);
      draw_text((WORD)(bx + sw + 8), (WORD)(L.row_y + 3),
                CV.ecm_target == k ? PEN_PRIMARY : PEN_TEXT, t);
    }
  } else {
    draw_text_fit(x0, (WORD)(L.row_y + 3), L.left_w, PEN_MUTED,
                  m == CS_BITMAP ? "Bitmap tiles \267 own 3 colours" : "Hires chars \267 own colour");
  }
}

static void draw_title_row(void);

static void draw_left(void) {
  if (!edit_shown()) return;
  if (L.narrow) {
    draw_fill(L.x0, (WORD)(L.row_y - 2), L.x1, (WORD)(L.status_y - 4), PEN_PAPER);
    draw_mode_row();
    draw_pens();
    draw_palette();
    return;
  }
  draw_fill(L.x0, L.content_y, (WORD)(L.x0 + L.left_w), L.rows_bottom, PEN_PAPER);
  draw_mode_row();
  draw_pens();
  draw_palette();
  draw_preview();
}

/* ---- the rail and title row */

static int tool_on(int i) {
  return (i == RAIL_DRAW && CV.tool == TOOL_DRAW) || (i == RAIL_ERASE && CV.tool == TOOL_ERASE) ||
         (i == RAIL_FILL && CV.tool == TOOL_FILL);
}

static void draw_rail(void) {
  if (edit_shown()) ws_rail_draw(&rail, tool_on);
}

/* The char's attribute, for its button. */
static void attr_label(char *label, size_t size) {
  JNode *cs = cur_cs();
  char utf8[64], lat[32];
  int a = c64_char_attribute(cs, (size_t)CV.sel);
  c64_attribute_label(cs, a, utf8, sizeof utf8);
  c64_to_latin1(utf8, strlen(utf8), lat, sizeof lat, 1);
  if (a) snprintf(label, size, "Attr %X: %.12s", a, lat);
  else snprintf(label, size, "Attr: None");
}

static WORD button_w(const char *label) { return (WORD)(text_width(label) + 16); }

static void draw_title_row(void) {
  JNode *cs = cur_cs();
  const JNode *nm = j_get(cs, "name");
  WORD y = ws_button_row_y(L.narrow, L.y0), bx;
  char name[64], suffix[24], title[96], label[48];
  const char *aid = id_of(cs);
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                sizeof name, 1);
  snprintf(suffix, sizeof suffix, count() > 256 ? " [$%03X \267 %d]" : " [$%02X \267 %d]", CV.sel,
           CV.sel);
  attr_label(label, sizeof label);
  remove_hits(H_UNDO, H_SET);
  if (L.narrow) {
    /* the title above, then the buttons that fit: the view, Undo and
       Redo, the attribute */
    const char *view = CV.sheet_view ? "Edit" : "Chars";
    WORD room = (WORD)(L.x1 - L.x0), undo_w = (WORD)(button_w("Undo") + button_w("Redo") + 14);
    draw_fill(L.x0, (WORD)(L.y0 - 3), L.x1, (WORD)(L.content_y - 5), PEN_PAPER);
    ws_title_fit(title, sizeof title, name, suffix, room);
    ws_title_two_rows(L.x0, L.x1, L.y0, title);
    bx = ws_button(L.x1, y, view, 1, 1, H_VIEW);
    if (bx - L.x0 >= undo_w) {
      bx = ws_button((WORD)(bx - 10), y, "Redo", 0, undo_can_redo(&app.undo, aid), H_REDO);
      bx = ws_button((WORD)(bx - 4), y, "Undo", 0, undo_can_undo(&app.undo, aid), H_UNDO);
    }
    if (bx - L.x0 >= button_w(label) + 10) ws_button((WORD)(bx - 10), y, label, 0, 1, H_ATTR);
    else if (bx - L.x0 >= button_w("Attr") + 10) ws_button((WORD)(bx - 10), y, "Attr", 0, 1, H_ATTR);
    add_hit(L.x0, (WORD)(L.y0 - 1), (WORD)(L.x0 + text_width(title) + 2),
            (WORD)(L.y0 + RP->TxHeight + 1), H_SET);
    return;
  }
  draw_fill(L.x0, y, L.x1, (WORD)(L.y0 + RP->TxHeight + 1), PEN_PAPER);
  bx = ws_button(L.x1, y, "Redo", 0, undo_can_redo(&app.undo, aid), H_REDO);
  bx = ws_button((WORD)(bx - 4), y, "Undo", 0, undo_can_undo(&app.undo, aid), H_UNDO);
  {
    /* the char's attribute, as a button, if the title still fits beside it */
    WORD ax = (WORD)(bx - 10 - button_w(label));
    ws_title_fit(title, sizeof title, name, suffix, (WORD)(ax - 12 - L.x0));
    if (text_width(title) <= ax - 12 - L.x0) {
      ws_button((WORD)(bx - 10), y, label, 0, 1, H_ATTR);
      bx = ax;
    }
  }
  ws_title_fit(title, sizeof title, name, suffix, (WORD)(bx - 12 - L.x0));
  draw_title(L.x0, L.x1, L.y0, title);
  /* click the title for the next charset */
  add_hit(L.x0, y, (WORD)(L.x0 + text_width(title) + 2), (WORD)(L.y0 + RP->TxHeight + 1), H_SET);
}

/* ---- tooltips on the rail */

static void tip_track(WORD x, WORD y) {
  int h = CV.stroking ? -1 : hit_at(x, y);
  if (h >= H_RAIL && h < H_RAIL + RAIL_COUNT) {
    int r = h - H_RAIL;
    ws_tip_hover(r, tools[r].name, WS_TIP_RIGHT, (WORD)(rail.x + rail.cols * (rail.w + 2) + 4),
                 (WORD)((rail.top[r] + rail.bot[r] + 1) / 2), L.x1);
  } else {
    ws_tip_hover(-1, NULL, 0, 0, 0, 0);
  }
}

/* ---- the whole page */

void char_page_draw(void) {
  ws_tip_hide();
  if (!cur_cs()) return;
  layout();
  if (reveal_on_draw) {
    reveal_on_draw = 0;
    sheet_scroll_to_selection();
  }
  if (L.narrow) {
    /* one view at a time: nothing of the other may stay */
    remove_hits(HIT_SHEET, HIT_SHEET + 499);
    draw_fill(L.x0, L.content_y, L.x1, (WORD)(L.status_y - 4), PEN_PAPER);
  }
  draw_title_row();
  draw_left();
  draw_rail();
  draw_grid();
  draw_data();
  draw_chars();
  draw_status();
}

void char_page_show(void) {
  trace_stale();
  clamp_selection();
  show_summary();
  char_page_draw();
}

void char_page_leave(void) {
  ws_tip_reset();
  CV.stroking = 0;
  CV.swapping = 0;
  ws_rmb_trap(0);
  undo_close_group(&app.undo, id_of(cur_cs()));
}

/* ---- editing */

static int edit_begin(void) {
  JNode *cs = cur_cs();
  if (!cs) return 0;
  undo_close_group(&app.undo, id_of(cs));
  return undo_begin(&app.undo, app.project, "charsets", id_of(cs), NULL);
}

/* Ends an edit started with edit_begin(); returns whether anything changed. */
static int edit_end(int began, const char *group) {
  int r = began ? undo_commit(&app.undo, app.project, group) : 1;
  if (r < 0) set_status("Not enough memory to undo that change.");
  if (r != 0) mark_dirty();
  return r != 0;
}

/* After a change to the selected char's pixels or own colours. */
static void after_char_change(void) {
  draw_title_row();
  draw_left();
  draw_grid();
  draw_data();
  draw_selected_entries(1);
}

/* After a change that may touch every char (a register, the mode). */
static void after_set_change(void) {
  char_page_draw();
  char_menus_update();
}

static void select_char(int i) {
  int n = count(), old = CV.sel, top = CV.sheet_top;
  if (n == 0) return;
  undo_close_group(&app.undo, id_of(cur_cs()));
  CV.sel = ((i % n) + n) % n;
  if (CV.sel == old) return;
  sheet_scroll_to_selection();
  draw_title_row();
  draw_left();
  draw_grid();
  draw_data();
  if (CV.sheet_top != top) {
    draw_chars();
  } else {
    int e, step = cur_mode() == CS_ECM ? 64 : n;
    for (e = old; e < sheet_count(); e += step) redraw_around(e);
    draw_selected_entries(1);
  }
  char_menus_update();
}

static void transform(int r) {
  JNode *cs = cur_cs();
  uint8_t *d = c64_char_data(cs, (size_t)CV.sel);
  int mc = cur_mc(), began;
  if (!d) return;
  if (r == RAIL_ROTATE && mc) {
    set_status("Rotate works on hires chars only.");
    return;
  }
  began = edit_begin();
  switch (r) {
    case RAIL_ROTATE: c64_char_rotate(cs, (size_t)CV.sel); break;
    case RAIL_FLIP_H: bm_flip_h(d, CHAR_SHAPE, mc); break;
    case RAIL_FLIP_V: bm_flip_v(d, CHAR_SHAPE, mc); break;
    case RAIL_UP: bm_shift(d, CHAR_SHAPE, mc, 0, -1); break;
    case RAIL_DOWN: bm_shift(d, CHAR_SHAPE, mc, 0, 1); break;
    case RAIL_LEFT: bm_shift(d, CHAR_SHAPE, mc, -1, 0); break;
    case RAIL_RIGHT: bm_shift(d, CHAR_SHAPE, mc, 1, 0); break;
    case RAIL_INVERT: bm_invert(d, CHAR_BYTES); break;
    case RAIL_CLEAR: memset(d, 0, CHAR_BYTES); break;
  }
  if (edit_end(began, NULL)) after_char_change();
}

static void set_tool(int tool) {
  CV.tool = tool;
  draw_rail();
}

static void choose_pen(int v) {
  *pen_store() = v;
  CV.ecm_target = -1;
  if (CV.tool == TOOL_ERASE) CV.tool = TOOL_DRAW;
  draw_left();
  draw_rail();
  if (cur_mode() == CS_ECM) {
    draw_grid();
    draw_selected_entries(1);
  }
  if (L.narrow) {
    /* the swatches have no names: say which pen it is */
    WsPen pens[4];
    if (v < make_pens(pens)) set_status(pens[v].label);
  }
}

static void choose_ecm_target(int k) {
  CV.ecm_target = k;
  CV.pen_hires = 0;
  draw_left();
  draw_grid();
}

static void pick_color(int c) {
  int slot = target_slot(), began;
  if (slot < 0) {
    set_status("Choose one of the backgrounds B0-B3 to recolour it.");
    return;
  }
  if (c >= color_limit()) {
    set_status("Char colours are 0-7 in a multicolour set.");
    return;
  }
  began = edit_begin();
  c64_set_slot_color(cur_cs(), (size_t)CV.sel, (CharSlot)slot, c);
  if (!edit_end(began, NULL)) return;
  if (slot == SLOT_CHAR || slot == SLOT_SCREEN1 || slot == SLOT_SCREEN2) after_char_change();
  else after_set_change();
}

static void set_char_mc(int on) {
  int began;
  if (cur_mode() != CS_MULTICOLOR || on == cur_mc()) return;
  began = edit_begin();
  c64_char_set_mc(cur_cs(), (size_t)CV.sel, on);
  if (edit_end(began, NULL)) after_char_change();
}

static void do_undo(int redo) {
  const char *aid = id_of(cur_cs());
  undo_cancel(&app.undo);
  if (redo ? undo_redo(&app.undo, app.project, aid) : undo_undo(&app.undo, app.project, aid)) {
    mark_dirty();
    clamp_selection();
    after_set_change();
  } else {
    DisplayBeep(app.scr);
  }
}

static void pick_entry(int e) {
  int i = cur_mode() == CS_ECM ? e & 63 : e;
  if (CV.swapping) {
    CV.swapping = 0;
    show_summary();
    if (i != CV.sel) {
      int began = edit_begin();
      c64_char_swap(cur_cs(), (size_t)CV.sel, (size_t)i);
      if (edit_end(began, NULL)) {
        CV.sel = i;
        after_set_change();
        return;
      }
    }
    draw_chars();
  }
  select_char(i);
}

static void start_swap(void) {
  char t[64];
  CV.swapping = !CV.swapping;
  snprintf(t, sizeof t, "Swap $%02X with: pick a char (Esc cancels)", CV.sel);
  if (CV.swapping) set_status(t);
  else show_summary();
  draw_chars();
}

/* ---- the grid under the mouse */

static int grid_cell(WORD mx, WORD my, int *x, int *y) {
  if (!cur_cs() || !edit_shown()) return 0;
  G.mc = cur_mc();
  return ws_grid_hit(&G, mx, my, 0, x, y);
}

static int paint_cell(int x, int y, void *ctx) {
  uint8_t *d = c64_char_data(cur_cs(), (size_t)CV.sel);
  int mc = cur_mc();
  (void)ctx;
  if (d && bm_set(d, CHAR_SHAPE, mc, x, y, CV.stroke_value)) {
    c64_render_char(cur_cs(), (size_t)CV.sel, ecm_bg(), px);
    ws_grid_cell(&G, mc ? x * 2 : x, y);
    ws_data_row(&G, y);
  }
  return 1;
}

static void stroke_start(int value, WORD mx, WORD my) {
  int x, y, began;
  if (!grid_cell(mx, my, &x, &y)) return;
  if (CV.tool == TOOL_FILL && value != 0) {
    uint8_t *d = c64_char_data(cur_cs(), (size_t)CV.sel);
    if (!d) return;
    began = edit_begin();
    bm_fill(d, CHAR_SHAPE, cur_mc(), x, y, value);
    if (edit_end(began, NULL)) after_char_change();
    return;
  }
  edit_begin();
  prepare_cells();
  CV.stroking = 1;
  CV.stroke_value = value;
  CV.last_x = x;
  CV.last_y = y;
  paint_cell(x, y, NULL);
}

static void stroke_move(WORD mx, WORD my) {
  int x, y;
  if (!CV.stroking) return;
  ws_grid_hit(&G, mx, my, 1, &x, &y);
  if (x == CV.last_x && y == CV.last_y) return;
  bm_line(CV.last_x, CV.last_y, x, y, paint_cell, NULL);
  CV.last_x = x;
  CV.last_y = y;
}

static void stroke_end(void) {
  char group[32];
  if (!CV.stroking) return;
  CV.stroking = 0;
  snprintf(group, sizeof group, "stroke-%lu", ++CV.stroke_seq);
  if (edit_end(app.undo.pending.active, group)) {
    undo_close_group(&app.undo, id_of(cur_cs()));
    draw_preview();
    draw_selected_entries(1);
    draw_title_row();
  }
}

static void update_rmb_trap(WORD mx, WORD my) {
  int x, y;
  ws_rmb_trap(grid_cell(mx, my, &x, &y) || CV.stroking);
}

/* ---- charset actions */

static void copy_char(void) {
  JNode *cs = cur_cs();
  uint8_t *d = c64_char_data(cs, (size_t)CV.sel);
  int c;
  if (!d) return;
  memcpy(CV.clip, d, CHAR_BYTES);
  c = c64_char_color(cs, (size_t)CV.sel);
  if (cur_mode() == CS_MULTICOLOR && cur_mc()) c |= 8;
  CV.clip_color = c;
  CV.clip_attribute = c64_char_attribute(cs, (size_t)CV.sel);
  CV.has_clip = 1;
  {
    char t[40];
    snprintf(t, sizeof t, "Char $%02X copied.", CV.sel);
    set_status(t);
  }
  char_menus_update();
}

static void paste_char(void) {
  int began;
  if (!CV.has_clip || !cur_cs()) return;
  began = edit_begin();
  c64_char_paste(cur_cs(), (size_t)CV.sel, CV.clip, CV.clip_color, CV.clip_attribute);
  if (edit_end(began, NULL)) after_char_change();
}

static void fill_all(PetsciiSet set) {
  int began;
  if (ask(set == PETSCII_NONE ? "Clear all characters?\n"
                                "Every character's pixels are cleared. Colours,\n"
                                "attributes and screens are kept. You can undo this."
                              : "Load the PETSCII characters?\n"
                                "Every character's pixels are replaced with the\n"
                                "C64's built-in set. Colours, attributes and screens\n"
                                "are kept. You can undo this.",
          set == PETSCII_NONE ? "Clear all|Cancel" : "Load|Cancel") != 1) {
    return;
  }
  began = edit_begin();
  if (c64_charset_fill(cur_cs(), set) == 0) set_status("Not enough memory.");
  if (edit_end(began, NULL)) after_set_change();
}

/* ---- attributes */

/* Attribute names for a list, "0  None" .. "F  <name>" (Latin-1). */
static void choose_attribute(void) {
  JNode *cs = cur_cs();
  static char rows[ATTRIBUTE_COUNT][48];
  const char *items[ATTRIBUTE_COUNT];
  char lat[40], title[40];
  int v, a = c64_char_attribute(cs, (size_t)CV.sel), began;
  const JNode *names = j_get(cs, "attributeNames");
  for (v = 0; v < ATTRIBUTE_COUNT; v++) {
    const JNode *n = names && names->type == J_ARRAY && (size_t)v < names->u.arr.n
                         ? names->u.arr.items[v]
                         : NULL;
    lat[0] = 0;
    if (n && n->type == J_STRING) c64_to_latin1(n->u.text.s, n->u.text.len, lat, sizeof lat, 1);
    snprintf(rows[v], sizeof rows[v], "%X  %s", v, v == 0 ? "None" : lat[0] ? lat : "(unnamed)");
    items[v] = rows[v];
  }
  snprintf(title, sizeof title, "Attribute of $%02X", CV.sel);
  v = choose_item(title, "For game code (0 = none)", items, ATTRIBUTE_COUNT, a, "Set");
  if (v < 0 || v == a) return;
  began = edit_begin();
  c64_char_set_attribute(cs, (size_t)CV.sel, v);
  if (edit_end(began, NULL)) {
    draw_title_row();
    draw_selected_entries(1);
    char_menus_update();
  }
}

static void name_attribute(void) {
  JNode *cs = cur_cs();
  const JNode *names = j_get(cs, "attributeNames"), *n = NULL;
  int a = c64_char_attribute(cs, (size_t)CV.sel), began;
  char name[40], title[40];
  char *utf8;
  if (a == 0) {
    set_status("Give this char an attribute first (Chars > Attribute...).");
    return;
  }
  if (names && names->type == J_ARRAY && (size_t)a < names->u.arr.n) n = names->u.arr.items[a];
  c64_to_latin1(n && n->type == J_STRING ? n->u.text.s : "", n ? n->u.text.len : 0, name,
                MAX_ATTRIBUTE_NAME + 1, 1);
  snprintf(title, sizeof title, "Name attribute %X", a);
  if (prompt_text(title, "Name (empty to clear)", name, MAX_ATTRIBUTE_NAME + 1, 1) != 1) return;
  utf8 = c64_from_latin1(name);
  if (!utf8) return;
  began = edit_begin();
  c64_charset_set_attribute_name(cs, a, utf8);
  free(utf8);
  if (edit_end(began, NULL)) draw_title_row();
}

/* ---- the charset */

static void set_mode(CharsetMode mode) {
  JNode *cs = cur_cs();
  size_t users = c64_maps_using_charset(app.project, cs);
  static const char *const names[] = {"hires", "multicolour", "ECM", "multicolour bitmap"};
  int began;
  if (mode == cur_mode()) return;
  if (c64_charset_size(cs) > CHARSET_SIZE && mode != CS_BITMAP) {
    message("Text modes hold 256 chars: trim the tiles to 256 to switch.");
    return;
  }
  if (users) {
    char msg[200];
    snprintf(msg, sizeof msg,
             "%lu screen%s use%s this charset and will show it in %s mode.%s\n"
             "You can undo this.",
             (unsigned long)users, users == 1 ? "" : "s", users == 1 ? "s" : "", names[mode],
             mode == CS_ECM ? "\nIn ECM, screen codes pick one of 64 chars and a background." : "");
    if (ask(msg, "Switch|Cancel") != 1) return;
  }
  began = edit_begin();
  if (c64_charset_set_mode(cs, mode) < 0) {
    undo_cancel(&app.undo);
    DisplayBeep(app.scr);
    return;
  }
  CV.ecm_target = -1;
  if (edit_end(began, NULL)) {
    clamp_selection();
    show_summary();
    after_set_change();
  }
}

static void resize_tiles(int trim) {
  JNode *cs = cur_cs();
  size_t size = c64_charset_size(cs), to;
  int began;
  if (cur_mode() != CS_BITMAP) return;
  to = trim ? c64_charset_trimmed_size(app.project, cs) : size + 256;
  if (to > MAX_BITMAP_TILES || to == size) {
    set_status(trim ? "No empty, unused tiles at the end to trim." : "Bitmap charsets hold up to 1024 tiles.");
    return;
  }
  began = edit_begin();
  if (c64_charset_resize(cs, to) == 0) set_status("Not enough memory.");
  if (edit_end(began, NULL)) {
    clamp_selection();
    show_summary();
    after_set_change();
  }
}

/* "Charset 2"-style names are the app's; the user renames after. */
void char_new_charset(void) {
  static const char *const starts[] = {"Blank", "PETSCII: upper case + graphics",
                                       "PETSCII: lower + upper case"};
  static const PetsciiSet sets[] = {PETSCII_NONE, PETSCII_UPPER, PETSCII_LOWER};
  int k;
  if (!app.project) return;
  if (!free_limit_ok((int)c64_count(app.project, "charsets"), "charsets")) return;
  k = choose_item("New charset", "Start with", starts, 3, 0, "Create");
  if (k < 0) return;
  if (c64_add_charset(app.project, NULL, sets[k]) <= 0) {
    set_status("Not enough memory for another charset.");
    return;
  }
  mark_dirty();
  open_charset((int)c64_count(app.project, "charsets") - 1);
}

static void duplicate_charset(void) {
  if (!free_limit_ok((int)c64_count(app.project, "charsets"), "charsets")) return;
  if (c64_duplicate_asset(app.project, "charsets", (size_t)CV.cs) <= 0) {
    set_status("Not enough memory to copy this charset.");
    return;
  }
  mark_dirty();
  open_charset(CV.cs + 1);
}

static void rename_charset(void) {
  JNode *cs = cur_cs();
  const JNode *nm = j_get(cs, "name");
  char name[64];
  char *utf8;
  int began;
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                sizeof name, 1);
  if (prompt_text("Rename charset", "Name", name, sizeof name, 0) != 1) return;
  utf8 = c64_from_latin1(name);
  if (!utf8) return;
  began = edit_begin();
  c64_set_text(cs, "name", utf8);
  free(utf8);
  if (edit_end(began, NULL)) draw_title_row();
}

static void charset_name(const JNode *cs, char *out, size_t size) {
  const JNode *nm = j_get(cs, "name");
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, out, size, 1);
}

static void delete_charset(void) {
  JNode *cs = cur_cs(), *list = j_get(app.project, "charsets");
  size_t users = c64_maps_using_charset(app.project, cs), n = c64_count(app.project, "charsets");
  char name[48], msg[200], id[64];
  long reassign = -1;
  int r;
  charset_name(cs, name, sizeof name);
  strncpy(id, id_of(cs), sizeof id - 1);
  id[sizeof id - 1] = 0;
  if (users == 0) {
    snprintf(msg, sizeof msg, "Delete the charset \"%s\"?\nThis cannot be undone.", name);
    if (ask(msg, "Delete|Keep it") != 1) return;
  } else if (n < 2) {
    snprintf(msg, sizeof msg,
             "\"%s\" is used by %lu screen%s.\nCreate another charset first, so those screens\n"
             "have one to use.",
             name, (unsigned long)users, users == 1 ? "" : "s");
    message(msg);
    return;
  } else {
    static char rows[64][48];
    const char *items[64];
    size_t i;
    int k = 0, pick;
    long index[64];
    for (i = 0; i < n && k < 64; i++) {
      if ((int)i == CV.cs) continue;
      charset_name(list->u.arr.items[i], rows[k], sizeof rows[k]);
      items[k] = rows[k];
      index[k++] = (long)i;
    }
    snprintf(msg, sizeof msg, "Delete \"%.24s\"?", name);
    {
      char label[64];
      snprintf(label, sizeof label, "Move its %lu screen%s to", (unsigned long)users,
               users == 1 ? "" : "s");
      pick = choose_item(msg, label, items, k, 0, "Move screens and delete");
    }
    if (pick < 0) return;
    reassign = index[pick];
  }
  r = c64_remove_charset(app.project, (size_t)CV.cs, reassign);
  if (r < 0) {
    message("Those screens use screen codes the other charset doesn't have.\n"
            "Choose a charset with as many chars.");
    return;
  }
  if (r == 0) {
    set_status("Not enough memory.");
    return;
  }
  undo_forget(&app.undo, id);
  mark_dirty();
  if (c64_count(app.project, "charsets") == 0) {
    CV.cs = 0;
    page_show(PAGE_PROJECT);
    return;
  }
  if (CV.cs > 0 && (size_t)CV.cs >= c64_count(app.project, "charsets")) CV.cs--;
  CV.sel = 0;
  CV.sheet_top = 0;
  page_show(PAGE_CHARS);
}

static void next_charset(int delta) {
  int n = (int)c64_count(app.project, "charsets");
  if (n < 2) {
    set_status("This project has one charset.");
    return;
  }
  open_charset(((CV.cs + delta) % n + n) % n);
}

/* ---- events */

/* Narrow screens: the editor or the sheet. */
static void toggle_view(void) {
  if (!L.narrow) return;
  CV.sheet_view = !CV.sheet_view;
  char_page_draw();
  if (CV.sheet_view) set_status("Click a char, then again to edit it.");
  else show_summary();
}

void char_page_button(UWORD code, WORD x, WORD y) {
  int hit;
  if (code == SELECTDOWN || code == MENUDOWN) ws_tip_dismiss();
  update_rmb_trap(x, y);
  switch (code) {
    case SELECTUP:
    case MENUUP:
      stroke_end();
      update_rmb_trap(x, y);
      return;
    case MENUDOWN:
      if (app.rmb_trapped && !CV.stroking) stroke_start(0, x, y);
      return;
    case SELECTDOWN: break;
    default: return;
  }
  if (CV.stroking) return;
  {
    int gx, gy;
    if (grid_cell(x, y, &gx, &gy)) {
      stroke_start(CV.tool == TOOL_ERASE ? 0 : cur_pen(), x, y);
      return;
    }
  }
  hit = hit_at(x, y);
  if (hit < HIT_SHEET) return;
  if (hit >= H_RAIL && hit < H_RAIL + RAIL_COUNT) {
    int r = hit - H_RAIL;
    if (r == RAIL_DRAW) set_tool(TOOL_DRAW);
    else if (r == RAIL_ERASE) set_tool(TOOL_ERASE);
    else if (r == RAIL_FILL) set_tool(TOOL_FILL);
    else transform(r);
    if (r != RAIL_ROTATE || !cur_mc()) set_status(tools[r].name);
    return;
  }
  if (hit >= H_COLOR && hit < H_COLOR + 16) {
    pick_color(hit - H_COLOR);
    return;
  }
  if (hit >= H_PEN && hit < H_PEN + 4) {
    if (hit - H_PEN < pen_count()) choose_pen(hit - H_PEN);
    return;
  }
  if (hit >= H_ECM && hit < H_ECM + 4) {
    choose_ecm_target(hit - H_ECM);
    return;
  }
  switch (hit) {
    case H_MODE_HI: set_char_mc(0); break;
    case H_MODE_MC: set_char_mc(1); break;
    case H_DATA:
      CV.hex = !CV.hex;
      draw_data();
      break;
    case H_SHEET: {
      int e = sheet_hit(x, y);
      /* narrow screens: the chosen char again opens it in the editor */
      if (e >= 0 && L.narrow && !CV.swapping && is_selected(e)) toggle_view();
      else if (e >= 0) pick_entry(e);
      break;
    }
    case H_VIEW: toggle_view(); break;
    case H_PAGE_UP:
    case H_PAGE_DOWN:
      CV.sheet_top += hit == H_PAGE_UP ? -L.vis_rows : L.vis_rows;
      /* keep the selection on the page shown */
      CV.sel = CV.sheet_top * L.cols + CV.sel % (L.vis_rows * L.cols);
      if (CV.sel >= count()) CV.sel = count() - 1;
      {
        char t[40];
        int last = (CV.sheet_top + L.vis_rows) * L.cols - 1;
        snprintf(t, sizeof t, "Tiles $%03X-$%03X", CV.sheet_top * L.cols,
                 last < count() ? last : count() - 1);
        set_status(t);
      }
      char_page_draw();
      break;
    case H_SET: next_charset(1); break;
    case H_UNDO: do_undo(0); break;
    case H_REDO: do_undo(1); break;
    case H_ATTR: choose_attribute(); break;
  }
}

void char_page_move(WORD x, WORD y) {
  update_rmb_trap(x, y);
  stroke_move(x, y);
  tip_track(x, y);
}

void char_page_key(UWORD raw, UWORD qual) {
  int shift = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
  int row = cur_mode() == CS_ECM ? 64 : L.cols;
  ws_tip_dismiss();
  if (!cur_cs()) return;
  if (trace_char_key(raw, qual, &char_trace)) {
    draw_grid();
    trace_show_status();
    char_menus_update();
    return;
  }
  switch (raw) {
    case 0x4f: /* left */
      if (shift) transform(RAIL_LEFT);
      else select_char(CV.sel - 1);
      break;
    case 0x4e: /* right */
      if (shift) transform(RAIL_RIGHT);
      else select_char(CV.sel + 1);
      break;
    case 0x4c: /* up */
      if (shift) transform(RAIL_UP);
      else if (row < count()) select_char(CV.sel - row);
      break;
    case 0x4d: /* down */
      if (shift) transform(RAIL_DOWN);
      else if (row < count()) select_char(CV.sel + row);
      break;
    case 0x7a: /* wheel: over the sheet a row at a time, else a char; no
                  wrapping round, so a spin stops at the ends */
    case 0x7b: {
      int dir = raw == 0x7a ? -1 : 1, step = 1, to;
      if (sheet_shown() && app.win->MouseY >= L.sh_y - 4 && row < count()) step = row;
      to = CV.sel + dir * step;
      if (to >= 0 && to < count()) select_char(to);
      break;
    }
  }
}

void char_page_vanilla(UWORD ch, UWORD qual) {
  (void)qual;
  ws_tip_dismiss();
  if (!cur_cs()) return;
  switch (ch) {
    case 9: toggle_view(); break;
    case 'd': set_tool(TOOL_DRAW); break;
    case 'e': set_tool(TOOL_ERASE); break;
    case 'f': set_tool(TOOL_FILL); break;
    case 'r': transform(RAIL_ROTATE); break;
    case 'h': transform(RAIL_FLIP_H); break;
    case 'v': transform(RAIL_FLIP_V); break;
    case 'i': transform(RAIL_INVERT); break;
    case 'm': set_char_mc(!cur_mc()); break;
    case 's': start_swap(); break;
    case 'a': choose_attribute(); break;
    case 'g':
      CV.no_minor = !CV.no_minor;
      draw_grid();
      set_status(CV.no_minor ? "Fine grid lines off (G shows them)."
                             : "Fine grid lines on (G hides them).");
      break;
    case '1':
    case '2':
    case '3':
    case '4':
      if (ch - '1' < pen_count()) choose_pen(ch - '1');
      break;
  }
}

int char_page_escape(void) {
  if (!CV.swapping) return 0;
  CV.swapping = 0;
  show_summary();
  draw_chars();
  return 1;
}

void char_page_tick(void) { ws_tip_tick(); }

void char_page_menu(int id) {
  ws_tip_dismiss();
  if (!cur_cs()) return;
  if (id >= M_TR_LOAD && id <= M_TR_PIN_BRUSH) {
    if (trace_char_menu(id, &char_trace, cur_cs(), CV.sel)) {
      if (id == M_TR_PIN) trace_stale();
      draw_grid();
      trace_show_status();
      char_menus_update();
    }
    return;
  }
  switch (id) {
    case M_UNDO: do_undo(0); break;
    case M_REDO: do_undo(1); break;
    case M_COPY: copy_char(); break;
    case M_PASTE: paste_char(); break;
    case M_CH_SWAP: start_swap(); break;
    case M_CH_ATTRIBUTE: choose_attribute(); break;
    case M_CH_NAME_ATTRIBUTE: name_attribute(); break;
    case M_CH_SHOW_ATTRIBUTES: draw_chars(); break;
    case M_CS_HIRES:
    case M_CS_MULTICOLOR:
    case M_CS_ECM:
    case M_CS_BITMAP: set_mode((CharsetMode)(id - M_CS_HIRES)); break;
    case M_CS_ADD_TILES:
      if (pro_gate("Bitmap charsets past 256 tiles")) resize_tiles(0);
      break;
    case M_CS_TRIM_TILES: resize_tiles(1); break;
    case M_CS_NEW: char_new_charset(); break;
    case M_CS_DUP: duplicate_charset(); break;
    case M_CS_RENAME: rename_charset(); break;
    case M_CS_DELETE: delete_charset(); break;
    case M_CH_PETSCII_UPPER: fill_all(PETSCII_UPPER); break;
    case M_CH_PETSCII_LOWER: fill_all(PETSCII_LOWER); break;
    case M_CH_CLEAR_ALL: fill_all(PETSCII_NONE); break;
  }
}

static void enable(int menu, int item, int on) {
  if (on) OnMenu(app.win, FULLMENUNUM(menu, item, NOSUB));
  else OffMenu(app.win, FULLMENUNUM(menu, item, NOSUB));
}

void char_menus_update(void) {
  int on = app.page == PAGE_CHARS && app.project && cur_cs(), m, big, i;
  if (!app.win || !app.menus) return;
  if (!on) {
    OffMenu(app.win, FULLMENUNUM(MENU_CHARS, NOITEM, NOSUB));
    /* the project page can still make a charset */
    if (app.page == PAGE_PROJECT && app.project) {
      OnMenu(app.win, FULLMENUNUM(MENU_CHARSET, NOITEM, NOSUB));
      for (i = 0; i <= ITEM_CS_DELETE; i++) enable(MENU_CHARSET, i, i == ITEM_CS_NEW);
    } else {
      OffMenu(app.win, FULLMENUNUM(MENU_CHARSET, NOITEM, NOSUB));
    }
    return;
  }
  trace_menu_target(NULL, cur_cs(),
                    char_trace.n && trace_ch == CV.sel && char_trace.spots[char_trace.index].pinned);
  trace_menus_update();
  m = cur_mode();
  big = c64_charset_size(cur_cs()) > CHARSET_SIZE;
  OnMenu(app.win, FULLMENUNUM(MENU_EDIT, NOITEM, NOSUB));
  OnMenu(app.win, FULLMENUNUM(MENU_CHARS, NOITEM, NOSUB));
  OnMenu(app.win, FULLMENUNUM(MENU_CHARSET, NOITEM, NOSUB));
  enable(MENU_EDIT, ITEM_COPY, 1);
  enable(MENU_EDIT, ITEM_PASTE, CV.has_clip);
  enable(MENU_CHARS, ITEM_CH_NAME_ATTRIBUTE, c64_char_attribute(cur_cs(), (size_t)CV.sel) != 0);
  for (i = 0; i < 4; i++) enable(MENU_CHARSET, ITEM_CS_MODE + i, i != m && (i == CS_BITMAP || !big));
  enable(MENU_CHARSET, ITEM_CS_ADD_TILES,
         m == CS_BITMAP && c64_charset_size(cur_cs()) < MAX_BITMAP_TILES);
  enable(MENU_CHARSET, ITEM_CS_TRIM_TILES,
         m == CS_BITMAP && c64_charset_trimmed_size(app.project, cur_cs()) < c64_charset_size(cur_cs()));
  for (i = ITEM_CS_PETSCII_UPPER; i <= ITEM_CS_DELETE; i++) enable(MENU_CHARSET, i, 1);
}

/* ---- the CD32 pad */

int char_page_pad_grid(PadGrid *g) {
  if (!cur_cs() || !edit_shown()) return 0;
  G.mc = cur_mc();
  g->x0 = G.gx;
  g->y0 = G.gy;
  g->sx = (WORD)(G.mc ? 2 * G.cw : G.cw);
  g->sy = G.ch;
  g->cols = G.mc ? 4 : 8;
  g->rows = 8;
  return 1;
}

void char_page_pad_pen(int dir) {
  int n = pen_count();
  if (!cur_cs()) return;
  choose_pen(((*pen_store() + dir) % n + n) % n);
}
