/* Modal dialogs on the bottom screen, over the current page (dialog.h). */
#include "os/dialog.h"

#include <3ds.h>
#include <stdio.h>
#include <string.h>

#include "core/palette.h"
#include "os/app.h"

#define MAX_BUTTONS 4
#define BUTTON_H 34
#define ROW_H 30

int ask(const char *msg, const char *buttons) {
  char labels[MAX_BUTTONS][40];
  int n = 0, sel = 0, i;
  const char *p = buttons;
  while (*p && n < MAX_BUTTONS) {
    const char *bar = strchr(p, '|');
    size_t len = bar ? (size_t)(bar - p) : strlen(p);
    if (len >= sizeof labels[0]) len = sizeof labels[0] - 1;
    memcpy(labels[n], p, len);
    labels[n++][len] = 0;
    p += len + (bar ? 1 : 0);
  }
  if (app.closing) return 0;
  while (ui_poll()) {
    float bw, x;
    if (ui_in.down & KEY_B) return 0;
    if (ui_in.repeat & KEY_LEFT && sel > 0) sel--;
    if (ui_in.repeat & KEY_RIGHT && sel < n - 1) sel++;
    if (ui_in.down & KEY_A) return sel + 1;

    ui_begin();
    ui_top();
    page_draw_top();
    ui_bottom();
    ui_sheet(BOTTOM_W);
    ui_wrap(16, 16, BOTTOM_W - 32, TS_BODY, UI_TEXT, 7, msg);
    bw = (BOTTOM_W - 24 - (n - 1) * 6) / (float)n;
    x = 12;
    for (i = 0; i < n; i++) {
      if (ui_button(x, SCREEN_H - 12 - BUTTON_H, bw, BUTTON_H, labels[i], i == sel)) {
        ui_end();
        return i + 1;
      }
      x += bw + 6;
    }
    ui_end();
  }
  app.closing = 1;
  return 0;
}

void message(const char *msg) { ask(msg, "OK"); }

int choose(const char *title, const char *const *items, int n, int current) {
  return choose_enabled(title, items, NULL, n, current);
}

int choose_enabled(const char *title, const char *const *items, const unsigned char *off, int n, int current) {
  int sel = current >= 0 && current < n ? current : 0;
  const float list_y = 42, list_h = SCREEN_H - list_y - 12 - BUTTON_H - 6;
  const int rows = (int)(list_h / ROW_H);
  int top = sel - rows / 2;
  float drag_from = 0;
  int drag_top = 0;
  if (app.closing || n <= 0) return -1;
  while (ui_poll()) {
    int i;
    if (ui_in.down & KEY_B) return -1;
    if (ui_in.repeat & KEY_UP && sel > 0) sel--;
    if (ui_in.repeat & KEY_DOWN && sel < n - 1) sel++;
    if (ui_in.repeat & KEY_LEFT) sel = sel > rows ? sel - rows : 0;
    if (ui_in.repeat & KEY_RIGHT) sel = sel + rows < n ? sel + rows : n - 1;
    if (ui_in.down & KEY_A && !(off && off[sel])) return sel;
    if (ui_in.repeat & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) {
      if (sel < top) top = sel;
      if (sel >= top + rows) top = sel - rows + 1;
    }
    /* dragging the list scrolls it */
    if (ui_in.down & KEY_TOUCH) {
      drag_from = ui_in.ty;
      drag_top = top;
    } else if (ui_in.touching && ui_in.dragged && ui_in.press_y >= list_y &&
               ui_in.press_y < list_y + list_h) {
      top = drag_top - (int)((ui_in.ty - drag_from) / ROW_H);
    }
    if (top > n - rows) top = n - rows;
    if (top < 0) top = 0;

    ui_begin();
    ui_top();
    page_draw_top();
    ui_bottom();
    ui_sheet(BOTTOM_W);
    ui_text(16, 12, TS_BODY, UI_TEXT, UI_LEFT, BOTTOM_W - 32, title);
    ui_hline(12, BOTTOM_W - 12, list_y - 4, UI_RULE);
    for (i = top; i < n && i < top + rows; i++) {
      float y = list_y + (i - top) * ROW_H;
      int greyed = off && off[i];
      if (i == sel) ui_rect(8, y, BOTTOM_W - 16, ROW_H, UI_ACCENT);
      ui_text(16, y + (ROW_H - LINE_H(TS_BODY)) / 2 + 1, TS_BODY,
              greyed ? UI_MUTED : i == sel ? UI_PRIMARY : UI_TEXT,
              UI_LEFT, BOTTOM_W - 32, items[i]);
      if (!greyed && ui_tap(8, y, BOTTOM_W - 16, ROW_H)) {
        ui_end();
        return i;
      }
    }
    if (n > rows) {
      /* where the view is in the list */
      float bar_h = list_h * rows / n, bar_y = list_y + (list_h - bar_h) * top / (n - rows);
      ui_rect(BOTTOM_W - 9, bar_y, 3, bar_h, UI_RULE);
    }
    if (ui_button(12, SCREEN_H - 12 - BUTTON_H, 100, BUTTON_H, "Cancel", 0)) {
      ui_end();
      return -1;
    }
    ui_end();
  }
  app.closing = 1;
  return -1;
}

