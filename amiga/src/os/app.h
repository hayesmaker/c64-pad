/* The AmigaOS side of C64-Pad: shared state and functions. */
#ifndef C64PAD_APP_H
#define C64PAD_APP_H

#include <exec/types.h>
#include <intuition/intuition.h>

#include "core/json.h"
#include "core/palette.h"
#include "core/prefs.h"
#include "core/summary.h"
#include "core/undo.h"

#define APP_NAME "C64-Pad"
/* APP_VERSION ("1.0.0-rc.1", from package.json), APP_VER ("1.0", for the
   $VER string), APP_DATE and APP_EDITION ("Free" or "Pro"): written by the
   Makefile into build/amiga/gen/version.h. */
#include "version.h"

/* Pro features. In the Free edition they stay in the menus and lists,
   marked "· Pro", and using one says it comes with Pro (pro_gate). */
#if EDITION_PRO
#define PRO_LABEL(s) s
#else
#define PRO_LABEL(s) s " \267 Pro"
#endif
/* 1 in Pro; in Free, says `feature` comes with Pro and returns 0. */
int pro_gate(const char *feature);
/* Free holds FREE_LIMIT projects (in the projects drawer), and FREE_LIMIT
   sprite sets, charsets and screens in each; opening and editing never stop
   at it, only adding more. 1 if one more fits beside `count` (always in
   Pro); else says so and returns 0. `what` is plural: "sprite sets". */
#define FREE_LIMIT 5
int free_limit_ok(int count, const char *what);
/* .c64pad files in the projects drawer (files.c). */
int projects_count(void);

/* Settings > Show thumbnails, the automatic choice worked out for this
   screen (screen.c). */
int thumbnails_on(void);
/* Project > Palette ticks the project's palette (screen.c). */
void palette_menu_update(void);
/* Project > Name..., Notes... and Palette (pages.c): on low res screens the
   project page leaves these fields out. */
void project_edit_name(void);
void project_edit_notes(void);
void project_choose_palette(int index);

/* Worksheet colours from docs/DESIGN.md (light theme), pens 0-10. */
enum {
  PEN_DESK,
  PEN_TEXT,
  PEN_PAPER,
  PEN_PRIMARY,
  PEN_MUTED,
  PEN_RULE,
  PEN_RULE_SOFT,
  PEN_GRID_MINOR,
  PEN_TAB,
  PEN_TAB_INACTIVE,
  PEN_ACCENT,
  UI_PEN_COUNT
};
/* Tracing paper: greys in the free pens 11-15, dark to light. */
#define TRACE_LEVELS 5
#define PEN_TRACE(n) (11 + (n))
/* The 16 C64 colours: pens 16-31 of the 32-colour screen. */
#define PEN_C64(n) (16 + (n))
#define SCREEN_DEPTH 5

#define PATH_MAX_LEN 256
/* FFS/OFS names are at most 30 characters, and longer ones may be cut
   short without an error. A project's own name stays short enough that
   "<name>.c64pad.info", its icon, fits too (and "<name>.c64pad.tmp",
   written while saving). */
#define FFS_NAME_MAX 30
#define FILE_BASE_MAX 18

typedef enum PageId { PAGE_LIST, PAGE_PROJECT, PAGE_SPRITES, PAGE_CHARS, PAGE_MAP } PageId;

/* A row on the projects page. Texts are Latin-1, ready to draw. */
typedef struct Entry {
  char path[PATH_MAX_LEN];
  ProjectSummary sum; /* name, program, dates and asset counts, Latin-1 */
  char error[120];    /* non-empty: the file could not be opened */
  long size;          /* bytes, for the scan's progress */
} Entry;

typedef struct Hit {
  WORD x0, y0, x1, y1;
  int id;
} Hit;

#define MAX_HITS 160

