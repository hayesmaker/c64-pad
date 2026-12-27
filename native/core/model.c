#include "model.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "palette.h"

typedef struct Ctx {
  char *err;
  size_t errlen;
  ModelStatus status;
} Ctx;

static void set_error(Ctx *c, ModelStatus status, const char *fmt, ...) {
  va_list ap;
  if (c->status != MODEL_OK) return;
  c->status = status;
  if (c->err && c->errlen) {
    va_start(ap, fmt);
    vsnprintf(c->err, c->errlen, fmt, ap);
    va_end(ap);
  }
}

/* A broken constraint: the app's "Project data is damaged (...)". */
static void damaged(Ctx *c, const char *fmt, ...) {
  char msg[160];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);
  set_error(c, MODEL_DAMAGED, "Project data is damaged (%s)", msg);
}

static void no_memory(Ctx *c) {
  set_error(c, MODEL_NO_MEMORY, "Not enough memory to open the project");
}

/* ---- ids (crypto.randomUUID) */

static uint32_t id_state = 0x2545f491u;

void c64_seed_ids(uint32_t seed) { id_state = seed ? seed : 0x2545f491u; }

static uint32_t next_random(void) {
  /* xorshift32 */
  id_state ^= id_state << 13;
  id_state ^= id_state >> 17;
  id_state ^= id_state << 5;
  return id_state;
}

void c64_new_id(char out[37]) {
  static const char hex[] = "0123456789abcdef";
  uint8_t b[16];
  int i, o = 0;
  for (i = 0; i < 16; i += 4) {
    uint32_t r = next_random();
    b[i] = (uint8_t)r;
    b[i + 1] = (uint8_t)(r >> 8);
    b[i + 2] = (uint8_t)(r >> 16);
    b[i + 3] = (uint8_t)(r >> 24);
  }
  b[6] = (uint8_t)((b[6] & 0x0f) | 0x40);
  b[8] = (uint8_t)((b[8] & 0x3f) | 0x80);
  for (i = 0; i < 16; i++) {
    if (i == 4 || i == 6 || i == 8 || i == 10) out[o++] = '-';
    out[o++] = hex[b[i] >> 4];
    out[o++] = hex[b[i] & 15];
  }
  out[o] = 0;
}

static JNode *new_id_node(void) {
  char id[37];
  c64_new_id(id);
  return j_string(id);
}

/* ---- JS helpers */

static int is_nullish(const JNode *n) { return !n || n->type == J_NULL; }

/* JS truthiness, for `init.data ? ... : ...` and `if (map.cellColors)`. */
static int is_truthy(const JNode *n) {
  if (is_nullish(n) || n->type == J_FALSE) return 0;
  if (n->type == J_NUMBER) return strcmp(n->u.text.s, "0") != 0;
  if (n->type == J_STRING) return n->u.text.len != 0;
  return 1;
}

/* Number.isInteger(v) && v >= lo && v <= hi. */
static int int_in(const JNode *n, long lo, long hi, long *out) {
  long v;
  if (!j_as_int(n, &v) || v < lo || v > hi) return 0;
  if (out) *out = v;
  return 1;
}

/* The value for a message, as a template literal would show it. */
static const char *show(const JNode *n, char *buf, size_t len) {
  size_t slen;
  char *s = j_js_string(n, &slen);
  snprintf(buf, len, "%s", s ? s : "?");
  free(s);
  return buf;
}

/* Moves every key of src into dst ({ ...dst, ...src }); frees src. */
static int spread(JNode *dst, JNode *src) {
  size_t i;
  int ok = 1;
  if (src && src->type == J_OBJECT) {
    for (i = 0; i < src->u.obj.n; i++) {
      JNode *v = src->u.obj.vals[i];
      src->u.obj.vals[i] = NULL;
      if (ok && !j_set_len(dst, src->u.obj.keys[i].s, src->u.obj.keys[i].len,
                           v)) {
        ok = 0;
      } else if (!ok) {
        j_free(v);
      }
    }
  }
  j_free(src);
  return ok;
}

/* Takes a value out of an object, leaving the key undefined. */
static JNode *steal(JNode *obj, const char *key) {
  size_t i, klen = strlen(key);
  for (i = 0; i < obj->u.obj.n; i++) {
    JStr *k = &obj->u.obj.keys[i];
    if (k->len == klen && memcmp(k->s, key, klen) == 0) {
      JNode *v = obj->u.obj.vals[i];
      obj->u.obj.vals[i] = NULL;
      return v;
    }
  }
  return NULL;
}

/* SameValueZero for the values ids can hold. */
static int same_value(const JNode *a, const JNode *b) {
  if (!a || !b) return a == b;
  if (a->type != b->type) return 0;
  switch (a->type) {
    case J_NULL:
    case J_TRUE:
    case J_FALSE:
      return 1;
    case J_NUMBER:
    case J_STRING:
      return a->u.text.len == b->u.text.len &&
             memcmp(a->u.text.s, b->u.text.s, a->u.text.len) == 0;
    default:
      return a == b; /* objects: identity */
  }
}

