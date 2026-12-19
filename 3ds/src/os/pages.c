/*
 * The projects page (the projects folder), the project page, settings and
 * the Start menu. The bottom screen is for touching (the list, the fields,
 * buttons); the top shows what is chosen.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/model.h"
#include "core/palette.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"

#define LIST_Y 34
#define ROW_H 26
#define BAR_H 32
#define BAR_Y (SCREEN_H - 8 - BAR_H)
#define LIST_ROWS ((int)((BAR_Y - 4 - LIST_Y) / ROW_H))

/* The project page's rows. */
enum { F_NAME, F_PROGRAM, F_DATE, F_NOTES, F_PALETTE, F_COUNT };
static const char *const field_labels[F_COUNT] = {"Name", "Program", "Designed", "Notes",
                                                  "Palette"};
static const char *const field_keys[F_COUNT] = {"name", "program", "dateDesigned", "notes",
                                                "palette"};

/* Shared by both pages: the edition and version, top right. */
static void draw_edition(void) {
  char t[64];
  snprintf(t, sizeof t, "%s %s", APP_EDITION, APP_VERSION);
  ui_text(TOP_W - 16, 18, TS_SMALL, UI_MUTED, UI_RIGHT, 0, t);
}

static void draw_status_line(float y, const char *fallback) {
  const char *s = app.status[0] ? app.status : fallback;
  if (s && *s) ui_text(16, y, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, s);
}

/* "2026-12-19T20:41:22.000Z" as "2026-12-19 20:41". */
static void short_time(const char *iso, char out[20]) {
  if (strlen(iso) >= 16) snprintf(out, 20, "%.10s %.5s", iso, iso + 11);
  else c64_copy_cut(out, 20, iso);
}

static void counts_line(long sprites, long charsets, long maps, char *out, size_t size) {
  snprintf(out, size, "%ld sprite set%s, %ld charset%s, %ld screen%s", sprites,
           sprites == 1 ? "" : "s", charsets, charsets == 1 ? "" : "s", maps, maps == 1 ? "" : "s");
}

/* ---- the projects page */

void show_list(void) {
  app.page = PAGE_LIST;
  projects_scan();
  /* the open project's row, if it has one */
  if (app.project) {
    int i;
    for (i = 0; i < app.n_entries; i++) {
      if (strcmp(app.entries[i].path, app.project_path) == 0) app.list_sel = i;
    }
  }
}

static void list_draw_top(void) {
  char t[200];
  float y;
  ui_sheet(TOP_W);
  draw_edition();
  y = ui_title(16, 12, TOP_W - 120, APP_NAME);
  if (!app.n_entries) {
    ui_wrap(16, y + 12, TOP_W - 32, TS_BODY, UI_TEXT, 0,
            "No projects yet. Tap New to start one, or copy .c64pad files from the app into "
            "/3ds/C64-Pad/Projects on the SD card.");
  } else {
    const Entry *e = &app.entries[app.list_sel];
    ui_text(16, y + 6, TS_TITLE, UI_TEXT, UI_LEFT, TOP_W - 32, e->name);
    y += 6 + LINE_H(TS_TITLE) + 4;
    if (e->error[0]) {
      ui_wrap(16, y, TOP_W - 32, TS_BODY, UI_TEXT, 4, e->error);
    } else {
      if (e->program[0]) {
        ui_text(16, y, TS_BODY, UI_TEXT, UI_LEFT, TOP_W - 32, e->program);
        y += LINE_H(TS_BODY);
      }
      counts_line(e->sum.sprites, e->sum.charsets, e->sum.maps, t, sizeof t);
      ui_text(16, y, TS_BODY, UI_MUTED, UI_LEFT, TOP_W - 32, t);
      y += LINE_H(TS_BODY);
      if (e->sum.designed[0]) {
        snprintf(t, sizeof t, "Designed %s", e->sum.designed);
        ui_text(16, y, TS_BODY, UI_MUTED, UI_LEFT, TOP_W - 32, t);
        y += LINE_H(TS_BODY);
      }
      if (e->sum.updated[0]) {
        char when[20];
        short_time(e->sum.updated, when);
        snprintf(t, sizeof t, "Saved %s", when);
        ui_text(16, y, TS_BODY, UI_MUTED, UI_LEFT, TOP_W - 32, t);
      }
    }
    ui_text(16, SCREEN_H - 48, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, path_file(e->path));
  }
  draw_status_line(SCREEN_H - 66, NULL);
  ui_hints("A: open    Up/Down: choose    Y: new    Start: menu");
}

