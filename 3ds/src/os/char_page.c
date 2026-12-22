/*
 * The Character Worksheet (the app's editor/charset/charset-designer.tsx),
 * as on the Amiga (amiga/src/os/char_page.c): one char of a charset at a
 * time.
 *
 *   bottom: tool rail, the 8x8 grid, this char's mode or the ECM
 *           backgrounds, pens, attribute; undo, redo, previous/next char and
 *           the menu below. Select swaps it for the whole charset, to tap a
 *           char in.
 *   top:    charset and char, the char tiled, its data bytes, the charset
 *
 * The stylus draws with the tool. The buttons work too: the d-pad or circle
 * pad moves a cursor, A draws, B erases, L/R change pen, X/Y undo/redo,
 * ZL/ZR change char. Every edit goes through undo, as whole-charset steps.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/bitmap.h"
#include "core/charset.h"
#include "core/model.h"
#include "core/palette.h"
#include "core/sprites.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"
#include "os/tex.h"
#include "os/trace.h"

#define CV (app.cv)

enum { CH_TOOL_DRAW, CH_TOOL_ERASE, CH_TOOL_FILL };

/* the rail, top to bottom */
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

/* The Amiga's rail icons (7x7, '#' set). */
static const struct {
  const char *icon[7];
  int gap_before;
} tools[RAIL_COUNT] = {
    {{".....##", "....###", "...###.", "..###..", ".###...", "##.....", "#......"}, 0},
    {{".......", "...####", "..#..##", ".#..##.", "####.#.", "#..##..", "####..."}, 0},
    {{"..#....", ".#.#...", "#...#..", ".#...#.", "..#.##.", "...#.#.", ".....#."}, 0},
    {{".###.#.", "#...##.", "#..###.", "#......", "#.....#", ".#...#.", "..###.."}, 1},
    {{"...#...", "#.....#", "##.#.##", "###.###", "##.#.##", "#.....#", "...#..."}, 0},
    {{"#######", ".#####.", "..###..", "#.#.#.#", "..###..", ".#####.", "#######"}, 0},
    {{"...#...", "..###..", ".#####.", "...#...", "...#...", "...#...", "......."}, 1},
    {{".......", "...#...", "...#...", "...#...", ".#####.", "..###..", "...#..."}, 0},
    {{".......", "..#....", ".##....", "#######", ".##....", "..#....", "......."}, 0},
    {{".......", "....#..", "....##.", "#######", "....##.", "....#..", "......."}, 0},
    {{"#######", "#...###", "#...###", "#...###", "#...###", "#...###", "#######"}, 1},
    {{"..###..", "#######", ".#####.", ".#.#.#.", ".#.#.#.", ".#.#.#.", "..###.."}, 0},
};

/* ---- layout of the bottom screen */

#define CELL 22
#define GX 40
#define GY 6
#define GW (8 * CELL)
#define RAIL_X 6
#define RAIL_W 28
#define RAIL_H 16
#define COL_X (GX + GW + 6)
#define COL_W (BOTTOM_W - 6 - COL_X)
#define BAR_Y 202
#define BAR_H (SCREEN_H - 6 - BAR_Y)

/* the charset on the bottom screen (Select): 16 a row at twice the size */
#define SHEET_X 30
#define SHEET_Y 6
#define SHEET_COLS 16
#define SHEET_PITCH 18
#define SHEET_ROWS 10

/* the charset on the top screen: 32 a row at its own size */
#define OVER_COLS 32
#define OVER_PITCH 10

/* textures */
#define TEX_GRID 0
#define TEX_PREVIEW 1
#define BIG_OVERVIEW 0
#define BIG_SHEET 1

/* ---- the selection */

static int sheet_mode;  /* the charset on the bottom screen */
static int swapping;    /* the next char picked swaps with the selected one */
static int show_attrs;  /* attribute digits on the sheets */
/* The selected char's cells on traced screens (worked out when it changes). */
static CharTrace char_trace = {.ch = -1};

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
static int cur_mc(void) { return c64_char_mc(cur_cs(), (size_t)CV.sel); }
static int mode_w(void) { return cur_mc() ? 4 : 8; }
static const uint32_t *rgb(void) {
  return c64_palette_find(c64_text(app.project, "palette", NULL))->rgb;
}

/* The sheet's entries: in ECM all 256 screen codes (64 chars on each of
   the four backgrounds); otherwise the chars. */
static int sheet_count(void) { return cur_mode() == CS_ECM ? 256 : count(); }
static int entry_char(int e) { return cur_mode() == CS_ECM ? e & 63 : e; }

static int *pen_store(void) { return cur_mc() ? &CV.pen_mc : &CV.pen_hires; }
static int pen_count(void) { return cur_mc() ? 4 : 2; }
static int cur_pen(void) {
  int p = *pen_store(), n = pen_count();
  return p < n ? p : n - 1;
}
static int ecm_bg(void) { return CV.ecm_target >= 0 ? CV.ecm_target : 0; }

static void clamp_selection(void) {
  size_t n = c64_count(app.project, "charsets");
  if (CV.cs < 0 || (size_t)CV.cs >= n) CV.cs = n ? (int)n - 1 : 0;
  if (CV.sel < 0) CV.sel = 0;
  if (cur_cs() && CV.sel >= count()) CV.sel = count() - 1;
  if (cur_mode() != CS_ECM) CV.ecm_target = -1;
  if (CV.cur_x >= mode_w()) CV.cur_x = mode_w() - 1;
  if (CV.cur_y > 7) CV.cur_y = 7;
}

void char_view_reset(void) {
  memset(&app.cv, 0, sizeof app.cv);
  CV.pen_hires = 1;
  CV.pen_mc = 3;
  CV.ecm_target = -1;
  CV.hex = 1;
  sheet_mode = swapping = 0;
}

void open_charset(int i) {
  if (!app.project || i < 0 || (size_t)i >= c64_count(app.project, "charsets")) return;
  if (i != CV.cs) {
    CV.sel = 0;
    CV.ecm_target = -1;
  }
  CV.cs = i;
  swapping = 0;
  clamp_selection();
  trace_char_stale(&char_trace); /* the screens may have changed */
  app.page = PAGE_CHARS;
}

/* ---- pens: what each pixel value means for the selected char */

typedef struct Pen {
  const char *name;
  int color;
} Pen;

