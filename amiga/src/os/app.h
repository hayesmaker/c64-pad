/* The AmigaOS side of C64-Pad: shared state and functions. */
#ifndef C64PAD_APP_H
#define C64PAD_APP_H

#include <exec/types.h>
#include <intuition/intuition.h>

#include "core/json.h"
#include "core/palette.h"
#include "core/prefs.h"
#include "core/summary.h"

#define APP_NAME "C64-Pad"
#define APP_VERSION "0.1.0"
#define APP_DATE "12.12.2026"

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
/* The 16 C64 colours: pens 16-31 of the 32-colour screen. */
#define PEN_C64(n) (16 + (n))
#define SCREEN_DEPTH 5

#define PATH_MAX_LEN 256
/* FFS/OFS names are at most 30 characters, and longer ones may be cut
   short without an error. A project's own name stays short enough that
   "<name>.c64pad.tmp", written while saving, fits too. */
#define FFS_NAME_MAX 30
#define FILE_BASE_MAX 19

typedef enum PageId { PAGE_LIST, PAGE_PROJECT } PageId;

/* A row on the projects page. Texts are Latin-1, ready to draw. */
typedef struct Entry {
  char path[PATH_MAX_LEN];
  ProjectSummary sum; /* name, program, dates and asset counts, Latin-1 */
  char error[120];    /* non-empty: the file could not be opened */
} Entry;

typedef struct Hit {
  WORD x0, y0, x1, y1;
  int id;
} Hit;

#define MAX_HITS 48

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
  HIT_SPRITES = 200, /* + asset index */
  HIT_CHARSETS = 300,
  HIT_MAPS = 400
};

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
/* An uppercase title with the worksheet's double rule; returns y below. */
WORD draw_title(WORD x0, WORD x1, WORD y, const char *latin1);
WORD draw_button(WORD x1, WORD y, const char *label, int primary, int id);
void add_hit(WORD x0, WORD y0, WORD x1, WORD y1, int id);
int hit_at(WORD x, WORD y);
WORD line_height(void);

/* files.c */
char *file_read(const char *path, size_t *len); /* malloc'd, NUL-terminated */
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
void projects_scan(void);
void entries_free(void);

/* pages.c */
void page_show(PageId page);
void page_draw(void);
void page_leave(void);
void page_click(WORD x, WORD y, ULONG secs, ULONG micros);
void page_key(UWORD rawkey, UWORD qualifier);
void page_gadget(struct Gadget *g, UWORD code);
void page_tick(void);
void project_new(void);
void project_open_path(const char *path);
void project_open_requester(void);
void project_save_as(void);
void project_close(void);
int project_save_now(void);
void choose_projects_dir(void);
void show_projects(void); /* flush, rescan the drawer, show the list */

#endif