static int check_color(Ctx *c, const JNode *n, const char *what) {
  char b[48];
  if (int_in(n, 0, 15, NULL)) return 1;
  damaged(c, "%s %s is not 0-15", what, show(n, b, sizeof b));
  return 0;
}

static JNode *filled_bytes(size_t n, uint8_t value) {
  JNode *b = j_bytes(n);
  if (b) memset(b->u.bytes.p, value, n);
  return b;
}

/* ---- UTF-16 semantics on UTF-8 (WTF-8) text, for trim() and slice() */

static unsigned long next_cp(const char *s, size_t len, size_t *i) {
  const unsigned char *u = (const unsigned char *)s;
  unsigned long cp = u[*i];
  (void)len; /* the parser only produces well-formed WTF-8 */
  if (cp >= 0xf0) {
    cp = ((cp & 7) << 18) | ((unsigned long)(u[*i + 1] & 0x3f) << 12) |
         ((unsigned long)(u[*i + 2] & 0x3f) << 6) | (u[*i + 3] & 0x3f);
    *i += 4;
  } else if (cp >= 0xe0) {
    cp = ((cp & 15) << 12) | ((unsigned long)(u[*i + 1] & 0x3f) << 6) |
         (u[*i + 2] & 0x3f);
    *i += 3;
  } else if (cp >= 0xc0) {
    cp = ((cp & 31) << 6) | (u[*i + 1] & 0x3f);
    *i += 2;
  } else {
    *i += 1;
  }
  return cp;
}

/* String.prototype.trim()'s WhiteSpace and LineTerminator. */
static int is_js_space(unsigned long cp) {
  return cp == 0x09 || cp == 0x0a || cp == 0x0b || cp == 0x0c ||
         cp == 0x0d || cp == 0x20 || cp == 0xa0 || cp == 0x1680 ||
         (cp >= 0x2000 && cp <= 0x200a) || cp == 0x2028 || cp == 0x2029 ||
         cp == 0x202f || cp == 0x205f || cp == 0x3000 || cp == 0xfeff;
}

/* String(v).trim().slice(0, max), as a new string node. */
static JNode *trim_slice(const JNode *v, size_t max_units) {
  size_t len, i = 0, start = 0, end = 0, units = 0, cut;
  char *s = j_js_string(v, &len);
  JNode *out;
  int first = 1;
  if (!s) return NULL;
  while (i < len) {
    size_t at = i;
    unsigned long cp = next_cp(s, len, &i);
    if (!is_js_space(cp)) {
      if (first) start = at;
      first = 0;
      end = i;
    }
  }
  if (first) start = end = 0;
  /* slice by UTF-16 code units; a pair cut in half leaves its high half */
  i = start;
  cut = start;
  while (i < end && units < max_units) {
    unsigned long cp = next_cp(s, len, &i);
    if (cp >= 0x10000) {
      if (units + 2 > max_units) {
        unsigned long hi = 0xd800 + ((cp - 0x10000) >> 10);
        char tail[3];
        tail[0] = (char)(0xe0 | (hi >> 12));
        tail[1] = (char)(0x80 | ((hi >> 6) & 0x3f));
        tail[2] = (char)(0x80 | (hi & 0x3f));
        out = j_string_len(s + start, cut - start + 3);
        if (out) memcpy(out->u.text.s + (cut - start), tail, 3);
        free(s);
        return out;
      }
      units += 2;
    } else {
      units += 1;
    }
    cut = i;
  }
  out = j_string_len(s + start, cut - start);
  free(s);
  return out;
}

/* ---- createSprite */

static JNode *create_sprite(Ctx *c, JNode *init) {
  JNode *s = j_object();
  JNode *data;
  if (!s || !j_set(s, "id", new_id_node()) || !j_set(s, "name", j_string("Sprite")) ||
      !j_set(s, "notes", j_string("")) ||
      !j_set(s, "mode", j_string("multicolor")) || !j_set(s, "color", j_int(10)) ||
      !j_set(s, "data", j_bytes(SPRITE_BYTES)) ||
      !j_set(s, "expandX", j_bool(0)) || !j_set(s, "expandY", j_bool(0)) ||
      !j_set(s, "overlayId", j_null()) || !spread(s, init)) {
    j_free(s);
    no_memory(c);
    return NULL;
  }
  data = j_get(s, "data");
  if (!check_color(c, j_get(s, "color"), "Sprite colour")) goto bad;
  if (!data || data->type != J_BYTES || data->u.bytes.n != SPRITE_BYTES) {
    damaged(c, "Sprite data must be %d bytes", SPRITE_BYTES);
    goto bad;
  }
  return s;
bad:
  j_free(s);
  return NULL;
}

