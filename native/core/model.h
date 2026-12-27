/*
 * The C64-Pad project model, ported from src/c64/{project,sprite-set,sprite,
 * charset,charmap}.ts and src/storage/project-file.ts.
 *
 * A project is kept as its JSON tree (see json.h): each constructor below
 * rebuilds an object the way its TypeScript counterpart does
 * ({ ...defaults, ...init, ...fixups }), so key order, defaults and unknown
 * keys come out exactly as the app writes them.
 */
#ifndef C64PAD_MODEL_H
#define C64PAD_MODEL_H

#include <stddef.h>
#include <stdint.h>

#include "json.h"

#define PROJECT_VERSION 5
#define PROJECT_FILE_FORMAT "c64pad-project"
#define PROJECT_FILE_EXTENSION ".c64pad"

#define SPRITE_BYTES 63
#define CHAR_BYTES 8
#define CHARSET_SIZE 256
#define MAX_BITMAP_TILES 1024
#define ATTRIBUTE_COUNT 16
#define MAX_ATTRIBUTE_NAME 24
#define MAX_MAP_SIZE 1024
#define MAX_CODE (MAX_BITMAP_TILES - 1)
#define SCREEN_WIDTH 40
#define SCREEN_HEIGHT 25
#define CELL_COLOR_NONE 0xff
#define MAX_SPRITE_OFFSET 32 /* pixels placed sprites can be moved */
#define MAX_HISTORY 50 /* earlier versions a project remembers */

typedef enum ModelStatus {
  MODEL_OK,
  MODEL_NOT_JSON,     /* "Not a valid project file (...)" */
  MODEL_NOT_PROJECT,  /* "Not a C64-Pad project file" */
  MODEL_TOO_NEW,      /* saved by a newer C64-Pad */
  MODEL_TOO_OLD,      /* format 1-4: the native ports only read v5 */
  MODEL_DAMAGED,      /* "Project data is damaged (...)" and friends */
  MODEL_NO_MEMORY
} ModelStatus;

/*
 * Parses a .c64pad file and validates it as the app's importProjectFile does.
 * On success *out is the project object (free with j_free). On failure a
 * message for the user is written to err.
 */
ModelStatus c64_project_load(const char *text, size_t len, JNode **out,
                             char *err, size_t errlen);

/* The .c64pad text for a project (exportProjectFile). malloc'd, or NULL. */
char *c64_project_save(JNode *project, size_t *out_len);

/*
 * createProject(): one sprite set, one charset and a 40x25 map using it.
 * iso_now is the creation time as toISOString() gives it
 * ("2026-12-12T03:04:05.678Z").
 */
JNode *c64_project_new(const char *name, const char *iso_now);

/* createSprite(init) and createSpriteSet(init): init (an object, or NULL) is
   spread over the defaults and freed. NULL when out of memory or invalid. */
JNode *c64_sprite_create(JNode *init);
JNode *c64_sprite_set_create(JNode *init);
JNode *c64_charset_create(JNode *init);
JNode *c64_charmap_create(JNode *init);

/* String(v).trim().slice(0, max_units) (UTF-16 units), as a new node. */
JNode *c64_trim_slice(const JNode *v, size_t max_units);

/* A string field's UTF-8 text ("" when missing or not a string). */
const char *c64_text(const JNode *obj, const char *key, size_t *len);
/* Items in one of a project's lists ("spriteSets", "charsets", "maps"). */
size_t c64_count(const JNode *project, const char *list);
/* The charset a map uses, or NULL. */
const JNode *c64_map_charset(const JNode *project, const JNode *map);

/* Sets a project text field (name, program, notes, dateDesigned) in place.
   Returns 1 if the text changed, 0 if not, -1 when out of memory. */
int c64_project_set_text(JNode *project, const char *key, const char *utf8);
/* Sets the display palette by id. Returns 1 if changed, -1 if unknown. */
int c64_project_set_palette(JNode *project, const char *id);
/* touchProject(): stamps updatedAt (an ISO time) when saving. */
int c64_project_touch(JNode *project, const char *iso_now);

/* crypto.randomUUID(): a v4 UUID. The platform seeds the generator. */
void c64_seed_ids(uint32_t seed);
void c64_new_id(char out[37]);

#endif