static int make_pens(Pen *p) {
  JNode *cs = cur_cs();
  size_t i = (size_t)CV.sel;
  CharsetMode m = cur_mode();
  int cc = c64_char_color(cs, i), bg = c64_charset_register(cs, SLOT_BACKGROUND);
  p[0].name = "Background";
  p[0].color = bg;
  if (m == CS_ECM) {
    p[0].name = "Background (B0-B3 per cell)";
    p[0].color = ecm_bg() == 0 ? bg : c64_charset_register(cs, (CharSlot)(SLOT_ECM1 + ecm_bg() - 1));
    p[1].name = "Char colour";
    p[1].color = cc;
    return 2;
  }
  if (m == CS_BITMAP) {
    int s1, s2;
    c64_char_screen_colors(cs, i, &s1, &s2);
    p[1].name = "Screen colour 1";
    p[1].color = s1;
    p[2].name = "Screen colour 2";
    p[2].color = s2;
    p[3].name = "Colour RAM";
    p[3].color = cc;
    return 4;
  }
  if (!cur_mc()) {
    p[1].name = "Char colour";
    p[1].color = cc;
    return 2;
  }
  p[1].name = "Multicolour 1";
  p[1].color = c64_charset_register(cs, SLOT_MULTICOLOR1);
  p[2].name = "Multicolour 2";
  p[2].color = c64_charset_register(cs, SLOT_MULTICOLOR2);
  p[3].name = "Char colour";
  p[3].color = cc;
  return 4;
}

/* The colour slot a pen recolours, or -1 (the ECM background pen stands for
   four: choose one of B0-B3 first). */
static int pen_slot(int pen) {
  CharsetMode m = cur_mode();
  if (m == CS_ECM) {
    if (CV.ecm_target >= 0 && pen == 0) {
      return CV.ecm_target == 0 ? SLOT_BACKGROUND : SLOT_ECM1 + CV.ecm_target - 1;
    }
    return pen == 0 ? -1 : SLOT_CHAR;
  }
  if (pen == 0) return SLOT_BACKGROUND;
  if (m == CS_BITMAP) return pen == 1 ? SLOT_SCREEN1 : pen == 2 ? SLOT_SCREEN2 : SLOT_CHAR;
  if (!cur_mc()) return SLOT_CHAR;
  return pen == 1 ? SLOT_MULTICOLOR1 : pen == 2 ? SLOT_MULTICOLOR2 : SLOT_CHAR;
}

/* ---- edits, through undo */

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
  if (r != 0) project_changed();
  return r != 0;
}

static void select_char(int i) {
  int n = count();
  if (n == 0) return;
  undo_close_group(&app.undo, id_of(cur_cs()));
  CV.sel = ((i % n) + n) % n;
  clamp_selection();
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
  edit_end(began, NULL);
}

static void choose_pen(int v) {
  *pen_store() = v;
  if (CV.tool == CH_TOOL_ERASE) CV.tool = CH_TOOL_DRAW;
}

static void cycle_pen(int delta) {
  int n = pen_count();
  choose_pen(((cur_pen() + delta) % n + n) % n);
}

static void recolour(int pen) {
  Pen pens[4];
  int slot = pen_slot(pen), limit, c, began;
  char title[64];
  if (slot < 0) {
    message("Each cell picks its background from B0-B3. Tap one of them above the pens to recolour it.");
    return;
  }
  make_pens(pens);
  limit = slot == SLOT_CHAR && cur_mode() == CS_MULTICOLOR ? 8 : 16;
  snprintf(title, sizeof title, "%s", pen == 0 && CV.ecm_target > 0 ? "ECM background" : pens[pen].name);
  c = choose_colour(title, rgb(), c64_slot_color(cur_cs(), (size_t)CV.sel, (CharSlot)slot), limit, NULL);
  if (c < 0) return;
  began = edit_begin();
  c64_set_slot_color(cur_cs(), (size_t)CV.sel, (CharSlot)slot, c);
  edit_end(began, NULL);
}

static void tap_ecm(int k) {
  if (CV.ecm_target == k) {
    recolour(0);
    return;
  }
  CV.ecm_target = k;
  CV.pen_hires = 0;
}

static void set_char_mc(int on) {
  int began;
  if (cur_mode() != CS_MULTICOLOR || on == cur_mc()) return;
  began = edit_begin();
  c64_char_set_mc(cur_cs(), (size_t)CV.sel, on);
  edit_end(began, NULL);
  clamp_selection();
}

static void do_undo(int redo) {
  const char *aid = id_of(cur_cs());
  undo_cancel(&app.undo);
  CV.stroking = 0;
  if (redo ? undo_redo(&app.undo, app.project, aid) : undo_undo(&app.undo, app.project, aid)) {
    project_changed();
    clamp_selection();
  } else {
    set_status(redo ? "Nothing to redo." : "Nothing to undo.");
  }
}

/* A char picked on a sheet: selected, or swapped with the selected one. */
static void pick_entry(int e) {
  int i = entry_char(e);
  if (swapping) {
    swapping = 0;
    set_status("");
    if (i != CV.sel) {
      int began = edit_begin();
      c64_char_swap(cur_cs(), (size_t)CV.sel, (size_t)i);
      if (edit_end(began, NULL)) {
        char t[48];
        snprintf(t, sizeof t, "Swapped $%02X and $%02X.", CV.sel, i);
        set_status(t);
      }
    }
  }
  select_char(i);
  /* in ECM the code also picks the background shown */
  if (cur_mode() == CS_ECM) CV.ecm_target = e >> 6 ? e >> 6 : -1;
}

static void start_swap(void) {
  char t[64];
  swapping = !swapping;
  snprintf(t, sizeof t, "Swap $%02X with: pick a char (B cancels).", CV.sel);
  set_status(swapping ? t : "");
  if (swapping) sheet_mode = 1;
}

/* ---- strokes */

static int paint_cell(int x, int y, void *ctx) {
  uint8_t *d = c64_char_data(cur_cs(), (size_t)CV.sel);
  (void)ctx;
  if (d) bm_set(d, CHAR_SHAPE, cur_mc(), x, y, CV.stroke_value);
  return 1;
}

static void stroke_start(int value, int x, int y, int by) {
  if (!cur_cs() || CV.stroking) return;
  if (CV.tool == CH_TOOL_FILL && value != 0) {
    uint8_t *d = c64_char_data(cur_cs(), (size_t)CV.sel);
    int began;
    if (!d) return;
    began = edit_begin();
    bm_fill(d, CHAR_SHAPE, cur_mc(), x, y, value);
    edit_end(began, NULL);
    return;
  }
  edit_begin();
  CV.stroking = by;
  CV.stroke_value = value;
  CV.last_x = x;
  CV.last_y = y;
  paint_cell(x, y, NULL);
}

