/*
 * The Sprite Worksheet (the app's editor/sprite/sprite-designer.tsx): one
 * sprite of a set at a time.
 *
 *   left:   sprite name, mode, pens, palette, preview with X/Y expand
 *   middle: tool rail, the 24x21 grid with byte and row labels, data bytes
 *   bottom: the set's sprites, Add; title row: animation, undo, redo
 *
 * The left mouse button draws with the tool, the right one erases over the
 * grid (it opens the menus everywhere else). Every edit goes through undo.
 */
#include <devices/inputevent.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/bitmap.h"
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
#define SV (app.sv)

enum { SP_TOOL_DRAW, SP_TOOL_ERASE, SP_TOOL_FILL };

/* the rail, top to bottom */
enum {
  RAIL_DRAW,
  RAIL_ERASE,
  RAIL_FILL,
  RAIL_FLIP_H,
  RAIL_FLIP_V,
  RAIL_UP,
  RAIL_DOWN,
  RAIL_LEFT,
  RAIL_RIGHT,
  RAIL_INVERT,
  RAIL_CLEAR,
  RAIL_COUNT,
  RAIL_DETAILS = RAIL_COUNT /* narrow screens only */
};

/* clickable areas (HIT_SHEET and up) */
enum {
  H_MODE_HI = HIT_SHEET,
  H_MODE_MC,
  H_X2,
  H_Y2,
  H_BG,
  H_DATA,
  H_ADD,     /* the strip: H_ADD..H_STRIP_R */
  H_STRIP_L,
  H_STRIP_R,
  H_UNDO,    /* the title row: H_UNDO..H_SET */
  H_REDO,
  H_ANIM,
  H_EDIT,
  H_PLAY,
  H_RENAME,
  H_ADELETE,
  H_DONE,
  H_SET,
  H_SPEED_DN, /* the animation panel: H_SPEED_DN..H_FR_DOWN */
  H_SPEED_UP,
  H_LOOP,
  H_PINGPONG,
  H_FR_LEFT,
  H_FR_REMOVE,
  H_FR_RIGHT,
  H_FR_UP,
  H_FR_DOWN,
  H_PEN = HIT_SHEET + 30,    /* + pen value */
  H_COLOR = HIT_SHEET + 40,  /* + C64 colour */
  H_RAIL = HIT_SHEET + 60,   /* + RAIL_* */
  H_FRAME = HIT_SHEET + 72,  /* + frame shown (up to MAX_SHOWN_FRAMES) */
  H_THUMB = HIT_SHEET + 100, /* + sprite index */
  H_LAST = HIT_SHEET + 499
};

#define GID_SPRITE_NAME 20
#define MAX_SHOWN_FRAMES 27
#define MAX_FRAMES 256

static const WsTool tools[RAIL_COUNT + 1] = {
    {{".....##", "....###", "...###.", "..###..", ".###...", "##.....", "#......"}, "Draw (D)", 0},
    {{".......", "...####", "..#..##", ".#..##.", "####.#.", "#..##..", "####..."},
     "Erase (E, or the right button)", 0},
    {{"..#....", ".#.#...", "#...#..", ".#...#.", "..#.##.", "...#.#.", ".....#."}, "Fill (F)", 0},
    {{"...#...", "#.....#", "##.#.##", "###.###", "##.#.##", "#.....#", "...#..."},
     "Flip horizontally (H)", 1},
    {{"#######", ".#####.", "..###..", "#.#.#.#", "..###..", ".#####.", "#######"},
     "Flip vertically (V)", 0},
    {{"...#...", "..###..", ".#####.", "...#...", "...#...", "...#...", "......."},
     "Shift up, wrapping (Shift+cursor up)", 1},
    {{".......", "...#...", "...#...", "...#...", ".#####.", "..###..", "...#..."},
     "Shift down, wrapping (Shift+cursor down)", 0},
    {{".......", "..#....", ".##....", "#######", ".##....", "..#....", "......."},
     "Shift left, wrapping (Shift+cursor left)", 0},
    {{".......", "....#..", "....##.", "#######", "....##.", "....#..", "......."},
     "Shift right, wrapping (Shift+cursor right)", 0},
    {{"#######", "#...###", "#...###", "#...###", "#...###", "#...###", "#######"}, "Invert (I)", 1},
    {{"..###..", "#######", ".#####.", ".#.#.#.", ".#.#.#.", ".#.#.#.", "..###.."},
     "Clear the sprite", 0},
    {{"#######", "#.#.#.#", "#######", "#.#.#.#", "#######", ".......", "#######"},
     "Pens and colours (P)", 1},
};

static WsRail rail;
static WsGrid G;
/* where draw_strip put the add button, for its tooltip */
static WORD add_y0;

/* ---- layout */

typedef struct SpLayout {
  WORD x0, y0, x1, y1, status_y, content_y, lh;
  WORD unit;  /* screen lines per C64 pixel in previews */
  WORD left_w;
  WORD name_y, mode_y, pens_y, pen_h, pal_y, pal_cw, pal_ch, chips_y, prev_y, prev_h;
  WORD rail_x, rail_y, rail_w, rail_h;
  WORD rows_x;              /* row numbers */
  WORD gx, gy, cw, ch;      /* grid origin and cell size (hires columns) */
  WORD data_x, data_w;      /* 0 width: no room for the data bytes */
  WORD strip_y, thumb_w, thumb_h;
  /* narrow screens: the left column's things take the middle in turn */
  int narrow;
  WORD lx, left_bottom;   /* where the left column goes */
  WORD pc_x, pc_w, pc_h;  /* the column of pen swatches beside the grid */
} SpLayout;

static struct Gadget *g_name;
static char name_seen[256];

static JNode *cur_set(void) {
  JNode *sets = j_get(app.project, "spriteSets");
  if (!sets || sets->type != J_ARRAY || SV.set < 0 || (size_t)SV.set >= sets->u.arr.n) {
    return NULL;
  }
  return sets->u.arr.items[SV.set];
}

static JNode *cur_sprite(void) { return c64_sprite_at(cur_set(), (size_t)SV.sprite); }

static const char *id_of(const JNode *n) {
  const JNode *id = j_get(n, "id");
  return id && id->type == J_STRING ? id->u.text.s : "";
}

static int cur_mc(void) { return c64_sprite_mc(cur_sprite()); }

/* Tracing paper: the selected sprite's, over its 24 x 21 pixels. */
static WsTrace trace_wt;

static TraceTarget trace_target(void) {
  TraceTarget t;
  t.id = id_of(cur_sprite());
  t.w = 24;
  t.h = 21;
  return t;
}

static int *cur_pen(void) { return cur_mc() ? &SV.pen_mc : &SV.pen_hires; }

/* What the page shows: on narrow screens the left column's things and the
   grid take the middle in turn, and the animation panel replaces both. */
static SpLayout L;
static int left_shown(void) { return !L.narrow || (SV.details && !SV.anim_edit); }
static int grid_shown(void) { return !SV.anim_edit && !(L.narrow && SV.details); }

/* Keeps the selection inside the set after any change. */
static void clamp_selection(void) {
  size_t n_sets = c64_count(app.project, "spriteSets"), n;
  JNode *anims;
  if (SV.set < 0 || (size_t)SV.set >= n_sets) SV.set = n_sets ? (int)n_sets - 1 : 0;
  n = c64_sprite_count(cur_set());
  if (SV.sprite < 0 || (size_t)SV.sprite >= n) SV.sprite = n ? (int)n - 1 : 0;
  anims = c64_animations(cur_set());
  if (!anims || SV.anim >= (int)anims->u.arr.n) {
    SV.anim = -1;
    SV.playing = 0;
  }
  if (SV.anim < 0 || c64_sprite_count(cur_set()) == 0) SV.anim_edit = 0;
  if (SV.pen_hires > 1) SV.pen_hires = 1;
}

void sprite_view_reset(void) {
  memset(&app.sv, 0, sizeof app.sv);
  SV.pen_hires = 1;
  SV.pen_mc = 2;
  SV.anim = -1;
  SV.bg = -1;
}

#define wide ws_wide

