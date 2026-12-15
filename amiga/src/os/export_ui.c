/*
 * Project > Export... and the imports (Project > Import CharPad project /
 * Koala picture). Export works on what the worksheet shows: the sprite set,
 * the charset or the map, with the app's formats and options (no PNG). The
 * files come from core/export.c, byte for byte the app's; this file only
 * asks where they go.
 *
 * Two things the app doesn't have: KickAss with ".bin imports" can save the
 * .bin files it imports alongside (the app saves each from its own tab),
 * and file names are kept to 30 characters for FFS.
 */
#include <dos/dos.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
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

#include "core/charmap.h"
#include "core/charset.h"
#include "core/export.h"
#include "core/import.h"
#include "core/model.h"
#include "core/sprites.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"

enum Kind { K_SPRITES, K_CHARSET, K_MAP };

enum Format {
  F_SP_BIN,
  F_SP_ASM,
  F_SP_SPD,
  F_CH_CHARS,
  F_CH_COLOURS,
  F_CH_SCREEN,
  F_CH_ATTRS,
  F_CH_ASM,
  F_MAP,
  F_MAP_HI,
  F_MAP_COLOURS,
  F_MAP_SCREEN,
  F_MAP_KOALA,
  F_MAP_ATTRS,
  F_MAP_ASM,
  F_MAP_CTM
};

enum {
  GID_FORMAT = 1,
  GID_RANGE,
  GID_FROM,
  GID_TO,
  GID_PAD,
  GID_STYLE,
  GID_ALSO,
  GID_COLOURS,
  GID_ATTRS,
  GID_CHARSET,
  GID_KX,
  GID_KY,
  GID_MAP,
  GID_OK,
  GID_CANCEL
};

#define MAX_FORMATS 9
#define ABOUT_LINES 4
#define BASE_MAX 64

typedef struct Ex {
  int kind;
  const JNode *asset, *cs; /* cs: the charset (a map's own) */
  int fmts[MAX_FORMATS];
  STRPTR labels[MAX_FORMATS + 1];
  int n_fmts, fi;
  /* sprites */
  int range; /* 0 all, 1 current, 2 from..to */
  long from, to, current, last;
  int pad;
  STRPTR range_labels[4];
  char all_label[24], cur_label[24];
  /* KickAss */
  int style, also_bins;
  int colours, attributes, charset;
  /* Koala */
  long kx, ky;
  int big;
  char base[BASE_MAX];    /* project-asset, for default names */
  char cs_base[BASE_MAX]; /* project-charset (a map's charset .bin) */
  char about[ABOUT_LINES][96];
  struct Gadget *g_from, *g_to, *g_kx, *g_ky;
} Ex;

static Ex E;
static char last_drawer[PATH_MAX_LEN];

static int fmt(void) { return E.fmts[E.fi]; }

static int bitmap_cs(void) { return c64_charset_mode(E.cs) == CS_BITMAP; }

/* ---- names */

static const char *name_of(const JNode *n) {
  const JNode *nm = j_get(n, "name");
  return nm && nm->type == J_STRING ? nm->u.text.s : "";
}

/* safe(project)-safe(asset) */
static void base_name(const JNode *asset, char *out) {
  char a[BASE_MAX], b[BASE_MAX];
  c64_safe_file_name(name_of(app.project), a, sizeof a);
  c64_safe_file_name(name_of(asset), b, sizeof b);
  snprintf(out, BASE_MAX, "%.31s-%.31s", a, b);
}

/* base + ext, the base cut so the name fits FFS's 30 characters. */
static void file_name(const char *base, const char *ext, char *out, size_t size) {
  size_t keep = strlen(base), room = FFS_NAME_MAX - strlen(ext);
  if (keep > room) keep = room;
  snprintf(out, size, "%.*s%s", (int)keep, base, ext);
}

static const char *extension(int f) {
  switch (f) {
    case F_SP_BIN: return ".bin";
    case F_SP_ASM:
    case F_CH_ASM:
    case F_MAP_ASM: return ".asm";
    case F_SP_SPD: return ".spd";
    case F_CH_CHARS: return "-chars.bin";
    case F_CH_COLOURS:
    case F_MAP_COLOURS: return "-colours.bin";
    case F_CH_SCREEN:
    case F_MAP_SCREEN: return "-screen.bin";
    case F_CH_ATTRS:
    case F_MAP_ATTRS: return "-attributes.bin";
    case F_MAP: return c64_charset_wide_tiles(E.cs) ? "-map-lo.bin" : "-map.bin";
    case F_MAP_HI: return "-map-hi.bin";
    case F_MAP_KOALA: return ".kla";
    case F_MAP_CTM: return ".ctm";
  }
  return ".bin";
}

/* ---- what each format is (the app's texts) */