static void stroke_to(int x, int y) {
  if (!CV.stroking || (x == CV.last_x && y == CV.last_y)) return;
  bm_line(CV.last_x, CV.last_y, x, y, paint_cell, NULL);
  CV.last_x = x;
  CV.last_y = y;
}

static void stroke_end(void) {
  char group[32];
  if (!CV.stroking) return;
  CV.stroking = 0;
  snprintf(group, sizeof group, "stroke-%lu", ++CV.stroke_seq);
  if (edit_end(app.undo.pending.active, group)) undo_close_group(&app.undo, id_of(cur_cs()));
}

/* The pixel (in the mode's units) at a point; with clamp, a point off the
   grid gives the nearest. 0 when off the grid. */
static int grid_hit(int px, int py, int clamp, int *x, int *y) {
  int col = (px - GX) / CELL, row = (py - GY) / CELL;
  int inside = px >= GX && px < GX + GW && py >= GY && py < GY + GW;
  if (!inside && !clamp) return 0;
  if (col < 0) col = 0;
  if (col > 7) col = 7;
  if (row < 0) row = 0;
  if (row > 7) row = 7;
  *x = cur_mc() ? col / 2 : col;
  *y = row;
  return 1;
}

/* ---- char actions */

static void copy_char(void) {
  JNode *cs = cur_cs();
  uint8_t *d = c64_char_data(cs, (size_t)CV.sel);
  int c;
  char t[40];
  if (!d) return;
  memcpy(CV.clip, d, CHAR_BYTES);
  c = c64_char_color(cs, (size_t)CV.sel);
  if (cur_mode() == CS_MULTICOLOR && cur_mc()) c |= 8;
  CV.clip_color = c;
  CV.clip_attribute = c64_char_attribute(cs, (size_t)CV.sel);
  CV.has_clip = 1;
  snprintf(t, sizeof t, "Char $%02X copied.", CV.sel);
  set_status(t);
}

static void paste_char(void) {
  int began;
  if (!CV.has_clip) {
    set_status("Copy a char first.");
    return;
  }
  began = edit_begin();
  c64_char_paste(cur_cs(), (size_t)CV.sel, CV.clip, CV.clip_color, CV.clip_attribute);
  edit_end(began, NULL);
}

static void fill_all(PetsciiSet set) {
  int began;
  if (ask(set == PETSCII_NONE ? "Clear all characters?\n\nEvery character's pixels are cleared. "
                                "Colours, attributes and screens are kept. You can undo this."
                              : "Load the PETSCII characters?\n\nEvery character's pixels are "
                                "replaced with the C64's built-in set. Colours, attributes and "
                                "screens are kept. You can undo this.",
          set == PETSCII_NONE ? "Clear all|Cancel" : "Load|Cancel") != 1) {
    return;
  }
  began = edit_begin();
  if (c64_charset_fill(cur_cs(), set) == 0) set_status("Not enough memory.");
  edit_end(began, NULL);
}

static void choose_attribute(void) {
  JNode *cs = cur_cs();
  char rows[ATTRIBUTE_COUNT][64], title[40];
  const char *items[ATTRIBUTE_COUNT];
  int v, a = c64_char_attribute(cs, (size_t)CV.sel), began;
  for (v = 0; v < ATTRIBUTE_COUNT; v++) {
    char label[48];
    c64_attribute_label(cs, v, label, sizeof label);
    snprintf(rows[v], sizeof rows[v], "%X   %s", v, label);
    items[v] = rows[v];
  }
  snprintf(title, sizeof title, "Attribute of $%02X (for game code)", CV.sel);
  v = choose(title, items, ATTRIBUTE_COUNT, a);
  if (v < 0 || v == a) return;
  began = edit_begin();
  c64_char_set_attribute(cs, (size_t)CV.sel, v);
  edit_end(began, NULL);
}

static void name_attribute(void) {
  JNode *cs = cur_cs();
  const JNode *names = j_get(cs, "attributeNames"), *n = NULL;
  int a = c64_char_attribute(cs, (size_t)CV.sel), began;
  char buf[128], hint[40];
  if (a == 0) {
    message("Give this char an attribute first (Menu > Attribute...).");
    return;
  }
  if (names && names->type == J_ARRAY && (size_t)a < names->u.arr.n) n = names->u.arr.items[a];
  snprintf(hint, sizeof hint, "Name of attribute %X (empty clears it)", a);
  if (!prompt(hint, n && n->type == J_STRING ? n->u.text.s : "", buf, sizeof buf, MAX_ATTRIBUTE_NAME, 0)) {
    return;
  }
  began = edit_begin();
  c64_charset_set_attribute_name(cs, a, buf);
  edit_end(began, NULL);
}

/* ---- the charset */

static const char *const mode_labels[] = {"Hires", "Multicolour", "ECM", "Multicolour bitmap"};

static void set_mode(void) {
  JNode *cs = cur_cs();
  size_t users = c64_maps_using_charset(app.project, cs);
  int mode = choose("Charset mode", mode_labels, 4, (int)cur_mode()), began;
  if (mode < 0 || mode == (int)cur_mode()) return;
  if (c64_charset_size(cs) > CHARSET_SIZE && mode != CS_BITMAP) {
    message("Text modes hold 256 chars: trim the tiles to 256 to switch.");
    return;
  }
  if (users) {
    char msg[240];
    snprintf(msg, sizeof msg, "%lu screen%s use%s this charset and will show it in %s mode.%s\n\nYou can undo this.",
             (unsigned long)users, users == 1 ? "" : "s", users == 1 ? "s" : "", mode_labels[mode],
             mode == CS_ECM ? "\n\nIn ECM, screen codes pick one of 64 chars and a background." : "");
    if (ask(msg, "Switch|Cancel") != 1) return;
  }
  began = edit_begin();
  if (c64_charset_set_mode(cs, (CharsetMode)mode) < 0) {
    undo_cancel(&app.undo);
    set_status("That mode can't be used here.");
    return;
  }
  CV.ecm_target = -1;
  edit_end(began, NULL);
  clamp_selection();
}