static void list_select(int i) {
  if (i < 0) i = 0;
  if (i >= app.n_entries) i = app.n_entries - 1;
  if (i < 0) return;
  if (i != app.list_sel) app.status[0] = 0;
  app.list_sel = i;
  if (i < app.list_top) app.list_top = i;
  if (i >= app.list_top + LIST_ROWS) app.list_top = i - LIST_ROWS + 1;
}

void list_page_frame(void) {
  static float drag_from;
  static int drag_top;
  char t[64];
  int i;

  if (ui_in.repeat & KEY_UP) list_select(app.list_sel - 1);
  if (ui_in.repeat & KEY_DOWN) list_select(app.list_sel + 1);
  if (ui_in.repeat & KEY_LEFT) list_select(app.list_sel - LIST_ROWS);
  if (ui_in.repeat & KEY_RIGHT) list_select(app.list_sel + LIST_ROWS);
  if (ui_in.down & KEY_A && app.n_entries) {
    project_open(app.entries[app.list_sel].path);
    return;
  }
  if (ui_in.down & KEY_Y) {
    project_new();
    return;
  }
  if (ui_in.down & KEY_START) {
    main_menu();
    return;
  }
  /* dragging the list scrolls it */
  if (ui_in.down & KEY_TOUCH) {
    drag_from = ui_in.ty;
    drag_top = app.list_top;
  } else if (ui_in.touching && ui_in.dragged && ui_in.press_y >= LIST_Y && ui_in.press_y < BAR_Y) {
    app.list_top = drag_top - (int)((ui_in.ty - drag_from) / ROW_H);
  }
  if (app.list_top > app.n_entries - LIST_ROWS) app.list_top = app.n_entries - LIST_ROWS;
  if (app.list_top < 0) app.list_top = 0;

  ui_begin();
  ui_top();
  list_draw_top();
  ui_bottom();
  ui_sheet(BOTTOM_W);
  snprintf(t, sizeof t, "Projects (%d)", app.n_entries);
  ui_text(14, 9, TS_BODY, UI_TEXT, UI_LEFT, 0, t);
  ui_hline(10, BOTTOM_W - 10, LIST_Y - 4, UI_RULE);
  for (i = app.list_top; i < app.n_entries && i < app.list_top + LIST_ROWS; i++) {
    const Entry *e = &app.entries[i];
    float y = LIST_Y + (i - app.list_top) * ROW_H;
    char when[20] = "";
    if (i == app.list_sel) ui_rect(8, y, BOTTOM_W - 16, ROW_H, UI_ACCENT);
    if (!e->error[0]) snprintf(when, sizeof when, "%.10s", e->sum.updated);
    else c64_copy_cut(when, sizeof when, "can't open");
    ui_text(BOTTOM_W - 16, y + 6, TS_SMALL, UI_MUTED, UI_RIGHT, 0, when);
    ui_text(14, y + 4, TS_BODY, i == app.list_sel ? UI_PRIMARY : UI_TEXT, UI_LEFT,
            BOTTOM_W - 110, e->name);
    if (ui_tap(8, y, BOTTOM_W - 16, ROW_H)) {
      /* tap to choose, tap again to open */
      if (i == app.list_sel) {
        ui_end();
        project_open(e->path);
        return;
      }
      list_select(i);
    }
  }
  if (app.n_entries > LIST_ROWS) {
    float h = BAR_Y - 4 - LIST_Y, bar_h = h * LIST_ROWS / app.n_entries;
    float bar_y = LIST_Y + (h - bar_h) * app.list_top / (app.n_entries - LIST_ROWS);
    ui_rect(BOTTOM_W - 9, bar_y, 3, bar_h, UI_RULE);
  }
  {
    float w = (BOTTOM_W - 24 - 12) / 3.0f;
    int act = 0;
    if (ui_button(12, BAR_Y, w, BAR_H, "New", 1)) act = 1;
    if (app.n_entries && ui_button(12 + w + 6, BAR_Y, w, BAR_H, "Delete", 0)) act = 2;
    if (ui_button(12 + 2 * (w + 6), BAR_Y, w, BAR_H, "Menu", 0)) act = 3;
    ui_end();
    if (act == 1) project_new();
    else if (act == 2) project_delete(app.entries[app.list_sel].path);
    else if (act == 3) main_menu();
  }
}

