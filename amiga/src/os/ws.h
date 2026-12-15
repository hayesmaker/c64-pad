/*
 * Worksheet widgets shared by the Sprite and Character Worksheets: the
 * pixel grid with its labels and data bytes, the tool rail, pens and
 * palette, toggles and buttons, tooltips and the right-button trap.
 * Pages keep their own layout and state; these only draw and hit-test.
 */
#ifndef C64PAD_WS_H
#define C64PAD_WS_H

#include <exec/types.h>
#include <stddef.h>
#include <stdint.h>

/* Screen width for a height, so cells and swatches look square. */
WORD ws_wide(WORD h);

/* ---- the pixel grid */

/* ---- tracing paper: grey pixels over (or under) a drawing */

struct TraceImage;
typedef struct WsTrace {
  const struct TraceImage *img; /* grey, shrunk by k */
  int k;
  /* image column per screen x from x0 (nx of them), row per screen y from
     y0; -1 where the image isn't */
  const long *xs, *ys;
  WORD x0, y0;
  long nx, ny;
  int opacity; /* percent */
  int under;   /* only on empty pixels */
} WsTrace;

/* Puts the trace on the window in x0..x1, y0..y1 (inclusive) where may()
   allows (NULL: everywhere). */
void ws_trace_area(const WsTrace *t, WORD x0, WORD y0, WORD x1, WORD y1, int (*may)(WORD x, WORD y, void *ctx),
                   void *ctx);
/* Frees the line buffers (closing the screen). */
void ws_trace_free(void);

typedef struct WsGrid {
  int w, h;          /* in hires pixels: 24x21, 8x8 */
  int bytes_per_row; /* 3 for a sprite, 1 for a char */
  int heavy_rows;    /* a heavy line every n rows (7), or 0 */
  int heavy_cols;    /* and every n hires columns (8) */
  int row_first;     /* the first row's number: 1 for sprites, 0 for chars */
  WORD gx, gy, cw, ch; /* origin and size of a hires pixel's cell */
  WORD rows_x;       /* left edge of the row numbers */
  WORD label_h;      /* height of the byte labels row above the grid */
  WORD data_x, data_w; /* data bytes beside the grid (0 width: none) */
  int no_minor;      /* no fine lines between pixels */
  int hex;           /* data bytes in hex */
  int mc;            /* multicolour pixels: cells two wide */
  const uint8_t *data; /* the bytes, for the data column */
  /* The C64 colour of hires pixel (hx, y), or -1 for see-through. */
  int (*color)(int hx, int y);
  /* A second, faded layer drawn as a dot (or NULL): its colour or -1. */
  int (*other)(int hx, int y);
  int other_on_top;
  int bg; /* see-through cells: -1 for the stipple, or a C64 colour */
  /* tracing paper over the cells (NULL: none); with under, only on cells
     that are see-through or of colour trace_empty (-1: none) */
  const WsTrace *trace;
  int trace_empty;
} WsGrid;

void ws_grid_draw(const WsGrid *g); /* lines, cells, byte and row labels */
void ws_grid_cell(const WsGrid *g, int hx, int y);
/* The pixel (in the mode's units) under the mouse; with clamp, a point
   off the grid gives the nearest pixel. Returns 0 when off the grid. */
int ws_grid_hit(const WsGrid *g, WORD mx, WORD my, int clamp, int *x, int *y);
void ws_data_draw(const WsGrid *g, int hit_id);
void ws_data_row(const WsGrid *g, int y);

/* ---- pictures */

struct JNode;
/* A sprite at sx x sy screen pixels a hires pixel; bg for see-through. */
void ws_sprite_image(const struct JNode *set, const struct JNode *sprite, WORD x, WORD y, WORD sx,
                     WORD sy, int with_overlay, ULONG bg);
/* Char i of a charset on ECM background k, sx x sy screen pixels a pixel. */
void ws_char_image(const struct JNode *cs, size_t i, int k, WORD x, WORD y, WORD sx, WORD sy);

/* ---- the tool rail */

typedef struct WsTool {
  const char *icon[7]; /* 7x7, '#' set */
  const char *name;    /* for the tooltip and status line */
  int gap_before;      /* a thin rule above, starting a group */
} WsTool;

typedef struct WsRail {
  const WsTool *tools;
  int n;
  WORD x, y, w, h; /* left, top, width, height of one tool */
  WORD bottom;     /* cleared down to here */
  int hit_base;    /* tool i is hit id hit_base + i */
  int cols;        /* 2 or more: tools in rows side by side (no group rules) */
  WORD top[16], bot[16]; /* where each tool went, for tooltips */
} WsRail;

/* on(i): whether tool i shows as chosen. */
void ws_rail_draw(WsRail *r, int (*on)(int i));
/* Height the rail needs for its tools at tool height h. */
WORD ws_rail_height(const WsTool *tools, int n, WORD h, int cols);

/* ---- pens and palette */

typedef struct WsPen {
  char label[56]; /* latin1 */
  int color;      /* C64 colour, or -1 (see-through: an empty swatch) */
} WsPen;

void ws_pens_draw(WORD x0, WORD x1, WORD y, WORD pen_h, const WsPen *pens, int n, int sel,
                  int hit_base, int rows);
/* Colours from `limit` up are greyed and not clickable (sel -1: none). */
void ws_palette_draw(WORD x0, WORD y, WORD cw, WORD ch, int sel_color, int limit, int hit_base);

/* ---- small things */

void ws_toggle(WORD x0, WORD y, WORD x1, const char *label, int on, int id);
/* A button whose right edge is x1, greyed when disabled; returns its left. */
WORD ws_button(WORD x1, WORD y, const char *label, int primary, int enabled, int id);
/* "<NAME><suffix>", the name upper-cased (ASCII) and cut with "..." to fit
   in w; name and suffix latin1. */
void ws_title_fit(char *out, size_t size, const char *name, const char *suffix, WORD w);

/* Narrow screens: the title on a row of its own, the buttons on the next
   (at ws_button_row_y), the double rule under them. ws_content_y is where
   the page's content starts below either kind of title. */
WORD ws_button_row_y(int two_rows, WORD y0);
WORD ws_content_y(int two_rows, WORD y0);
void ws_title_two_rows(WORD x0, WORD x1, WORD y0, const char *latin1);

/* ---- tooltips: after the pointer rests on something for about 0.4s, a
   box with its name. The screen under the box is kept and put back. */

enum { WS_TIP_RIGHT, WS_TIP_ABOVE };

/* The pointer is over `key` (any number; -1 for nothing). The tip goes
   right of (x, y) (y its middle) or above (x its right edge, y its
   bottom), kept left of x_max. */
void ws_tip_hover(int key, const char *text, int place, WORD x, WORD y, WORD x_max);
void ws_tip_tick(void);
void ws_tip_dismiss(void); /* a click or key: until the pointer moves on */
void ws_tip_hide(void);    /* put back what the box covers (the pointer stays) */
void ws_tip_forget(void);  /* the whole window is being redrawn: drop the box */
void ws_tip_reset(void);   /* leaving the page */

/* ---- the right button: erases over a grid, opens menus elsewhere */

void ws_rmb_trap(int over);

#endif