static void layout(void) {
  struct RastPort *rp = RP;
  WORD avail_w, avail_h, header_h, strip_h, ch, rows_w;
  page_frame(&L.x0, &L.y0, &L.x1, &L.y1, &L.status_y);
  L.lh = line_height();
  L.unit = (WORD)(app.tall ? 2 : 1);
  L.content_y = (WORD)(L.y0 + rp->TxHeight + 14);

  /* left column; narrow screens (low resolution) have no room for it
     beside the grid */
  L.left_w = (WORD)(text_width("Multicolour 1 \267 Light") + wide(L.lh) + 10);
  L.narrow = L.x1 - L.x0 < L.left_w + 12 + 24 * 6 + 60;
  L.content_y = ws_content_y(L.narrow, L.y0);
  L.lx = L.x0;
  L.left_bottom = (WORD)(L.status_y - 4);
  L.name_y = L.content_y;
  L.mode_y = (WORD)(L.name_y + L.lh + 6);
  L.pens_y = (WORD)(L.mode_y + L.lh + 6);
  L.pen_h = (WORD)(L.lh + 1);
  L.pal_cw = (WORD)(L.left_w / 8);
  L.pal_ch = (WORD)((LONG)L.pal_cw * 100 / app.aspect_x100);
  if (L.pal_ch > L.lh) L.pal_ch = L.lh;
  if (L.pal_ch < 6) L.pal_ch = 6;
  L.pal_y = (WORD)(L.pens_y + 4 * L.pen_h + 6);
  L.chips_y = (WORD)(L.pal_y + 2 * L.pal_ch + 6);
  L.prev_y = (WORD)(L.chips_y + L.lh + 4);

  /* the strip of sprites along the bottom */
  L.thumb_h = (WORD)(SPRITE_HEIGHT * L.unit + 4);
  L.thumb_w = (WORD)(wide((WORD)(SPRITE_WIDTH * L.unit)) / 1 + 4);
  strip_h = (WORD)(L.thumb_h + 4);
  L.strip_y = (WORD)(L.status_y - 6 - strip_h);

  /* the grid: square cells, as big as fit */
  header_h = L.lh;
  rows_w = text_width("21") + 6;
  L.rail_x = L.narrow ? L.x0 : (WORD)(L.x0 + L.left_w + 12);
  L.gy = (WORD)(L.content_y + header_h);
  avail_h = (WORD)(L.strip_y - 6 - L.gy);
  ch = (WORD)(avail_h / SPRITE_HEIGHT);
  L.rail_h = (WORD)((ch * SPRITE_HEIGHT) / (RAIL_COUNT + 2));
  if (L.rail_h > L.lh + 4) L.rail_h = (WORD)(L.lh + 4);
  if (L.rail_h < 9) L.rail_h = 9;
  L.rail_w = (WORD)(wide((WORD)(L.rail_h - 2)) + 2);
  L.rail_y = L.gy;
  L.rows_x = (WORD)(L.rail_x + L.rail_w + 6);
  if (L.narrow) {
    /* pen swatches beside the rail; the left column takes the middle
       when asked for (P) */
    L.pc_x = (WORD)(L.rail_x + L.rail_w + 4);
    L.pc_h = (WORD)(L.lh + 2);
    L.pc_w = wide(L.pc_h);
    L.rows_x = (WORD)(L.pc_x + L.pc_w + 6);
    L.lx = (WORD)(L.rail_x + L.rail_w + 8);
    L.left_w = (WORD)(L.x1 - L.lx);
    L.left_bottom = (WORD)(L.strip_y - 6);
    L.name_y = L.content_y;
    L.mode_y = (WORD)(L.name_y + L.lh + 6);
    L.pens_y = (WORD)(L.mode_y + L.lh + 6);
    L.pal_cw = (WORD)(L.left_w / 8);
    L.pal_ch = (WORD)((LONG)L.pal_cw * 100 / app.aspect_x100);
    if (L.pal_ch > L.lh) L.pal_ch = L.lh;
    if (L.pal_ch < 6) L.pal_ch = 6;
    L.pal_y = (WORD)(L.pens_y + 4 * L.pen_h + 6);
    L.chips_y = (WORD)(L.pal_y + 2 * L.pal_ch + 6);
    L.prev_y = (WORD)(L.chips_y + L.lh + 4);
  }
  L.prev_h = (WORD)(SPRITE_HEIGHT * 2 * L.unit + 8);
  if (L.prev_y + L.prev_h > L.left_bottom) L.prev_h = (WORD)(L.left_bottom - L.prev_y);
  L.gx = (WORD)(L.rows_x + rows_w);
  avail_w = (WORD)(L.x1 - L.gx);
  while (ch > 2 && wide(ch) * SPRITE_WIDTH > avail_w) ch--;
  if (ch < 2) ch = 2;
  L.ch = ch;
  L.cw = wide(ch);
  if (L.cw < 2) L.cw = 2;
  /* the data bytes, if they fit beside the grid at a readable size */
  L.data_x = (WORD)(L.gx + L.cw * SPRITE_WIDTH + 10);
  L.data_w = (WORD)(3 * (text_width("$FF") + 8));
  if (L.ch < rp->TxHeight || L.data_x + L.data_w > L.x1) L.data_w = 0;

  rail.tools = tools;
  rail.n = L.narrow ? RAIL_COUNT + 1 : RAIL_COUNT;
  rail.x = L.rail_x;
  rail.y = L.rail_y;
  rail.w = L.rail_w;
  rail.h = L.rail_h;
  rail.bottom = (WORD)(L.gy + SPRITE_HEIGHT * L.ch);
  rail.hit_base = H_RAIL;

  G.w = SPRITE_WIDTH;
  G.h = SPRITE_HEIGHT;
  G.bytes_per_row = 3;
  G.heavy_rows = 7;
  G.heavy_cols = 8;
  G.row_first = 1;
  G.gx = L.gx;
  G.gy = L.gy;
  G.cw = L.cw;
  G.ch = L.ch;
  G.rows_x = L.rows_x;
  G.label_h = L.lh;
  G.data_x = L.data_x;
  G.data_w = L.data_w;
}

/* ---- colours of things */

/* C64 colour (or -1) of the hires pixel (hx, y) of a sprite. */
static int pixel_color(const JNode *set, const JNode *sprite, int hx, int y) {
  const uint8_t *d = c64_sprite_data(sprite);
  int mc, v;
  if (!d) return -1;
  mc = c64_sprite_mc(sprite);
  v = bm_get(d, SPRITE_SHAPE, mc, mc ? hx >> 1 : hx, y);
  if (!v) return -1;
  if (!j_is_string(j_get(sprite, "mode"), "multicolor")) return (int)c64_int(sprite, "color", 0);
  if (v == 1) return (int)c64_int(set, "multicolor1", 0);
  if (v == 3) return (int)c64_int(set, "multicolor2", 0);
  return (int)c64_int(sprite, "color", 0);
}

/* The other half of the selected sprite's overlay pair, drawn faded. */
static JNode *pair_other(int *other_on_top) {
  JNode *set = cur_set();
  long k = c64_overlay_of(set, (size_t)SV.sprite);
  if (k >= 0) {
    *other_on_top = 1;
    return c64_sprite_at(set, (size_t)k);
  }
  k = c64_overlay_base(set, (size_t)SV.sprite);
  *other_on_top = 0;
  return k >= 0 ? c64_sprite_at(set, (size_t)k) : NULL;
}

/* ---- the grid */

/* The faded partner of the selected sprite, worked out once per redraw. */
static JNode *cell_other;

static int grid_color(int hx, int y) { return pixel_color(cur_set(), cur_sprite(), hx, y); }

static int grid_other(int hx, int y) { return pixel_color(cur_set(), cell_other, hx, y); }

/* The grid's view of the selected sprite, before drawing on it. */
static void prepare_cells(void) {
  G.mc = cur_mc();
  G.data = c64_sprite_data(cur_sprite());
  G.color = grid_color;
  cell_other = pair_other(&G.other_on_top);
  G.other = cell_other ? grid_other : NULL;
  G.bg = SV.bg;
  G.no_minor = SV.no_minor;
  G.hex = SV.hex;
  {
    TraceTarget t = trace_target();
    G.trace = cur_sprite() && trace_grid(&trace_wt, &t, G.gx, G.gy, G.cw, G.ch, 24, 21) ? &trace_wt : NULL;
    G.trace_empty = -1;
  }
}

static void draw_cell(int hx, int y) {
  if (cur_sprite() && grid_shown()) ws_grid_cell(&G, hx, y);
}

static void draw_grid(void) {
  if (!grid_shown()) return;
  prepare_cells();
  if (cur_sprite()) ws_grid_draw(&G);
}

/* ---- data bytes beside the grid */

static void draw_data_row(int y) {
  if (grid_shown()) ws_data_row(&G, y);
}

static void draw_data(void) {
  if (!grid_shown()) return;
  prepare_cells();
  ws_data_draw(&G, H_DATA);
}

/* ---- sprite images (preview, strip) */

/* The sprite (or animation frame) the preview shows. */
static JNode *preview_sprite(void) {
  JNode *set = cur_set();
  if (SV.playing && SV.anim >= 0) {
    long seq[512];
    size_t n = c64_animation_sequence(set, (size_t)SV.anim, seq, 512);
    if (n > 512) n = 512;
    if (n) {
      long k = seq[SV.anim_step % (int)n];
      if (k >= 0) return c64_sprite_at(set, (size_t)k);
    }
  }
  {
    long base = c64_overlay_base(set, (size_t)SV.sprite);
    return c64_sprite_at(set, base >= 0 ? (size_t)base : (size_t)SV.sprite);
  }
}

static void draw_preview(void) {
  JNode *set = cur_set(), *s = preview_sprite();
  WORD x0 = L.lx, x1 = (WORD)(L.lx + L.left_w), y0 = L.prev_y, y1 = (WORD)(L.prev_y + L.prev_h);
  WORD sx, sy, w, h;
  ULONG bg = SV.bg < 0 ? (ULONG)PEN_C64(6) : (ULONG)PEN_C64(SV.bg);
  if (!left_shown() || L.prev_h < SPRITE_HEIGHT * L.unit + 4) return;
  draw_fill(x0, y0, x1, y1, PEN_C64(14));
  draw_fill((WORD)(x0 + 3), (WORD)(y0 + 3), (WORD)(x1 - 3), (WORD)(y1 - 3), bg);
  if (!s) return;
  sy = L.unit;
  sx = wide(L.unit);
  if (sx < 1) sx = 1;
  if (c64_flag(s, "expandX")) sx = (WORD)(sx * 2);
  if (c64_flag(s, "expandY")) sy = (WORD)(sy * 2);
  w = (WORD)(sx * SPRITE_WIDTH);
  h = (WORD)(sy * SPRITE_HEIGHT);
  /* expanded sprites may not fit the box on small screens: clip by halving */
  while ((w > x1 - x0 - 8 || h > y1 - y0 - 8) && (sx > 1 || sy > 1)) {
    if (sx > 1) sx = (WORD)(sx / 2);
    if (sy > 1) sy = (WORD)(sy / 2);
    w = (WORD)(sx * SPRITE_WIDTH);
    h = (WORD)(sy * SPRITE_HEIGHT);
  }
  ws_sprite_image(set, s, (WORD)((x0 + x1 - w) / 2), (WORD)((y0 + y1 - h) / 2), sx, sy, 1, bg);
}

/* ---- the left column */

static const char *pen_label(int value, char *buf, size_t size) {
  JNode *set = cur_set(), *s = cur_sprite();
  int mc = cur_mc();
  if (value == 0) {
    /* what shows through: chosen like the Character Worksheet's background */
    if (SV.bg < 0) return "Background \267 paper";
    snprintf(buf, size, "Background \267 %s", c64_color_names[SV.bg & 15]);
    return buf;
  }
  if (!mc || value == 2) {
    snprintf(buf, size, "Sprite colour \267 %s", c64_color_names[c64_int(s, "color", 0) & 15]);
  } else {
    snprintf(buf, size, "Multicolour %d \267 %s", value == 1 ? 1 : 2,
             c64_color_names[c64_int(set, value == 1 ? "multicolor1" : "multicolor2", 0) & 15]);
  }
  return buf;
}

static int pen_color(int value) {
  JNode *set = cur_set(), *s = cur_sprite();
  if (value == 0) return SV.bg;
  if (!cur_mc() || value == 2) return (int)c64_int(s, "color", 0) & 15;
  return (int)c64_int(set, value == 1 ? "multicolor1" : "multicolor2", 0) & 15;
}

#define draw_toggle ws_toggle

/* Narrow screens: the pens as a column of swatches beside the grid. */
static void draw_pen_column(void) {
  int n = cur_mc() ? 4 : 2, v, pen = *cur_pen();
  remove_hits(H_PEN, H_PEN + 3);
  draw_fill((WORD)(L.pc_x - 2), L.gy, (WORD)(L.pc_x + L.pc_w + 2),
            (WORD)(L.gy + 4 * (L.pc_h + 4)), PEN_PAPER);
  for (v = 0; v < n; v++) {
    WORD y = (WORD)(L.gy + v * (L.pc_h + 4)), x1 = (WORD)(L.pc_x + L.pc_w - 1);
    WORD y1 = (WORD)(y + L.pc_h - 1);
    int c = pen_color(v);
    if (c >= 0) draw_fill(L.pc_x, y, x1, y1, (ULONG)PEN_C64(c));
    else draw_stipple(L.pc_x, y, x1, y1, PEN_RULE_SOFT, PEN_PAPER);
    draw_frame(L.pc_x, y, x1, y1, PEN_RULE);
    if (v == pen) {
      draw_frame((WORD)(L.pc_x - 1), (WORD)(y - 1), (WORD)(x1 + 1), (WORD)(y1 + 1), PEN_PRIMARY);
      draw_frame((WORD)(L.pc_x - 2), (WORD)(y - 2), (WORD)(x1 + 2), (WORD)(y1 + 2), PEN_PRIMARY);
    }
    add_hit(L.pc_x, y, x1, y1, H_PEN + v);
  }
}

