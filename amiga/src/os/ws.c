/* Worksheet widgets (see ws.h). */
#include "os/ws.h"

#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>

#include "core/charset.h"
#include "core/tracing.h"
#include "core/sprites.h"
#include "os/app.h"

#define RP (app.win->RPort)

WORD ws_wide(WORD h) { return (WORD)((LONG)h * app.aspect_x100 / 100); }

/* ---- tracing paper */

static struct RastPort line_rp; /* ReadPixelLine8's one-row scratch */
static struct BitMap *line_bm;
static UBYTE *line_buf;
static WORD line_w;

void ws_trace_free(void) {
  if (line_bm) FreeBitMap(line_bm);
  FreeVec(line_buf);
  line_bm = NULL;
  line_buf = NULL;
  line_w = 0;
}

static int line_ensure(WORD w) {
  WORD need = (WORD)(((w + 15) >> 4) << 4);
  if (line_bm && line_w >= need) return 1;
  ws_trace_free();
  line_bm = AllocBitMap((ULONG)need, 1, SCREEN_DEPTH, 0, app.win->RPort->BitMap);
  line_buf = AllocVec((ULONG)need + 16, MEMF_ANY);
  if (!line_bm || !line_buf) {
    ws_trace_free();
    return 0;
  }
  InitRastPort(&line_rp);
  line_rp.BitMap = line_bm;
  line_w = need;
  return 1;
}

void ws_trace_area(const WsTrace *t, WORD x0, WORD y0, WORD x1, WORD y1, int (*may)(WORD x, WORD y, void *ctx),
                   void *ctx) {
  WORD y, n;
  if (!t || !t->img || !t->img->grey) return;
  if (x0 < t->x0) x0 = t->x0;
  if (y0 < t->y0) y0 = t->y0;
  if (x1 >= t->x0 + t->nx) x1 = (WORD)(t->x0 + t->nx - 1);
  if (y1 >= t->y0 + t->ny) y1 = (WORD)(t->y0 + t->ny - 1);
  if (x0 > x1 || y0 > y1) return;
  n = (WORD)(x1 - x0 + 1);
  if (!line_ensure(n)) return;
  for (y = y0; y <= y1; y++) {
    long row = t->ys[y - t->y0], gy;
    const uint8_t *src;
    WORD i;
    int changed = 0;
    if (row < 0) continue;
    gy = row / t->k;
    if (gy >= t->img->h) gy = t->img->h - 1;
    src = t->img->grey + gy * t->img->w;
    ReadPixelLine8(RP, (UWORD)x0, (UWORD)y, (UWORD)n, line_buf, &line_rp);
    for (i = 0; i < n; i++) {
      WORD x = (WORD)(x0 + i);
      long col = t->xs[x - t->x0], gx;
      if (col < 0 || !c64_trace_dither(x, y, t->opacity)) continue;
      if (may && !may(x, y, ctx)) continue;
      gx = col / t->k;
      if (gx >= t->img->w) gx = t->img->w - 1;
      line_buf[i] = (UBYTE)PEN_TRACE(c64_trace_level(src[gx], TRACE_LEVELS));
      changed = 1;
    }
    if (changed) WritePixelLine8(RP, (UWORD)x0, (UWORD)y, (UWORD)n, line_buf, &line_rp);
  }
}

/* Whether the trace goes at screen (x, y) of a grid: inside a cell (not
   on its lines), and with under only on an empty cell. */
static int grid_may(WORD x, WORD y, void *ctx) {
  const WsGrid *g = ctx;
  int hx = (x - g->gx) / g->cw, row = (y - g->gy) / g->ch, e;
  if ((x - g->gx) % g->cw == 0 || (y - g->gy) % g->ch == 0) return 0;
  if (hx < 0 || row < 0 || hx >= g->w || row >= g->h) return 0;
  if (!g->trace->under) return 1;
  e = g->color(g->mc ? hx & ~1 : hx, row);
  return e < 0 || e == g->trace_empty;
}

