/* The projects page (the projects drawer) and the project page. */
#include <devices/inputevent.h>
#include <dos/dos.h>
#include <exec/memory.h>
#include <intuition/gadgetclass.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <proto/asl.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/model.h"
#include "core/text.h"
#include "os/icons.h"
#include "os/app.h"
#include "os/ws.h"
#include "os/dialog.h"
#include "core/charmap.h"
#include "core/charset.h"
#include "core/sprites.h"

/* Autosave once editing has paused this long (INTUITICKS, ~10 a second). */
#define AUTOSAVE_TICKS 15
#define RETRY_TICKS (-100)

enum { GID_NAME = 1, GID_PROGRAM, GID_DATE, GID_PALETTE };

#define RAW_UP 0x4c
#define RAW_DOWN 0x4d
#define RAW_RETURN 0x44
#define RAW_WHEEL_UP 0x7a
#define RAW_WHEEL_DOWN 0x7b

/* What each string gadget held when last read, to notice edits. */
static char field_seen[3][256];
static STRPTR palette_labels[C64_PALETTE_COUNT + 1];


/* ---- layout shared by drawing and gadget creation */

typedef struct Layout {
  WORD x0, y0, x1, y1; /* sheet interior */
  WORD content_y;      /* below the title row */
  WORD label_w, field_h;
  int narrow; /* low resolution screens: Program and Designed stacked; the
                 name, palette and notes are in the Project menu instead,
                 leaving the room to the lists */
  /* the four fields: name, program, date designed, palette */
  WORD lx[4], fx[4], fy[4], fw[4];
  WORD swatch_x, swatch_y, swatch_h; /* the palette's 16 colours */
  WORD below_fields;
  WORD status_y;
} Layout;

static Layout lay;

enum { F_NAME, F_PROGRAM, F_DATE, F_PALETTE };
static const char *const field_labels[2][4] = {
    {"Name", "Program", "Date designed", "Palette"},
    {"Name", "Program", "Designed", "Palette"},
};

/* The page's layout; with draw, the sheet and its tabs are drawn afresh
   (and every clickable area forgotten). */
static void layout_page(int draw) {
  struct RastPort *rp = app.win->RPort;
  WORD date_w = (WORD)(text_width("0000-00-00") + 24);
  WORD pal_w = (WORD)(text_width("Community Colors") + 36);
  WORD half, i;
  if (draw) draw_sheet(&lay.x0, &lay.y0, &lay.x1, &lay.y1);
  else sheet_area(&lay.x0, &lay.y0, &lay.x1, &lay.y1);
  lay.content_y = (WORD)(lay.y0 + rp->TxHeight + 14);
  lay.status_y = (WORD)(lay.y1 - rp->TxHeight - 2);
  lay.field_h = (WORD)(rp->TxHeight + 6);
  lay.label_w = (WORD)(text_width("Date designed") + 8);
  half = (WORD)((lay.x1 - lay.x0) / 2);
  /* side by side needs room for a useful name field */
  lay.narrow = half - lay.label_w - 12 < text_width("MMMMMMMMMMMM");

  if (!lay.narrow) {
    WORD col2 = (WORD)(lay.x0 + half + 4);
    WORD row1 = (WORD)(lay.content_y + 2);
    WORD row2 = (WORD)(row1 + lay.field_h + 4);
    lay.lx[F_NAME] = lay.lx[F_DATE] = lay.x0;
    lay.lx[F_PROGRAM] = lay.lx[F_PALETTE] = col2;
    lay.fy[F_NAME] = lay.fy[F_PROGRAM] = row1;
    lay.fy[F_DATE] = lay.fy[F_PALETTE] = row2;
    lay.fw[F_NAME] = (WORD)(half - lay.label_w - 12);
    lay.fw[F_PROGRAM] = (WORD)(lay.x1 - col2 - lay.label_w);
    lay.fw[F_DATE] = date_w;
    lay.fw[F_PALETTE] = pal_w;
    lay.swatch_x = (WORD)(col2 + lay.label_w + pal_w + 8);
    lay.swatch_y = (WORD)(row2 + 2);
    lay.swatch_h = (WORD)(lay.field_h - 4);
    lay.below_fields = (WORD)(row2 + lay.field_h + 6);
  } else {
    WORD avail;
    lay.label_w = (WORD)(text_width("Designed") + 8);
    avail = (WORD)(lay.x1 - lay.x0 - lay.label_w);
    for (i = 0; i < 4; i++) {
      lay.lx[i] = lay.x0;
      lay.fy[i] = (WORD)(lay.content_y + 2);
      lay.fw[i] = avail;
    }
    lay.fy[F_DATE] = (WORD)(lay.fy[F_PROGRAM] + lay.field_h + 3);
    if (date_w < avail) lay.fw[F_DATE] = date_w;
    (void)pal_w;
    lay.swatch_h = 0;
    lay.below_fields = (WORD)(lay.fy[F_DATE] + lay.field_h + 6);
  }
  for (i = 0; i < 4; i++) lay.fx[i] = (WORD)(lay.lx[i] + lay.label_w);
}

static void compute_layout(void) { layout_page(1); }

void page_frame(WORD *x0, WORD *y0, WORD *x1, WORD *y1, WORD *status_y) {
  layout_page(0);
  *x0 = lay.x0;
  *y0 = lay.y0;
  *x1 = lay.x1;
  *y1 = lay.y1;
  *status_y = lay.status_y;
}

void mark_dirty(void) {
  int was = app.dirty;
  app.dirty = 1;
  app.idle_ticks = 0;
  app.status[0] = 0;
  if (!was) draw_status();
}

/* ---- status line */

#define LIST_HINT "Double-click a project to open it.  Right Amiga+N: new project."

void draw_status(void) {
  WORD y = lay.status_y, pw;
  char path[PATH_MAX_LEN];
  draw_fill(lay.x0, (WORD)(y - 3), lay.x1, lay.y1, PEN_PAPER);
  draw_hline(lay.x0, lay.x1, (WORD)(y - 3), PEN_RULE_SOFT);
  if (app.page != PAGE_LIST) {
    c64_to_latin1(app.project_path, strlen(app.project_path), path, sizeof path, 1);
    pw = text_width(path);
    if (pw > (lay.x1 - lay.x0) / 2) pw = (WORD)((lay.x1 - lay.x0) / 2);
    /* narrow screens: a message takes the whole line, the path waits */
    if (app.status[0] && lay.x1 - lay.x0 < 400) pw = -12;
    else draw_text_fit((WORD)(lay.x1 - pw), y, pw, PEN_MUTED, path);
    draw_text_fit(lay.x0, y, (WORD)(lay.x1 - lay.x0 - pw - 12),
                  app.dirty ? PEN_MUTED : PEN_PRIMARY,
                  app.status[0]       ? app.status
                  : !app.dirty        ? "All changes saved"
                  : app.prefs.autosave ? "Saving soon..."
                                      : "Not saved yet (Amiga+S saves)");
  } else {
    draw_text_fit(lay.x0, y, (WORD)(lay.x1 - lay.x0), PEN_MUTED,
                  app.status[0] ? app.status
                                : text_width(LIST_HINT) <= lay.x1 - lay.x0
                                    ? LIST_HINT
                                    : "Double-click to open a project.");
  }
}

void set_status(const char *text) {
  strncpy(app.status, text, sizeof app.status - 1);
  app.status[sizeof app.status - 1] = 0;
  if (app.win) draw_status();
}

/* ---- projects page */

static WORD list_top_y, row_h;