static void about_text(char *out, size_t size) {
  long tables = 0;
  int bitmap = E.cs && bitmap_cs(), wide = E.cs && c64_charset_wide_tiles(E.cs);
  long w = E.kind == K_MAP ? c64_map_width(E.asset) : 0;
  if (E.cs) tables = (long)c64_code_count(E.cs);
  if (E.cs && c64_charset_mode(E.cs) != CS_BITMAP) tables = 256;
  switch (fmt()) {
    case F_SP_BIN: snprintf(out, size, "Raw bytes, 64 per sprite, ready for KickAssembler's .import binary."); break;
    case F_SP_ASM:
      snprintf(out, size, "%s",
               E.style == 0 ? "A KickAssembler program that shows the sprites (8 at a time): labelled .byte rows "
                              "with a picture of each row."
                            : "A KickAssembler program that imports the sprites .bin and shows the sprites (8 at "
                              "a time).");
      break;
    case F_SP_SPD: snprintf(out, size, "SpritePad .spd (version 1, readable by every SpritePad). Whole set."); break;
    case F_CH_CHARS:
      snprintf(out, size, "The charset as the VIC reads it, 8 bytes per char%s. Load it on a $800 boundary.",
               c64_charset_mode(E.cs) == CS_ECM ? " (ECM: the 64 shapes)" : "");
      break;
    case F_CH_COLOURS:
      if (bitmap) {
        snprintf(out, size,
                 "Colour RAM value (the colour of 11) for each tile 0-%ld: a lookup table for filling $D800.",
                 tables - 1);
      } else {
        snprintf(out, size,
                 "Colour RAM value for each screen code 0-255 (multicolour chars have bit 3 set): a lookup "
                 "table for filling $D800.");
      }
      break;
    case F_CH_SCREEN:
      snprintf(out, size,
               "Screen RAM value for each tile 0-%ld: the colour of 01 in the high nibble, of 10 in the low one.",
               tables - 1);
      break;
    case F_CH_ATTRS:
      snprintf(out, size,
               "Attribute (0-15, 0 = none) for each %s 0-%ld: a lookup table for game code (solid, ladder, ...).",
               bitmap ? "tile" : "screen code", tables - 1);
      break;
    case F_CH_ASM:
      if (E.style == 0) {
        snprintf(out, size, "A KickAssembler program that shows the charset: its register values, chars and colours%s as data.",
                 c64_charset_has_attributes(E.cs) ? ", attributes and attribute names" : "");
      } else {
        snprintf(out, size, "A KickAssembler program that imports the .bin files and shows the charset.");
      }
      break;
    case F_MAP:
      if (wide) {
        snprintf(out, size,
                 "The low byte of each cell's tile number, row by row (%ld per row). The charset has more than "
                 "256 tiles: save Screen hi too; tile = lo + hi \327 256.",
                 w);
      } else {
        snprintf(out, size, "%s, one byte per cell, row by row (%ld per row).",
                 bitmap ? "Tile (char) numbers" : "Screen codes", w);
      }
      break;
    case F_MAP_HI:
      snprintf(out, size,
               "The high byte of each cell's tile number (0-3), row by row like Screen lo; tile = lo + hi \327 256.");
      break;
    case F_MAP_COLOURS:
      snprintf(out, size, "%s",
               bitmap ? "Colour RAM (the colour of 11) for every cell, its own or its tile's. Copy a screen's "
                        "worth to $D800."
                      : "Colour RAM for every cell, from each char's colour. Copy a screen's worth to $D800.");
      break;
    case F_MAP_SCREEN:
      snprintf(out, size,
               "Screen RAM for every cell, its own colours or its tile's: 01 in the high nibble, 10 in the low one.");
      break;
    case F_MAP_KOALA:
      snprintf(out, size, "A Koala Painter picture (.kla, 10003 bytes): bitmap, screen and colour RAM%s.",
               E.big ? " of the screen from the column and row below" : "");
      break;
    case F_MAP_ATTRS:
      snprintf(out, size,
               "Attribute (0-15, 0 = none) for every cell, from each char's attribute, row by row like the screen.");
      break;
    case F_MAP_ASM:
      if (E.style == 0) {
        snprintf(out, size,
                 "A KickAssembler program that shows the screen's top left 40x25: its size and rows as data, with "
                 "its colour RAM, attributes and charset if you like.");
      } else {
        snprintf(out, size,
                 "A KickAssembler program that imports the .bin files (the screen's tables and the charset's chars) "
                 "and shows the screen's top left 40x25.");
      }
      break;
    case F_MAP_CTM:
      snprintf(out, size, "%s",
               wide ? "A CharPad project (.ctm version 8, multicolour bitmap) with every tile, its colours and "
                      "material (attribute), and this screen."
                    : "A CharPad project (.ctm version 7) with the charset, a colour and material (attribute) "
                      "per char and this screen. Opens in CharPad 2.8 and later.");
      break;
  }
}

/* Breaks text into lines no wider than w pixels. Returns the line count. */
static int wrap(const char *text, char lines[][96], int max_lines, WORD w) {
  struct RastPort *rp = &app.scr->RastPort;
  int n = 0;
  while (*text && n < max_lines) {
    size_t len = strlen(text), fit = 0, i;
    if (len > 95) len = 95;
    for (i = 1; i <= len; i++) {
      if (TextLength(rp, (STRPTR)text, (UWORD)i) > w) break;
      fit = i;
    }
    if (fit == 0) fit = 1;
    if (fit < strlen(text)) {
      size_t sp = fit;
      while (sp > 0 && text[sp] != ' ') sp--;
      if (sp > 0) fit = sp;
    }
    memcpy(lines[n], text, fit);
    lines[n][fit] = 0;
    n++;
    text += fit;
    while (*text == ' ') text++;
  }
  return n;
}

/* ---- the dialog */

/* The Pro formats, and their names for pro_gate. */
static const char *pro_format(int f) {
  switch (f) {
    case F_SP_ASM:
    case F_CH_ASM:
    case F_MAP_ASM: return "KickAss export";
    case F_SP_SPD: return "SpritePad export";
    case F_MAP_KOALA: return "Koala export";
    case F_MAP_CTM: return "CharPad export";
  }
  return NULL;
}

static void add_format(int f, const char *label) {
  E.fmts[E.n_fmts] = f;
  E.labels[E.n_fmts++] = (STRPTR)label;
  E.labels[E.n_fmts] = NULL;
}

