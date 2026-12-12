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
#include "os/menu_ids.h"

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
  RAIL_COUNT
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
  H_PLAY,
  H_SET,
  H_PEN = HIT_SHEET + 20,    /* + pen value */
  H_COLOR = HIT_SHEET + 30,  /* + C64 colour */
  H_RAIL = HIT_SHEET + 50,   /* + RAIL_* */
  H_THUMB = HIT_SHEET + 100, /* + sprite index */
  H_LAST = HIT_SHEET + 499
};

#define GID_SPRITE_NAME 20

/* 7x7 rail icons */
static const char *const icons[RAIL_COUNT][7] = {
    {".....##", "....###", "...###.", "..###..", ".###...", "##.....", "#......"},
    {".......", "...####", "..#..##", ".#..##.", "####.#.", "#..##..", "####..."},
    {"..#....", ".#.#...", "#...#..", ".#...#.", "..#.##.", "...#.#.", ".....#."},
    {"...#...", "#.....#", "##.#.##", "###.###", "##.#.##", "#.....#", "...#..."},
    {"#######", ".#####.", "..###..", "#.#.#.#", "..###..", ".#####.", "#######"},
    {"...#...", "..###..", ".#####.", "...#...", "...#...", "...#...", "......."},
    {".......", "...#...", "...#...", "...#...", ".#####.", "..###..", "...#..."},
    {".......", "..#....", ".##....", "#######", ".##....", "..#....", "......."},
    {".......", "....#..", "....##.", "#######", "....##.", "....#..", "......."},
    {"#######", "#...###", "#...###", "#...###", "#...###", "#...###", "#######"},
    {"..###..", "#######", ".#####.", ".#.#.#.", ".#.#.#.", ".#.#.#.", "..###.."},
};

static const char *const rail_names[RAIL_COUNT] = {
    "Draw (D)",
    "Erase (E, or the right button)",
    "Fill (F)",
    "Flip horizontally (H)",
    "Flip vertically (V)",
    "Shift up, wrapping (Shift+cursor up)",
    "Shift down, wrapping (Shift+cursor down)",
    "Shift left, wrapping (Shift+cursor left)",
    "Shift right, wrapping (Shift+cursor right)",
    "Invert (I)",
    "Clear the sprite",
};

/* where draw_rail put each tool, and draw_strip the add button, for
   their tooltips */
static WORD rail_top[RAIL_COUNT], rail_bottom[RAIL_COUNT];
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
} SpLayout;

static SpLayout L;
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

static int *cur_pen(void) { return cur_mc() ? &SV.pen_mc : &SV.pen_hires; }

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
  if (SV.pen_hires > 1) SV.pen_hires = 1;
}

void sprite_view_reset(void) {
  memset(&app.sv, 0, sizeof app.sv);
  SV.pen_hires = 1;
  SV.pen_mc = 2;
  SV.anim = -1;
  SV.bg = -1;
}

static WORD wide(WORD h) { return (WORD)((LONG)h * app.aspect_x100 / 100); }