JNode *c64_trim_slice(const JNode *v, size_t max_units) { return trim_slice(v, max_units); }

JNode *c64_sprite_create(JNode *init) {
  Ctx c = {NULL, 0, MODEL_OK};
  return create_sprite(&c, init);
}

/* ---- createSpriteSet({ ...set, sprites: set.sprites.map(createSprite) }) */

/* createSprite({ name }) */
static JNode *named_sprite(Ctx *c, const char *name) {
  JNode *init = j_object();
  if (!init || !j_set(init, "name", j_string(name))) {
    j_free(init);
    return NULL;
  }
  return create_sprite(c, init);
}

static JNode *create_sprite_set(Ctx *c, JNode *init) {
  JNode *set = j_object();
  JNode *sprites = j_array();
  /* sprites: [createSprite({ name: 'Sprite 0' })] */
  if (!sprites || !j_push(sprites, named_sprite(c, "Sprite 0"))) {
    j_free(sprites);
    sprites = NULL;
  }
  if (!set || !sprites || !j_set(set, "id", new_id_node()) ||
      !j_set(set, "name", j_string("Sprites")) ||
      !j_set(set, "notes", j_string("")) ||
      !j_set(set, "multicolor1", j_int(11)) ||
      !j_set(set, "multicolor2", j_int(1))) {
    j_free(sprites);
    goto oom;
  }
  if (!j_set(set, "sprites", sprites) ||
      !j_set(set, "animations", j_array())) {
    goto oom;
  }
  if (!spread(set, init)) {
    init = NULL;
    goto oom;
  }
  if (!check_color(c, j_get(set, "multicolor1"), "Multicolour 1") ||
      !check_color(c, j_get(set, "multicolor2"), "Multicolour 2")) {
    j_free(set);
    return NULL;
  }
  return set;
oom:
  j_free(set);
  j_free(init);
  no_memory(c);
  return NULL;
}

JNode *c64_sprite_set_create(JNode *init) {
  Ctx c = {NULL, 0, MODEL_OK};
  return create_sprite_set(&c, init);
}

/* A stored sprite set: its sprites go through createSprite first. */
static JNode *load_sprite_set(Ctx *c, JNode *raw) {
  JNode *sprites;
  size_t i;
  if (!raw || raw->type != J_OBJECT) {
    j_free(raw);
    damaged(c, "a sprite set is not an object");
    return NULL;
  }
  sprites = j_get(raw, "sprites");
  if (!sprites || sprites->type != J_ARRAY) {
    j_free(raw);
    damaged(c, "a sprite set has no sprites list");
    return NULL;
  }
  for (i = 0; i < sprites->u.arr.n; i++) {
    JNode *s = sprites->u.arr.items[i];
    sprites->u.arr.items[i] = NULL;
    if (!s || s->type != J_OBJECT) {
      j_free(s);
      j_free(raw);
      damaged(c, "a sprite is not an object");
      return NULL;
    }
    sprites->u.arr.items[i] = create_sprite(c, s);
    if (!sprites->u.arr.items[i]) {
      j_free(raw);
      return NULL;
    }
  }
  return create_sprite_set(c, raw);
}

/* ---- createCharset */

static JNode *normalise_names(const JNode *names) {
  JNode *out = j_array();
  int v;
  int is_list = names && names->type == J_ARRAY;
  for (v = 0; out && v < ATTRIBUTE_COUNT; v++) {
    JNode *item = NULL, *name;
    if (v > 0 && is_list && (size_t)v < names->u.arr.n) {
      item = names->u.arr.items[v];
    }
    if (v == 0 || is_nullish(item)) name = j_string("");
    else name = trim_slice(item, MAX_ATTRIBUTE_NAME);
    if (!j_push(out, name)) {
      j_free(out);
      return NULL;
    }
  }
  return out;
}

static int check_bytes_len(Ctx *c, const JNode *n, size_t size,
                           const char *label) {
  if (n && n->type == J_BYTES && n->u.bytes.n == size) return 1;
  damaged(c, "Charset %s must have %lu entries", label, (unsigned long)size);
  return 0;
}