static void grid_trace(const WsGrid *g, int hx0, int y0, int hx1, int y1) {
  if (!g->trace) return;
  ws_trace_area(g->trace, (WORD)(g->gx + hx0 * g->cw), (WORD)(g->gy + y0 * g->ch), (WORD)(g->gx + hx1 * g->cw - 1),
                (WORD)(g->gy + y1 * g->ch - 1), grid_may, (void *)g);
}

/* ---- the pixel grid */

void ws_grid_cell(const WsGrid *g, int hx, int y) {
  int e, o = -1, span = g->mc ? 2 : 1;
  WORD x0, y0, x1, y1;
  if (g->mc) hx &= ~1;
  e = g->color(hx, y);
  if (g->other) o = g->other(hx, y);
  x0 = (WORD)(g->gx + hx * g->cw + 1);
  y0 = (WORD)(g->gy + y * g->ch + 1);
  x1 = (WORD)(g->gx + (hx + span) * g->cw - 1);
  y1 = (WORD)(g->gy + (y + 1) * g->ch - 1);
  if (g->no_minor) {
    /* only the heavy lines: cells meet, except at a byte or heavy row line */
    if (hx % g->heavy_cols) x0--;
    if (!g->heavy_rows || y % g->heavy_rows) y0--;
  } else {
    if (g->cw < 4) x0--;
    if (g->ch < 4) y0--;
  }
  if (e >= 0) draw_fill(x0, y0, x1, y1, (ULONG)PEN_C64(e));
  else if (g->bg < 0) draw_stipple(x0, y0, x1, y1, PEN_RULE_SOFT, PEN_PAPER);
  else draw_fill(x0, y0, x1, y1, (ULONG)PEN_C64(g->bg));
  /* the layer not being edited: a dot, under or over the edited one */
  if (o >= 0 && (g->other_on_top || e < 0)) {
    WORD w = (WORD)(x1 - x0 + 1), h = (WORD)(y1 - y0 + 1);
    WORD dx = (WORD)(w / 3), dy = (WORD)(h / 3);
    draw_fill((WORD)(x0 + dx), (WORD)(y0 + dy), (WORD)(x1 - dx), (WORD)(y1 - dy), (ULONG)PEN_C64(o));
  }
  grid_trace(g, hx, y, hx + span, y + 1);
}

void ws_grid_draw(const WsGrid *g) {
  WORD w = (WORD)(g->cw * g->w), h = (WORD)(g->ch * g->h), i;
  int x, y;
  char label[12];
  /* lines: minor between pixels, heavy every byte and every heavy_rows */
  draw_fill(g->gx, g->gy, (WORD)(g->gx + w), (WORD)(g->gy + h), PEN_GRID_MINOR);
  for (i = 0; i <= g->w; i += g->heavy_cols) {
    draw_fill((WORD)(g->gx + i * g->cw), g->gy, (WORD)(g->gx + i * g->cw), (WORD)(g->gy + h),
              PEN_RULE);
  }
  draw_hline(g->gx, (WORD)(g->gx + w), g->gy, PEN_RULE);
  draw_hline(g->gx, (WORD)(g->gx + w), (WORD)(g->gy + h), PEN_RULE);
  for (i = g->heavy_rows; g->heavy_rows && i < g->h; i += g->heavy_rows) {
    draw_hline(g->gx, (WORD)(g->gx + w), (WORD)(g->gy + i * g->ch), PEN_RULE);
  }
  {
    /* the cells, then the trace over them all in one pass */
    WsGrid plain = *g;
    plain.trace = NULL;
    for (y = 0; y < g->h; y++) {
      for (x = 0; x < g->w; x += g->mc ? 2 : 1) ws_grid_cell(&plain, x, y);
    }
    grid_trace(g, 0, 0, g->w, g->h);
  }
  /* byte labels above, row numbers beside */
  draw_fill(g->gx, (WORD)(g->gy - g->label_h), (WORD)(g->gx + w), (WORD)(g->gy - 1), PEN_PAPER);
  if (g->bytes_per_row == 1) {
    /* one byte: each column's bit, if the digits fit */
    for (i = 0; i < 8 && g->cw >= text_width("0") + 2; i++) {
      WORD cx = (WORD)(g->gx + i * g->cw + g->cw / 2);
      snprintf(label, sizeof label, "%d", 7 - (int)i);
      draw_text((WORD)(cx - text_width(label) / 2), (WORD)(g->gy - g->label_h + 1), PEN_MUTED,
                label);
    }
  }
  for (i = 0; g->bytes_per_row > 1 && i < g->bytes_per_row; i++) {
    WORD cx = (WORD)(g->gx + i * 8 * g->cw + 4 * g->cw);
    snprintf(label, sizeof label, g->cw * 8 >= text_width("BYTE 0") + 4 ? "BYTE %d" : "%d", (int)i);
    draw_text((WORD)(cx - text_width(label) / 2), (WORD)(g->gy - g->label_h + 1), PEN_MUTED, label);
  }
  draw_fill(g->rows_x, g->gy, (WORD)(g->gx - 2), (WORD)(g->gy + h), PEN_PAPER);
  for (y = 0; y < g->h; y++) {
    int every = g->ch >= RP->TxHeight ? 1 : g->heavy_rows ? g->heavy_rows : g->h;
    if (y % every) continue;
    snprintf(label, sizeof label, "%d", y + g->row_first);
    draw_text_right((WORD)(g->gx - 4),
                    (WORD)(g->gy + y * g->ch + (g->ch >= RP->TxHeight ? (g->ch - RP->TxHeight) / 2 : 0)),
                    PEN_MUTED, label);
  }
}

