/* Charsets (see charset.h). */
#include "charset.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bitmap.h"
#include "model.h"
#include "sprites.h"

/* ---- helpers */

static JNode *bytes_field(const JNode *cs, const char *key) {
  JNode *b = j_get(cs, key);
  return b && b->type == J_BYTES ? b : NULL;
}

static int is_color(int c) { return c >= 0 && c <= 15; }

static int same_id(const JNode *a, const JNode *b) {
  if (!a || !b || a->type == J_OBJECT || a->type == J_ARRAY || a->type == J_BYTES ||
      a->type == J_WORDS) {
    return 0;
  }
  return j_equal(a, b);
}

/* Index i is a usable char (the app's checkIndex). */
static int valid_index(const JNode *cs, size_t i) { return i < c64_char_count(cs); }

static JNode *charsets_of(const JNode *project) {
  JNode *l = j_get(project, "charsets");
  return l && l->type == J_ARRAY ? l : NULL;
}

static JNode *maps_of(const JNode *project) {
  JNode *l = j_get(project, "maps");
  return l && l->type == J_ARRAY ? l : NULL;
}

/* ---- reading */

static const char *const mode_names[4] = {"hires", "multicolor", "ecm", "bitmap"};

CharsetMode c64_charset_mode(const JNode *cs) {
  const JNode *m = j_get(cs, "mode");
  int i;
  for (i = 1; i < 4; i++) {
    if (j_is_string(m, mode_names[i])) return (CharsetMode)i;
  }
  return CS_HIRES;
}

const char *c64_charset_mode_name(CharsetMode mode) {
  /* As unsigned: on ARM this enum is unsigned, so a ">= 0" test would warn. */
  return (unsigned)mode <= CS_BITMAP ? mode_names[mode] : "hires";
}

size_t c64_charset_size(const JNode *cs) {
  const JNode *c = bytes_field(cs, "colors");
  return c ? c->u.bytes.n : 0;
}

size_t c64_char_count(const JNode *cs) {
  return c64_charset_mode(cs) == CS_ECM ? 64 : c64_charset_size(cs);
}

size_t c64_code_count(const JNode *cs) {
  return c64_charset_mode(cs) == CS_ECM ? CHARSET_SIZE : c64_charset_size(cs);
}

uint8_t *c64_char_data(const JNode *cs, size_t i) {
  JNode *d = bytes_field(cs, "data");
  if (!d || !valid_index(cs, i) || (i + 1) * CHAR_BYTES > d->u.bytes.n) return NULL;
  return d->u.bytes.p + i * CHAR_BYTES;
}

static int raw_color(const JNode *cs, size_t i) {
  const JNode *c = bytes_field(cs, "colors");
  return c && i < c->u.bytes.n ? c->u.bytes.p[i] : 0;
}

int c64_char_mc(const JNode *cs, size_t i) {
  CharsetMode m = c64_charset_mode(cs);
  return m == CS_BITMAP || (m == CS_MULTICOLOR && raw_color(cs, i) >= 8);
}

int c64_char_color(const JNode *cs, size_t i) {
  int c = raw_color(cs, i);
  return c64_charset_mode(cs) == CS_MULTICOLOR ? c & 7 : c;
}

void c64_char_screen_colors(const JNode *cs, size_t i, int *s1, int *s2) {
  const JNode *s = bytes_field(cs, "screenColors");
  int v = s && i < s->u.bytes.n ? s->u.bytes.p[i] : 0;
  *s1 = v >> 4;
  *s2 = v & 15;
}

int c64_char_attribute(const JNode *cs, size_t i) {
  const JNode *a = bytes_field(cs, "attributes");
  return a && i < a->u.bytes.n ? a->u.bytes.p[i] : 0;
}

/* ecmBackgrounds[k], 0-based (an array, or bytes in an odd file). */
static int ecm_background(const JNode *cs, int k) {
  const JNode *e = j_get(cs, "ecmBackgrounds");
  long v = 0;
  if (e && e->type == J_ARRAY && (size_t)k < e->u.arr.n) j_as_int(e->u.arr.items[k], &v);
  if (e && e->type == J_BYTES && (size_t)k < e->u.bytes.n) v = e->u.bytes.p[k];
  return (int)v;
}

