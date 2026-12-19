/*
 * Export and the imports, as on the Amiga (amiga/src/os/export_ui.c).
 * Export works on what the worksheet shows: the sprite set, the charset or
 * the map, with the app's formats and options (no PNG). The files come from
 * core/export.c, byte for byte the app's; this file asks what and where.
 *
 * There is no file requester: exports go to sdmc:/3ds/C64-Pad/Exports under
 * a name you can change, and imports are picked from the .ctm, .kla and
 * .koa files in Imports (and Exports) beside it. KickAss with ".bin
 * imports" can save the .bin files it imports alongside, as on the Amiga.
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "core/charmap.h"
#include "core/charset.h"
#include "core/export.h"
#include "core/import.h"
#include "core/model.h"
#include "core/sprites.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"
#include "version.h"

#define EXPORTS_DIR APP_DIR "/Exports"
#define IMPORTS_DIR APP_DIR "/Imports"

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

#define MAX_FORMATS 9
#define BASE_MAX 96

#if EDITION_PRO
#define PRO_LABEL(s) s
#else
#define PRO_LABEL(s) s " (Pro)"
#endif

typedef struct Ex {
  int kind;
  const JNode *asset, *cs; /* cs: the charset (a map's own) */
  int fmts[MAX_FORMATS];
  const char *labels[MAX_FORMATS];
  int n_fmts, fi;
  /* sprites */
  int range; /* 0 all, 1 current, 2 from..to */
  long from, to, current, last;
  int pad;
  /* KickAss */
  int style, also_bins;
  int colours, attributes, charset;
  /* Koala */
  long kx, ky;
  int big;
  char base[BASE_MAX];    /* the file name without its ending */
  char cs_base[BASE_MAX]; /* project-charset (a map's charset .bin) */
} Ex;

static Ex E;

static int fmt(void) { return E.fmts[E.fi]; }
static int bitmap_cs(void) { return c64_charset_mode(E.cs) == CS_BITMAP; }
static int is_asm(int f) { return f == F_SP_ASM || f == F_CH_ASM || f == F_MAP_ASM; }

static const char *name_of(const JNode *n) { return c64_text(n, "name", NULL); }

/* safe(project)-safe(asset) */
static void base_name(const JNode *asset, char *out) {
  char a[BASE_MAX], b[BASE_MAX];
  c64_safe_file_name(name_of(app.project), a, sizeof a);
  c64_safe_file_name(name_of(asset), b, sizeof b);
  snprintf(out, BASE_MAX, "%.44s-%.44s", a, b);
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
                 "256 tiles: save Screen hi too; tile = lo + hi x 256.",
                 w);
      } else {
        snprintf(out, size, "%s, one byte per cell, row by row (%ld per row).",
                 bitmap ? "Tile (char) numbers" : "Screen codes", w);
      }
      break;
    case F_MAP_HI:
      snprintf(out, size,
               "The high byte of each cell's tile number (0-3), row by row like Screen lo; tile = lo + hi x 256.");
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

/* ---- setting up */

/* The Pro formats, and their names for pro_gate. */
static const char *pro_format(int f) {
  switch (f) {
    case F_SP_SPD: return "SpritePad export";
    case F_MAP_KOALA: return "Koala export";
    case F_MAP_CTM: return "CharPad export";
  }
  return NULL;
}