static JNode *create_charset(Ctx *c, JNode *init) {
  JNode *cs = NULL, *data = j_get(init, "data"), *v, *mode;
  size_t size = CHARSET_SIZE, i, max;
  long mc1 = 11, mc2 = 12;
  int fractional = 0;

  if (is_truthy(data)) {
    if (data->type != J_BYTES) {
      damaged(c, "charset data is not bytes");
      goto bad;
    }
    size = data->u.bytes.n / CHAR_BYTES;
    fractional = data->u.bytes.n % CHAR_BYTES != 0;
  }
  if (fractional) {
    damaged(c, "Charset data must be %d bytes", CHARSET_SIZE * CHAR_BYTES);
    goto bad;
  }
  if (size > MAX_BITMAP_TILES) {
    /* Too big for any mode; refuse before allocating the defaults. */
    damaged(c, "A bitmap charset holds %d-%d tiles, not %lu", CHARSET_SIZE,
            MAX_BITMAP_TILES, (unsigned long)size);
    goto bad;
  }
  cs = j_object();
  if (!cs || !j_set(cs, "id", new_id_node()) ||
      !j_set(cs, "name", j_string("Charset")) ||
      !j_set(cs, "notes", j_string("")) || !j_set(cs, "mode", j_string("hires")) ||
      !j_set(cs, "data", j_bytes(size * CHAR_BYTES)) ||
      !j_set(cs, "colors", filled_bytes(size, 14)) ||
      !j_set(cs, "background", j_int(6)) ||
      !j_set(cs, "multicolor1", j_int(11)) ||
      !j_set(cs, "multicolor2", j_int(12))) {
    goto oom;
  }
  v = j_array();
  if (!v || !j_push(v, j_int(2)) || !j_push(v, j_int(5)) ||
      !j_push(v, j_int(7))) {
    j_free(v);
    goto oom;
  }
  if (!j_set(cs, "ecmBackgrounds", v)) goto oom;
  if (!spread(cs, init)) {
    init = NULL;
    goto oom;
  }
  init = NULL;

  if (is_nullish(j_get(cs, "attributes")) &&
      !j_set(cs, "attributes", j_bytes(size))) {
    goto oom;
  }
  if (is_nullish(j_get(cs, "screenColors"))) {
    j_as_int(j_get(cs, "multicolor1"), &mc1);
    j_as_int(j_get(cs, "multicolor2"), &mc2);
    if (!j_set(cs, "screenColors",
               filled_bytes(size, (uint8_t)(((unsigned long)mc1 << 4) |
                                            (unsigned long)mc2)))) {
      goto oom;
    }
  }
  if (!j_set(cs, "attributeNames", normalise_names(j_get(cs, "attributeNames")))) {
    goto oom;
  }

  mode = j_get(cs, "mode");
  max = j_is_string(mode, "bitmap") ? MAX_BITMAP_TILES : CHARSET_SIZE;
  if (size < CHARSET_SIZE || size > max) {
    if (max == MAX_BITMAP_TILES) {
      damaged(c, "A bitmap charset holds %d-%d tiles, not %lu", CHARSET_SIZE,
              MAX_BITMAP_TILES, (unsigned long)size);
    } else {
      damaged(c, "Charset data must be %d bytes", CHARSET_SIZE * CHAR_BYTES);
    }
    goto bad;
  }
  if (!check_bytes_len(c, j_get(cs, "colors"), size, "colours") ||
      !check_bytes_len(c, j_get(cs, "attributes"), size, "attributes") ||
      !check_bytes_len(c, j_get(cs, "screenColors"), size, "screen colours")) {
    goto bad;
  }
  v = j_get(cs, "colors");
  for (i = 0; i < size; i++) {
    if (v->u.bytes.p[i] > 15) {
      damaged(c, "Char colour %u is not 0-15", v->u.bytes.p[i]);
      goto bad;
    }
  }
  v = j_get(cs, "attributes");
  for (i = 0; i < size; i++) {
    if (v->u.bytes.p[i] >= ATTRIBUTE_COUNT) {
      damaged(c, "Char attribute %u outside 0-15", v->u.bytes.p[i]);
      goto bad;
    }
  }
  if (!check_color(c, j_get(cs, "background"), "Background") ||
      !check_color(c, j_get(cs, "multicolor1"), "Multicolour 1") ||
      !check_color(c, j_get(cs, "multicolor2"), "Multicolour 2")) {
    goto bad;
  }
  v = j_get(cs, "ecmBackgrounds");
  if (v && v->type == J_ARRAY) {
    for (i = 0; i < v->u.arr.n; i++) {
      if (!check_color(c, v->u.arr.items[i], "ECM background")) goto bad;
    }
  } else if (v && v->type == J_BYTES) {
    for (i = 0; i < v->u.bytes.n; i++) {
      if (v->u.bytes.p[i] > 15) {
        damaged(c, "ECM background %u is not 0-15", v->u.bytes.p[i]);
        goto bad;
      }
    }
  } else {
    damaged(c, "charset ECM backgrounds are not a list");
    goto bad;
  }
  return cs;
oom:
  no_memory(c);
bad:
  j_free(cs);
  j_free(init);
  return NULL;
}

JNode *c64_charset_create(JNode *init) {
  Ctx c = {NULL, 0, MODEL_OK};
  return create_charset(&c, init);
}

static JNode *load_charset(Ctx *c, JNode *raw) {
  if (!raw || raw->type != J_OBJECT) {
    j_free(raw);
    damaged(c, "a charset is not an object");
    return NULL;
  }
  return create_charset(c, raw);
}

