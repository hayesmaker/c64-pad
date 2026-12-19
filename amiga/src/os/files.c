/* Files, settings, the clock, and reading the projects drawer. */
#include <dos/dos.h>
#include <exec/memory.h>
#include <libraries/locale.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/model.h"
#include "core/text.h"
#include "os/app.h"

#define PREFS_ENV "ENV:C64-Pad.prefs"
#define PREFS_ENVARC "ENVARC:C64-Pad.prefs"

char *file_read(const char *path, size_t *len) { return file_read_progress(path, len, NULL); }

char *file_read_progress(const char *path, size_t *len, void (*progress)(size_t, size_t)) {
  BPTR fh = Open((STRPTR)path, MODE_OLDFILE);
  LONG size, done = 0;
  char *buf = NULL;
  if (!fh) return NULL;
  Seek(fh, 0, OFFSET_END);
  size = Seek(fh, 0, OFFSET_BEGINNING);
  if (size >= 0) buf = malloc((size_t)size + 1);
  /* in pieces, so a progress bar can move */
  while (buf && done < size) {
    LONG want = size - done > 16384 ? 16384 : size - done;
    if (Read(fh, buf + done, want) != want) {
      free(buf);
      buf = NULL;
      break;
    }
    done += want;
    if (progress) progress((size_t)done, (size_t)size);
  }
  Close(fh);
  if (buf) {
    buf[size] = 0;
    *len = (size_t)size;
  }
  return buf;
}

int file_exists(const char *path) {
  BPTR lock = Lock((STRPTR)path, ACCESS_READ);
  if (!lock) return 0;
  UnLock(lock);
  return 1;
}

static int write_all(const char *path, const char *data, size_t len) {
  BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
  int ok;
  if (!fh) return 0;
  ok = Write(fh, (APTR)data, (LONG)len) == (LONG)len;
  if (!Close(fh)) ok = 0;
  if (!ok) DeleteFile((STRPTR)path);
  return ok;
}

/*
 * Writes path.tmp, then swaps it in. If the machine stops between removing
 * the old file and the rename, projects_scan() finds path.tmp alone and
 * renames it into place. `replaces` is the file this one replaces (the
 * project's old name), or NULL.
 */
int file_write_safely(const char *path, const char *data, size_t len,
                      const char *replaces) {
  char tmp[PATH_MAX_LEN + 8];
  size_t part;
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  /* A name FFS would cut short could land on the file itself, which is
     then deleted below: shorten the temporary name instead. Only names
     chosen with Save as get this long; such a .tmp is never deleted. */
  part = strlen((const char *)FilePart((STRPTR)tmp));
  if (part > FFS_NAME_MAX) {
    size_t keep = strlen(tmp) - part + (FFS_NAME_MAX - 4);
    strcpy(tmp + keep, ".tmp");
  }
  if (Stricmp_like(tmp, path) == 0 || !write_all(tmp, data, len)) return 0;
  if (replaces && Stricmp_like(replaces, path) != 0 && file_exists(replaces)) {
    DeleteFile((STRPTR)replaces);
  }
  if (file_exists(path)) DeleteFile((STRPTR)path);
  return Rename((STRPTR)tmp, (STRPTR)path) ? 1 : 0;
}

int Stricmp_like(const char *a, const char *b) {
  for (;; a++, b++) {
    int ca = (unsigned char)*a, cb = (unsigned char)*b;
    if (ca >= 'A' && ca <= 'Z') ca += 32;
    if (cb >= 'A' && cb <= 'Z') cb += 32;
    if (ca != cb || !ca) return ca - cb;
  }
}

static int ends_with(const char *s, const char *suffix) {
  size_t n = strlen(s), m = strlen(suffix);
  return n >= m && Stricmp_like(s + n - m, suffix) == 0;
}

void path_join(char *out, const char *dir, const char *file) {
  strncpy(out, dir, PATH_MAX_LEN - 1);
  out[PATH_MAX_LEN - 1] = 0;
  AddPart((STRPTR)out, (STRPTR)file, PATH_MAX_LEN);
}

/* Whether the file at `file` is in the drawer `dir`. */
int same_drawer(const char *file, const char *dir) {
  char parent[PATH_MAX_LEN];
  BPTR a, b;
  int same = 0;
  strncpy(parent, file, sizeof parent - 1);
  parent[sizeof parent - 1] = 0;
  *PathPart((STRPTR)parent) = 0;
  a = Lock((STRPTR)parent, ACCESS_READ);
  b = Lock((STRPTR)dir, ACCESS_READ);
  if (a && b) same = SameLock(a, b) == LOCK_SAME;
  if (a) UnLock(a);
  if (b) UnLock(b);
  return same;
}

