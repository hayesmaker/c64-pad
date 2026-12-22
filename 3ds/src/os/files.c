/* Files on the SD card, settings, the clock, and reading the projects folder. */
#include <dirent.h>
#include <errno.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "core/model.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"

char *file_read(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  long size;
  char *buf = NULL;
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0) {
    buf = malloc((size_t)size + 1);
    if (buf && fread(buf, 1, (size_t)size, f) != (size_t)size) {
      free(buf);
      buf = NULL;
    }
    if (buf) {
      buf[size] = 0;
      *len = (size_t)size;
    }
  }
  fclose(f);
  return buf;
}

int file_exists(const char *path) {
  struct stat st;
  return stat(path, &st) == 0;
}

int file_delete(const char *path) { return remove(path) == 0; }

static int write_all(const char *path, const char *data, size_t len) {
  FILE *f = fopen(path, "wb");
  int ok;
  if (!f) return 0;
  ok = fwrite(data, 1, len, f) == len;
  if (fclose(f) != 0) ok = 0;
  if (!ok) remove(path);
  return ok;
}

static int same_path(const char *a, const char *b) { return strcasecmp(a, b) == 0; }

/*
 * Writes path.tmp, then swaps it in (FAT can't rename over a file). If the
 * console stops between removing the old file and the rename, projects_scan()
 * finds path.tmp alone and puts it back. `replaces` is the file this one
 * replaces (the project's old name), or NULL.
 */
int file_write_safely(const char *path, const char *data, size_t len, const char *replaces) {
  char tmp[PATH_MAX_LEN + 8];
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  if (!write_all(tmp, data, len)) return 0;
  if (replaces && replaces[0] && !same_path(replaces, path) && file_exists(replaces)) {
    remove(replaces);
  }
  if (file_exists(path)) remove(path);
  return rename(tmp, path) == 0;
}

int dir_ensure(const char *path) {
  char buf[PATH_MAX_LEN];
  char *p;
  struct stat st;
  if (stat(path, &st) == 0) return S_ISDIR(st.st_mode);
  c64_copy_cut(buf, sizeof buf, path);
  /* each parent after "sdmc:/" */
  p = strchr(buf, '/');
  while (p && (p = strchr(p + 1, '/'))) {
    *p = 0;
    if (stat(buf, &st) != 0 && mkdir(buf, 0777) != 0 && errno != EEXIST) return 0;
    *p = '/';
  }
  return mkdir(buf, 0777) == 0 || errno == EEXIST;
}

void path_join(char *out, const char *dir, const char *file) {
  size_t n = strlen(dir);
  snprintf(out, PATH_MAX_LEN, "%s%s%s", dir, n && dir[n - 1] == '/' ? "" : "/", file);
}

const char *path_file(const char *path) {
  const char *s = strrchr(path, '/');
  return s ? s + 1 : path;
}

/* The console's clock is local time with no time zone: written as if UTC,
   as an app with no zone would. */
void iso_now(char out[25]) {
  u64 ms = osGetTime(); /* since 1900-01-01 */
  const u64 epoch_1970 = 2208988800ULL;
  c64_iso_time((unsigned long)(ms / 1000 - epoch_1970), (unsigned)(ms % 1000), out);
}

u32 random_seed(void) {
  u64 t = svcGetSystemTick();
  return (u32)t ^ (u32)(t >> 32) ^ (u32)osGetTime() * 2654435761u;
}

/*
 * A full load builds a node for every number in the project, several times
 * the file's size: try to allocate that much, then let it go.
 */
int room_for_load(size_t len) {
  size_t want = len * 6 + 512 * 1024;
  void *p = malloc(want);
  if (!p) return 0;
  free(p);
  return 1;
}

void prefs_load(void) {
  size_t len;
  char *text = file_read(PREFS_FILE, &len);
  prefs_defaults(&app.prefs);
  if (text) {
    prefs_parse(&app.prefs, text, len);
    free(text);
  }
}

void prefs_save(void) {
  char buf[PREFS_PATH_MAX + 128];
  size_t len = prefs_format(&app.prefs, buf, sizeof buf);
  dir_ensure(APP_DIR);
  if (!write_all(PREFS_FILE, buf, len)) set_status("Could not save the settings to the SD card.");
}

/* ---- the projects folder */

void entries_free(void) {
  free(app.entries);
  app.entries = NULL;
  app.n_entries = 0;
}

static int ends_with(const char *s, const char *suffix) {
  size_t n = strlen(s), m = strlen(suffix);
  return n >= m && strcasecmp(s + n - m, suffix) == 0;
}

static int by_updated_desc(const void *a, const void *b) {
  const Entry *x = a, *y = b;
  if (!x->error[0] != !y->error[0]) return x->error[0] ? 1 : -1;
  return strcmp(y->sum.updated, x->sum.updated);
}

