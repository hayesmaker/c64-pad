/* Worksheet drawing: desk, paper sheet, double-ruled titles, edge tabs. */
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <graphics/gfxmacros.h>
#include <proto/graphics.h>
#include <string.h>

#include "core/model.h"
#include "os/app.h"

#define RP (app.win->RPort)

WORD line_height(void) { return (WORD)(RP->TxHeight + 4); }

WORD text_width(const char *s) {
  return (WORD)TextLength(RP, (STRPTR)s, strlen(s));
}

void draw_text(WORD x, WORD y, ULONG pen, const char *s) {
  SetAPen(RP, pen);
  Move(RP, x, y + RP->TxBaseline);
  Text(RP, (STRPTR)s, strlen(s));
}

WORD draw_text_fit(WORD x, WORD y, WORD max_w, ULONG pen, const char *s) {
  struct TextExtent te;
  ULONG n;
  if (max_w <= 0) return 0;
  n = TextFit(RP, (STRPTR)s, strlen(s), &te, NULL, 1, max_w, RP->TxHeight + 1);
  SetAPen(RP, pen);
  Move(RP, x, y + RP->TxBaseline);
  Text(RP, (STRPTR)s, n);
  return te.te_Width;
}

void draw_text_right(WORD x1, WORD y, ULONG pen, const char *s) {
  draw_text((WORD)(x1 - text_width(s)), y, pen, s);
}

void draw_fill(WORD x0, WORD y0, WORD x1, WORD y1, ULONG pen) {
  if (x1 < x0 || y1 < y0) return;
  SetAPen(RP, pen);
  RectFill(RP, x0, y0, x1, y1);
}

/* A fine two-pen stipple: a texture no C64 colour has, so a see-through
   cell never looks like a white or grey pixel. Rows go in pairs, so an
   interlaced screen does not flicker. */
void draw_stipple(WORD x0, WORD y0, WORD x1, WORD y1, ULONG pen_a, ULONG pen_b) {
  static UWORD pattern[4] = {0xAAAA, 0xAAAA, 0x5555, 0x5555};
  UBYTE mode = RP->DrawMode, bpen = RP->BgPen;
  if (x1 < x0 || y1 < y0) return;
  SetAPen(RP, pen_a);
  SetBPen(RP, pen_b);
  SetDrMd(RP, JAM2);
  SetAfPt(RP, pattern, 2);
  RectFill(RP, x0, y0, x1, y1);
  SetAfPt(RP, NULL, 0);
  SetDrMd(RP, mode);
  SetBPen(RP, bpen);
}

void draw_hline(WORD x0, WORD x1, WORD y, ULONG pen) {
  SetAPen(RP, pen);
  Move(RP, x0, y);
  Draw(RP, x1, y);
}

void draw_frame(WORD x0, WORD y0, WORD x1, WORD y1, ULONG pen) {
  SetAPen(RP, pen);
  Move(RP, x0, y0);
  Draw(RP, x1, y0);
  Draw(RP, x1, y1);
  Draw(RP, x0, y1);
  Draw(RP, x0, y0);
}

void add_hit(WORD x0, WORD y0, WORD x1, WORD y1, int id) {
  Hit *h;
  if (app.n_hits >= MAX_HITS) return;
  h = &app.hits[app.n_hits++];
  h->x0 = x0;
  h->y0 = y0;
  h->x1 = x1;
  h->y1 = y1;
  h->id = id;
}

void remove_hits(int lo, int hi) {
  int i, k = 0;
  for (i = 0; i < app.n_hits; i++) {
    if (app.hits[i].id < lo || app.hits[i].id > hi) app.hits[k++] = app.hits[i];
  }
  app.n_hits = k;
}

int hit_at(WORD x, WORD y) {
  int i;
  for (i = app.n_hits - 1; i >= 0; i--) {
    Hit *h = &app.hits[i];
    if (x >= h->x0 && x <= h->x1 && y >= h->y0 && y <= h->y1) return h->id;
  }
  return 0;
}

/* Edge tabs, as the app's right-edge editor tabs. */
static const struct {
  const char *label;
  int id;
} tabs[] = {
    {"PROJECTS", HIT_TAB_PROJECTS}, {"PROJECT", HIT_TAB_PROJECT},
    {"SPRITES", HIT_TAB_SPRITES},   {"CHARS", HIT_TAB_CHARS},
    {"SCREEN", HIT_TAB_SCREEN},
};
#define TAB_COUNT 5

static WORD tab_width(void) { return (WORD)(text_width("PROJECTS") + 12); }

void sheet_area(WORD *ix0, WORD *iy0, WORD *ix1, WORD *iy1) {
  WORD w = app.win->Width, h = app.win->Height;
  WORD sx0 = 6, sy0 = 3, sx1 = (WORD)(w - tab_width() - 4), sy1 = (WORD)(h - 4);
  *ix0 = (WORD)(sx0 + 10);
  *iy0 = (WORD)(sy0 + 6);
  *ix1 = (WORD)(sx1 - 10);
  *iy1 = (WORD)(sy1 - 4);
}