/* ---- the project page */

static const C64Palette *project_palette(void) {
  return c64_palette_find(c64_text(app.project, "palette", NULL));
}

/* "Sprite sets (2): Ship, Enemies" */
static void asset_line(const char *list, const char *title, char *out, size_t size) {
  const JNode *arr = j_get(app.project, list);
  size_t n = arr && arr->type == J_ARRAY ? arr->u.arr.n : 0, i, o;
  o = (size_t)snprintf(out, size, "%s (%u)%s", title, (unsigned)n, n ? ": " : "");
  for (i = 0; i < n && o + 4 < size; i++) {
    const char *name = c64_text(arr->u.arr.items[i], "name", NULL);
    o += (size_t)snprintf(out + o, size - o, "%s%s", i ? ", " : "", name[0] ? name : "Untitled");
  }
}

static void project_draw_top(void) {
  const C64Palette *pal = project_palette();
  char t[400], when[20];
  const char *program = c64_text(app.project, "program", NULL);
  const char *designed = c64_text(app.project, "dateDesigned", NULL);
  float y;
  int i;
  ui_sheet(TOP_W);
  draw_edition();
  y = ui_title(16, 12, TOP_W - 120, c64_text(app.project, "name", NULL));
  if (program[0]) {
    ui_text(16, y, TS_BODY, UI_TEXT, UI_LEFT, TOP_W - 32, program);
    y += LINE_H(TS_BODY);
  }
  t[0] = 0;
  if (designed[0]) snprintf(t, sizeof t, "Designed %s", designed);
  short_time(c64_text(app.project, "updatedAt", NULL), when);
  if (when[0]) {
    size_t n = strlen(t);
    snprintf(t + n, sizeof t - n, "%sSaved %s", n ? "    " : "", when);
  }
  ui_text(16, y, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, t);
  y += LINE_H(TS_BODY) + 2;
  for (i = 0; i < 16; i++) {
    ui_rect_rgb(16 + i * 23, y, 21, 14, ui_rgb(pal->rgb[i]));
  }
  ui_frame(15, y - 1, 16 * 23, 16, UI_RULE_SOFT);
  y += 22;
  asset_line("spriteSets", "Sprite sets", t, sizeof t);
  ui_text(16, y, TS_SMALL, UI_TEXT, UI_LEFT, TOP_W - 32, t);
  y += LINE_H(TS_SMALL);
  asset_line("charsets", "Charsets", t, sizeof t);
  ui_text(16, y, TS_SMALL, UI_TEXT, UI_LEFT, TOP_W - 32, t);
  y += LINE_H(TS_SMALL);
  asset_line("maps", "Screens", t, sizeof t);
  ui_text(16, y, TS_SMALL, UI_TEXT, UI_LEFT, TOP_W - 32, t);
  draw_status_line(SCREEN_H - 48, app.dirty ? (app.prefs.autosave ? "Saving soon..." : "Not saved yet")
                                            : (app.prefs.autosave ? "Saved (autosave is on)" : "Saved"));
  ui_hints("A: edit    B: close project    X: save    Y: sprites    Start: menu");
}

