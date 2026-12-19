#include "export.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bitmap.h"
#include "charmap.h"
#include "charset.h"
#include "model.h"
#include "palette.h"
#include "sprites.h"

/* ---- output */

void export_buf_free(ExportBuf *b) {
  free(b->p);
  memset(b, 0, sizeof *b);
}

static void put(ExportBuf *b, const void *data, size_t n) {
  if (b->oom || n == 0) return;
  if (b->n + n > b->cap) {
    size_t cap = b->cap ? b->cap : 1024;
    uint8_t *p;
    while (cap < b->n + n) cap *= 2;
    p = realloc(b->p, cap);
    if (!p) {
      b->oom = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  memcpy(b->p + b->n, data, n);
  b->n += n;
}

static void put_byte(ExportBuf *b, int v) {
  uint8_t c = (uint8_t)v;
  put(b, &c, 1);
}

/* A line of text: printf-style, then "\n"; one_line: no line breaks in it
   (a name in a // comment would end the comment). */
static void text_line(ExportBuf *b, int one, const char *fmt, va_list ap) {
  char small[256], *big = NULL, *t;
  va_list again;
  int n;
  va_copy(again, ap);
  n = vsnprintf(small, sizeof small, fmt, ap);
  if (n < 0) {
    va_end(again);
    b->oom = 1;
    return;
  }
  if ((size_t)n >= sizeof small) {
    big = malloc((size_t)n + 1);
    if (!big) {
      va_end(again);
      b->oom = 1;
      return;
    }
    vsnprintf(big, (size_t)n + 1, fmt, again);
  }
  va_end(again);
  t = big ? big : small;
  if (one) {
    int i;
    for (i = 0; i < n; i++) {
      if (t[i] == '\r' || t[i] == '\n') t[i] = ' ';
    }
  }
  put(b, t, (size_t)n);
  put_byte(b, '\n');
  free(big);
}

static void line(ExportBuf *b, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  text_line(b, 0, fmt, ap);
  va_end(ap);
}

/* A comment line with names in it: oneLine() in the app. */
static void comment(ExportBuf *b, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  text_line(b, 1, fmt, ap);
  va_end(ap);
}

static int done(const ExportBuf *a, const ExportBuf *b) { return (a->oom || (b && b->oom)) ? 0 : 1; }

/* ---- reading the model */

static const JNode *field(const JNode *obj, const char *key, JType type) {
  const JNode *v = j_get(obj, key);
  return v && v->type == type ? v : NULL;
}

static const uint8_t *bytes_of(const JNode *obj, const char *key, size_t *n) {
  const JNode *v = field(obj, key, J_BYTES);
  *n = v ? v->u.bytes.n : 0;
  return v ? v->u.bytes.p : NULL;
}

static const char *name_of(const JNode *obj) { return c64_text(obj, "name", NULL); }

/* name.replace(/[\r\n]/g, ' '), malloc'd */
static char *one_line(const char *s) {
  char *o = malloc(strlen(s) + 1), *p;
  if (!o) return NULL;
  strcpy(o, s);
  for (p = o; *p; p++) {
    if (*p == '\r' || *p == '\n') *p = ' ';
  }
  return o;
}

static const char *color_name(long c) { return c64_color_names[c & 15]; }

/* '$' + n.toString(16).padStart(2, '0') */
static void hex(char *out, long n) { sprintf(out, "$%02lx", n); }

void c64_asm_label(const char *name, const char *fallback, char *out, size_t size) {
  const char *s = name, *e;
  size_t n = 0;
  int run = 0;
  /* trim: JS whitespace in ASCII, and the no-break space */
  while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || *s == '\v' || *s == '\f') s++;
  e = s + strlen(s);
  while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' || e[-1] == '\r' ||
                   e[-1] == '\v' || e[-1] == '\f'))
    e--;
  for (; s < e && n + 2 < size; s++) {
    char c = *s;
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
      /* underscores are kept as they are; other runs become one */
      out[n++] = c;
      run = 0;
    } else if (!run) {
      out[n++] = '_';
      run = 1;
    }
  }
  out[n] = 0;
  /* .replace(/^_+|_+$/g, '') */
  {
    size_t a = 0, z = n;
    while (a < z && out[a] == '_') a++;
    while (z > a && out[z - 1] == '_') z--;
    memmove(out, out + a, z - a);
    out[z - a] = 0;
  }
  if (!out[0]) {
    strncpy(out, fallback, size - 1);
    out[size - 1] = 0;
  } else if (out[0] >= '0' && out[0] <= '9' && strlen(out) + 2 <= size) {
    memmove(out + 1, out, strlen(out) + 1);
    out[0] = '_';
  }
}

/* ---- sprites */

static int sprite_range_ok(const JNode *set, long from, long to) {
  long n = (long)c64_sprite_count(set);
  return from >= 0 && to >= from && to < n;
}

static int sprite_mc(const JNode *sprite) { return j_is_string(j_get(sprite, "mode"), "multicolor"); }

/* Whether sprite i has the next sprite as its overlay. */
static int overlays_next(const JNode *set, long i) {
  const JNode *s = c64_sprite_at(set, (size_t)i), *next;
  const JNode *ov, *id;
  if (i + 1 >= (long)c64_sprite_count(set)) return 0;
  next = c64_sprite_at(set, (size_t)(i + 1));
  ov = j_get(s, "overlayId");
  id = j_get(next, "id");
  return ov && id && ov->type == J_STRING && id->type == J_STRING && ov->u.text.len == id->u.text.len &&
         memcmp(ov->u.text.s, id->u.text.s, ov->u.text.len) == 0;
}

static int attribute_byte(const JNode *set, long i) {
  const JNode *s = c64_sprite_at(set, (size_t)i);
  return (int)(c64_int(s, "color", 0) & 0x0f) | (overlays_next(set, i) ? 0x10 : 0) |
         (c64_flag(s, "expandX") ? 0x20 : 0) | (c64_flag(s, "expandY") ? 0x40 : 0) |
         (sprite_mc(s) ? 0x80 : 0);
}

int c64_export_sprites_bin(const JNode *set, long from, long to, int pad_attributes, ExportBuf *out) {
  long i;
  if (!sprite_range_ok(set, from, to)) return -1;
  for (i = from; i <= to; i++) {
    const uint8_t *d = c64_sprite_data(c64_sprite_at(set, (size_t)i));
    static const uint8_t zero[63];
    put(out, d ? d : zero, 63);
    put_byte(out, pad_attributes ? attribute_byte(set, i) : 0);
  }
  return done(out, NULL);
}

static void colour_label(ExportBuf *b, const char *prefix, const char *what, long c, const char *reg) {
  line(b, ".label %s_%s = %ld // %s (%s)", prefix, what, c, color_name(c), reg);
}

/* spritesSource: the sprites as .byte rows with labels and colours. */
static int sprites_source(const JNode *set, long from, long to, int pad_attributes, const char *project_name,
                          ExportBuf *out) {
  char prefix[80], what[32], h[3][8];
  long i;
  int y;
  if (!sprite_range_ok(set, from, to)) return -1;
  c64_asm_label(name_of(set), "sprites", prefix, sizeof prefix);
  if (project_name[0]) comment(out, "// Sprite set \"%s\" from project \"%s\"", name_of(set), project_name);
  else comment(out, "// Sprite set \"%s\"", name_of(set));
  line(out, "// %ld sprite(s), sprites %ld-%ld, 64 bytes each (63 data + 1 %s).", to - from + 1, from, to,
       pad_attributes ? "attribute byte" : "zero pad");
  line(out, "// Generated by C64-Pad. Place on a 64-byte boundary so sprite pointers = address / 64.");
  line(out, "");
  colour_label(out, prefix, "mc1", c64_int(set, "multicolor1", 0), "$d025");
  colour_label(out, prefix, "mc2", c64_int(set, "multicolor2", 0), "$d026");
  for (i = from; i <= to; i++) {
    snprintf(what, sizeof what, "%ld_color", i);
    colour_label(out, prefix, what, c64_int(c64_sprite_at(set, (size_t)i), "color", 0), "$d027+n");
  }
  line(out, "");
  line(out, ".align $40");
  line(out, "%s:", prefix);
  for (i = from; i <= to; i++) {
    const JNode *s = c64_sprite_at(set, (size_t)i);
    const uint8_t *d = c64_sprite_data(s);
    int mc = c64_sprite_mc(s);
    line(out, "");
    comment(out, "// Sprite %ld \"%s\": %s%s%s", i, name_of(s), sprite_mc(s) ? "multicolour" : "hires",
         c64_flag(s, "expandX") ? ", expand X" : "", c64_flag(s, "expandY") ? ", expand Y" : "");
    line(out, "%s_%ld:", prefix, i);
    for (y = 0; y < SPRITE_HEIGHT; y++) {
      char pic[25];
      int x;
      if (!mc) {
        for (x = 0; x < 24; x++) pic[x] = d && bm_get(d, SPRITE_SHAPE, 0, x, y) ? '#' : '.';
      } else {
        for (x = 0; x < 12; x++) {
          int p = d ? bm_get(d, SPRITE_SHAPE, 1, x, y) : 0;
          pic[2 * x] = pic[2 * x + 1] = (char)(p ? '0' + p : '.');
        }
      }
      pic[24] = 0;
      hex(h[0], d ? d[y * 3] : 0);
      hex(h[1], d ? d[y * 3 + 1] : 0);
      hex(h[2], d ? d[y * 3 + 2] : 0);
      line(out, "  .byte %s, %s, %s  // %s", h[0], h[1], h[2], pic);
    }
    hex(h[0], pad_attributes ? attribute_byte(set, i) : 0);
    line(out, "  .byte %s  // %s", h[0], pad_attributes ? "attributes" : "pad");
  }
  return done(out, NULL);
}

