/*
 * The Sprite Worksheet (the app's editor/sprite/sprite-designer.tsx), as on
 * the Amiga (amiga/src/os/sprite_page.c): one sprite of a set at a time.
 *
 *   bottom: tool rail, the 24x21 grid, mode, pens, X/Y expand; undo, redo,
 *           previous/next sprite and the menu below
 *   top:    set and sprite, the preview on a C64 screen, the set's sprites
 *           (Select: the data bytes instead)
 *
 * The stylus draws with the tool. The buttons work too: the d-pad or circle
 * pad moves a cursor, A draws, B erases, L/R change pen, X/Y undo/redo,
 * ZL/ZR change sprite. Every edit goes through undo.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/bitmap.h"
#include "core/model.h"
#include "core/palette.h"
#include "core/sprites.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"
#include "os/tex.h"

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

/* The Amiga's rail icons (7x7, '#' set). */
static const struct {
  const char *icon[7];
  const char *name;
  int gap_before;
} tools[RAIL_COUNT] = {
    {{".....##", "....###", "...###.", "..###..", ".###...", "##.....", "#......"}, "Draw", 0},
    {{".......", "...####", "..#..##", ".#..##.", "####.#.", "#..##..", "####..."}, "Erase", 0},
    {{"..#....", ".#.#...", "#...#..", ".#...#.", "..#.##.", "...#.#.", ".....#."}, "Fill", 0},
    {{"...#...", "#.....#", "##.#.##", "###.###", "##.#.##", "#.....#", "...#..."},
     "Flip horizontally", 1},
    {{"#######", ".#####.", "..###..", "#.#.#.#", "..###..", ".#####.", "#######"},
     "Flip vertically", 0},
    {{"...#...", "..###..", ".#####.", "...#...", "...#...", "...#...", "......."},
     "Shift up", 1},
    {{".......", "...#...", "...#...", "...#...", ".#####.", "..###..", "...#..."},
     "Shift down", 0},
    {{".......", "..#....", ".##....", "#######", ".##....", "..#....", "......."},
     "Shift left", 0},
    {{".......", "....#..", "....##.", "#######", "....##.", "....#..", "......."},
     "Shift right", 0},
    {{"#######", "#...###", "#...###", "#...###", "#...###", "#...###", "#######"}, "Invert", 1},
    {{"..###..", "#######", ".#####.", ".#.#.#.", ".#.#.#.", ".#.#.#.", "..###.."},
     "Clear the sprite", 0},
};

/* ---- layout of the bottom screen */

#define CELL 9
#define GX 40
#define GY 6
#define GW (SPRITE_WIDTH * CELL)
#define GH (SPRITE_HEIGHT * CELL)
#define RAIL_X 6
#define RAIL_W 28
#define RAIL_H 17
#define COL_X (GX + GW + 6)
#define COL_W (BOTTOM_W - 6 - COL_X)
#define BAR_Y (GY + GH + 5)
#define BAR_H (SCREEN_H - 6 - BAR_Y)

/* the top screen's thumbnails of the set */
#define THUMBS_COLS 4
#define THUMBS_ROWS 3
#define THUMB_W 50
#define THUMB_H 43

/* textures: the grid, the preview, then the thumbnails */
#define TEX_GRID 0
#define TEX_PREVIEW 1
#define TEX_THUMB 2

/* The C64 screen behind previews (docs/DESIGN.md): c64-screen, c64-border. */
#define C64_SCREEN 0x2e2c9b
#define C64_BORDER 0x706deb

/* ---- the selection */

static JNode *cur_set(void) {
  JNode *sets = j_get(app.project, "spriteSets");
  if (!sets || sets->type != J_ARRAY || SV.set < 0 || (size_t)SV.set >= sets->u.arr.n) return NULL;
  return sets->u.arr.items[SV.set];
}

static JNode *cur_sprite(void) { return c64_sprite_at(cur_set(), (size_t)SV.sprite); }

static const char *id_of(const JNode *n) {
  const JNode *id = j_get(n, "id");
  return id && id->type == J_STRING ? id->u.text.s : "";
}