static int setup(void) {
  memset(&E, 0, sizeof E);
  if (!app.project) return 0;
  if (app.page == PAGE_SPRITES) {
    JNode *sets = j_get(app.project, "spriteSets");
    if (!sets || sets->type != J_ARRAY || app.sv.set < 0 || (size_t)app.sv.set >= sets->u.arr.n) return 0;
    E.kind = K_SPRITES;
    E.asset = sets->u.arr.items[app.sv.set];
    E.last = (long)c64_sprite_count(E.asset) - 1;
    if (E.last < 0) {
      message("This set has no sprites to export.");
      return 0;
    }
    E.current = app.sv.sprite;
    E.from = 0;
    E.to = E.last;
    snprintf(E.all_label, sizeof E.all_label, "All (%ld)", E.last + 1);
    snprintf(E.cur_label, sizeof E.cur_label, "Current (#%ld)", E.current);
    E.range_labels[0] = (STRPTR)E.all_label;
    E.range_labels[1] = (STRPTR)E.cur_label;
    E.range_labels[2] = (STRPTR) "From... to";
    E.range_labels[3] = NULL;
    add_format(F_SP_ASM, PRO_LABEL("KickAss"));
    add_format(F_SP_BIN, ".bin");
    add_format(F_SP_SPD, PRO_LABEL("SpritePad"));
  } else if (app.page == PAGE_CHARS) {
    JNode *list = j_get(app.project, "charsets");
    if (!list || list->type != J_ARRAY || app.cv.cs < 0 || (size_t)app.cv.cs >= list->u.arr.n) return 0;
    E.kind = K_CHARSET;
    E.asset = E.cs = list->u.arr.items[app.cv.cs];
    add_format(F_CH_ASM, PRO_LABEL("KickAss"));
    add_format(F_CH_CHARS, "Chars .bin");
    add_format(F_CH_COLOURS, "Colours");
    if (bitmap_cs()) add_format(F_CH_SCREEN, "Screen");
    add_format(F_CH_ATTRS, "Attributes");
  } else if (app.page == PAGE_MAP) {
    long w, h;
    E.kind = K_MAP;
    E.asset = app.mv.map >= 0 ? c64_map_at(app.project, (size_t)app.mv.map) : NULL;
    E.cs = E.asset ? c64_map_charset(app.project, E.asset) : NULL;
    if (!E.asset || !E.cs) return 0;
    w = c64_map_width(E.asset);
    h = c64_map_height(E.asset);
    E.big = w > 40 || h > 25;
    map_view_start(&E.kx, &E.ky);
    E.colours = E.charset = 1;
    E.attributes = c64_charset_has_attributes(E.cs);
    add_format(F_MAP_ASM, PRO_LABEL("KickAss"));
    if (c64_charset_wide_tiles(E.cs)) {
      add_format(F_MAP, "Screen lo");
      add_format(F_MAP_HI, "Screen hi");
    } else {
      add_format(F_MAP, bitmap_cs() ? "Screen" : "Screen .bin");
    }
    add_format(F_MAP_COLOURS, "Colours");
    if (bitmap_cs()) {
      add_format(F_MAP_SCREEN, "Screen");
      add_format(F_MAP_KOALA, PRO_LABEL("Koala"));
    }
    add_format(F_MAP_ATTRS, "Attributes");
    add_format(F_MAP_CTM, PRO_LABEL("CharPad"));
  } else {
    return 0;
  }
  base_name(E.asset, E.base);
  if (E.cs) base_name(E.cs, E.cs_base);
#if !EDITION_PRO
  /* Free: the first format it can save */
  while (E.fi + 1 < E.n_fmts && pro_format(E.fmts[E.fi])) E.fi++;
#endif
  /* the default: a KickAss program and the .bins it imports */
  E.style = 1;
  E.also_bins = 1;
  return 1;
}

static long int_of(struct Gadget *g, long fallback) {
  return g ? ((struct StringInfo *)g->SpecialInfo)->LongInt : fallback;
}

static void read_ints(void) {
  E.from = int_of(E.g_from, E.from);
  E.to = int_of(E.g_to, E.to);
  E.kx = int_of(E.g_kx, E.kx);
  E.ky = int_of(E.g_ky, E.ky);
}

static int checked(struct Gadget *g) { return (g->Flags & GFLG_SELECTED) != 0; }

/* ---- saving */

/* An ASL save requester for name (Latin-1, changed to the one chosen). */
static int save_requester(const char *title, const char *pattern, char *name, char *path) {
  struct Library *AslBase = OpenLibrary((STRPTR) "asl.library", 38);
  struct FileRequester *fr;
  int ok = 0;
  if (!AslBase) {
    message("This needs asl.library 38 or newer.");
    return 0;
  }
  if (!last_drawer[0]) strcpy(last_drawer, app.prefs.projects_dir);
  fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_Screen, (ULONG)app.scr, ASLFR_TitleText, (ULONG)title,
                           ASLFR_InitialDrawer, (ULONG)last_drawer, ASLFR_InitialFile, (ULONG)name,
                           ASLFR_InitialPattern, (ULONG)pattern, ASLFR_DoPatterns, TRUE, ASLFR_DoSaveMode, TRUE,
                           ASLFR_RejectIcons, TRUE, TAG_END);
  if (fr && AslRequest(fr, NULL) && fr->fr_File[0]) {
    strncpy(last_drawer, (const char *)fr->fr_Drawer, PATH_MAX_LEN - 1);
    last_drawer[PATH_MAX_LEN - 1] = 0;
    strncpy(path, last_drawer, PATH_MAX_LEN - 1);
    path[PATH_MAX_LEN - 1] = 0;
    AddPart((STRPTR)path, fr->fr_File, PATH_MAX_LEN);
    strncpy(name, (const char *)fr->fr_File, 107);
    name[107] = 0;
    ok = 1;
  }
  if (fr) FreeAslRequest(fr);
  CloseLibrary(AslBase);
  return ok;
}