int c64_charset_register(const JNode *cs, CharSlot slot) {
  switch (slot) {
    case SLOT_BACKGROUND: return (int)c64_int(cs, "background", 6);
    case SLOT_MULTICOLOR1: return (int)c64_int(cs, "multicolor1", 11);
    case SLOT_MULTICOLOR2: return (int)c64_int(cs, "multicolor2", 12);
    case SLOT_ECM1: return ecm_background(cs, 0);
    case SLOT_ECM2: return ecm_background(cs, 1);
    case SLOT_ECM3: return ecm_background(cs, 2);
    default: return 0;
  }
}

int c64_slot_color(const JNode *cs, size_t i, CharSlot slot) {
  int s1, s2;
  switch (slot) {
    case SLOT_CHAR: return c64_char_color(cs, i);
    case SLOT_SCREEN1:
      c64_char_screen_colors(cs, i, &s1, &s2);
      return s1;
    case SLOT_SCREEN2:
      c64_char_screen_colors(cs, i, &s1, &s2);
      return s2;
    default: return c64_charset_register(cs, slot);
  }
}

int c64_char_pixel_colors(const JNode *cs, size_t i, int ecm_bg, int out[4]) {
  CharsetMode m = c64_charset_mode(cs);
  int bg = m == CS_ECM && ecm_bg > 0 ? ecm_background(cs, ecm_bg - 1)
                                     : c64_charset_register(cs, SLOT_BACKGROUND);
  out[0] = bg;
  if (m == CS_BITMAP) {
    c64_char_screen_colors(cs, i, &out[1], &out[2]);
    out[3] = c64_char_color(cs, i);
    return 4;
  }
  if (c64_char_mc(cs, i)) {
    out[1] = c64_charset_register(cs, SLOT_MULTICOLOR1);
    out[2] = c64_charset_register(cs, SLOT_MULTICOLOR2);
    out[3] = c64_char_color(cs, i);
    return 4;
  }
  out[1] = c64_char_color(cs, i);
  return 2;
}

/* Pixel values at hires resolution, 8x8. */
static void char_values(const JNode *cs, size_t i, uint8_t out[64]) {
  const uint8_t *d = c64_char_data(cs, i);
  int mc = c64_char_mc(cs, i), x, y;
  for (y = 0; y < 8; y++) {
    for (x = 0; x < 8; x++) {
      out[y * 8 + x] = d ? (uint8_t)bm_get(d, CHAR_SHAPE, mc, mc ? x / 2 : x, y) : 0;
    }
  }
}

void c64_render_char(const JNode *cs, size_t i, int ecm_bg, uint8_t out[64]) {
  int colors[4], k;
  uint8_t v[64];
  c64_char_pixel_colors(cs, i, ecm_bg, colors);
  char_values(cs, i, v);
  for (k = 0; k < 64; k++) out[k] = (uint8_t)colors[v[k]];
}

void c64_char_look(const JNode *cs, size_t i, int8_t out[64]) {
  int colors[4], k;
  uint8_t v[64];
  c64_char_pixel_colors(cs, i, 0, colors);
  char_values(cs, i, v);
  for (k = 0; k < 64; k++) out[k] = (int8_t)(v[k] == 0 ? -1 : colors[v[k]]);
}

void c64_attribute_label(const JNode *cs, int value, char *out, size_t size) {
  const JNode *names = j_get(cs, "attributeNames"), *n = NULL;
  if (value == 0) {
    snprintf(out, size, "None");
    return;
  }
  if (names && names->type == J_ARRAY && (size_t)value < names->u.arr.n) {
    n = names->u.arr.items[value];
  }
  if (n && n->type == J_STRING && n->u.text.len) {
    /* UTF-8, cut at a character boundary if it must be */
    size_t k = n->u.text.len < size ? n->u.text.len : size - 1;
    while (k > 0 && k < n->u.text.len && ((unsigned char)n->u.text.s[k] & 0xc0) == 0x80) k--;
    memcpy(out, n->u.text.s, k);
    out[k] = 0;
  } else {
    snprintf(out, size, "%X", value);
  }
}

/* ---- one charset */