static int cur_mc(void) { return c64_sprite_mc(cur_sprite()); }
static int *cur_pen(void) { return cur_mc() ? &SV.pen_mc : &SV.pen_hires; }
static int mode_w(void) { return cur_mc() ? SPRITE_WIDTH / 2 : SPRITE_WIDTH; }
static const uint32_t *rgb(void) {
  return c64_palette_find(c64_text(app.project, "palette", NULL))->rgb;
}

static void clamp_selection(void) {
  size_t n_sets = c64_count(app.project, "spriteSets"), n;
  if (SV.set < 0 || (size_t)SV.set >= n_sets) SV.set = n_sets ? (int)n_sets - 1 : 0;
  n = c64_sprite_count(cur_set());
  if (SV.sprite < 0 || (size_t)SV.sprite >= n) SV.sprite = n ? (int)n - 1 : 0;
  if (SV.pen_hires > 1) SV.pen_hires = 1;
  if (SV.cur_x >= mode_w()) SV.cur_x = mode_w() - 1;
  if (SV.cur_y >= SPRITE_HEIGHT) SV.cur_y = SPRITE_HEIGHT - 1;
}

void sprite_view_reset(void) {
  memset(&app.sv, 0, sizeof app.sv);
  SV.pen_hires = 1;
  SV.pen_mc = 2;
  SV.bg = -1;
}

void open_sprite_set(int i) {
  if (!app.project || i < 0 || (size_t)i >= c64_count(app.project, "spriteSets")) return;
  if (i != SV.set) SV.sprite = 0;
  SV.set = i;
  clamp_selection();
  app.page = PAGE_SPRITES;
}

/* The C64 colour a pen draws in (-1: the paper behind). */
static int pen_color(int value) {
  JNode *set = cur_set(), *s = cur_sprite();
  if (value == 0) return SV.bg;
  if (!cur_mc() || value == 2) return (int)c64_int(s, "color", 0) & 15;
  return (int)c64_int(set, value == 1 ? "multicolor1" : "multicolor2", 0) & 15;
}

static const char *pen_name(int value) {
  if (value == 0) return "Background";
  if (!cur_mc() || value == 2) return "Sprite colour";
  return value == 1 ? "Multicolour 1" : "Multicolour 2";
}

/* ---- edits, through undo */

static int edit_begin(int sub) {
  JNode *set = cur_set();
  if (!set) return 0;
  undo_close_group(&app.undo, id_of(set));
  return undo_begin(&app.undo, app.project, "spriteSets", id_of(set),
                    sub ? id_of(cur_sprite()) : NULL);
}

/* Ends an edit started with edit_begin(); returns whether anything changed. */
static int edit_end(int began, const char *group) {
  int r = began ? undo_commit(&app.undo, app.project, group) : 1;
  if (r < 0) set_status("Not enough memory to undo that change.");
  if (r != 0) project_changed();
  return r != 0;
}

static void select_sprite(int i) {
  int n = (int)c64_sprite_count(cur_set());
  if (n == 0) return;
  undo_close_group(&app.undo, id_of(cur_set()));
  SV.sprite = ((i % n) + n) % n;
  clamp_selection();
}

static void transform(int rail) {
  uint8_t *d = c64_sprite_data(cur_sprite());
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
  edit_end(began, NULL);
}

static void choose_pen(int v) {
  *cur_pen() = v;
  if (SV.tool == SP_TOOL_ERASE) SV.tool = SP_TOOL_DRAW;
}

static void cycle_pen(int delta) {
  int n = cur_mc() ? 4 : 2;
  choose_pen(((*cur_pen() + delta) % n + n) % n);
}

/* Recolours a pen: the background behind (not saved), the sprite's colour,
   or the set's MC1 / MC2. */
static void recolour_pen(int pen) {
  char title[64];
  int c, began;
  snprintf(title, sizeof title, "%s", pen_name(pen));
  c = choose_colour(title, rgb(), pen_color(pen), pen == 0 ? "Paper" : NULL);
  if (c < 0) return;
  if (pen == 0) {
    SV.bg = c == COLOUR_NONE ? -1 : c;
    return;
  }
  if (!cur_mc() || pen == 2) {
    began = edit_begin(1);
    c64_sprite_set_color(cur_sprite(), c);
  } else {
    began = edit_begin(0);
    c64_sprite_set_multicolor(cur_set(), pen == 1 ? 1 : 2, c);
  }
  edit_end(began, NULL);
}