void prefs_load(void) {
  size_t len;
  char *text = file_read(PREFS_ENV, &len);
  if (!text) text = file_read(PREFS_ENVARC, &len);
  prefs_defaults(&app.prefs);
  if (text) {
    prefs_parse(&app.prefs, text, len);
    free(text);
  }
}

void prefs_save(void) {
  char buf[PREFS_PATH_MAX + 160];
  size_t len = prefs_format(&app.prefs, buf, sizeof buf);
  write_all(PREFS_ENV, buf, len);
  if (!write_all(PREFS_ENVARC, buf, len)) {
    strcpy(app.status, "Could not save settings to ENVARC:");
  }
}

int projects_dir_ensure(void) {
  BPTR lock = Lock((STRPTR)app.prefs.projects_dir, ACCESS_READ);
  if (!lock) lock = CreateDir((STRPTR)app.prefs.projects_dir);
  if (!lock) return 0;
  UnLock(lock);
  return 1;
}

/* Seconds from 1970-01-01 to the Amiga epoch, 1978-01-01. */
#define AMIGA_EPOCH 252460800UL

void iso_now(char out[25]) {
  struct DateStamp ds;
  struct Library *LocaleBase = OpenLibrary((STRPTR) "locale.library", 38);
  long offset_minutes = 0; /* minutes west of GMT */
  unsigned long t;
  DateStamp(&ds);
  if (LocaleBase) {
    struct Locale *loc = OpenLocale(NULL);
    if (loc) {
      offset_minutes = loc->loc_GMTOffset;
      CloseLocale(loc);
    }
    CloseLibrary(LocaleBase);
  }
  t = (unsigned long)ds.ds_Days * 86400UL + (unsigned long)ds.ds_Minute * 60UL +
      (unsigned long)(ds.ds_Tick / TICKS_PER_SECOND) + AMIGA_EPOCH;
  t = (unsigned long)((long)t + offset_minutes * 60L);
  c64_iso_time(t, (unsigned)(ds.ds_Tick % TICKS_PER_SECOND) * 20, out);
}

ULONG random_seed(void) {
  struct DateStamp ds;
  DateStamp(&ds);
  return ((ULONG)ds.ds_Days * 2654435761UL) ^ ((ULONG)ds.ds_Minute << 16) ^
         (ULONG)ds.ds_Tick ^ ((ULONG)VBeamPos() << 8) ^ (ULONG)FindTask(NULL);
}

/* ---- the projects drawer */

void entries_free(void) {
  free(app.entries);
  app.entries = NULL;
  app.n_entries = 0;
}

static int by_updated_desc(const void *a, const void *b) {
  const Entry *x = a, *y = b;
  if (x->error[0] != y->error[0]) return x->error[0] ? 1 : -1;
  return strcmp(y->sum.updated, x->sum.updated);
}

static int room_for_full_load(size_t len) {
  return AvailMem(MEMF_ANY | MEMF_LARGEST) >= len * 2 + 65536;
}

/* The scan's progress: bytes of earlier files, plus this one's share. Its
   first half is reading it, the second parsing (when the quick look at the
   start of the file isn't enough). */
static struct {
  void (*fn)(int i, int n, const char *path, ULONG permille);
  int i, n;
  const char *path;
  size_t done, total, size;
} scan;

static void scan_at(size_t part) {
  if (scan.fn) {
    scan.fn(scan.i, scan.n, scan.path,
            (ULONG)((scan.done + part) / 64) * 1000 / (ULONG)(scan.total / 64 + 1));
  }
}

static void read_part(size_t done, size_t total) {
  if (total) scan_at(done / 2);
}

static void parse_part(size_t done, size_t total) {
  if (total) scan_at(scan.size / 2 + (size_t)((done / 64) * (scan.size / 2 / 64) / (total / 64 + 1)) * 64);
}

static void summarise(Entry *e) {
  size_t len;
  char *text = file_read_progress(e->path, &len, read_part);
  if (!text) {
    strcpy(e->error, "Could not read the file");
    return;
  }
  j_progress = parse_part;
  c64_project_summary(text, len, &e->sum, e->error, sizeof e->error, room_for_full_load);
  j_progress = NULL;
  free(text);
}