/* spritesImport; program: without the "how to show one" comment. */
static int sprites_import(const JNode *set, const char *file_name, long from, long to, int program,
                          ExportBuf *out) {
  char prefix[80], what[32];
  long i;
  if (!sprite_range_ok(set, from, to)) return -1;
  c64_asm_label(name_of(set), "sprites", prefix, sizeof prefix);
  comment(out, "// Sprite set \"%s\": sprites %ld-%ld, 64 bytes each", name_of(set), from, to);
  line(out, ".label %s_count = %ld", prefix, to - from + 1);
  colour_label(out, prefix, "mc1", c64_int(set, "multicolor1", 0), "$d025");
  colour_label(out, prefix, "mc2", c64_int(set, "multicolor2", 0), "$d026");
  for (i = from; i <= to; i++) {
    snprintf(what, sizeof what, "%ld_color", i);
    colour_label(out, prefix, what, c64_int(c64_sprite_at(set, (size_t)i), "color", 0), "$d027+n");
  }
  line(out, "");
  line(out, "// Sprite pointers are address / 64, so keep it on a 64-byte boundary");
  line(out, ".align $40");
  line(out, "%s:", prefix);
  line(out, "    .import binary \"%s\"", file_name);
  for (i = from; i <= to; i++) {
    char *nm = one_line(name_of(c64_sprite_at(set, (size_t)i)));
    if (!nm) return 0;
    line(out, ".label %s_%ld = %s + %ld  // %s", prefix, i, prefix, (i - from) * 64, nm);
    free(nm);
  }
  if (program) return done(out, NULL);
  line(out, "");
  line(out, "// Show sprite %ld as sprite 0 (screen at $0400, VIC bank 0):", from);
  line(out, "//     lda #(%s_%ld & $3fff) / 64", prefix, from);
  line(out, "//     sta $07f8");
  return done(out, NULL);
}

int c64_export_sprites_import(const JNode *set, const char *file_name, long from, long to,
                              ExportBuf *out) {
  return sprites_import(set, file_name, from, to, 0, out);
}

int c64_export_sprites_spd(const JNode *set, int background, ExportBuf *out, ExportBuf *warn) {
  ExportBuf w = {0};
  const JNode *anims = c64_animations(set);
  long n = (long)c64_sprite_count(set), i, a = 0, na = anims && anims->type == J_ARRAY ? (long)anims->u.arr.n : 0;
  long *from, *to, *speed;
  int *ping;
  if (n > 256) return -1;
  for (i = 0; i < n; i++) {
    const JNode *s = c64_sprite_at(set, (size_t)i), *ov = j_get(s, "overlayId");
    if (ov && ov->type == J_STRING && ov->u.text.len && !overlays_next(set, i)) {
      line(&w,
           "Sprite %ld \"%s\": SPD only stores an overlay on the very next sprite; this overlay was left "
           "out.",
           i, name_of(s));
    }
  }
  from = malloc(sizeof(long) * (size_t)(na + 1));
  to = malloc(sizeof(long) * (size_t)(na + 1));
  speed = malloc(sizeof(long) * (size_t)(na + 1));
  ping = malloc(sizeof(int) * (size_t)(na + 1));
  if (!from || !to || !speed || !ping) {
    free(from), free(to), free(speed), free(ping);
    export_buf_free(&w);
    return 0;
  }
  for (i = 0; i < na; i++) {
    const JNode *an = anims->u.arr.items[i], *frames = j_get(an, "frames");
    size_t k, nf = frames && frames->type == J_ARRAY ? frames->u.arr.n : 0;
    long first = -1;
    int contiguous = nf > 0;
    for (k = 0; k < nf && contiguous; k++) {
      long idx = c64_sprite_index(set, frames->u.arr.items[k]);
      if (k == 0) first = idx;
      if (idx < 0 || idx != first + (long)k) contiguous = 0;
    }
    if (!contiguous) {
      line(&w, "Animation \"%s\": SPD only stores a run of consecutive sprites (e.g. 4-7); it was left out.",
           name_of(an));
      continue;
    }
    from[a] = first;
    to[a] = first + (long)nf - 1;
    speed[a] = c64_int(an, "speed", 0);
    ping[a] = j_is_string(j_get(an, "mode"), "pingpong");
    a++;
  }
  if (a > 256) {
    free(from), free(to), free(speed), free(ping);
    export_buf_free(&w);
    return -1;
  }
  {
    int enabled = a > 0;
    if (!enabled) {
      /* the header stores count - 1: one disabled animation */
      from[0] = to[0] = 0;
      speed[0] = 1;
      ping[0] = 0;
      a = 1;
    }
    put(out, "SPD", 3);
    put_byte(out, 1);
    put_byte(out, (int)(n - 1));
    put_byte(out, (int)(a - 1));
    put_byte(out, background);
    put_byte(out, (int)c64_int(set, "multicolor1", 0));
    put_byte(out, (int)c64_int(set, "multicolor2", 0));
    for (i = 0; i < n; i++) {
      const uint8_t *d = c64_sprite_data(c64_sprite_at(set, (size_t)i));
      static const uint8_t zero[63];
      put(out, d ? d : zero, 63);
      put_byte(out, attribute_byte(set, i));
    }
    for (i = 0; i < a; i++) put_byte(out, (int)from[i]);
    for (i = 0; i < a; i++) put_byte(out, (int)to[i]);
    for (i = 0; i < a; i++) put_byte(out, (int)speed[i]);
    for (i = 0; i < a; i++) put_byte(out, (ping[i] ? 0x10 : 0) | (enabled ? 0x80 : 0));
  }
  free(from), free(to), free(speed), free(ping);
  if (warn) put(warn, w.p, w.n);
  {
    int r = done(out, warn);
    if (w.oom) r = 0;
    export_buf_free(&w);
    return r;
  }
}

/* ---- charsets */

int c64_charset_wide_tiles(const JNode *cs) { return c64_charset_size(cs) > CHARSET_SIZE; }

static int is_ecm(const JNode *cs) { return c64_charset_mode(cs) == CS_ECM; }

/* A per-code table from a per-char byte field, & 0x0f (ECM: code & 63). */
static void code_table(const JNode *cs, const char *key, uint8_t *out) {
  size_t n, code, count = c64_code_count(cs);
  const uint8_t *src = bytes_of(cs, key, &n);
  for (code = 0; code < count; code++) {
    size_t i = is_ecm(cs) ? code & 63 : code;
    out[code] = (uint8_t)(src && i < n ? src[i] & 0x0f : 0);
  }
}

static uint8_t *char_colors(const JNode *cs) {
  uint8_t *t = malloc(c64_code_count(cs) + 1);
  if (t) code_table(cs, "colors", t);
  return t;
}

static uint8_t *char_attributes(const JNode *cs) {
  uint8_t *t = malloc(c64_code_count(cs) + 1);
  if (t) code_table(cs, "attributes", t);
  return t;
}

int c64_export_charset_bin(const JNode *cs, ExportBuf *out) {
  size_t n;
  const uint8_t *d = bytes_of(cs, "data", &n);
  size_t want = c64_char_count(cs) * CHAR_BYTES;
  put(out, d, want < n ? want : n);
  return done(out, NULL);
}

int c64_export_char_colors(const JNode *cs, ExportBuf *out) {
  uint8_t *t = char_colors(cs);
  if (!t) return 0;
  put(out, t, c64_code_count(cs));
  free(t);
  return done(out, NULL);
}

int c64_export_char_screen_colors(const JNode *cs, ExportBuf *out) {
  size_t n;
  const uint8_t *s = bytes_of(cs, "screenColors", &n);
  put(out, s, n);
  return done(out, NULL);
}

int c64_export_char_attributes(const JNode *cs, ExportBuf *out) {
  uint8_t *t = char_attributes(cs);
  if (!t) return 0;
  put(out, t, c64_code_count(cs));
  free(t);
  return done(out, NULL);
}

static const JNode *attribute_names(const JNode *cs) { return field(cs, "attributeNames", J_ARRAY); }

int c64_charset_has_attributes(const JNode *cs) {
  size_t n, i, count = c64_char_count(cs);
  const uint8_t *a = bytes_of(cs, "attributes", &n);
  const JNode *names = attribute_names(cs);
  for (i = 0; i < count && i < n; i++) {
    if (a[i]) return 1;
  }
  for (i = 0; names && i < names->u.arr.n; i++) {
    const JNode *v = names->u.arr.items[i];
    if (v->type == J_STRING && v->u.text.len) return 1;
  }
  return 0;
}

