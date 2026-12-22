/* Drawing and input for both screens (see ui.h). */
#include "os/ui.h"

#include <citro2d.h>
#include <stdlib.h>
#include <string.h>

UiInput ui_in;

static C3D_RenderTarget *top_target, *bottom_target;
static C2D_TextBuf text_buf;
/* For measuring only: cleared each time, so measuring never fills text_buf. */
static C2D_TextBuf measure_buf;
static int dark;

static const uint32_t light_rgb[UI_COLOUR_COUNT] = {
    0xe9e7df, /* desk */
    0x2b2b28, /* text */
    0xfdfcf8, /* paper */
    0x2e2c9b, /* primary (C64 blue) */
    0x66645e, /* muted */
    0x8f8d86, /* rule */
    0xc9c7bf, /* rule-soft */
    0xeeedf8, /* accent (selected row) */
    0xfdfcf8, /* on primary */
};

static const uint32_t dark_rgb[UI_COLOUR_COUNT] = {
    0x121210, /* desk */
    0xe8e6df, /* text */
    0x1f1e1b, /* paper */
    0x8b88f2, /* primary (C64 light blue) */
    0xa8a69e, /* muted */
    0x7b7972, /* rule */
    0x3b3a36, /* rule-soft */
    0x2a2940, /* accent */
    0x121210, /* on primary */
};

/* A touch that moves this far is a drag (a scroll), not a tap. */
#define DRAG_PIXELS 8
/* D-pad repeat: first after this many frames, then every few. */
#define REPEAT_DELAY 18
#define REPEAT_EVERY 5

void ui_init(void) {
  gfxInitDefault();
  C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
  C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2);
  C2D_Prepare();
  top_target = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
  bottom_target = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
  text_buf = C2D_TextBufNew(8192);
  measure_buf = C2D_TextBufNew(1024);
  hidSetRepeatParameters(REPEAT_DELAY, REPEAT_EVERY);
}

void ui_exit(void) {
  C2D_TextBufDelete(text_buf);
  C2D_TextBufDelete(measure_buf);
  C2D_Fini();
  C3D_Fini();
  gfxExit();
}

void ui_set_dark(int on) { dark = on; }