static void set_mode(int mc) {
  int began;
  if (mc == cur_mc()) return;
  began = edit_begin(1);
  c64_sprite_set_mode(cur_sprite(), mc);
  edit_end(began, NULL);
  clamp_selection();
}

static void toggle_expand(const char *key) {
  int began = edit_begin(1);
  c64_sprite_toggle(cur_sprite(), key);
  edit_end(began, NULL);
}

static void do_undo(int redo) {
  const char *aid = id_of(cur_set());
  undo_cancel(&app.undo);
  SV.stroking = 0;
  if (redo ? undo_redo(&app.undo, app.project, aid) : undo_undo(&app.undo, app.project, aid)) {
    project_changed();
    clamp_selection();
  } else {
    set_status(redo ? "Nothing to redo." : "Nothing to undo.");
  }
}

/* ---- strokes */

static int paint_cell(int x, int y, void *ctx) {
  uint8_t *d = c64_sprite_data(cur_sprite());
  (void)ctx;
  if (d) bm_set(d, SPRITE_SHAPE, cur_mc(), x, y, SV.stroke_value);
  return 1;
}

static void stroke_start(int value, int x, int y, int by) {
  if (!cur_sprite() || SV.stroking) return;
  if (SV.tool == SP_TOOL_FILL && value != 0) {
    uint8_t *d = c64_sprite_data(cur_sprite());
    int began;
    if (!d) return;
    began = edit_begin(1);
    bm_fill(d, SPRITE_SHAPE, cur_mc(), x, y, value);
    edit_end(began, NULL);
    return;
  }
  edit_begin(1);
  SV.stroking = by;
  SV.stroke_value = value;
  SV.last_x = x;
  SV.last_y = y;
  paint_cell(x, y, NULL);
}

static void stroke_to(int x, int y) {
  if (!SV.stroking || (x == SV.last_x && y == SV.last_y)) return;
  bm_line(SV.last_x, SV.last_y, x, y, paint_cell, NULL);
  SV.last_x = x;
  SV.last_y = y;
}

static void stroke_end(void) {
  char group[32];
  if (!SV.stroking) return;
  SV.stroking = 0;
  snprintf(group, sizeof group, "stroke-%lu", ++SV.stroke_seq);
  if (edit_end(app.undo.pending.active, group)) undo_close_group(&app.undo, id_of(cur_set()));
}

/* The pixel (in the mode's units) at a point on the bottom screen; with
   clamp, a point off the grid gives the nearest. 0 when off the grid. */
static int grid_hit(int px, int py, int clamp, int *x, int *y) {
  int col = (px - GX) / CELL, row = (py - GY) / CELL;
  int inside = px >= GX && px < GX + GW && py >= GY && py < GY + GH;
  if (!inside && !clamp) return 0;
  if (col < 0) col = 0;
  if (col >= SPRITE_WIDTH) col = SPRITE_WIDTH - 1;
  if (row < 0) row = 0;
  if (row >= SPRITE_HEIGHT) row = SPRITE_HEIGHT - 1;
  *x = cur_mc() ? col / 2 : col;
  *y = row;
  return 1;
}

/* ---- set and sprite actions */

static void structural(int (*op)(JNode *set, size_t i), int select_after, const char *refused) {
  int began = edit_begin(0), r = op(cur_set(), (size_t)SV.sprite);
  if (r < 0) {
    undo_cancel(&app.undo);
    if (refused) message(refused);
    return;
  }
  if (r == 0) set_status("Not enough memory.");
  if (edit_end(began, NULL) && select_after >= 0) SV.sprite = select_after;
  clamp_selection();
}

static void add_sprite(void) {
  JNode *set = cur_set(), *s = cur_sprite();
  int began = edit_begin(0);
  if (c64_add_sprite(set, s ? j_get(s, "mode") : NULL) <= 0) {
    set_status("Not enough memory for another sprite.");
  }
  if (edit_end(began, NULL)) SV.sprite = (int)c64_sprite_count(set) - 1;
}