static void draw_pens(void) {
  if (!left_shown()) {
    if (L.narrow && grid_shown()) draw_pen_column();
    return;
  }
  WsPen pens[4];
  int mc = cur_mc(), n = mc ? 4 : 2, v;
  for (v = 0; v < n; v++) {
    const char *l = pen_label(v, pens[v].label, sizeof pens[v].label);
    if (l != pens[v].label) snprintf(pens[v].label, sizeof pens[v].label, "%s", l);
    pens[v].color = pen_color(v);
  }
  ws_pens_draw(L.lx, (WORD)(L.lx + L.left_w), L.pens_y, L.pen_h, pens, n, *cur_pen(), H_PEN, 4);
}

static void draw_palette(void) {
  if (!left_shown()) return;
  ws_palette_draw(L.lx, L.pal_y, L.pal_cw, L.pal_ch, pen_color(*cur_pen()), 16, H_COLOR);
}

static void draw_title_row(void);

static void draw_left(void) {
  JNode *s = cur_sprite();
  WORD x0 = L.lx, x1 = (WORD)(L.lx + L.left_w), half = (WORD)(L.left_w / 2), cw;
  int mc = cur_mc(), long_labels = text_width("Single colour") + 8 < half;
  if (!left_shown()) {
    draw_pens(); /* the swatch column, if the grid shows */
    draw_title_row();
    return;
  }
  remove_hits(H_MODE_HI, H_BG);
  draw_fill(x0, L.content_y, x1, L.left_bottom, PEN_PAPER);
  draw_toggle(x0, L.mode_y, (WORD)(x0 + half - 2), long_labels ? "Single colour" : "Single",
              !mc, H_MODE_HI);
  draw_toggle((WORD)(x0 + half + 2), L.mode_y, x1, long_labels ? "Multi-colour" : "Multi", mc,
              H_MODE_MC);
  draw_pens();
  draw_palette();
  /* preview chips */
  cw = (WORD)((L.left_w - 4) / 2);
  draw_toggle(x0, L.chips_y, (WORD)(x0 + cw), "X\3272", s && c64_flag(s, "expandX"), H_X2);
  draw_toggle((WORD)(x0 + cw + 4), L.chips_y, x1, "Y\3272", s && c64_flag(s, "expandY"), H_Y2);
  draw_preview();
  /* the fill above went over the name gadget, and the title shows the index */
  if (g_name) RefreshGList(g_name, app.win, NULL, 1);
  draw_title_row();
}

/* ---- the rail */

static int tool_on(int i) {
  if (i == RAIL_DETAILS) return SV.details;
  return (i == RAIL_DRAW && SV.tool == SP_TOOL_DRAW) || (i == RAIL_ERASE && SV.tool == SP_TOOL_ERASE) ||
         (i == RAIL_FILL && SV.tool == SP_TOOL_FILL);
}

static void draw_rail(void) {
  if (!SV.anim_edit) ws_rail_draw(&rail, tool_on);
}

/* ---- the strip of sprites and the title row */

/* The strip scrolls to keep the selected sprite in view; its < and >
   (and the cursor keys) step the selection one sprite. */
/* The add button's label: "+ Add", or just "+" if that fits one more
   sprite in the strip. */
static const char *add_label(void) {
  WORD arrow = wide(L.lh), stride = (WORD)(L.thumb_w + 4);
  WORD room = (WORD)(L.x1 - (L.rail_x + arrow + 4) - 8 - arrow);
  WORD full = (WORD)(room - text_width("+ Add") - 16), small = (WORD)(room - text_width("+") - 16);
  return full / stride < small / stride ? "+" : "+ Add";
}

static int strip_capacity(WORD *first_x, WORD *add_x) {
  WORD add_w = (WORD)(text_width(add_label()) + 16), arrow = wide(L.lh);
  WORD room;
  *first_x = (WORD)(L.rail_x + arrow + 4);
  *add_x = (WORD)(L.x1 - add_w);
  room = (WORD)(*add_x - 8 - arrow - *first_x);
  return room > 0 ? room / (L.thumb_w + 4) : 0;
}

static void draw_strip(void) {
  JNode *set = cur_set();
  WORD first_x, add_x, y = L.strip_y, x, arrow = wide(L.lh);
  WORD ty = (WORD)(y + (L.thumb_h - RP->TxHeight) / 2);
  int cap = strip_capacity(&first_x, &add_x), n = (int)c64_sprite_count(set), i;
  remove_hits(H_THUMB, H_LAST);
  remove_hits(H_ADD, H_STRIP_R);
  draw_fill(L.rail_x, (WORD)(y - 2), L.x1, (WORD)(L.status_y - 4), PEN_PAPER);
  if (cap < 1) cap = 1;
  if (SV.sprite < SV.strip_top) SV.strip_top = SV.sprite;
  if (SV.sprite >= SV.strip_top + cap) SV.strip_top = SV.sprite - cap + 1;
  if (SV.strip_top > n - cap) SV.strip_top = n - cap;
  if (SV.strip_top < 0) SV.strip_top = 0;
  if (SV.sprite > 0) {
    draw_text((WORD)(first_x - arrow - 2), ty, PEN_TEXT, "<");
    add_hit(L.rail_x, y, (WORD)(first_x - 2), (WORD)(y + L.thumb_h), H_STRIP_L);
  }
  if (SV.sprite < n - 1) {
    draw_text((WORD)(add_x - arrow - 2), ty, PEN_TEXT, ">");
    add_hit((WORD)(add_x - arrow - 4), y, (WORD)(add_x - 4), (WORD)(y + L.thumb_h), H_STRIP_R);
  }
  x = first_x;
  for (i = SV.strip_top; i < n && i < SV.strip_top + cap; i++) {
    JNode *s = c64_sprite_at(set, (size_t)i);
    WORD x1 = (WORD)(x + L.thumb_w - 1), y1 = (WORD)(y + L.thumb_h - 1);
    char num[12];
    long base = c64_overlay_base(set, (size_t)i);
    draw_fill(x, y, x1, y1, PEN_C64(SV.bg < 0 ? 6 : SV.bg));
    ws_sprite_image(set, s, (WORD)(x + 2), (WORD)(y + 2), wide(L.unit), L.unit, 1,
                      (ULONG)PEN_C64(SV.bg < 0 ? 6 : SV.bg));
    snprintf(num, sizeof num, "%d", i);
    draw_text((WORD)(x + 2), (WORD)(y1 - RP->TxHeight), PEN_PAPER, num);
    if (base >= 0) draw_text_right((WORD)(x1 - 1), (WORD)(y + 1), PEN_PAPER, "on");
    if (i == SV.sprite) {
      draw_frame((WORD)(x - 1), (WORD)(y - 1), (WORD)(x1 + 1), (WORD)(y1 + 1), PEN_PRIMARY);
      draw_frame((WORD)(x - 2), (WORD)(y - 2), (WORD)(x1 + 2), (WORD)(y1 + 2), PEN_PRIMARY);
    } else {
      draw_frame(x, y, x1, y1, PEN_RULE);
    }
    add_hit(x, y, x1, y1, H_THUMB + i);
    x = (WORD)(x1 + 5);
  }
  {
    WORD by = (WORD)(y + (L.thumb_h - L.lh) / 2);
    draw_button(L.x1, by, add_label(), 0, H_ADD);
    add_y0 = by;
  }
}

/* A button, greyed out when it would do nothing. */
#define button ws_button

/* "<SET NAME> [3]" (with the layer of an overlay pair), the set name
   upper-cased (ASCII) and cut to fit in w. */
static void title_text(char *out, size_t size, WORD w) {
  JNode *set = cur_set();
  const JNode *nm = j_get(set, "name");
  long base = c64_overlay_base(set, (size_t)SV.sprite);
  long over = c64_overlay_of(set, (size_t)SV.sprite);
  char name[64], suffix[24];
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                sizeof name, 1);
  if (c64_sprite_count(set) == 0) suffix[0] = 0;
  else snprintf(suffix, sizeof suffix, " [%d%s]", SV.sprite,
                base >= 0 ? " FRONT" : over >= 0 ? " BACK" : "");
  ws_title_fit(out, size, name, suffix, w);
}

static void anim_name(char *out, size_t size) {
  JNode *anims = c64_animations(cur_set());
  const JNode *nm = SV.anim >= 0 && anims ? j_get(anims->u.arr.items[SV.anim], "name") : NULL;
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, out, size,
                1);
}

static WORD button_w(const char *label) { return (WORD)(text_width(label) + 16); }

/* Narrow screens: the title on its own row, the buttons below it; the
   page's own buttons first, then Undo and Redo if there is room. */
static void draw_title_rows(void) {
  JNode *set = cur_set();
  WORD y = ws_button_row_y(1, L.y0), bx = L.x1;
  char title[96], name[32];
  const char *aid = id_of(set);
  draw_fill(L.x0, (WORD)(L.y0 - 3), L.x1, (WORD)(L.content_y - 5), PEN_PAPER);
  if (SV.anim_edit) {
    const JNode *nm = j_get(set, "name");
    char set_name[48], both[96];
    c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0,
                  set_name, sizeof set_name, 1);
    anim_name(name, sizeof name);
    snprintf(both, sizeof both, "%s \267 %s", set_name, name);
    ws_title_fit(title, sizeof title, both, "", (WORD)(L.x1 - L.x0));
    ws_title_two_rows(L.x0, L.x1, L.y0, title);
    bx = button(bx, y, "Done", 1, 1, H_DONE);
    bx = button((WORD)(bx - 4), y, "Delete", 0, 1, H_ADELETE);
    bx = button((WORD)(bx - 4), y, "Rename", 0, 1, H_RENAME);
  } else {
    title_text(title, sizeof title, (WORD)(L.x1 - L.x0));
    ws_title_two_rows(L.x0, L.x1, L.y0, title);
    add_hit(L.x0, (WORD)(L.y0 - 1), (WORD)(L.x0 + text_width(title) + 2),
            (WORD)(L.y0 + RP->TxHeight + 1), H_SET);
    bx = button(bx, y, SV.playing ? "Stop" : "Play", SV.playing, SV.anim >= 0, H_PLAY);
    bx = button((WORD)(bx - 4), y, "Edit", 0, SV.anim >= 0, H_EDIT);
    bx = button((WORD)(bx - 4), y, "Anim", 0, 1, H_ANIM);
  }
  if (bx - L.x0 >= button_w("Undo") + button_w("Redo") + 14) {
    bx = button((WORD)(bx - 10), y, "Redo", 0, undo_can_redo(&app.undo, aid), H_REDO);
    button((WORD)(bx - 4), y, "Undo", 0, undo_can_undo(&app.undo, aid), H_UNDO);
  }
}