/*
 * Whether a file in the drawer is a project. FFS keeps 30 characters of a
 * name, so a long name copied from elsewhere can lose the end of ".c64pad";
 * such files are listed too, and saving one gives it a proper name.
 */
static int is_project_file(const char *name) {
  size_t n = strlen(name), k;
  if (ends_with(name, PROJECT_FILE_EXTENSION)) return 1;
  if (n != FFS_NAME_MAX) return 0;
  for (k = 2; k < sizeof PROJECT_FILE_EXTENSION - 1; k++) {
    char cut[sizeof PROJECT_FILE_EXTENSION];
    memcpy(cut, PROJECT_FILE_EXTENSION, k);
    cut[k] = 0;
    if (ends_with(name, cut)) return 1;
  }
  return 0;
}

int projects_count(void) {
  BPTR lock;
  struct FileInfoBlock *fib;
  int n = 0;
  lock = Lock((STRPTR)app.prefs.projects_dir, ACCESS_READ);
  fib = AllocDosObject(DOS_FIB, NULL);
  if (lock && fib && Examine(lock, fib)) {
    while (ExNext(lock, fib)) {
      if (fib->fib_DirEntryType < 0 && is_project_file((const char *)fib->fib_FileName)) n++;
    }
  }
  if (fib) FreeDosObject(DOS_FIB, fib);
  if (lock) UnLock(lock);
  return n;
}

void projects_scan(void (*progress)(int i, int n, const char *path, ULONG permille)) {
  BPTR lock;
  struct FileInfoBlock *fib;
  char (*tmps)[108] = NULL;
  int n_tmps = 0, cap = 0, i;

  entries_free();
  app.list_top = app.list_sel = 0;
  if (!projects_dir_ensure()) return;
  lock = Lock((STRPTR)app.prefs.projects_dir, ACCESS_READ);
  fib = AllocDosObject(DOS_FIB, NULL);
  if (!lock || !fib) goto done;
  if (!Examine(lock, fib)) goto done;

  while (ExNext(lock, fib)) {
    const char *name = (const char *)fib->fib_FileName;
    if (fib->fib_DirEntryType >= 0) continue;
    if (ends_with(name, ".c64pad.tmp")) {
      char (*grown)[108] = realloc(tmps, (size_t)(n_tmps + 1) * sizeof *tmps);
      if (grown) {
        tmps = grown;
        strcpy(tmps[n_tmps++], name);
      }
    } else if (is_project_file(name)) {
      if (app.n_entries == cap) {
        int ncap = cap ? cap * 2 : 16;
        Entry *grown = realloc(app.entries, (size_t)ncap * sizeof(Entry));
        if (!grown) break;
        app.entries = grown;
        cap = ncap;
      }
      memset(&app.entries[app.n_entries], 0, sizeof(Entry));
      path_join(app.entries[app.n_entries].path, app.prefs.projects_dir, name);
      app.entries[app.n_entries].size = fib->fib_Size;
      app.n_entries++;
    }
  }

  /* A save interrupted after removing the old file: put the new one back. */
  for (i = 0; i < n_tmps; i++) {
    char tmp[PATH_MAX_LEN], real[PATH_MAX_LEN];
    path_join(tmp, app.prefs.projects_dir, tmps[i]);
    strcpy(real, tmp);
    real[strlen(real) - 4] = 0;
    if (!file_exists(real) && Rename((STRPTR)tmp, (STRPTR)real)) {
      Entry *grown = realloc(app.entries, (size_t)(app.n_entries + 1) * sizeof(Entry));
      if (grown) {
        app.entries = grown;
        memset(&app.entries[app.n_entries], 0, sizeof(Entry));
        strcpy(app.entries[app.n_entries].path, real);
        app.n_entries++;
      }
    }
  }

  memset(&scan, 0, sizeof scan);
  scan.fn = progress;
  scan.n = app.n_entries;
  for (i = 0; i < app.n_entries; i++) scan.total += (size_t)app.entries[i].size;
  for (i = 0; i < app.n_entries; i++) {
    scan.i = i;
    scan.path = app.entries[i].path;
    scan.size = (size_t)app.entries[i].size;
    scan_at(0);
    summarise(&app.entries[i]);
    scan.done += scan.size;
  }
  scan_at(0);
  scan.fn = NULL;
  if (app.n_entries > 1) {
    qsort(app.entries, (size_t)app.n_entries, sizeof(Entry), by_updated_desc);
  }
done:
  free(tmps);
  if (fib) FreeDosObject(DOS_FIB, fib);
  if (lock) UnLock(lock);
}