void draw_sheet(WORD *ix0, WORD *iy0, WORD *ix1, WORD *iy1) {
  WORD w = app.win->Width, h = app.win->Height;
  WORD tw = tab_width();
  WORD sx0 = 6, sy0 = 3, sx1 = (WORD)(w - tw - 4), sy1 = (WORD)(h - 4);
  WORD ty = (WORD)(sy0 + 8), th = (WORD)(line_height() + 6);
  int i;

  app.n_hits = 0;
  draw_fill(0, 0, (WORD)(w - 1), (WORD)(h - 1), PEN_DESK);
  /* a soft shadow, then the paper */
  draw_fill((WORD)(sx0 + 2), (WORD)(sy0 + 2), (WORD)(sx1 + 2), (WORD)(sy1 + 2),
            PEN_RULE_SOFT);
  draw_fill(sx0, sy0, sx1, sy1, PEN_PAPER);
  draw_frame(sx0, sy0, sx1, sy1, PEN_RULE);

  for (i = 0; i < TAB_COUNT; i++) {
    int active = (tabs[i].id == HIT_TAB_PROJECTS && app.page == PAGE_LIST) ||
                 (tabs[i].id == HIT_TAB_PROJECT && app.page == PAGE_PROJECT) ||
                 (tabs[i].id == HIT_TAB_SPRITES && app.page == PAGE_SPRITES) ||
                 (tabs[i].id == HIT_TAB_CHARS && app.page == PAGE_CHARS) ||
                 (tabs[i].id == HIT_TAB_SCREEN && app.page == PAGE_MAP);
    int enabled = tabs[i].id == HIT_TAB_PROJECTS ||
                  (tabs[i].id == HIT_TAB_PROJECT && app.project) ||
                  (tabs[i].id == HIT_TAB_SPRITES && app.project &&
                   c64_count(app.project, "spriteSets") > 0) ||
                  (tabs[i].id == HIT_TAB_CHARS && app.project &&
                   c64_count(app.project, "charsets") > 0) ||
                  (tabs[i].id == HIT_TAB_SCREEN && app.project &&
                   c64_count(app.project, "maps") > 0);
    WORD x0 = (WORD)(sx1 + (active ? 0 : 1)), x1 = (WORD)(sx1 + tw);
    WORD y0 = ty, y1 = (WORD)(ty + th - 2);
    draw_fill(x0, y0, x1, y1, active ? PEN_PAPER : PEN_TAB_INACTIVE);
    draw_frame(x0, y0, x1, y1, PEN_RULE);
    if (active) {
      SetAPen(RP, PEN_PAPER);
      Move(RP, sx1, (WORD)(y0 + 1));
      Draw(RP, sx1, (WORD)(y1 - 1));
    }
    draw_text((WORD)(x0 + 6), (WORD)(y0 + 4),
              active ? PEN_PRIMARY : enabled ? PEN_TAB : PEN_RULE,
              tabs[i].label);
    if (enabled && !active) add_hit(x0, y0, x1, y1, tabs[i].id);
    ty = (WORD)(ty + th);
  }

  *ix0 = (WORD)(sx0 + 10);
  *iy0 = (WORD)(sy0 + 6);
  *ix1 = (WORD)(sx1 - 10);
  *iy1 = (WORD)(sy1 - 4);
}

WORD draw_title(WORD x0, WORD x1, WORD y, const char *s) {
  WORD th = RP->TxHeight;
  /* Normal weight: bold by overstrike filled in the letters of a hires
     font with 1-pixel strokes. The capitals and double rule mark it. */
  draw_text(x0, y, PEN_TEXT, s);
  draw_hline(x0, x1, (WORD)(y + th + 3), PEN_RULE);
  draw_hline(x0, x1, (WORD)(y + th + 5), PEN_RULE);
  return (WORD)(y + th + 9);
}

/* A button whose right edge is x1; returns its left edge. */
WORD draw_button(WORD x1, WORD y, const char *label, int primary, int id) {
  WORD w = (WORD)(text_width(label) + 16), h = (WORD)(line_height() + 2);
  WORD x0 = (WORD)(x1 - w);
  draw_fill(x0, y, x1, (WORD)(y + h), primary ? PEN_PRIMARY : PEN_PAPER);
  draw_frame(x0, y, x1, (WORD)(y + h), primary ? PEN_PRIMARY : PEN_RULE);
  draw_text((WORD)(x0 + 8), (WORD)(y + 3), primary ? PEN_PAPER : PEN_TEXT, label);
  add_hit(x0, y, x1, (WORD)(y + h), id);
  return x0;
}