static void move_sprite(int delta) {
  int to = SV.sprite + delta, began;
  if (to < 0 || (size_t)to >= c64_sprite_count(cur_set())) return;
  began = edit_begin(0);
  c64_move_sprite(cur_set(), (size_t)SV.sprite, (size_t)to);
  if (edit_end(began, NULL)) SV.sprite = to;
}

static void remove_sprite(void) {
  int i = SV.sprite, n = (int)c64_sprite_count(cur_set());
  structural(c64_remove_sprite, i + 1 < n ? i : i - 1, "A sprite set keeps at least one sprite.");
}

static void copy_pixels(void) {
  uint8_t *d = c64_sprite_data(cur_sprite());
  if (!d) return;
  memcpy(SV.clip, d, 63);
  SV.clip_mc = cur_mc();
  SV.has_clip = 1;
  set_status("Sprite pixels copied.");
}

static void paste_pixels(void) {
  JNode *mode;
  int began;
  if (!SV.has_clip || !cur_sprite()) {
    set_status("Copy a sprite's pixels first.");
    return;
  }
  mode = j_string(SV.clip_mc ? "multicolor" : "hires");
  began = edit_begin(1);
  if (mode) c64_sprite_paste(cur_sprite(), SV.clip, mode);
  j_free(mode);
  edit_end(began, NULL);
  clamp_selection();
}

static void rename_text(JNode *obj, int sub, const char *hint, int max_chars) {
  char buf[512];
  const char *now = c64_text(obj, "name", NULL);
  int began;
  if (!obj || !prompt(hint, now, buf, sizeof buf, max_chars, 0)) return;
  began = edit_begin(sub);
  c64_set_text(obj, "name", buf);
  edit_end(began, NULL);
}

static void new_set(void) {
  if (!free_limit_ok((int)c64_count(app.project, "spriteSets"), "sprite sets")) return;
  if (c64_add_sprite_set(app.project) <= 0) {
    set_status("Not enough memory for another sprite set.");
    return;
  }
  project_changed();
  open_sprite_set((int)c64_count(app.project, "spriteSets") - 1);
}

static void duplicate_set(void) {
  if (!free_limit_ok((int)c64_count(app.project, "spriteSets"), "sprite sets")) return;
  if (c64_duplicate_asset(app.project, "spriteSets", (size_t)SV.set) <= 0) {
    set_status("Not enough memory to copy this set.");
    return;
  }
  project_changed();
  open_sprite_set(SV.set + 1);
}

static void delete_set(void) {
  char msg[300];
  snprintf(msg, sizeof msg, "Delete the sprite set \"%s\" and its %lu sprites? This can't be undone.",
           c64_text(cur_set(), "name", NULL), (unsigned long)c64_sprite_count(cur_set()));
  if (ask(msg, "Delete|Keep it") != 1) return;
  undo_forget(&app.undo, id_of(cur_set()));
  if (c64_remove_sprite_set(app.project, (size_t)SV.set) <= 0) return;
  project_changed();
  if (c64_count(app.project, "spriteSets") == 0) {
    SV.set = 0;
    app.page = PAGE_PROJECT;
    return;
  }
  if (SV.set > 0) SV.set--;
  SV.sprite = 0;
  clamp_selection();
}

/* Choose one of the project's sprite sets; -1 when none chosen. */
static int choose_set(const char *title, int current) {
  JNode *sets = j_get(app.project, "spriteSets");
  const char **names;
  int n = sets && sets->type == J_ARRAY ? (int)sets->u.arr.n : 0, i, pick;
  if (n == 0) return -1;
  names = malloc((size_t)n * sizeof *names);
  if (!names) return -1;
  for (i = 0; i < n; i++) {
    const char *s = c64_text(sets->u.arr.items[i], "name", NULL);
    names[i] = s[0] ? s : "Untitled";
  }
  pick = choose(title, names, n, current);
  free(names);
  return pick;
}

