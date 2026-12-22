/*
 * Drawing and input for both screens, immediate-mode: each frame a page
 * draws its widgets, and a widget returns 1 on the frame it was tapped.
 *
 * Coordinates are pixels: the top screen is 400x240, the bottom (touch)
 * 320x240. Text is UTF-8 in the system font.
 */
#ifndef C64PAD_UI_H
#define C64PAD_UI_H

#include <3ds.h>
#include <stdint.h>

#define TOP_W 400
#define BOTTOM_W 320
#define SCREEN_H 240

/* Text sizes (scales of the system font) and their line heights. */
#define TS_TITLE 0.75f
#define TS_BODY 0.5f
#define TS_SMALL 0.42f
#define LINE_H(size) ((size) * 30.0f)

/* The worksheet colours of docs/DESIGN.md, light or dark. */
typedef enum UiColour {
  UI_DESK,
  UI_TEXT,
  UI_PAPER,
  UI_PRIMARY,
  UI_MUTED,
  UI_RULE,
  UI_RULE_SOFT,
  UI_ACCENT,     /* selected-row tint */
  UI_ON_PRIMARY, /* text on a primary button */
  UI_COLOUR_COUNT
} UiColour;

enum { UI_LEFT = 0, UI_CENTRE = 1, UI_RIGHT = 2 };

/* This frame's input. */
typedef struct UiInput {
  u32 down, held, up;      /* hidKeysDown/Held/Up */
  u32 repeat;              /* down, plus repeats while the d-pad is held */
  int touching;            /* the stylus is on the screen */
  int tx, ty;              /* where it is (or was last) */
  int press_x, press_y;    /* where it went down */
  int dragged;             /* it moved far enough to be a drag, not a tap */
  int tapped;              /* it came up this frame without dragging */
} UiInput;

extern UiInput ui_in;

void ui_init(void);
void ui_exit(void);
void ui_set_dark(int dark);
u32 ui_colour(UiColour c);
u32 ui_rgb(uint32_t rgb); /* 0xRRGGBB, opaque */

/* Reads the buttons and touch. 0 when the system wants the app to close
   (the HOME menu's Close): the caller saves what it can and quits. */
int ui_poll(void);

/* A frame: ui_begin, then ui_top and/or ui_bottom with drawing after each,
   then ui_end. Each screen starts cleared to the desk colour. */
void ui_begin(void);
void ui_top(void);
void ui_bottom(void);
void ui_end(void);

/* One line of text; cut with "..." past max_w (0: no limit). Returns its
   width as drawn. */
float ui_text(float x, float y, float size, UiColour c, int align, float max_w, const char *s);
float ui_text_rgb(float x, float y, float size, u32 colour, int align, float max_w, const char *s);
float ui_text_width(float size, const char *s);
/* Wrapped text (words, and line breaks in s) in a box max_lines high (0:
   no limit). Returns the height used. */
float ui_wrap(float x, float y, float w, float size, UiColour c, int max_lines, const char *s);

void ui_rect(float x, float y, float w, float h, UiColour c);
void ui_rect_rgb(float x, float y, float w, float h, u32 colour);
void ui_frame(float x, float y, float w, float h, UiColour c); /* 1-pixel outline */
void ui_hline(float x0, float x1, float y, UiColour c);

/* The paper sheet filling a screen, with a margin of desk around it. */
void ui_sheet(float w);
/* A title with the worksheet's double rule under it; returns the y below. */
float ui_title(float x, float y, float w, const char *s);

/* 1 if this frame's tap started and ended inside the box (bottom screen). */
int ui_tap(float x, float y, float w, float h);
/* A button; primary is filled with the accent colour. 1 when tapped. */
int ui_button(float x, float y, float w, float h, const char *label, int primary);
/* The button hints line along the bottom of the top screen. */
void ui_hints(const char *s);

#endif
