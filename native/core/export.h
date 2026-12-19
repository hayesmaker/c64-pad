/*
 * Exports, ported from the app's src/export/sprites.ts and chars.ts: raw
 * .bin tables, KickAssembler source and the lines that .import a .bin,
 * SpritePad .spd, CharPad .ctm and Koala pictures. The output must be byte
 * for byte what the app writes (tests/test_export.c checks it against the
 * app's own exporters).
 *
 * Each export appends to an ExportBuf and returns 1 when done, 0 when out of
 * memory and -1 when the app would refuse (it throws). Text is UTF-8, as the
 * app saves it. Warnings (things a format can't hold) are lines in `warn`,
 * each ending "\n"; warn may be NULL.
 */
#ifndef C64PAD_EXPORT_H
#define C64PAD_EXPORT_H

#include <stddef.h>
#include <stdint.h>

#include "json.h"

typedef struct ExportBuf {
  uint8_t *p;
  size_t n, cap;
  int oom; /* an append ran out of memory */
} ExportBuf;

void export_buf_free(ExportBuf *b);
void export_buf_put(ExportBuf *b, const void *data, size_t n);

/* safeFileName: runs of anything but letters, digits, _ . - become one -,
   with none at either end ("untitled" when nothing is left). */
void c64_safe_file_name(const char *name_utf8, char *out, size_t size);

/* asmLabel: a KickAssembler identifier from a name (UTF-8). */
void c64_asm_label(const char *name, const char *fallback, char *out, size_t size);

/* ---- sprites: sprites from..to (inclusive) of a set */

/* pad_attributes: the 64th byte is the SpritePad attribute byte, not 0. */
int c64_export_sprites_bin(const JNode *set, long from, long to, int pad_attributes, ExportBuf *out);
/* exportSpritesKickAss: a program that shows them (background: the screen). */
int c64_export_sprites_kickass(const JNode *set, long from, long to, int pad_attributes, int background,
                               const char *project_name, ExportBuf *out);
/* spritesBinsProgram: a program that imports the .bin and shows them. */
int c64_export_sprites_bins_program(const JNode *set, const char *file_name, long from, long to, int background,
                                    const char *project_name, ExportBuf *out);
/* spritesImport: KickAssembler lines that .import the .bin. */
int c64_export_sprites_import(const JNode *set, const char *file_name, long from, long to,
                              ExportBuf *out);
/* SpritePad SPD version 1 of the whole set. */
int c64_export_sprites_spd(const JNode *set, int background, ExportBuf *out, ExportBuf *warn);

/* ---- charsets */

int c64_charset_wide_tiles(const JNode *cs); /* more than 256 tiles */
int c64_charset_has_attributes(const JNode *cs);
int c64_export_charset_bin(const JNode *cs, ExportBuf *out);
int c64_export_char_colors(const JNode *cs, ExportBuf *out);
int c64_export_char_screen_colors(const JNode *cs, ExportBuf *out);
int c64_export_char_attributes(const JNode *cs, ExportBuf *out);
/* KickAssembler programs (BasicUpstart, code that shows it, the data). */
int c64_export_charset_kickass(const JNode *cs, const char *project_name, ExportBuf *out);
/* charsetBinsImport: file names, or NULL for a table not exported. */
int c64_export_charset_bins_import(const JNode *cs, const char *chars, const char *colours,
                                   const char *screen, const char *attributes, ExportBuf *out);

/* ---- maps (with the charset they use) */

int c64_export_map_low(const JNode *map, ExportBuf *out); /* the .bin: codes, or low bytes */
int c64_export_map_high(const JNode *map, ExportBuf *out);
int c64_export_map_colors(const JNode *map, const JNode *cs, ExportBuf *out);
int c64_export_map_screen_ram(const JNode *map, const JNode *cs, ExportBuf *out);
int c64_export_map_attributes(const JNode *map, const JNode *cs, ExportBuf *out);
int c64_export_map_kickass(const JNode *map, const JNode *cs, const char *project_name, int colours,
                           int attributes, int charset, ExportBuf *out);
/* charsetBinsProgram: a program that imports the .bins (names or NULL). */
int c64_export_charset_bins_program(const JNode *cs, const char *chars, const char *colours, const char *screen,
                                    const char *attributes, const char *project_name, ExportBuf *out);
/* mapBinsProgram: the map's .bins and charset_chars (the charset's chars
   .bin, or NULL). */
int c64_export_map_bins_program(const JNode *map, const JNode *cs, const char *map_file, const char *map_high,
                                const char *colours, const char *screen, const char *attributes,
                                const char *charset_chars, const char *project_name, ExportBuf *out);
/* mapBinsImport: file names, or NULL. */
int c64_export_map_bins_import(const JNode *map, const JNode *cs, const char *map_file,
                               const char *map_high, const char *colours, const char *screen,
                               const char *attributes, ExportBuf *out);
/* A Koala picture: the 40x25 screen of a bitmap map from (x, y). */
int c64_export_koala(const JNode *map, const JNode *cs, long x, long y, ExportBuf *out);
/* A CharPad project (version 7, or 8 for more than 256 tiles). */
int c64_export_ctm(const JNode *map, const JNode *cs, ExportBuf *out, ExportBuf *warn);

#endif