static void draw_title_row(void) {
  JNode *set = cur_set();
  JNode *anims = c64_animations(set);
  WORD y = (WORD)(L.y0 - 3), bx, ax, room;
  char label[48], name[32], title[96];
  const char *aid = id_of(set);
  int show_anim;
  remove_hits(H_UNDO, H_SET);
  if (L.narrow) {
    draw_title_rows();
    return;
  }
  draw_fill(L.x0, y, L.x1, (WORD)(L.y0 + RP->TxHeight + 1), PEN_PAPER);
  bx = button(L.x1, y, "Redo", 0, undo_can_redo(&app.undo, aid), H_REDO);
  bx = button((WORD)(bx - 4), y, "Undo", 0, undo_can_undo(&app.undo, aid), H_UNDO);
  if (SV.anim_edit) {
    /* editing an animation: "<SET> . <ANIMATION>", Rename, Delete, Done */
    const JNode *nm = j_get(set, "name");
    char set_name[48], both[96];
    bx = button((WORD)(bx - 10), y, "Done", 1, 1, H_DONE);
    bx = button((WORD)(bx - 4), y, "Delete", 0, 1, H_ADELETE);
    bx = button((WORD)(bx - 4), y, "Rename", 0, 1, H_RENAME);
    c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0,
                  set_name, sizeof set_name, 1);
    anim_name(name, sizeof name);
    snprintf(both, sizeof both, "%s \267 %s", set_name, name);
    ws_title_fit(title, sizeof title, both, "", (WORD)(bx - 12 - L.x0));
    draw_title(L.x0, L.x1, L.y0, title);
    return;
  }
  bx = button((WORD)(bx - 10), y, SV.playing ? "Stop" : "Play", SV.playing, SV.anim >= 0,
              H_PLAY);
  bx = button((WORD)(bx - 4), y, "Edit", 0, SV.anim >= 0, H_EDIT);
  if (SV.anim >= 0) anim_name(name, sizeof name);
  else strcpy(name, "None");
  snprintf(label, sizeof label, "Anim: %.14s", name);
  /* the Anim button goes if the title would not fit beside it */
  ax = (WORD)(bx - 4 - text_width(label) - 16);
  title_text(title, sizeof title, (WORD)(ax - 12 - L.x0));
  show_anim = text_width(title) <= ax - 12 - L.x0;
  if (show_anim) button((WORD)(bx - 4), y, label, 0, 1, H_ANIM);
  (void)anims;
  room = (WORD)((show_anim ? ax : bx) - 12 - L.x0);
  title_text(title, sizeof title, room);
  draw_title(L.x0, L.x1, L.y0, title);
  /* click the title for the next set */
  add_hit(L.x0, y, (WORD)(L.x0 + text_width(title) + 2), (WORD)(L.y0 + RP->TxHeight + 1), H_SET);
}

/* ---- the animation panel, in place of the rail, grid and data bytes
   while an animation is edited */

typedef struct AnimGeom {
  WORD x0, x1, speed_y, head_y, fy0, fy1, fw, fh, img_h;
  int per_row, rows;
} AnimGeom;

static AnimGeom AG;
static int panel_shown; /* the middle holds the panel, not the grid */

static JNode *cur_anim(void) {
  JNode *anims = c64_animations(cur_set());
  return anims && SV.anim >= 0 && (size_t)SV.anim < anims->u.arr.n ? anims->u.arr.items[SV.anim]
                                                                     : NULL;
}

/* The animation's frames as sprite indices (gone sprites left out). */
static size_t anim_frames(size_t *out, size_t max) {
  const JNode *fr = j_get(cur_anim(), "frames");
  size_t i, k = 0;
  if (!fr || fr->type != J_ARRAY) return 0;
  for (i = 0; i < fr->u.arr.n && k < max; i++) {
    long s = c64_sprite_index(cur_set(), fr->u.arr.items[i]);
    if (s >= 0) out[k++] = (size_t)s;
  }
  return k;
}

static int anim_loops(void) { return j_is_string(j_get(cur_anim(), "mode"), "loop"); }

static long anim_speed(void) { return c64_int(cur_anim(), "speed", 8); }

/* The frame the preview shows now, or -1. Ping-pong plays back without
   repeating the ends. */
static int play_position(void) {
  size_t f[MAX_FRAMES];
  int n = (int)anim_frames(f, MAX_FRAMES), len;
  if (!SV.playing || n == 0) return -1;
  len = !anim_loops() && n >= 3 ? 2 * n - 2 : n;
  {
    int s = SV.anim_step % len;
    return s < n ? s : 2 * n - 2 - s;
  }
}

static void anim_geom(void) {
  WORD lh = L.lh;
  AG.x0 = L.rail_x;
  AG.x1 = L.x1;
  AG.speed_y = L.content_y;
  AG.head_y = (WORD)(AG.speed_y + lh + 8);
  AG.fy0 = (WORD)(AG.head_y + lh + 6);
  AG.fy1 = (WORD)(L.strip_y - 8);
  AG.img_h = (WORD)(SPRITE_HEIGHT * L.unit + 4);
  AG.fw = (WORD)(SPRITE_WIDTH * wide(L.unit) + 4);
  AG.fh = (WORD)(AG.img_h + lh);
  AG.per_row = (AG.x1 - AG.x0 + 6) / (AG.fw + 6);
  if (AG.per_row < 1) AG.per_row = 1;
  AG.rows = (AG.fy1 - AG.fy0 + 6) / (AG.fh + 6);
  if (AG.rows < 1) AG.rows = 1;
  while (AG.rows * AG.per_row > MAX_SHOWN_FRAMES) AG.rows--;
}

static void draw_frame_cell(int k, const size_t *f, int n) {
  JNode *set = cur_set();
  int vis = k - SV.frames_top * AG.per_row;
  WORD x, y, x1, y1;
  ULONG bg = (ULONG)PEN_C64(SV.bg < 0 ? 6 : SV.bg);
  char t[24];
  if (k < 0 || k >= n || vis < 0 || vis >= AG.per_row * AG.rows) return;
  x = (WORD)(AG.x0 + (vis % AG.per_row) * (AG.fw + 6));
  y = (WORD)(AG.fy0 + (vis / AG.per_row) * (AG.fh + 6));
  x1 = (WORD)(x + AG.fw - 1);
  y1 = (WORD)(y + AG.img_h - 1);
  remove_hits(H_FRAME + vis, H_FRAME + vis);
  draw_fill((WORD)(x - 2), (WORD)(y - 2), (WORD)(x1 + 2), (WORD)(y + AG.fh + 1), PEN_PAPER);
  draw_fill(x, y, x1, y1, bg);
  ws_sprite_image(set, c64_sprite_at(set, f[k]), (WORD)(x + 2), (WORD)(y + 2), wide(L.unit), L.unit,
                  1, bg);
  if (k == SV.frame_sel) {
    draw_frame((WORD)(x - 1), (WORD)(y - 1), (WORD)(x1 + 1), (WORD)(y1 + 1), PEN_PRIMARY);
    draw_frame((WORD)(x - 2), (WORD)(y - 2), (WORD)(x1 + 2), (WORD)(y1 + 2), PEN_PRIMARY);
  } else {
    draw_frame(x, y, x1, y1, PEN_RULE);
  }
  snprintf(t, sizeof t, "%d: spr %lu", k + 1, (unsigned long)f[k]);
  draw_text_fit(x, (WORD)(y1 + 2), AG.fw, k == SV.frame_sel ? PEN_PRIMARY : PEN_MUTED, t);
  /* the frame playing now: a bar under it */
  if (k == SV.play_pos) {
    draw_fill(x, (WORD)(y + AG.fh - 1), x1, (WORD)(y + AG.fh), PEN_PRIMARY);
  }
  add_hit((WORD)(x - 2), (WORD)(y - 2), (WORD)(x1 + 2), (WORD)(y + AG.fh), H_FRAME + vis);
}

/* A button at x0 (left edge); returns its right edge. */
static WORD button_at(WORD x0, WORD y, const char *label, int enabled, int id) {
  WORD x1 = (WORD)(x0 + text_width(label) + 16);
  button(x1, y, label, 0, enabled, id);
  return x1;
}

static void keep_frame_in_view(int n) {
  int rows_total = (n + AG.per_row - 1) / AG.per_row, row;
  if (SV.frame_sel >= 0) {
    row = SV.frame_sel / AG.per_row;
    if (row < SV.frames_top) SV.frames_top = row;
    if (row >= SV.frames_top + AG.rows) SV.frames_top = row - AG.rows + 1;
  }
  if (SV.frames_top > rows_total - AG.rows) SV.frames_top = rows_total - AG.rows;
  if (SV.frames_top < 0) SV.frames_top = 0;
}

/* "FRAMES (n)", with the selected frame's buttons and paging. */
static void draw_frames_head(int n) {
  int sel_ok = SV.frame_sel >= 0 && SV.frame_sel < n;
  WORD bx;
  char t[24];
  remove_hits(H_FR_LEFT, H_FR_DOWN);
  draw_fill(AG.x0, (WORD)(AG.head_y - 1), AG.x1, (WORD)(AG.head_y + L.lh + 3), PEN_PAPER);
  snprintf(t, sizeof t, "FRAMES (%d)", n);
  draw_text(AG.x0, (WORD)(AG.head_y + 3), PEN_MUTED, t);
  bx = button(AG.x1, AG.head_y, ">", 0, sel_ok && SV.frame_sel < n - 1, H_FR_RIGHT);
  bx = button((WORD)(bx - 4), AG.head_y, "Remove", 0, sel_ok, H_FR_REMOVE);
  bx = button((WORD)(bx - 4), AG.head_y, "<", 0, sel_ok && SV.frame_sel > 0, H_FR_LEFT);
  if ((n + AG.per_row - 1) / AG.per_row > AG.rows) {
    int rows_total = (n + AG.per_row - 1) / AG.per_row;
    bx = button((WORD)(bx - 10), AG.head_y, "v", 0, SV.frames_top + AG.rows < rows_total, H_FR_DOWN);
    button((WORD)(bx - 4), AG.head_y, "^", 0, SV.frames_top > 0, H_FR_UP);
  }
}