/* What a row shows for a field. */
static void field_value(int f, char *out, size_t size) {
  if (f == F_PALETTE) {
    c64_copy_cut(out, size, project_palette()->name);
  } else {
    const char *v = c64_text(app.project, field_keys[f], NULL);
    size_t i;
    c64_copy_cut(out, size, v);
    /* not half a character at the cut */
    i = strlen(out);
    if (i == size - 1) {
      while (i > 0 && ((unsigned char)out[i - 1] & 0xc0) == 0x80) i--;
      if (i > 0 && ((unsigned char)out[i - 1] & 0xc0) == 0xc0) out[i - 1] = 0;
    }
    for (i = 0; out[i]; i++) {
      if (out[i] == '\n' || out[i] == '\r' || out[i] == '\t') out[i] = ' ';
    }
  }
}

static void edit_text_field(int f) {
  char buf[4096];
  int changed;
  const int max_chars = f == F_NOTES ? 1000 : f == F_DATE ? 10 : 200;
  if (f == F_NAME) {
    project_rename();
    return;
  }
  if (!prompt(f == F_DATE ? "Date designed: YYYY-MM-DD" : field_labels[f],
              c64_text(app.project, field_keys[f], NULL), buf, sizeof buf, max_chars,
              f == F_NOTES)) {
    return;
  }
  if (f == F_DATE && buf[0] && !c64_is_date(buf)) {
    message("The date needs to be a real day, written as YYYY-MM-DD (for example 1987-06-01).");
    return;
  }
  changed = c64_project_set_text(app.project, field_keys[f], buf);
  if (changed < 0) message("Not enough memory for that change.");
  else if (changed) project_changed();
}

static void edit_palette(void) {
  const char *names[C64_PALETTE_COUNT];
  const C64Palette *cur = project_palette();
  int i, at = 0, pick;
  for (i = 0; i < C64_PALETTE_COUNT; i++) {
    names[i] = c64_palettes[i].name;
    if (&c64_palettes[i] == cur) at = i;
  }
  pick = choose("Palette", names, C64_PALETTE_COUNT, at);
  if (pick < 0) return;
  if (c64_project_set_palette(app.project, c64_palettes[pick].id) > 0) project_changed();
}

static void edit_field(int f) {
  if (f == F_PALETTE) edit_palette();
  else edit_text_field(f);
}

/* The project's sprite sets: the only one, or one chosen from a list. */
static void open_sprites(void) {
  JNode *sets = j_get(app.project, "spriteSets");
  int n = sets && sets->type == J_ARRAY ? (int)sets->u.arr.n : 0, i, pick;
  const char **names;
  if (n == 0) {
    message("This project has no sprite sets.");
    return;
  }
  if (n == 1) {
    open_sprite_set(0);
    return;
  }
  names = malloc((size_t)n * sizeof *names);
  if (!names) return;
  for (i = 0; i < n; i++) {
    const char *s = c64_text(sets->u.arr.items[i], "name", NULL);
    names[i] = s[0] ? s : "Untitled";
  }
  pick = choose("Sprite set", names, n, app.sv.set < n ? app.sv.set : 0);
  free(names);
  if (pick >= 0) open_sprite_set(pick);
}

/* The project's charsets: the only one, or one chosen from a list. */
static void open_chars(void) {
  JNode *list = j_get(app.project, "charsets");
  int n = list && list->type == J_ARRAY ? (int)list->u.arr.n : 0, i, pick;
  const char **names;
  if (n == 0) {
    message("This project has no charsets.");
    return;
  }
  if (n == 1) {
    open_charset(0);
    return;
  }
  names = malloc((size_t)n * sizeof *names);
  if (!names) return;
  for (i = 0; i < n; i++) {
    const char *s = c64_text(list->u.arr.items[i], "name", NULL);
    names[i] = s[0] ? s : "Untitled";
  }
  pick = choose("Charset", names, n, app.cv.cs < n ? app.cv.cs : 0);
  free(names);
  if (pick >= 0) open_charset(pick);
}

/* The project's screens: the only one, or one chosen from a list. */
static void open_maps(void) {
  JNode *list = j_get(app.project, "maps");
  int n = list && list->type == J_ARRAY ? (int)list->u.arr.n : 0, i, pick;
  const char **names;
  if (n == 0) {
    if (ask("This project has no screens yet. Make one?", "New screen|Cancel") == 1) map_new_map();
    return;
  }
  if (n == 1) {
    open_map(0);
    return;
  }
  names = malloc((size_t)n * sizeof *names);
  if (!names) return;
  for (i = 0; i < n; i++) {
    const char *s = c64_text(list->u.arr.items[i], "name", NULL);
    names[i] = s[0] ? s : "Untitled";
  }
  pick = choose("Screen", names, n, app.mv.map < n ? app.mv.map : 0);
  free(names);
  if (pick >= 0) open_map(pick);
}

