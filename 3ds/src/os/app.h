/* The 3DS side of C64-Pad: shared state and functions. */
#ifndef C64PAD_APP_H
#define C64PAD_APP_H

#include <3ds.h>
#include <stddef.h>

#include "core/json.h"
#include "core/prefs.h"
#include "core/summary.h"
#include "core/undo.h"

#define APP_NAME "C64-Pad"
/* APP_VERSION, APP_EDITION ("Free" or "Pro") and EDITION_PRO: written by
   the Makefile into build/3ds/gen/version.h. */
#include "version.h"

/* Where everything lives on the SD card. */
#define APP_DIR "sdmc:/3ds/C64-Pad"
#define PREFS_FILE APP_DIR "/C64-Pad.prefs"

#define PATH_MAX_LEN 512
/* A project's file name (before ".c64pad") is cut to this many bytes. */
#define FILE_BASE_MAX 64

/* Free holds FREE_LIMIT projects (the .c64pad files in the projects
   folder), and FREE_LIMIT sprite sets, charsets and screens in each;
   opening and editing never stop at it, only adding more. */
#define FREE_LIMIT 5
/* 1 if one more fits beside count (always in Pro); else says so, 0. `what`
   is plural: "projects". */
int free_limit_ok(int count, const char *what);
/* 1 in Pro; in Free, says `feature` comes with Pro and returns 0. */
int pro_gate(const char *feature);
/* A Pro feature's menu text: marked "(Pro)" in Free. */
#if EDITION_PRO
#define PRO_LABEL(s) s
#else
#define PRO_LABEL(s) s " (Pro)"
#endif

typedef enum PageId { PAGE_LIST, PAGE_PROJECT, PAGE_SPRITES, PAGE_CHARS, PAGE_MAP } PageId;

/* A row on the projects page. Texts are UTF-8. */
typedef struct Entry {
  char path[PATH_MAX_LEN];
  ProjectSummary sum; /* name, program, dates and counts (Latin-1 from the core) */
  char name[200];     /* sum.name as UTF-8, or the file name */
  char program[160];
  char error[160];    /* non-empty: the file could not be opened */
  long size;
} Entry;

/* What the Sprite Worksheet is showing (kept while the project is open). */
typedef struct SpriteView {
  int set, sprite;       /* indices in the project / set */
  int tool;              /* SP_TOOL_* */
  int pen_hires, pen_mc; /* the pen chosen in each mode (bit values) */
  int bg;                /* behind transparent pixels: -1 paper, else C64 */
  int cur_x, cur_y;      /* the button cursor, in the mode's pixels */
  int cursor_shown;      /* the d-pad or circle pad moved it */
  int pad_wait;          /* frames until the circle pad moves it again */
  int stroking;          /* 1 by touch, 2 by A, 3 by B */
  int stroke_value, last_x, last_y;
  unsigned long stroke_seq;
  int data_view;         /* the top screen shows the data bytes (Select) */
  int hex;               /* data bytes in hex */
  int anim, playing;     /* the chosen animation (-1 none), playing in the preview */
  int anim_step;         /* steps played since it started */
  int anim_ticks;        /* sixths of a PAL frame towards the next step */
  int anim_edit;         /* the animation panel replaces the grid */
  int frame_sel, frames_top; /* the panel's selected frame, first row shown */
  int has_clip, clip_mc; /* Copy pixels */
  unsigned char clip[63];
} SpriteView;

/* What the Character Worksheet is showing. */
typedef struct CharView {
  int cs, sel;           /* charset index, selected char */
  int tool;              /* CH_TOOL_* */
  int pen_hires, pen_mc; /* the pen chosen for 2- and 4-colour chars (bit values) */
  int ecm_target;        /* ECM background 0-3 shown and recoloured, or -1 */
  int cur_x, cur_y, cursor_shown, pad_wait;
  int stroking, stroke_value, last_x, last_y;
  unsigned long stroke_seq;
  int hex;               /* data bytes in hex */
  int has_clip, clip_color, clip_attribute;
  unsigned char clip[8];
} CharView;

