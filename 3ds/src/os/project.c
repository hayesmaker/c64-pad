/*
 * The open project: new, open, save, save as, rename, delete, close. As on
 * the Amiga, each project is a .c64pad file in the projects folder, named
 * after the project; renaming it renames the file when it next saves.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/model.h"
#include "core/text.h"
#include "os/app.h"
#include "os/trace.h"
#include "os/dialog.h"

/* Autosave once editing has paused this long (frames, 60 a second). */
#define AUTOSAVE_FRAMES 90
#define RETRY_FRAMES (-600)
#define NAME_MAX_CHARS 200

void set_status(const char *s) { c64_copy_cut(app.status, sizeof app.status, s); }

void project_changed(void) {
  app.dirty = 1;
  app.idle_frames = 0;
  app.status[0] = 0;
}

void project_tick(void) {
  if (!app.project || !app.dirty || !app.prefs.autosave) return;
  if (app.sv.stroking) return; /* not mid-stroke: saving a big project takes a moment */
  if (++app.idle_frames >= AUTOSAVE_FRAMES) project_save_now();
}

/* A file name for a project name in the projects folder: the core's (as on
   the Amiga) back in UTF-8, without what FAT refuses, numbered if taken. */
static void folder_path_for(const char *name, char *out) {
  char latin1[FILE_BASE_MAX + 1], base[FILE_BASE_MAX * 2 + 1], file[FILE_BASE_MAX * 2 + 16];
  char *utf8, *c;
  int k;
  c64_file_base(name, latin1, FILE_BASE_MAX);
  utf8 = c64_from_latin1(latin1);
  c64_copy_cut(base, sizeof base, utf8 ? utf8 : "Untitled");
  free(utf8);
  for (c = base; *c; c++) {
    if (strchr("\\<>", *c)) *c = '_';
  }
  for (k = 1; k < 1000; k++) {
    if (k == 1) snprintf(file, sizeof file, "%s%s", base, PROJECT_FILE_EXTENSION);
    else snprintf(file, sizeof file, "%s %d%s", base, k, PROJECT_FILE_EXTENSION);
    path_join(out, app.prefs.projects_dir, file);
    if (strcasecmp(out, app.project_path) == 0 || !file_exists(out)) return;
  }
}

int project_save_now(void) {
  char iso[25], target[PATH_MAX_LEN];
  char *text;
  size_t len;
  int ok;
  if (!app.project) return 1;
  iso_now(iso);
  c64_project_touch(app.project, iso);
  text = c64_project_save(app.project, &len);
  if (!text) {
    app.idle_frames = RETRY_FRAMES;
    set_status("Not enough memory to save; will try again.");
    return 0;
  }
  dir_ensure(app.prefs.projects_dir);
  folder_path_for(c64_text(app.project, "name", NULL), target);
  ok = file_write_safely(target, text, len, app.project_path);
  free(text);
  if (!ok) {
    app.idle_frames = RETRY_FRAMES;
    set_status("Could not save to the SD card; will try again.");
    return 0;
  }
  c64_copy_cut(app.project_path, sizeof app.project_path, target);
  app.dirty = 0;
  app.idle_frames = 0;
  set_status("Saved.");
  return 1;
}

int project_flush(void) {
  char msg[300];
  if (!app.project || !app.dirty) return 1;
  if (!app.prefs.autosave && !app.closing) {
    snprintf(msg, sizeof msg, "Save the changes to \"%s\"?", c64_text(app.project, "name", NULL));
    switch (ask(msg, "Save|Don't save|Cancel")) {
      case 1: break;
      case 2: return 1;
      default: return 0;
    }
  }
  if (project_save_now()) return 1;
  if (app.closing) return 1;
  return ask("This project could not be saved. Lose the latest changes?",
             "Keep it open|Lose changes") == 2;
}

void project_emergency_save(void) {
  if (app.project && app.dirty) project_save_now();
}

static void drop_project(void) {
  undo_clear(&app.undo);
  sprite_view_reset();
  char_view_reset();
  map_view_reset();
  trace_flush();
  j_free(app.project);
  app.project = NULL;
  app.project_path[0] = 0;
  app.dirty = 0;
  app.field_sel = 0;
}

static void adopt(JNode *p, const char *path) {
  drop_project();
  sprite_view_reset();
  app.project = p;
  c64_copy_cut(app.project_path, sizeof app.project_path, path);
  app.dirty = 0;
  app.idle_frames = 0;
  app.status[0] = 0;
  app.page = PAGE_PROJECT;
}

void project_close(void) {
  if (!project_flush()) return;
  drop_project();
  show_list();
}