/* `.label <prefix>_attr_<name> = n` for the named attributes. */
static void attribute_labels(ExportBuf *b, const JNode *cs, const char *prefix) {
  const JNode *names = attribute_names(cs);
  char taken[ATTRIBUTE_COUNT][120];
  int n_taken = 0;
  size_t v;
  for (v = 0; names && v < names->u.arr.n; v++) {
    const JNode *nm = names->u.arr.items[v];
    char fallback[24], lab[80], label[120], *one;
    int k, dup = 0;
    if (v == 0 || nm->type != J_STRING || !nm->u.text.len) continue;
    snprintf(fallback, sizeof fallback, "%lu", (unsigned long)v);
    c64_asm_label(nm->u.text.s, fallback, lab, sizeof lab);
    snprintf(label, sizeof label, "%s_attr_%s", prefix, lab[0] == '_' ? lab + 1 : lab);
    for (k = 0; k < n_taken; k++) {
      if (strcmp(taken[k], label) == 0) dup = 1;
    }
    if (dup) {
      size_t l = strlen(label);
      snprintf(label + l, sizeof label - l, "_%lu", (unsigned long)v);
    }
    if (n_taken < ATTRIBUTE_COUNT) strcpy(taken[n_taken++], label);
    one = one_line(nm->u.text.s);
    if (!one) {
      b->oom = 1;
      return;
    }
    line(b, ".label %s = %lu  // %s", label, (unsigned long)v, one);
    free(one);
  }
}

static const char *mode_title(CharsetMode m) {
  switch (m) {
    case CS_MULTICOLOR: return "multicolour";
    case CS_ECM: return "ECM (extended background colour)";
    case CS_BITMAP: return "multicolour bitmap";
    default: return "hires";
  }
}

/* registerLabels; with only_name just its first line. */
static void register_labels(ExportBuf *b, const JNode *cs, const char *prefix, int only_name) {
  CharsetMode m = c64_charset_mode(cs);
  comment(b, "// Charset \"%s\", %s", name_of(cs), mode_title(m));
  if (only_name) return;
  line(b, ".label %s_d021 = %d  // background", prefix, c64_charset_register(cs, SLOT_BACKGROUND));
  if (m == CS_BITMAP) {
    line(b, "// Bitmap: each char is an 8-byte tile for a cell of the bitmap;");
    line(b, "// 01 = screen RAM high nibble, 10 = low nibble, 11 = colour RAM.");
  }
  if (m == CS_MULTICOLOR) {
    line(b, ".label %s_d022 = %d  // multicolour 1", prefix, c64_charset_register(cs, SLOT_MULTICOLOR1));
    line(b, ".label %s_d023 = %d  // multicolour 2", prefix, c64_charset_register(cs, SLOT_MULTICOLOR2));
  }
  if (m == CS_ECM) {
    line(b, ".label %s_d022 = %d  // ECM background 1", prefix, c64_charset_register(cs, SLOT_ECM1));
    line(b, ".label %s_d023 = %d  // ECM background 2", prefix, c64_charset_register(cs, SLOT_ECM2));
    line(b, ".label %s_d024 = %d  // ECM background 3", prefix, c64_charset_register(cs, SLOT_ECM3));
  }
}

/* byteLines: `    .byte $xx,$yy...`, with a comment from note(line) when not empty. */
static void byte_lines(ExportBuf *b, const uint8_t *bytes, size_t n, size_t per_line,
                       void (*note)(size_t line, char *out, void *ctx), void *ctx) {
  size_t i, k;
  char *text = malloc(per_line * 4 + 120);
  if (!text) {
    b->oom = 1;
    return;
  }
  for (i = 0; i < n; i += per_line) {
    char c[96] = "";
    size_t at = 0;
    at += (size_t)sprintf(text, "    .byte ");
    for (k = i; k < i + per_line && k < n; k++) {
      at += (size_t)sprintf(text + at, k > i ? ",$%02x" : "$%02x", bytes[k]);
    }
    if (note) note(i / per_line, c, ctx);
    if (c[0]) sprintf(text + at, "  // %s", c);
    line(b, "%s", text);
  }
  free(text);
}

static void note_char(size_t l, char *out, void *ctx) {
  (void)ctx;
  sprintf(out, "char $%02lx", (unsigned long)l);
}

static void note_from(size_t l, char *out, void *ctx) {
  (void)ctx;
  sprintf(out, "$%02lx-", (unsigned long)(l * 16));
}

static void chars_at(ExportBuf *b) {
  line(b, ".label chars_skipped = *");
  line(b, "* = $3800 \"Charset\"");
}

static void chars_done(ExportBuf *b) { line(b, "* = chars_skipped \"Data\""); }

static void charset_source(ExportBuf *b, const JNode *cs, const char *prefix, int program) {
  CharsetMode m = c64_charset_mode(cs);
  size_t n, len = c64_char_count(cs) * CHAR_BYTES;
  const uint8_t *d = bytes_of(cs, "data", &n);
  uint8_t *t;
  if (len > n) len = n;
  register_labels(b, cs, prefix, 0);
  line(b, "");
  if (m == CS_BITMAP) {
    line(b, "// %lu bytes, 8 per tile; your code copies tiles into the bitmap", (unsigned long)len);
  } else if (program) {
    line(b, "// %lu bytes; the VIC reads them at $3800 ($D018 in the code)", (unsigned long)len);
    chars_at(b);
  } else {
    line(b, "// %lu bytes; the VIC needs it on a $800 boundary", (unsigned long)len);
    line(b, ".align $800");
  }
  line(b, "%s_chars:", prefix);
  byte_lines(b, d, len, CHAR_BYTES, note_char, NULL);
  if (program && m != CS_BITMAP) chars_done(b);
  line(b, "");
  line(b, "// Colour RAM value per screen code%s", m == CS_MULTICOLOR ? " (8-15 = multicolour char)" : "");
  line(b, "%s_colours:", prefix);
  t = char_colors(cs);
  if (!t) {
    b->oom = 1;
    return;
  }
  byte_lines(b, t, c64_code_count(cs), 16, note_from, NULL);
  free(t);
  if (m == CS_BITMAP) {
    const uint8_t *s = bytes_of(cs, "screenColors", &n);
    line(b, "");
    line(b, "// Screen RAM value per char (01 high nibble, 10 low nibble)");
    line(b, "%s_screen:", prefix);
    byte_lines(b, s, n, 16, note_from, NULL);
  }
  if (c64_charset_has_attributes(cs)) {
    line(b, "");
    line(b, "// Attribute (0-15, 0 = none) per screen code");
    attribute_labels(b, cs, prefix);
    line(b, "%s_attributes:", prefix);
    t = char_attributes(cs);
    if (!t) {
      b->oom = 1;
      return;
    }
    byte_lines(b, t, c64_code_count(cs), 16, note_from, NULL);
    free(t);
  }
}

static void import_binary(ExportBuf *b, const char *label, const char *file) {
  line(b, "%s:", label);
  line(b, "    .import binary \"%s\"", file);
}

static int charset_bins(const JNode *cs, const char *chars, const char *colours, const char *screen,
                        const char *attributes, int program, ExportBuf *out) {
  char prefix[80], label[96];
  const char *whats[3], *tabs[3];
  int nt = 0, k;
  CharsetMode m = c64_charset_mode(cs);
  int bitmap = m == CS_BITMAP;
  const char *per = bitmap ? "per tile" : "per screen code";
  size_t len = c64_char_count(cs) * CHAR_BYTES, n;
  bytes_of(cs, "data", &n);
  if (len > n) len = n;
  c64_asm_label(name_of(cs), "charset", prefix, sizeof prefix);
  register_labels(out, cs, prefix, chars == NULL);
  if (chars) {
    line(out, "");
    if (bitmap) {
      line(out, "// Chars .bin: %lu bytes, 8 per tile; your code copies tiles into the bitmap",
           (unsigned long)len);
      line(out, "// (tile n is at %s_chars + n * 8)", prefix);
    } else if (program) {
      line(out, "// Chars .bin: %lu bytes; the VIC reads them at $3800 ($D018 in the code)", (unsigned long)len);
      chars_at(out);
    } else {
      line(out, "// Chars .bin: %lu bytes; the VIC needs it on a $800 boundary", (unsigned long)len);
      line(out, ".align $800");
    }
    snprintf(label, sizeof label, "%s_chars", prefix);
    import_binary(out, label, chars);
    if (program && !bitmap) chars_done(out);
  }
  if (colours) {
    line(out, "");
    line(out, "// Colours .bin: colour RAM value %s%s", per,
         m == CS_MULTICOLOR ? " (8-15 = multicolour char)" : "");
    snprintf(label, sizeof label, "%s_colours", prefix);
    import_binary(out, label, colours);
  }
  if (screen && bitmap) {
    line(out, "");
    line(out, "// Screen .bin: screen RAM value %s (01 high nibble, 10 low nibble)", per);
    snprintf(label, sizeof label, "%s_screen", prefix);
    import_binary(out, label, screen);
  }
  if (attributes) {
    line(out, "");
    line(out, "// Attributes .bin: attribute (0-15, 0 = none) %s", per);
    attribute_labels(out, cs, prefix);
    snprintf(label, sizeof label, "%s_attributes", prefix);
    import_binary(out, label, attributes);
  }
  if (chars && !bitmap && !program) {
    line(out, "");
    line(out, "// Point the VIC at the chars (bits 1-3 of $D018), within its 16K bank:");
    line(out, "//     lda $d018");
    line(out, "//     and #%%11110001");
    line(out, "//     ora #((%s_chars & $3fff) / $800) << 1", prefix);
    line(out, "//     sta $d018");
  }
  if (colours) {
    whats[nt] = "colour RAM value";
    tabs[nt++] = "colours";
  }
  if (screen && bitmap) {
    whats[nt] = "screen RAM value";
    tabs[nt++] = "screen";
  }
  if (attributes) {
    whats[nt] = "attribute";
    tabs[nt++] = "attributes";
  }
  if (nt) {
    char list[96] = "";
    for (k = 0; k < nt; k++) {
      if (k) strcat(list, k == nt - 1 ? " and " : ", ");
      strcat(list, whats[k]);
    }
    line(out, "");
    line(out, "// The %s of the %s in X:", list, bitmap ? "tile" : "screen code");
    for (k = 0; k < nt; k++) line(out, "//     lda %s_%s,x", prefix, tabs[k]);
  }
  return done(out, NULL);
}