enum {
  /* clickable areas */
  HIT_NEW = 1,
  HIT_OPEN,
  HIT_SAVE_AS,
  HIT_TAB_PROJECTS,
  HIT_TAB_PROJECT,
  HIT_TAB_SPRITES,
  HIT_TAB_CHARS,
  HIT_TAB_SCREEN,
  HIT_LIST_UP,
  HIT_LIST_DOWN,
  HIT_ROW = 100,     /* + row index on screen */
  HIT_SPRITES = 200, /* + row in the column, or ASSET_BACK / ASSET_MORE */
  HIT_CHARSETS = 300,
  HIT_MAPS = 400,
  HIT_SHEET = 500 /* 500-999: the worksheet pages' own */
};
#define ASSET_BACK 98 /* a column's "previous" and "more" rows */
#define ASSET_MORE 99

/* What the Sprite Worksheet is showing (the app keeps these per session). */
typedef struct SpriteView {
  int set, sprite;          /* indices in the project / set */
  int tool;                 /* SP_TOOL_* */
  int pen_hires, pen_mc;    /* the pen chosen in each mode */
  int bg;                   /* behind transparent pixels: -1 paper, else C64 */
  int hex;                  /* data bytes in hex */
  int no_minor;             /* no fine lines between pixels (G) */
  int strip_top;            /* first sprite shown in the strip */
  int anim, playing;        /* animation index (-1 none) and preview */
  int anim_step, anim_frames;
  /* editing the animation: the panel replaces the grid */
  int anim_edit, frame_sel, frames_top, play_pos;
  int details; /* narrow screens: pens and colours in place of the grid */
  /* a stroke in progress */
  int stroking, stroke_value, last_x, last_y;
  unsigned long stroke_seq;
  /* "Copy pixels" */
  int has_clip, clip_mc;
  unsigned char clip[63];
} SpriteView;

/* What the Character Worksheet is showing. */
typedef struct CharView {
  int cs, sel;           /* charset index, selected char */
  int tool;              /* SP_TOOL_* */
  int pen_hires, pen_mc; /* the pen chosen for each pixel mode */
  int ecm_target;        /* ECM background 0-3 the palette recolours, or -1 */
  int hex, no_minor;
  int sheet_top;         /* first sheet row shown (bitmap tiles past 256) */
  int swapping;          /* the next pick swaps with the selected char */
  int sheet_view;        /* narrow screens: the sheet, not the editor */
  int stroking, stroke_value, last_x, last_y;
  unsigned long stroke_seq;
  int has_clip, clip_color, clip_attribute;
  unsigned char clip[8];
} CharView;

/* What the Screen Worksheet is showing. */
typedef struct MapView {
  int map;             /* index in the project */
  int tool;            /* paint, erase, fill, pick, select, hand */
  int brush;           /* the screen code painted */
  int zoom;            /* screen rows per C64 pixel, 1-4 (0: not chosen yet) */
  int grid;            /* a line between cells */
  int vx, vy;          /* the top-left cell shown */
  int sheet_top;       /* first sheet row shown */
  int chars_view;      /* narrow screens: the sheet, not the map */
  int has_sel, sel_x, sel_y, sel_w, sel_h, anchor_x, anchor_y;
  int stroking, stroke_value, last_x, last_y;
  int dragging; /* 1 a selection, 2/3 a scroll bar knob, 4 the hand, 5 the navigator */
  int drag_from, drag_from_y, drag_first, drag_first_y;
  int hover_x, hover_y;
  /* a block brush from a selection (NULL: the single code in brush) */
  unsigned short *blk;
  int blk_w, blk_h;
  int tile_x, tile_y; /* where the last block stamp of a stroke went */
  int cc_slot, cc_color; /* the Colour tool: slot 1-3, colour (-1: the char's own) */
  int rulers;            /* column and row numbers around the map */
  int nav;               /* the navigator in place of the map */
} MapView;