void project_page_frame(void) {
  const float row_y = 10, row_h = 30;
  int f, act = 0;
  if (ui_in.repeat & KEY_UP && app.field_sel > 0) app.field_sel--;
  if (ui_in.repeat & KEY_DOWN && app.field_sel < F_COUNT - 1) app.field_sel++;
  if (ui_in.down & KEY_A) {
    edit_field(app.field_sel);
    return;
  }
  if (ui_in.down & KEY_B) {
    project_close();
    return;
  }
  if (ui_in.down & KEY_X) {
    project_save_now();
    return;
  }
  if (ui_in.down & KEY_Y) {
    open_sprites();
    return;
  }
  if (ui_in.down & KEY_START) {
    main_menu();
    return;
  }

  ui_begin();
  ui_top();
  project_draw_top();
  ui_bottom();
  ui_sheet(BOTTOM_W);
  for (f = 0; f < F_COUNT; f++) {
    char v[300];
    float y = row_y + f * row_h;
    if (f == app.field_sel) ui_rect(8, y, BOTTOM_W - 16, row_h, UI_ACCENT);
    ui_text(14, y + 7, TS_SMALL, UI_MUTED, UI_LEFT, 0, field_labels[f]);
    field_value(f, v, sizeof v);
    ui_text(90, y + 6, TS_BODY, f == app.field_sel ? UI_PRIMARY : UI_TEXT, UI_LEFT,
            BOTTOM_W - 90 - 16, v[0] ? v : "-");
    ui_hline(12, BOTTOM_W - 12, y + row_h, UI_RULE_SOFT);
    if (ui_tap(8, y, BOTTOM_W - 16, row_h)) {
      app.field_sel = f;
      act = 10 + f;
    }
  }
  {
    /* the worksheets */
    float w = (BOTTOM_W - 24 - 12) / 3.0f, y = row_y + F_COUNT * row_h + 8;
    if (ui_button(12, y, w, 28, "Sprites", 0)) act = 4;
    if (ui_button(12 + w + 6, y, w, 28, "Chars", 0)) act = 5;
    if (ui_button(12 + 2 * (w + 6), y, w, 28, "Screens", 0)) act = 6;
  }
  {
    float w = (BOTTOM_W - 24 - 12) / 3.0f;
    if (ui_button(12, BAR_Y, w, BAR_H, "Save", app.dirty)) act = 1;
    if (ui_button(12 + w + 6, BAR_Y, w, BAR_H, "Close", 0)) act = 2;
    if (ui_button(12 + 2 * (w + 6), BAR_Y, w, BAR_H, "Menu", 0)) act = 3;
  }
  ui_end();
  if (act >= 10) edit_field(act - 10);
  else if (act == 1) project_save_now();
  else if (act == 2) project_close();
  else if (act == 3) main_menu();
  else if (act == 4) open_sprites();
  else if (act == 5) open_chars();
  else if (act == 6) open_maps();
}

void page_draw_top(void) {
  if (app.page == PAGE_SPRITES && app.project) sprite_page_draw_top();
  else if (app.page == PAGE_CHARS && app.project) char_page_draw_top();
  else if (app.page == PAGE_MAP && app.project) map_page_draw_top();
  else if (app.page == PAGE_PROJECT && app.project) project_draw_top();
  else list_draw_top();
}

/* ---- settings and the Start menu */