int c64_export_charset_bins_import(const JNode *cs, const char *chars, const char *colours,
                                   const char *screen, const char *attributes, ExportBuf *out) {
  return charset_bins(cs, chars, colours, screen, attributes, 0, out);
}

/* ---- maps */

static long cell_count(const JNode *map) { return c64_map_width(map) * c64_map_height(map); }

/* cellColorsOf: a cell's colour per pixel value. */
static void cell_colors(const JNode *map, const JNode *cs, long i, int c[4]) {
  const uint16_t *cells = c64_map_cells(map);
  const uint8_t *cc = c64_map_cell_colors(map);
  int k;
  c[0] = c[1] = c[2] = c[3] = 0;
  c64_char_pixel_colors(cs, cells[i], 0, c);
  if (c64_charset_mode(cs) != CS_BITMAP || !cc) return;
  for (k = 0; k < 3; k++) {
    if (cc[i * 3 + k] != CELL_COLOR_NONE) c[k + 1] = cc[i * 3 + k];
  }
}

int c64_export_map_low(const JNode *map, ExportBuf *out) {
  const uint16_t *cells = c64_map_cells(map);
  long i, n = cell_count(map);
  for (i = 0; i < n; i++) put_byte(out, cells[i] & 0xff);
  return done(out, NULL);
}

int c64_export_map_high(const JNode *map, ExportBuf *out) {
  const uint16_t *cells = c64_map_cells(map);
  long i, n = cell_count(map);
  for (i = 0; i < n; i++) put_byte(out, cells[i] >> 8);
  return done(out, NULL);
}

int c64_export_map_colors(const JNode *map, const JNode *cs, ExportBuf *out) {
  const uint16_t *cells = c64_map_cells(map);
  long i, n = cell_count(map);
  if (c64_charset_mode(cs) == CS_BITMAP) {
    for (i = 0; i < n; i++) {
      int c[4];
      cell_colors(map, cs, i, c);
      put_byte(out, c[3]);
    }
  } else {
    uint8_t *t = char_colors(cs);
    size_t nc = c64_code_count(cs);
    if (!t) return 0;
    for (i = 0; i < n; i++) put_byte(out, cells[i] < nc ? t[cells[i]] : 0);
    free(t);
  }
  return done(out, NULL);
}

int c64_export_map_screen_ram(const JNode *map, const JNode *cs, ExportBuf *out) {
  long i, n = cell_count(map);
  for (i = 0; i < n; i++) {
    int c[4];
    cell_colors(map, cs, i, c);
    put_byte(out, (c[1] << 4) | c[2]);
  }
  return done(out, NULL);
}

int c64_export_map_attributes(const JNode *map, const JNode *cs, ExportBuf *out) {
  const uint16_t *cells = c64_map_cells(map);
  long i, n = cell_count(map);
  uint8_t *t = char_attributes(cs);
  size_t nc = c64_code_count(cs);
  if (!t) return 0;
  for (i = 0; i < n; i++) put_byte(out, cells[i] < nc ? t[cells[i]] : 0);
  free(t);
  return done(out, NULL);
}

/* A table of the map as a buffer (for the KickAss source). */
static uint8_t *table_of(int (*fn)(const JNode *, const JNode *, ExportBuf *), const JNode *map,
                         const JNode *cs) {
  ExportBuf t = {0};
  if (fn(map, cs, &t) != 1) {
    export_buf_free(&t);
    return NULL;
  }
  if (!t.p) t.p = malloc(1);
  return t.p;
}

static int low_of(const JNode *map, const JNode *cs, ExportBuf *b) {
  (void)cs;
  return c64_export_map_low(map, b);
}

static int high_of(const JNode *map, const JNode *cs, ExportBuf *b) {
  (void)cs;
  return c64_export_map_high(map, b);
}

typedef struct {
  long width, per_line;
} RowNote;

static void note_row(size_t l, char *out, void *ctx) {
  const RowNote *r = ctx;
  long lines_per_row = (r->width + r->per_line - 1) / r->per_line;
  if (lines_per_row == 1 || (long)l % lines_per_row == 0) sprintf(out, "row %ld", (long)l / lines_per_row);
}

static int map_table(ExportBuf *b, const char *label, int (*fn)(const JNode *, const JNode *, ExportBuf *),
                     const JNode *map, const JNode *cs, RowNote *rn) {
  uint8_t *t = table_of(fn, map, cs);
  if (!t) return 0;
  line(b, "%s:", label);
  byte_lines(b, t, (size_t)cell_count(map), (size_t)rn->per_line, note_row, rn);
  free(t);
  return 1;
}

static int map_kickass_data(const JNode *map, const JNode *cs, int colours, int attributes, int charset,
                            ExportBuf *out) {
  char prefix[80], label[96];
  long w = c64_map_width(map), h = c64_map_height(map);
  RowNote rn;
  int ok = 1, wide = c64_charset_wide_tiles(cs);
  rn.width = w;
  rn.per_line = w < 40 ? w : 40;
  c64_asm_label(name_of(map), "map", prefix, sizeof prefix);
  if (wide) {
    comment(out, "// Map \"%s\", %ld x %ld cells; tile numbers in two tables, tile = lo + hi * 256", name_of(map), w,
         h);
  } else {
    comment(out, "// Map \"%s\", %ld x %ld chars, one screen code per cell", name_of(map), w, h);
  }
  line(out, ".label %s_width = %ld", prefix, w);
  line(out, ".label %s_height = %ld", prefix, h);
  line(out, "");
  if (wide) {
    snprintf(label, sizeof label, "%s_lo", prefix);
    ok &= map_table(out, label, low_of, map, cs, &rn);
    line(out, "");
    snprintf(label, sizeof label, "%s_hi", prefix);
    ok &= map_table(out, label, high_of, map, cs, &rn);
  } else {
    snprintf(label, sizeof label, "%s_data", prefix);
    ok &= map_table(out, label, low_of, map, cs, &rn);
  }
  if (colours) {
    line(out, "");
    line(out, "// Colour RAM per cell (copy a screen of it to $D800)");
    snprintf(label, sizeof label, "%s_colours", prefix);
    ok &= map_table(out, label, c64_export_map_colors, map, cs, &rn);
    if (c64_charset_mode(cs) == CS_BITMAP) {
      line(out, "");
      line(out, "// Screen RAM per cell: colours of 01 (high nibble) and 10 (low)");
      snprintf(label, sizeof label, "%s_screen", prefix);
      ok &= map_table(out, label, c64_export_map_screen_ram, map, cs, &rn);
    }
  }
  if (attributes) {
    line(out, "");
    line(out, "// Attribute (0-15, 0 = none) per cell");
    snprintf(label, sizeof label, "%s_attributes", prefix);
    ok &= map_table(out, label, c64_export_map_attributes, map, cs, &rn);
  }
  if (charset) {
    char csp[80];
    c64_asm_label(name_of(cs), "charset", csp, sizeof csp);
    line(out, "");
    charset_source(out, cs, csp, 1);
  }
  return ok ? done(out, NULL) : 0;
}