static void layout(void) {
  struct RastPort *rp = RP;
  WORD avail_w, avail_h, header_h, strip_h, ch, rows_w;
  page_frame(&L.x0, &L.y0, &L.x1, &L.y1, &L.status_y);
  L.lh = line_height();
  L.unit = (WORD)(app.tall ? 2 : 1);
  L.content_y = (WORD)(L.y0 + rp->TxHeight + 14);

  /* left column */
  L.left_w = (WORD)(text_width("Multicolour 1 \267 Light") + wide(L.lh) + 10);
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
  L.prev_h = (WORD)(SPRITE_HEIGHT * 2 * L.unit + 8);
  if (L.prev_y + L.prev_h > L.status_y - 4) L.prev_h = (WORD)(L.status_y - 4 - L.prev_y);

  /* the strip of sprites along the bottom */
  L.thumb_h = (WORD)(SPRITE_HEIGHT * L.unit + 4);
  L.thumb_w = (WORD)(wide((WORD)(SPRITE_WIDTH * L.unit)) / 1 + 4);
  strip_h = (WORD)(L.thumb_h + 4);
  L.strip_y = (WORD)(L.status_y - 6 - strip_h);

  /* the grid: square cells, as big as fit */
  header_h = L.lh;
  rows_w = text_width("21") + 6;
  L.rail_x = (WORD)(L.x0 + L.left_w + 12);
  L.gy = (WORD)(L.content_y + header_h);
  avail_h = (WORD)(L.strip_y - 6 - L.gy);
  ch = (WORD)(avail_h / SPRITE_HEIGHT);
  L.rail_h = (WORD)((ch * SPRITE_HEIGHT) / (RAIL_COUNT + 1));
  if (L.rail_h > L.lh + 4) L.rail_h = (WORD)(L.lh + 4);
  if (L.rail_h < 9) L.rail_h = 9;
  L.rail_w = (WORD)(wide((WORD)(L.rail_h - 2)) + 2);
  L.rail_y = L.gy;
  L.rows_x = (WORD)(L.rail_x + L.rail_w + 6);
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

static ULONG bg_pen(void) { return SV.bg < 0 ? PEN_PAPER : (ULONG)PEN_C64(SV.bg); }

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
static int cell_on_top;

static void prepare_cells(void) { cell_other = pair_other(&cell_on_top); }

static void draw_cell(int hx, int y) {
  JNode *set = cur_set(), *sprite = cur_sprite(), *other = cell_other;
  int mc = cur_mc(), on_top = cell_on_top, e, o = -1, span = mc ? 2 : 1;
  WORD x0, y0, x1, y1;
  if (!sprite) return;
  if (mc) hx &= ~1;
  e = pixel_color(set, sprite, hx, y);
  if (other) o = pixel_color(set, other, hx, y);
  x0 = (WORD)(L.gx + hx * L.cw + 1);
  y0 = (WORD)(L.gy + y * L.ch + 1);
  x1 = (WORD)(L.gx + (hx + span) * L.cw - 1);
  y1 = (WORD)(L.gy + (y + 1) * L.ch - 1);
  if (SV.no_minor) {
    /* only the heavy lines: cells meet, except at a byte or 7-row line */
    if (hx % 8) x0--;
    if (y % 7) y0--;
  } else {
    if (L.cw < 4) x0--;
    if (L.ch < 4) y0--;
  }
  if (e >= 0) draw_fill(x0, y0, x1, y1, (ULONG)PEN_C64(e));
  else if (SV.bg < 0) draw_stipple(x0, y0, x1, y1, PEN_RULE_SOFT, PEN_PAPER);
  else draw_fill(x0, y0, x1, y1, bg_pen());
  /* the layer not being edited: a dot, under or over the edited one */
  if (o >= 0 && (on_top || e < 0)) {
    WORD w = (WORD)(x1 - x0 + 1), h = (WORD)(y1 - y0 + 1);
    WORD dx = (WORD)(w / 3), dy = (WORD)(h / 3);
    if (dx < 1) dx = 0;
    if (dy < 1) dy = 0;
    draw_fill((WORD)(x0 + dx), (WORD)(y0 + dy), (WORD)(x1 - dx), (WORD)(y1 - dy),
              (ULONG)PEN_C64(o));
  }
}

static void draw_grid(void) {
  WORD w = (WORD)(L.cw * SPRITE_WIDTH), h = (WORD)(L.ch * SPRITE_HEIGHT), i;
  int x, y, mc = cur_mc();
  char label[8];
  prepare_cells();
  /* lines: minor between pixels, heavy every byte and every 7 rows */
  draw_fill(L.gx, L.gy, (WORD)(L.gx + w), (WORD)(L.gy + h), PEN_GRID_MINOR);
  for (i = 0; i <= SPRITE_WIDTH; i += 8) {
    draw_fill((WORD)(L.gx + i * L.cw), L.gy, (WORD)(L.gx + i * L.cw), (WORD)(L.gy + h), PEN_RULE);
  }
  for (i = 0; i <= SPRITE_HEIGHT; i += 7) {
    draw_hline(L.gx, (WORD)(L.gx + w), (WORD)(L.gy + i * L.ch), PEN_RULE);
  }
  for (y = 0; y < SPRITE_HEIGHT; y++) {
    for (x = 0; x < SPRITE_WIDTH; x += mc ? 2 : 1) draw_cell(x, y);
  }
  /* byte labels above, row numbers beside */
  draw_fill(L.gx, (WORD)(L.gy - L.lh), (WORD)(L.gx + w), (WORD)(L.gy - 1), PEN_PAPER);
  for (i = 0; i < 3; i++) {
    WORD cx = (WORD)(L.gx + i * 8 * L.cw + 4 * L.cw);
    snprintf(label, sizeof label, L.cw * 8 >= text_width("BYTE 0") + 4 ? "BYTE %d" : "%d",
             (int)i);
    draw_text((WORD)(cx - text_width(label) / 2), (WORD)(L.gy - L.lh + 1), PEN_MUTED, label);
  }
  draw_fill(L.rows_x, L.gy, (WORD)(L.gx - 2), (WORD)(L.gy + h), PEN_PAPER);
  if (L.ch >= RP->TxHeight) {
    for (y = 0; y < SPRITE_HEIGHT; y++) {
      snprintf(label, sizeof label, "%d", y + 1);
      draw_text_right((WORD)(L.gx - 4), (WORD)(L.gy + y * L.ch + (L.ch - RP->TxHeight) / 2),
                      PEN_MUTED, label);
    }
  } else {
    for (y = 0; y < SPRITE_HEIGHT; y += 7) {
      snprintf(label, sizeof label, "%d", y + 1);
      draw_text_right((WORD)(L.gx - 4), (WORD)(L.gy + y * L.ch), PEN_MUTED, label);
    }
  }
}

/* ---- data bytes beside the grid */

static void draw_data_row(int y) {
  const uint8_t *d = c64_sprite_data(cur_sprite());
  WORD bw = (WORD)(L.data_w / 3), ry = (WORD)(L.gy + y * L.ch);
  int i;
  char t[8];
  if (!L.data_w || !d) return;
  draw_fill(L.data_x, ry, (WORD)(L.data_x + L.data_w), (WORD)(ry + L.ch - 1), PEN_PAPER);
  for (i = 0; i < 3; i++) {
    int v = d[y * 3 + i];
    snprintf(t, sizeof t, SV.hex ? "$%02X" : "%d", v);
    draw_text_right((WORD)(L.data_x + (i + 1) * bw - 6),
                    (WORD)(ry + (L.ch - RP->TxHeight) / 2), v ? PEN_TEXT : PEN_RULE, t);
  }
  if (y == 6 || y == 13) {
    draw_hline(L.data_x, (WORD)(L.data_x + L.data_w), (WORD)(ry + L.ch), PEN_RULE_SOFT);
  }
}

static void draw_data(void) {
  int y;
  remove_hits(H_DATA, H_DATA);
  if (!L.data_w) return;
  draw_fill(L.data_x, (WORD)(L.gy - L.lh), (WORD)(L.data_x + L.data_w), (WORD)(L.gy - 1),
            PEN_PAPER);
  draw_text(L.data_x, (WORD)(L.gy - L.lh + 1), PEN_MUTED, SV.hex ? "DATA (HEX)" : "DATA");
  for (y = 0; y < SPRITE_HEIGHT; y++) draw_data_row(y);
  add_hit(L.data_x, (WORD)(L.gy - L.lh), (WORD)(L.data_x + L.data_w),
          (WORD)(L.gy + SPRITE_HEIGHT * L.ch), H_DATA);
}

/* ---- sprite images (preview, strip) */

/* Draws a sprite at sx x sy screen pixels per hires pixel. */
static void draw_sprite_image(const JNode *set, const JNode *sprite, WORD x, WORD y, WORD sx,
                              WORD sy, int with_overlay, ULONG bg) {
  int8_t px[SPRITE_WIDTH * SPRITE_HEIGHT];
  int row, col;
  c64_render_sprite(set, sprite, with_overlay, px);
  for (row = 0; row < SPRITE_HEIGHT; row++) {
    col = 0;
    while (col < SPRITE_WIDTH) {
      int c = px[row * SPRITE_WIDTH + col], end = col + 1;
      while (end < SPRITE_WIDTH && px[row * SPRITE_WIDTH + end] == c) end++;
      draw_fill((WORD)(x + col * sx), (WORD)(y + row * sy), (WORD)(x + end * sx - 1),
                (WORD)(y + (row + 1) * sy - 1), c >= 0 ? (ULONG)PEN_C64(c) : bg);
      col = end;
    }
  }
}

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
  WORD x0 = L.x0, x1 = (WORD)(L.x0 + L.left_w), y0 = L.prev_y, y1 = (WORD)(L.prev_y + L.prev_h);
  WORD sx, sy, w, h;
  ULONG bg = SV.bg < 0 ? (ULONG)PEN_C64(6) : (ULONG)PEN_C64(SV.bg);
  if (L.prev_h < SPRITE_HEIGHT * L.unit + 4) return;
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
  draw_sprite_image(set, s, (WORD)((x0 + x1 - w) / 2), (WORD)((y0 + y1 - h) / 2), sx, sy, 1, bg);
}