int c64_charset_set_mode(JNode *cs, CharsetMode mode) {
  CharsetMode old = c64_charset_mode(cs);
  JNode *colors = bytes_field(cs, "colors");
  size_t i, size = c64_charset_size(cs);
  if (mode == old) return 1;
  if (size > CHARSET_SIZE || !colors) return -1;
  if (mode == CS_BITMAP && old == CS_MULTICOLOR) {
    JNode *sc = j_bytes(CHARSET_SIZE);
    int v = (c64_charset_register(cs, SLOT_MULTICOLOR1) << 4) |
            c64_charset_register(cs, SLOT_MULTICOLOR2);
    if (!sc) return 0;
    memset(sc->u.bytes.p, v & 0xff, CHARSET_SIZE);
    if (!j_set(cs, "screenColors", sc)) return 0;
  }
  if (!j_set(cs, "mode", j_string(mode_names[mode]))) return 0;
  if (mode == CS_MULTICOLOR || old == CS_MULTICOLOR) {
    /* every char a hires char, in a colour that shows on the background */
    int bg = c64_charset_register(cs, SLOT_BACKGROUND);
    for (i = 0; i < colors->u.bytes.n; i++) {
      int low = colors->u.bytes.p[i] & 7;
      colors->u.bytes.p[i] = (uint8_t)(low != bg ? low : bg == 1 ? 0 : 1);
    }
  }
  return 1;
}

static int set_register(JNode *cs, CharSlot slot, int color) {
  static const char *const keys[3] = {"background", "multicolor1", "multicolor2"};
  JNode *old, *ecm;
  size_t k, n, i;
  if (slot <= SLOT_MULTICOLOR2) return j_set(cs, keys[slot], j_int(color)) ? 1 : 0;
  /* [...cs.ecmBackgrounds] with one changed: always a plain array */
  old = j_get(cs, "ecmBackgrounds");
  k = (size_t)(slot - SLOT_ECM1);
  n = old && old->type == J_ARRAY ? old->u.arr.n : old && old->type == J_BYTES ? old->u.bytes.n : 0;
  if (n < k + 1) n = k + 1;
  ecm = j_array();
  if (!ecm) return 0;
  for (i = 0; i < n; i++) {
    JNode *item;
    if (i == k) item = j_int(color);
    else if (old && old->type == J_ARRAY && i < old->u.arr.n) item = j_clone(old->u.arr.items[i]);
    else if (old && old->type == J_BYTES && i < old->u.bytes.n) item = j_int(old->u.bytes.p[i]);
    else item = j_null(); /* a hole, written as null */
    if (!j_push(ecm, item)) {
      j_free(ecm);
      return 0;
    }
  }
  return j_set(cs, "ecmBackgrounds", ecm) ? 1 : 0;
}

int c64_set_slot_color(JNode *cs, size_t i, CharSlot slot, int color) {
  JNode *b;
  if (!is_color(color)) return -1;
  switch (slot) {
    case SLOT_CHAR:
      b = bytes_field(cs, "colors");
      if (!b || !valid_index(cs, i)) return -1;
      if (c64_charset_mode(cs) == CS_MULTICOLOR) {
        if (color > 7) return -1;
        color |= b->u.bytes.p[i] & 8;
      }
      b->u.bytes.p[i] = (uint8_t)color;
      return 1;
    case SLOT_SCREEN1:
    case SLOT_SCREEN2:
      b = bytes_field(cs, "screenColors");
      if (!b || !valid_index(cs, i) || i >= b->u.bytes.n) return -1;
      b->u.bytes.p[i] = (uint8_t)(slot == SLOT_SCREEN1 ? (color << 4) | (b->u.bytes.p[i] & 15)
                                                        : (b->u.bytes.p[i] & 0xf0) | color);
      return 1;
    default: return set_register(cs, slot, color);
  }
}

int c64_char_set_mc(JNode *cs, size_t i, int on) {
  JNode *b = bytes_field(cs, "colors");
  if (!b || !valid_index(cs, i) || c64_charset_mode(cs) != CS_MULTICOLOR) return -1;
  b->u.bytes.p[i] = (uint8_t)((b->u.bytes.p[i] & 7) | (on ? 8 : 0));
  return 1;
}