static int write_buf(const char *path, const ExportBuf *b) {
  return file_write_safely(path, (const char *)b->p, b->n, NULL);
}

/* Shows the warnings (UTF-8 lines) in a requester. */
static void show_warnings(const ExportBuf *warn, const char *done) {
  char text[600];
  size_t n;
  if (!warn->n) return;
  n = (size_t)snprintf(text, sizeof text, "%s\n\n", done);
  if (n >= sizeof text) return;
  c64_to_latin1((const char *)warn->p, warn->n, text + n, sizeof text - n, 0);
  message(text);
}

/* A .bin table saved next to the .asm (fn fills it). */
typedef struct BinFile {
  char name[40];
  ExportBuf data;
} BinFile;

/* The sprite editor's screen colour, behind the sprites. */
static int sprite_background(void) { return app.sv.bg < 0 ? 6 : app.sv.bg; }

/* KickAss with .bin imports: the program, and the tables it imports. */
static int bins_source(const char *asm_base, long from, long to, ExportBuf *out, BinFile *bins, int *n_bins) {
  int r = 1, wide = c64_charset_wide_tiles(E.cs), bitmap = bitmap_cs();
  char *names[5] = {NULL, NULL, NULL, NULL, NULL};
  int k;
  *n_bins = 0;
#define BIN(ext)                                                                    \
  (file_name(asm_base, ext, bins[*n_bins].name, sizeof bins[*n_bins].name), \
   names[*n_bins] = bins[*n_bins].name, &bins[(*n_bins)++].data)
  if (E.kind == K_SPRITES) {
    r = c64_export_sprites_bin(E.asset, from, to, E.pad, BIN(".bin"));
    if (r > 0)
      r = c64_export_sprites_bins_program(E.asset, names[0], from, to, sprite_background(), name_of(app.project),
                                          out);
  } else if (E.kind == K_CHARSET) {
    char *chars, *colours, *screen = NULL, *attrs = NULL;
    r = c64_export_charset_bin(E.cs, BIN("-chars.bin"));
    chars = names[0];
    if (r > 0) r = c64_export_char_colors(E.cs, BIN("-colours.bin"));
    colours = names[1];
    if (r > 0 && bitmap) {
      r = c64_export_char_screen_colors(E.cs, BIN("-screen.bin"));
      screen = names[*n_bins - 1];
    }
    if (r > 0 && c64_charset_has_attributes(E.cs)) {
      r = c64_export_char_attributes(E.cs, BIN("-attributes.bin"));
      attrs = names[*n_bins - 1];
    }
    if (r > 0) r = c64_export_charset_bins_program(E.cs, chars, colours, screen, attrs, name_of(app.project), out);
  } else {
    char *map, *high = NULL, *colours = NULL, *screen = NULL, *attrs = NULL;
    r = c64_export_map_low(E.asset, BIN(wide ? "-map-lo.bin" : "-map.bin"));
    map = names[0];
    if (r > 0 && wide) {
      r = c64_export_map_high(E.asset, BIN("-map-hi.bin"));
      high = names[*n_bins - 1];
    }
    if (r > 0 && E.colours) {
      r = c64_export_map_colors(E.asset, E.cs, BIN("-colours.bin"));
      colours = names[*n_bins - 1];
      if (r > 0 && bitmap) {
        r = c64_export_map_screen_ram(E.asset, E.cs, BIN("-screen.bin"));
        screen = names[*n_bins - 1];
      }
    }
    if (r > 0 && E.attributes) {
      r = c64_export_map_attributes(E.asset, E.cs, BIN("-attributes.bin"));
      attrs = names[*n_bins - 1];
    }
    if (r > 0 && E.charset) {
      /* the charset's chars, under its own name */
      BinFile *cb = &bins[*n_bins];
      file_name(E.cs_base, "-chars.bin", cb->name, sizeof cb->name);
      r = c64_export_charset_bin(E.cs, &cb->data);
      (*n_bins)++;
    }
    if (r > 0) {
      r = c64_export_map_bins_program(E.asset, E.cs, map, high, colours, screen, attrs,
                                      E.charset ? bins[*n_bins - 1].name : NULL, name_of(app.project), out);
    }
  }
#undef BIN
  for (k = 0; k < *n_bins; k++) {
    if (bins[k].data.oom) r = 0;
  }
  return out->oom ? 0 : r;
}