/* ---- the left column */

static const char *pen_label(int value, char *buf, size_t size) {
  JNode *set = cur_set(), *s = cur_sprite();
  int mc = cur_mc();
  if (value == 0) return "Transparent";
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
  if (value == 0) return -1;
  if (!cur_mc() || value == 2) return (int)c64_int(s, "color", 0) & 15;
  return (int)c64_int(set, value == 1 ? "multicolor1" : "multicolor2", 0) & 15;
}

static void draw_toggle(WORD x0, WORD y, WORD x1, const char *label, int on, int id) {
  WORD h = (WORD)(L.lh + 1);
  draw_fill(x0, y, x1, (WORD)(y + h), on ? PEN_ACCENT : PEN_PAPER);
  draw_frame(x0, y, x1, (WORD)(y + h), on ? PEN_PRIMARY : PEN_RULE_SOFT);
  draw_text((WORD)((x0 + x1 - text_width(label)) / 2), (WORD)(y + 3),
            on ? PEN_PRIMARY : PEN_TEXT, label);
  add_hit(x0, y, x1, (WORD)(y + h), id);
}

static void draw_pens(void) {
  int mc = cur_mc(), n = mc ? 4 : 2, v, pen = *cur_pen();
  WORD x0 = L.x0, x1 = (WORD)(L.x0 + L.left_w), sw = wide((WORD)(L.pen_h - 4));
  char buf[48];
  remove_hits(H_PEN, H_PEN + 3);
  draw_fill(x0, L.pens_y, x1, (WORD)(L.pens_y + 4 * L.pen_h), PEN_PAPER);
  for (v = 0; v < n; v++) {
    WORD y = (WORD)(L.pens_y + v * L.pen_h);
    int c = pen_color(v);
    if (v == pen) {
      draw_fill(x0, y, x1, (WORD)(y + L.pen_h - 1), PEN_ACCENT);
      draw_fill(x0, y, (WORD)(x0 + 1), (WORD)(y + L.pen_h - 1), PEN_PRIMARY);
    }
    if (c >= 0) {
      draw_fill((WORD)(x0 + 4), (WORD)(y + 2), (WORD)(x0 + 4 + sw), (WORD)(y + L.pen_h - 3),
                (ULONG)PEN_C64(c));
    } else {
      draw_frame((WORD)(x0 + 4), (WORD)(y + 2), (WORD)(x0 + 4 + sw), (WORD)(y + L.pen_h - 3),
                 PEN_RULE);
    }
    draw_frame((WORD)(x0 + 4), (WORD)(y + 2), (WORD)(x0 + 4 + sw), (WORD)(y + L.pen_h - 3),
               PEN_RULE);
    draw_text_fit((WORD)(x0 + sw + 10), (WORD)(y + 2), (WORD)(x1 - x0 - sw - 12),
                  v == pen ? PEN_PRIMARY : PEN_TEXT, pen_label(v, buf, sizeof buf));
    add_hit(x0, y, x1, (WORD)(y + L.pen_h - 1), H_PEN + v);
  }
}