int c64_char_set_attribute(JNode *cs, size_t i, int value) {
  JNode *b = bytes_field(cs, "attributes");
  if (!b || !valid_index(cs, i) || i >= b->u.bytes.n) return -1;
  if (value < 0 || value >= ATTRIBUTE_COUNT) return -1;
  b->u.bytes.p[i] = (uint8_t)value;
  return 1;
}

int c64_charset_set_attribute_name(JNode *cs, int value, const char *utf8) {
  JNode *names = j_get(cs, "attributeNames"), *raw, *name;
  if (value <= 0 || value >= ATTRIBUTE_COUNT) return -1;
  if (!names || names->type != J_ARRAY || (size_t)value >= names->u.arr.n) return -1;
  raw = j_string(utf8);
  if (!raw) return 0;
  name = c64_trim_slice(raw, MAX_ATTRIBUTE_NAME);
  j_free(raw);
  if (!name) return 0;
  j_free(names->u.arr.items[value]);
  names->u.arr.items[value] = name;
  return 1;
}

int c64_char_rotate(JNode *cs, size_t i) {
  uint8_t *d = c64_char_data(cs, i), out[CHAR_BYTES];
  int x, y;
  if (!d || c64_char_mc(cs, i)) return -1;
  memset(out, 0, sizeof out);
  for (y = 0; y < 8; y++) {
    for (x = 0; x < 8; x++) {
      /* new(x, y) = old(y, 7 - x) */
      if (bm_get(d, CHAR_SHAPE, 0, y, 7 - x)) out[y] |= (uint8_t)(0x80 >> x);
    }
  }
  memcpy(d, out, CHAR_BYTES);
  return 1;
}

/* The per-char tables a copy or swap moves along with the pixels. */
static const char *const per_char[3] = {"colors", "screenColors", "attributes"};

int c64_char_copy(JNode *cs, size_t from, size_t to) {
  uint8_t *dt = c64_char_data(cs, to), *df = c64_char_data(cs, from);
  int k;
  if (!dt || !df) return -1;
  memmove(dt, df, CHAR_BYTES);
  for (k = 0; k < 3; k++) {
    JNode *b = bytes_field(cs, per_char[k]);
    if (b && from < b->u.bytes.n && to < b->u.bytes.n) b->u.bytes.p[to] = b->u.bytes.p[from];
  }
  return 1;
}

int c64_char_swap(JNode *cs, size_t a, size_t b) {
  uint8_t *da = c64_char_data(cs, a), *db = c64_char_data(cs, b), t[CHAR_BYTES];
  int k;
  if (!da || !db) return -1;
  memcpy(t, da, CHAR_BYTES);
  memmove(da, db, CHAR_BYTES);
  memcpy(db, t, CHAR_BYTES);
  for (k = 0; k < 3; k++) {
    JNode *f = bytes_field(cs, per_char[k]);
    if (f && a < f->u.bytes.n && b < f->u.bytes.n) {
      uint8_t v = f->u.bytes.p[a];
      f->u.bytes.p[a] = f->u.bytes.p[b];
      f->u.bytes.p[b] = v;
    }
  }
  return 1;
}

int c64_char_paste(JNode *cs, size_t i, const uint8_t bytes[8], int color, int attribute) {
  uint8_t *d = c64_char_data(cs, i);
  JNode *c = bytes_field(cs, "colors"), *a = bytes_field(cs, "attributes");
  if (!d || !c || !a || i >= a->u.bytes.n) return -1;
  memmove(d, bytes, CHAR_BYTES);
  c->u.bytes.p[i] = (uint8_t)color;
  a->u.bytes.p[i] = (uint8_t)attribute;
  return 1;
}

/* A per-char table at a new length, new entries filled with `fill`. */
static JNode *regrown(const JNode *old, size_t per, size_t size, uint8_t fill) {
  JNode *b = j_bytes(size * per);
  size_t keep;
  if (!b) return NULL;
  memset(b->u.bytes.p, fill, size * per);
  keep = old && old->type == J_BYTES ? old->u.bytes.n : 0;
  if (keep > size * per) keep = size * per;
  if (keep) memcpy(b->u.bytes.p, old->u.bytes.p, keep);
  return b;
}