int ws_grid_hit(const WsGrid *g, WORD mx, WORD my, int clamp, int *x, int *y) {
  int hx, row, inside;
  if (g->cw < 1 || g->ch < 1) return 0;
  hx = mx >= g->gx ? (mx - g->gx) / g->cw : -1;
  row = my >= g->gy ? (my - g->gy) / g->ch : -1;
  inside = hx >= 0 && row >= 0 && hx < g->w && row < g->h;
  if (!inside && !clamp) return 0;
  if (hx < 0) hx = 0;
  if (hx >= g->w) hx = g->w - 1;
  if (row < 0) row = 0;
  if (row >= g->h) row = g->h - 1;
  *x = g->mc ? hx >> 1 : hx;
  *y = row;
  return inside;
}

void ws_data_row(const WsGrid *g, int y) {
  int n = g->bytes_per_row, i;
  WORD bw, ry = (WORD)(g->gy + y * g->ch);
  char t[8];
  if (!g->data_w || !g->data) return;
  bw = (WORD)(g->data_w / n);
  draw_fill(g->data_x, ry, (WORD)(g->data_x + g->data_w), (WORD)(ry + g->ch - 1), PEN_PAPER);
  for (i = 0; i < n; i++) {
    int v = g->data[y * n + i];
    snprintf(t, sizeof t, g->hex ? "$%02X" : "%d", v);
    draw_text_right((WORD)(g->data_x + (i + 1) * bw - 6), (WORD)(ry + (g->ch - RP->TxHeight) / 2),
                    v ? PEN_TEXT : PEN_RULE, t);
  }
  if (g->heavy_rows && (y + 1) % g->heavy_rows == 0 && y + 1 < g->h) {
    draw_hline(g->data_x, (WORD)(g->data_x + g->data_w), (WORD)(ry + g->ch), PEN_RULE_SOFT);
  }
}

void ws_data_draw(const WsGrid *g, int hit_id) {
  int y;
  remove_hits(hit_id, hit_id);
  if (!g->data_w) return;
  draw_fill(g->data_x, (WORD)(g->gy - g->label_h), (WORD)(g->data_x + g->data_w), (WORD)(g->gy - 1),
            PEN_PAPER);
  draw_text(g->data_x, (WORD)(g->gy - g->label_h + 1), PEN_MUTED,
            g->bytes_per_row == 1 ? (g->hex ? "HEX" : "DEC") : g->hex ? "DATA (HEX)" : "DATA");
  for (y = 0; y < g->h; y++) ws_data_row(g, y);
  add_hit(g->data_x, (WORD)(g->gy - g->label_h), (WORD)(g->data_x + g->data_w),
          (WORD)(g->gy + g->h * g->ch), hit_id);
}

/* ---- pictures */