static void resize_tiles(int trim) {
  JNode *cs = cur_cs();
  size_t size = c64_charset_size(cs), to;
  int began;
  to = trim ? c64_charset_trimmed_size(app.project, cs) : size + 256;
  if (to > MAX_BITMAP_TILES || to == size) {
    set_status(trim ? "No empty, unused tiles at the end to trim." : "Bitmap charsets hold up to 1024 tiles.");
    return;
  }
  began = edit_begin();
  if (c64_charset_resize(cs, to) == 0) set_status("Not enough memory.");
  edit_end(began, NULL);
  clamp_selection();
}

static void rename_charset(void) {
  char buf[256];
  int began;
  if (!prompt("Charset name", c64_text(cur_cs(), "name", NULL), buf, sizeof buf, 64, 0)) return;
  began = edit_begin();
  c64_set_text(cur_cs(), "name", buf);
  edit_end(began, NULL);
}

static int choose_charset(const char *title, int current, int skip, int *index) {
  JNode *list = j_get(app.project, "charsets");
  const char **names;
  int n = list && list->type == J_ARRAY ? (int)list->u.arr.n : 0, i, k = 0, pick;
  if (n == 0) return -1;
  names = malloc((size_t)n * sizeof *names);
  if (!names) return -1;
  for (i = 0; i < n; i++) {
    const char *s = c64_text(list->u.arr.items[i], "name", NULL);
    if (i == skip) continue;
    names[k] = s[0] ? s : "Untitled";
    index[k++] = i;
  }
  pick = k ? choose(title, names, k, current < k ? current : 0) : -1;
  free(names);
  return pick >= 0 ? index[pick] : -1;
}

void char_new_charset(void) {
  static const char *const starts[] = {"Blank", "PETSCII: upper case + graphics", "PETSCII: lower + upper case"};
  static const PetsciiSet sets[] = {PETSCII_NONE, PETSCII_UPPER, PETSCII_LOWER};
  int k;
  if (!free_limit_ok((int)c64_count(app.project, "charsets"), "charsets")) return;
  k = choose("New charset: start with", starts, 3, 0);
  if (k < 0) return;
  if (c64_add_charset(app.project, NULL, sets[k]) <= 0) {
    set_status("Not enough memory for another charset.");
    return;
  }
  project_changed();
  open_charset((int)c64_count(app.project, "charsets") - 1);
}

static void duplicate_charset(void) {
  if (!free_limit_ok((int)c64_count(app.project, "charsets"), "charsets")) return;
  if (c64_duplicate_asset(app.project, "charsets", (size_t)CV.cs) <= 0) {
    set_status("Not enough memory to copy this charset.");
    return;
  }
  project_changed();
  open_charset(CV.cs + 1);
}

static void delete_charset(void) {
  JNode *cs = cur_cs();
  size_t users = c64_maps_using_charset(app.project, cs), n = c64_count(app.project, "charsets");
  char msg[240], id[64];
  const char *name = c64_text(cs, "name", NULL);
  long reassign = -1;
  int r;
  c64_copy_cut(id, sizeof id, id_of(cs));
  if (users == 0) {
    snprintf(msg, sizeof msg, "Delete the charset \"%.60s\"?\n\nThis cannot be undone.", name);
    if (ask(msg, "Delete|Keep it") != 1) return;
  } else if (n < 2) {
    snprintf(msg, sizeof msg, "\"%.60s\" is used by %lu screen%s. Create another charset first, so those screens have one to use.",
             name, (unsigned long)users, users == 1 ? "" : "s");
    message(msg);
    return;
  } else {
    int *index = malloc(n * sizeof *index);
    if (!index) return;
    snprintf(msg, sizeof msg, "Delete \"%.40s\": move its %lu screen%s to", name, (unsigned long)users,
             users == 1 ? "" : "s");
    reassign = choose_charset(msg, 0, CV.cs, index);
    free(index);
    if (reassign < 0) return;
  }
  r = c64_remove_charset(app.project, (size_t)CV.cs, reassign);
  if (r < 0) {
    message("Those screens use screen codes the other charset doesn't have. Choose a charset with as many chars.");
    return;
  }
  if (r == 0) {
    set_status("Not enough memory.");
    return;
  }
  undo_forget(&app.undo, id);
  project_changed();
  if (c64_count(app.project, "charsets") == 0) {
    CV.cs = 0;
    app.page = PAGE_PROJECT;
    return;
  }
  if (CV.cs > 0 && (size_t)CV.cs >= c64_count(app.project, "charsets")) CV.cs--;
  CV.sel = 0;
  clamp_selection();
}