static void draw_arrow(WORD x0, WORD y0, WORD x1, WORD y1, int up, int id) {
  WORD cx = (WORD)((x0 + x1) / 2), cy = (WORD)((y0 + y1) / 2), i;
  draw_fill(x0, y0, x1, y1, PEN_PAPER);
  draw_frame(x0, y0, x1, y1, PEN_RULE);
  for (i = 0; i < 4; i++) {
    WORD y = (WORD)(up ? cy - 2 + i : cy + 2 - i);
    draw_hline((WORD)(cx - i), (WORD)(cx + i), y, PEN_TEXT);
  }
  add_hit(x0, y0, x1, y1, id);
}

static void draw_list(void) {
  WORD x0 = lay.x0, x1 = lay.x1, y, bx, nx, lh = line_height();
  WORD scroll_w = 14, cx_prog, cx_date, cx_assets, cx_upd, cx_end, room;
  WORD date_w = (WORD)(text_width("2026-12-12") + 12);
  WORD assets_w = (WORD)(text_width("SPR CHR SCR") + 12);
  WORD name_min = text_width("MMMMMMMMMM");
  int show_prog, show_date, show_assets;
  char drawer[PREFS_PATH_MAX + 16];
  int r;

  draw_title(x0, x1, lay.y0, "MY PROJECTS");
  y = lay.content_y;
  bx = draw_button(x1, y, "Open file...", 0, HIT_OPEN);
  nx = draw_button((WORD)(bx - 6), y, "New project", 1, HIT_NEW);
  snprintf(drawer, sizeof drawer, "Drawer: %s", app.prefs.projects_dir);
  room = (WORD)(nx - x0 - 12);
  if (room >= text_width("Drawer: Work:Projects")) {
    draw_text_fit(x0, (WORD)(y + 3), room, PEN_MUTED, drawer);
    y = (WORD)(y + lh + 10);
  } else { /* too narrow beside the buttons: its own line */
    y = (WORD)(y + lh + 8);
    draw_text_fit(x0, y, (WORD)(x1 - x0), PEN_MUTED, drawer);
    y = (WORD)(y + lh + 4);
  }

  /* columns, dropped right to left (program first) when space runs out */
  cx_end = (WORD)(x1 - scroll_w - 4);
  room = (WORD)(cx_end - x0);
  show_date = show_assets = 1;
  show_prog = room - 2 * date_w - assets_w >= 2 * name_min;
  if (room - 2 * date_w - assets_w < name_min) show_date = 0;
  if (!show_date && room - date_w - assets_w < name_min) show_assets = 0;
  cx_upd = (WORD)(cx_end - date_w);
  cx_assets = show_assets ? (WORD)(cx_upd - assets_w) : cx_upd;
  cx_date = show_date ? (WORD)(cx_assets - date_w) : cx_assets;
  cx_prog = show_prog ? (WORD)(x0 + (cx_date - x0) * 3 / 5) : cx_date;

  draw_text((WORD)(x0 + 4), y, PEN_MUTED, "NAME");
  if (show_prog) draw_text(cx_prog, y, PEN_MUTED, "PROGRAM");
  if (show_date) draw_text(cx_date, y, PEN_MUTED, "DESIGNED");
  if (show_assets) draw_text(cx_assets, y, PEN_MUTED, "SPR CHR SCR");
  draw_text(cx_upd, y, PEN_MUTED, "UPDATED");
  y = (WORD)(y + lh);
  draw_hline(x0, x1, (WORD)(y - 2), PEN_RULE);

  row_h = (WORD)(lh + 2);
  list_top_y = y;
  app.list_rows = (lay.status_y - 6 - y) / row_h;
  if (app.list_rows < 1) app.list_rows = 1;

  if (app.n_entries == 0) {
    draw_text((WORD)(x0 + 4), (WORD)(y + 6), PEN_MUTED,
              "No projects yet. Choose New project to start one, or");
    draw_text((WORD)(x0 + 4), (WORD)(y + 6 + lh), PEN_MUTED,
              "copy .c64pad files from the tablet into the drawer above.");
  }
  for (r = 0; r < app.list_rows; r++) {
    int i = app.list_top + r;
    WORD ry = (WORD)(y + r * row_h);
    Entry *e;
    char assets[32];
    if (i >= app.n_entries) break;
    e = &app.entries[i];
    if (i == app.list_sel) {
      draw_fill(x0, ry, cx_end, (WORD)(ry + row_h - 2), PEN_ACCENT);
      draw_fill(x0, ry, (WORD)(x0 + 1), (WORD)(ry + row_h - 2), PEN_PRIMARY);
    }
    if (e->error[0]) {
      const char *file = (const char *)FilePart((STRPTR)e->path);
      WORD w = draw_text_fit((WORD)(x0 + 4), (WORD)(ry + 2),
                             (WORD)((cx_end - x0) / 2 - 8), PEN_TEXT, file);
      draw_text_fit((WORD)(x0 + 12 + w), (WORD)(ry + 2),
                    (WORD)(cx_end - x0 - w - 16), PEN_MUTED, e->error);
    } else {
      draw_text_fit((WORD)(x0 + 4), (WORD)(ry + 2), (WORD)(cx_prog - x0 - 8),
                    PEN_TEXT, e->sum.name[0] ? e->sum.name : "(untitled)");
      if (show_prog) {
        draw_text_fit(cx_prog, (WORD)(ry + 2), (WORD)(cx_date - cx_prog - 8),
                      PEN_MUTED, e->sum.program);
      }
      if (show_date) {
        draw_text_fit(cx_date, (WORD)(ry + 2), date_w, PEN_MUTED, e->sum.designed);
      }
      if (show_assets) {
        snprintf(assets, sizeof assets, "%3ld %3ld %3ld", e->sum.sprites,
                 e->sum.charsets, e->sum.maps);
        draw_text(cx_assets, (WORD)(ry + 2), PEN_MUTED, assets);
      }
      {
        char day[11];
        strncpy(day, e->sum.updated, 10);
        day[10] = 0;
        draw_text(cx_upd, (WORD)(ry + 2), PEN_MUTED, day);
      }
    }
    add_hit(x0, ry, cx_end, (WORD)(ry + row_h - 1), HIT_ROW + r);
  }

  if (app.n_entries > app.list_rows) {
    WORD sx0 = (WORD)(x1 - scroll_w), ah = (WORD)(lh + 2);
    WORD ty0 = (WORD)(list_top_y + ah + 2);
    WORD ty1 = (WORD)(list_top_y + app.list_rows * row_h - ah - 4);
    WORD span = (WORD)(ty1 - ty0), t0, t1;
    draw_arrow(sx0, list_top_y, x1, (WORD)(list_top_y + ah), 1, HIT_LIST_UP);
    draw_arrow(sx0, (WORD)(ty1 + 2), x1, (WORD)(ty1 + 2 + ah), 0, HIT_LIST_DOWN);
    draw_frame(sx0, ty0, x1, ty1, PEN_RULE_SOFT);
    t0 = (WORD)(ty0 + span * app.list_top / app.n_entries);
    t1 = (WORD)(ty0 + span * (app.list_top + app.list_rows) / app.n_entries);
    if (t1 > ty1) t1 = ty1;
    draw_fill((WORD)(sx0 + 2), (WORD)(t0 + 1), (WORD)(x1 - 2), (WORD)(t1 - 1), PEN_TAB);
  }
}

static void list_scroll_to(int top) {
  int max = app.n_entries - app.list_rows;
  if (max < 0) max = 0;
  if (top > max) top = max;
  if (top < 0) top = 0;
  if (top != app.list_top) {
    app.list_top = top;
    page_draw();
  }
}