/* Exports the chosen format. 1 saved, 0 not (stay in the dialog). */
static int do_export(void) {
  /* static: the ASL and DOS calls below want the stack */
  static BinFile bins[7];
  static char name[108], path[PATH_MAX_LEN], bp[PATH_MAX_LEN], asm_base[108], done[160];
  ExportBuf out = {0}, warn = {0};
  int n_bins = 0, r = 1, f = fmt(), k, saved = 0;
  char title[64], pattern[24];
  const char *ext = extension(f);
  long from = 0, to = 0;
  memset(bins, 0, sizeof bins);
  if (pro_format(f) && !pro_gate(pro_format(f))) return 0;
  read_ints();
  if (E.kind == K_SPRITES && f != F_SP_SPD) {
    from = E.range == 0 ? 0 : E.range == 1 ? E.current : E.from;
    to = E.range == 0 ? E.last : E.range == 1 ? E.current : E.to;
    if (from < 0 || to < from || to > E.last) {
      snprintf(done, sizeof done, "Choose sprites between 0 and %ld.", E.last);
      message(done);
      return 0;
    }
  }
  if (f == F_MAP_KOALA && E.big) {
    long mx = c64_map_width(E.asset) - 40, my = c64_map_height(E.asset) - 25;
    if (mx < 0) mx = 0;
    if (my < 0) my = 0;
    if (E.kx < 0 || E.ky < 0 || E.kx > mx || E.ky > my) {
      snprintf(done, sizeof done, "The screen starts at column 0-%ld and row 0-%ld.", mx, my);
      message(done);
      return 0;
    }
  }
  file_name(E.base, ext, name, sizeof name);
  snprintf(title, sizeof title, "Export %s", E.labels[E.fi]);
  snprintf(pattern, sizeof pattern, "#?%s", strrchr(ext, '.'));
  if (!save_requester(title, pattern, name, path)) return 0;
  if (file_exists(path) && ask("A file with that name exists.\nReplace it?", "Replace|Cancel") != 1) return 0;

  switch (f) {
    case F_SP_BIN: r = c64_export_sprites_bin(E.asset, from, to, E.pad, &out); break;
    case F_SP_ASM:
    case F_CH_ASM:
    case F_MAP_ASM:
      if (E.style == 0) {
        if (f == F_SP_ASM)
          r = c64_export_sprites_kickass(E.asset, from, to, E.pad, sprite_background(), name_of(app.project),
                                         &out);
        else if (f == F_CH_ASM)
          r = c64_export_charset_kickass(E.cs, name_of(app.project), &out);
        else
          r = c64_export_map_kickass(E.asset, E.cs, name_of(app.project), E.colours, E.attributes, E.charset,
                                     &out);
      } else {
        /* the .bins are named after the .asm chosen */
        size_t n = strlen(name);
        strcpy(asm_base, name);
        if (n > 4 && Stricmp_like(asm_base + n - 4, ".asm") == 0) asm_base[n - 4] = 0;
        r = bins_source(asm_base, from, to, &out, bins, &n_bins);
      }
      break;
    case F_SP_SPD: r = c64_export_sprites_spd(E.asset, sprite_background(), &out, &warn); break;
    case F_CH_CHARS: r = c64_export_charset_bin(E.cs, &out); break;
    case F_CH_COLOURS: r = c64_export_char_colors(E.cs, &out); break;
    case F_CH_SCREEN: r = c64_export_char_screen_colors(E.cs, &out); break;
    case F_CH_ATTRS: r = c64_export_char_attributes(E.cs, &out); break;
    case F_MAP: r = c64_export_map_low(E.asset, &out); break;
    case F_MAP_HI: r = c64_export_map_high(E.asset, &out); break;
    case F_MAP_COLOURS: r = c64_export_map_colors(E.asset, E.cs, &out); break;
    case F_MAP_SCREEN: r = c64_export_map_screen_ram(E.asset, E.cs, &out); break;
    case F_MAP_ATTRS: r = c64_export_map_attributes(E.asset, E.cs, &out); break;
    case F_MAP_KOALA: r = c64_export_koala(E.asset, E.cs, E.big ? E.kx : 0, E.big ? E.ky : 0, &out); break;
    case F_MAP_CTM: r = c64_export_ctm(E.asset, E.cs, &out, &warn); break;
  }
  if (r > 0 && out.oom) r = 0;
  if (r == 0) {
    message("Not enough memory for this export.");
  } else if (r < 0) {
    message(f == F_SP_SPD ? "SPD files hold at most 256 sprites and 256 animations."
                          : "This can't be exported in that format.");
  } else if (!write_buf(path, &out)) {
    message("Could not save the file there.");
  } else {
    saved = 1;
    snprintf(done, sizeof done, "Saved %s (%lu bytes).", name, (unsigned long)out.n);
    if (n_bins && E.also_bins) {
      int exists = 0, wrote = 0;
      for (k = 0; k < n_bins; k++) {
        strcpy(bp, last_drawer);
        AddPart((STRPTR)bp, (STRPTR)bins[k].name, PATH_MAX_LEN);
        if (file_exists(bp)) exists = 1;
      }
      if (!exists || ask("Some of the .bin files it imports exist.\nReplace them?", "Replace|Keep them") == 1) {
        for (k = 0; k < n_bins; k++) {
            strcpy(bp, last_drawer);
          AddPart((STRPTR)bp, (STRPTR)bins[k].name, PATH_MAX_LEN);
          if (write_buf(bp, &bins[k].data)) wrote++;
        }
        snprintf(done, sizeof done, "Saved %s and %d .bin file%s.", name, wrote, wrote == 1 ? "" : "s");
        if (wrote < n_bins) message("Some of the .bin files could not be saved.");
      }
    }
    set_status(done);
    show_warnings(&warn, done);
  }
  export_buf_free(&out);
  export_buf_free(&warn);
  for (k = 0; k < 7; k++) export_buf_free(&bins[k].data);
  return saved;
}

/* ---- layout */

typedef struct Form {
  struct Gadget *glist, *g;
  struct NewGadget ng;
  WORD left, lw, w, y, bh, fh;
} Form;

/* A gadget on its own row, with up to two tags. */
static struct Gadget *row(Form *f, ULONG kind, int id, const char *label, WORD width, ULONG t1, ULONG d1,
                          ULONG t2, ULONG d2) {
  struct TagItem tags[3];
  struct Gadget *g;
  tags[0].ti_Tag = t1;
  tags[0].ti_Data = d1;
  tags[1].ti_Tag = t2;
  tags[1].ti_Data = d2;
  tags[2].ti_Tag = TAG_END;
  tags[2].ti_Data = 0;
  f->ng.ng_LeftEdge = (WORD)(f->left + f->lw);
  f->ng.ng_TopEdge = f->y;
  f->ng.ng_Width = width;
  f->ng.ng_Height = f->bh;
  f->ng.ng_GadgetText = (STRPTR)label;
  f->ng.ng_GadgetID = id;
  f->ng.ng_Flags = kind == CHECKBOX_KIND ? PLACETEXT_RIGHT : PLACETEXT_LEFT;
  g = f->g = CreateGadgetA(kind, f->g, &f->ng, tags);
  f->y = (WORD)(f->y + f->bh + 4);
  return g;
}