static void char_menu(void) {
  enum {
    M_BACK,
    M_SHEET,
    M_COPY,
    M_PASTE,
    M_SWAP,
    M_ATTR,
    M_ATTR_NAME,
    M_SHOW_ATTRS,
    M_MODE,
    M_ADD_TILES,
    M_TRIM,
    M_CLEAR_ALL,
    M_PETSCII,
    M_CHOOSE,
    M_NEW,
    M_DUP,
    M_RENAME,
    M_DELETE,
    M_HEX,
    M_TRACE,
    M_EXPORT,
    M_RUN_C64,
    M_IMPORT_CTM,
    M_SAVE,
    M_SETTINGS
  };
  const char *items[32];
  int ids[32], n = 0, pick;
#define ITEM(id, text) (items[n] = (text), ids[n++] = (id))
  ITEM(M_BACK, "Back to the project");
  ITEM(M_SHEET, sheet_mode ? "Show the char editor" : "Show the whole charset");
  ITEM(M_COPY, "Copy char");
  ITEM(M_PASTE, "Paste char");
  ITEM(M_SWAP, "Swap with another char...");
  ITEM(M_ATTR, "Attribute...");
  ITEM(M_ATTR_NAME, "Name the attribute...");
  ITEM(M_SHOW_ATTRS, show_attrs ? "Hide attributes on the charset" : "Show attributes on the charset");
  ITEM(M_MODE, "Charset mode...");
  if (cur_mode() == CS_BITMAP) {
    ITEM(M_ADD_TILES, "Add 256 tiles");
    ITEM(M_TRIM, "Trim unused tiles");
  }
  ITEM(M_CLEAR_ALL, "Clear all characters");
  ITEM(M_PETSCII, "Load PETSCII characters");
  ITEM(M_CHOOSE, "Choose charset...");
  ITEM(M_NEW, "New charset...");
  ITEM(M_DUP, "Duplicate charset");
  ITEM(M_RENAME, "Rename charset...");
  ITEM(M_DELETE, "Delete charset...");
  ITEM(M_HEX, CV.hex ? "Data bytes in decimal" : "Data bytes in hex");
  ITEM(M_TRACE, "Tracing...");
  ITEM(M_EXPORT, "Export...");
  ITEM(M_RUN_C64, PRO_LABEL("Run on C64"));
  ITEM(M_IMPORT_CTM, "Import CharPad project...");
  ITEM(M_SAVE, "Save project");
  ITEM(M_SETTINGS, "Settings");
#undef ITEM
  pick = choose("Character Worksheet", items, n, 0);
  if (pick < 0) return;
  switch (ids[pick]) {
    case M_BACK: app.page = PAGE_PROJECT; break;
    case M_SHEET: sheet_mode = !sheet_mode; break;
    case M_COPY: copy_char(); break;
    case M_PASTE: paste_char(); break;
    case M_SWAP: start_swap(); break;
    case M_ATTR: choose_attribute(); break;
    case M_ATTR_NAME: name_attribute(); break;
    case M_SHOW_ATTRS: show_attrs = !show_attrs; break;
    case M_MODE: set_mode(); break;
    case M_ADD_TILES:
      if (pro_gate("Bitmap charsets past 256 tiles")) resize_tiles(0);
      break;
    case M_TRIM: resize_tiles(1); break;
    case M_CLEAR_ALL: fill_all(PETSCII_NONE); break;
    case M_PETSCII: {
      static const char *const sets[] = {"Upper case + graphics", "Lower + upper case"};
      int k = choose("Load PETSCII", sets, 2, 0);
      if (k >= 0) fill_all(k == 0 ? PETSCII_UPPER : PETSCII_LOWER);
      break;
    }
    case M_CHOOSE: {
      int index[256];
      int k = c64_count(app.project, "charsets") <= 256 ? choose_charset("Charset", CV.cs, -1, index) : -1;
      if (k >= 0) open_charset(k);
      break;
    }
    case M_NEW: char_new_charset(); break;
    case M_DUP: duplicate_charset(); break;
    case M_RENAME: rename_charset(); break;
    case M_DELETE: delete_charset(); break;
    case M_HEX: CV.hex = !CV.hex; break;
    case M_TRACE:
      trace_char_update(&char_trace, cur_cs(), CV.sel, cur_mode() == CS_ECM);
      trace_char_menu(&char_trace, cur_cs(), CV.sel);
      break;
    case M_EXPORT: export_dialog(); break;
    case M_RUN_C64: run_on_c64(); break;
    case M_IMPORT_CTM: import_file(0); break;
    case M_SAVE: project_save_now(); break;
    case M_SETTINGS: settings_dialog(); break;
  }
}

/* ---- drawing */

static void draw_icon(const char *const icon[7], float x, float y, UiColour c) {
  int r, k;
  for (r = 0; r < 7; r++) {
    for (k = 0; k < 7; k++) {
      if (icon[r][k] == '#') ui_rect(x + k * 2, y + r * 2, 2, 2, c);
    }
  }
}

/* The first sheet entry shown on the top screen: the 256 holding the
   selected char (bitmap charsets can have up to 1024). */
static int overview_first(void) { return cur_mode() == CS_ECM ? 0 : (CV.sel / 256) * 256; }

/* An attribute's hex digit in a box at the right of an entry. */
static void attr_badge(int e, float x, float y, float size) {
  int a = c64_char_attribute(cur_cs(), (size_t)entry_char(e));
  char t[2];
  if (!a) return;
  snprintf(t, sizeof t, "%X", a);
  ui_rect(x + size - 7, y, 7, 9, UI_TEXT);
  ui_text(x + size - 3.5f, y - 1, TS_SMALL * 0.7f, UI_PAPER, UI_CENTRE, 0, t);
}

void char_page_draw_top(void) {
  JNode *cs = cur_cs();
  const uint32_t *pal = rgb();
  CharsetMode m = cur_mode();
  Pen pens[4];
  char t[200], attr[48];
  float y;
  int n_pens, i, first, n;
  ui_sheet(TOP_W);
  if (!cs) return;
  snprintf(t, sizeof t, "%s $%02X of %d", m == CS_BITMAP ? "Tile" : "Char", CV.sel, count());
  ui_text(TOP_W - 16, 18, TS_SMALL, UI_MUTED, UI_RIGHT, 0, t);
  y = ui_title(16, 12, TOP_W - 130, c64_text(cs, "name", NULL));

  /* mode, colours, attribute */
  n_pens = make_pens(pens);
  {
    size_t o = (size_t)snprintf(t, sizeof t, "%s%s", mode_labels[m], m == CS_MULTICOLOR ? (cur_mc() ? " char" : ", hires char") : "");
    for (i = 0; i < n_pens && o < sizeof t; i++) {
      o += (size_t)snprintf(t + o, sizeof t - o, "%s%s", i ? ", " : " - ", c64_color_names[pens[i].color & 15]);
    }
    c64_attribute_label(cs, c64_char_attribute(cs, (size_t)CV.sel), attr, sizeof attr);
    if (c64_char_attribute(cs, (size_t)CV.sel) && o < sizeof t) {
      snprintf(t + o, sizeof t - o, "    Attribute: %s", attr);
    }
    ui_text(16, y - 2, TS_SMALL, UI_TEXT, UI_LEFT, TOP_W - 32, t);
  }
  y += 16;

  /* the char tiled (in ECM, on each background), then its data bytes */
  tex_char(tex_get(TEX_PREVIEW), cs, (size_t)CV.sel, ecm_bg(), pal);
  if (m == CS_ECM) {
    for (i = 0; i < 4; i++) {
      PicTex *pt = tex_get(TEX_PREVIEW + 1 + i);
      float x = 16 + i * 30;
      tex_char(pt, cs, (size_t)CV.sel, i, pal);
      tex_draw(pt, x, y, 3, 3);
      ui_frame(x - 1, y - 1, 26, 26, i == ecm_bg() ? UI_PRIMARY : UI_RULE_SOFT);
      snprintf(t, sizeof t, "$%02X", (i << 6) | CV.sel);
      ui_text(x + 12, y + 26, TS_SMALL * 0.85f, UI_MUTED, UI_CENTRE, 0, t);
    }
  } else {
    int r, k;
    for (r = 0; r < 3; r++) {
      for (k = 0; k < 6; k++) tex_draw(tex_get(TEX_PREVIEW), 16 + k * 16, y + r * 16, 2, 2);
    }
  }
  {
    const uint8_t *d = c64_char_data(cs, (size_t)CV.sel);
    for (i = 0; d && i < 8; i++) {
      char bits[9];
      int b;
      for (b = 0; b < 8; b++) bits[b] = d[i] & (0x80 >> b) ? '#' : '.';
      bits[8] = 0;
      if (CV.hex) snprintf(t, sizeof t, "$%02X  %s", d[i], bits);
      else snprintf(t, sizeof t, "%3d  %s", d[i], bits);
      ui_text(140 + (i / 4) * 128, y + (i % 4) * 12, TS_SMALL, UI_TEXT, UI_LEFT, 0, t);
    }
  }
  y += 56;

  /* the charset: 256 at their own size, the selected one framed */
  first = overview_first();
  n = sheet_count() - first;
  if (n > 256) n = 256;
  if (c64_charset_size(cs) > CHARSET_SIZE) {
    snprintf(t, sizeof t, "Tiles $%03X-$%03X of %d", first, first + n - 1, count());
    ui_text(TOP_W - 16, y - 14, TS_SMALL * 0.85f, UI_MUTED, UI_RIGHT, 0, t);
  }
  {
    const float ox = (TOP_W - OVER_COLS * OVER_PITCH) / 2.0f;
    PicTex *big = tex_big(BIG_OVERVIEW);
    tex_sheet(big, cs, first, n, OVER_COLS, OVER_PITCH, m == CS_ECM, pal);
    tex_draw(big, ox, y, 1, 1);
    for (i = 0; i < n; i++) {
      int e = first + i;
      float x = ox + (i % OVER_COLS) * OVER_PITCH, ey = y + (i / OVER_COLS) * OVER_PITCH;
      if (entry_char(e) == CV.sel && (m != CS_ECM || e >> 6 == ecm_bg())) {
        ui_frame(x - 1, ey - 1, 10, 10, UI_PRIMARY);
      }
    }
  }
  if (app.status[0]) {
    ui_text(16, SCREEN_H - 40, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, app.status);
  } else {
    char d[160];
    trace_char_status(&char_trace, d, sizeof d);
    if (d[0]) ui_text(16, SCREEN_H - 40, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, d);
  }
  if (sheet_mode) {
    ui_hints("Tap a char  D-pad move  A/B/Select back  L/R page  X undo  Y redo  Start menu");
  } else {
    ui_hints("A draw  B erase  L/R pen  X undo  Y redo  ZL/ZR char  Select charset  Start menu");
  }
}