static void list_select(int i) {
  if (app.n_entries == 0) return;
  if (i < 0) i = 0;
  if (i >= app.n_entries) i = app.n_entries - 1;
  app.list_sel = i;
  if (i < app.list_top) app.list_top = i;
  if (i >= app.list_top + app.list_rows) app.list_top = i - app.list_rows + 1;
  page_draw();
}

static void list_open_selected(void) {
  if (app.list_sel >= 0 && app.list_sel < app.n_entries) {
    char path[PATH_MAX_LEN];
    strcpy(path, app.entries[app.list_sel].path);
    project_open_path(path);
  }
}

/* ---- project page */

static void field_latin1(const char *key, char *out, size_t size) {
  size_t len;
  const char *s = c64_text(app.project, key, &len);
  c64_to_latin1(s, len, out, size, 1);
}

static const char *string_of(struct Gadget *g) {
  return (const char *)((struct StringInfo *)g->SpecialInfo)->Buffer;
}

static void create_gadgets(void) {
  struct NewGadget ng;
  struct Gadget *g;
  int i, active = 0;
  const char *pid = c64_text(app.project, "palette", NULL);

  for (i = 0; i < C64_PALETTE_COUNT; i++) {
    palette_labels[i] = (STRPTR)c64_palettes[i].name;
    if (strcmp(c64_palettes[i].id, pid) == 0) active = i;
  }
  palette_labels[C64_PALETTE_COUNT] = NULL;

  field_latin1("name", field_seen[0], sizeof field_seen[0]);
  field_latin1("program", field_seen[1], sizeof field_seen[1]);
  field_latin1("dateDesigned", field_seen[2], sizeof field_seen[2]);

  g = CreateContext(&app.glist);
  memset(&ng, 0, sizeof ng);
  ng.ng_TextAttr = app.scr->Font;
  ng.ng_VisualInfo = app.vi;
  ng.ng_Height = lay.field_h;

  app.g_name = app.g_palette = NULL;
  if (!lay.narrow) {
    ng.ng_LeftEdge = lay.fx[F_NAME];
    ng.ng_TopEdge = lay.fy[F_NAME];
    ng.ng_Width = lay.fw[F_NAME];
    ng.ng_GadgetID = GID_NAME;
    app.g_name = g = CreateGadget(STRING_KIND, g, &ng, GTST_String,
                                  (ULONG)field_seen[0], GTST_MaxChars, 200, TAG_END);
  }

  ng.ng_LeftEdge = lay.fx[F_PROGRAM];
  ng.ng_TopEdge = lay.fy[F_PROGRAM];
  ng.ng_Width = lay.fw[F_PROGRAM];
  ng.ng_GadgetID = GID_PROGRAM;
  app.g_program = g = CreateGadget(STRING_KIND, g, &ng, GTST_String,
                                   (ULONG)field_seen[1], GTST_MaxChars, 200, TAG_END);

  ng.ng_LeftEdge = lay.fx[F_DATE];
  ng.ng_TopEdge = lay.fy[F_DATE];
  ng.ng_Width = lay.fw[F_DATE];
  ng.ng_GadgetID = GID_DATE;
  app.g_date = g = CreateGadget(STRING_KIND, g, &ng, GTST_String,
                                (ULONG)field_seen[2], GTST_MaxChars, 10, TAG_END);

  if (!lay.narrow) {
    ng.ng_LeftEdge = lay.fx[F_PALETTE];
    ng.ng_TopEdge = lay.fy[F_PALETTE];
    ng.ng_Width = lay.fw[F_PALETTE];
    ng.ng_GadgetID = GID_PALETTE;
    app.g_palette = g = CreateGadget(CYCLE_KIND, g, &ng, GTCY_Labels,
                                     (ULONG)palette_labels, GTCY_Active, active, TAG_END);
  }

  if (!g) {
    FreeGadgets(app.glist);
    app.glist = NULL;
    app.g_name = app.g_program = app.g_date = app.g_palette = NULL;
    set_status("Not enough memory for the page's gadgets");
    return;
  }
  AddGList(app.win, app.glist, (UWORD)~0, -1, NULL);
}

/* Reads the string gadgets into the project; marks it for autosave. */
static void sync_fields(void) {
  static const char *keys[3] = {"name", "program", "dateDesigned"};
  struct Gadget *gs[3];
  int i;
  /* only the project page has these fields (other pages have gadgets too) */
  if (!app.project || !app.glist || !app.g_program || !app.g_date) return;
  gs[0] = app.g_name;
  gs[1] = app.g_program;
  gs[2] = app.g_date;
  for (i = 0; i < 3; i++) {
    const char *now;
    if (!gs[i]) continue; /* the name, on low res screens: Project > Name... */
    now = string_of(gs[i]);
    char *utf8;
    int changed;
    if (strcmp(now, field_seen[i]) == 0) continue;
    if (i == 2 && now[0] && !c64_is_date(now)) continue; /* still typing */
    utf8 = c64_from_latin1(now);
    if (!utf8) return;
    changed = c64_project_set_text(app.project, keys[i], utf8);
    free(utf8);
    strcpy(field_seen[i], now);
    if (changed > 0) {
      app.dirty = 1;
      app.idle_ticks = 0;
      app.status[0] = 0;
    }
  }
}

static void wrap_text(WORD x0, WORD x1, WORD y, int max_lines, ULONG pen,
                      const char *s) {
  struct RastPort *rp = app.win->RPort;
  struct TextExtent te;
  WORD lh = line_height();
  int line;
  for (line = 0; line < max_lines && *s; line++) {
    size_t len = strcspn(s, "\n");
    ULONG fit = TextFit(rp, (STRPTR)s, len, &te, NULL, 1, (WORD)(x1 - x0),
                        rp->TxHeight + 1);
    if (fit < len) {
      ULONG cut = fit;
      while (cut > 0 && s[cut] != ' ') cut--;
      if (cut > 0) fit = cut;
    }
    if (line == max_lines - 1 && (fit < len || s[len])) {
      if (fit > 2) fit -= 2;
      SetAPen(rp, pen);
      Move(rp, x0, (WORD)(y + rp->TxBaseline));
      Text(rp, (STRPTR)s, fit);
      Text(rp, (STRPTR) "..", 2);
      return;
    }
    SetAPen(rp, pen);
    Move(rp, x0, (WORD)(y + rp->TxBaseline));
    Text(rp, (STRPTR)s, fit);
    s += fit;
    while (*s == ' ' || *s == '\n') s++;
    y = (WORD)(y + lh);
  }
}

/* Which of the columns (0 sprites, 1 chars, 2 maps) a hit base is. */
static int column_of(int hit_base) { return (hit_base - HIT_SPRITES) / 100; }

/* Each column as last drawn: the height under its heading and one item's
   height (a line, or a card with a picture). */
static WORD col_room[3], col_item_h[3];

/* Pages of a column: the first shows what fits above "more"; later ones
   have "previous" at the top as well (the last may need no "more"). */
static int column_shown(int col, int first, int n) {
  WORD nav = line_height(), room = (WORD)(col_room[col] - (first > 0 ? nav : 0));
  int k;
  /* in rows, not pixels: n can be huge (asset_clicked), and a long is 32 bits */
  if (n - first <= room / col_item_h[col]) return n - first;
  k = (room - nav) / col_item_h[col];
  return k < 1 ? 1 : k;
}

static WORD unit(void) { return (WORD)(app.tall ? 2 : 1); }