int export_dialog(void) {
  struct Screen *s = app.scr;
  WORD win_left = -1, win_top = -1;
  int done = 0;
  static STRPTR styles[] = {(STRPTR) "Raw bytes", (STRPTR) ".bin imports", NULL};
  if (!s || !app.vi || !setup()) return 0;
  dialog_busy(1);
  while (!done) {
    Form f;
    struct Window *win;
    char about[400], title[80], aname[64];
    int n_about, i, rebuild = 0, kf;
    memset(&f, 0, sizeof f);
    f.fh = s->Font->ta_YSize;
    f.bh = (WORD)(f.fh + 6);
    f.left = (WORD)(s->WBorLeft + 10);
    f.lw = (WORD)(TextLength(&s->RastPort, (STRPTR) "Columns from", 12) + 16);
    f.w = (WORD)(s->Width - 60 < 420 ? s->Width - 60 : 420);
    f.y = (WORD)(s->WBorTop + f.fh + 1 + 8);
    f.ng.ng_TextAttr = s->Font;
    f.ng.ng_VisualInfo = app.vi;
    f.g = CreateContext(&f.glist);
    E.g_from = E.g_to = E.g_kx = E.g_ky = NULL;
    kf = fmt();

    row(&f, CYCLE_KIND, GID_FORMAT, "Format", (WORD)(f.w - f.lw), GTCY_Labels, (ULONG)E.labels, GTCY_Active, (ULONG)E.fi);
    about_text(about, sizeof about);
    n_about = wrap(about, E.about, ABOUT_LINES, f.w);
    for (i = 0; i < n_about; i++) {
      f.ng.ng_LeftEdge = f.left;
      f.ng.ng_TopEdge = f.y;
      f.ng.ng_Width = f.w;
      f.ng.ng_Height = f.fh;
      f.ng.ng_GadgetText = NULL;
      f.ng.ng_GadgetID = 0;
      f.g = CreateGadget(TEXT_KIND, f.g, &f.ng, GTTX_Text, (ULONG)E.about[i], TAG_END);
      f.y = (WORD)(f.y + f.fh + 1);
    }
    f.y = (WORD)(f.y + 6);
    if (kf == F_SP_BIN || kf == F_SP_ASM) {
      row(&f, CYCLE_KIND, GID_RANGE, "Sprites", (WORD)(f.w - f.lw), GTCY_Labels, (ULONG)E.range_labels, GTCY_Active, (ULONG)E.range);
      if (E.range == 2) {
        WORD y = f.y;
        E.g_from = row(&f, INTEGER_KIND, GID_FROM, "From", 60, GTIN_Number, (ULONG)E.from, GTIN_MaxChars, 4);
        f.y = y;
        f.lw = (WORD)(f.lw + 100);
        E.g_to = row(&f, INTEGER_KIND, GID_TO, "to", 60, GTIN_Number, (ULONG)E.to, GTIN_MaxChars, 4);
        f.lw = (WORD)(f.lw - 100);
      }
      row(&f, CHECKBOX_KIND, GID_PAD, "64th byte: SpritePad attributes", 26, GTCB_Checked, (ULONG)E.pad, TAG_IGNORE, 0);
    }
    if (kf == F_SP_ASM || kf == F_CH_ASM || kf == F_MAP_ASM) {
      row(&f, CYCLE_KIND, GID_STYLE, "KickAss", (WORD)(f.w - f.lw), GTCY_Labels, (ULONG)styles, GTCY_Active, (ULONG)E.style);
    }
    if (kf == F_MAP_ASM) {
      row(&f, CHECKBOX_KIND, GID_COLOURS, "Colour RAM", 26, GTCB_Checked, (ULONG)E.colours, TAG_IGNORE, 0);
      row(&f, CHECKBOX_KIND, GID_ATTRS, "Attributes", 26, GTCB_Checked, (ULONG)E.attributes, TAG_IGNORE, 0);
      row(&f, CHECKBOX_KIND, GID_CHARSET, "Charset", 26, GTCB_Checked, (ULONG)E.charset, TAG_IGNORE, 0);
    }
    if ((kf == F_SP_ASM || kf == F_CH_ASM || kf == F_MAP_ASM) && E.style == 1) {
      row(&f, CHECKBOX_KIND, GID_ALSO, "Save the .bin files too", 26, GTCB_Checked, (ULONG)E.also_bins, TAG_IGNORE, 0);
    }
    if (kf == F_MAP_KOALA && E.big) {
      WORD y = f.y;
      E.g_kx = row(&f, INTEGER_KIND, GID_KX, "Columns from", 60, GTIN_Number, (ULONG)E.kx, GTIN_MaxChars, 4);
      f.y = y;
      f.lw = (WORD)(f.lw + 120);
      E.g_ky = row(&f, INTEGER_KIND, GID_KY, "rows from", 60, GTIN_Number, (ULONG)E.ky, GTIN_MaxChars, 4);
      f.lw = (WORD)(f.lw - 120);
    }
    f.y = (WORD)(f.y + 6);
    f.ng.ng_LeftEdge = f.left;
    f.ng.ng_TopEdge = f.y;
    f.ng.ng_Width = 90;
    f.ng.ng_Height = f.bh;
    f.ng.ng_GadgetText = (STRPTR) "Save...";
    f.ng.ng_GadgetID = GID_OK;
    f.ng.ng_Flags = 0;
    f.g = CreateGadget(BUTTON_KIND, f.g, &f.ng, TAG_END);
    f.ng.ng_LeftEdge = (WORD)(f.left + f.w - 90);
    f.ng.ng_GadgetText = (STRPTR) "Cancel";
    f.ng.ng_GadgetID = GID_CANCEL;
    f.g = CreateGadget(BUTTON_KIND, f.g, &f.ng, TAG_END);
    if (!f.g) {
      FreeGadgets(f.glist);
      message("Not enough memory for the export window.");
      break;
    }
    c64_to_latin1(name_of(E.asset), strlen(name_of(E.asset)), aname, sizeof aname, 1);
    snprintf(title, sizeof title, "Export %s", aname);
    win = dialog_window(title, (WORD)(f.w + 20), (WORD)(f.y + f.bh + 8 - s->WBorTop - f.fh - 1), f.glist,
                        win_left, win_top);
    if (!win) {
      FreeGadgets(f.glist);
      break;
    }
    while (!done && !rebuild) {
      struct IntuiMessage *m;
      WaitPort(win->UserPort);
      while (!done && !rebuild && (m = GT_GetIMsg(win->UserPort)) != NULL) {
        ULONG cls = m->Class;
        UWORD code = m->Code;
        struct Gadget *hit = (struct Gadget *)m->IAddress;
        GT_ReplyIMsg(m);
        if (cls == IDCMP_REFRESHWINDOW) {
          GT_BeginRefresh(win);
          GT_EndRefresh(win, TRUE);
        } else if (cls == IDCMP_VANILLAKEY && code == 27) {
          done = 1;
        } else if (cls == IDCMP_GADGETUP) {
          switch (hit->GadgetID) {
            case GID_FORMAT:
              E.fi = code;
              rebuild = 1;
              break;
            case GID_RANGE:
              E.range = code;
              rebuild = 1;
              break;
            case GID_STYLE:
              E.style = code;
              rebuild = 1;
              break;
            case GID_PAD: E.pad = checked(hit); break;
            case GID_ALSO: E.also_bins = checked(hit); break;
            case GID_COLOURS: E.colours = checked(hit); break;
            case GID_ATTRS: E.attributes = checked(hit); break;
            case GID_CHARSET: E.charset = checked(hit); break;
            case GID_CANCEL: done = 1; break;
            case GID_OK:
              if (do_export()) done = 1;
              break;
          }
        }
      }
    }
    read_ints();
    win_left = win->LeftEdge;
    win_top = win->TopEdge;
    CloseWindow(win);
    FreeGadgets(f.glist);
  }
  dialog_drop_input();
  dialog_busy(0);
  return 1;
}