static void sprite_menu(void) {
  enum {
    M_BACK,
    M_RENAME,
    M_ADD,
    M_DUP,
    M_DELETE,
    M_LEFT,
    M_RIGHT,
    M_COPY,
    M_PASTE,
    M_SET,
    M_NEW_SET,
    M_DUP_SET,
    M_RENAME_SET,
    M_DELETE_SET,
    M_HEX,
    M_SAVE,
    M_SETTINGS
  };
  static const char *const items[] = {
      "Back to the project",  "Rename sprite...",     "Add sprite",       "Duplicate sprite",
      "Delete sprite",        "Move sprite left",     "Move sprite right", "Copy pixels",
      "Paste pixels",         "Choose sprite set...", "New sprite set",   "Duplicate sprite set",
      "Rename sprite set...", "Delete sprite set...", "Data bytes in hex / decimal",
      "Save project",         "Settings"};
  int pick = choose("Sprite Worksheet", items, (int)(sizeof items / sizeof *items), 0);
  switch (pick) {
    case M_BACK: app.page = PAGE_PROJECT; break;
    case M_RENAME: rename_text(cur_sprite(), 1, "Sprite name", 64); break;
    case M_ADD: add_sprite(); break;
    case M_DUP:
      structural(c64_duplicate_sprite, SV.sprite + 1, NULL);
      break;
    case M_DELETE: remove_sprite(); break;
    case M_LEFT: move_sprite(-1); break;
    case M_RIGHT: move_sprite(1); break;
    case M_COPY: copy_pixels(); break;
    case M_PASTE: paste_pixels(); break;
    case M_SET: {
      int s = choose_set("Sprite set", SV.set);
      if (s >= 0) open_sprite_set(s);
      break;
    }
    case M_NEW_SET: new_set(); break;
    case M_DUP_SET: duplicate_set(); break;
    case M_RENAME_SET: rename_text(cur_set(), 0, "Sprite set name", 64); break;
    case M_DELETE_SET: delete_set(); break;
    case M_HEX: SV.hex = !SV.hex; break;
    case M_SAVE: project_save_now(); break;
    case M_SETTINGS: settings_dialog(); break;
  }
}

/* ---- the top screen */

static void draw_data(float x0, float y0) {
  const uint8_t *d = c64_sprite_data(cur_sprite());
  int r;
  if (!d) return;
  for (r = 0; r < SPRITE_HEIGHT; r++) {
    char line[40];
    float x = x0 + (r < 11 ? 0 : 184), y = y0 + (r % 11) * 12.5f;
    if (SV.hex) snprintf(line, sizeof line, "%2d   $%02X  $%02X  $%02X", r + 1, d[r * 3], d[r * 3 + 1], d[r * 3 + 2]);
    else snprintf(line, sizeof line, "%2d   %3d  %3d  %3d", r + 1, d[r * 3], d[r * 3 + 1], d[r * 3 + 2]);
    ui_text(x, y, TS_SMALL, UI_TEXT, UI_LEFT, 0, line);
  }
}