static WORD hwide(WORD h) {
  WORD w = (WORD)((LONG)h * app.aspect_x100 / 100);
  return w < 1 ? 1 : w;
}

/* A card's picture: the set's first sprites, or the charset's first chars. */
static WORD picture_h(int hit_base) {
  if (hit_base == HIT_SPRITES) return (WORD)(SPRITE_HEIGHT * unit() + 4);
  if (hit_base == HIT_CHARSETS) return (WORD)(16 * unit() + 4);
  return 0;
}

static void draw_picture(const JNode *a, int hit_base, WORD x0, WORD x1, WORD y) {
  WORD sx = hwide(unit()), sy = unit(), h = picture_h(hit_base);
  if (hit_base == HIT_SPRITES) {
    WORD w = (WORD)(SPRITE_WIDTH * sx);
    size_t i, n = c64_sprite_count(a);
    int k = (x1 - x0 - 2) / (w + 4);
    draw_fill(x0, y, x1, (WORD)(y + h - 1), PEN_C64(6));
    for (i = 0; i < n && (int)i < k; i++) {
      ws_sprite_image(a, c64_sprite_at(a, i), (WORD)(x0 + 2 + i * (w + 4)), (WORD)(y + 2), sx, sy, 1,
                      (ULONG)PEN_C64(6));
    }
  } else {
    WORD cw = (WORD)(8 * sx);
    int cols = (x1 - x0 - 4) / cw, r, c;
    size_t count = c64_char_count(a);
    draw_fill(x0, y, x1, (WORD)(y + h - 1),
              (ULONG)PEN_C64(c64_charset_register(a, SLOT_BACKGROUND)));
    for (r = 0; r < 2; r++) {
      for (c = 0; c < cols; c++) {
        size_t i = (size_t)(r * cols + c);
        if (i >= count) break;
        ws_char_image(a, i, 0, (WORD)(x0 + 2 + c * cw), (WORD)(y + 2 + r * 8 * sy), sx, sy);
      }
    }
  }
  draw_frame(x0, y, x1, (WORD)(y + h - 1), PEN_RULE);
}

static void draw_asset_column(WORD x0, WORD x1, WORD y, WORD y1, const char *title,
                              const char *list, int hit_base) {
  const JNode *items = j_get(app.project, list);
  WORD lh = line_height();
  size_t i, n = items ? items->u.arr.n : 0;
  char head[48], name[80], detail[48];
  int col = column_of(hit_base), *first = &app.asset_first[col];
  int cards = thumbnails_on() && picture_h(hit_base) > 0;
  int shown, row = 0;

  col_room[col] = (WORD)(y1 - y - lh - 4);
  col_item_h[col] = (WORD)(cards ? lh + picture_h(hit_base) + 6 : lh);
  if (*first >= (int)n) *first = 0;
  shown = column_shown(col, *first, (int)n);
  snprintf(head, sizeof head, "%s (%lu)", title, (unsigned long)n);
  draw_text_fit(x0, y, (WORD)(x1 - x0), PEN_TEXT, head);
  draw_hline(x0, x1, (WORD)(y + lh - 2), PEN_RULE_SOFT);
  y = (WORD)(y + lh + 2);
  if (*first > 0) {
    snprintf(detail, sizeof detail, "^ previous (%d)", *first);
    draw_text(x0, y, PEN_PRIMARY, detail);
    add_hit(x0, y, x1, (WORD)(y + lh - 1), hit_base + ASSET_BACK);
    y = (WORD)(y + lh);
  }
  for (i = (size_t)*first; i < n && row < shown; i++, row++) {
    const JNode *a = items->u.arr.items[i];
    size_t len;
    const char *s;
    s = c64_text(a, "name", &len);
    c64_to_latin1(s, len, name, sizeof name, 1);
    detail[0] = 0;
    if (hit_base == HIT_SPRITES) {
      const JNode *sp = j_get(a, "sprites"), *an = j_get(a, "animations");
      snprintf(detail, sizeof detail, "%lu spr%s",
               (unsigned long)(sp ? sp->u.arr.n : 0),
               an && an->type == J_ARRAY && an->u.arr.n ? " anim" : "");
    } else if (hit_base == HIT_CHARSETS) {
      const JNode *colors = j_get(a, "colors");
      const char *mode = c64_text(a, "mode", NULL);
      snprintf(detail, sizeof detail, "%s %lu",
               strcmp(mode, "multicolor") == 0 ? "MC"
               : strcmp(mode, "ecm") == 0      ? "ECM"
               : strcmp(mode, "bitmap") == 0   ? "BMP"
                                               : "HI",
               (unsigned long)(colors && colors->type == J_BYTES ? colors->u.bytes.n : 0));
    } else {
      long w = 0, h = 0;
      j_as_int(j_get(a, "width"), &w);
      j_as_int(j_get(a, "height"), &h);
      snprintf(detail, sizeof detail, "%ldx%ld", w, h);
    }
    if (x1 - x0 < text_width("MMMMMMMMMMMM")) detail[0] = 0; /* narrow: names only */
    {
      WORD dw = detail[0] ? text_width(detail) : -8;
      draw_text_fit(x0, y, (WORD)(x1 - x0 - dw - 8), PEN_TEXT,
                    name[0] ? name : "(unnamed)");
      draw_text((WORD)(x1 - dw), y, PEN_MUTED, detail);
    }
    if (cards) draw_picture(a, hit_base, x0, x1, (WORD)(y + lh));
    add_hit(x0, y, x1, (WORD)(y + col_item_h[col] - 1), hit_base + row);
    y = (WORD)(y + col_item_h[col]);
  }
  if (i < n) {
    snprintf(detail, sizeof detail, "+ %lu more", (unsigned long)(n - i));
    draw_text(x0, y, PEN_PRIMARY, detail);
    add_hit(x0, y, x1, (WORD)(y + lh - 1), hit_base + ASSET_MORE);
  }
}

static void draw_project(void) {
  WORD x0 = lay.x0, x1 = lay.x1, lh = line_height(), y, colw, i;
  char notes[512];
  size_t len;
  const char *s;

  draw_title(x0, x1, lay.y0, "PROJECT");
  draw_button(x1, (WORD)(lay.y0 - 3), "Save as...", 0, HIT_SAVE_AS);

  for (i = 0; i < 4; i++) {
    if (lay.narrow && (i == F_NAME || i == F_PALETTE)) continue;
    draw_text(lay.lx[i], (WORD)(lay.fy[i] + 3), PEN_MUTED, field_labels[lay.narrow][i]);
  }

  /* the palette's 16 colours */
  if (!lay.narrow) {
    WORD sw = (WORD)((x1 - lay.swatch_x) / 16);
    if (sw > 10) sw = 10;
    if (sw >= 3) {
      for (i = 0; i < 16; i++) {
        WORD bx = (WORD)(lay.swatch_x + i * sw);
        draw_fill(bx, lay.swatch_y, (WORD)(bx + sw - 2),
                  (WORD)(lay.swatch_y + lay.swatch_h - 1), PEN_C64(i));
      }
    }
  }

  y = lay.below_fields;
  /* The notes (also Project > Notes...) when the lists keep room for two
     thumbnails under them; short screens (NTSC) give that room to the lists. */
  if (!lay.narrow &&
      lay.status_y - (y + lh * 2 + 6) - lh - 4 >=
          (thumbnails_on() ? 2 * (lh + picture_h(HIT_SPRITES) + 6) : 4 * lh) + lh) {
    draw_text(x0, y, PEN_MUTED, "Notes");
    s = c64_text(app.project, "notes", &len);
    c64_to_latin1(s, len, notes, sizeof notes, 0);
    if (notes[0]) {
      wrap_text((WORD)(x0 + lay.label_w), x1, y, 2, PEN_TEXT, notes);
    } else {
      draw_text((WORD)(x0 + lay.label_w), y, PEN_RULE, "(none)");
    }
    y = (WORD)(y + lh * 2 + 6);
  }

  colw = (WORD)((x1 - x0 - 24) / 3);
  draw_asset_column(x0, (WORD)(x0 + colw), y, lay.status_y,
                    lay.narrow ? "SPRITES" : "SPRITE SETS", "spriteSets", HIT_SPRITES);
  draw_asset_column((WORD)(x0 + colw + 12), (WORD)(x0 + colw * 2 + 12), y,
                    lay.status_y, lay.narrow ? "CHARS" : "CHARSETS", "charsets",
                    HIT_CHARSETS);
  draw_asset_column((WORD)(x0 + colw * 2 + 24), x1, y, lay.status_y, "SCREENS",
                    "maps", HIT_MAPS);
}