static void latin1_to(char *out, size_t size, const char *latin1) {
  char *u = c64_from_latin1(latin1);
  c64_copy_cut(out, size, u ? u : latin1);
  free(u);
}

static void summarise(Entry *e) {
  size_t len;
  char *text = file_read(e->path, &len);
  const char *file = path_file(e->path);
  if (!text) {
    c64_copy_cut(e->error, sizeof e->error, "Could not read the file");
  } else {
    c64_project_summary(text, len, &e->sum, e->error, sizeof e->error, room_for_load);
    free(text);
  }
  if (!e->error[0] && e->sum.name[0]) {
    latin1_to(e->name, sizeof e->name, e->sum.name);
    latin1_to(e->program, sizeof e->program, e->sum.program);
  } else {
    /* the file name, without .c64pad */
    size_t n = strlen(file) - (ends_with(file, PROJECT_FILE_EXTENSION) ? 7 : 0);
    if (n >= sizeof e->name) n = sizeof e->name - 1;
    memcpy(e->name, file, n);
    e->name[n] = 0;
  }
}

static Entry *add_entry(int *cap) {
  if (app.n_entries == *cap) {
    int ncap = *cap ? *cap * 2 : 16;
    Entry *grown = realloc(app.entries, (size_t)ncap * sizeof(Entry));
    if (!grown) return NULL;
    app.entries = grown;
    *cap = ncap;
  }
  memset(&app.entries[app.n_entries], 0, sizeof(Entry));
  return &app.entries[app.n_entries++];
}

int projects_count(void) {
  DIR *d = opendir(app.prefs.projects_dir);
  struct dirent *de;
  int n = 0;
  if (!d) return 0;
  while ((de = readdir(d))) {
    if (de->d_type != DT_DIR && ends_with(de->d_name, PROJECT_FILE_EXTENSION)) n++;
  }
  closedir(d);
  return n;
}

/* The folder's progress, drawn while it is read. */
static void scan_progress(int i, int n, const char *name) {
  char line[300];
  if (!ui_poll()) return;
  ui_begin();
  ui_top();
  ui_sheet(TOP_W);
  ui_title(16, 12, TOP_W - 32, APP_NAME);
  snprintf(line, sizeof line, "Reading projects: %d of %d", i + 1, n);
  ui_text(16, 90, TS_BODY, UI_TEXT, UI_LEFT, TOP_W - 32, line);
  ui_text(16, 115, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, name);
  ui_rect(16, 145, TOP_W - 32, 8, UI_RULE_SOFT);
  ui_rect(16, 145, (TOP_W - 32) * (i + 1) / (n ? n : 1), 8, UI_PRIMARY);
  ui_bottom();
  ui_sheet(BOTTOM_W);
  ui_end();
}

void projects_scan(void) {
  DIR *d;
  struct dirent *de;
  int cap = 0, i;
  char (*tmps)[256] = NULL;
  int n_tmps = 0;

  entries_free();
  app.list_sel = app.list_top = 0;
  if (!dir_ensure(app.prefs.projects_dir)) {
    set_status("Could not make the projects folder on the SD card.");
    return;
  }
  d = opendir(app.prefs.projects_dir);
  if (!d) return;
  while ((de = readdir(d))) {
    if (de->d_type == DT_DIR) continue;
    if (ends_with(de->d_name, PROJECT_FILE_EXTENSION ".tmp")) {
      char (*grown)[256] = realloc(tmps, (size_t)(n_tmps + 1) * sizeof *tmps);
      if (grown) {
        tmps = grown;
        c64_copy_cut(tmps[n_tmps++], 256, de->d_name);
      }
    } else if (ends_with(de->d_name, PROJECT_FILE_EXTENSION)) {
      Entry *e = add_entry(&cap);
      if (!e) break;
      path_join(e->path, app.prefs.projects_dir, de->d_name);
    }
  }
  closedir(d);

  /* A save stopped after removing the old file: put the new one back. */
  for (i = 0; i < n_tmps; i++) {
    char tmp[PATH_MAX_LEN], real[PATH_MAX_LEN];
    path_join(tmp, app.prefs.projects_dir, tmps[i]);
    c64_copy_cut(real, sizeof real, tmp);
    real[strlen(real) - 4] = 0;
    if (!file_exists(real) && rename(tmp, real) == 0) {
      Entry *e = add_entry(&cap);
      if (e) c64_copy_cut(e->path, sizeof e->path, real);
    }
  }
  free(tmps);

  for (i = 0; i < app.n_entries; i++) {
    if (app.n_entries > 3) scan_progress(i, app.n_entries, path_file(app.entries[i].path));
    summarise(&app.entries[i]);
  }
  if (app.n_entries > 1) qsort(app.entries, (size_t)app.n_entries, sizeof(Entry), by_updated_desc);
}