static void draw_anim_panel(void) {
  size_t f[MAX_FRAMES];
  int n = (int)anim_frames(f, MAX_FRAMES), k;
  long speed = anim_speed();
  WORD x, tw;
  char t[48];
  anim_geom();
  if (SV.frame_sel >= n) SV.frame_sel = n - 1;
  keep_frame_in_view(n);
  SV.play_pos = play_position();
  panel_shown = 1;
  remove_hits(H_SPEED_DN, H_FR_DOWN);
  remove_hits(H_FRAME, H_FRAME + MAX_SHOWN_FRAMES - 1);
  draw_fill(AG.x0, L.content_y, AG.x1, (WORD)(L.strip_y - 6), PEN_PAPER);

  /* speed, and loop or ping-pong */
  {
    WORD tgw = (WORD)(text_width("Ping-pong") + 16), tx = (WORD)(AG.x1 - 2 * tgw - 4);
    ws_toggle(tx, AG.speed_y, (WORD)(tx + tgw), "Loop", anim_loops(), H_LOOP);
    ws_toggle((WORD)(tx + tgw + 4), AG.speed_y, AG.x1, "Ping-pong", !anim_loops(), H_PINGPONG);
    x = AG.x0;
    /* the label goes if the buttons and toggles would not fit beside it */
    if (AG.x0 + text_width("Speed") + 8 + 3 * 24 + text_width("255") + 16 < tx) {
      draw_text(x, (WORD)(AG.speed_y + 3), PEN_MUTED, "Speed");
      x = (WORD)(x + text_width("Speed") + 8);
    }
    x = button_at(x, AG.speed_y, "-", speed > 1, H_SPEED_DN);
    snprintf(t, sizeof t, "%ld", speed);
    tw = text_width("255");
    draw_text((WORD)(x + 6 + tw - text_width(t)), (WORD)(AG.speed_y + 3), PEN_TEXT, t);
    x = (WORD)(x + tw + 12);
    x = button_at(x, AG.speed_y, "+", speed < 255, H_SPEED_UP);
    /* 50 PAL frames a second: steps a second, to a tenth */
    snprintf(t, sizeof t, "%ld.%ld/s", 50 / speed, (500 / speed) % 10);
    if (x + 6 + text_width(t) < tx - 4) draw_text((WORD)(x + 6), (WORD)(AG.speed_y + 3), PEN_MUTED, t);
  }

  draw_frames_head(n);

  if (n == 0) {
    draw_text(AG.x0, (WORD)(AG.fy0 + 4), PEN_MUTED, "No frames yet.");
    draw_text(AG.x0, (WORD)(AG.fy0 + 4 + L.lh), PEN_MUTED, "Click sprites below to add them.");
    return;
  }
  for (k = 0; k < n; k++) draw_frame_cell(k, f, n);
}

/* The playing frame moved on: move its bar. */
static void update_play_bar(void) {
  size_t f[MAX_FRAMES];
  int n, now, was = SV.play_pos;
  if (!SV.anim_edit) return;
  now = play_position();
  if (now == was) return;
  n = (int)anim_frames(f, MAX_FRAMES);
  SV.play_pos = now;
  draw_frame_cell(was, f, n);
  draw_frame_cell(now, f, n);
}

/* ---- the whole page */

static void refresh_name_gadget(void) {
  JNode *s = cur_sprite();
  const JNode *nm = j_get(s, "name");
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0,
                name_seen, sizeof name_seen, 1);
  if (g_name) GT_SetGadgetAttrs(g_name, app.win, NULL, GTST_String, (ULONG)name_seen, TAG_END);
}

static void create_name_gadget(void) {
  struct NewGadget ng;
  struct Gadget *g;
  WORD label_w = 0;
  memset(&ng, 0, sizeof ng);
  refresh_name_gadget();
  g = CreateContext(&app.glist);
  ng.ng_TextAttr = app.scr->Font;
  ng.ng_VisualInfo = app.vi;
  ng.ng_LeftEdge = (WORD)(L.lx + label_w);
  ng.ng_TopEdge = L.name_y;
  ng.ng_Width = (WORD)(L.left_w - label_w);
  ng.ng_Height = (WORD)(L.lh + 2);
  ng.ng_GadgetID = GID_SPRITE_NAME;
  g_name = g = CreateGadget(STRING_KIND, g, &ng, GTST_String, (ULONG)name_seen, GTST_MaxChars,
                            200, TAG_END);
  if (!g) {
    FreeGadgets(app.glist);
    app.glist = NULL;
    g_name = NULL;
    return;
  }
  AddGList(app.win, app.glist, (UWORD)~0, -1, NULL);
}

/* ---- tooltips: the rail's tools and the add button */

static void tip_track(WORD x, WORD y) {
  int h = SV.stroking ? -1 : hit_at(x, y);
  if (h >= H_RAIL && h < H_RAIL + rail.n) {
    int r = h - H_RAIL;
    ws_tip_hover(r, tools[r].name, WS_TIP_RIGHT, (WORD)(L.rail_x + L.rail_w + 4),
                 (WORD)((rail.top[r] + rail.bot[r] + 1) / 2), L.x1);
  } else if (h == H_ADD) {
    ws_tip_hover(RAIL_COUNT + 1, "Add a sprite (Right Amiga + +)", WS_TIP_ABOVE, L.x1, add_y0, L.x1);
  } else {
    ws_tip_hover(-1, NULL, 0, 0, 0, 0);
  }
}

#define tip_dismiss ws_tip_dismiss

void sprite_page_draw(void) {
  ws_tip_hide();
  if (!cur_set()) return;
  layout();
  draw_left(); /* and the title row */
  if (c64_sprite_count(cur_set()) == 0) {
    draw_fill(L.rail_x, L.content_y, L.x1, (WORD)(L.strip_y - 4), PEN_PAPER);
    draw_text(L.rail_x, (WORD)(L.content_y + 20), PEN_MUTED, "This set has no sprites yet.");
    draw_text(L.rail_x, (WORD)(L.content_y + 20 + L.lh), PEN_MUTED,
              "Choose + Add to make one.");
  } else if (SV.anim_edit) {
    draw_anim_panel();
  } else if (!grid_shown()) {
    draw_rail(); /* pens and colours are in the middle (draw_left) */
  } else {
    if (panel_shown) {
      /* the panel is going: clear the middle for the grid */
      draw_fill(L.rail_x, L.content_y, L.x1, (WORD)(L.strip_y - 6), PEN_PAPER);
      panel_shown = 0;
    }
    draw_rail();
    draw_grid();
    draw_data();
  }
  draw_strip();
  draw_status();
  if (app.glist) {
    RefreshGList(app.glist, app.win, NULL, -1);
    GT_RefreshWindow(app.win, NULL);
  }
}

void sprite_page_show(void) {
  clamp_selection();
  layout();
  if (c64_sprite_count(cur_set()) > 0 && left_shown()) create_name_gadget();
  sprite_page_draw();
}

static void sync_name(void);

void sprite_page_leave(void) {
  ws_tip_reset();
  sync_name();
  SV.stroking = 0;
  ws_rmb_trap(0);
  undo_close_group(&app.undo, id_of(cur_set()));
  g_name = NULL; /* page_leave frees the gadget list */
}

/* ---- editing */

/* Starts an edit of the selected sprite (sub = 1) or the whole set. */
static int edit_begin(int sub) {
  JNode *set = cur_set();
  int ok;
  if (!set) return 0;
  undo_close_group(&app.undo, id_of(set));
  ok = undo_begin(&app.undo, app.project, "spriteSets", id_of(set),
                  sub ? id_of(cur_sprite()) : NULL);
  return ok;
}

/* Ends an edit started with edit_begin(); returns whether anything changed. */
static int edit_end(int began, const char *group) {
  int r = began ? undo_commit(&app.undo, app.project, group) : 1;
  if (r < 0) set_status("Not enough memory to undo that change.");
  if (r != 0) mark_dirty();
  return r != 0;
}

static void redraw_all(void) {
  clamp_selection();
  if (g_name) refresh_name_gadget();
  sprite_page_draw();
}

/* Whole-page redraw for changes to the sprite list, which may need the
   name gadget made or taken away. */
static void reshow(void) {
  page_show(PAGE_SPRITES);
}

static void after_sprite_change(void) {
  sprite_menus_update();
  draw_left();
  draw_grid();
  draw_data();
  if (SV.anim_edit) draw_anim_panel();
  draw_strip();
}

static void sync_name(void) {
  JNode *s;
  const char *now;
  char *utf8;
  int began;
  if (!g_name || !app.project) return;
  now = (const char *)((struct StringInfo *)g_name->SpecialInfo)->Buffer;
  if (strcmp(now, name_seen) == 0) return;
  s = cur_sprite();
  utf8 = c64_from_latin1(now);
  if (!s || !utf8) {
    free(utf8);
    return;
  }
  {
    char group[64];
    snprintf(group, sizeof group, "name-%s", id_of(s));
    began = undo_begin(&app.undo, app.project, "spriteSets", id_of(cur_set()), id_of(s));
    c64_set_text(s, "name", utf8);
    edit_end(began, group);
  }
  free(utf8);
  strcpy(name_seen, now);
}

static void select_sprite(int i) {
  int n = (int)c64_sprite_count(cur_set());
  if (n == 0) return;
  sync_name();
  undo_close_group(&app.undo, id_of(cur_set()));
  SV.sprite = ((i % n) + n) % n;
  if (g_name) refresh_name_gadget();
  after_sprite_change();
  draw_status();
}

static void transform(int rail) {
  JNode *s = cur_sprite();
  uint8_t *d = c64_sprite_data(s);
  int mc = cur_mc(), began;
  if (!d) return;
  began = edit_begin(1);
  switch (rail) {
    case RAIL_FLIP_H: bm_flip_h(d, SPRITE_SHAPE, mc); break;
    case RAIL_FLIP_V: bm_flip_v(d, SPRITE_SHAPE, mc); break;
    case RAIL_UP: bm_shift(d, SPRITE_SHAPE, mc, 0, -1); break;
    case RAIL_DOWN: bm_shift(d, SPRITE_SHAPE, mc, 0, 1); break;
    case RAIL_LEFT: bm_shift(d, SPRITE_SHAPE, mc, -1, 0); break;
    case RAIL_RIGHT: bm_shift(d, SPRITE_SHAPE, mc, 1, 0); break;
    case RAIL_INVERT: bm_invert(d, 63); break;
    case RAIL_CLEAR: memset(d, 0, 63); break;
  }
  if (edit_end(began, NULL)) after_sprite_change();
}

static void set_tool(int tool) {
  SV.tool = tool;
  draw_rail();
}

static void choose_pen(int v) {
  *cur_pen() = v;
  if (SV.tool == SP_TOOL_ERASE) SV.tool = SP_TOOL_DRAW;
  draw_pens();
  draw_palette();
  draw_rail();
  if (L.narrow && grid_shown()) {
    /* the swatches have no names: say which pen it is */
    char buf[56], t[96];
    snprintf(t, sizeof t, "%s", pen_label(v, buf, sizeof buf));
    set_status(t);
  }
}