/* ---- pages */

void page_leave(void) {
  if (app.page == PAGE_SPRITES) sprite_page_leave();
  if (app.page == PAGE_CHARS) char_page_leave();
  if (app.page == PAGE_MAP) map_page_leave();
  if (app.glist) {
    sync_fields();
    if (app.win) RemoveGList(app.win, app.glist, -1);
    FreeGadgets(app.glist);
    app.glist = NULL;
    app.g_name = app.g_program = app.g_date = app.g_palette = NULL;
  }
}

void page_draw(void) {
  if (app.page == PAGE_SPRITES) {
    ws_tip_forget();
    compute_layout(); /* the sheet and tabs */
    sprite_page_draw();
    return;
  }
  if (app.page == PAGE_CHARS) {
    ws_tip_forget();
    compute_layout();
    char_page_draw();
    return;
  }
  if (app.page == PAGE_MAP) {
    ws_tip_forget();
    compute_layout();
    map_page_draw();
    return;
  }
  compute_layout();
  if (app.page == PAGE_LIST) draw_list();
  else draw_project();
  draw_status();
  if (app.glist) {
    RefreshGList(app.glist, app.win, NULL, -1);
    GT_RefreshWindow(app.win, NULL);
  }
}

void page_show(PageId page) {
  if (app.page == PAGE_SPRITES && page != PAGE_SPRITES) app.sv.anim_edit = 0;
  page_leave();
  if (page != PAGE_LIST && !app.project) page = PAGE_LIST;
  if (page == PAGE_SPRITES && c64_count(app.project, "spriteSets") == 0) page = PAGE_PROJECT;
  if (page == PAGE_CHARS && c64_count(app.project, "charsets") == 0) page = PAGE_PROJECT;
  if (page == PAGE_MAP && c64_count(app.project, "maps") == 0) page = PAGE_PROJECT;
  app.page = page;
  /* the screen's title bar names the worksheet */
  SetWindowTitles(app.win, (UBYTE *)~0,
                  (UBYTE *)(page == PAGE_SPRITES ? APP_NAME " - Sprite Worksheet"
                            : page == PAGE_CHARS ? APP_NAME " - Character Worksheet"
                            : page == PAGE_MAP   ? APP_NAME " - Screen Worksheet"
                                                 : APP_NAME));
  if (page == PAGE_SPRITES || page == PAGE_CHARS || page == PAGE_MAP) compute_layout();
  if (page == PAGE_SPRITES) {
    sprite_page_show();
    menus_update();
    return;
  }
  if (page == PAGE_CHARS) {
    char_page_show();
    menus_update();
    return;
  }
  if (page == PAGE_MAP) {
    map_page_show();
    menus_update();
    return;
  }
  compute_layout();
  if (page == PAGE_PROJECT) create_gadgets();
  page_draw();
  menus_update();
}

/* Reading project i of n: on the splash while starting, else the status line. */
static void scan_progress(int i, int n, const char *path, ULONG permille) {
  static int last = -1;
  char name[48], t[80];
  const char *file = (const char *)FilePart((STRPTR)path);
  size_t len = strlen(file);
  if (splash_active()) splash_progress(permille);
  if (i == last && permille < 1000) return;
  last = permille >= 1000 ? -1 : i;
  if (permille >= 1000) {
    if (splash_active()) splash_status("Ready");
    return;
  }
  if (len > 7 && strcmp(file + len - 7, ".c64pad") == 0) len -= 7;
  c64_to_latin1(file, len, name, sizeof name, 1);
  snprintf(t, sizeof t, "Reading %s (%d of %d)", name, i + 1, n);
  if (splash_active()) splash_status(t);
  else set_status(t);
}

static void show_list(void) {
  if (app.project && app.dirty) project_save_now();
  page_leave();
  if (!splash_active()) set_status("Reading the projects drawer...");
  projects_scan(scan_progress);
  splash_wait();
  splash_end();
  app.status[0] = 0;
  /* select the open project, if it is in the list */
  if (app.project) {
    int i;
    for (i = 0; i < app.n_entries; i++) {
      if (Stricmp_like(app.entries[i].path, app.project_path) == 0) app.list_sel = i;
    }
  }
  page_show(PAGE_LIST);
  if (app.list_sel >= app.list_rows) list_select(app.list_sel);
}

static void asset_clicked(int hit) {
  int base = hit >= HIT_MAPS ? HIT_MAPS : hit >= HIT_CHARSETS ? HIT_CHARSETS : HIT_SPRITES;
  int col = column_of(base), row = hit - base, *first = &app.asset_first[col];
  if (row == ASSET_MORE || row == ASSET_BACK) {
    /* a list long enough to need "more" on every page */
    if (row == ASSET_MORE) {
      *first += column_shown(col, *first, 30000);
    } else {
      /* back a middle page; the first page holds a little more */
      *first -= column_shown(col, 1, 30000);
      if (*first < column_shown(col, 0, 30000)) *first = 0;
    }
    page_draw();
    return;
  }
  row += *first;
  if (base == HIT_MAPS) open_map(row);
  else if (base == HIT_CHARSETS) open_charset(row);
  else open_sprite_set(row);
}

void open_sprite_set(int index) {
  if (!app.project || index < 0 || (size_t)index >= c64_count(app.project, "spriteSets")) {
    return;
  }
  if (index != app.sv.set) {
    app.sv.set = index;
    app.sv.sprite = 0;
    app.sv.strip_top = 0;
    app.sv.anim = -1;
    app.sv.playing = 0;
    app.sv.anim_edit = 0;
  }
  page_show(PAGE_SPRITES);
}

/* Makes `index` the Character Worksheet's charset (as it was, if it is
   already); 0 if there is no such charset. */
static int open_charset_prepare(int index) {
  if (!app.project || index < 0 || (size_t)index >= c64_count(app.project, "charsets")) return 0;
  if (index != app.cv.cs) {
    app.cv.cs = index;
    app.cv.sel = 0;
    app.cv.sheet_top = 0;
    app.cv.ecm_target = -1;
  }
  return 1;
}

void open_charset(int index) {
  if (open_charset_prepare(index)) page_show(PAGE_CHARS);
}

void open_map(int index) {
  if (!app.project || index < 0 || (size_t)index >= c64_count(app.project, "maps")) return;
  if (index != app.mv.map) {
    app.mv.map = index;
    free(app.mv.blk); /* a block brush belongs to its map's charset */
    app.mv.blk = NULL;
    app.mv.vx = app.mv.vy = 0;
    app.mv.has_sel = 0;
    app.mv.sheet_top = 0;
  }
  page_show(PAGE_MAP);
}