int c64_charset_resize(JNode *cs, size_t size) {
  JNode *data, *colors, *screen, *attrs;
  uint8_t mc = (uint8_t)((c64_charset_register(cs, SLOT_MULTICOLOR1) << 4) |
                         c64_charset_register(cs, SLOT_MULTICOLOR2));
  if (c64_charset_mode(cs) != CS_BITMAP) return -1;
  if (size < CHARSET_SIZE || size > MAX_BITMAP_TILES) return -1;
  if (size == c64_charset_size(cs)) return 1;
  data = regrown(j_get(cs, "data"), CHAR_BYTES, size, 0);
  colors = regrown(j_get(cs, "colors"), 1, size, 14);
  screen = regrown(j_get(cs, "screenColors"), 1, size, mc);
  attrs = regrown(j_get(cs, "attributes"), 1, size, 0);
  if (!data || !colors || !screen || !attrs) {
    j_free(data);
    j_free(colors);
    j_free(screen);
    j_free(attrs);
    return 0;
  }
  /* existing keys: these keep their places and cannot fail */
  j_set(cs, "data", data);
  j_set(cs, "colors", colors);
  j_set(cs, "screenColors", screen);
  j_set(cs, "attributes", attrs);
  return 1;
}

int c64_charset_fill(JNode *cs, PetsciiSet set) {
  JNode *d = bytes_field(cs, "data");
  if (!d) return -1;
  memset(d->u.bytes.p, 0, d->u.bytes.n);
  if (set != PETSCII_NONE) {
    size_t n = d->u.bytes.n < CHARSET_SIZE * CHAR_BYTES ? d->u.bytes.n : CHARSET_SIZE * CHAR_BYTES;
    memcpy(d->u.bytes.p, c64_chargen_rom + (set == PETSCII_UPPER ? 0 : 2048), n);
  }
  return 1;
}

/* ---- charsets in a project */

/* highestCode: the blank and every cell. */
static long highest_code(const JNode *map) {
  const JNode *cells = j_get(map, "cells");
  long max = c64_int(map, "blank", 0);
  size_t i;
  if (cells && cells->type == J_WORDS) {
    for (i = 0; i < cells->u.words.n; i++) {
      if (cells->u.words.p[i] > max) max = cells->u.words.p[i];
    }
  }
  return max;
}

size_t c64_maps_using_charset(const JNode *project, const JNode *cs) {
  const JNode *maps = maps_of(project), *id = j_get(cs, "id");
  size_t i, n = 0;
  for (i = 0; maps && i < maps->u.arr.n; i++) {
    if (same_id(j_get(maps->u.arr.items[i], "charsetId"), id)) n++;
  }
  return n;
}

size_t c64_charset_trimmed_size(const JNode *project, const JNode *cs) {
  const JNode *maps = maps_of(project), *id = j_get(cs, "id"), *d = bytes_field(cs, "data");
  long last = -1, i;
  size_t k;
  for (k = 0; maps && k < maps->u.arr.n; k++) {
    const JNode *m = maps->u.arr.items[k];
    if (same_id(j_get(m, "charsetId"), id)) {
      long h = highest_code(m);
      if (h > last) last = h;
    }
  }
  for (i = (long)c64_charset_size(cs) - 1; d && i > last; i--) {
    size_t b;
    int any = 0;
    for (b = 0; b < CHAR_BYTES && (size_t)i * CHAR_BYTES + b < d->u.bytes.n; b++) {
      if (d->u.bytes.p[(size_t)i * CHAR_BYTES + b]) any = 1;
    }
    if (any) {
      last = i;
      break;
    }
  }
  return last + 1 > CHARSET_SIZE ? (size_t)(last + 1) : CHARSET_SIZE;
}