/* What was tapped, acted on after the frame is drawn (dialogs draw frames
   of their own). */
enum {
  A_NONE,
  A_RAIL,
  A_HIRES,
  A_MC,
  A_ECM,
  A_PEN,
  A_ATTR,
  A_SHEET,
  A_UNDO,
  A_REDO,
  A_PREV,
  A_NEXT,
  A_MENU,
  A_ENTRY,
  A_COPY,
  A_PASTE,
  A_SWAP,
  A_BACK
};

static int sheet_top; /* the first row shown on the bottom sheet */

static int sheet_rows(void) { return (sheet_count() + SHEET_COLS - 1) / SHEET_COLS; }

static void sheet_reveal(int e) {
  int row = e / SHEET_COLS;
  if (row < sheet_top) sheet_top = row;
  if (row >= sheet_top + SHEET_ROWS) sheet_top = row - SHEET_ROWS + 1;
}

static int selected_entry(void) { return cur_mode() == CS_ECM ? (ecm_bg() << 6) | CV.sel : CV.sel; }

static void draw_sheet(int *act, int *arg) {
  static float drag_from;
  static int drag_top;
  JNode *cs = cur_cs();
  int total = sheet_count(), rows = sheet_rows(), first, n, i;
  char t[24];

  if (ui_in.down & KEY_TOUCH) {
    drag_from = ui_in.ty;
    drag_top = sheet_top;
  } else if (ui_in.touching && ui_in.dragged && ui_in.press_y < BAR_Y) {
    sheet_top = drag_top - (int)((ui_in.ty - drag_from) / SHEET_PITCH);
  }
  if (sheet_top > rows - SHEET_ROWS) sheet_top = rows - SHEET_ROWS;
  if (sheet_top < 0) sheet_top = 0;

  first = sheet_top * SHEET_COLS;
  n = total - first;
  if (n > SHEET_ROWS * SHEET_COLS) n = SHEET_ROWS * SHEET_COLS;
  {
    PicTex *big = tex_big(BIG_SHEET);
    /* drawn twice the size: 9 apart in the texture, 18 on the screen */
    tex_sheet(big, cs, first, n, SHEET_COLS, SHEET_PITCH / 2, cur_mode() == CS_ECM, rgb());
    tex_draw(big, SHEET_X, SHEET_Y, 2, 2);
  }
  for (i = 0; i < SHEET_ROWS && sheet_top + i < rows; i++) {
    snprintf(t, sizeof t, "%02X", (first + i * SHEET_COLS) & 0xff);
    ui_text(SHEET_X - 3, SHEET_Y + i * SHEET_PITCH + 1, TS_SMALL * 0.8f, UI_MUTED, UI_RIGHT, 0, t);
  }
  for (i = 0; i < n; i++) {
    int e = first + i;
    float x = SHEET_X + (i % SHEET_COLS) * SHEET_PITCH, y = SHEET_Y + (i / SHEET_COLS) * SHEET_PITCH;
    if (show_attrs) attr_badge(e, x, y, 16);
    if (e == selected_entry()) {
      ui_frame(x - 2, y - 2, 20, 20, UI_PRIMARY);
      ui_frame(x - 1, y - 1, 18, 18, UI_PRIMARY);
    } else if (cur_mode() == CS_ECM && entry_char(e) == CV.sel) {
      ui_frame(x - 1, y - 1, 18, 18, UI_RULE);
    }
    if (ui_tap(x - 1, y - 1, SHEET_PITCH, SHEET_PITCH)) {
      *act = A_ENTRY;
      *arg = e;
    }
  }
  if (rows > SHEET_ROWS) {
    float h = SHEET_ROWS * SHEET_PITCH, bar_h = h * SHEET_ROWS / rows;
    float bar_y = SHEET_Y + (h - bar_h) * sheet_top / (rows - SHEET_ROWS);
    ui_rect(BOTTOM_W - 5, bar_y, 2, bar_h, UI_RULE);
  }

  if (ui_button(6, BAR_Y, 56, BAR_H, "Copy", 0)) *act = A_COPY;
  if (ui_button(66, BAR_Y, 56, BAR_H, "Paste", 0)) *act = A_PASTE;
  if (ui_button(126, BAR_Y, 70, BAR_H, swapping ? "Swap..." : "Swap", swapping)) *act = A_SWAP;
  if (ui_button(204, BAR_Y, 52, BAR_H, "Menu", 0)) *act = A_MENU;
  if (ui_button(260, BAR_Y, BOTTOM_W - 6 - 260, BAR_H, "Edit", 1)) *act = A_BACK;
}