static int map_bins(const JNode *map, const JNode *cs, const char *map_file, const char *map_high,
                    const char *colours, const char *screen, const char *attributes, int program,
                    ExportBuf *out) {
  char prefix[80], first[96] = "", label[96], csp[80];
  long w = c64_map_width(map), h = c64_map_height(map);
  int bitmap = c64_charset_mode(cs) == CS_BITMAP;
  const char *from[2], *to[2];
  int ncopy = 0, k;
  c64_asm_label(name_of(map), "map", prefix, sizeof prefix);
  comment(out, "// Map \"%s\", %ld x %ld cells; each table has one byte per cell, row by row", name_of(map), w, h);
  line(out, ".label %s_width = %ld", prefix, w);
  line(out, ".label %s_height = %ld", prefix, h);
#define TABLE(name, file, about)                         \
  if (file) {                                            \
    snprintf(label, sizeof label, "%s_%s", prefix, name); \
    if (!first[0]) strcpy(first, label);                 \
    line(out, "");                                       \
    line(out, "%s", about);                              \
    import_binary(out, label, file);                     \
  }
  if (c64_charset_wide_tiles(cs)) {
    TABLE("lo", map_file, "// Map lo .bin: the low byte of each cell's tile number (tile = lo + hi * 256)")
    TABLE("hi", map_high, "// Map hi .bin: the high byte of each cell's tile number")
  } else {
    TABLE("data", map_file,
          bitmap ? "// Map .bin: the tile number of each cell" : "// Map .bin: the screen code of each cell")
  }
  TABLE("colours", colours, "// Colours .bin: colour RAM of each cell")
  if (bitmap) {
    TABLE("screen", screen, "// Screen .bin: screen RAM of each cell (01 high nibble, 10 low nibble)")
  }
  if (attributes) {
    snprintf(label, sizeof label, "%s_attributes", prefix);
    if (!first[0]) strcpy(first, label);
    line(out, "");
    line(out, "// Attributes .bin: attribute (0-15, 0 = none) of each cell");
    c64_asm_label(name_of(cs), "charset", csp, sizeof csp);
    attribute_labels(out, cs, csp);
    import_binary(out, label, attributes);
  }
#undef TABLE
  if (first[0]) {
    line(out, "");
    line(out, "// The byte for the cell at (column, row) is at");
    line(out, "//     %s + row * %s_width + column", first, prefix);
  }
  {
    static char a[96], c[96];
    if (bitmap ? screen != NULL : map_file != NULL) {
      snprintf(a, sizeof a, "%s_%s", prefix, bitmap ? "screen" : "data");
      from[ncopy] = a;
      to[ncopy++] = "$0400";
    }
    if (colours) {
      snprintf(c, sizeof c, "%s_colours", prefix);
      from[ncopy] = c;
      to[ncopy++] = "$d800";
    }
  }
  if (ncopy && w == 40 && h == 25 && !program) {
    static const int offs[4] = {0, 250, 500, 750};
    int o;
    line(out, "");
    line(out, "// Copy it to %s%s%s (1000 bytes each, 4 x 250):", to[0], ncopy > 1 ? " and " : "",
         ncopy > 1 ? to[1] : "");
    line(out, "//     ldx #0");
    line(out, "//     copy:");
    for (k = 0; k < ncopy; k++) {
      for (o = 0; o < 4; o++) {
        char plus[16] = "";
        if (offs[o]) snprintf(plus, sizeof plus, " + %d", offs[o]);
        line(out, "//     lda %s%s,x", from[k], plus);
        line(out, "//     sta %s%s,x", to[k], plus);
      }
    }
    line(out, "//     inx");
    line(out, "//     cpx #250");
    line(out, "//     bne copy");
  }
  return done(out, NULL);
}

int c64_export_map_bins_import(const JNode *map, const JNode *cs, const char *map_file,
                               const char *map_high, const char *colours, const char *screen,
                               const char *attributes, ExportBuf *out) {
  return map_bins(map, cs, map_file, map_high, colours, screen, attributes, 0, out);
}

/* ---- KickAssembler programs: BasicUpstart, code that shows the data, data */