static int tab_charset(void);

/* CHARS from a screen: its charset, on the char the screen paints with
   (ECM: the char, whichever background it is painted on). A block brush
   leaves the last char selected, as in the app. */
static void open_charset_on_brush(void) {
  int index = tab_charset(), code = app.mv.brush;
  const JNode *list = j_get(app.project, "charsets"), *cs;
  if (!open_charset_prepare(index)) return;
  cs = list->u.arr.items[index];
  if (!app.mv.blk && code >= 0 && (size_t)(c64_charset_mode(cs) == CS_ECM ? code & 63 : code) < c64_char_count(cs)) {
    app.cv.sel = c64_charset_mode(cs) == CS_ECM ? code & 63 : code;
    char_page_reveal_selection();
  }
  page_show(PAGE_CHARS);
}

/* The side tabs follow what is being edited, as in the app: CHARS from a
   screen opens that screen's charset, SCREEN from a charset a screen using
   it (the last one opened if it does); otherwise the last one opened. */
static int tab_charset(void) {
  const JNode *list = j_get(app.project, "charsets"), *cs;
  size_t i;
  if (app.page != PAGE_MAP || app.mv.map < 0 || !list || list->type != J_ARRAY) return app.cv.cs;
  cs = c64_map_charset(app.project, c64_map_at(app.project, (size_t)app.mv.map));
  for (i = 0; cs && i < list->u.arr.n; i++) {
    if (list->u.arr.items[i] == cs) return (int)i;
  }
  return app.cv.cs;
}

static int tab_map(void) {
  const JNode *list = j_get(app.project, "charsets"), *cs;
  size_t i, n = c64_count(app.project, "maps");
  if (app.page != PAGE_CHARS || app.cv.cs < 0 || !list || list->type != J_ARRAY ||
      (size_t)app.cv.cs >= list->u.arr.n) {
    return app.mv.map;
  }
  cs = list->u.arr.items[app.cv.cs];
  if (app.mv.map >= 0 && (size_t)app.mv.map < n &&
      c64_map_charset(app.project, c64_map_at(app.project, (size_t)app.mv.map)) == cs) {
    return app.mv.map;
  }
  for (i = 0; i < n; i++) {
    if (c64_map_charset(app.project, c64_map_at(app.project, i)) == cs) return (int)i;
  }
  return app.mv.map;
}

void page_click(WORD x, WORD y, ULONG secs, ULONG micros) {
  int hit = hit_at(x, y);
  switch (hit) {
    case 0:
      return;
    case HIT_NEW:
      project_new();
      return;
    case HIT_OPEN:
      project_open_requester();
      return;
    case HIT_SAVE_AS:
      project_save_as();
      return;
    case HIT_TAB_PROJECTS:
      show_list();
      return;
    case HIT_TAB_PROJECT:
      page_show(PAGE_PROJECT);
      return;
    case HIT_TAB_SPRITES:
      open_sprite_set(app.sv.set);
      return;
    case HIT_TAB_CHARS:
      if (app.page == PAGE_MAP) {
        open_charset_on_brush();
        return;
      }
      open_charset(tab_charset());
      return;
    case HIT_TAB_SCREEN:
      open_map(tab_map());
      return;
    case HIT_LIST_UP:
      list_scroll_to(app.list_top - app.list_rows + 1);
      return;
    case HIT_LIST_DOWN:
      list_scroll_to(app.list_top + app.list_rows - 1);
      return;
  }
  if (hit >= HIT_SPRITES) {
    asset_clicked(hit);
    return;
  }
  if (hit >= HIT_ROW) {
    int i = app.list_top + (hit - HIT_ROW);
    int again = i == app.click_row &&
                DoubleClick(app.click_secs, app.click_micros, secs, micros);
    app.click_row = again ? -1 : i;
    app.click_secs = secs;
    app.click_micros = micros;
    if (i != app.list_sel) list_select(i);
    if (again) list_open_selected();
  }
}

void page_button(UWORD code, WORD x, WORD y, ULONG secs, ULONG micros) {
  if (app.page == PAGE_SPRITES || app.page == PAGE_CHARS || app.page == PAGE_MAP) {
    if (app.page == PAGE_SPRITES) sprite_page_button(code, x, y);
    else if (app.page == PAGE_CHARS) char_page_button(code, x, y);
    else map_page_button(code, x, y);
    if (code == SELECTDOWN && hit_at(x, y) < HIT_SHEET) page_click(x, y, secs, micros);
  } else if (code == SELECTDOWN) {
    page_click(x, y, secs, micros);
  }
}

void page_move(WORD x, WORD y) {
  if (app.page == PAGE_SPRITES) sprite_page_move(x, y);
  else if (app.page == PAGE_CHARS) char_page_move(x, y);
  else if (app.page == PAGE_MAP) map_page_move(x, y);
}

void page_key(UWORD raw, UWORD qual) {
  int step = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? app.list_rows : 1;
  if (app.page == PAGE_SPRITES) {
    sprite_page_key(raw, qual);
    return;
  }
  if (app.page == PAGE_CHARS) {
    char_page_key(raw, qual);
    return;
  }
  if (app.page == PAGE_MAP) {
    map_page_key(raw, qual);
    return;
  }
  if (app.page != PAGE_LIST) return;
  switch (raw) {
    case RAW_UP: list_select(app.list_sel - step); break;
    case RAW_DOWN: list_select(app.list_sel + step); break;
    case RAW_WHEEL_UP: list_scroll_to(app.list_top - 3); break;
    case RAW_WHEEL_DOWN: list_scroll_to(app.list_top + 3); break;
    case RAW_RETURN: list_open_selected(); break;
  }
}

void page_gadget(struct Gadget *g, UWORD code) {
  if (!app.project) return;
  if (app.page == PAGE_SPRITES) {
    sprite_page_gadget(g, code);
    return;
  }
  if (g->GadgetID == GID_PALETTE) {
    project_choose_palette(code);
    return;
  }
  sync_fields();
  if (g->GadgetID == GID_DATE) {
    const char *now = string_of(g);
    if (now[0] && !c64_is_date(now)) {
      set_status("The date must be YYYY-MM-DD, e.g. 2026-12-12.");
      return;
    }
  }
  draw_status();
}

/* ---- Project > Name..., Notes... and Palette */

static void project_changed(void) {
  app.dirty = 1;
  app.idle_ticks = 0;
  app.status[0] = 0;
}

void project_choose_palette(int index) {
  if (!app.project || index < 0 || index >= C64_PALETTE_COUNT) return;
  if (c64_project_set_palette(app.project, c64_palettes[index].id) > 0) {
    screen_set_palette(&c64_palettes[index]);
    project_changed();
    if (app.g_palette) GT_SetGadgetAttrs(app.g_palette, app.win, NULL, GTCY_Active, index, TAG_END);
    /* the pages draw in the palette's pens: they change colour by themselves */
    draw_status();
  }
}

void project_edit_name(void) {
  char buf[256];
  char *utf8;
  if (!app.project) return;
  sync_fields();
  field_latin1("name", buf, sizeof buf);
  if (prompt_text("Project name", "Name", buf, 201, 0) != 1) return;
  utf8 = c64_from_latin1(buf);
  if (!utf8) return;
  if (c64_project_set_text(app.project, "name", utf8) > 0) {
    project_changed();
    strcpy(field_seen[0], buf);
    if (app.g_name) GT_SetGadgetAttrs(app.g_name, app.win, NULL, GTST_String, (ULONG)buf, TAG_END);
    set_status("Project renamed.");
  }
  free(utf8);
}