static void add_format(int f, const char *label) {
  E.fmts[E.n_fmts] = f;
  E.labels[E.n_fmts++] = label;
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
    add_format(F_SP_ASM, "KickAss");
    add_format(F_SP_BIN, ".bin");
    add_format(F_SP_SPD, PRO_LABEL("SpritePad .spd"));
  } else if (app.page == PAGE_CHARS) {
    JNode *list = j_get(app.project, "charsets");
    if (!list || list->type != J_ARRAY || app.cv.cs < 0 || (size_t)app.cv.cs >= list->u.arr.n) return 0;
    E.kind = K_CHARSET;
    E.asset = E.cs = list->u.arr.items[app.cv.cs];
    add_format(F_CH_ASM, "KickAss");
    add_format(F_CH_CHARS, "Chars .bin");
    add_format(F_CH_COLOURS, "Colours .bin");
    if (bitmap_cs()) add_format(F_CH_SCREEN, "Screen colours .bin");
    add_format(F_CH_ATTRS, "Attributes .bin");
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
    add_format(F_MAP_ASM, "KickAss");
    if (c64_charset_wide_tiles(E.cs)) {
      add_format(F_MAP, "Screen lo .bin");
      add_format(F_MAP_HI, "Screen hi .bin");
    } else {
      add_format(F_MAP, "Screen .bin");
    }
    add_format(F_MAP_COLOURS, "Colours .bin");
    if (bitmap_cs()) {
      add_format(F_MAP_SCREEN, "Screen RAM .bin");
      add_format(F_MAP_KOALA, PRO_LABEL("Koala .kla"));
    }
    add_format(F_MAP_ATTRS, "Attributes .bin");
    add_format(F_MAP_CTM, PRO_LABEL("CharPad .ctm"));
  } else {
    return 0;
  }
  base_name(E.asset, E.base);
  if (E.cs) base_name(E.cs, E.cs_base);
  /* the default: a KickAss program and the .bins it imports */
  E.style = 1;
  E.also_bins = 1;
  return 1;
}

/* ---- saving */

static void export_path(const char *file, char *out, size_t size) {
  snprintf(out, size, "%s/%.200s", EXPORTS_DIR, file);
}

static int write_buf(const char *path, const ExportBuf *b) {
  return file_write_safely(path, (const char *)b->p, b->n, NULL);
}

static void show_warnings(const ExportBuf *warn, const char *done) {
  char text[700];
  if (!warn->n) return;
  snprintf(text, sizeof text, "%s\n\n%.*s", done, (int)(warn->n > 600 ? 600 : warn->n), (const char *)warn->p);
  message(text);
}

/* A .bin table saved next to the .asm. */
typedef struct BinFile {
  char name[BASE_MAX + 24];
  ExportBuf data;
} BinFile;

/* The sprite editor's screen colour, behind the sprites. */
static int sprite_background(void) { return app.sv.bg < 0 ? 6 : app.sv.bg; }