void sprite_page_draw_top(void) {
  JNode *set = cur_set(), *s = cur_sprite();
  const uint32_t *pal = rgb();
  char t[200];
  float y;
  int n = (int)c64_sprite_count(set), i, first;
  u32 screen = SV.bg >= 0 ? ui_rgb(pal[SV.bg]) : ui_rgb(C64_SCREEN);
  ui_sheet(TOP_W);
  snprintf(t, sizeof t, "Sprite %d of %d", SV.sprite + 1, n);
  ui_text(TOP_W - 16, 18, TS_SMALL, UI_MUTED, UI_RIGHT, 0, t);
  y = ui_title(16, 12, TOP_W - 130, c64_text(set, "name", NULL));
  if (!s) return;
  {
    int mc = cur_mc();
    const char *name = c64_text(s, "name", NULL);
    if (mc) {
      snprintf(t, sizeof t, "%s  -  multicolour, %s, MC1 %s, MC2 %s%s%s", name,
               c64_color_names[pen_color(2)], c64_color_names[pen_color(1)],
               c64_color_names[pen_color(3)], c64_flag(s, "expandX") ? ", X2" : "",
               c64_flag(s, "expandY") ? ", Y2" : "");
    } else {
      snprintf(t, sizeof t, "%s  -  hires, %s%s%s", name, c64_color_names[pen_color(1)],
               c64_flag(s, "expandX") ? ", X2" : "", c64_flag(s, "expandY") ? ", Y2" : "");
    }
    ui_text(16, y - 2, TS_SMALL, UI_TEXT, UI_LEFT, TOP_W - 32, t);
  }
  y += 16;

  if (SV.data_view) {
    ui_text(16, y, TS_SMALL, UI_MUTED, UI_LEFT, 0, SV.hex ? "Data bytes (hex), 3 per row" : "Data bytes, 3 per row");
    draw_data(16, y + 18);
  } else {
    /* the preview: the sprite (its base, with the overlay) on a C64 screen */
    const float bw = 156, bh = 132, bx = 16, by = y;
    long base = c64_overlay_base(set, (size_t)SV.sprite);
    JNode *show = c64_sprite_at(set, base >= 0 ? (size_t)base : (size_t)SV.sprite);
    float sx = 3 * (c64_flag(show, "expandX") ? 2 : 1), sy = 3 * (c64_flag(show, "expandY") ? 2 : 1);
    if (sy * SPRITE_HEIGHT > bh - 6) sy = 3;
    ui_rect_rgb(bx, by, bw, bh, ui_rgb(C64_BORDER));
    ui_rect_rgb(bx + 4, by + 4, bw - 8, bh - 8, screen);
    tex_sprite(tex_get(TEX_PREVIEW), set, show, 1, pal);
    tex_draw(tex_get(TEX_PREVIEW), bx + (bw - sx * SPRITE_WIDTH) / 2, by + (bh - sy * SPRITE_HEIGHT) / 2, sx, sy);

    /* the set's sprites, the selected one's row in view */
    first = (SV.sprite / THUMBS_COLS - 1) * THUMBS_COLS;
    if (first > ((n - 1) / THUMBS_COLS - (THUMBS_ROWS - 1)) * THUMBS_COLS) {
      first = ((n - 1) / THUMBS_COLS - (THUMBS_ROWS - 1)) * THUMBS_COLS;
    }
    if (first < 0) first = 0;
    for (i = 0; i < THUMBS_COLS * THUMBS_ROWS && first + i < n; i++) {
      int k = first + i;
      float tx = 184 + (i % THUMBS_COLS) * THUMB_W, ty = y + (i / THUMBS_COLS) * THUMB_H;
      PicTex *pt = tex_get(TEX_THUMB + i);
      ui_rect_rgb(tx, ty, 48, 42, screen);
      tex_sprite(pt, set, c64_sprite_at(set, (size_t)k), 1, pal);
      tex_draw(pt, tx, ty, 2, 2);
      if (k == SV.sprite) {
        ui_frame(tx - 2, ty - 2, 52, 46, UI_PRIMARY);
        ui_frame(tx - 1, ty - 1, 50, 44, UI_PRIMARY);
      }
    }
  }
  if (app.status[0]) ui_text(16, SCREEN_H - 44, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, app.status);
  ui_hints("A draw  B erase  L/R pen  X undo  Y redo  ZL/ZR sprite  Select data  Start menu");
}

/* ---- the bottom screen */

static void draw_icon(const char *const icon[7], float x, float y, UiColour c) {
  int r, k;
  for (r = 0; r < 7; r++) {
    for (k = 0; k < 7; k++) {
      if (icon[r][k] == '#') ui_rect(x + k * 2, y + r * 2, 2, 2, c);
    }
  }
}

/* What was tapped, acted on after the frame is drawn (dialogs draw frames
   of their own). */
enum { A_NONE, A_RAIL, A_HIRES, A_MC, A_PEN, A_X2, A_Y2, A_UNDO, A_REDO, A_PREV, A_NEXT, A_MENU };