/* The notes may hold line breaks; the prompt is one line, so they only
   become spaces when the notes are changed. */
void project_edit_notes(void) {
  char was[1024], buf[1024];
  char *utf8;
  size_t len;
  const char *s;
  if (!app.project) return;
  s = c64_text(app.project, "notes", &len);
  if (c64_to_latin1(s, len, was, sizeof was, 1) >= sizeof was - 1) {
    message("These notes are too long to edit here: edit them in the tablet or desktop app.");
    return;
  }
  strcpy(buf, was);
  if (prompt_text("Project notes", "Notes", buf, sizeof buf, 1) != 1 || strcmp(buf, was) == 0) return;
  utf8 = c64_from_latin1(buf);
  if (!utf8) return;
  if (c64_project_set_text(app.project, "notes", utf8) > 0) {
    project_changed();
    if (app.page == PAGE_PROJECT) page_draw();
    set_status(buf[0] ? "Notes saved." : "Notes cleared.");
  }
  free(utf8);
}

void page_tick(void) {
  int was_dirty = app.dirty;
  if (!app.project) return;
  if (app.page == PAGE_SPRITES) sprite_page_tick();
  else if (app.page == PAGE_CHARS) char_page_tick();
  else if (app.page == PAGE_MAP) map_page_tick();
  else sync_fields();
  if (app.dirty && !was_dirty && app.page != PAGE_LIST) draw_status();
  if (!app.dirty) return;
  if (app.prefs.autosave && ++app.idle_ticks >= AUTOSAVE_TICKS) project_save_now();
}

/* ---- opening and saving */

/* projects drawer/<name>.c64pad, unique unless it is the current file. */
static void drawer_path_for(const char *name, char *out) {
  char base[FILE_BASE_MAX + 1], file[64], trimmed[FILE_BASE_MAX + 1];
  int k;
  c64_file_base(name, base, FILE_BASE_MAX);
  for (k = 1; k < 100; k++) {
    if (k == 1) {
      snprintf(file, sizeof file, "%s%s", base, PROJECT_FILE_EXTENSION);
    } else {
      int room = FILE_BASE_MAX - (k < 10 ? 2 : 3);
      snprintf(trimmed, sizeof trimmed, "%.*s", room, base);
      snprintf(file, sizeof file, "%s %d%s", trimmed, k, PROJECT_FILE_EXTENSION);
    }
    path_join(out, app.prefs.projects_dir, file);
    if (Stricmp_like(out, app.project_path) == 0 || !file_exists(out)) return;
  }
}

int project_save_now(void) {
  char iso[25], target[PATH_MAX_LEN], msg[PATH_MAX_LEN + 40];
  char *text;
  size_t len;
  int ok;
  if (!app.project) return 1;
  sync_fields();
  iso_now(iso);
  c64_project_touch(app.project, iso);
  text = c64_project_save(app.project, &len);
  if (!text) {
    app.idle_ticks = RETRY_TICKS;
    set_status("Not enough memory to save; will try again.");
    return 0;
  }
  if (app.in_drawer || !app.project_path[0]) {
    drawer_path_for(c64_text(app.project, "name", NULL), target);
  } else {
    strcpy(target, app.project_path);
  }
  ok = file_write_safely(target, text, len, app.project_path[0] ? app.project_path : NULL);
  free(text);
  if (!ok) {
    app.idle_ticks = RETRY_TICKS;
    snprintf(msg, sizeof msg, "Could not save %s; will try again.", target);
    set_status(msg);
    return 0;
  }
  project_icon_saved(target, app.project_path);
  if (!app.project_path[0]) app.in_drawer = 1;
  strcpy(app.project_path, target);
  app.dirty = 0;
  app.idle_ticks = 0;
  app.status[0] = 0;
  if (app.win && app.page != PAGE_LIST) draw_status();
  return 1;
}

/* Before closing the project: with autosave it is saved; without, the user
   chooses. Returns 0 to keep it open. */
int project_flush(void) {
  if (!app.project || !app.dirty) return 1;
  if (!app.prefs.autosave) {
    char name[48], msg[120];
    c64_to_latin1(c64_text(app.project, "name", NULL), strlen(c64_text(app.project, "name", NULL)),
                  name, sizeof name, 1);
    snprintf(msg, sizeof msg, "Save the changes to \"%s\"?", name);
    switch (ask(msg, "Save|Don't save|Cancel")) {
      case 1: break;
      case 2: return 1;
      default: return 0;
    }
  }
  if (project_save_now()) return 1;
  return ask("This project could not be saved.\nLose the latest changes?", "Keep it open|Lose changes") == 0;
}

void project_close(void) {
  if (!project_flush()) return;
  page_leave();
  j_free(app.project);
  app.project = NULL;
  app.project_path[0] = 0;
  app.dirty = 0;
  undo_clear(&app.undo);
  sprite_view_reset();
  char_view_reset();
  map_view_reset();
  memset(app.asset_first, 0, sizeof app.asset_first);
  screen_set_palette(c64_palette_find(NULL));
  show_list();
}

static void project_adopt(JNode *p, const char *path) {
  undo_clear(&app.undo);
  sprite_view_reset();
  char_view_reset();
  map_view_reset();
  memset(app.asset_first, 0, sizeof app.asset_first);
  app.project = p;
  strncpy(app.project_path, path, PATH_MAX_LEN - 1);
  app.project_path[PATH_MAX_LEN - 1] = 0;
  app.in_drawer = path[0] ? same_drawer(path, app.prefs.projects_dir) : 1;
  app.dirty = 0;
  app.idle_ticks = 0;
  app.status[0] = 0;
  screen_set_palette(c64_palette_find(c64_text(p, "palette", NULL)));
}

void project_new(void) {
  char iso[25];
  JNode *p;
  if (!free_limit_ok(projects_count(), "projects")) return;
  if (!project_flush()) return;
  page_leave();
  j_free(app.project);
  app.project = NULL;
  iso_now(iso);
  p = c64_project_new("Untitled project", iso);
  if (!p) {
    message("Not enough memory for a new project.");
    show_list();
    return;
  }
  project_adopt(p, "");
  app.dirty = 1;
  project_save_now();
  page_show(PAGE_PROJECT);
  set_status("Type a name for the project; it saves as you go.");
  if (app.g_name) ActivateGadget(app.g_name, app.win, NULL);
}

/* ---- the load progress bar, in the status line */

static WORD bar_x0, bar_x1, bar_drawn;

static void bar_begin(const char *path) {
  WORD y = lay.status_y, w = (WORD)((lay.x1 - lay.x0) / 2), tw;
  char name[64], label[80];
  const char *file = (const char *)FilePart((STRPTR)path);
  size_t n = strlen(file);
  if (n > 7 && strcmp(file + n - 7, ".c64pad") == 0) n -= 7;
  c64_to_latin1(file, n, name, sizeof name, 1);
  snprintf(label, sizeof label, "Opening %s", name);
  draw_fill(lay.x0, (WORD)(y - 2), lay.x1, lay.y1, PEN_PAPER);
  tw = text_width(label);
  if (tw > w / 2) tw = (WORD)(w / 2);
  draw_text_fit(lay.x0, y, tw, PEN_MUTED, label);
  bar_x0 = (WORD)(lay.x0 + tw + 8);
  bar_x1 = (WORD)(lay.x0 + w);
  if (bar_x1 < bar_x0 + 20) bar_x1 = (WORD)(bar_x0 + 20);
  draw_frame(bar_x0, (WORD)(y + 1), bar_x1, (WORD)(y + app.win->RPort->TxHeight - 1), PEN_RULE);
  bar_drawn = 0;
}