/* Recolours the selected pen: the sprite's colour or the set's MC1 / MC2. */
static void pick_color(int c) {
  int pen = *cur_pen(), began;
  if (pen == 0) {
    /* The background behind transparent pixels (the grid and preview; not
       saved in the sprite). The same colour again goes back to paper. */
    char t[96];
    SV.bg = c == SV.bg ? -1 : c;
    after_sprite_change();
    if (SV.bg < 0) snprintf(t, sizeof t, "Background: paper. Choose a colour to see the sprite on it.");
    else snprintf(t, sizeof t, "Background: %s. Choose it again for paper.", c64_color_names[SV.bg]);
    set_status(t);
    return;
  }
  if (!cur_mc() || pen == 2) {
    began = edit_begin(1);
    c64_sprite_set_color(cur_sprite(), c);
  } else {
    began = edit_begin(0);
    c64_sprite_set_multicolor(cur_set(), pen == 1 ? 1 : 2, c);
  }
  if (edit_end(began, NULL)) after_sprite_change();
}

static void set_mode(int mc) {
  int began;
  if (mc == cur_mc()) return;
  began = edit_begin(1);
  c64_sprite_set_mode(cur_sprite(), mc);
  if (edit_end(began, NULL)) after_sprite_change();
}

static void toggle_expand(const char *key) {
  int began = edit_begin(1);
  c64_sprite_toggle(cur_sprite(), key);
  if (edit_end(began, NULL)) {
    draw_left();
  }
}

static void do_undo(int redo) {
  const char *aid = id_of(cur_set());
  sync_name();
  undo_cancel(&app.undo);
  if (redo ? undo_redo(&app.undo, app.project, aid) : undo_undo(&app.undo, app.project, aid)) {
    mark_dirty();
    reshow();
  } else {
    DisplayBeep(app.scr);
  }
}

/* ---- the grid under the mouse */

static int grid_cell(WORD mx, WORD my, int *x, int *y) {
  if (!cur_sprite() || !grid_shown()) return 0;
  G.mc = cur_mc();
  return ws_grid_hit(&G, mx, my, 0, x, y);
}

static int paint_cell(int x, int y, void *ctx) {
  uint8_t *d = c64_sprite_data(cur_sprite());
  int mc = cur_mc();
  (void)ctx;
  if (d && bm_set(d, SPRITE_SHAPE, mc, x, y, SV.stroke_value)) {
    draw_cell(mc ? x * 2 : x, y);
    draw_data_row(y);
  }
  return 1;
}

static void stroke_start(int value, WORD mx, WORD my) {
  int x, y, began;
  if (!grid_cell(mx, my, &x, &y)) return;
  sync_name();
  if (SV.tool == SP_TOOL_FILL && value != 0) {
    uint8_t *d = c64_sprite_data(cur_sprite());
    if (!d) return;
    began = edit_begin(1);
    bm_fill(d, SPRITE_SHAPE, cur_mc(), x, y, value);
    if (edit_end(began, NULL)) after_sprite_change();
    return;
  }
  edit_begin(1);
  prepare_cells();
  SV.stroking = 1;
  SV.stroke_value = value;
  SV.last_x = x;
  SV.last_y = y;
  paint_cell(x, y, NULL);
}

static void stroke_move(WORD mx, WORD my) {
  int x, y;
  if (!SV.stroking) return;
  /* off the grid it clamps, so a fast stroke still reaches the edge */
  ws_grid_hit(&G, mx, my, 1, &x, &y);
  if (x == SV.last_x && y == SV.last_y) return;
  bm_line(SV.last_x, SV.last_y, x, y, paint_cell, NULL);
  SV.last_x = x;
  SV.last_y = y;
}

static void stroke_end(void) {
  char group[32];
  if (!SV.stroking) return;
  SV.stroking = 0;
  snprintf(group, sizeof group, "stroke-%lu", ++SV.stroke_seq);
  if (edit_end(app.undo.pending.active, group)) {
    undo_close_group(&app.undo, id_of(cur_set()));
    draw_preview();
    draw_strip();
    draw_title_row();
  }
}

/* The right button erases over the grid and opens the menus elsewhere. */
static void update_rmb_trap(WORD mx, WORD my) {
  int x, y;
  ws_rmb_trap(grid_cell(mx, my, &x, &y) || SV.stroking);
}

/* ---- set and sprite actions */

static void structural(int (*op)(JNode *set, size_t i), int select_after) {
  int began = edit_begin(0), r;
  sync_name();
  r = op(cur_set(), (size_t)SV.sprite);
  if (r < 0) {
    undo_cancel(&app.undo);
    DisplayBeep(app.scr);
    return;
  }
  if (r == 0) set_status("Not enough memory.");
  if (edit_end(began, NULL)) {
    if (select_after >= 0) SV.sprite = select_after;
    reshow();
  }
}

static void add_sprite(void) {
  JNode *set = cur_set(), *s = cur_sprite();
  int began = edit_begin(0);
  JNode *mode = s ? j_get(s, "mode") : NULL;
  sync_name();
  if (c64_add_sprite(set, mode) <= 0) set_status("Not enough memory for another sprite.");
  if (edit_end(began, NULL)) {
    SV.sprite = (int)c64_sprite_count(set) - 1;
    reshow();
  }
}

static void move_sprite(int delta) {
  int to = SV.sprite + delta, began;
  if (to < 0 || (size_t)to >= c64_sprite_count(cur_set())) return;
  began = edit_begin(0);
  c64_move_sprite(cur_set(), (size_t)SV.sprite, (size_t)to);
  if (edit_end(began, NULL)) {
    SV.sprite = to;
    redraw_all();
  }
}

static void remove_sprite(void) {
  int i = SV.sprite, n = (int)c64_sprite_count(cur_set());
  structural(c64_remove_sprite, i + 1 < n ? i : i - 1);
}

static void add_overlay(void) {
  size_t made = 0;
  int began = edit_begin(0), r;
  sync_name();
  r = c64_add_overlay(cur_set(), (size_t)SV.sprite, &made);
  if (r < 0) {
    undo_cancel(&app.undo);
    set_status("This sprite is already part of an overlay pair.");
    return;
  }
  if (edit_end(began, NULL)) {
    SV.sprite = (int)made;
    reshow();
  }
}

/* Sprites that can go over the selected one: not itself, nor one with an
   overlay, nor one that is already an overlay. Returns how many. */
static int overlay_choices(long *out, int max) {
  JNode *set = cur_set();
  size_t i, n = c64_sprite_count(set);
  int k = 0;
  for (i = 0; i < n && k < max; i++) {
    if ((int)i == SV.sprite || c64_overlay_of(set, i) >= 0 || c64_overlay_base(set, i) >= 0) continue;
    out[k++] = (long)i;
  }
  return k;
}

static void overlay_with(void) {
  JNode *set = cur_set();
  static char rows[64][48];
  const char *items[64];
  long index[64];
  int n = overlay_choices(index, 64), i, pick, began;
  char title[48];
  if (c64_overlay_of(set, (size_t)SV.sprite) >= 0 || c64_overlay_base(set, (size_t)SV.sprite) >= 0) {
    set_status("This sprite is already part of an overlay pair.");
    return;
  }
  if (n == 0) {
    set_status("No other sprite in this set can be an overlay.");
    return;
  }
  for (i = 0; i < n; i++) {
    const JNode *nm = j_get(c64_sprite_at(set, (size_t)index[i]), "name");
    char name[40];
    c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                  sizeof name, 1);
    snprintf(rows[i], sizeof rows[i], "%ld \267 %s", index[i], name);
    items[i] = rows[i];
  }
  snprintf(title, sizeof title, "Overlay on sprite %d", SV.sprite);
  pick = choose_item(title, "Draw this sprite on top", items, n, 0, "Overlay");
  if (pick < 0) return;
  sync_name();
  began = edit_begin(0);
  if (c64_set_overlay(set, (size_t)SV.sprite, index[pick]) < 0) {
    undo_cancel(&app.undo);
    DisplayBeep(app.scr);
    return;
  }
  if (edit_end(began, NULL)) redraw_all();
}

static void separate_overlay(void) {
  long base = c64_overlay_base(cur_set(), (size_t)SV.sprite);
  int began;
  if (base < 0) base = c64_overlay_of(cur_set(), (size_t)SV.sprite) >= 0 ? SV.sprite : -1;
  if (base < 0) return;
  began = edit_begin(0);
  c64_set_overlay(cur_set(), (size_t)base, -1);
  if (edit_end(began, NULL)) redraw_all();
}

static void copy_pixels(void) {
  uint8_t *d = c64_sprite_data(cur_sprite());
  if (!d) return;
  memcpy(SV.clip, d, 63);
  SV.clip_mc = cur_mc();
  SV.has_clip = 1;
  set_status("Sprite pixels copied.");
  sprite_menus_update();
}

static void paste_pixels(void) {
  JNode *mode;
  int began;
  if (!SV.has_clip || !cur_sprite()) return;
  mode = j_string(SV.clip_mc ? "multicolor" : "hires");
  began = edit_begin(1);
  if (mode) c64_sprite_paste(cur_sprite(), SV.clip, mode);
  j_free(mode);
  if (edit_end(began, NULL)) after_sprite_change();
}

static void new_set(void) {
  if (!free_limit_ok((int)c64_count(app.project, "spriteSets"), "sprite sets")) return;
  if (c64_add_sprite_set(app.project) <= 0) {
    set_status("Not enough memory for another sprite set.");
    return;
  }
  mark_dirty();
  open_sprite_set((int)c64_count(app.project, "spriteSets") - 1);
}

static void duplicate_set(void) {
  if (!free_limit_ok((int)c64_count(app.project, "spriteSets"), "sprite sets")) return;
  if (c64_duplicate_asset(app.project, "spriteSets", (size_t)SV.set) <= 0) {
    set_status("Not enough memory to copy this set.");
    return;
  }
  mark_dirty();
  open_sprite_set(SV.set + 1);
}

static void delete_set(void) {
  char msg[160], name[48];
  const JNode *nm = j_get(cur_set(), "name");
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                sizeof name, 1);
  snprintf(msg, sizeof msg, "Delete the sprite set \"%s\" and its %lu sprites?\n"
                            "This cannot be undone.",
           name, (unsigned long)c64_sprite_count(cur_set()));
  if (ask(msg, "Delete|Keep it") != 1) return;
  undo_forget(&app.undo, id_of(cur_set()));
  if (c64_remove_sprite_set(app.project, (size_t)SV.set) <= 0) return;
  mark_dirty();
  if (c64_count(app.project, "spriteSets") == 0) {
    SV.set = 0;
    page_show(PAGE_PROJECT);
    return;
  }
  if (SV.set > 0) SV.set--;
  SV.sprite = 0;
  SV.anim = -1;
  reshow();
}