/* ---- createCharmap */

static int map_dimension(Ctx *c, const JNode *n, const char *label,
                         long fallback, long *out) {
  char b[48];
  if (is_nullish(n)) {
    *out = fallback;
    return 1;
  }
  if (int_in(n, 1, MAX_MAP_SIZE, out)) return 1;
  damaged(c, "%s %s outside 1-%d", label, show(n, b, sizeof b), MAX_MAP_SIZE);
  return 0;
}

static JNode *create_charmap(Ctx *c, JNode *init) {
  JNode *map = NULL, *cells, *v;
  long width, height, fill = 0, blank;
  size_t count, i;
  char b[48];

  if (!map_dimension(c, j_get(init, "width"), "Width", SCREEN_WIDTH, &width) ||
      !map_dimension(c, j_get(init, "height"), "Height", SCREEN_HEIGHT,
                     &height)) {
    goto bad;
  }
  count = (size_t)width * (size_t)height;
  map = j_object();
  if (!map || !j_set(map, "id", new_id_node()) ||
      !j_set(map, "name", j_string("Map")) || !j_set(map, "notes", j_string("")) ||
      !j_set(map, "blank", j_int(0)) || !spread(map, init)) {
    init = NULL;
    goto oom;
  }
  init = NULL;

  /* cells: toCells(init.cells, width * height, init.blank ?? 0) */
  v = j_get(map, "blank");
  if (!is_nullish(v)) j_as_int(v, &fill);
  cells = j_get(map, "cells");
  if (!is_truthy(cells)) {
    JNode *w = j_words(count);
    if (!w) goto oom;
    for (i = 0; i < count; i++) w->u.words.p[i] = (uint16_t)fill;
    if (!j_set(map, "cells", w)) goto oom;
  } else if (cells->type == J_BYTES) {
    JNode *w = j_words(cells->u.bytes.n);
    if (!w) goto oom;
    for (i = 0; i < cells->u.bytes.n; i++) w->u.words.p[i] = cells->u.bytes.p[i];
    if (!j_set(map, "cells", w)) goto oom;
  } else if (cells->type != J_WORDS) {
    damaged(c, "map cells are not a word array");
    goto bad;
  }
  if (is_nullish(j_get(map, "cellColors")) &&
      !j_set(map, "cellColors", j_null())) {
    goto oom;
  }
  if (!j_set(map, "width", j_int(width)) || !j_set(map, "height", j_int(height))) {
    goto oom;
  }

  cells = j_get(map, "cells");
  if (cells->u.words.n != count) {
    damaged(c, "Map cells must have %lu entries", (unsigned long)count);
    goto bad;
  }
  v = j_get(map, "cellColors");
  if (is_truthy(v)) {
    if (v->type != J_BYTES || v->u.bytes.n != count * 3) {
      damaged(c, "Map cell colours must have %lu entries",
              (unsigned long)(count * 3));
      goto bad;
    }
    for (i = 0; i < v->u.bytes.n; i++) {
      uint8_t cc = v->u.bytes.p[i];
      if (cc > 15 && cc != CELL_COLOR_NONE) {
        damaged(c, "Cell colour %u outside 0-15", cc);
        goto bad;
      }
    }
  }
  for (i = 0; i < count; i++) {
    if (cells->u.words.p[i] > MAX_CODE) {
      damaged(c, "Screen code %u outside 0-%d", cells->u.words.p[i], MAX_CODE);
      goto bad;
    }
  }
  if (!int_in(j_get(map, "blank"), 0, MAX_CODE, &blank)) {
    damaged(c, "Screen code %s outside 0-%d", show(j_get(map, "blank"), b, sizeof b),
            MAX_CODE);
    goto bad;
  }
  return map;
oom:
  no_memory(c);
bad:
  j_free(map);
  j_free(init);
  return NULL;
}

JNode *c64_charmap_create(JNode *init) {
  Ctx c = {NULL, 0, MODEL_OK};
  return create_charmap(&c, init);
}

static JNode *load_charmap(Ctx *c, JNode *raw) {
  if (!raw || raw->type != J_OBJECT) {
    j_free(raw);
    damaged(c, "a map is not an object");
    return NULL;
  }
  return create_charmap(c, raw);
}

/* ---- checkIntegrity / checkMapCodes */