typedef struct App {
  Prefs prefs;

  struct Screen *scr;
  struct Window *win;
  APTR vi;
  struct Menu *menus;
  struct Gadget *glist;
  struct Gadget *g_name, *g_program, *g_date, *g_palette;
  WORD gadgets_bottom; /* below the project page's gadgets */

  PageId page;
  Hit hits[MAX_HITS];
  int n_hits;

  /* projects page */
  Entry *entries;
  int n_entries;
  int list_top, list_sel, list_rows;
  ULONG click_secs, click_micros;
  int click_row;

  /* open project */
  JNode *project;
  char project_path[PATH_MAX_LEN];
  int in_drawer;   /* the file lives in the projects drawer */
  int dirty;       /* edited since the last save */
  int idle_ticks;  /* INTUITICKS since the last edit */
  char status[128];

  const C64Palette *pal;
  int quit;

  /* Square cells on any screen: a pixel is aspect_x100/100 times as tall
     as it is wide (200 on PAL hires, 100 on lores or interlaced hires). */
  int aspect_x100;
  int tall; /* 400+ lines: everything at twice the height */

  Undo undo;
  SpriteView sv;
  CharView cv;
  MapView mv;
  int rmb_trapped; /* the right button erases while over a grid */
  /* the project page's asset columns: first item shown (sprites, chars, maps) */
  int asset_first[3];
} App;

extern App app;

/* screen.c */
int screen_open(void);
void screen_close(void);
int screen_reopen(void); /* after a screen mode change */
void screen_set_palette(const C64Palette *pal);
void menus_update(void);
void message(const char *text);
int ask(const char *text, const char *buttons); /* EasyRequest */

/* draw.c */
void draw_text(WORD x, WORD y, ULONG pen, const char *latin1);
/* Draws as much of the text as fits in max_w pixels; returns its width. */
WORD draw_text_fit(WORD x, WORD y, WORD max_w, ULONG pen, const char *latin1);
WORD text_width(const char *latin1);
void draw_text_right(WORD x1, WORD y, ULONG pen, const char *latin1);
void draw_frame(WORD x0, WORD y0, WORD x1, WORD y1, ULONG pen);
void draw_fill(WORD x0, WORD y0, WORD x1, WORD y1, ULONG pen);
void draw_hline(WORD x0, WORD x1, WORD y, ULONG pen);
/* The desk, sheet and edge tabs; returns the sheet's inner area. */
void draw_sheet(WORD *ix0, WORD *iy0, WORD *ix1, WORD *iy1);
/* The area inside the sheet, as draw_sheet gives it, without drawing. */
void sheet_area(WORD *ix0, WORD *iy0, WORD *ix1, WORD *iy1);
/* An uppercase title with the worksheet's double rule; returns y below. */
WORD draw_title(WORD x0, WORD x1, WORD y, const char *latin1);
void draw_stipple(WORD x0, WORD y0, WORD x1, WORD y1, ULONG pen_a, ULONG pen_b);
WORD draw_button(WORD x1, WORD y, const char *label, int primary, int id);
void add_hit(WORD x0, WORD y0, WORD x1, WORD y1, int id);
int hit_at(WORD x, WORD y);
/* Forgets the clickable areas with ids lo..hi (a part being redrawn). */
void remove_hits(int lo, int hi);
WORD line_height(void);

/* files.c */
char *file_read(const char *path, size_t *len); /* malloc'd, NUL-terminated */
char *file_read_progress(const char *path, size_t *len, void (*progress)(size_t, size_t));
/* Writes via path.tmp and a rename, so a crash never leaves half a file. */
int file_write_safely(const char *path, const char *data, size_t len,
                      const char *replaces);
int file_exists(const char *path);
int Stricmp_like(const char *a, const char *b); /* ASCII case-insensitive */
int same_drawer(const char *a, const char *b);
void path_join(char *out, const char *dir, const char *file);
void prefs_load(void);
void prefs_save(void);
int projects_dir_ensure(void);
void iso_now(char out[25]);
ULONG random_seed(void);
/* progress(i, n, path, permille): reading project i of n, and how far
   through all of them (by bytes); NULL for none. */
void projects_scan(void (*progress)(int i, int n, const char *path, ULONG permille));
void entries_free(void);