void settings_dialog(void) {
  for (;;) {
    char a[64], d[64], o[64], folder[PREFS_PATH_MAX + 16];
    const char *items[4];
    int pick;
    snprintf(a, sizeof a, "Autosave: %s", app.prefs.autosave ? "on" : "off");
    snprintf(d, sizeof d, "Dark theme: %s", app.prefs.dark ? "on" : "off");
    snprintf(o, sizeof o, "Sprite overlay strength: %d%%", app.prefs.overlay_strength);
    snprintf(folder, sizeof folder, "Projects: %s", app.prefs.projects_dir);
    items[0] = a;
    items[1] = d;
    items[2] = o;
    items[3] = folder;
    pick = choose("Settings (A changes one)", items, 4, 0);
    if (pick < 0) return;
    if (pick == 0) app.prefs.autosave = !app.prefs.autosave;
    else if (pick == 1) {
      app.prefs.dark = !app.prefs.dark;
      ui_set_dark(app.prefs.dark);
    } else if (pick == 2) {
      static const char *const levels[] = {"20%", "35%", "50%", "65%", "80%"};
      static const int values[] = {20, 35, 50, 65, 80};
      int k, at = 1;
      for (k = 0; k < 5; k++) {
        if (values[k] == app.prefs.overlay_strength) at = k;
      }
      k = choose("How strongly an overlay's partner shows in the grid", levels, 5, at);
      if (k < 0) continue;
      app.prefs.overlay_strength = values[k];
    } else {
      message("Projects are kept in " DEFAULT_PROJECTS_DIR " on the SD card. Copy .c64pad files "
              "there (by SD card reader or FTP) and they show up in the list.");
      continue;
    }
    prefs_save();
  }
}

void main_menu(void) {
  enum { M_NEW, M_SAVE, M_SAVE_AS, M_RENAME, M_DELETE, M_CLOSE, M_NEW_SET, M_NEW_CHARSET, M_NEW_MAP, M_IMPORT_CTM, M_IMPORT_KOALA, M_SETTINGS, M_ABOUT, M_QUIT };
  const char *items[16];
  int ids[16], n = 0, pick;
  char about[300];
  if (app.project && app.page == PAGE_PROJECT) {
    items[n] = "New sprite set";
    ids[n++] = M_NEW_SET;
    items[n] = "New charset...";
    ids[n++] = M_NEW_CHARSET;
    items[n] = "New screen...";
    ids[n++] = M_NEW_MAP;
    items[n] = "Import CharPad project...";
    ids[n++] = M_IMPORT_CTM;
    items[n] = "Import Koala picture...";
    ids[n++] = M_IMPORT_KOALA;
  }
  if (app.project) {
    items[n] = "Save";
    ids[n++] = M_SAVE;
    items[n] = "Save a copy...";
    ids[n++] = M_SAVE_AS;
    items[n] = "Rename...";
    ids[n++] = M_RENAME;
    items[n] = "Delete project...";
    ids[n++] = M_DELETE;
    items[n] = "Close project";
    ids[n++] = M_CLOSE;
  }
  items[n] = "New project";
  ids[n++] = M_NEW;
  items[n] = "Settings";
  ids[n++] = M_SETTINGS;
  items[n] = "About C64-Pad";
  ids[n++] = M_ABOUT;
  items[n] = "Quit";
  ids[n++] = M_QUIT;
  pick = choose("Menu", items, n, 0);
  if (pick < 0) return;
  switch (ids[pick]) {
    case M_NEW: project_new(); break;
    case M_NEW_SET: sprite_new_set(); break;
    case M_NEW_CHARSET: char_new_charset(); break;
    case M_NEW_MAP: map_new_map(); break;
    case M_IMPORT_CTM: import_file(0); break;
    case M_IMPORT_KOALA: import_file(1); break;
    case M_SAVE: project_save_now(); break;
    case M_SAVE_AS: project_save_as(); break;
    case M_RENAME: project_rename(); break;
    case M_DELETE: project_delete(app.project_path); break;
    case M_CLOSE: project_close(); break;
    case M_SETTINGS: settings_dialog(); break;
    case M_ABOUT:
      snprintf(about, sizeof about,
               "C64-Pad %s edition, version %s, by hayesmaker64.\n\nDesign C64 sprites, charsets "
               "and screens. Projects are the same .c64pad files as the app's.",
               APP_EDITION, APP_VERSION);
      message(about);
      break;
    case M_QUIT:
      if (project_flush()) app.quit = 1;
      break;
  }
}