static int check_integrity(Ctx *c, const JNode *p) {
  const char *kinds[3] = {"spriteSets", "charsets", "maps"};
  const JNode *all[3];
  size_t k, i, k2, i2;
  char b[64], b2[64];
  for (k = 0; k < 3; k++) all[k] = j_get(p, kinds[k]);
  for (k = 0; k < 3; k++) {
    for (i = 0; i < all[k]->u.arr.n; i++) {
      const JNode *id = j_get(all[k]->u.arr.items[i], "id");
      for (k2 = 0; k2 <= k; k2++) {
        size_t end = k2 == k ? i : all[k2]->u.arr.n;
        for (i2 = 0; i2 < end; i2++) {
          if (same_value(id, j_get(all[k2]->u.arr.items[i2], "id"))) {
            damaged(c, "Duplicate asset id %s", show(id, b, sizeof b));
            return 0;
          }
        }
      }
    }
  }
  for (i = 0; i < all[2]->u.arr.n; i++) {
    const JNode *map = all[2]->u.arr.items[i];
    const JNode *csid = j_get(map, "charsetId");
    int found = 0;
    for (i2 = 0; i2 < all[1]->u.arr.n && !found; i2++) {
      const JNode *id = j_get(all[1]->u.arr.items[i2], "id");
      if (csid && csid->type != J_OBJECT && csid->type != J_ARRAY &&
          csid->type != J_BYTES && csid->type != J_WORDS &&
          same_value(id, csid)) {
        found = 1;
      }
    }
    if (!found) {
      damaged(c, "Map %s uses missing charset %s",
              show(j_get(map, "name"), b, sizeof b), show(csid, b2, sizeof b2));
      return 0;
    }
  }
  return 1;
}

static int check_map_codes(Ctx *c, const JNode *p) {
  const JNode *maps = j_get(p, "maps"), *charsets = j_get(p, "charsets");
  size_t i, j;
  char b[64], b2[64];
  for (i = 0; i < maps->u.arr.n; i++) {
    const JNode *map = maps->u.arr.items[i];
    const JNode *csid = j_get(map, "charsetId");
    const JNode *cells = j_get(map, "cells");
    for (j = 0; j < charsets->u.arr.n; j++) {
      const JNode *cs = charsets->u.arr.items[j];
      if (same_value(j_get(cs, "id"), csid)) {
        long highest = 0, codes;
        size_t k;
        j_as_int(j_get(map, "blank"), &highest);
        for (k = 0; k < cells->u.words.n; k++) {
          if (cells->u.words.p[k] > highest) highest = cells->u.words.p[k];
        }
        codes = j_is_string(j_get(cs, "mode"), "ecm")
                    ? CHARSET_SIZE
                    : (long)j_get(cs, "colors")->u.bytes.n;
        if (highest >= codes) {
          damaged(c, "Map %s uses char %ld; charset %s has %ld",
                  show(j_get(map, "name"), b, sizeof b), highest,
                  show(j_get(cs, "name"), b2, sizeof b2), codes);
          return 0;
        }
        break;
      }
    }
  }
  return 1;
}

/* ---- validateProject */

static JNode *js_string_node(const JNode *v) {
  size_t len;
  char *s = j_js_string(v, &len);
  JNode *n;
  if (!s) return NULL;
  n = j_string_len(s, len);
  free(s);
  return n;
}

/* String(v ?? '') */
static JNode *optional_text(const JNode *v) {
  return is_nullish(v) ? j_string("") : js_string_node(v);
}

static JNode *load_list(Ctx *c, JNode *raw, const char *key,
                        JNode *(*load)(Ctx *, JNode *)) {
  JNode *list = steal(raw, key);
  size_t i;
  if (!list || list->type != J_ARRAY) {
    j_free(list);
    damaged(c, "%s are missing", key);
    return NULL;
  }
  for (i = 0; i < list->u.arr.n; i++) {
    JNode *item = list->u.arr.items[i];
    list->u.arr.items[i] = NULL;
    list->u.arr.items[i] = load(c, item);
    if (!list->u.arr.items[i]) {
      j_free(list);
      return NULL;
    }
  }
  return list;
}