/* KickAss with .bin imports: the program, and the tables it imports. */
static int bins_source(const char *asm_base, long from, long to, ExportBuf *out, BinFile *bins, int *n_bins) {
  int r = 1, wide = E.cs && c64_charset_wide_tiles(E.cs), bitmap = E.cs && bitmap_cs();
  char *names[5] = {NULL, NULL, NULL, NULL, NULL};
  int k;
  *n_bins = 0;
#define BIN(ext)                                                                      \
  (snprintf(bins[*n_bins].name, sizeof bins[*n_bins].name, "%s%s", asm_base, ext), \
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
      snprintf(cb->name, sizeof cb->name, "%s-chars.bin", E.cs_base);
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

/* Exports the chosen format. 1 saved, 0 not (stay in the form). */
static int do_export(void) {
  static BinFile bins[7];
  char name[BASE_MAX + 24], path[PATH_MAX_LEN], bp[PATH_MAX_LEN], done[200];
  ExportBuf out = {0}, warn = {0};
  int n_bins = 0, r = 1, f = fmt(), k, saved = 0;
  long from = 0, to = 0;
  memset(bins, 0, sizeof bins);
  if (pro_format(f) && !pro_gate(pro_format(f))) return 0;
  if (E.kind == K_SPRITES && f != F_SP_SPD) {
    from = E.range == 0 ? 0 : E.range == 1 ? E.current : E.from;
    to = E.range == 0 ? E.last : E.range == 1 ? E.current : E.to;
    if (from < 0 || to < from || to > E.last) {
      snprintf(done, sizeof done, "Choose sprites between 1 and %ld.", E.last + 1);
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
  snprintf(name, sizeof name, "%s%s", E.base, extension(f));
  if (!dir_ensure(EXPORTS_DIR)) {
    message("Could not make the Exports folder on the SD card.");
    return 0;
  }
  export_path(name, path, sizeof path);
  if (file_exists(path) && ask("A file with that name exists. Replace it?", "Replace|Cancel") != 1) return 0;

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
        /* the .bins are named after the .asm */
        r = bins_source(E.base, from, to, &out, bins, &n_bins);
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
    message("Could not save the file on the SD card.");
  } else {
    saved = 1;
    snprintf(done, sizeof done, "Saved %.100s (%lu bytes) in 3ds/C64-Pad/Exports.", name, (unsigned long)out.n);
    if (n_bins && E.also_bins) {
      int exists = 0, wrote = 0;
      for (k = 0; k < n_bins; k++) {
        export_path(bins[k].name, bp, sizeof bp);
        if (file_exists(bp)) exists = 1;
      }
      if (!exists || ask("Some of the .bin files it imports exist. Replace them?", "Replace|Keep them") == 1) {
        for (k = 0; k < n_bins; k++) {
          export_path(bins[k].name, bp, sizeof bp);
          if (write_buf(bp, &bins[k].data)) wrote++;
        }
        snprintf(done, sizeof done, "Saved %.100s and %d .bin file%s in 3ds/C64-Pad/Exports.", name, wrote,
                 wrote == 1 ? "" : "s");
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

/* ---- the form */

enum Row { R_FORMAT, R_NAME, R_RANGE, R_FROM, R_TO, R_PAD, R_STYLE, R_COLOURS, R_ATTRS, R_CHARSET, R_ALSO, R_KX, R_KY };

static int rows_now(int *rows) {
  int n = 0, f = fmt();
  rows[n++] = R_FORMAT;
  rows[n++] = R_NAME;
  if (f == F_SP_BIN || f == F_SP_ASM) {
    rows[n++] = R_RANGE;
    if (E.range == 2) {
      rows[n++] = R_FROM;
      rows[n++] = R_TO;
    }
  }
  if (is_asm(f)) rows[n++] = R_STYLE;
  if (f == F_SP_BIN || f == F_SP_ASM) rows[n++] = R_PAD;
  if (f == F_MAP_ASM) {
    rows[n++] = R_COLOURS;
    rows[n++] = R_ATTRS;
    rows[n++] = R_CHARSET;
  }
  if (is_asm(f) && E.style == 1) rows[n++] = R_ALSO;
  if (f == F_MAP_KOALA && E.big) {
    rows[n++] = R_KX;
    rows[n++] = R_KY;
  }
  return n;
}

static void row_text(int r, char *label, char *value, size_t size) {
  static const char *const range_names[] = {"All", "This one", "From... to"};
  const char *l = "";
  value[0] = 0;
  switch (r) {
    case R_FORMAT:
      l = "Format";
      snprintf(value, size, "%s", E.labels[E.fi]);
      break;
    case R_NAME:
      l = "File";
      snprintf(value, size, "%s%s", E.base, extension(fmt()));
      break;
    case R_RANGE:
      l = "Sprites";
      if (E.range == 0) snprintf(value, size, "All (%ld)", E.last + 1);
      else if (E.range == 1) snprintf(value, size, "This one (%ld)", E.current + 1);
      else snprintf(value, size, "%s", range_names[2]);
      break;
    case R_FROM:
      l = "From";
      snprintf(value, size, "%ld", E.from + 1);
      break;
    case R_TO:
      l = "To";
      snprintf(value, size, "%ld", E.to + 1);
      break;
    case R_PAD:
      l = "64th byte";
      snprintf(value, size, "%s", E.pad ? "SpritePad attributes" : "Zero");
      break;
    case R_STYLE:
      l = "KickAss";
      snprintf(value, size, "%s", E.style ? ".bin imports" : "Raw bytes");
      break;
    case R_COLOURS:
      l = "Colour RAM";
      snprintf(value, size, "%s", E.colours ? "Yes" : "No");
      break;
    case R_ATTRS:
      l = "Attributes";
      snprintf(value, size, "%s", E.attributes ? "Yes" : "No");
      break;
    case R_CHARSET:
      l = "Charset";
      snprintf(value, size, "%s", E.charset ? "Yes" : "No");
      break;
    case R_ALSO:
      l = ".bin files";
      snprintf(value, size, "%s", E.also_bins ? "Save them too" : "Not now");
      break;
    case R_KX:
      l = "Column from";
      snprintf(value, size, "%ld", E.kx);
      break;
    case R_KY:
      l = "Row from";
      snprintf(value, size, "%ld", E.ky);
      break;
  }
  snprintf(label, 24, "%s", l);
}

static void ask_number(const char *hint, long *v, long shown_offset) {
  char now[24], buf[24];
  char *end;
  long x;
  snprintf(now, sizeof now, "%ld", *v + shown_offset);
  if (!prompt(hint, now, buf, sizeof buf, 5, 0)) return;
  x = strtol(buf, &end, 10);
  if (end != buf) *v = x - shown_offset;
}

/* A file name the SD card takes: the characters FAT refuses become -. */
static void ask_name(void) {
  char buf[BASE_MAX];
  char *p;
  if (!prompt("File name (the ending is added)", E.base, buf, sizeof buf, BASE_MAX - 1, 0) || !buf[0]) return;
  for (p = buf; *p; p++) {
    if (strchr("/\\:*?\"<>|", *p)) *p = '-';
  }
  c64_copy_cut(E.base, sizeof E.base, buf);
}

static void change_row(int r) {
  switch (r) {
    case R_FORMAT: {
      int k = choose("Format", E.labels, E.n_fmts, E.fi);
      if (k >= 0) E.fi = k;
      break;
    }
    case R_NAME: ask_name(); break;
    case R_RANGE: {
      char all[32], cur[32];
      const char *items[3];
      int k;
      snprintf(all, sizeof all, "All (%ld)", E.last + 1);
      snprintf(cur, sizeof cur, "This one (%ld)", E.current + 1);
      items[0] = all;
      items[1] = cur;
      items[2] = "From... to";
      k = choose("Sprites", items, 3, E.range);
      if (k >= 0) E.range = k;
      break;
    }
    case R_FROM: ask_number("First sprite", &E.from, 1); break;
    case R_TO: ask_number("Last sprite", &E.to, 1); break;
    case R_PAD: E.pad = !E.pad; break;
    case R_STYLE: E.style = !E.style; break;
    case R_COLOURS: E.colours = !E.colours; break;
    case R_ATTRS: E.attributes = !E.attributes; break;
    case R_CHARSET: E.charset = !E.charset; break;
    case R_ALSO: E.also_bins = !E.also_bins; break;
    case R_KX: ask_number("Koala picture: first column", &E.kx, 0); break;
    case R_KY: ask_number("Koala picture: first row", &E.ky, 0); break;
  }
}

static void draw_top(void) {
  char about[500], t[160];
  float y;
  ui_sheet(TOP_W);
  snprintf(t, sizeof t, "Export %s", name_of(E.asset));
  y = ui_title(16, 12, TOP_W - 32, t);
  about_text(about, sizeof about);
  y = ui_wrap(16, y + 4, TOP_W - 32, TS_BODY, UI_TEXT, 6, about);
  ui_text(16, SCREEN_H - 44, TS_SMALL, UI_MUTED, UI_LEFT, TOP_W - 32, "Saved in 3ds/C64-Pad/Exports on the SD card.");
  ui_hints("Tap a row (or A) to change it  X save  B cancel");
}

void export_dialog(void) {
  const float row_y = 8, row_h = 26, bar_y = SCREEN_H - 6 - 34;
  int sel = 0;
  if (app.closing || !setup()) return;
  while (ui_poll()) {
    int rows[16], n = rows_now(rows), i, act = -1, save = 0;
    if (sel >= n) sel = n - 1;
    if (ui_in.down & KEY_B) return;
    if (ui_in.repeat & KEY_UP && sel > 0) sel--;
    if (ui_in.repeat & KEY_DOWN && sel < n - 1) sel++;
    if (ui_in.down & KEY_A) act = sel;
    if (ui_in.down & KEY_X) save = 1;

    ui_begin();
    ui_top();
    draw_top();
    ui_bottom();
    ui_sheet(BOTTOM_W);
    for (i = 0; i < n; i++) {
      char label[24], value[160];
      float y = row_y + i * row_h;
      row_text(rows[i], label, value, sizeof value);
      if (i == sel) ui_rect(6, y, BOTTOM_W - 12, row_h, UI_ACCENT);
      ui_text(12, y + 6, TS_SMALL, UI_MUTED, UI_LEFT, 0, label);
      ui_text(92, y + 5, TS_BODY * 0.9f, i == sel ? UI_PRIMARY : UI_TEXT, UI_LEFT, BOTTOM_W - 92 - 12, value);
      ui_hline(10, BOTTOM_W - 10, y + row_h, UI_RULE_SOFT);
      if (ui_tap(6, y, BOTTOM_W - 12, row_h)) {
        sel = i;
        act = i;
      }
    }
    if (ui_button(12, bar_y, 140, 34, "Save", 1)) save = 1;
    if (ui_button(BOTTOM_W - 12 - 140, bar_y, 140, 34, "Cancel", 0)) {
      ui_end();
      return;
    }
    ui_end();

    if (act >= 0) change_row(rows[act]);
    else if (save && do_export()) return;
  }
  app.closing = 1;
}

/* ---- imports */

typedef struct Found {
  char path[PATH_MAX_LEN];
  char label[128];
} Found;

static int has_ending(const char *name, int koala) {
  const char *dot = strrchr(name, '.');
  if (!dot) return 0;
  return koala ? strcasecmp(dot, ".kla") == 0 || strcasecmp(dot, ".koa") == 0 : strcasecmp(dot, ".ctm") == 0;
}

static int scan(const char *dir, const char *shown, int koala, Found *out, int n, int max) {
  DIR *d = opendir(dir);
  struct dirent *de;
  if (!d) return n;
  while (n < max && (de = readdir(d))) {
    if (de->d_name[0] == '.' || !has_ending(de->d_name, koala)) continue;
    snprintf(out[n].path, sizeof out[n].path, "%s/%.255s", dir, de->d_name);
    snprintf(out[n].label, sizeof out[n].label, "%s/%.100s", shown, de->d_name);
    n++;
  }
  closedir(d);
  return n;
}

/* What the file holds and what it adds, on the top screen: returns 1 import
   the charset, 2 the charset and a screen, 0 cancel. */
static int confirm_import(const char *title, const char *file, const ImportPlan *p) {
  char text[1600];
  size_t o;
  int i, sel = 0, nb = p->map_w ? 3 : 2;
  const char *labels[3];
  if (p->map_w) {
    labels[0] = "Charset + screen";
    labels[1] = "Charset only";
    labels[2] = "Cancel";
  } else {
    labels[0] = "Import";
    labels[1] = "Cancel";
  }
  o = (size_t)snprintf(text, sizeof text, "%s%s%s\n", file, p->description[0] ? "  -  " : "", p->description);
  for (i = 0; i < p->n_facts && o < sizeof text; i++) o += (size_t)snprintf(text + o, sizeof text - o, "\n+ %s", p->facts[i]);
  for (i = 0; i < p->n_notes && o < sizeof text; i++) o += (size_t)snprintf(text + o, sizeof text - o, "\n* %s", p->notes[i]);
  if (app.closing) return 0;
  while (ui_poll()) {
    float bw = (BOTTOM_W - 24 - (nb - 1) * 6) / (float)nb, x = 12;
    if (ui_in.down & KEY_B) return 0;
    if (ui_in.repeat & KEY_LEFT && sel > 0) sel--;
    if (ui_in.repeat & KEY_RIGHT && sel < nb - 1) sel++;
    if (ui_in.down & KEY_A) return sel == nb - 1 ? 0 : p->map_w ? (sel == 0 ? 2 : 1) : 1;
    ui_begin();
    ui_top();
    ui_sheet(TOP_W);
    {
      float y = ui_title(16, 12, TOP_W - 32, title);
      ui_wrap(16, y + 2, TOP_W - 32, TS_SMALL, UI_TEXT, 13, text);
    }
    ui_bottom();
    ui_sheet(BOTTOM_W);
    ui_wrap(16, 16, BOTTOM_W - 32, TS_BODY, UI_TEXT, 5,
            p->map_w ? "Import it? The file has a screen too: add it with the charset, or just the charset."
                     : "Import it as a new charset?");
    for (i = 0; i < nb; i++) {
      if (ui_button(x, SCREEN_H - 12 - 34, bw, 34, labels[i], i == sel)) {
        ui_end();
        return i == nb - 1 ? 0 : p->map_w ? (i == 0 ? 2 : 1) : 1;
      }
      x += bw + 6;
    }
    ui_end();
  }
  app.closing = 1;
  return 0;
}

void import_file(int koala) {
  const char *title = koala ? "Import Koala picture" : "Import CharPad project";
  Found *found;
  const char **items;
  char text[400], base[80], cs_name[96], map_name[96];
  const char *file;
  char *bytes;
  size_t len;
  ImportPlan plan;
  int n, k, r, add_map;
  if (!app.project) return;
  if (!pro_gate(koala ? "Importing Koala pictures" : "Importing CharPad projects")) return;
  dir_ensure(IMPORTS_DIR);
  found = malloc(64 * sizeof *found);
  items = malloc(64 * sizeof *items);
  if (!found || !items) {
    free(found);
    free(items);
    return;
  }
  n = scan(IMPORTS_DIR, "Imports", koala, found, 0, 64);
  n = scan(EXPORTS_DIR, "Exports", koala, found, n, 64);
  if (n == 0) {
    snprintf(text, sizeof text, "No %s files found. Copy them to 3ds/C64-Pad/Imports on the SD card.",
             koala ? ".kla or .koa" : ".ctm");
    message(text);
    free(found);
    free(items);
    return;
  }
  for (k = 0; k < n; k++) items[k] = found[k].label;
  k = choose(title, items, n, 0);
  if (k < 0) {
    free(found);
    free(items);
    return;
  }
  bytes = file_read(found[k].path, &len);
  file = strrchr(found[k].label, '/') + 1;
  if (!bytes) {
    message("Could not read that file.");
    free(found);
    free(items);
    return;
  }
  r = koala ? c64_import_koala((const uint8_t *)bytes, len, &plan) : c64_import_ctm((const uint8_t *)bytes, len, &plan);
  free(bytes);
  if (r == 0) {
    message("Not enough memory to read that file.");
  } else if (r < 0 || plan.error[0]) {
    snprintf(text, sizeof text, "%.80s\n\n%s", file, plan.error);
    message(text);
  } else if ((add_map = confirm_import(title, file, &plan)) > 0) {
    add_map = add_map == 2;
    /* names: the file's, made unique as the app does */
    c64_import_base_name(file, base, sizeof base);
    c64_unique_name(app.project, "charsets", base, cs_name, sizeof cs_name);
    c64_unique_name(app.project, "maps", base, map_name, sizeof map_name);
    r = c64_import_build(&plan, app.project, cs_name, map_name, add_map);
    if (r <= 0) {
      message(r == 0 ? "Not enough memory for the imported charset." : "That file can't be imported.");
    } else {
      project_changed();
      if (add_map) open_map((int)c64_count(app.project, "maps") - 1);
      else open_charset((int)c64_count(app.project, "charsets") - 1);
      set_status(add_map ? "Imported a charset and a screen." : "Imported a charset.");
    }
  }
  c64_import_free(&plan);
  free(found);
  free(items);
}