static void draw_bottom(int *act, int *arg) {
  JNode *s = cur_sprite();
  const uint32_t *pal = rgb();
  int mc = cur_mc(), i, n_pens = mc ? 4 : 2;
  char t[32];

  ui_sheet(BOTTOM_W);

  /* the rail */
  for (i = 0; i < RAIL_COUNT; i++) {
    float y = GY + i * RAIL_H;
    int on = i <= RAIL_FILL && SV.tool == i;
    if (tools[i].gap_before) ui_hline(RAIL_X + 2, RAIL_X + RAIL_W - 2, y - 1, UI_RULE_SOFT);
    if (on) ui_rect(RAIL_X, y, RAIL_W, RAIL_H - 1, UI_PRIMARY);
    draw_icon(tools[i].icon, RAIL_X + (RAIL_W - 14) / 2, y + 1, on ? UI_ON_PRIMARY : UI_TEXT);
    if (ui_tap(RAIL_X, y, RAIL_W, RAIL_H)) {
      *act = A_RAIL;
      *arg = i;
    }
  }

  /* the grid: paper or the chosen background, the sprite, the lines */
  if (SV.bg >= 0) ui_rect_rgb(GX, GY, GW, GH, ui_rgb(pal[SV.bg]));
  else ui_rect(GX, GY, GW, GH, UI_PAPER);
  tex_sprite(tex_get(TEX_GRID), cur_set(), s, 0, pal);
  tex_draw(tex_get(TEX_GRID), GX, GY, CELL, CELL);
  for (i = 0; i <= SPRITE_WIDTH; i += mc ? 2 : 1) {
    ui_rect(GX + i * CELL, GY, 1, GH, i % 8 == 0 ? UI_RULE : UI_RULE_SOFT);
  }
  for (i = 0; i <= SPRITE_HEIGHT; i++) {
    ui_rect(GX, GY + i * CELL, GW + 1, 1, i % 7 == 0 ? UI_RULE : UI_RULE_SOFT);
  }
  if (SV.cursor_shown) {
    float w = (mc ? 2 : 1) * CELL, x = GX + SV.cur_x * w, y = GY + SV.cur_y * CELL;
    ui_frame(x - 1, y - 1, w + 3, CELL + 3, UI_PRIMARY);
    ui_frame(x, y, w + 1, CELL + 1, UI_ON_PRIMARY);
  }

  /* mode */
  if (ui_button(COL_X, GY, COL_W / 2 - 1, 20, "Hi", !mc)) *act = A_HIRES;
  if (ui_button(COL_X + COL_W / 2 + 1, GY, COL_W / 2 - 1, 20, "MC", mc)) *act = A_MC;

  /* pens, as swatches (the background's is paper when none is chosen) */
  for (i = 0; i < n_pens; i++) {
    float y = GY + 28 + i * 32, h = 28;
    int c = pen_color(i);
    if (c >= 0) ui_rect_rgb(COL_X, y, COL_W, h, ui_rgb(pal[c]));
    else ui_rect(COL_X, y, COL_W, h, UI_PAPER);
    ui_frame(COL_X, y, COL_W, h, UI_RULE);
    if (i == *cur_pen()) {
      ui_frame(COL_X - 2, y - 2, COL_W + 4, h + 4, UI_PRIMARY);
      ui_frame(COL_X - 3, y - 3, COL_W + 6, h + 6, UI_PRIMARY);
    }
    if (ui_tap(COL_X, y, COL_W, h)) {
      *act = A_PEN;
      *arg = i;
    }
  }

  /* expand */
  if (ui_button(COL_X, GY + GH - 20, COL_W / 2 - 1, 20, "X2", c64_flag(s, "expandX"))) *act = A_X2;
  if (ui_button(COL_X + COL_W / 2 + 1, GY + GH - 20, COL_W / 2 - 1, 20, "Y2", c64_flag(s, "expandY"))) {
    *act = A_Y2;
  }

  /* the bar */
  if (ui_button(6, BAR_Y, 50, BAR_H, "Undo", 0)) *act = A_UNDO;
  if (ui_button(60, BAR_Y, 50, BAR_H, "Redo", 0)) *act = A_REDO;
  if (ui_button(118, BAR_Y, 30, BAR_H, "<", 0)) *act = A_PREV;
  snprintf(t, sizeof t, "%d / %d", SV.sprite + 1, (int)c64_sprite_count(cur_set()));
  ui_text(118 + 30 + 38, BAR_Y + (BAR_H - LINE_H(TS_BODY)) / 2, TS_BODY, UI_TEXT, UI_CENTRE, 72, t);
  if (ui_button(224, BAR_Y, 30, BAR_H, ">", 0)) *act = A_NEXT;
  if (ui_button(260, BAR_Y, BOTTOM_W - 6 - 260, BAR_H, "Menu", 0)) *act = A_MENU;
}

/* ---- each frame */

