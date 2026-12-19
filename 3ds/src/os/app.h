/* The 3DS side of C64-Pad: shared state and functions. */
#ifndef C64PAD_APP_H
#define C64PAD_APP_H

#include <3ds.h>
#include <stddef.h>

#include "core/json.h"
#include "core/prefs.h"
#include "core/summary.h"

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

typedef enum PageId { PAGE_LIST, PAGE_PROJECT } PageId;

/* A row on the projects page. Texts are UTF-8. */
typedef struct Entry {
  char path[PATH_MAX_LEN];
  ProjectSummary sum; /* name, program, dates and counts (Latin-1 from the core) */
  char name[200];     /* sum.name as UTF-8, or the file name */
  char program[160];
  char error[160];    /* non-empty: the file could not be opened */
  long size;
} Entry;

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