static JNode *validate_project(Ctx *c, JNode *raw) {
  JNode *p = j_object();
  JNode *palette = j_get(raw, "palette");
  int known_palette = 0, i;
  JNode *list;

  for (i = 0; palette && palette->type == J_STRING && i < C64_PALETTE_COUNT; i++) {
    if (j_is_string(palette, c64_palettes[i].id)) known_palette = 1;
  }
  if (!p || !j_set(p, "version", j_int(PROJECT_VERSION)) ||
      !j_set(p, "id", js_string_node(j_get(raw, "id"))) ||
      !j_set(p, "name", js_string_node(j_get(raw, "name"))) ||
      !j_set(p, "program", optional_text(j_get(raw, "program"))) ||
      !j_set(p, "notes", optional_text(j_get(raw, "notes"))) ||
      !j_set(p, "palette",
             known_palette ? j_clone(palette)
                           : j_string(c64_palettes[c64_legacy_palette].id)) ||
      !j_set(p, "dateDesigned", optional_text(j_get(raw, "dateDesigned"))) ||
      !j_set(p, "createdAt", js_string_node(j_get(raw, "createdAt"))) ||
      !j_set(p, "updatedAt", js_string_node(j_get(raw, "updatedAt")))) {
    j_free(p);
    no_memory(c);
    return NULL;
  }
  list = load_list(c, raw, "spriteSets", load_sprite_set);
  if (!list || !j_set(p, "spriteSets", list)) goto fail;
  list = load_list(c, raw, "charsets", load_charset);
  if (!list || !j_set(p, "charsets", list)) goto fail;
  list = load_list(c, raw, "maps", load_charmap);
  if (!list || !j_set(p, "maps", list)) goto fail;
  { /* readSpriteOffset: kept when valid and not 0, 0 */
    const JNode *at = j_get(raw, "spriteOffset");
    long x, y;
    if (at && at->type == J_OBJECT && j_as_int(j_get(at, "x"), &x) && j_as_int(j_get(at, "y"), &y) &&
        x >= -MAX_SPRITE_OFFSET && x <= MAX_SPRITE_OFFSET && y >= -MAX_SPRITE_OFFSET &&
        y <= MAX_SPRITE_OFFSET && (x || y)) {
      JNode *o = j_object();
      if (!o || !j_set(o, "x", j_int(x)) || !j_set(o, "y", j_int(y))) {
        j_free(o);
        goto fail;
      }
      if (!j_set(p, "spriteOffset", o)) goto fail;
    }
  }
  { /* readHistory: the last MAX_HISTORY strings, no key when none */
    const JNode *from = j_get(raw, "history");
    if (from && from->type == J_ARRAY) {
      JNode *kept;
      size_t k, count = 0, seen = 0;
      for (k = 0; k < from->u.arr.n; k++)
        if (from->u.arr.items[k]->type == J_STRING) count++;
      if (count) {
        kept = j_array();
        if (!kept) goto fail;
        for (k = 0; k < from->u.arr.n; k++) {
          if (from->u.arr.items[k]->type != J_STRING) continue;
          if (seen++ + MAX_HISTORY < count) continue;
          if (!j_push(kept, j_clone(from->u.arr.items[k]))) {
            j_free(kept);
            goto fail;
          }
        }
        if (!j_set(p, "history", kept)) goto fail;
      }
    }
  }
  if (!check_integrity(c, p) || !check_map_codes(c, p)) goto fail;
  return p;
fail:
  if (c->status == MODEL_OK) no_memory(c);
  j_free(p);
  return NULL;
}

/*
 * version > PROJECT_VERSION for a number as JS prints it, without floating
 * point: "6", "5.5" and "1e+21" are newer; "4", "4.9", "-1" and "1e-7" not.
 */
static int is_newer_version(const char *t) {
  long whole = 0;
  size_t i, digits = 0;
  if (t[0] == '-') return 0;
  if (strstr(t, "e+")) return 1;
  if (strstr(t, "e-")) return 0;
  for (i = 0; t[i] >= '0' && t[i] <= '9'; i++) {
    if (++digits > 9) return 1;
    whole = whole * 10 + (t[i] - '0');
  }
  if (whole != PROJECT_VERSION) return whole > PROJECT_VERSION;
  return t[i] == '.'; /* 5.x */
}

ModelStatus c64_project_load(const char *text, size_t len, JNode **out,
                             char *err, size_t errlen) {
  Ctx c = {err, errlen, MODEL_OK};
  char perr[96];
  JNode *file, *raw, *version;
  long v;

  *out = NULL;
  if (err && errlen) err[0] = 0;
  file = j_parse(text, len, perr, sizeof perr);
  if (!file) {
    if (strcmp(perr, "Out of memory") == 0) no_memory(&c);
    else set_error(&c, MODEL_NOT_JSON, "Not a valid project file (%s)", perr);
    return c.status;
  }
  if (file->type != J_OBJECT || !j_is_string(j_get(file, "format"), PROJECT_FILE_FORMAT)) {
    set_error(&c, MODEL_NOT_PROJECT, "Not a C64-Pad project file");
    goto done;
  }
  raw = j_get(file, "project");
  if (!raw || raw->type != J_OBJECT) {
    set_error(&c, MODEL_NOT_PROJECT, "Project data is missing");
    goto done;
  }
  version = j_get(raw, "version");
  if (!version || version->type != J_NUMBER) {
    set_error(&c, MODEL_NOT_PROJECT, "Project has no version");
    goto done;
  }
  if (!j_as_int(version, &v) || v != PROJECT_VERSION) {
    if (is_newer_version(version->u.text.s)) {
      set_error(&c, MODEL_TOO_NEW,
                "This project was saved by a newer C64-Pad (format %s); "
                "please update the app",
                version->u.text.s);
    } else {
      set_error(&c, MODEL_TOO_OLD,
                "This project was saved by an older C64-Pad (format %s). "
                "Open it in C64-Pad on another device and save it again, "
                "then try here",
                version->u.text.s);
    }
    goto done;
  }
  *out = validate_project(&c, raw);
done:
  j_free(file);
  return c.status;
}