/* pages.c */
/* The sheet, its edge tabs and the area inside, for the worksheet pages. */
void page_frame(WORD *x0, WORD *y0, WORD *x1, WORD *y1, WORD *status_y);
void set_status(const char *text);
void draw_status(void);
void mark_dirty(void); /* an edit: autosave soon */
void open_sprite_set(int index);
void open_charset(int index);
void open_map(int index);

/* export_ui.c */
int export_dialog(void);    /* Project > Export...: what the worksheet shows */
void import_file(int koala); /* Project > Import CharPad project / Koala picture */
void page_show(PageId page);
void page_draw(void);
void page_leave(void);
void page_click(WORD x, WORD y, ULONG secs, ULONG micros);
void page_key(UWORD rawkey, UWORD qualifier);
void page_gadget(struct Gadget *g, UWORD code);
void page_tick(void);
/* Mouse buttons (IECODE_*) and moves, for drawing on grids. */
void page_button(UWORD code, WORD x, WORD y, ULONG secs, ULONG micros);
void page_move(WORD x, WORD y);
void project_new(void);
void project_open_path(const char *path);
void project_open_requester(void);
void project_save_as(void);
void project_close(void);
int project_save_now(void);
/* Saves or asks before the project closes; 0: keep it open. */
int project_flush(void);
void choose_projects_dir(void);
void show_projects(void); /* flush, rescan the drawer, show the list */

/* sprite_page.c */
void sprite_page_show(void);
void sprite_page_draw(void);
void sprite_page_leave(void);
void sprite_page_button(UWORD code, WORD x, WORD y);
void sprite_page_move(WORD x, WORD y);
void sprite_page_key(UWORD raw, UWORD qual);
void sprite_page_vanilla(UWORD ch, UWORD qual);
void sprite_page_gadget(struct Gadget *g, UWORD code);
void sprite_page_tick(void);
void sprite_page_menu(int id);
/* The CD32 pad (os/pad.c): the page's grid, and the shoulders' pen. */
struct PadGrid;
int sprite_page_pad_grid(struct PadGrid *g);
void sprite_page_pad_pen(int dir);
void sprite_menus_update(void);
void sprite_view_reset(void); /* a project was opened or closed */
int sprite_page_escape(void); /* 1: Esc was used (animation editing ended) */

/* char_page.c */
void char_page_show(void);
/* The next draw scrolls the char sheet to the selected char. */
void char_page_reveal_selection(void);
void char_page_draw(void);
void char_page_leave(void);
void char_page_button(UWORD code, WORD x, WORD y);
void char_page_move(WORD x, WORD y);
void char_page_key(UWORD raw, UWORD qual);
void char_page_vanilla(UWORD ch, UWORD qual);
int char_page_escape(void); /* 1: Esc was used (a swap cancelled) */
void char_page_tick(void);
void char_page_menu(int id);
int char_page_pad_grid(struct PadGrid *g);
void char_page_pad_pen(int dir);
void char_menus_update(void);
void char_view_reset(void);
void char_new_charset(void); /* Charset > New charset..., from any page */

/* splash.c: shown while starting, until the projects list is ready */
void splash_begin(void);
void splash_status(const char *latin1);
void splash_progress(ULONG permille);
void splash_wait(void); /* until a click or key (for now) */
void splash_end(void);
int splash_active(void);

/* map_page.c */
void map_page_show(void);
/* The screen in view as the app's Koala export takes it (runStart). */
void map_view_start(long *x, long *y);
void map_page_draw(void);
void map_page_leave(void);
void map_page_button(UWORD code, WORD x, WORD y);
void map_page_move(WORD x, WORD y);
void map_page_key(UWORD raw, UWORD qual);
void map_page_vanilla(UWORD ch, UWORD qual);
int map_page_escape(void); /* 1: Esc was used (the selection dropped) */
void map_page_tick(void);
void map_page_menu(int id);
int map_page_pad_grid(struct PadGrid *g);
void map_page_pad_pen(int dir);
/* At the view's edge: scroll a cell that way (0 when it can't). */
int map_page_pad_scroll(int dx, int dy);
void map_menus_update(void);
void map_view_reset(void);
void map_new_map(void); /* Map > New map..., from the project page too */

#endif