int prompt(const char *hint, const char *initial, char *out, size_t size, int max_chars,
           int multiline) {
  SwkbdState kb;
  SwkbdButton pressed;
  if (app.closing) return 0;
  swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, max_chars);
  swkbdSetHintText(&kb, hint);
  swkbdSetInitialText(&kb, initial ? initial : "");
  swkbdSetValidation(&kb, SWKBD_ANYTHING, 0, 0);
  swkbdSetButton(&kb, SWKBD_BUTTON_LEFT, "Cancel", false);
  swkbdSetButton(&kb, SWKBD_BUTTON_RIGHT, "OK", true);
  if (multiline) swkbdSetFeatures(&kb, SWKBD_MULTILINE);
  out[0] = 0;
  pressed = swkbdInputText(&kb, out, size);
  return pressed == SWKBD_BUTTON_RIGHT;
}

int choose_colour(const char *title, const uint32_t rgb[16], int current, int limit,
                  const char *none_label) {
  const float cw = 72, ch = 34, gx = (BOTTOM_W - 4 * cw - 3 * 4) / 2, gy = 36;
  int sel = current >= 0 && current < limit ? current : 0;
  if (limit < 1 || limit > 16) limit = 16;
  if (app.closing) return -1;
  while (ui_poll()) {
    int i, pick = -2;
    if (ui_in.down & KEY_B) return -1;
    if (ui_in.repeat & KEY_LEFT) sel = (sel + limit - 1) % limit;
    if (ui_in.repeat & KEY_RIGHT) sel = (sel + 1) % limit;
    if (ui_in.repeat & KEY_UP && sel >= 4) sel -= 4;
    if (ui_in.repeat & KEY_DOWN && sel + 4 < limit) sel += 4;
    if (ui_in.down & KEY_A) return sel;

    ui_begin();
    ui_top();
    page_draw_top();
    ui_bottom();
    ui_sheet(BOTTOM_W);
    ui_text(16, 10, TS_BODY, UI_TEXT, UI_LEFT, BOTTOM_W - 120, title);
    ui_text(BOTTOM_W - 16, 12, TS_SMALL, UI_MUTED, UI_RIGHT, 100, c64_color_names[sel]);
    for (i = 0; i < 16; i++) {
      float x = gx + (i % 4) * (cw + 4), y = gy + (i / 4) * (ch + 4);
      ui_rect_rgb(x, y, cw, ch, ui_rgb(rgb[i]));
      ui_frame(x, y, cw, ch, UI_RULE_SOFT);
      if (i == sel) {
        ui_frame(x - 2, y - 2, cw + 4, ch + 4, UI_PRIMARY);
        ui_frame(x - 3, y - 3, cw + 6, ch + 6, UI_PRIMARY);
      }
      if (i == current) ui_rect(x + cw / 2 - 3, y + ch / 2 - 3, 6, 6, UI_PAPER);
      if (i >= limit) {
        /* not allowed here: hatched over */
        int k;
        for (k = 0; k < 4; k++) ui_rect(x + 4, y + 6 + k * 7, cw - 8, 2, UI_PAPER);
        continue;
      }
      if (ui_tap(x, y, cw, ch)) pick = i;
    }
    if (ui_button(12, SCREEN_H - 12 - BUTTON_H, 90, BUTTON_H, "Cancel", 0)) pick = -1;
    if (none_label &&
        ui_button(BOTTOM_W - 12 - 110, SCREEN_H - 12 - BUTTON_H, 110, BUTTON_H, none_label, 0)) {
      pick = COLOUR_NONE;
    }
    ui_end();
    if (pick != -2) return pick;
  }
  app.closing = 1;
  return -1;
}