static void draw_bottom(int *act, int *arg) {
  JNode *cs = cur_cs();
  const uint32_t *pal = rgb();
  CharsetMode m = cur_mode();
  int mc = cur_mc(), i, n_pens;
  Pen pens[4];
  char t[32];

  ui_sheet(BOTTOM_W);
  if (sheet_mode) {
    draw_sheet(act, arg);
    return;
  }

  /* the rail */
  for (i = 0; i < RAIL_COUNT; i++) {
    float y = GY + i * RAIL_H;
    int on = i <= RAIL_FILL && CV.tool == i;
    if (tools[i].gap_before) ui_hline(RAIL_X + 2, RAIL_X + RAIL_W - 2, y - 1, UI_RULE_SOFT);
    if (on) ui_rect(RAIL_X, y, RAIL_W, RAIL_H - 1, UI_PRIMARY);
    draw_icon(tools[i].icon, RAIL_X + (RAIL_W - 14) / 2, y + 1,
              on ? UI_ON_PRIMARY : i == RAIL_ROTATE && mc ? UI_MUTED : UI_TEXT);
    if (ui_tap(RAIL_X, y, RAIL_W, RAIL_H)) {
      *act = A_RAIL;
      *arg = i;
    }
  }

  /* the grid: the char as the C64 draws it, then the lines */
  tex_char(tex_get(TEX_GRID), cs, (size_t)CV.sel, ecm_bg(), pal);
  tex_draw(tex_get(TEX_GRID), GX, GY, CELL, CELL);
  /* tracing paper from a traced screen's cell holding this char; "under"
     shows on the background's pixels */
  trace_char_update(&char_trace, cs, CV.sel, m == CS_ECM);
  if (char_trace.n) {
    uint8_t px[64], mask[64];
    int bg = (int)c64_int(cs, "background", 0), k;
    c64_render_char(cs, (size_t)CV.sel, ecm_bg(), px);
    for (k = 0; k < 64; k++) mask[k] = (px[k] & 15) == bg;
    trace_char_draw(&char_trace, cs, GX, GY, CELL, mask);
  }
  for (i = 0; i <= 8; i += mc ? 2 : 1) ui_rect(GX + i * CELL, GY, 1, GW, i % 8 == 0 ? UI_RULE : UI_RULE_SOFT);
  for (i = 0; i <= 8; i++) ui_rect(GX, GY + i * CELL, GW + 1, 1, i % 8 == 0 ? UI_RULE : UI_RULE_SOFT);
  if (CV.cursor_shown) {
    float w = (mc ? 2 : 1) * CELL, x = GX + CV.cur_x * w, y = GY + CV.cur_y * CELL;
    ui_frame(x - 1, y - 1, w + 3, CELL + 3, UI_PRIMARY);
    ui_frame(x, y, w + 1, CELL + 1, UI_ON_PRIMARY);
  }

  /* this char's mode, the ECM backgrounds, or what the set is */
  if (m == CS_MULTICOLOR) {
    if (ui_button(COL_X, GY, COL_W / 2 - 1, 22, "Hi", !mc)) *act = A_HIRES;
    if (ui_button(COL_X + COL_W / 2 + 1, GY, COL_W / 2 - 1, 22, "MC", mc)) *act = A_MC;
  } else if (m == CS_ECM) {
    float w = (COL_W - 6) / 4.0f;
    for (i = 0; i < 4; i++) {
      float x = COL_X + i * (w + 2);
      int c = i == 0 ? c64_charset_register(cs, SLOT_BACKGROUND)
                     : c64_charset_register(cs, (CharSlot)(SLOT_ECM1 + i - 1));
      snprintf(t, sizeof t, "B%d", i);
      if (ui_button(x, GY, w, 22, t, CV.ecm_target == i)) {
        *act = A_ECM;
        *arg = i;
      }
      ui_rect_rgb(x + 3, GY + 18, w - 6, 3, ui_rgb(pal[c & 15]));
    }
  } else {
    ui_text(COL_X + COL_W / 2, GY + 4, TS_SMALL, UI_MUTED, UI_CENTRE, COL_W, m == CS_BITMAP ? "Bitmap tile" : "Hires char");
  }

  /* pens, as swatches */
  n_pens = make_pens(pens);
  for (i = 0; i < n_pens; i++) {
    float y = GY + 30 + i * 30, h = 26;
    int sel = i == cur_pen();
    ui_rect_rgb(COL_X, y, COL_W, h, ui_rgb(pal[pens[i].color & 15]));
    ui_frame(COL_X, y, COL_W, h, UI_RULE);
    if (sel) {
      ui_frame(COL_X - 2, y - 2, COL_W + 4, h + 4, UI_PRIMARY);
      ui_frame(COL_X - 3, y - 3, COL_W + 6, h + 6, UI_PRIMARY);
    }
    if (ui_tap(COL_X, y, COL_W, h)) {
      *act = A_PEN;
      *arg = i;
    }
  }

  /* the attribute, and the whole charset */
  snprintf(t, sizeof t, "Attr %X", c64_char_attribute(cs, (size_t)CV.sel));
  if (ui_button(COL_X, GY + 150, COL_W, 22, t, 0)) *act = A_ATTR;
  if (ui_button(COL_X, GY + 176, COL_W, 22, "Charset", 0)) *act = A_SHEET;

  /* the bar */
  if (ui_button(6, BAR_Y, 50, BAR_H, "Undo", 0)) *act = A_UNDO;
  if (ui_button(60, BAR_Y, 50, BAR_H, "Redo", 0)) *act = A_REDO;
  if (ui_button(118, BAR_Y, 30, BAR_H, "<", 0)) *act = A_PREV;
  snprintf(t, sizeof t, "$%02X", CV.sel);
  ui_text(118 + 30 + 38, BAR_Y + (BAR_H - LINE_H(TS_BODY)) / 2, TS_BODY, UI_TEXT, UI_CENTRE, 72, t);
  if (ui_button(224, BAR_Y, 30, BAR_H, ">", 0)) *act = A_NEXT;
  if (ui_button(260, BAR_Y, BOTTOM_W - 6 - 260, BAR_H, "Menu", 0)) *act = A_MENU;
}

