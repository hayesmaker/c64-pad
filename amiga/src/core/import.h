/*
 * Importing files as a new charset and screen map, ported from the app's
 * src/import: CharPad projects (.ctm versions 5-9, import/charpad) and Koala
 * pictures (.kla / .koa, import/koala). Reading a file gives a plan: what
 * the file holds (facts), what changes on the way in (notes), or why it
 * can't come in (error). Building the plan adds the charset, and the map if
 * wanted, to a project exactly as the app does.
 *
 * Texts are UTF-8, word for word the app's.
 */
#ifndef C64PAD_IMPORT_H
#define C64PAD_IMPORT_H

#include <stddef.h>
#include <stdint.h>

#include "charset.h"
#include "json.h"

#define IMPORT_MAX_FACTS 4
#define IMPORT_MAX_NOTES 6

typedef struct ImportPlan {
  char description[48]; /* "CharPad file version 7", or "" */
  char error[240];      /* non-empty: it can't be imported */
  char facts[IMPORT_MAX_FACTS][96];
  int n_facts;
  char notes[IMPORT_MAX_NOTES][240];
  int n_notes;
  CharsetMode mode;
  long chars;        /* chars that come in */
  long map_w, map_h; /* 0 x 0: no map */

  /* what building needs (owned by the plan) */
  uint8_t *data, *colors, *screen_colors, *attributes; /* per char, `chars` of them */
  uint16_t *cells;
  uint8_t *cell_colors; /* Koala: NULL when every cell has its char's colours */
  int background, mc1, mc2, ecm[3];
  int multicolor_rest; /* chars past the file's are hires (colour & 7) */
  int koala;           /* a Koala picture: no registers, attributes or ECM colours of its own */
} ImportPlan;

/* Read a file. 1: read (plan->error may still say it can't come in);
   -1: not readable, plan->error says why; 0: out of memory. */
int c64_import_ctm(const uint8_t *bytes, size_t len, ImportPlan *plan);
int c64_import_koala(const uint8_t *bytes, size_t len, ImportPlan *plan);

/* Adds the charset, and with add_map the map, to the project (names UTF-8).
   1 done, 0 out of memory, -1 the plan can't be built. */
int c64_import_build(const ImportPlan *plan, JNode *project, const char *charset_name,
                     const char *map_name, int add_map);
void c64_import_free(ImportPlan *plan);

/* uniqueName: base, or "base 2", "base 3"... not used in list ("charsets"
   or "maps" of the project). */
void c64_unique_name(const JNode *project, const char *list, const char *base, char *out, size_t size);
/* ctmBaseName / koalaBaseName: the file name without .ctm (.kla, .koa), or
   "Imported". */
void c64_import_base_name(const char *file, char *out, size_t size);

#endif