/* A line of code, indented; labels go through line(). */
static void code(ExportBuf *b, const char *fmt, ...) {
  char text[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(text, sizeof text, fmt, ap);
  va_end(ap);
  line(b, "        %s", text);
}

static void set_ptr(ExportBuf *b, const char *zp, const char *value) {
  code(b, "lda #<%s", value);
  code(b, "sta %s", zp);
  code(b, "lda #>%s", value);
  code(b, "sta %s + 1", zp);
}

static void add_ptr(ExportBuf *b, const char *zp, long n) {
  code(b, "clc");
  code(b, "lda %s", zp);
  code(b, "adc #<%ld", n);
  code(b, "sta %s", zp);
  code(b, "lda %s + 1", zp);
  code(b, "adc #>%ld", n);
  code(b, "sta %s + 1", zp);
}

static void fill_call(ExportBuf *b, const char *address, long n, int value, const char *about) {
  char len[16];
  sprintf(len, "%ld", n);
  set_ptr(b, "dst", address);
  set_ptr(b, "len", len);
  code(b, "lda #%d", value);
  code(b, "jsr fill  // %s", about);
}

static void copy_call(ExportBuf *b, const char *from, const char *address, long n, const char *about) {
  char len[16];
  sprintf(len, "%ld", n);
  set_ptr(b, "src", from);
  set_ptr(b, "dst", address);
  set_ptr(b, "len", len);
  code(b, "jsr copy  // %s", about);
}

/* vicSetup: the VIC in the charset's mode, with its colour registers. */
static void vic_setup(ExportBuf *b, const JNode *cs, int chars) {
  CharsetMode m = c64_charset_mode(cs);
  int bitmap = m == CS_BITMAP;
  code(b, "sei");
  code(b, "lda #$36  // BASIC ROM out: the data may lie under it");
  code(b, "sta $01");
  code(b, "lda #%d  // background", c64_charset_register(cs, SLOT_BACKGROUND));
  code(b, "sta $d020");
  code(b, "sta $d021");
  if (m == CS_MULTICOLOR || bitmap) {
    code(b, "lda #%d  // multicolour 1", c64_charset_register(cs, SLOT_MULTICOLOR1));
    code(b, "sta $d022");
    code(b, "lda #%d  // multicolour 2", c64_charset_register(cs, SLOT_MULTICOLOR2));
    code(b, "sta $d023");
  }
  if (m == CS_ECM) {
    code(b, "lda #%d  // ECM background 1", c64_charset_register(cs, SLOT_ECM1));
    code(b, "sta $d022");
    code(b, "lda #%d  // ECM background 2", c64_charset_register(cs, SLOT_ECM2));
    code(b, "sta $d023");
    code(b, "lda #%d  // ECM background 3", c64_charset_register(cs, SLOT_ECM3));
    code(b, "sta $d024");
  }
  code(b, "lda #%s", bitmap ? "$3b  // bitmap mode" : m == CS_ECM ? "$5b  // ECM" : "$1b  // text mode");
  code(b, "sta $d011");
  code(b, "lda #%s", bitmap || m == CS_MULTICOLOR ? "$d8  // multicolour" : "$c8  // hires");
  code(b, "sta $d016");
  code(b, "lda #%s", bitmap  ? "$18  // screen $0400, bitmap $2000"
                     : chars ? "$1e  // screen $0400, chars $3800"
                             : "$15  // screen $0400, the ROM chars (no charset in this export)");
  code(b, "sta $d018");
}

/* blankCode: the first char with no pixels set, else 32. */
static int blank_code(const JNode *cs) {
  size_t n, i, k, count = c64_char_count(cs);
  const uint8_t *d = bytes_of(cs, "data", &n);
  for (i = 0; i < count && (i + 1) * 8 <= n; i++) {
    for (k = 0; k < 8 && !d[i * 8 + k]; k++) {
    }
    if (k == 8) return (int)i;
  }
  return 32;
}

static int screen_color_of(const JNode *cs, long code) {
  size_t n;
  const uint8_t *s = bytes_of(cs, "screenColors", &n);
  return code >= 0 && (size_t)code < n ? s[code] : 0;
}

/* showCharset; about gets what it shows. */
static int show_charset(ExportBuf *b, const JNode *cs, const char *chars, const char *colours,
                        const char *screen, char *about, size_t about_size) {
  uint8_t *t = char_colors(cs);
  long count = (long)c64_code_count(cs);
  if (!t) return 0;
  if (c64_charset_mode(cs) == CS_BITMAP) {
    long tiles = count < 1000 ? count : 1000;
    char note[48], range[24] = "";
    vic_setup(b, cs, 1);
    fill_call(b, "$2000", 8000, 0, "clear the bitmap");
    fill_call(b, "$0400", 1000, screen_color_of(cs, 0), "screen RAM");
    fill_call(b, "$d800", 1000, t[0], "colour RAM");
    if (chars) {
      sprintf(note, "tiles 0-%ld, one per cell", tiles - 1);
      copy_call(b, chars, "$2000", tiles * 8, note);
    }
    if (screen) copy_call(b, screen, "$0400", tiles, "their screen RAM");
    if (colours) copy_call(b, colours, "$d800", tiles, "their colour RAM");
    if (tiles < count) sprintf(range, "0-%ld ", tiles - 1);
    snprintf(about, about_size, "the charset's tiles %sone per cell", range);
  } else {
    int blank = blank_code(cs);
    vic_setup(b, cs, chars != NULL);
    fill_call(b, "$0400", 1000, blank, "clear the screen");
    fill_call(b, "$d800", 1000, t[blank], "and its colours");
    set_ptr(b, "dst", "$0400 + 4 * 40 + 12");
    set_ptr(b, "cdst", "$d800 + 4 * 40 + 12");
    code(b, "ldx #0  // screen code");
    line(b, "grid:");
    code(b, "ldy #0");
    line(b, "gridCell:");
    code(b, "txa");
    code(b, "sta (dst),y");
    if (colours) code(b, "lda %s,x  // its colour", colours);
    else code(b, "lda #%d  // (no colours in this export)", t[0]);
    code(b, "sta (cdst),y");
    code(b, "inx");
    code(b, "iny");
    code(b, "cpy #16");
    code(b, "bne gridCell");
    add_ptr(b, "dst", 40);
    add_ptr(b, "cdst", 40);
    code(b, "cpx #0");
    code(b, "bne grid");
    snprintf(about, about_size, "the charset, 16 x 16 chars");
  }
  free(t);
  return 1;
}

typedef struct MapLabels {
  const char *cells, *high, *colours, *screen, *chars, *char_colours, *char_screen;
} MapLabels;

/* showMap: the map's top left screen (40 x 25 cells at most). */
static int show_map(ExportBuf *b, const JNode *map, const JNode *cs, const MapLabels *at, char *about,
                    size_t about_size) {
  long w = c64_map_width(map), h = c64_map_height(map);
  long cols = w < 40 ? w : 40, rows = h < 25 ? h : 25;
  int part = cols < 40 || rows < 25;
  uint8_t *t = char_colors(cs);
  long count = (long)c64_code_count(cs);
  int blank;
  if (!t) return 0;
  blank = c64_map_blank(map);
  if (blank > count - 1) blank = (int)(count - 1);
  if (w > cols || h > rows) snprintf(about, about_size, "the map's top left %ld x %ld cells", cols, rows);
  else snprintf(about, about_size, "the map");
  if (!at->cells) {
    vic_setup(b, cs, at->chars != NULL);
  } else if (c64_charset_mode(cs) != CS_BITMAP) {
    vic_setup(b, cs, at->chars != NULL);
    if (part) {
      fill_call(b, "$0400", 1000, blank, "clear the screen (the blank char)");
      fill_call(b, "$d800", 1000, t[blank], "and its colours");
    }
    set_ptr(b, "src", at->cells);
    if (at->colours) set_ptr(b, "csrc", at->colours);
    set_ptr(b, "dst", "$0400");
    set_ptr(b, "cdst", "$d800");
    code(b, "lda #%ld", rows);
    code(b, "sta count");
    line(b, "row:");
    code(b, "ldy #%ld", cols - 1);
    line(b, "cell:");
    code(b, "lda (src),y");
    code(b, "sta (dst),y");
    if (at->colours) {
      code(b, "lda (csrc),y  // its colour RAM");
    } else if (at->char_colours) {
      code(b, "tax");
      code(b, "lda %s,x  // its char's colour", at->char_colours);
    } else {
      code(b, "lda #%d  // (no colours in this export)", t[blank]);
    }
    code(b, "sta (cdst),y");
    code(b, "dey");
    code(b, "bpl cell");
    add_ptr(b, "src", w);
    if (at->colours) add_ptr(b, "csrc", w);
    add_ptr(b, "dst", 40);
    add_ptr(b, "cdst", 40);
    code(b, "dec count");
    code(b, "bne row");
  } else {
    int wide = c64_charset_wide_tiles(cs);
    vic_setup(b, cs, 1);
    fill_call(b, "$2000", 8000, 0, "clear the bitmap");
    if (part) {
      fill_call(b, "$0400", 1000, screen_color_of(cs, blank), "screen RAM");
      fill_call(b, "$d800", 1000, t[blank], "colour RAM");
    }
    set_ptr(b, "src", at->cells);
    if (at->high) set_ptr(b, "hsrc", at->high);
    if (at->screen) set_ptr(b, "ssrc", at->screen);
    if (at->colours) set_ptr(b, "csrc", at->colours);
    set_ptr(b, "bmp", "$2000");
    set_ptr(b, "dst", "$0400");
    set_ptr(b, "cdst", "$d800");
    code(b, "lda #%ld", rows);
    code(b, "sta count");
    line(b, "row:");
    code(b, "ldy #0");
    line(b, "cell:");
    code(b, "sty col");
    if (at->chars) {
      code(b, "lda (src),y  // tile number");
      code(b, "sta tile");
      code(b, "%s", at->high ? "lda (hsrc),y" : "lda #0");
      code(b, "sta tile + 1");
      code(b, "asl tile  // x 8");
      code(b, "rol tile + 1");
      code(b, "asl tile");
      code(b, "rol tile + 1");
      code(b, "asl tile");
      code(b, "rol tile + 1");
      code(b, "clc");
      code(b, "lda tile");
      code(b, "adc #<%s", at->chars);
      code(b, "sta tile");
      code(b, "lda tile + 1");
      code(b, "adc #>%s", at->chars);
      code(b, "sta tile + 1");
      code(b, "ldy #7");
      line(b, "tileByte:");
      code(b, "lda (tile),y");
      code(b, "sta (bmp),y");
      code(b, "dey");
      code(b, "bpl tileByte");
      code(b, "ldy col");
    }
    if (at->screen) {
      code(b, "lda (ssrc),y  // its screen RAM");
    } else if (at->char_screen && !wide) {
      code(b, "lda (src),y");
      code(b, "tax");
      code(b, "lda %s,x  // its tile's screen RAM", at->char_screen);
    } else {
      code(b, "lda #%d  // (no screen RAM in this export)", screen_color_of(cs, blank));
    }
    code(b, "sta (dst),y");
    if (at->colours) {
      code(b, "lda (csrc),y  // its colour RAM");
    } else if (at->char_colours && !wide) {
      code(b, "lda (src),y");
      code(b, "tax");
      code(b, "lda %s,x  // its tile's colour RAM", at->char_colours);
    } else {
      code(b, "lda #%d  // (no colour RAM in this export)", t[blank]);
    }
    code(b, "sta (cdst),y");
    add_ptr(b, "bmp", 8);
    code(b, "iny");
    code(b, "cpy #%ld", cols);
    code(b, "beq rowDone");
    code(b, "jmp cell  // (too far to branch)");
    line(b, "rowDone:");
    add_ptr(b, "src", w);
    if (at->high) add_ptr(b, "hsrc", w);
    if (at->screen) add_ptr(b, "ssrc", w);
    if (at->colours) add_ptr(b, "csrc", w);
    add_ptr(b, "dst", 40);
    add_ptr(b, "cdst", 40);
    if (cols < 40) add_ptr(b, "bmp", (40 - cols) * 8);
    code(b, "dec count");
    code(b, "beq shown");
    code(b, "jmp row");
    line(b, "shown:");
  }
  free(t);
  return 1;
}

/* kickAssProgram: header, BasicUpstart, the code, the routines, the data. */
/* Where the data goes, the first address it must not reach, and why. */
typedef struct {
  const char *at, *end, *too_far;
} Place;

static const Place PROGRAM_PLACE = {
    "$4000", "$d000", "The data runs past $CFFF: too much to load into a C64 with this program"};
static const Place SPRITES_PLACE = {
    "$2000", "$4000",
    "The sprites run past $3FFF, where the VIC (bank 0) can not see them: export 128 at most"};

static int kickass_program(ExportBuf *out, const char *project_name, const char *about, const ExportBuf *show,
                           const ExportBuf *data, const Place *place) {
  static const char *const consts[] = {
      ".const src = $f7  // zero page pointers", ".const dst = $f9", ".const csrc = $fb", ".const cdst = $fd",
      ".const len = $22", ".const tile = $24", ".const bmp = $26", ".const hsrc = $28", ".const ssrc = $2a",
      ".const count = $2c", ".const col = $2d"};
  size_t i;
  if (show->oom || data->oom) return 0;
  comment(out, "// %s \302\267 made with C64-Pad", project_name);
  line(out, "// A KickAssembler program: assemble and run it to see %s.", about);
  line(out, "//     java -jar KickAss.jar <this file>");
  line(out, "// The code is at $0810, the data from %s; the screen is at $0400.", place->at);
  line(out, "");
  for (i = 0; i < sizeof consts / sizeof consts[0]; i++) line(out, "%s", consts[i]);
  line(out, "");
  line(out, "BasicUpstart2(start)");
  line(out, "");
  line(out, "* = $0810 \"Code\"");
  line(out, "start:");
  put(out, show->p, show->n);
  line(out, "done:");
  code(out, "jmp done  // stay on this screen");
  line(out, "");
  line(out, "// Fills len bytes from dst with A.");
  line(out, "fill:");
  code(out, "ldy #0");
  code(out, "ldx len + 1");
  code(out, "beq fillRest");
  line(out, "fillPage:");
  code(out, "sta (dst),y");
  code(out, "iny");
  code(out, "bne fillPage");
  code(out, "inc dst + 1");
  code(out, "dex");
  code(out, "bne fillPage");
  line(out, "fillRest:");
  code(out, "ldx len");
  code(out, "beq fillDone");
  line(out, "fillByte:");
  code(out, "sta (dst),y");
  code(out, "iny");
  code(out, "dex");
  code(out, "bne fillByte");
  line(out, "fillDone:");
  code(out, "rts");
  line(out, "");
  line(out, "// Copies len bytes from src to dst.");
  line(out, "copy:");
  code(out, "ldy #0");
  code(out, "ldx len + 1");
  code(out, "beq copyRest");
  line(out, "copyPage:");
  code(out, "lda (src),y");
  code(out, "sta (dst),y");
  code(out, "iny");
  code(out, "bne copyPage");
  code(out, "inc src + 1");
  code(out, "inc dst + 1");
  code(out, "dex");
  code(out, "bne copyPage");
  line(out, "copyRest:");
  code(out, "ldx len");
  code(out, "beq copyDone");
  line(out, "copyByte:");
  code(out, "lda (src),y");
  code(out, "sta (dst),y");
  code(out, "iny");
  code(out, "dex");
  code(out, "bne copyByte");
  line(out, "copyDone:");
  code(out, "rts");
  line(out, "");
  line(out, "* = %s \"Data\"", place->at);
  put(out, data->p, data->n); /* its lines, each ending "\n" */
  line(out, "");
  line(out, ".errorif * > %s, \"%s\"", place->end, place->too_far);
  return done(out, NULL);
}

/* Shows, then data, as one program (frees both). */
static int finish_program(ExportBuf *out, const char *project_name, const char *about, ExportBuf *show,
                          ExportBuf *data, int ok) {
  int r = ok > 0 ? kickass_program(out, project_name, about, show, data, &PROGRAM_PLACE) : ok;
  export_buf_free(show);
  export_buf_free(data);
  return r;
}

int c64_export_charset_kickass(const JNode *cs, const char *project_name, ExportBuf *out) {
  ExportBuf show = {0}, data = {0};
  char prefix[80], chars[96], colours[96], screen[96], about[80];
  int ok;
  c64_asm_label(name_of(cs), "charset", prefix, sizeof prefix);
  snprintf(chars, sizeof chars, "%s_chars", prefix);
  snprintf(colours, sizeof colours, "%s_colours", prefix);
  snprintf(screen, sizeof screen, "%s_screen", prefix);
  ok = show_charset(&show, cs, chars, colours, c64_charset_mode(cs) == CS_BITMAP ? screen : NULL, about,
                    sizeof about);
  charset_source(&data, cs, prefix, 1);
  return finish_program(out, project_name, about, &show, &data, ok);
}

int c64_export_charset_bins_program(const JNode *cs, const char *chars, const char *colours, const char *screen,
                                    const char *attributes, const char *project_name, ExportBuf *out) {
  ExportBuf show = {0}, data = {0};
  char prefix[80], lc[96], lk[96], ls[96], about[80];
  int ok, bitmap = c64_charset_mode(cs) == CS_BITMAP;
  c64_asm_label(name_of(cs), "charset", prefix, sizeof prefix);
  snprintf(lc, sizeof lc, "%s_chars", prefix);
  snprintf(lk, sizeof lk, "%s_colours", prefix);
  snprintf(ls, sizeof ls, "%s_screen", prefix);
  ok = show_charset(&show, cs, chars ? lc : NULL, colours ? lk : NULL, bitmap && screen ? ls : NULL, about,
                    sizeof about);
  if (ok > 0) ok = charset_bins(cs, chars, colours, screen, attributes, 1, &data);
  return finish_program(out, project_name, about, &show, &data, ok);
}

int c64_export_map_kickass(const JNode *map, const JNode *cs, const char *project_name, int colours,
                           int attributes, int charset, ExportBuf *out) {
  ExportBuf show = {0}, data = {0};
  char prefix[80], csp[80], cells[96], high[96], col[96], scr[96], chars[96], ccol[96], cscr[96], about[80];
  int ok, wide = c64_charset_wide_tiles(cs), bitmap = c64_charset_mode(cs) == CS_BITMAP;
  MapLabels at;
  c64_asm_label(name_of(map), "map", prefix, sizeof prefix);
  c64_asm_label(name_of(cs), "charset", csp, sizeof csp);
  snprintf(cells, sizeof cells, "%s_%s", prefix, wide ? "lo" : "data");
  snprintf(high, sizeof high, "%s_hi", prefix);
  snprintf(col, sizeof col, "%s_colours", prefix);
  snprintf(scr, sizeof scr, "%s_screen", prefix);
  snprintf(chars, sizeof chars, "%s_chars", csp);
  snprintf(ccol, sizeof ccol, "%s_colours", csp);
  snprintf(cscr, sizeof cscr, "%s_screen", csp);
  at.cells = cells;
  at.high = wide ? high : NULL;
  at.colours = colours ? col : NULL;
  at.screen = colours && bitmap ? scr : NULL;
  at.chars = charset ? chars : NULL;
  at.char_colours = charset ? ccol : NULL;
  at.char_screen = charset && bitmap ? cscr : NULL;
  ok = show_map(&show, map, cs, &at, about, sizeof about);
  if (ok > 0) ok = map_kickass_data(map, cs, colours, attributes, charset, &data);
  return finish_program(out, project_name, about, &show, &data, ok);
}

int c64_export_map_bins_program(const JNode *map, const JNode *cs, const char *map_file, const char *map_high,
                                const char *colours, const char *screen, const char *attributes,
                                const char *charset_chars, const char *project_name, ExportBuf *out) {
  ExportBuf show = {0}, data = {0};
  char prefix[80], csp[80], cells[96], high[96], col[96], scr[96], chars[96], about[80];
  int ok, wide = c64_charset_wide_tiles(cs), bitmap = c64_charset_mode(cs) == CS_BITMAP;
  MapLabels at;
  c64_asm_label(name_of(map), "map", prefix, sizeof prefix);
  c64_asm_label(name_of(cs), "charset", csp, sizeof csp);
  snprintf(cells, sizeof cells, "%s_%s", prefix, wide ? "lo" : "data");
  snprintf(high, sizeof high, "%s_hi", prefix);
  snprintf(col, sizeof col, "%s_colours", prefix);
  snprintf(scr, sizeof scr, "%s_screen", prefix);
  snprintf(chars, sizeof chars, "%s_chars", csp);
  at.cells = map_file ? cells : NULL;
  at.high = wide && map_high ? high : NULL;
  at.colours = colours ? col : NULL;
  at.screen = bitmap && screen ? scr : NULL;
  at.chars = charset_chars ? chars : NULL;
  at.char_colours = at.char_screen = NULL;
  ok = show_map(&show, map, cs, &at, about, sizeof about);
  if (ok > 0) ok = map_bins(map, cs, map_file, map_high, colours, screen, attributes, 1, &data);
  if (ok > 0 && charset_chars) {
    line(&data, "");
    ok = charset_bins(cs, charset_chars, NULL, NULL, NULL, 1, &data);
  }
  return finish_program(out, project_name, about, &show, &data, ok);
}

/* ---- sprite programs */

/* showSprites: up to 8 sprites of the range side by side, with their colours,
   modes and expansion; an overlay sits on its base (the lower slot). */
static int show_sprites(ExportBuf *b, const JNode *set, long from, long to, int background, char *about,
                        size_t about_size) {
  struct {
    long index, x, y;
  } slots[8];
  int n = 0, k, used = 0;
  long i, x = 32, y = 70, row_height = 0, lo = -1, hi = -1;
  char prefix[80], bits[6][10];
  if (!sprite_range_ok(set, from, to)) return -1;
  c64_asm_label(name_of(set), "sprites", prefix, sizeof prefix);
  for (i = from; i <= to; i++) {
    long group[2];
    int g = 0, j, wide = 0, tall = 0;
    long w, h;
    if (overlays_next(set, i) && i + 1 <= to) group[g++] = i + 1;
    group[g++] = i;
    if (used + g > 8) break;
    used += g;
    for (j = 0; j < g; j++) {
      const JNode *s = c64_sprite_at(set, (size_t)group[j]);
      wide |= c64_flag(s, "expandX");
      tall |= c64_flag(s, "expandY");
    }
    w = wide ? 48 : 24;
    h = tall ? 42 : 21;
    if (x + w > 344) {
      x = 32;
      y += row_height + 12;
      row_height = 0;
    }
    for (j = 0; j < g; j++) {
      slots[n].index = group[j];
      slots[n].x = x;
      slots[n].y = y;
      n++;
    }
    x += w + 16;
    if (h > row_height) row_height = h;
    i += g - 1;
  }
  for (k = 0; k < 6; k++) {
    int bit;
    bits[k][0] = '%';
    for (bit = 0; bit < 8; bit++) {
      int slot = 7 - bit, on = 0;
      if (slot < n) {
        const JNode *s = c64_sprite_at(set, (size_t)slots[slot].index);
        switch (k) {
          case 0: on = slots[slot].x > 255; break;
          case 1: on = sprite_mc(s); break;
          case 2: on = c64_flag(s, "expandX"); break;
          case 3: on = c64_flag(s, "expandY"); break;
          default: on = 1;
        }
      }
      bits[k][1 + bit] = (char)(on ? '1' : '0');
    }
    bits[k][9] = 0;
  }
  code(b, "sei");
  code(b, "lda #%d  // background", background);
  code(b, "sta $d020");
  code(b, "sta $d021");
  code(b, "lda #%ld  // multicolour 1", c64_int(set, "multicolor1", 0));
  code(b, "sta $d025");
  code(b, "lda #%ld  // multicolour 2", c64_int(set, "multicolor2", 0));
  code(b, "sta $d026");
  fill_call(b, "$0400", 1000, 32, "clear the screen");
  for (k = 0; k < n; k++) {
    code(b, "lda #(%s_%ld & $3fff) / 64  // sprite %ld", prefix, slots[k].index, slots[k].index);
    code(b, "sta $07f8 + %d", k);
    code(b, "lda #%ld  // its colour", c64_int(c64_sprite_at(set, (size_t)slots[k].index), "color", 0));
    code(b, "sta $d027 + %d", k);
    code(b, "lda #%ld", slots[k].x & 0xff);
    code(b, "sta $d000 + %d", k * 2);
    code(b, "lda #%ld", slots[k].y);
    code(b, "sta $d001 + %d", k * 2);
    if (lo < 0 || slots[k].index < lo) lo = slots[k].index;
    if (slots[k].index > hi) hi = slots[k].index;
  }
  code(b, "lda #%s  // x 256 and up", bits[0]);
  code(b, "sta $d010");
  code(b, "lda #%s  // multicolour", bits[1]);
  code(b, "sta $d01c");
  code(b, "lda #%s  // expand X", bits[2]);
  code(b, "sta $d01d");
  code(b, "lda #%s  // expand Y", bits[3]);
  code(b, "sta $d017");
  code(b, "lda #%s  // on", bits[4]);
  code(b, "sta $d015");
  if (n == to - from + 1) {
    if (to > from) snprintf(about, about_size, "sprites %ld-%ld", from, to);
    else snprintf(about, about_size, "sprite %ld", from);
  } else {
    snprintf(about, about_size, "sprites %ld-%ld (8 hardware sprites at a time)", lo, hi);
  }
  return done(b, NULL);
}

static int sprites_program(ExportBuf *out, const char *project_name, ExportBuf *show, ExportBuf *data,
                           const char *about, int ok) {
  int r = ok > 0 ? kickass_program(out, project_name, about, show, data, &SPRITES_PLACE) : ok;
  export_buf_free(show);
  export_buf_free(data);
  return r;
}

int c64_export_sprites_kickass(const JNode *set, long from, long to, int pad_attributes, int background,
                               const char *project_name, ExportBuf *out) {
  ExportBuf show = {0}, data = {0};
  char about[80];
  int ok = show_sprites(&show, set, from, to, background, about, sizeof about);
  if (ok > 0) ok = sprites_source(set, from, to, pad_attributes, project_name, &data);
  return sprites_program(out, project_name, &show, &data, about, ok);
}

int c64_export_sprites_bins_program(const JNode *set, const char *file_name, long from, long to, int background,
                                    const char *project_name, ExportBuf *out) {
  ExportBuf show = {0}, data = {0};
  char about[80];
  int ok = show_sprites(&show, set, from, to, background, about, sizeof about);
  if (ok > 0) ok = sprites_import(set, file_name, from, to, 1, &data);
  return sprites_program(out, project_name, &show, &data, about, ok);
}

int c64_export_koala(const JNode *map, const JNode *cs, long sx, long sy, ExportBuf *out) {
  long w = c64_map_width(map), h = c64_map_height(map), x0, y0, x, y;
  const uint16_t *cells = c64_map_cells(map);
  size_t n;
  const uint8_t *data = bytes_of(cs, "data", &n);
  uint8_t *pic = calloc(10003, 1);
  if (!pic) return 0;
  x0 = sx < w - SCREEN_WIDTH ? sx : w - SCREEN_WIDTH;
  if (x0 < 0) x0 = 0;
  y0 = sy < h - SCREEN_HEIGHT ? sy : h - SCREEN_HEIGHT;
  if (y0 < 0) y0 = 0;
  pic[0] = 0x00;
  pic[1] = 0x60;
  for (y = 0; y < SCREEN_HEIGHT && y < h; y++) {
    for (x = 0; x < SCREEN_WIDTH && x < w; x++) {
      long i = (y0 + y) * w + x0 + x, o = y * SCREEN_WIDTH + x;
      size_t code = cells[i];
      int c[4];
      if ((code + 1) * CHAR_BYTES <= n) memcpy(pic + 2 + o * CHAR_BYTES, data + code * CHAR_BYTES, CHAR_BYTES);
      cell_colors(map, cs, i, c);
      pic[8002 + o] = (uint8_t)((c[1] << 4) | c[2]);
      pic[9002 + o] = (uint8_t)c[3];
    }
  }
  pic[10002] = (uint8_t)c64_charset_register(cs, SLOT_BACKGROUND);
  put(out, pic, 10003);
  free(pic);
  return done(out, NULL);
}

/* A CharPad block: $DA, $B0 + its number. */
static void ctm_block(ExportBuf *b, int *count) {
  put_byte(b, 0xda);
  put_byte(b, 0xb0 | (*count)++);
}

static void ctm_map_block(ExportBuf *b, const JNode *map) {
  long w = c64_map_width(map), h = c64_map_height(map), i;
  const uint16_t *cells = c64_map_cells(map);
  put_byte(b, (int)(w & 0xff));
  put_byte(b, (int)(w >> 8));
  put_byte(b, (int)(h & 0xff));
  put_byte(b, (int)(h >> 8));
  for (i = 0; i < w * h; i++) {
    put_byte(b, cells[i] & 0xff);
    put_byte(b, cells[i] >> 8);
  }
}

int c64_export_ctm(const JNode *map, const JNode *cs, ExportBuf *out, ExportBuf *warn) {
  CharsetMode m = c64_charset_mode(cs);
  int blocks = 0;
  size_t n, i;
  const uint8_t *data = bytes_of(cs, "data", &n);
  if (c64_charset_wide_tiles(cs)) {
    /* version 8, CharPad's multicolour bitmap mode */
    size_t size = c64_charset_size(cs), na, nc, ns;
    const uint8_t *attrs = bytes_of(cs, "attributes", &na);
    const uint8_t *colors = bytes_of(cs, "colors", &nc);
    const uint8_t *scr = bytes_of(cs, "screenColors", &ns);
    const uint8_t *cc = c64_map_cell_colors(map);
    long k, cells = cell_count(map);
    int own = 0;
    if (warn) {
      line(warn, "Saved as a CharPad 2.8+ project (file version 8) in multicolour bitmap mode, as CharPad keeps "
                 "more than 256 tiles.");
      for (k = 0; cc && k < cells * 3; k++) {
        if (cc[k] != CELL_COLOR_NONE) own = 1;
      }
      if (own) line(warn, "CharPad has no colours per cell: cells keep their tile's own colours.");
    }
    put(out, "CTM", 3);
    put_byte(out, 8);
    put_byte(out, 4);
    put_byte(out, 2);
    put_byte(out, 0);
    put_byte(out, c64_charset_register(cs, SLOT_BACKGROUND));
    put_byte(out, c64_charset_register(cs, SLOT_MULTICOLOR1));
    put_byte(out, c64_charset_register(cs, SLOT_MULTICOLOR2));
    put_byte(out, 0);
    put_byte(out, nc ? colors[0] : 0);
    put_byte(out, ns ? scr[0] & 15 : 0);
    put_byte(out, ns ? scr[0] >> 4 : 0);
    ctm_block(out, &blocks);
    put_byte(out, (int)((size - 1) & 0xff));
    put_byte(out, (int)((size - 1) >> 8));
    put(out, data, n);
    ctm_block(out, &blocks);
    put(out, attrs, na);
    ctm_block(out, &blocks);
    for (i = 0; i < size; i++) {
      put_byte(out, i < nc ? colors[i] : 0);
      put_byte(out, i < ns ? scr[i] & 15 : 0);
      put_byte(out, i < ns ? scr[i] >> 4 : 0);
    }
    ctm_block(out, &blocks);
    ctm_map_block(out, map);
    return done(out, warn);
  }
  if (warn && m == CS_BITMAP) {
    line(warn, "CharPad has no bitmap mode: saved as multicolour chars, without the screen RAM colours.");
  }
  if (warn && m == CS_ECM) line(warn, "ECM needs CharPad 2.8 or later (Free 2.86 opens ECM as hires).");
  put(out, "CTM", 3);
  put_byte(out, 7);
  if (m == CS_ECM) {
    put_byte(out, c64_charset_register(cs, SLOT_BACKGROUND));
    put_byte(out, c64_charset_register(cs, SLOT_ECM1));
    put_byte(out, c64_charset_register(cs, SLOT_ECM2));
    put_byte(out, c64_charset_register(cs, SLOT_ECM3));
  } else {
    put_byte(out, c64_charset_register(cs, SLOT_BACKGROUND));
    put_byte(out, c64_charset_register(cs, SLOT_MULTICOLOR1));
    put_byte(out, c64_charset_register(cs, SLOT_MULTICOLOR2));
    put_byte(out, 0);
  }
  put_byte(out, 1);
  put_byte(out, 2);
  put_byte(out, m == CS_HIRES ? 0 : m == CS_ECM ? 2 : 1);
  put_byte(out, 0);
  ctm_block(out, &blocks);
  put_byte(out, 0xff);
  put_byte(out, 0x00);
  put(out, data, n);
  ctm_block(out, &blocks);
  {
    uint8_t *col = char_colors(cs), *att = char_attributes(cs);
    size_t count = c64_code_count(cs);
    if (!col || !att) {
      free(col);
      free(att);
      return 0;
    }
    for (i = 0; i < count; i++) put_byte(out, (att[i] << 4) | col[i]);
    free(col);
    free(att);
  }
  ctm_block(out, &blocks);
  ctm_map_block(out, map);
  return done(out, warn);
}

void export_buf_put(ExportBuf *b, const void *data, size_t n) { put(b, data, n); }

void c64_safe_file_name(const char *name, char *out, size_t size) {
  const char *a = name, *z = name + strlen(name);
  size_t n = 0, start = 0;
  int run = 0;
  if (size == 0) return;
  /* trim() */
  while (a < z && (*a == ' ' || (*a >= 9 && *a <= 13))) a++;
  while (z > a && (z[-1] == ' ' || (z[-1] >= 9 && z[-1] <= 13))) z--;
  /* .replace(/[^\w.-]+/g, '-') */
  for (; a < z && n + 1 < size; a++) {
    unsigned char c = (unsigned char)*a;
    int word = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
               c == '.' || c == '-';
    if (word) {
      out[n++] = (char)c;
      run = 0;
    } else if (!run) {
      out[n++] = '-';
      run = 1;
    }
  }
  /* .replace(/^-+|-+$/g, '') */
  while (n > 0 && out[n - 1] == '-') n--;
  while (start < n && out[start] == '-') start++;
  memmove(out, out + start, n - start);
  out[n - start] = 0;
  if (n == start) snprintf(out, size, "untitled");
}