/* What the Screen Worksheet is showing. */
typedef struct MapView {
  int map;             /* index in the project */
  int tool;            /* MT_* */
  int brush;           /* the screen code painted */
  int zoom;            /* screen pixels per C64 pixel, 1-4 */
  int grid;            /* lines between cells (zoomed in) */
  int vx, vy;          /* the top-left cell shown */
  int cur_x, cur_y, cursor_shown, pad_wait;
  int has_sel, sel_x, sel_y, sel_w, sel_h, anchor_x, anchor_y;
  int stroking;        /* 1 the stylus, 2 A, 3 B */
  long stroke_value;
  int last_x, last_y;
  int dragging;        /* 1 a selection by stylus, 2 by A, 4 the hand */
  int drag_x, drag_y, drag_vx, drag_vy;
  unsigned short *blk; /* a block brush from a selection (NULL: brush) */
  int blk_w, blk_h, tile_x, tile_y;
  int cc_slot, cc_color; /* the Colour tool: slot 1-3, colour (-1: the char's own) */
  int sheet, sheet_top;  /* the charset on the bottom screen, to pick the brush */
} MapView;

typedef struct App {
  Prefs prefs;
  PageId page;
  int quit;     /* leave the main loop */
  int closing;  /* the system asked the app to close: no more questions */

  /* the projects folder */
  Entry *entries;
  int n_entries;
  int list_sel, list_top;

  /* the open project */
  JNode *project;
  char project_path[PATH_MAX_LEN];
  int dirty;
  int idle_frames; /* since the last change, for autosave */
  int field_sel;   /* the project page's selected row */
  Undo undo;
  SpriteView sv;
  CharView cv;
  MapView mv;
  char status[160];
} App;

extern App app;

/* files.c */
char *file_read(const char *path, size_t *len);
int file_exists(const char *path);
int file_write_safely(const char *path, const char *data, size_t len, const char *replaces);
int file_delete(const char *path);
int dir_ensure(const char *path); /* makes it and its parents */
void path_join(char *out, const char *dir, const char *file);
const char *path_file(const char *path); /* the part after the last '/' */
void iso_now(char out[25]);
u32 random_seed(void);
/* Whether there's memory for a full load of a len-byte project. */
int room_for_load(size_t len);
void prefs_load(void);
void prefs_save(void);
int projects_count(void);
void projects_scan(void);
void entries_free(void);

/* project.c */
void set_status(const char *s);
void project_changed(void);
void project_tick(void); /* once a frame: autosave */
int project_save_now(void);
int project_flush(void); /* before closing: saves or asks; 0 keeps it open */
void project_new(void);
void project_open(const char *path);
void project_save_as(void);
void project_close(void);
void project_delete(const char *path); /* asks first */
void project_rename(void);
/* The HOME menu's Close: save without asking. */
void project_emergency_save(void);

/* sprite_page.c */
void sprite_page_frame(void);
void sprite_page_draw_top(void);
void sprite_view_reset(void);
/* Opens the Sprite Worksheet on sprite set i. */
void open_sprite_set(int i);
void sprite_new_set(void);

/* char_page.c */
void char_page_frame(void);
void char_page_draw_top(void);
void char_view_reset(void);
void open_charset(int i);
void char_new_charset(void);

/* map_page.c */
void map_page_frame(void);
void map_page_draw_top(void);
void map_view_reset(void);
void open_map(int i);
void map_new_map(void);
/* the view's start, as a 40x25 screen's (for a Koala export) */
void map_view_start(long *x, long *y);

/* run_c64.c: Run on C64 in VICE 3DS. run_on_c64 builds the viewer .prg
   for the current worksheet and may set app.quit to start VICE; main calls
   run_c64_launch on the way out, and run_c64_cleanup at startup to take
   back the autostart file left for VICE. */
void run_on_c64(void);
void run_c64_launch(void);
void run_c64_cleanup(void);

/* export_ui.c */
void export_dialog(void);
void import_file(int koala);

/* pages */
void list_page_frame(void);
void project_page_frame(void);
/* The current page's top screen, for dialogs to draw over. */
void page_draw_top(void);
void show_list(void);
void settings_dialog(void);
/* The Start menu. */
void main_menu(void);

#endif