static void rename_set(void) {
  JNode *set = cur_set();
  const JNode *nm = j_get(set, "name");
  char name[64];
  char *utf8;
  int began;
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                sizeof name, 1);
  if (prompt_text("Rename sprite set", "Name", name, sizeof name, 0) != 1) return;
  utf8 = c64_from_latin1(name);
  if (!utf8) return;
  began = edit_begin(0);
  c64_set_text(set, "name", utf8);
  free(utf8);
  if (edit_end(began, NULL)) draw_title_row();
}

/* The app's notes may hold line breaks; the prompt is one line, so they only
   become spaces when the notes are changed. */
static void edit_notes(void) {
  JNode *s = cur_sprite();
  const JNode *nt = s ? j_get(s, "notes") : NULL;
  char was[256], notes[256];
  char *utf8;
  int began;
  if (!s) return;
  c64_to_latin1(nt && nt->type == J_STRING ? nt->u.text.s : "", nt && nt->type == J_STRING ? nt->u.text.len : 0,
                was, sizeof was, 1);
  strcpy(notes, was);
  if (prompt_text("Sprite notes", "Notes", notes, sizeof notes, 1) != 1 || strcmp(notes, was) == 0) return;
  utf8 = c64_from_latin1(notes);
  if (!utf8) return;
  began = edit_begin(1);
  c64_set_text(s, "notes", utf8);
  free(utf8);
  if (edit_end(began, NULL)) set_status(notes[0] ? "Notes saved." : "Notes cleared.");
}

static void next_set(int delta) {
  int n = (int)c64_count(app.project, "spriteSets");
  if (n < 2) {
    set_status("This project has one sprite set. Sprite > New sprite set makes another.");
    return;
  }
  sync_name();
  open_sprite_set(((SV.set + delta) % n + n) % n);
}

/* Narrow screens: pens and colours in the middle, or the grid. */
static void toggle_details(void) {
  if (!L.narrow) return;
  sync_name();
  SV.details = !SV.details;
  /* the name field comes and goes with them */
  reshow();
  set_status(SV.details ? "P: back to the grid" : "P: pens and colours");
}

/* ---- animations */

static void enter_anim_edit(void) {
  size_t f[MAX_FRAMES];
  if (SV.anim < 0 || !cur_sprite()) return;
  sync_name();
  undo_close_group(&app.undo, id_of(cur_set()));
  SV.anim_edit = 1;
  SV.frame_sel = anim_frames(f, MAX_FRAMES) ? 0 : -1;
  SV.frames_top = 0;
  SV.playing = 1;
  SV.anim_step = SV.anim_frames = 0;
  ws_rmb_trap(0);
  sprite_page_draw();
  set_status("Click sprites below to add frames. Del removes the selected one; Esc when done.");
}

static void leave_anim_edit(void) {
  SV.anim_edit = 0;
  SV.playing = 0;
  sprite_page_draw();
}

int sprite_page_escape(void) {
  if (!SV.anim_edit) return 0;
  leave_anim_edit();
  return 1;
}

static void new_animation(void) {
  int began = edit_begin(0);
  if (c64_add_animation(cur_set()) <= 0) set_status("Not enough memory for an animation.");
  if (edit_end(began, NULL)) {
    SV.anim = (int)c64_animations(cur_set())->u.arr.n - 1;
    enter_anim_edit();
  }
}

/* The Anim button: None, each animation, or a new one. */
static void choose_animation(void) {
  JNode *anims = c64_animations(cur_set());
  static char rows[34][48];
  const char *items[34];
  int n = anims ? (int)anims->u.arr.n : 0, i, k;
  if (n > 32) n = 32;
  strcpy(rows[0], "None");
  items[0] = rows[0];
  for (i = 0; i < n; i++) {
    const JNode *a = anims->u.arr.items[i], *nm = j_get(a, "name"), *fr = j_get(a, "frames");
    char name[32];
    c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                  sizeof name, 1);
    snprintf(rows[i + 1], sizeof rows[i + 1], "%s \267 %lu frames", name,
             (unsigned long)(fr && fr->type == J_ARRAY ? fr->u.arr.n : 0));
    items[i + 1] = rows[i + 1];
  }
  strcpy(rows[n + 1], "New animation");
  items[n + 1] = rows[n + 1];
  k = choose_item("Animation", NULL, items, n + 2, SV.anim + 1, "Choose");
  if (k < 0) return;
  if (k == n + 1) {
    new_animation();
    return;
  }
  SV.anim = k - 1;
  SV.anim_step = SV.anim_frames = 0;
  if (SV.anim < 0) SV.playing = 0;
  draw_title_row();
  draw_preview();
}

/* An edit of the animation (a whole-set undo step), then the panel. */
static void anim_edited(int began) {
  if (edit_end(began, NULL)) {
    draw_anim_panel();
    draw_title_row();
    draw_preview();
  }
}

static void set_frames(const size_t *f, size_t n, int sel) {
  int began = edit_begin(0);
  if (c64_animation_set_frames(cur_set(), (size_t)SV.anim, f, n) <= 0) {
    undo_cancel(&app.undo);
    set_status("Not enough memory.");
    return;
  }
  SV.frame_sel = sel;
  SV.anim_step = SV.anim_frames = 0;
  anim_edited(began);
}

static void add_frame(int sprite) {
  size_t f[MAX_FRAMES];
  size_t n = anim_frames(f, MAX_FRAMES);
  if (!c64_is_frame_sprite(cur_set(), (size_t)sprite)) {
    set_status("Overlays play with their sprite: add the sprite they're on.");
    return;
  }
  if (n >= MAX_FRAMES) {
    set_status("That's as many frames as an animation can have here.");
    return;
  }
  f[n] = (size_t)sprite;
  set_frames(f, n + 1, (int)n);
}

static void remove_frame(void) {
  size_t f[MAX_FRAMES];
  int n = (int)anim_frames(f, MAX_FRAMES), k = SV.frame_sel;
  if (k < 0 || k >= n) return;
  memmove(&f[k], &f[k + 1], (size_t)(n - k - 1) * sizeof f[0]);
  set_frames(f, (size_t)(n - 1), k < n - 1 ? k : n - 2);
}

static void move_frame(int delta) {
  size_t f[MAX_FRAMES], t;
  int n = (int)anim_frames(f, MAX_FRAMES), k = SV.frame_sel, to = k + delta;
  if (k < 0 || to < 0 || to >= n) return;
  t = f[k];
  f[k] = f[to];
  f[to] = t;
  set_frames(f, (size_t)n, to);
}

static void select_frame(int k) {
  size_t f[MAX_FRAMES];
  int n = (int)anim_frames(f, MAX_FRAMES), was = SV.frame_sel, top = SV.frames_top;
  if (n == 0) return;
  if (k < 0) k = 0;
  if (k >= n) k = n - 1;
  SV.frame_sel = k;
  keep_frame_in_view(n);
  if (SV.frames_top != top) {
    draw_anim_panel();
  } else {
    draw_frame_cell(was, f, n);
    draw_frame_cell(k, f, n);
    draw_frames_head(n); /* its buttons follow the selection */
  }
}

static void set_speed(long speed) {
  int began;
  if (speed < 1) speed = 1;
  if (speed > 255) speed = 255;
  if (speed == anim_speed()) return;
  began = edit_begin(0);
  c64_animation_set_speed(cur_set(), (size_t)SV.anim, speed);
  anim_edited(began);
}

static void set_loop(int loop) {
  int began;
  if (loop == anim_loops()) return;
  began = edit_begin(0);
  c64_animation_set_loop(cur_set(), (size_t)SV.anim, loop);
  SV.anim_step = 0;
  anim_edited(began);
}

static void rename_animation(void) {
  char name[48];
  char *utf8;
  int began;
  anim_name(name, sizeof name);
  if (prompt_text("Rename animation", "Name", name, sizeof name, 0) != 1) return;
  utf8 = c64_from_latin1(name);
  if (!utf8) return;
  began = edit_begin(0);
  c64_set_text(cur_anim(), "name", utf8);
  free(utf8);
  if (edit_end(began, NULL)) draw_title_row();
}

static void delete_animation(void) {
  int began = edit_begin(0);
  c64_remove_animation(cur_set(), (size_t)SV.anim);
  if (edit_end(began, NULL)) {
    SV.anim = -1;
    SV.playing = 0;
    SV.anim_edit = 0;
    sprite_page_draw();
    set_status("Animation deleted (Undo brings it back).");
  }
}

/* ---- events */

void sprite_page_button(UWORD code, WORD x, WORD y) {
  int hit;
  if (code == SELECTDOWN || code == MENUDOWN) tip_dismiss();
  update_rmb_trap(x, y);
  switch (code) {
    case SELECTUP:
    case MENUUP:
      stroke_end();
      update_rmb_trap(x, y);
      return;
    case MENUDOWN:
      if (app.rmb_trapped && !SV.stroking) stroke_start(0, x, y);
      return;
    case SELECTDOWN: break;
    default: return;
  }
  if (SV.stroking) return;
  {
    int gx, gy;
    if (grid_cell(x, y, &gx, &gy)) {
      stroke_start(SV.tool == SP_TOOL_ERASE ? 0 : *cur_pen(), x, y);
      return;
    }
  }
  hit = hit_at(x, y);
  if (hit < HIT_SHEET) return;
  if (hit >= H_THUMB && hit <= H_LAST) {
    /* while editing an animation, a sprite below becomes a frame */
    if (SV.anim_edit) add_frame(hit - H_THUMB);
    else select_sprite(hit - H_THUMB);
    return;
  }
  if (hit >= H_FRAME && hit < H_FRAME + MAX_SHOWN_FRAMES) {
    select_frame(SV.frames_top * AG.per_row + hit - H_FRAME);
    return;
  }
  if (hit >= H_RAIL && hit < H_RAIL + rail.n) {
    int r = hit - H_RAIL;
    if (r == RAIL_DETAILS) {
      toggle_details();
      return;
    }
    if (r == RAIL_DRAW) set_tool(SP_TOOL_DRAW);
    else if (r == RAIL_ERASE) set_tool(SP_TOOL_ERASE);
    else if (r == RAIL_FILL) set_tool(SP_TOOL_FILL);
    else transform(r);
    set_status(tools[r].name);
    return;
  }
  if (hit >= H_COLOR && hit < H_COLOR + 16) {
    pick_color(hit - H_COLOR);
    return;
  }
  if (hit >= H_PEN && hit < H_PEN + 4) {
    /* narrow screens: the selected pen's swatch again opens its colours */
    if (L.narrow && grid_shown() && hit - H_PEN == *cur_pen()) toggle_details();
    else choose_pen(hit - H_PEN);
    return;
  }
  switch (hit) {
    case H_MODE_HI: set_mode(0); break;
    case H_MODE_MC: set_mode(1); break;
    case H_X2: toggle_expand("expandX"); break;
    case H_Y2: toggle_expand("expandY"); break;
    case H_DATA:
      SV.hex = !SV.hex;
      draw_data();
      break;
    case H_ADD: add_sprite(); break;
    case H_SET: next_set(1); break;
    case H_STRIP_L: select_sprite(SV.sprite - 1); break;
    case H_STRIP_R: select_sprite(SV.sprite + 1); break;
    case H_UNDO: do_undo(0); break;
    case H_REDO: do_undo(1); break;
    case H_ANIM: choose_animation(); break;
    case H_EDIT: enter_anim_edit(); break;
    case H_DONE: leave_anim_edit(); break;
    case H_RENAME: rename_animation(); break;
    case H_ADELETE: delete_animation(); break;
    case H_SPEED_DN: set_speed(anim_speed() - 1); break;
    case H_SPEED_UP: set_speed(anim_speed() + 1); break;
    case H_LOOP: set_loop(1); break;
    case H_PINGPONG: set_loop(0); break;
    case H_FR_LEFT: move_frame(-1); break;
    case H_FR_RIGHT: move_frame(1); break;
    case H_FR_REMOVE: remove_frame(); break;
    case H_FR_UP:
    case H_FR_DOWN:
      SV.frames_top += hit == H_FR_UP ? -AG.rows : AG.rows;
      if (SV.frames_top < 0) SV.frames_top = 0;
      /* keep the selection on the rows shown */
      SV.frame_sel = SV.frames_top * AG.per_row;
      draw_anim_panel();
      break;
    case H_PLAY: {
      JNode *anims = c64_animations(cur_set());
      if (SV.anim < 0 || !anims) {
        set_status("Choose an animation first (the Anim button).");
        break;
      }
      SV.playing = !SV.playing;
      SV.anim_step = SV.anim_frames = 0;
      draw_title_row();
      draw_preview();
      break;
    }
  }
}

