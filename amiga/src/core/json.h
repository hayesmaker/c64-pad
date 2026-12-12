/*
 * JSON with JavaScript semantics, so .c64pad files round-trip byte for byte
 * with the TypeScript app (src/storage/project-file.ts):
 *
 * - Objects keep key order. Setting an existing key keeps its position, a new
 *   key goes last, and a duplicate key while parsing keeps the first position
 *   with the last value: as JS objects and JSON.parse behave.
 * - {"$bytes": base64} and {"$words": base64} decode to byte / 16-bit arrays
 *   (the app's Uint8Array / Uint16Array) and are written back canonically.
 * - Output matches JSON.stringify(value, null, 2): escaping, number format.
 * - Strings are UTF-8; a lone UTF-16 surrogate (legal in JS strings) is kept
 *   as its 3-byte encoding (WTF-8) and written as \udxxx.
 */
#ifndef C64PAD_JSON_H
#define C64PAD_JSON_H

#include <stddef.h>
#include <stdint.h>

typedef enum JType {
  J_NULL,
  J_FALSE,
  J_TRUE,
  J_NUMBER, /* text holds the number as JS prints it (e.g. "1.5", "1e+21") */
  J_STRING,
  J_ARRAY,
  J_OBJECT,
  J_BYTES, /* {"$bytes": ...} */
  J_WORDS  /* {"$words": ...}, little-endian in the file */
} JType;

typedef struct JNode JNode;

typedef struct JStr {
  char *s; /* NUL-terminated, but may also contain NULs: use len */
  size_t len;
} JStr;

struct JNode {
  JType type;
  union {
    JStr text; /* J_NUMBER, J_STRING */
    struct {
      JNode **items;
      size_t n, cap;
    } arr;
    struct {
      JStr *keys;
      JNode **vals;
      size_t n, cap;
    } obj;
    struct {
      uint8_t *p;
      size_t n;
    } bytes;
    struct {
      uint16_t *p;
      size_t n;
    } words;
  } u;
};

/* Parsing. On failure returns NULL and writes a message to err. */
JNode *j_parse(const char *text, size_t len, char *err, size_t errlen);

/* Called now and then during j_parse with how far it has got (both in the
   same units), for a progress bar. NULL (the default) for none. */
typedef void (*JProgress)(size_t done, size_t total);
extern JProgress j_progress;

/* JSON.stringify(node, null, 2). Returns a malloc'd buffer, or NULL. */
char *j_stringify(const JNode *node, size_t *out_len);

void j_free(JNode *node);
JNode *j_clone(const JNode *node);

/* Constructors (NULL when out of memory). */
JNode *j_null(void);
JNode *j_bool(int value);
JNode *j_int(long value);
JNode *j_string(const char *s);
JNode *j_string_len(const char *s, size_t len);
JNode *j_array(void);
JNode *j_object(void);
JNode *j_bytes(size_t n); /* zero-filled */
JNode *j_words(size_t n); /* zero-filled */

/* Objects. Keys are NUL-terminated here (model keys never contain NUL). */
JNode *j_get(const JNode *obj, const char *key);
/* Set key to val (taking ownership); keeps an existing key's position.
   Returns 0 when out of memory (val is freed). */
int j_set(JNode *obj, const char *key, JNode *val);
/* Same, with a key that may contain NULs. */
int j_set_len(JNode *obj, const char *key, size_t klen, JNode *val);
/* Removes and frees the value; returns 1 if the key was there. */
int j_remove(JNode *obj, const char *key);

/* Arrays. j_push takes ownership (val is freed on failure). */
int j_push(JNode *arr, JNode *val);

/* Deep equality (object keys in order, as JSON.stringify would compare). */
int j_equal(const JNode *a, const JNode *b);
/* Roughly how much memory a tree takes, for budgeting undo history. */
size_t j_mem_size(const JNode *n);

/* Arrays: insert at index (ownership taken, freed on failure); take out the
   item at index, which the caller then owns (NULL if out of range). */
int j_insert(JNode *arr, size_t index, JNode *val);
JNode *j_take_at(JNode *arr, size_t index);

/* Value helpers. */
int j_is_string(const JNode *n, const char *s);
/* 1 if n is a number holding an integer in long range (stored in *out). */
int j_as_int(const JNode *n, long *out);
/* JS String(value), as UTF-8 in a malloc'd buffer. NULL node = undefined. */
char *j_js_string(const JNode *n, size_t *out_len);

/* Base64 as the app's src/storage/bytes.ts. Decode returns 0 if invalid. */
char *j_base64_encode(const uint8_t *p, size_t n, size_t *out_len);
int j_base64_decode(const char *s, size_t len, uint8_t **out, size_t *out_n);

#endif