int c64_add_charset(JNode *project, const char *name_utf8, PetsciiSet start) {
  JNode *list = charsets_of(project), *init, *name, *cs;
  char buf[32];
  if (!list) return -1;
  if (name_utf8) {
    JNode *raw = j_string(name_utf8);
    if (!raw) return 0;
    name = c64_trim_slice(raw, (size_t)-1);
    j_free(raw);
    if (!name) return 0;
    if (name->u.text.len == 0) {
      j_free(name);
      return -1;
    }
  } else {
    /* nextName('Charset', charsets) */
    size_t n = list->u.arr.n + 1, i;
    int taken;
    do {
      snprintf(buf, sizeof buf, "Charset %lu", (unsigned long)n);
      taken = 0;
      for (i = 0; i < list->u.arr.n; i++) {
        if (j_is_string(j_get(list->u.arr.items[i], "name"), buf)) taken = 1;
      }
      if (taken) n++;
    } while (taken);
    name = j_string(buf);
    if (!name) return 0;
  }
  init = j_object();
  if (!init || !j_set(init, "name", name)) {
    j_free(init);
    return 0;
  }
  if (start != PETSCII_NONE) {
    JNode *data = j_bytes(CHARSET_SIZE * CHAR_BYTES);
    if (!data) {
      j_free(init);
      return 0;
    }
    memcpy(data->u.bytes.p, c64_chargen_rom + (start == PETSCII_UPPER ? 0 : 2048),
           CHARSET_SIZE * CHAR_BYTES);
    if (!j_set(init, "data", data)) {
      j_free(init);
      return 0;
    }
  }
  cs = c64_charset_create(init);
  return cs && j_push(list, cs) ? 1 : 0;
}

/* ---- matching chars between charsets (charset-match.ts) */

typedef struct LookTable {
  int8_t *looks; /* count x 64 */
  int *slots;    /* open addressing: index + 1, 0 = empty */
  size_t count, nslots;
} LookTable;

static unsigned long look_hash(const int8_t *look) {
  unsigned long h = 2166136261UL;
  int k;
  for (k = 0; k < 64; k++) h = ((h ^ (uint8_t)look[k]) * 16777619UL) & 0xffffffffUL;
  return h;
}

static void free_table(LookTable *t) {
  free(t->looks);
  free(t->slots);
}

/* Every char of cs, and the first char with each look. */
static int build_table(LookTable *t, const JNode *cs) {
  size_t i;
  t->count = c64_char_count(cs);
  t->nslots = 1;
  while (t->nslots < t->count * 2 + 2) t->nslots <<= 1;
  t->looks = malloc(t->count * 64 + 1);
  t->slots = calloc(t->nslots, sizeof(int));
  if (!t->looks || !t->slots) {
    free_table(t);
    return 0;
  }
  for (i = 0; i < t->count; i++) {
    size_t s;
    c64_char_look(cs, i, t->looks + i * 64);
    for (s = look_hash(t->looks + i * 64) & (t->nslots - 1); t->slots[s];
         s = (s + 1) & (t->nslots - 1)) {
      if (memcmp(t->looks + (t->slots[s] - 1) * 64, t->looks + i * 64, 64) == 0) break;
    }
    if (!t->slots[s]) t->slots[s] = (int)i + 1;
  }
  return 1;
}

static long first_with_look(const LookTable *t, const int8_t *look) {
  size_t s;
  for (s = look_hash(look) & (t->nslots - 1); t->slots[s]; s = (s + 1) & (t->nslots - 1)) {
    if (memcmp(t->looks + (t->slots[s] - 1) * 64, look, 64) == 0) return t->slots[s] - 1;
  }
  return -1;
}

/* switchMapCharset onto a copy of the map: the new map in *out. */
static int switched_map(const JNode *map, const JNode *from, const JNode *to, JNode **out) {
  JNode *m = j_clone(map), *cells;
  LookTable t;
  long *code = NULL, blank, maxc, c;
  uint8_t *used = NULL;
  size_t i;
  int changed = 0, r = 0;
  *out = NULL;
  if (!m || !j_set(m, "charsetId", j_clone(j_get(to, "id")))) goto done;
  if (c64_charset_mode(from) == CS_ECM || c64_charset_mode(to) == CS_ECM ||
      same_id(j_get(from, "id"), j_get(to, "id"))) {
    *out = m;
    return 1;
  }
  cells = j_get(m, "cells");
  blank = c64_int(m, "blank", 0);
  maxc = highest_code(m);
  if (blank < 0 || maxc >= (long)c64_char_count(from)) {
    r = -1; /* the app's charLook would throw: a code past the charset */
    goto done;
  }
  memset(&t, 0, sizeof t);
  if (!build_table(&t, to)) goto done;
  used = calloc((size_t)maxc + 1, 1);
  code = malloc(((size_t)maxc + 1) * sizeof *code);
  if (!used || !code) {
    free_table(&t);
    goto done;
  }
  used[blank] = 1;
  for (i = 0; cells && cells->type == J_WORDS && i < cells->u.words.n; i++) {
    used[cells->u.words.p[i]] = 1;
  }
  for (c = 0; c <= maxc; c++) {
    int8_t look[64];
    long target;
    code[c] = c;
    if (!used[c]) continue;
    c64_char_look(from, (size_t)c, look);
    if ((size_t)c < t.count && memcmp(t.looks + c * 64, look, 64) == 0) target = c;
    else target = first_with_look(&t, look);
    if (target >= 0 && target != c) {
      code[c] = target;
      changed = 1;
    }
  }
  free_table(&t);
  if (changed && cells && cells->type == J_WORDS) {
    for (i = 0; i < cells->u.words.n; i++) {
      cells->u.words.p[i] = (uint16_t)code[cells->u.words.p[i]];
    }
  }
  if (!j_set(m, "blank", j_int(code[blank]))) goto done;
  *out = m;
  m = NULL;
  r = 1;
done:
  j_free(m);
  free(used);
  free(code);
  return r;
}