/* ---- imports */

static int open_requester(const char *title, const char *pattern, char *path, char *file) {
  struct Library *AslBase = OpenLibrary((STRPTR) "asl.library", 38);
  struct FileRequester *fr;
  int ok = 0;
  if (!AslBase) {
    message("This needs asl.library 38 or newer.");
    return 0;
  }
  if (!last_drawer[0]) strcpy(last_drawer, app.prefs.projects_dir);
  fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_Screen, (ULONG)app.scr, ASLFR_TitleText, (ULONG)title,
                           ASLFR_InitialDrawer, (ULONG)last_drawer, ASLFR_InitialPattern, (ULONG)pattern,
                           ASLFR_DoPatterns, TRUE, ASLFR_RejectIcons, TRUE, TAG_END);
  if (fr && AslRequest(fr, NULL) && fr->fr_File[0]) {
    strncpy(last_drawer, (const char *)fr->fr_Drawer, PATH_MAX_LEN - 1);
    last_drawer[PATH_MAX_LEN - 1] = 0;
    strncpy(path, last_drawer, PATH_MAX_LEN - 1);
    path[PATH_MAX_LEN - 1] = 0;
    AddPart((STRPTR)path, fr->fr_File, PATH_MAX_LEN);
    strncpy(file, (const char *)fr->fr_File, 107);
    file[107] = 0;
    ok = 1;
  }
  if (fr) FreeAslRequest(fr);
  CloseLibrary(AslBase);
  return ok;
}