/* The cursor moved by (dx, dy): a stroke by button follows it. */
static void move_cursor(int dx, int dy) {
  SV.cursor_shown = 1;
  SV.cur_x += dx;
  SV.cur_y += dy;
  if (SV.cur_x < 0) SV.cur_x = 0;
  if (SV.cur_x >= mode_w()) SV.cur_x = mode_w() - 1;
  if (SV.cur_y < 0) SV.cur_y = 0;
  if (SV.cur_y >= SPRITE_HEIGHT) SV.cur_y = SPRITE_HEIGHT - 1;
  if (SV.stroking >= 2) stroke_to(SV.cur_x, SV.cur_y);
}

static void buttons(void) {
  u32 down = ui_in.down, rep = ui_in.repeat;
  circlePosition cp;
  if (rep & KEY_DLEFT) move_cursor(-1, 0);
  if (rep & KEY_DRIGHT) move_cursor(1, 0);
  if (rep & KEY_DUP) move_cursor(0, -1);
  if (rep & KEY_DDOWN) move_cursor(0, 1);
  /* the circle pad: a step at a time, quicker the further it's pushed */
  hidCircleRead(&cp);
  if (abs(cp.dx) > 40 || abs(cp.dy) > 40) {
    if (SV.pad_wait > 0) {
      SV.pad_wait--;
    } else {
      int far = abs(cp.dx) > 120 || abs(cp.dy) > 120;
      move_cursor(cp.dx > 40 ? 1 : cp.dx < -40 ? -1 : 0, cp.dy > 40 ? -1 : cp.dy < -40 ? 1 : 0);
      SV.pad_wait = far ? 3 : 8;
    }
  } else {
    SV.pad_wait = 0;
  }
  if (down & KEY_A && !SV.stroking) {
    SV.cursor_shown = 1;
    stroke_start(SV.tool == SP_TOOL_ERASE ? 0 : *cur_pen(), SV.cur_x, SV.cur_y, 2);
  }
  if (down & KEY_B && !SV.stroking) {
    SV.cursor_shown = 1;
    stroke_start(0, SV.cur_x, SV.cur_y, 3);
  }
  if ((SV.stroking == 2 && !(ui_in.held & KEY_A)) || (SV.stroking == 3 && !(ui_in.held & KEY_B))) {
    stroke_end();
  }
  if (SV.stroking) return; /* nothing else mid-stroke */
  if (down & KEY_L) cycle_pen(-1);
  if (down & KEY_R) cycle_pen(1);
  if (down & KEY_X) do_undo(0);
  if (down & KEY_Y) do_undo(1);
  if (down & KEY_ZL) select_sprite(SV.sprite - 1);
  if (down & KEY_ZR) select_sprite(SV.sprite + 1);
  if (down & KEY_SELECT) SV.data_view = !SV.data_view;
}

void sprite_page_frame(void) {
  int act = A_NONE, arg = 0, x, y;
  clamp_selection();
  if (!cur_sprite()) {
    app.page = PAGE_PROJECT;
    return;
  }
  if (ui_in.down & KEY_START && !SV.stroking) {
    sprite_menu();
    return;
  }
  /* the stylus on the grid draws; elsewhere it taps */
  if (ui_in.down & KEY_TOUCH && !SV.stroking && grid_hit(ui_in.tx, ui_in.ty, 0, &x, &y)) {
    SV.cursor_shown = 0;
    stroke_start(SV.tool == SP_TOOL_ERASE ? 0 : *cur_pen(), x, y, 1);
  } else if (SV.stroking == 1) {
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
  sprite_page_draw_top();
  ui_bottom();
  draw_bottom(&act, &arg);
  ui_end();

  if (SV.stroking) return;
  switch (act) {
    case A_RAIL:
      if (arg <= RAIL_FILL) SV.tool = arg;
      else transform(arg);
      break;
    case A_HIRES: set_mode(0); break;
    case A_MC: set_mode(1); break;
    case A_PEN:
      if (arg == *cur_pen()) recolour_pen(arg);
      else choose_pen(arg);
      break;
    case A_X2: toggle_expand("expandX"); break;
    case A_Y2: toggle_expand("expandY"); break;
    case A_UNDO: do_undo(0); break;
    case A_REDO: do_undo(1); break;
    case A_PREV: select_sprite(SV.sprite - 1); break;
    case A_NEXT: select_sprite(SV.sprite + 1); break;
    case A_MENU: sprite_menu(); break;
  }
}