void project_rename(void) {
  char name[NAME_MAX_CHARS * 4 + 1];
  int changed;
  if (!app.project) return;
  if (!prompt("Project name", c64_text(app.project, "name", NULL), name, sizeof name,
              NAME_MAX_CHARS, 0)) {
    return;
  }
  if (!name[0]) return; /* a project keeps a name */
  changed = c64_project_set_text(app.project, "name", name);
  if (changed < 0) message("Not enough memory to rename the project.");
  else if (changed) {
    project_changed();
    set_status("Renamed: the file takes the new name when it saves.");
  }
}

void project_new(void) {
  char iso[25];
  JNode *p;
  if (!free_limit_ok(projects_count(), "projects")) return;
  if (!project_flush()) return;
  iso_now(iso);
  p = c64_project_new("Untitled project", iso);
  if (!p) {
    message("Not enough memory for a new project.");
    return;
  }
  adopt(p, "");
  app.dirty = 1;
  project_rename();
  project_save_now();
}

void project_open(const char *path) {
  size_t len;
  char *text, err[200];
  JNode *p = NULL;
  ModelStatus st;
  if (app.project && strcmp(path, app.project_path) == 0) {
    app.page = PAGE_PROJECT;
    return;
  }
  if (!project_flush()) return;
  text = file_read(path, &len);
  if (!text) {
    message("Could not read that file.");
    return;
  }
  if (!room_for_load(len)) {
    free(text);
    message("Not enough memory to open this project.");
    return;
  }
  st = c64_project_load(text, len, &p, err, sizeof err);
  free(text);
  if (st != MODEL_OK) {
    message(st == MODEL_NO_MEMORY ? "Not enough memory to open this project." : err);
    return;
  }
  adopt(p, path);
}

void project_save_as(void) {
  char name[NAME_MAX_CHARS * 4 + 1], initial[NAME_MAX_CHARS * 4 + 8], target[PATH_MAX_LEN];
  char iso[25], *text, *old_name, old_path[PATH_MAX_LEN];
  size_t len;
  if (!app.project) return;
  snprintf(initial, sizeof initial, "%s copy", c64_text(app.project, "name", NULL));
  if (!prompt("Name of the copy", initial, name, sizeof name, NAME_MAX_CHARS, 0) || !name[0]) {
    return;
  }
  if (!free_limit_ok(projects_count(), "projects")) return;
  old_name = strdup(c64_text(app.project, "name", NULL));
  c64_copy_cut(old_path, sizeof old_path, app.project_path);
  if (!old_name || c64_project_set_text(app.project, "name", name) < 0) {
    free(old_name);
    message("Not enough memory to save a copy.");
    return;
  }
  /* a new file: the old one keeps what was last saved there */
  app.project_path[0] = 0;
  folder_path_for(name, target);
  iso_now(iso);
  c64_project_touch(app.project, iso);
  text = c64_project_save(app.project, &len);
  if (!text || !file_write_safely(target, text, len, NULL)) {
    /* carry on with the project as it was */
    free(text);
    c64_project_set_text(app.project, "name", old_name);
    free(old_name);
    c64_copy_cut(app.project_path, sizeof app.project_path, old_path);
    app.dirty = 1;
    message("Could not save the copy to the SD card.");
    return;
  }
  free(old_name);
  free(text);
  c64_copy_cut(app.project_path, sizeof app.project_path, target);
  app.dirty = 0;
  set_status("Saved a copy. Changes now go to the copy.");
}

void project_delete(const char *path) {
  char msg[400];
  const char *name = path_file(path);
  int open = app.project && strcmp(path, app.project_path) == 0;
  if (open) name = c64_text(app.project, "name", NULL);
  snprintf(msg, sizeof msg, "Delete \"%s\" from the SD card? This can't be undone.", name);
  if (ask(msg, "Delete|Cancel") != 1) return;
  if (!file_delete(path)) {
    message("Could not delete the file.");
    return;
  }
  if (open) drop_project();
  show_list();
}

/* ---- Free and Pro */

#if !EDITION_PRO
static void pro_message(const char *headline) {
  char t[600];
  snprintf(t, sizeof t,
           "%s\n\nPro adds the SpritePad, CharPad and Koala exports and imports, tracing paper, "
           "bitmap charsets past 256 tiles, and no limit on projects, sprite sets, charsets and "
           "screens. Projects are the same files in both.",
           headline);
  message(t);
}
#endif

int pro_gate(const char *feature) {
#if EDITION_PRO
  (void)feature;
  return 1;
#else
  char t[120];
  snprintf(t, sizeof t, "%s comes with C64-Pad Pro.", feature);
  pro_message(t);
  return 0;
#endif
}

int free_limit_ok(int count, const char *what) {
#if EDITION_PRO
  (void)count;
  (void)what;
  return 1;
#else
  char t[120];
  if (count < FREE_LIMIT) return 1;
  snprintf(t, sizeof t, "C64-Pad Free holds %d %s. More come with C64-Pad Pro.", FREE_LIMIT, what);
  pro_message(t);
  return 0;
#endif
}