/* What the file holds and what it adds; 1 import (*add_map set), 0 not. */
static int confirm_import(const char *title, const char *file, const ImportPlan *p, int *add_map) {
  struct Screen *s = app.scr;
  static char lines[16][96];
  Form f;
  struct Window *win;
  struct Gadget *map_g = NULL;
  char text[300];
  int n = 0, i, result = -1;
  memset(&f, 0, sizeof f);
  f.fh = s->Font->ta_YSize;
  f.bh = (WORD)(f.fh + 6);
  f.left = (WORD)(s->WBorLeft + 10);
  f.w = (WORD)(s->Width - 60 < 440 ? s->Width - 60 : 440);
  f.y = (WORD)(s->WBorTop + f.fh + 1 + 8);
  f.ng.ng_TextAttr = s->Font;
  f.ng.ng_VisualInfo = app.vi;
  f.g = CreateContext(&f.glist);
  snprintf(lines[n++], 96, "%.50s%s%.40s", file, p->description[0] ? " \267 " : "", p->description);
  for (i = 0; i < p->n_facts && n < 15; i++) {
    char l1[200];
    c64_to_latin1(p->facts[i], strlen(p->facts[i]), l1, sizeof l1, 1);
    snprintf(text, sizeof text, "+ %s", l1);
    n += wrap(text, lines + n, 15 - n, f.w);
  }
  for (i = 0; i < p->n_notes && n < 15; i++) {
    char l1[260];
    c64_to_latin1(p->notes[i], strlen(p->notes[i]), l1, sizeof l1, 1);
    snprintf(text, sizeof text, "* %s", l1);
    n += wrap(text, lines + n, 15 - n, f.w);
  }
  for (i = 0; i < n; i++) {
    f.ng.ng_LeftEdge = f.left;
    f.ng.ng_TopEdge = f.y;
    f.ng.ng_Width = f.w;
    f.ng.ng_Height = f.fh;
    f.ng.ng_GadgetText = NULL;
    f.ng.ng_GadgetID = 0;
    f.g = CreateGadget(TEXT_KIND, f.g, &f.ng, GTTX_Text, (ULONG)lines[i], TAG_END);
    f.y = (WORD)(f.y + f.fh + (i == 0 ? 6 : 1));
  }
  f.y = (WORD)(f.y + 6);
  if (p->map_w) {
    f.lw = 0;
    map_g = row(&f, CHECKBOX_KIND, GID_MAP, "Add a screen using it too", 26, GTCB_Checked, TRUE, TAG_IGNORE, 0);
  }
  f.y = (WORD)(f.y + 4);
  f.ng.ng_LeftEdge = f.left;
  f.ng.ng_TopEdge = f.y;
  f.ng.ng_Width = 90;
  f.ng.ng_Height = f.bh;
  f.ng.ng_GadgetText = (STRPTR) "Import";
  f.ng.ng_GadgetID = GID_OK;
  f.ng.ng_Flags = 0;
  f.g = CreateGadget(BUTTON_KIND, f.g, &f.ng, TAG_END);
  f.ng.ng_LeftEdge = (WORD)(f.left + f.w - 90);
  f.ng.ng_GadgetText = (STRPTR) "Cancel";
  f.ng.ng_GadgetID = GID_CANCEL;
  f.g = CreateGadget(BUTTON_KIND, f.g, &f.ng, TAG_END);
  if (!f.g) {
    FreeGadgets(f.glist);
    return 0;
  }
  dialog_busy(1);
  win = dialog_window(title, (WORD)(f.w + 20), (WORD)(f.y + f.bh + 8 - s->WBorTop - f.fh - 1), f.glist, -1,
                      -1);
  if (win) {
    while (result < 0) {
      struct IntuiMessage *m;
      WaitPort(win->UserPort);
      while (result < 0 && (m = GT_GetIMsg(win->UserPort)) != NULL) {
        ULONG cls = m->Class;
        UWORD code = m->Code;
        struct Gadget *hit = (struct Gadget *)m->IAddress;
        GT_ReplyIMsg(m);
        if (cls == IDCMP_REFRESHWINDOW) {
          GT_BeginRefresh(win);
          GT_EndRefresh(win, TRUE);
        } else if (cls == IDCMP_VANILLAKEY) {
          if (code == 27) result = 0;
          else if (code == 13) result = 1;
        } else if (cls == IDCMP_GADGETUP) {
          if (hit->GadgetID == GID_OK) result = 1;
          else if (hit->GadgetID == GID_CANCEL) result = 0;
        }
      }
    }
    *add_map = map_g ? checked(map_g) : 0;
    CloseWindow(win);
  } else {
    result = 0;
  }
  FreeGadgets(f.glist);
  dialog_drop_input();
  dialog_busy(0);
  return result;
}

void import_file(int koala) {
  const char *title = koala ? "Import Koala picture" : "Import CharPad project";
  if (!pro_gate(koala ? "Importing Koala pictures" : "Importing CharPad projects")) return;
  char path[PATH_MAX_LEN], file[108], text[320], base[80], cs_name[96], map_name[96];
  char *bytes, *utf8;
  size_t len;
  ImportPlan plan;
  int r, add_map = 0;
  if (!app.project) return;
  if (!open_requester(title, koala ? "#?.(kla|koa)" : "#?.ctm", path, file)) return;
  bytes = file_read(path, &len);
  if (!bytes) {
    message("Could not read that file.");
    return;
  }
  r = koala ? c64_import_koala((const uint8_t *)bytes, len, &plan)
            : c64_import_ctm((const uint8_t *)bytes, len, &plan);
  free(bytes);
  if (r == 0) {
    message("Not enough memory to read that file.");
    c64_import_free(&plan);
    return;
  }
  if (r < 0 || plan.error[0]) {
    char l1[260];
    c64_to_latin1(plan.error, strlen(plan.error), l1, sizeof l1, 1);
    snprintf(text, sizeof text, "%.50s\n\n%s", file, l1);
    message(text);
    c64_import_free(&plan);
    return;
  }
  if (!confirm_import(title, file, &plan, &add_map)) {
    c64_import_free(&plan);
    return;
  }
  /* names: the file's, made unique as the app does */
  utf8 = c64_from_latin1(file);
  c64_import_base_name(utf8 ? utf8 : "Imported", base, sizeof base);
  free(utf8);
  c64_unique_name(app.project, "charsets", base, cs_name, sizeof cs_name);
  c64_unique_name(app.project, "maps", base, map_name, sizeof map_name);
  r = c64_import_build(&plan, app.project, cs_name, map_name, add_map);
  c64_import_free(&plan);
  if (r <= 0) {
    message(r == 0 ? "Not enough memory for the imported charset." : "That file can't be imported.");
    return;
  }
  mark_dirty();
  if (add_map) open_map((int)c64_count(app.project, "maps") - 1);
  else open_charset((int)c64_count(app.project, "charsets") - 1);
  set_status(add_map ? "Imported a charset and a screen." : "Imported a charset.");
}