void sprite_page_move(WORD x, WORD y) {
  update_rmb_trap(x, y);
  stroke_move(x, y);
  tip_track(x, y);
}

void sprite_page_key(UWORD raw, UWORD qual) {
  int shift = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
  tip_dismiss();
  if (!cur_sprite()) return;
  if (!SV.anim_edit) {
    TraceTarget t = trace_target();
    if (trace_key(raw, qual, &t)) {
      draw_grid();
      return;
    }
  }
  if (SV.anim_edit) {
    /* cursor keys pick a frame, Shift moves it, Del removes it */
    if (raw == 0x4f) {
      if (shift) move_frame(-1);
      else select_frame(SV.frame_sel - 1);
    } else if (raw == 0x4e) {
      if (shift) move_frame(1);
      else select_frame(SV.frame_sel + 1);
    } else if (raw == 0x4c) {
      select_frame(SV.frame_sel - AG.per_row);
    } else if (raw == 0x4d) {
      select_frame(SV.frame_sel + AG.per_row);
    } else if (raw == 0x46) {
      remove_frame();
    } else if (raw == 0x7a || raw == 0x7b) {
      select_frame(SV.frame_sel + (raw == 0x7a ? -1 : 1));
    }
    return;
  }
  if (raw == 0x7a || raw == 0x7b) {
    /* the wheel steps through the sprites, stopping at the ends */
    int to = SV.sprite + (raw == 0x7a ? -1 : 1);
    if (to >= 0 && to < (int)c64_sprite_count(cur_set())) select_sprite(to);
    return;
  }
  switch (raw) {
    case 0x4f: /* left */
      if (shift) transform(RAIL_LEFT);
      else select_sprite(SV.sprite - 1);
      break;
    case 0x4e: /* right */
      if (shift) transform(RAIL_RIGHT);
      else select_sprite(SV.sprite + 1);
      break;
    case 0x4c:
      if (shift) transform(RAIL_UP);
      break;
    case 0x4d:
      if (shift) transform(RAIL_DOWN);
      break;
  }
}

void sprite_page_vanilla(UWORD ch, UWORD qual) {
  (void)qual;
  tip_dismiss();
  if (!cur_sprite()) return;
  if (SV.anim_edit) {
    switch (ch) {
      case 8: remove_frame(); break;
      case '+':
      case '=': set_speed(anim_speed() + 1); break;
      case '-': set_speed(anim_speed() - 1); break;
      case ' ':
        SV.playing = !SV.playing;
        SV.anim_step = SV.anim_frames = 0;
        draw_preview();
        draw_anim_panel();
        break;
    }
    return;
  }
  switch (ch) {
    case 'p': toggle_details(); break;
    case 'd': set_tool(SP_TOOL_DRAW); break;
    case 'e': set_tool(SP_TOOL_ERASE); break;
    case 'f': set_tool(SP_TOOL_FILL); break;
    case 'h': transform(RAIL_FLIP_H); break;
    case 'v': transform(RAIL_FLIP_V); break;
    case 'i': transform(RAIL_INVERT); break;
    case 'm': set_mode(!cur_mc()); break;
    case 'g':
      SV.no_minor = !SV.no_minor;
      draw_grid();
      set_status(SV.no_minor ? "Fine grid lines off (G shows them)."
                             : "Fine grid lines on (G hides them).");
      break;
    case 'x': toggle_expand("expandX"); break;
    case 'y': toggle_expand("expandY"); break;
    case '1':
    case '2':
    case '3':
    case '4':
      if (ch - '1' < (cur_mc() ? 4 : 2)) choose_pen(ch - '1');
      break;
    case ' ':
      if (SV.anim >= 0) {
        SV.playing = !SV.playing;
        draw_title_row();
        draw_preview();
      }
      break;
  }
}

void sprite_page_gadget(struct Gadget *g, UWORD code) {
  (void)code;
  if (g->GadgetID == GID_SPRITE_NAME) {
    sync_name();
    draw_strip();
  }
}

void sprite_page_tick(void) {
  sync_name();
  ws_tip_tick();
  if (SV.playing && SV.anim >= 0) {
    JNode *anims = c64_animations(cur_set());
    long speed = anims && (size_t)SV.anim < anims->u.arr.n
                     ? c64_int(anims->u.arr.items[SV.anim], "speed", 8)
                     : 8;
    /* INTUITICKS come about ten times a second: 5 PAL frames each, so
       a fast animation may step more than once a tick */
    if (speed < 1) speed = 1;
    SV.anim_frames += 5;
    if (SV.anim_frames >= speed) {
      while (SV.anim_frames >= speed) {
        SV.anim_frames -= (int)speed;
        SV.anim_step++;
      }
      draw_preview();
      update_play_bar();
    }
  }
}

void sprite_page_menu(int id) {
  tip_dismiss();
  if (!cur_set()) return;
  if (id >= M_TR_LOAD && id <= M_TR_PIN_BRUSH) {
    TraceTarget t = trace_target();
    if (cur_sprite() && trace_menu(id, &t)) draw_grid();
    return;
  }
  switch (id) {
    case M_UNDO: do_undo(0); break;
    case M_REDO: do_undo(1); break;
    case M_COPY: copy_pixels(); break;
    case M_PASTE: paste_pixels(); break;
    case M_SP_ADD: add_sprite(); break;
    case M_SP_DUP: structural(c64_duplicate_sprite, -1); break;
    case M_SP_OVERLAY: add_overlay(); break;
    case M_SP_OVERLAY_WITH: overlay_with(); break;
    case M_SP_SEPARATE: separate_overlay(); break;
    case M_SP_LEFT: move_sprite(-1); break;
    case M_SP_RIGHT: move_sprite(1); break;
    case M_SP_DELETE: remove_sprite(); break;
    case M_SET_NEW: new_set(); break;
    case M_SET_DUP: duplicate_set(); break;
    case M_SET_DELETE: delete_set(); break;
    case M_SET_RENAME: rename_set(); break;
    case M_SP_NOTES: edit_notes(); break;
  }
}

static void menu_enable(int menu, int item, int on) {
  if (on) OnMenu(app.win, FULLMENUNUM(menu, item, NOSUB));
  else OffMenu(app.win, FULLMENUNUM(menu, item, NOSUB));
}

void sprite_menus_update(void) {
  int on = app.page == PAGE_SPRITES && app.project && cur_set();
  int has = on && cur_sprite() != NULL;
  int n = on ? (int)c64_sprite_count(cur_set()) : 0;
  int paired = has && (c64_overlay_base(cur_set(), (size_t)SV.sprite) >= 0 ||
                       c64_overlay_of(cur_set(), (size_t)SV.sprite) >= 0);
  if (!app.win || !app.menus) return;
  if (on) {
    TraceTarget t = trace_target();
    trace_menu_target(has ? &t : NULL, NULL, 0);
    trace_menus_update();
    OnMenu(app.win, FULLMENUNUM(MENU_EDIT, NOITEM, NOSUB));
    OnMenu(app.win, FULLMENUNUM(MENU_SPRITE, NOITEM, NOSUB));
  } else {
    OffMenu(app.win, FULLMENUNUM(MENU_EDIT, NOITEM, NOSUB));
    OffMenu(app.win, FULLMENUNUM(MENU_SPRITE, NOITEM, NOSUB));
    return;
  }
  menu_enable(MENU_EDIT, ITEM_COPY, has);
  menu_enable(MENU_EDIT, ITEM_PASTE, has && SV.has_clip);
  menu_enable(MENU_SPRITE, ITEM_SP_DUP, has);
  menu_enable(MENU_SPRITE, ITEM_SP_NOTES, has);
  menu_enable(MENU_SPRITE, ITEM_SP_OVERLAY, has && !paired);
  {
    long tmp[1];
    menu_enable(MENU_SPRITE, ITEM_SP_OVERLAY_WITH, has && !paired && overlay_choices(tmp, 1) > 0);
  }
  menu_enable(MENU_SPRITE, ITEM_SP_SEPARATE, paired);
  menu_enable(MENU_SPRITE, ITEM_SP_LEFT, has && SV.sprite > 0);
  menu_enable(MENU_SPRITE, ITEM_SP_RIGHT, has && SV.sprite < n - 1);
  menu_enable(MENU_SPRITE, ITEM_SP_DELETE, n > 1);
}

/* ---- the CD32 pad */

int sprite_page_pad_grid(PadGrid *g) {
  if (!cur_sprite() || !grid_shown()) return 0;
  G.mc = cur_mc();
  g->x0 = G.gx;
  g->y0 = G.gy;
  g->sx = (WORD)(G.mc ? 2 * G.cw : G.cw);
  g->sy = G.ch;
  g->cols = G.mc ? 12 : 24;
  g->rows = 21;
  return 1;
}

void sprite_page_pad_pen(int dir) {
  int n = cur_mc() ? 4 : 2;
  if (!cur_sprite() || SV.anim_edit) return;
  choose_pen(((*cur_pen() + dir) % n + n) % n);
}