static void draw_palette(void) {
  int c, sel = pen_color(*cur_pen());
  remove_hits(H_COLOR, H_COLOR + 15);
  for (c = 0; c < 16; c++) {
    WORD x = (WORD)(L.x0 + (c % 8) * L.pal_cw), y = (WORD)(L.pal_y + (c / 8) * L.pal_ch);
    WORD x1 = (WORD)(x + L.pal_cw - 2), y1 = (WORD)(y + L.pal_ch - 2);
    draw_fill(x, y, (WORD)(x1 + 1), (WORD)(y1 + 1), PEN_PAPER);
    draw_fill(x, y, x1, y1, (ULONG)PEN_C64(c));
    if (c == sel) {
      draw_frame(x, y, x1, y1, PEN_TEXT);
      draw_frame((WORD)(x + 1), (WORD)(y + 1), (WORD)(x1 - 1), (WORD)(y1 - 1), PEN_PAPER);
    } else {
      draw_frame(x, y, x1, y1, PEN_RULE_SOFT);
    }
    add_hit(x, y, x1, y1, H_COLOR + c);
  }
}

static void draw_title_row(void);

static void draw_left(void) {
  JNode *s = cur_sprite();
  WORD x0 = L.x0, x1 = (WORD)(L.x0 + L.left_w), half = (WORD)(L.left_w / 2), cw;
  int mc = cur_mc(), long_labels = text_width("Single colour") + 8 < half;
  remove_hits(H_MODE_HI, H_BG);
  draw_fill(x0, L.content_y, x1, (WORD)(L.status_y - 4), PEN_PAPER);
  draw_toggle(x0, L.mode_y, (WORD)(x0 + half - 2), long_labels ? "Single colour" : "Single",
              !mc, H_MODE_HI);
  draw_toggle((WORD)(x0 + half + 2), L.mode_y, x1, long_labels ? "Multi-colour" : "Multi", mc,
              H_MODE_MC);
  draw_pens();
  draw_palette();
  /* preview chips */
  cw = (WORD)((L.left_w - 8) / 3);
  draw_toggle(x0, L.chips_y, (WORD)(x0 + cw), "X\3272", s && c64_flag(s, "expandX"), H_X2);
  draw_toggle((WORD)(x0 + cw + 4), L.chips_y, (WORD)(x0 + 2 * cw + 4), "Y\3272",
              s && c64_flag(s, "expandY"), H_Y2);
  draw_toggle((WORD)(x0 + 2 * cw + 8), L.chips_y, x1, "Bg", 0, H_BG);
  {
    WORD bx = (WORD)(x1 - 6 - wide(6)), by = (WORD)(L.chips_y + 4);
    if (SV.bg >= 0) draw_fill(bx, by, (WORD)(bx + wide(6)), (WORD)(by + 5), (ULONG)PEN_C64(SV.bg));
    draw_frame(bx, by, (WORD)(bx + wide(6)), (WORD)(by + 5), PEN_RULE);
  }
  draw_preview();
  /* the fill above went over the name gadget, and the title shows the index */
  if (g_name) RefreshGList(g_name, app.win, NULL, 1);
  draw_title_row();
}