u32 ui_rgb(uint32_t rgb) {
  return C2D_Color32((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 0xff);
}

u32 ui_colour(UiColour c) { return ui_rgb((dark ? dark_rgb : light_rgb)[c]); }

int ui_poll(void) {
  touchPosition t;
  if (!aptMainLoop()) return 0;
  hidScanInput();
  ui_in.down = hidKeysDown();
  ui_in.held = hidKeysHeld();
  ui_in.up = hidKeysUp();
  ui_in.repeat = hidKeysDownRepeat();
  ui_in.tapped = 0;
  if (ui_in.held & KEY_TOUCH) {
    hidTouchRead(&t);
    ui_in.tx = t.px;
    ui_in.ty = t.py;
    if (ui_in.down & KEY_TOUCH) {
      ui_in.press_x = t.px;
      ui_in.press_y = t.py;
      ui_in.dragged = 0;
    } else if (abs(ui_in.tx - ui_in.press_x) > DRAG_PIXELS ||
               abs(ui_in.ty - ui_in.press_y) > DRAG_PIXELS) {
      ui_in.dragged = 1;
    }
    ui_in.touching = 1;
  } else {
    if (ui_in.touching && !ui_in.dragged) ui_in.tapped = 1;
    ui_in.touching = 0;
  }
  return 1;
}

void ui_begin(void) {
  C2D_TextBufClear(text_buf);
  C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
}

void ui_top(void) {
  C2D_TargetClear(top_target, ui_colour(UI_DESK));
  C2D_SceneBegin(top_target);
}

void ui_bottom(void) {
  C2D_TargetClear(bottom_target, ui_colour(UI_DESK));
  C2D_SceneBegin(bottom_target);
}

void ui_end(void) { C3D_FrameEnd(0); }

/* ---- text */

static int parse(C2D_Text *t, const char *s) {
  if (!C2D_TextParse(t, text_buf, s)) return 0;
  C2D_TextOptimize(t);
  return 1;
}

float ui_text_width(float size, const char *s) {
  C2D_Text t;
  float w = 0;
  if (!s || !*s) return 0;
  C2D_TextBufClear(measure_buf);
  if (!C2D_TextParse(&t, measure_buf, s)) return 0;
  C2D_TextGetDimensions(&t, size, size, &w, NULL);
  return w;
}

#define CONT(c) (((unsigned char)(c) & 0xc0) == 0x80)

float ui_text_rgb(float x, float y, float size, u32 colour, int align, float max_w, const char *s) {
  char cut[512];
  const char *show = s;
  C2D_Text t;
  float w = 0;
  u32 flags = C2D_WithColor;
  if (!s || !*s) return 0;
  if (max_w > 0 && ui_text_width(size, s) > max_w) {
    /* the longest start that fits with "...", found by halving. A cut at
       p is whole characters when s[p] isn't a continuation byte. lo always
       fits; nothing past hi does. */
    size_t lo = 0, hi = strlen(s);
    if (hi > sizeof cut - 4) hi = sizeof cut - 4;
    while (hi > 0 && CONT(s[hi])) hi--;
    while (lo < hi) {
      size_t mid = lo + (hi - lo + 1) / 2;
      while (mid > lo && CONT(s[mid])) mid--;
      if (mid == lo) { /* one character on */
        mid = lo + 1;
        while (mid < hi && CONT(s[mid])) mid++;
      }
      memcpy(cut, s, mid);
      memcpy(cut + mid, "...", 4);
      if (ui_text_width(size, cut) <= max_w) {
        lo = mid;
      } else {
        hi = mid - 1;
        while (hi > lo && CONT(s[hi])) hi--;
      }
    }
    memcpy(cut, s, lo);
    memcpy(cut + lo, "...", 4);
    show = cut;
  }
  if (!parse(&t, show)) return 0;
  C2D_TextGetDimensions(&t, size, size, &w, NULL);
  if (align == UI_CENTRE) x -= w / 2;
  else if (align == UI_RIGHT) x -= w;
  C2D_DrawText(&t, flags, x, y, 0.5f, size, size, colour);
  return w;
}

float ui_text(float x, float y, float size, UiColour c, int align, float max_w, const char *s) {
  return ui_text_rgb(x, y, size, ui_colour(c), align, max_w, s);
}

float ui_wrap(float x, float y, float w, float size, UiColour c, int max_lines, const char *s) {
  char line[512];
  float y0 = y;
  int lines = 0;
  while (s && *s) {
    /* the longest run of words that fits, up to a line break */
    size_t end = 0, fit = 0, n;
    for (;;) {
      size_t next = end;
      while (s[next] && s[next] != ' ' && s[next] != '\n') next++;
      if (next >= sizeof line) next = sizeof line - 1;
      memcpy(line, s, next);
      line[next] = 0;
      if (fit && ui_text_width(size, line) > w) break;
      fit = next;
      end = next;
      if (!s[end] || s[end] == '\n' || end >= sizeof line - 1) break;
      end++; /* the space */
    }
    n = fit ? fit : end;
    memcpy(line, s, n);
    line[n] = 0;
    lines++;
    if (max_lines && lines == max_lines && s[n]) {
      ui_text(x, y, size, c, UI_LEFT, w, s); /* the rest, cut with "..." */
    } else {
      ui_text(x, y, size, c, UI_LEFT, w, line);
    }
    y += LINE_H(size);
    if (max_lines && lines == max_lines) break;
    s += n;
    if (*s == ' ' || *s == '\n') s++;
  }
  return y - y0;
}

/* ---- shapes */

void ui_rect_rgb(float x, float y, float w, float h, u32 colour) {
  C2D_DrawRectSolid(x, y, 0.5f, w, h, colour);
}

void ui_rect(float x, float y, float w, float h, UiColour c) { ui_rect_rgb(x, y, w, h, ui_colour(c)); }

void ui_frame(float x, float y, float w, float h, UiColour c) {
  u32 k = ui_colour(c);
  ui_rect_rgb(x, y, w, 1, k);
  ui_rect_rgb(x, y + h - 1, w, 1, k);
  ui_rect_rgb(x, y, 1, h, k);
  ui_rect_rgb(x + w - 1, y, 1, h, k);
}

void ui_hline(float x0, float x1, float y, UiColour c) { ui_rect(x0, y, x1 - x0, 1, c); }

void ui_sheet(float w) {
  ui_rect(4, 4, w - 8, SCREEN_H - 8, UI_PAPER);
  ui_frame(4, 4, w - 8, SCREEN_H - 8, UI_RULE);
}

float ui_title(float x, float y, float w, const char *s) {
  ui_text(x, y, TS_TITLE, UI_TEXT, UI_LEFT, w, s);
  y += LINE_H(TS_TITLE) + 1;
  ui_hline(x, x + w, y, UI_RULE);
  ui_hline(x, x + w, y + 3, UI_RULE);
  return y + 8;
}

/* ---- touch */

int ui_tap(float x, float y, float w, float h) {
  if (!ui_in.tapped) return 0;
  return ui_in.press_x >= x && ui_in.press_x < x + w && ui_in.press_y >= y &&
         ui_in.press_y < y + h && ui_in.tx >= x && ui_in.tx < x + w && ui_in.ty >= y &&
         ui_in.ty < y + h;
}

int ui_button(float x, float y, float w, float h, const char *label, int primary) {
  int pressed = ui_in.touching && !ui_in.dragged && ui_in.tx >= x && ui_in.tx < x + w &&
                ui_in.ty >= y && ui_in.ty < y + h && ui_in.press_x >= x &&
                ui_in.press_x < x + w && ui_in.press_y >= y && ui_in.press_y < y + h;
  if (primary || pressed) ui_rect(x, y, w, h, pressed && primary ? UI_TEXT : UI_PRIMARY);
  else ui_rect(x, y, w, h, UI_PAPER);
  ui_frame(x, y, w, h, primary || pressed ? UI_PRIMARY : UI_RULE_SOFT);
  {
    /* small buttons get small text before the label is cut */
    float size = ui_text_width(TS_BODY, label) <= w - 4 ? TS_BODY : TS_SMALL;
    ui_text(x + w / 2, y + (h - LINE_H(size)) / 2 + 1, size,
            primary || pressed ? UI_ON_PRIMARY : UI_TEXT, UI_CENTRE, w - 2, label);
  }
  return ui_tap(x, y, w, h);
}

void ui_hints(const char *s) {
  ui_hline(12, TOP_W - 12, SCREEN_H - 26, UI_RULE_SOFT);
  ui_text(TOP_W / 2, SCREEN_H - 23, TS_SMALL, UI_MUTED, UI_CENTRE, TOP_W - 24, s);
}