/* permille of the whole job */
static void bar_at(ULONG permille) {
  WORD inner = (WORD)(bar_x1 - bar_x0 - 3), w;
  if (permille > 1000) permille = 1000;
  w = (WORD)((ULONG)inner * permille / 1000);
  if (w <= bar_drawn) return;
  draw_fill((WORD)(bar_x0 + 2 + bar_drawn), (WORD)(lay.status_y + 3), (WORD)(bar_x0 + 1 + w),
            (WORD)(lay.status_y + app.win->RPort->TxHeight - 3), PEN_PRIMARY);
  bar_drawn = w;
}

/* Reading the file is quick next to parsing it: 0-15%, then 15-100%. */
static void read_progress(size_t done, size_t total) {
  if (total) bar_at((ULONG)(done / 64) * 150 / (ULONG)(total / 64 + 1));
}

static void parse_progress(size_t done, size_t total) {
  if (total) bar_at(150 + (ULONG)(done / 64) * 850 / (ULONG)(total / 64 + 1));
}

void project_open_path(const char *path) {
  size_t len;
  char *text, err[200];
  JNode *p = NULL;
  int st;
  if (!project_flush()) return;
  bar_begin(path);
  text = file_read_progress(path, &len, read_progress);
  if (!text) {
    draw_status();
    message("Could not read that file.");
    return;
  }
  if (AvailMem(MEMF_ANY | MEMF_LARGEST) < len * 2 + 65536) {
    free(text);
    draw_status();
    message("Not enough memory to open this project.");
    return;
  }
  j_progress = parse_progress;
  st = c64_project_load(text, len, &p, err, sizeof err);
  j_progress = NULL;
  if (st != MODEL_OK) {
    free(text);
    draw_status();
    message(err);
    return;
  }
  free(text);
  page_leave();
  j_free(app.project);
  project_adopt(p, path);
  page_show(PAGE_PROJECT);
}

static int file_requester(int save, const char *title, char *out) {
  struct Library *AslBase = OpenLibrary((STRPTR) "asl.library", 38);
  struct FileRequester *fr;
  char drawer[PATH_MAX_LEN], file[108];
  int ok = 0;
  if (!AslBase) {
    message("This needs asl.library 38 or newer.");
    return 0;
  }
  strcpy(drawer, app.prefs.projects_dir);
  file[0] = 0;
  if (save && app.project_path[0]) {
    strcpy(drawer, app.project_path);
    *PathPart((STRPTR)drawer) = 0;
    strncpy(file, (const char *)FilePart((STRPTR)app.project_path), sizeof file - 1);
    file[sizeof file - 1] = 0;
  }
  fr = AllocAslRequestTags(
      ASL_FileRequest, ASLFR_Screen, (ULONG)app.scr, ASLFR_TitleText, (ULONG)title,
      ASLFR_InitialDrawer, (ULONG)drawer, ASLFR_InitialFile, (ULONG)file,
      ASLFR_InitialPattern, (ULONG) "#?.c64pad", ASLFR_DoPatterns, TRUE,
      ASLFR_DoSaveMode, save ? TRUE : FALSE, ASLFR_RejectIcons, TRUE, TAG_END);
  if (fr && AslRequest(fr, NULL) && fr->fr_File[0]) {
    strncpy(out, (const char *)fr->fr_Drawer, PATH_MAX_LEN - 1);
    out[PATH_MAX_LEN - 1] = 0;
    AddPart((STRPTR)out, fr->fr_File, PATH_MAX_LEN);
    ok = 1;
  }
  if (fr) FreeAslRequest(fr);
  CloseLibrary(AslBase);
  return ok;
}

void project_open_requester(void) {
  char path[PATH_MAX_LEN];
  if (file_requester(0, "Open a C64-Pad project", path)) project_open_path(path);
}

void project_save_as(void) {
  char path[PATH_MAX_LEN], iso[25];
  char *text;
  size_t len, n;
  if (!app.project) return;
  if (!file_requester(1, "Save the project as", path)) return;
  n = strlen(path);
  if (n < 7 || Stricmp_like(path + n - 7, PROJECT_FILE_EXTENSION) != 0) {
    if (n + 8 >= PATH_MAX_LEN) return;
    strcat(path, PROJECT_FILE_EXTENSION);
  }
  if (Stricmp_like(path, app.project_path) != 0 && file_exists(path) &&
      ask("A file with that name exists.\nReplace it?", "Replace|Cancel") != 1) {
    return;
  }
  /* a new file in the projects drawer is one more project */
  if (!file_exists(path) && same_drawer(path, app.prefs.projects_dir) &&
      !free_limit_ok(projects_count(), "projects")) {
    return;
  }
  sync_fields();
  iso_now(iso);
  c64_project_touch(app.project, iso);
  text = c64_project_save(app.project, &len);
  if (!text || !file_write_safely(path, text, len, NULL)) {
    free(text);
    message("Could not save the project there.");
    return;
  }
  free(text);
  project_icon_saved(path, NULL);
  /* Carry on editing the new copy, as Save As does. */
  strcpy(app.project_path, path);
  app.in_drawer = same_drawer(path, app.prefs.projects_dir);
  app.dirty = 0;
  set_status("Saved. Changes now go to the new copy.");
}

void choose_projects_dir(void) {
  struct Library *AslBase = OpenLibrary((STRPTR) "asl.library", 38);
  struct FileRequester *fr;
  if (!AslBase) {
    message("This needs asl.library 38 or newer.");
    return;
  }
  fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_Screen, (ULONG)app.scr,
                           ASLFR_TitleText, (ULONG) "Drawer for C64-Pad projects",
                           ASLFR_InitialDrawer, (ULONG)app.prefs.projects_dir,
                           ASLFR_DrawersOnly, TRUE, TAG_END);
  if (fr && AslRequest(fr, NULL) && fr->fr_Drawer[0]) {
    strncpy(app.prefs.projects_dir, (const char *)fr->fr_Drawer, PREFS_PATH_MAX - 1);
    app.prefs.projects_dir[PREFS_PATH_MAX - 1] = 0;
    prefs_save();
    if (app.project) app.in_drawer = same_drawer(app.project_path, app.prefs.projects_dir);
    if (app.page == PAGE_LIST) show_list();
  }
  if (fr) FreeAslRequest(fr);
  CloseLibrary(AslBase);
}

void show_projects(void) { show_list(); }

#if !EDITION_PRO
static void pro_message(const char *headline) {
  char t[600];
  snprintf(t, sizeof t,
           "%s\n\n"
           "Pro adds the SpritePad, CharPad and Koala exports,\n"
           "the CharPad and Koala imports, tracing paper, bitmap\n"
           "charsets past 256 tiles, and no limit on projects,\n"
           "sprite sets, charsets and screens.\n\n"
           "Free draws, saves and opens up to %d projects, with\n"
           "up to %d each of sprite sets, charsets and screens,\n"
           "and exports KickAss programs and raw .bin files.\n"
           "Projects are the same files in both.",
           headline, FREE_LIMIT, FREE_LIMIT);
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
  snprintf(t, sizeof t, "C64-Pad Free holds %d %s.\nMore come with C64-Pad Pro.", FREE_LIMIT, what);
  pro_message(t);
  return 0;
#endif
}