/* ---- the rail */

static void draw_rail(void) {
  int i;
  WORD y = L.rail_y;
  WORD py = (WORD)((L.rail_h - 2) / 7), px = wide(py);
  if (py < 1) py = 1;
  if (px < 1) px = 1;
  remove_hits(H_RAIL, H_RAIL + RAIL_COUNT - 1);
  draw_fill(L.rail_x, L.rail_y, (WORD)(L.rail_x + L.rail_w), (WORD)(L.gy + SPRITE_HEIGHT * L.ch),
            PEN_PAPER);
  for (i = 0; i < RAIL_COUNT; i++) {
    int on = (i == RAIL_DRAW && SV.tool == SP_TOOL_DRAW) ||
             (i == RAIL_ERASE && SV.tool == SP_TOOL_ERASE) ||
             (i == RAIL_FILL && SV.tool == SP_TOOL_FILL);
    WORD x0 = L.rail_x, x1 = (WORD)(L.rail_x + L.rail_w), y1 = (WORD)(y + L.rail_h - 1);
    WORD ix = (WORD)((x0 + x1 + 1 - 7 * px) / 2), iy = (WORD)((y + y1 + 1 - 7 * py) / 2);
    int r, c;
    if (i == RAIL_FLIP_H || i == RAIL_UP || i == RAIL_INVERT) {
      draw_hline((WORD)(x0 + 3), (WORD)(x1 - 3), (WORD)(y + 1), PEN_RULE_SOFT);
      y = (WORD)(y + 4);
      y1 = (WORD)(y + L.rail_h - 1);
      iy = (WORD)((y + y1 + 1 - 7 * py) / 2);
    }
    draw_fill(x0, y, x1, y1, on ? PEN_PRIMARY : PEN_PAPER);
    draw_frame(x0, y, x1, y1, on ? PEN_PRIMARY : PEN_RULE_SOFT);
    for (r = 0; r < 7; r++) {
      for (c = 0; c < 7; c++) {
        if (icons[i][r][c] == '#') {
          draw_fill((WORD)(ix + c * px), (WORD)(iy + r * py), (WORD)(ix + (c + 1) * px - 1),
                    (WORD)(iy + (r + 1) * py - 1), on ? PEN_PAPER : PEN_TEXT);
        }
      }
    }
    add_hit(x0, y, x1, y1, H_RAIL + i);
    rail_top[i] = y;
    rail_bottom[i] = y1;
    y = (WORD)(y1 + 2);
  }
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
    draw_sprite_image(set, s, (WORD)(x + 2), (WORD)(y + 2), wide(L.unit), L.unit, 1,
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
static WORD button(WORD x1, WORD y, const char *label, int primary, int enabled, int id) {
  WORD x0 = draw_button(x1, y, label, primary, id);
  if (!enabled) {
    draw_fill((WORD)(x0 + 1), (WORD)(y + 1), (WORD)(x1 - 1), (WORD)(y + line_height() + 1),
              PEN_PAPER);
    draw_text((WORD)(x0 + 8), (WORD)(y + 3), PEN_RULE_SOFT, label);
  }
  return x0;
}

/* "<SET NAME> [3]" (with the layer of an overlay pair), the set name
   upper-cased (ASCII) and cut to fit in w. */
static void title_text(char *out, size_t size, WORD w) {
  JNode *set = cur_set();
  const JNode *nm = j_get(set, "name");
  long base = c64_overlay_base(set, (size_t)SV.sprite);
  long over = c64_overlay_of(set, (size_t)SV.sprite);
  char name[64], suffix[24];
  size_t n, i;
  c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                sizeof name, 1);
  for (i = 0; name[i]; i++) {
    if (name[i] >= 'a' && name[i] <= 'z') name[i] = (char)(name[i] - 32);
  }
  if (c64_sprite_count(set) == 0) suffix[0] = 0;
  else snprintf(suffix, sizeof suffix, " [%d%s]", SV.sprite,
                base >= 0 ? " FRONT" : over >= 0 ? " BACK" : "");
  snprintf(out, size, "%s%s", name, suffix);
  if (text_width(out) <= w) return;
  for (n = strlen(name); n > 1; n--) {
    snprintf(out, size, "%.*s...%s", (int)(n - 1), name, suffix);
    if (text_width(out) <= w) return;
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
  draw_fill(L.x0, y, L.x1, (WORD)(L.y0 + RP->TxHeight + 1), PEN_PAPER);
  bx = button(L.x1, y, "Redo", 0, undo_can_redo(&app.undo, aid), H_REDO);
  bx = button((WORD)(bx - 4), y, "Undo", 0, undo_can_undo(&app.undo, aid), H_UNDO);
  bx = button((WORD)(bx - 10), y, SV.playing ? "Stop" : "Play", SV.playing, SV.anim >= 0,
              H_PLAY);
  if (SV.anim >= 0 && anims) {
    const JNode *nm = j_get(anims->u.arr.items[SV.anim], "name");
    c64_to_latin1(nm && nm->type == J_STRING ? nm->u.text.s : "", nm ? nm->u.text.len : 0, name,
                  sizeof name, 1);
  } else {
    strcpy(name, anims && anims->u.arr.n ? "None" : "None yet");
  }
  snprintf(label, sizeof label, "Anim: %.14s", name);
  /* the Anim button goes if the title would not fit beside it */
  ax = (WORD)(bx - 4 - text_width(label) - 16);
  title_text(title, sizeof title, (WORD)(ax - 12 - L.x0));
  show_anim = text_width(title) <= ax - 12 - L.x0;
  if (show_anim) button((WORD)(bx - 4), y, label, 0, anims && anims->u.arr.n, H_ANIM);
  room = (WORD)((show_anim ? ax : bx) - 12 - L.x0);
  title_text(title, sizeof title, room);
  draw_title(L.x0, L.x1, L.y0, title);
  /* click the title for the next set */
  add_hit(L.x0, y, (WORD)(L.x0 + text_width(title) + 2), (WORD)(L.y0 + RP->TxHeight + 1), H_SET);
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
  ng.ng_LeftEdge = (WORD)(L.x0 + label_w);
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

/* ---- tooltips on the tool rail: after the pointer rests on a tool for
   about 0.4s, its name in a box beside it. The screen under the box is
   kept and put back. */

/* the tip being waited for or shown: a rail tool (0..RAIL_COUNT-1),
   TIP_ADD, or -1 */
#define TIP_ADD RAIL_COUNT
static int tip_hover = -1;
static int tip_ticks;        /* INTUITICKS on it; negative after a click */
static struct BitMap *tip_bm;
static WORD tip_x, tip_y, tip_w, tip_h;

static void tip_hide(void) {
  struct RastPort save;
  if (!tip_bm) return;
  InitRastPort(&save);
  save.BitMap = tip_bm;
  ClipBlit(&save, 0, 0, RP, tip_x, tip_y, tip_w, tip_h, 0xC0);
  WaitBlit();
  FreeBitMap(tip_bm);
  tip_bm = NULL;
}

/* A redraw is under way: the box is gone, and nothing to put back. */
static void tip_forget(void) {
  if (tip_bm) {
    FreeBitMap(tip_bm);
    tip_bm = NULL;
  }
}

static void tip_show(int r) {
  struct RastPort save;
  const char *text = r == TIP_ADD ? "Add a sprite (Right Amiga + +)" : rail_names[r];
  WORD lh = RP->TxHeight;
  tip_w = (WORD)(text_width(text) + 12);
  tip_h = (WORD)(lh + 6);
  if (r == TIP_ADD) {
    /* above the button, right edges lined up */
    tip_x = (WORD)(L.x1 - tip_w + 1);
    tip_y = (WORD)(add_y0 - tip_h - 3);
    if (tip_x < L.x0) tip_x = L.x0;
  } else {
    tip_x = (WORD)(L.rail_x + L.rail_w + 4);
    tip_y = (WORD)((rail_top[r] + rail_bottom[r] + 1 - tip_h) / 2);
  }
  if (tip_x + tip_w > L.x1 + 1) tip_w = (WORD)(L.x1 + 1 - tip_x);
  if (tip_w < 16) return;
  tip_bm = AllocBitMap((ULONG)tip_w, (ULONG)tip_h, RP->BitMap->Depth, 0, RP->BitMap);
  if (!tip_bm) return;
  InitRastPort(&save);
  save.BitMap = tip_bm;
  ClipBlit(RP, tip_x, tip_y, &save, 0, 0, tip_w, tip_h, 0xC0);
  WaitBlit();
  draw_fill(tip_x, tip_y, (WORD)(tip_x + tip_w - 1), (WORD)(tip_y + tip_h - 1), PEN_TEXT);
  draw_text_fit((WORD)(tip_x + 6), (WORD)(tip_y + 3), (WORD)(tip_w - 12), PEN_PAPER, text);
}

/* The pointer moved: a new tool starts the wait over. */
static void tip_track(WORD x, WORD y) {
  int h = SV.stroking ? -1 : hit_at(x, y);
  int r = h >= H_RAIL && h < H_RAIL + RAIL_COUNT ? h - H_RAIL : h == H_ADD ? TIP_ADD : -1;
  if (r == tip_hover) return;
  tip_hide();
  tip_hover = r;
  tip_ticks = 0;
}

/* A click or key: away with it, until the pointer moves to another tool. */
static void tip_dismiss(void) {
  tip_hide();
  tip_ticks = -32000;
}

void sprite_page_draw(void) {
  tip_forget();
  if (!cur_set()) return;
  layout();
  draw_left(); /* and the title row */
  if (c64_sprite_count(cur_set()) == 0) {
    draw_fill(L.rail_x, L.content_y, L.x1, (WORD)(L.strip_y - 4), PEN_PAPER);
    draw_text(L.rail_x, (WORD)(L.content_y + 20), PEN_MUTED, "This set has no sprites yet.");
    draw_text(L.rail_x, (WORD)(L.content_y + 20 + L.lh), PEN_MUTED,
              "Choose + Add to make one.");
  } else {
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
  if (c64_sprite_count(cur_set()) > 0) create_name_gadget();
  sprite_page_draw();
}

static void sync_name(void);

void sprite_page_leave(void) {
  tip_dismiss();
  tip_hover = -1;
  sync_name();
  SV.stroking = 0;
  if (app.rmb_trapped && app.win) {
    Forbid();
    app.win->Flags &= ~WFLG_RMBTRAP;
    Permit();
  }
  app.rmb_trapped = 0;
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
}

/* Recolours the selected pen: the sprite's colour or the set's MC1 / MC2. */
static void pick_color(int c) {
  int pen = *cur_pen(), began;
  if (pen == 0) {
    set_status("Transparent shows the background. Choose another pen to recolour it.");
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
  int hx, row;
  if (!cur_sprite() || mx < L.gx || my < L.gy) return 0;
  hx = (mx - L.gx) / L.cw;
  row = (my - L.gy) / L.ch;
  if (hx >= SPRITE_WIDTH || row >= SPRITE_HEIGHT) return 0;
  *x = cur_mc() ? hx >> 1 : hx;
  *y = row;
  return 1;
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
  if (!grid_cell(mx, my, &x, &y)) {
    /* off the grid: clamp, so a fast stroke still reaches the edge */
    int hx = (mx - L.gx) / (L.cw ? L.cw : 1), row = (my - L.gy) / (L.ch ? L.ch : 1);
    if (hx < 0) hx = 0;
    if (hx >= SPRITE_WIDTH) hx = SPRITE_WIDTH - 1;
    if (row < 0) row = 0;
    if (row >= SPRITE_HEIGHT) row = SPRITE_HEIGHT - 1;
    x = cur_mc() ? hx >> 1 : hx;
    y = row;
  }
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
  int x, y, over = grid_cell(mx, my, &x, &y) || SV.stroking;
  if (over == app.rmb_trapped) return;
  Forbid();
  if (over) app.win->Flags |= WFLG_RMBTRAP;
  else app.win->Flags &= ~WFLG_RMBTRAP;
  Permit();
  app.rmb_trapped = over;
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
  if (c64_add_sprite_set(app.project) <= 0) {
    set_status("Not enough memory for another sprite set.");
    return;
  }
  mark_dirty();
  open_sprite_set((int)c64_count(app.project, "spriteSets") - 1);
}

static void duplicate_set(void) {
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

static void next_set(int delta) {
  int n = (int)c64_count(app.project, "spriteSets");
  if (n < 2) {
    set_status("This project has one sprite set. Sprite > New sprite set makes another.");
    return;
  }
  sync_name();
  open_sprite_set(((SV.set + delta) % n + n) % n);
}

static void next_animation(int delta) {
  JNode *anims = c64_animations(cur_set());
  int n = anims ? (int)anims->u.arr.n : 0;
  if (n == 0) {
    set_status("No animations in this set yet (making them comes next).");
    return;
  }
  /* None, then each animation */
  SV.anim = ((SV.anim + 1 + delta) % (n + 1) + (n + 1)) % (n + 1) - 1;
  SV.anim_step = 0;
  SV.anim_frames = 0;
  if (SV.anim < 0) SV.playing = 0;
  draw_title_row();
  draw_preview();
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
    select_sprite(hit - H_THUMB);
    return;
  }
  if (hit >= H_RAIL && hit < H_RAIL + RAIL_COUNT) {
    int r = hit - H_RAIL;
    if (r == RAIL_DRAW) set_tool(SP_TOOL_DRAW);
    else if (r == RAIL_ERASE) set_tool(SP_TOOL_ERASE);
    else if (r == RAIL_FILL) set_tool(SP_TOOL_FILL);
    else transform(r);
    set_status(rail_names[r]);
    return;
  }
  if (hit >= H_COLOR && hit < H_COLOR + 16) {
    pick_color(hit - H_COLOR);
    return;
  }
  if (hit >= H_PEN && hit < H_PEN + 4) {
    choose_pen(hit - H_PEN);
    return;
  }
  switch (hit) {
    case H_MODE_HI: set_mode(0); break;
    case H_MODE_MC: set_mode(1); break;
    case H_X2: toggle_expand("expandX"); break;
    case H_Y2: toggle_expand("expandY"); break;
    case H_BG:
      /* paper, then each colour */
      SV.bg = SV.bg >= 15 ? -1 : SV.bg + 1;
      after_sprite_change();
      break;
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
    case H_ANIM: next_animation(1); break;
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
  switch (ch) {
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
  if (tip_hover >= 0 && !tip_bm && ++tip_ticks == 4) tip_show(tip_hover);
  if (SV.playing && SV.anim >= 0) {
    JNode *anims = c64_animations(cur_set());
    long speed = anims && (size_t)SV.anim < anims->u.arr.n
                     ? c64_int(anims->u.arr.items[SV.anim], "speed", 8)
                     : 8;
    /* INTUITICKS come about ten times a second: 5 PAL frames each */
    SV.anim_frames += 5;
    if (SV.anim_frames >= speed) {
      SV.anim_frames = 0;
      SV.anim_step++;
      draw_preview();
    }
  }
}

void sprite_page_menu(int id) {
  tip_dismiss();
  if (!cur_set()) return;
  switch (id) {
    case M_UNDO: do_undo(0); break;
    case M_REDO: do_undo(1); break;
    case M_COPY: copy_pixels(); break;
    case M_PASTE: paste_pixels(); break;
    case M_SP_ADD: add_sprite(); break;
    case M_SP_DUP: structural(c64_duplicate_sprite, -1); break;
    case M_SP_OVERLAY: add_overlay(); break;
    case M_SP_SEPARATE: separate_overlay(); break;
    case M_SP_LEFT: move_sprite(-1); break;
    case M_SP_RIGHT: move_sprite(1); break;
    case M_SP_DELETE: remove_sprite(); break;
    case M_SET_NEW: new_set(); break;
    case M_SET_DUP: duplicate_set(); break;
    case M_SET_DELETE: delete_set(); break;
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
  menu_enable(MENU_SPRITE, ITEM_SP_OVERLAY, has && !paired);
  menu_enable(MENU_SPRITE, ITEM_SP_SEPARATE, paired);
  menu_enable(MENU_SPRITE, ITEM_SP_LEFT, has && SV.sprite > 0);
  menu_enable(MENU_SPRITE, ITEM_SP_RIGHT, has && SV.sprite < n - 1);
  menu_enable(MENU_SPRITE, ITEM_SP_DELETE, n > 1);
}