/* checkMapCodes, with map k read from moved[k] when that is set, and
   charset `gone` left out. */
static int codes_fit(const JNode *project, JNode *const *moved, const JNode *gone) {
  const JNode *charsets = charsets_of(project), *maps = maps_of(project);
  size_t i, k;
  for (i = 0; maps && i < maps->u.arr.n; i++) {
    const JNode *m = moved[i] ? moved[i] : maps->u.arr.items[i], *id = j_get(m, "charsetId");
    for (k = 0; charsets && k < charsets->u.arr.n; k++) {
      const JNode *cs = charsets->u.arr.items[k];
      if (cs != gone && same_id(j_get(cs, "id"), id)) {
        if (highest_code(m) >= (long)c64_code_count(cs)) return 0;
        break;
      }
    }
  }
  return 1;
}

int c64_switch_map_charset(JNode *project, size_t m, size_t cs_to) {
  JNode *maps = maps_of(project), *charsets = charsets_of(project), *out, *from = NULL;
  size_t k;
  int r;
  if (!maps || !charsets || m >= maps->u.arr.n || cs_to >= charsets->u.arr.n) return -1;
  for (k = 0; k < charsets->u.arr.n; k++) {
    if (same_id(j_get(charsets->u.arr.items[k], "id"), j_get(maps->u.arr.items[m], "charsetId"))) {
      from = charsets->u.arr.items[k];
    }
  }
  if (!from) return -1;
  r = switched_map(maps->u.arr.items[m], from, charsets->u.arr.items[cs_to], &out);
  if (r != 1) return r;
  j_free(maps->u.arr.items[m]);
  maps->u.arr.items[m] = out;
  return 1;
}

int c64_remove_charset(JNode *project, size_t i, long reassign) {
  JNode *charsets = charsets_of(project), *maps = maps_of(project), *cs, *to = NULL, **moved;
  size_t k;
  int r = 1;
  if (!charsets || !maps || i >= charsets->u.arr.n) return -1;
  cs = charsets->u.arr.items[i];
  if (c64_maps_using_charset(project, cs) > 0) {
    if (reassign < 0 || (size_t)reassign == i || (size_t)reassign >= charsets->u.arr.n) return -1;
    to = charsets->u.arr.items[reassign];
  }
  /* the maps that move, made and checked before anything changes (only
     those are copied: a big map is megabytes) */
  moved = calloc(maps->u.arr.n + 1, sizeof *moved);
  if (!moved) return 0;
  for (k = 0; to && k < maps->u.arr.n && r == 1; k++) {
    if (same_id(j_get(maps->u.arr.items[k], "charsetId"), j_get(cs, "id"))) {
      r = switched_map(maps->u.arr.items[k], cs, to, &moved[k]);
    }
  }
  if (r == 1 && !codes_fit(project, moved, cs)) r = -1;
  for (k = 0; k < maps->u.arr.n; k++) {
    if (!moved[k]) continue;
    if (r == 1) {
      j_free(maps->u.arr.items[k]);
      maps->u.arr.items[k] = moved[k];
    } else {
      j_free(moved[k]);
    }
  }
  free(moved);
  if (r == 1) j_free(j_take_at(charsets, i));
  return r;
}