void ws_sprite_image(const JNode *set, const JNode *sprite, WORD x, WORD y, WORD sx, WORD sy,
                     int with_overlay, ULONG bg) {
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

void ws_char_image(const JNode *cs, size_t i, int k, WORD x, WORD y, WORD sx, WORD sy) {
  uint8_t c[64];
  int row, col;
  c64_render_char(cs, i, k, c);
  for (row = 0; row < 8; row++) {
    col = 0;
    while (col < 8) {
      int v = c[row * 8 + col], end = col + 1;
      while (end < 8 && c[row * 8 + end] == v) end++;
      draw_fill((WORD)(x + col * sx), (WORD)(y + row * sy), (WORD)(x + end * sx - 1),
                (WORD)(y + (row + 1) * sy - 1), (ULONG)PEN_C64(v));
      col = end;
    }
  }
}

/* ---- the tool rail */

WORD ws_rail_height(const WsTool *tools, int n, WORD h, int cols) {
  WORD total = 0;
  int i;
  if (cols >= 2) return (WORD)((n + cols - 1) / cols * (h + 2));
  for (i = 0; i < n; i++) total = (WORD)(total + h + 2 + (tools[i].gap_before ? 4 : 0));
  return total;
}

void ws_rail_draw(WsRail *r, int (*on)(int i)) {
  int i;
  WORD y = r->y;
  WORD py = (WORD)((r->h - 2) / 7), px;
  if (py < 1) py = 1;
  px = ws_wide(py);
  if (px < 1) px = 1;
  remove_hits(r->hit_base, r->hit_base + r->n - 1);
  draw_fill(r->x, r->y, (WORD)(r->x + (r->cols >= 2 ? r->cols * (r->w + 2) - 2 : r->w)), r->bottom, PEN_PAPER);
  for (i = 0; i < r->n && i < 16; i++) {
    int chosen = on && on(i);
    WORD x0 = r->x, x1, y1, ix, iy;
    int row, c;
    if (r->cols >= 2) {
      x0 = (WORD)(r->x + (i % r->cols) * (r->w + 2));
      y = (WORD)(r->y + (i / r->cols) * (r->h + 2));
    } else if (r->tools[i].gap_before) {
      draw_hline((WORD)(x0 + 3), (WORD)(x0 + r->w - 3), (WORD)(y + 1), PEN_RULE_SOFT);
      y = (WORD)(y + 4);
    }
    x1 = (WORD)(x0 + r->w);
    y1 = (WORD)(y + r->h - 1);
    ix = (WORD)((x0 + x1 + 1 - 7 * px) / 2);
    iy = (WORD)((y + y1 + 1 - 7 * py) / 2);
    draw_fill(x0, y, x1, y1, chosen ? PEN_PRIMARY : PEN_PAPER);
    draw_frame(x0, y, x1, y1, chosen ? PEN_PRIMARY : PEN_RULE_SOFT);
    for (row = 0; row < 7; row++) {
      for (c = 0; c < 7; c++) {
        if (r->tools[i].icon[row][c] == '#') {
          draw_fill((WORD)(ix + c * px), (WORD)(iy + row * py), (WORD)(ix + (c + 1) * px - 1),
                    (WORD)(iy + (row + 1) * py - 1), chosen ? PEN_PAPER : PEN_TEXT);
        }
      }
    }
    add_hit(x0, y, x1, y1, r->hit_base + i);
    r->top[i] = y;
    r->bot[i] = y1;
    y = (WORD)(y1 + 2);
  }
}

/* ---- pens and palette */

void ws_pens_draw(WORD x0, WORD x1, WORD y0, WORD pen_h, const WsPen *pens, int n, int sel,
                  int hit_base, int rows) {
  WORD sw = ws_wide((WORD)(pen_h - 4));
  int v;
  remove_hits(hit_base, hit_base + rows - 1);
  draw_fill(x0, y0, x1, (WORD)(y0 + rows * pen_h), PEN_PAPER);
  for (v = 0; v < n; v++) {
    WORD y = (WORD)(y0 + v * pen_h);
    if (v == sel) {
      draw_fill(x0, y, x1, (WORD)(y + pen_h - 1), PEN_ACCENT);
      draw_fill(x0, y, (WORD)(x0 + 1), (WORD)(y + pen_h - 1), PEN_PRIMARY);
    }
    if (pens[v].color >= 0) {
      draw_fill((WORD)(x0 + 4), (WORD)(y + 2), (WORD)(x0 + 4 + sw), (WORD)(y + pen_h - 3),
                (ULONG)PEN_C64(pens[v].color));
    }
    draw_frame((WORD)(x0 + 4), (WORD)(y + 2), (WORD)(x0 + 4 + sw), (WORD)(y + pen_h - 3), PEN_RULE);
    draw_text_fit((WORD)(x0 + sw + 10), (WORD)(y + 2), (WORD)(x1 - x0 - sw - 12),
                  v == sel ? PEN_PRIMARY : PEN_TEXT, pens[v].label);
    add_hit(x0, y, x1, (WORD)(y + pen_h - 1), hit_base + v);
  }
}

void ws_palette_draw(WORD x0, WORD y0, WORD cw, WORD ch, int sel, int limit, int hit_base) {
  int c;
  remove_hits(hit_base, hit_base + 15);
  for (c = 0; c < 16; c++) {
    WORD x = (WORD)(x0 + (c % 8) * cw), y = (WORD)(y0 + (c / 8) * ch);
    WORD x1 = (WORD)(x + cw - 2), y1 = (WORD)(y + ch - 2);
    draw_fill(x, y, (WORD)(x1 + 1), (WORD)(y1 + 1), PEN_PAPER);
    if (c >= limit) {
      draw_stipple(x, y, x1, y1, (ULONG)PEN_C64(c), PEN_PAPER);
      draw_frame(x, y, x1, y1, PEN_RULE_SOFT);
      continue;
    }
    draw_fill(x, y, x1, y1, (ULONG)PEN_C64(c));
    if (c == sel) {
      draw_frame(x, y, x1, y1, PEN_TEXT);
      draw_frame((WORD)(x + 1), (WORD)(y + 1), (WORD)(x1 - 1), (WORD)(y1 - 1), PEN_PAPER);
    } else {
      draw_frame(x, y, x1, y1, PEN_RULE_SOFT);
    }
    add_hit(x, y, x1, y1, hit_base + c);
  }
}

/* ---- small things */

void ws_toggle(WORD x0, WORD y, WORD x1, const char *label, int on, int id) {
  WORD h = (WORD)(line_height() + 1);
  draw_fill(x0, y, x1, (WORD)(y + h), on ? PEN_ACCENT : PEN_PAPER);
  draw_frame(x0, y, x1, (WORD)(y + h), on ? PEN_PRIMARY : PEN_RULE_SOFT);
  draw_text((WORD)((x0 + x1 - text_width(label)) / 2), (WORD)(y + 3), on ? PEN_PRIMARY : PEN_TEXT,
            label);
  add_hit(x0, y, x1, (WORD)(y + h), id);
}

WORD ws_button(WORD x1, WORD y, const char *label, int primary, int enabled, int id) {
  WORD x0 = draw_button(x1, y, label, primary, id);
  if (!enabled) {
    draw_fill((WORD)(x0 + 1), (WORD)(y + 1), (WORD)(x1 - 1), (WORD)(y + line_height() + 1),
              PEN_PAPER);
    draw_text((WORD)(x0 + 8), (WORD)(y + 3), PEN_RULE_SOFT, label);
  }
  return x0;
}

void ws_title_fit(char *out, size_t size, const char *name_in, const char *suffix, WORD w) {
  char name[64];
  size_t n, i;
  strncpy(name, name_in, sizeof name - 1);
  name[sizeof name - 1] = 0;
  for (i = 0; name[i]; i++) {
    if (name[i] >= 'a' && name[i] <= 'z') name[i] = (char)(name[i] - 32);
  }
  snprintf(out, size, "%s%s", name, suffix);
  if (text_width(out) <= w) return;
  for (n = strlen(name); n > 1; n--) {
    snprintf(out, size, "%.*s...%s", (int)(n - 1), name, suffix);
    if (text_width(out) <= w) return;
  }
}

WORD ws_button_row_y(int two_rows, WORD y0) {
  return (WORD)(two_rows ? y0 + RP->TxHeight + 4 : y0 - 3);
}

WORD ws_content_y(int two_rows, WORD y0) {
  return (WORD)(two_rows ? ws_button_row_y(1, y0) + line_height() + 2 + 14 : y0 + RP->TxHeight + 14);
}

void ws_title_two_rows(WORD x0, WORD x1, WORD y0, const char *s) {
  WORD rule = (WORD)(ws_button_row_y(1, y0) + line_height() + 2 + 4);
  draw_text(x0, y0, PEN_TEXT, s);
  draw_hline(x0, x1, rule, PEN_RULE);
  draw_hline(x0, x1, (WORD)(rule + 2), PEN_RULE);
}

/* ---- tooltips */

static struct {
  int key, ticks, place;
  const char *text;
  WORD ax, ay, x_max;
  struct BitMap *bm;
  WORD x, y, w, h;
} tip = {-1, 0, 0, NULL, 0, 0, 0, NULL, 0, 0, 0, 0};

void ws_tip_hide(void) {
  struct RastPort save;
  if (!tip.bm) return;
  InitRastPort(&save);
  save.BitMap = tip.bm;
  ClipBlit(&save, 0, 0, RP, tip.x, tip.y, tip.w, tip.h, 0xC0);
  WaitBlit();
  FreeBitMap(tip.bm);
  tip.bm = NULL;
}

static void tip_show(void) {
  struct RastPort save;
  WORD lh = RP->TxHeight;
  if (!tip.text) return;
  tip.w = (WORD)(text_width(tip.text) + 12);
  tip.h = (WORD)(lh + 6);
  if (tip.place == WS_TIP_ABOVE) {
    tip.x = (WORD)(tip.ax - tip.w + 1);
    tip.y = (WORD)(tip.ay - tip.h - 3);
    if (tip.x < 0) tip.x = 0;
  } else {
    tip.x = tip.ax;
    tip.y = (WORD)(tip.ay - tip.h / 2);
  }
  if (tip.x + tip.w > tip.x_max + 1) tip.w = (WORD)(tip.x_max + 1 - tip.x);
  if (tip.w < 16 || tip.y < 0) return;
  tip.bm = AllocBitMap((ULONG)tip.w, (ULONG)tip.h, RP->BitMap->Depth, 0, RP->BitMap);
  if (!tip.bm) return;
  InitRastPort(&save);
  save.BitMap = tip.bm;
  ClipBlit(RP, tip.x, tip.y, &save, 0, 0, tip.w, tip.h, 0xC0);
  WaitBlit();
  draw_fill(tip.x, tip.y, (WORD)(tip.x + tip.w - 1), (WORD)(tip.y + tip.h - 1), PEN_TEXT);
  draw_text_fit((WORD)(tip.x + 6), (WORD)(tip.y + 3), (WORD)(tip.w - 12), PEN_PAPER, tip.text);
}

void ws_tip_hover(int key, const char *text, int place, WORD x, WORD y, WORD x_max) {
  if (key == tip.key) return;
  ws_tip_hide();
  tip.key = key;
  tip.ticks = 0;
  tip.text = text;
  tip.place = place;
  tip.ax = x;
  tip.ay = y;
  tip.x_max = x_max;
}

void ws_tip_tick(void) {
  if (tip.key >= 0 && !tip.bm && ++tip.ticks == 4) tip_show();
}

void ws_tip_dismiss(void) {
  ws_tip_hide();
  tip.ticks = -32000;
}

void ws_tip_forget(void) {
  if (tip.bm) {
    FreeBitMap(tip.bm);
    tip.bm = NULL;
  }
}

void ws_tip_reset(void) {
  ws_tip_dismiss();
  tip.key = -1;
}

/* ---- the right button */

void ws_rmb_trap(int over) {
  if (over == app.rmb_trapped || !app.win) return;
  Forbid();
  if (over) app.win->Flags |= WFLG_RMBTRAP;
  else app.win->Flags &= ~WFLG_RMBTRAP;
  Permit();
  app.rmb_trapped = over;
}