/* ---- each frame */

static void move_cursor(int dx, int dy) {
  CV.cursor_shown = 1;
  CV.cur_x += dx;
  CV.cur_y += dy;
  if (CV.cur_x < 0) CV.cur_x = 0;
  if (CV.cur_x >= mode_w()) CV.cur_x = mode_w() - 1;
  if (CV.cur_y < 0) CV.cur_y = 0;
  if (CV.cur_y > 7) CV.cur_y = 7;
  if (CV.stroking >= 2) stroke_to(CV.cur_x, CV.cur_y);
}

static void move_entry(int delta) {
  int total = sheet_count(), e = selected_entry() + delta;
  if (e < 0 || e >= total) return;
  pick_entry(e);
  sheet_reveal(e);
}

static void sheet_buttons(void) {
  u32 down = ui_in.down, rep = ui_in.repeat;
  if (rep & KEY_LEFT) move_entry(-1);
  if (rep & KEY_RIGHT) move_entry(1);
  if (rep & KEY_UP) move_entry(-SHEET_COLS);
  if (rep & KEY_DOWN) move_entry(SHEET_COLS);
  if (rep & KEY_L) sheet_top -= SHEET_ROWS;
  if (rep & KEY_R) sheet_top += SHEET_ROWS;
  if (down & KEY_B && swapping) {
    swapping = 0;
    set_status("");
  } else if (down & (KEY_A | KEY_B | KEY_SELECT)) {
    sheet_mode = 0;
  }
  if (down & KEY_X) do_undo(0);
  if (down & KEY_Y) do_undo(1);
}

static void buttons(void) {
  u32 down = ui_in.down, rep = ui_in.repeat;
  circlePosition cp;
  if (sheet_mode) {
    sheet_buttons();
    return;
  }
  if (rep & KEY_DLEFT) move_cursor(-1, 0);
  if (rep & KEY_DRIGHT) move_cursor(1, 0);
  if (rep & KEY_DUP) move_cursor(0, -1);
  if (rep & KEY_DDOWN) move_cursor(0, 1);
  hidCircleRead(&cp);
  if (abs(cp.dx) > 40 || abs(cp.dy) > 40) {
    if (CV.pad_wait > 0) {
      CV.pad_wait--;
    } else {
      int far = abs(cp.dx) > 120 || abs(cp.dy) > 120;
      move_cursor(cp.dx > 40 ? 1 : cp.dx < -40 ? -1 : 0, cp.dy > 40 ? -1 : cp.dy < -40 ? 1 : 0);
      CV.pad_wait = far ? 3 : 8;
    }
  } else {
    CV.pad_wait = 0;
  }
  if (down & KEY_A && !CV.stroking) {
    CV.cursor_shown = 1;
    stroke_start(CV.tool == CH_TOOL_ERASE ? 0 : cur_pen(), CV.cur_x, CV.cur_y, 2);
  }
  if (down & KEY_B && !CV.stroking) {
    CV.cursor_shown = 1;
    stroke_start(0, CV.cur_x, CV.cur_y, 3);
  }
  if ((CV.stroking == 2 && !(ui_in.held & KEY_A)) || (CV.stroking == 3 && !(ui_in.held & KEY_B))) {
    stroke_end();
  }
  if (CV.stroking) return;
  if (down & KEY_L) cycle_pen(-1);
  if (down & KEY_R) cycle_pen(1);
  if (down & KEY_X) do_undo(0);
  if (down & KEY_Y) do_undo(1);
  if (down & KEY_ZL) select_char(CV.sel - 1);
  if (down & KEY_ZR) select_char(CV.sel + 1);
  if (down & KEY_SELECT) {
    sheet_mode = 1;
    sheet_reveal(selected_entry());
  }
}

void char_page_frame(void) {
  int act = A_NONE, arg = 0, x, y;
  clamp_selection();
  if (!cur_cs()) {
    app.page = PAGE_PROJECT;
    return;
  }
  if (ui_in.down & KEY_START && !CV.stroking) {
    char_menu();
    return;
  }
  if (!sheet_mode && ui_in.down & KEY_TOUCH && !CV.stroking && grid_hit(ui_in.tx, ui_in.ty, 0, &x, &y)) {
    CV.cursor_shown = 0;
    stroke_start(CV.tool == CH_TOOL_ERASE ? 0 : cur_pen(), x, y, 1);
  } else if (CV.stroking == 1) {
    if (ui_in.touching) {
      grid_hit(ui_in.tx, ui_in.ty, 1, &x, &y);
      stroke_to(x, y);
    } else {
      stroke_end();
    }
  }
  buttons();

  ui_begin();
  ui_top();
  char_page_draw_top();
  ui_bottom();
  draw_bottom(&act, &arg);
  ui_end();

  if (CV.stroking) return;
  switch (act) {
    case A_RAIL:
      if (arg <= RAIL_FILL) CV.tool = arg;
      else transform(arg);
      break;
    case A_HIRES: set_char_mc(0); break;
    case A_MC: set_char_mc(1); break;
    case A_ECM: tap_ecm(arg); break;
    case A_PEN:
      if (arg == cur_pen()) recolour(arg);
      else choose_pen(arg);
      break;
    case A_ATTR: choose_attribute(); break;
    case A_SHEET:
      sheet_mode = 1;
      sheet_reveal(selected_entry());
      break;
    case A_UNDO: do_undo(0); break;
    case A_REDO: do_undo(1); break;
    case A_PREV: select_char(CV.sel - 1); break;
    case A_NEXT: select_char(CV.sel + 1); break;
    case A_MENU: char_menu(); break;
    case A_ENTRY: {
      /* a second tap on the selected char goes back to the editor */
      int again = arg == selected_entry() && !swapping;
      pick_entry(arg);
      if (again) sheet_mode = 0;
      break;
    }
    case A_COPY: copy_char(); break;
    case A_PASTE: paste_char(); break;
    case A_SWAP: start_swap(); break;
    case A_BACK: sheet_mode = 0; break;
  }
}