char *c64_project_save(JNode *project, size_t *out_len) {
  JNode *file = j_object();
  char *text = NULL;
  if (file && j_set(file, "format", j_string(PROJECT_FILE_FORMAT)) &&
      j_set(file, "version", j_int(PROJECT_VERSION)) &&
      j_set(file, "project", project)) {
    text = j_stringify(file, out_len);
    file->u.obj.vals[2] = NULL; /* the project stays the caller's */
  }
  j_free(file);
  return text;
}

JNode *c64_project_new(const char *name, const char *iso_now) {
  Ctx c = {NULL, 0, MODEL_OK};
  JNode *p = j_object(), *init, *cs, *map, *list;
  char date[11];
  const JNode *csid;

  memcpy(date, iso_now, 10);
  date[10] = 0;

  init = j_object();
  if (!init || !j_set(init, "name", j_string("Charset 1"))) {
    j_free(init);
    j_free(p);
    return NULL;
  }
  cs = create_charset(&c, init);
  if (!p || !cs) goto fail;

  if (!j_set(p, "version", j_int(PROJECT_VERSION)) ||
      !j_set(p, "id", new_id_node()) || !j_set(p, "name", j_string(name)) ||
      !j_set(p, "program", j_string("")) || !j_set(p, "notes", j_string("")) ||
      !j_set(p, "palette", j_string(c64_palettes[c64_default_palette].id)) ||
      !j_set(p, "dateDesigned", j_string(date)) ||
      !j_set(p, "createdAt", j_string(iso_now)) ||
      !j_set(p, "updatedAt", j_string(iso_now))) {
    goto fail;
  }

  init = j_object();
  if (!init || !j_set(init, "name", j_string("Sprites 1"))) {
    j_free(init);
    goto fail;
  }
  list = j_array();
  if (!list) {
    j_free(init);
    goto fail;
  }
  if (!j_push(list, create_sprite_set(&c, init))) {
    j_free(list);
    goto fail;
  }
  if (!j_set(p, "spriteSets", list)) goto fail;

  csid = j_get(cs, "id");
  init = j_object();
  if (!init || !j_set(init, "name", j_string("Map 1")) ||
      !j_set(init, "charsetId", j_clone(csid))) {
    j_free(init);
    goto fail;
  }
  map = create_charmap(&c, init);
  list = j_array();
  if (!map || !list) {
    j_free(map);
    j_free(list);
    goto fail;
  }
  if (!j_push(list, cs)) { /* frees cs */
    cs = NULL;
    j_free(list);
    j_free(map);
    goto fail;
  }
  cs = NULL;
  if (!j_set(p, "charsets", list)) {
    j_free(map);
    goto fail;
  }
  list = j_array();
  if (!list) {
    j_free(map);
    goto fail;
  }
  if (!j_push(list, map)) {
    j_free(list);
    goto fail;
  }
  if (!j_set(p, "maps", list)) goto fail;
  return p;
fail:
  j_free(cs);
  j_free(p);
  return NULL;
}

/* ---- accessors and edits */

const char *c64_text(const JNode *obj, const char *key, size_t *len) {
  const JNode *v = j_get(obj, key);
  if (!v || v->type != J_STRING) {
    if (len) *len = 0;
    return "";
  }
  if (len) *len = v->u.text.len;
  return v->u.text.s;
}

size_t c64_count(const JNode *project, const char *list) {
  const JNode *v = j_get(project, list);
  return v && v->type == J_ARRAY ? v->u.arr.n : 0;
}

const JNode *c64_map_charset(const JNode *project, const JNode *map) {
  const JNode *charsets = j_get(project, "charsets");
  const JNode *id = j_get(map, "charsetId");
  size_t i;
  if (!charsets || charsets->type != J_ARRAY) return NULL;
  for (i = 0; i < charsets->u.arr.n; i++) {
    if (same_value(j_get(charsets->u.arr.items[i], "id"), id)) {
      return charsets->u.arr.items[i];
    }
  }
  return NULL;
}

int c64_project_set_text(JNode *project, const char *key, const char *utf8) {
  size_t len;
  const char *old = c64_text(project, key, &len);
  if (j_get(project, key) && len == strlen(utf8) && memcmp(old, utf8, len) == 0) {
    return 0;
  }
  return j_set(project, key, j_string(utf8)) ? 1 : -1;
}

int c64_project_set_palette(JNode *project, const char *id) {
  int i;
  for (i = 0; i < C64_PALETTE_COUNT; i++) {
    if (strcmp(c64_palettes[i].id, id) == 0) {
      return c64_project_set_text(project, "palette", id);
    }
  }
  return -1;
}

int c64_project_touch(JNode *project, const char *iso_now) {
  return j_set(project, "updatedAt", j_string(iso_now));
}
