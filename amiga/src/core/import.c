#include "import.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "charmap.h"
#include "model.h"
#include "palette.h"

#define TIMES "\xc3\x97" /* the × sign, in UTF-8 */

void c64_import_free(ImportPlan *plan) {
  free(plan->data);
  free(plan->colors);
  free(plan->screen_colors);
  free(plan->attributes);
  free(plan->cells);
  free(plan->cell_colors);
  memset(plan, 0, sizeof *plan);
}

static void fact(ImportPlan *p, const char *fmt, ...) {
  va_list ap;
  if (p->n_facts >= IMPORT_MAX_FACTS) return;
  va_start(ap, fmt);
  vsnprintf(p->facts[p->n_facts++], sizeof p->facts[0], fmt, ap);
  va_end(ap);
}

static void note(ImportPlan *p, const char *fmt, ...) {
  va_list ap;
  if (p->n_notes >= IMPORT_MAX_NOTES) return;
  va_start(ap, fmt);
  vsnprintf(p->notes[p->n_notes++], sizeof p->notes[0], fmt, ap);
  va_end(ap);
}

static int fail(ImportPlan *p, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(p->error, sizeof p->error, fmt, ap);
  va_end(ap);
  return -1;
}

/* ---- CharPad (import/charpad/parse.ts, convert.ts) */

enum { CTM_HIRES, CTM_MULTICOLOR, CTM_ECM, CTM_BITMAP_HIRES, CTM_BITMAP_MC };

typedef struct {
  const uint8_t *b;
  size_t len, at;
  int block;
  ImportPlan *plan;
  int failed;
} Reader;

static int need(Reader *r, size_t n) {
  if (r->failed) return 0;
  if (r->at + n > r->len) {
    fail(r->plan, "The file ends too soon: is it complete?");
    r->failed = 1;
    return 0;
  }
  return 1;
}

static int rbyte(Reader *r) { return need(r, 1) ? r->b[r->at++] : 0; }

static long rword(Reader *r) {
  long lo = rbyte(r);
  return lo | ((long)rbyte(r) << 8);
}

static const uint8_t *take(Reader *r, size_t n) {
  const uint8_t *p;
  if (!need(r, n)) return NULL;
  p = r->b + r->at;
  r->at += n;
  return p;
}

static void marker(Reader *r) {
  size_t at = r->at;
  int a = rbyte(r), b = rbyte(r);
  if (r->failed) return;
  if (a != 0xda || b != (0xb0 | (r->block & 0x0f))) {
    fail(r->plan, "Block %d isn't where it should be (offset %lu): the file may be damaged.", r->block,
         (unsigned long)at);
    r->failed = 1;
    return;
  }
  r->block++;
}

static int is_marker(const Reader *r, size_t at) {
  return at + 1 < r->len && r->b[at] == 0xda && (r->b[at + 1] & 0xf0) == 0xb0;
}

static const char *const TILES_REFUSED =
    "This project uses CharPad's tile system. Only projects without tiles (a charset and a char map) can "
    "be imported.";

typedef struct {
  int version, display, colouring; /* colouring: 0 global, 1 tile, 2 char */
  int reg[4];
  long count;
  const uint8_t *chars;
  uint8_t *materials, *ram, *high, *low; /* malloc'd, count each */
  long w, h;
  const uint8_t *map; /* words, little-endian */
} CtmDoc;

static void doc_free(CtmDoc *d) {
  free(d->materials);
  free(d->ram);
  free(d->high);
  free(d->low);
}

static int doc_alloc(CtmDoc *d) {
  size_t n = (size_t)(d->count > 0 ? d->count : 1);
  d->materials = calloc(n, 1);
  d->ram = calloc(n, 1);
  d->high = calloc(n, 1);
  d->low = calloc(n, 1);
  return d->materials && d->ram && d->high && d->low;
}

static int check_colouring(Reader *r, int v) {
  if (v >= 3) {
    fail(r->plan, "Unknown colouring method %d.", v);
    r->failed = 1;
  }
  return v;
}

static int check_display(Reader *r, int v) {
  if (v >= 5) {
    fail(r->plan, "Unknown display mode %d.", v);
    r->failed = 1;
  }
  return v;
}

/* V5-V7 attributes: material << 4 | colour. */
static void from_attributes(CtmDoc *d, const uint8_t *attrs, int char_colour) {
  long i;
  for (i = 0; i < d->count; i++) {
    d->ram[i] = (uint8_t)(d->colouring == 2 ? attrs[i] & 15 : char_colour & 15);
    d->high[i] = d->low[i] = 0;
    d->materials[i] = (uint8_t)(attrs[i] >> 4);
  }
}

/* parseCtm. 1 read, -1 refused (plan->error), 0 out of memory. */
static int parse_ctm(Reader *r, CtmDoc *d) {
  const uint8_t *attrs;
  int char_colour, flags;
  if (r->len < 4 || r->b[0] != 0x43 || r->b[1] != 0x54 || r->b[2] != 0x4d) {
    return fail(r->plan, "Not a CharPad project (.ctm) file.");
  }
  r->at = 3;
  d->version = rbyte(r);
  if (d->version < 5) {
    return fail(r->plan,
                "This is a CharPad version %d file, from before CharPad 2. Open it in a newer CharPad and save it "
                "again to import it.",
                d->version);
  }
  if (d->version > 9) {
    return fail(r->plan, "This is a CharPad version %d file; C64-Pad reads versions 5 to 9.", d->version);
  }
  if (d->version == 5) {
    d->reg[0] = rbyte(r);
    d->reg[1] = rbyte(r);
    d->reg[2] = rbyte(r);
    d->reg[3] = 0;
    char_colour = rbyte(r);
    d->colouring = check_colouring(r, rbyte(r));
    flags = rbyte(r);
    if (r->failed) return -1;
    if (flags & 1) return fail(r->plan, "%s", TILES_REFUSED);
    d->count = rword(r) + 1;
    rword(r);
    rbyte(r);
    rbyte(r);
    d->w = rword(r);
    d->h = rword(r);
    d->chars = take(r, (size_t)d->count * 8);
    attrs = take(r, (size_t)d->count);
    if (r->failed) return -1;
    if (!doc_alloc(d)) return 0;
    from_attributes(d, attrs, char_colour);
    d->display = flags & 4 ? CTM_MULTICOLOR : CTM_HIRES;
  } else if (d->version <= 7) {
    int tiles;
    d->reg[0] = rbyte(r);
    d->reg[1] = rbyte(r);
    d->reg[2] = rbyte(r);
    d->reg[3] = d->version == 7 ? rbyte(r) : 0;
    char_colour = rbyte(r);
    d->colouring = check_colouring(r, rbyte(r));
    if (r->failed) return -1;
    if (d->version == 6) {
      flags = rbyte(r);
      d->display = flags & 1 ? CTM_MULTICOLOR : CTM_HIRES;
      tiles = (flags & 2) != 0;
    } else {
      d->display = check_display(r, rbyte(r));
      tiles = (rbyte(r) & 1) != 0;
      if (r->failed) return -1;
      if (d->display == CTM_BITMAP_HIRES || d->display == CTM_BITMAP_MC) {
        return fail(r->plan, "Display mode %s isn't known in version 7.",
                    d->display == CTM_BITMAP_HIRES ? "bitmap-hires" : "bitmap-multicolor");
      }
    }
    if (r->failed) return -1;
    if (tiles) return fail(r->plan, "%s", TILES_REFUSED);
    marker(r);
    d->count = rword(r) + 1;
    d->chars = take(r, (size_t)d->count * 8);
    marker(r);
    attrs = take(r, (size_t)d->count);
    marker(r);
    if (r->failed) return -1;
    if (!doc_alloc(d)) return 0;
    from_attributes(d, attrs, char_colour);
    d->w = rword(r);
    d->h = rword(r);
  } else {
    int prototype, size, ram_at, high_at, low_at, k;
    const uint8_t *base, *mats;
    long i;
    d->display = check_display(r, rbyte(r));
    if (r->failed) return -1;
    d->colouring = check_colouring(r, rbyte(r));
    if (r->failed) return -1;
    flags = rbyte(r);
    if (d->version == 9) {
      rword(r);
      rword(r);
      rbyte(r);
    }
    for (k = 0; k < 4; k++) d->reg[k] = rbyte(r);
    if (r->failed) return -1;
    /* CharPad 2.8's prototype V8 files have 4 header colours, in another order */
    prototype = d->version == 8 && !is_marker(r, r->at + 3) && is_marker(r, r->at + 4);
    base = take(r, prototype ? 4 : 3);
    if (r->failed) return -1;
    if (flags & 1) return fail(r->plan, "%s", TILES_REFUSED);
    size = prototype ? 4 : d->display == CTM_BITMAP_MC ? 3 : d->display == CTM_BITMAP_HIRES ? 2 : 1;
    if (prototype) {
      ram_at = d->display == CTM_BITMAP_MC ? 3 : d->display == CTM_BITMAP_HIRES ? 1 : 3;
      high_at = d->display == CTM_BITMAP_MC ? 1 : 0;
      low_at = d->display == CTM_BITMAP_MC ? 2 : d->display == CTM_BITMAP_HIRES ? 3 : 0;
    } else {
      ram_at = 0;
      high_at = d->display == CTM_BITMAP_MC ? 2 : d->display == CTM_BITMAP_HIRES ? 1 : 0;
      low_at = d->display == CTM_BITMAP_MC ? 1 : 0;
    }
    marker(r);
    d->count = rword(r) + 1;
    d->chars = take(r, (size_t)d->count * 8);
    marker(r);
    mats = take(r, (size_t)d->count);
    if (r->failed) return -1;
    if (!doc_alloc(d)) return 0;
    for (i = 0; i < d->count; i++) {
      d->materials[i] = mats[i] & 15;
      d->ram[i] = base[ram_at] & 15;
      d->high[i] = base[high_at] & 15;
      d->low[i] = base[low_at] & 15;
    }
    if (d->colouring == 2) {
      const uint8_t *data;
      marker(r);
      data = take(r, (size_t)d->count * (size_t)size);
      if (r->failed) return -1;
      for (i = 0; i < d->count; i++) {
        d->ram[i] = data[i * size + ram_at] & 15;
        d->high[i] = data[i * size + high_at] & 15;
        d->low[i] = data[i * size + low_at] & 15;
      }
    }
    marker(r);
    d->w = rword(r);
    d->h = rword(r);
  }
  if (r->failed) return -1;
  d->map = take(r, (size_t)(d->w * d->h) * 2);
  return r->failed ? -1 : 1;
}

static const char *const DISPLAY_LABELS[5] = {"Hires text", "Multicolour text",
                                              "ECM text (extended background colour)", "Hires bitmap",
                                              "Multicolour bitmap"};

static long map_cell(const CtmDoc *d, long i) { return d->map[i * 2] | ((long)d->map[i * 2 + 1] << 8); }

/* convertCtm */
static int convert_ctm(const CtmDoc *d, ImportPlan *p) {
  static const CharsetMode modes[5] = {CS_HIRES, CS_MULTICOLOR, CS_ECM, CS_HIRES, CS_BITMAP};
  long w = d->w, h = d->h, i, highest = 0, capacity;
  int has_map = w > 0 && h > 0, reg[4], k;
  p->mode = modes[d->display];
  fact(p, "%s", DISPLAY_LABELS[d->display]);
  fact(p, "%ld chars, coloured %s", d->count, d->colouring == 2 ? "per char" : "globally");
  if (has_map) fact(p, "Map of %ld" TIMES "%ld chars", w, h);
  capacity = p->mode == CS_BITMAP ? MAX_BITMAP_TILES : CHARSET_SIZE;
  p->chars = d->count < capacity ? d->count : capacity;
  p->map_w = has_map ? w : 0;
  p->map_h = has_map ? h : 0;
  if (w > MAX_MAP_SIZE || h > MAX_MAP_SIZE) {
    fail(p, "The map is %ld" TIMES "%ld; screen maps can be at most %d" TIMES "%d.", w, h, MAX_MAP_SIZE,
         MAX_MAP_SIZE);
    return 1;
  }
  for (i = 0; i < w * h; i++) {
    if (map_cell(d, i) > highest) highest = map_cell(d, i);
  }
  if (highest >= capacity) {
    if (p->mode == CS_BITMAP) {
      fail(p, "The map uses chars up to %ld; a bitmap charset holds %ld (0-%ld).", highest, capacity,
           capacity - 1);
    } else {
      fail(p, "The map uses chars up to %ld; a %s charset holds 256 (0-255).", highest,
           d->display == CTM_BITMAP_HIRES ? "hires" : "text");
    }
    return 1;
  }
  if (d->count > capacity) {
    note(p, "The file has %ld chars and the map uses only the first %ld; chars %ld-%ld are left out.", d->count,
         capacity, capacity, d->count - 1);
  }
  if (p->mode == CS_BITMAP && p->chars > CHARSET_SIZE) {
    note(p, "The charset gets %ld tiles, more than 256: its maps export tile numbers as low and high bytes.",
         p->chars);
  }
  if (!has_map) note(p, "The file has no map, so only the charset comes in.");

  for (k = 0; k < 4; k++) reg[k] = d->reg[k] & 15;
  p->background = reg[0];
  if (d->display == CTM_BITMAP_HIRES) {
    /* the paper (screen RAM low nibble) becomes the one background */
    long limit = d->count < CHARSET_SIZE ? d->count : CHARSET_SIZE, used = 0, others = 0, counts[16] = {0};
    uint8_t seen[CHARSET_SIZE] = {0};
    int best = 0;
    if (w * h == 0) {
      for (i = 0; i < limit; i++) seen[i] = 1;
    } else {
      for (i = 0; i < w * h; i++) {
        if (map_cell(d, i) < limit) seen[map_cell(d, i)] = 1;
      }
    }
    for (i = 0; i < limit; i++) {
      if (seen[i]) {
        counts[d->low[i]]++;
        used++;
      }
    }
    for (k = 1; k < 16; k++) {
      if (counts[k] > counts[best]) best = k;
    }
    p->background = best;
    for (i = 0; i < limit; i++) {
      if (seen[i] && d->low[i] != best) others++;
    }
    note(p,
         "C64-Pad has no hires bitmap mode, so this comes in as hires chars: each char's ink is its colour, and "
         "the paper is the background (%s).",
         c64_color_names[best]);
    if (others > 0) {
      note(p, "%ld char%s a different paper colour; %s on %s instead.", others, others == 1 ? " has" : "s have",
           others == 1 ? "it shows" : "they show", c64_color_names[best]);
    }
    (void)used;
  }
  p->mc1 = reg[1];
  p->mc2 = reg[2];
  p->ecm[0] = reg[1];
  p->ecm[1] = reg[2];
  p->ecm[2] = reg[3];
  p->multicolor_rest = p->mode == CS_MULTICOLOR;

  /* what build needs: the chars that come in, and the map */
  p->data = malloc((size_t)p->chars * 8 + 1);
  p->colors = malloc((size_t)p->chars + 1);
  p->screen_colors = malloc((size_t)p->chars + 1);
  p->attributes = malloc((size_t)p->chars + 1);
  p->cells = malloc((size_t)(w * h) * sizeof(uint16_t) + 2);
  if (!p->data || !p->colors || !p->screen_colors || !p->attributes || !p->cells) return 0;
  memcpy(p->data, d->chars, (size_t)p->chars * 8);
  for (i = 0; i < p->chars; i++) {
    p->colors[i] = d->display == CTM_BITMAP_HIRES ? d->high[i] : d->ram[i];
    p->screen_colors[i] = (uint8_t)((d->high[i] << 4) | d->low[i]);
    p->attributes[i] = d->materials[i];
  }
  for (i = 0; i < w * h; i++) p->cells[i] = (uint16_t)map_cell(d, i);
  return 1;
}

int c64_import_ctm(const uint8_t *bytes, size_t len, ImportPlan *plan) {
  Reader r;
  CtmDoc d;
  int st;
  memset(plan, 0, sizeof *plan);
  memset(&r, 0, sizeof r);
  memset(&d, 0, sizeof d);
  r.b = bytes;
  r.len = len;
  r.plan = plan;
  st = parse_ctm(&r, &d);
  if (st == 1) {
    snprintf(plan->description, sizeof plan->description, "CharPad file version %d", d.version);
    st = convert_ctm(&d, plan);
  }
  doc_free(&d);
  return st;
}

/* ---- Koala (import/koala/koala.ts) */

#define KOALA_CELLS 1000

int c64_import_koala(const uint8_t *bytes, size_t len, ImportPlan *p) {
  const uint8_t *bitmap, *screen, *colours;
  int *heads = NULL, *chain = NULL, *order = NULL, (*tally)[16] = NULL;
  long count = 0, i, recoloured = 0;
  int k, st = 0;
  size_t at;
  memset(p, 0, sizeof *p);
  if (len == 10003) at = 2;
  else if (len == 10001) at = 0;
  else {
    return fail(p,
                "A Koala picture is 10003 bytes; this file is %lu. Packed (compressed) Koala files can't be "
                "imported.",
                (unsigned long)len);
  }
  bitmap = bytes + at;
  screen = bitmap + 8000;
  colours = screen + 1000;
  p->background = bytes[at + 10000] & 15;
  p->mode = CS_BITMAP;
  p->koala = 1;
  p->cells = malloc(KOALA_CELLS * sizeof(uint16_t));
  heads = malloc(1024 * sizeof *heads);
  chain = malloc(KOALA_CELLS * sizeof *chain);
  order = malloc(KOALA_CELLS * sizeof *order);
  if (!p->cells || !heads || !chain || !order) goto out;
  /* each different 8x8 cell becomes a char, in the order they first appear */
  for (k = 0; k < 1024; k++) heads[k] = -1;
  for (i = 0; i < KOALA_CELLS; i++) {
    const uint8_t *cell = bitmap + i * 8;
    unsigned hash = 0;
    int c, code = -1;
    for (k = 0; k < 8; k++) hash = hash * 31 + cell[k];
    hash &= 1023;
    for (c = heads[hash]; c >= 0; c = chain[c]) {
      if (memcmp(bitmap + order[c] * 8, cell, 8) == 0) {
        code = c;
        break;
      }
    }
    if (code < 0) {
      code = (int)count++;
      order[code] = (int)i;
      chain[code] = heads[hash];
      heads[hash] = code;
    }
    p->cells[i] = (uint16_t)code;
  }
  p->chars = count;
  p->map_w = 40;
  p->map_h = 25;
  fact(p, "Multicolour bitmap, 40" TIMES "25 cells");
  fact(p, "%ld different cells", count);
  if (count > CHARSET_SIZE) {
    note(p, "The charset gets %ld tiles, more than 256: its maps export tile numbers as low and high bytes.", count);
  }
  /* each char's colours: the most common per slot (01, 10, 11) over its cells */
  tally = calloc((size_t)count * 3, sizeof *tally);
  p->data = malloc((size_t)count * 8);
  p->colors = malloc((size_t)count);
  p->screen_colors = malloc((size_t)count);
  p->attributes = calloc((size_t)count, 1);
  p->cell_colors = malloc(KOALA_CELLS * 3);
  if (!tally || !p->data || !p->colors || !p->screen_colors || !p->attributes || !p->cell_colors) goto out;
#define SLOT(i, k) ((k) == 0 ? screen[i] >> 4 : (k) == 1 ? screen[i] & 15 : colours[i] & 15)
  for (i = 0; i < KOALA_CELLS; i++) {
    for (k = 0; k < 3; k++) tally[p->cells[i] * 3 + k][SLOT(i, k)]++;
  }
  for (i = 0; i < count; i++) {
    int own[3], c;
    for (k = 0; k < 3; k++) {
      int best = 0;
      for (c = 1; c < 16; c++) {
        if (tally[i * 3 + k][c] > tally[i * 3 + k][best]) best = c;
      }
      own[k] = best;
    }
    memcpy(p->data + i * 8, bitmap + order[i] * 8, 8);
    p->screen_colors[i] = (uint8_t)((own[0] << 4) | own[1]);
    p->colors[i] = (uint8_t)own[2];
  }
  for (i = 0; i < KOALA_CELLS; i++) {
    int differs = 0, code = p->cells[i];
    int own[3];
    own[0] = p->screen_colors[code] >> 4;
    own[1] = p->screen_colors[code] & 15;
    own[2] = p->colors[code];
    for (k = 0; k < 3; k++) {
      int c = SLOT(i, k);
      p->cell_colors[i * 3 + k] = CELL_COLOR_NONE;
      if (c != own[k]) {
        p->cell_colors[i * 3 + k] = (uint8_t)c;
        differs = 1;
      }
    }
    if (differs) recoloured++;
  }
#undef SLOT
  if (recoloured > 0) {
    note(p,
         "%ld cell%s different colours from the other cells with the same pattern; %s as cell colours.",
         recoloured, recoloured == 1 ? " uses" : "s use", recoloured == 1 ? "it keeps them" : "they keep them");
  } else {
    free(p->cell_colors);
    p->cell_colors = NULL;
  }
  st = 1;
out:
  free(heads);
  free(chain);
  free(order);
  free(tally);
  return st;
}

/* ---- building */

static int set(JNode *o, const char *key, JNode *v) { return v && j_set(o, key, v); }

static JNode *bytes_node(const uint8_t *p, size_t n) {
  JNode *b = j_bytes(n);
  if (b && n) memcpy(b->u.bytes.p, p, n);
  return b;
}

int c64_import_build(const ImportPlan *p, JNode *project, const char *charset_name, const char *map_name,
                     int add_map) {
  JNode *charsets = j_get(project, "charsets"), *maps = j_get(project, "maps");
  JNode *init, *cs, *map = NULL, *data, *colors, *screen;
  size_t size = (size_t)(p->chars > CHARSET_SIZE ? p->chars : CHARSET_SIZE), i;
  if (p->error[0] || !charsets || charsets->type != J_ARRAY || !maps || maps->type != J_ARRAY) return -1;
  init = j_object();
  data = j_bytes(size * 8);
  colors = j_bytes(size);
  screen = j_bytes(size);
  if (!init || !data || !colors || !screen) {
    j_free(init), j_free(data), j_free(colors), j_free(screen);
    return 0;
  }
  /* a blank charset's colours (createCharset): light blue, MC 11 and 12 */
  memset(colors->u.bytes.p, 14, size);
  memset(screen->u.bytes.p, (11 << 4) | 12, size);
  memcpy(data->u.bytes.p, p->data, (size_t)p->chars * 8);
  for (i = 0; i < (size_t)p->chars; i++) {
    colors->u.bytes.p[i] = p->colors[i];
    screen->u.bytes.p[i] = p->screen_colors[i];
  }
  if (p->multicolor_rest) {
    for (i = (size_t)p->chars; i < CHARSET_SIZE; i++) colors->u.bytes.p[i] &= 7;
  }
  /* createCharset({ name, mode, data, colors, screenColors, ... }) */
  if (!set(init, "name", j_string(charset_name)) || !set(init, "mode", j_string(c64_charset_mode_name(p->mode))) ||
      !j_set(init, "data", data) || !j_set(init, "colors", colors) || !j_set(init, "screenColors", screen)) {
    j_free(init);
    return 0;
  }
  if (p->koala) {
    if (!set(init, "background", j_int(p->background))) {
      j_free(init);
      return 0;
    }
  } else {
    JNode *attrs = j_bytes(size), *ecm = j_array();
    if (!attrs || !ecm) {
      j_free(attrs), j_free(ecm), j_free(init);
      return 0;
    }
    memcpy(attrs->u.bytes.p, p->attributes, (size_t)p->chars);
    for (i = 0; i < 3; i++) {
      if (!j_push(ecm, j_int(p->ecm[i]))) {
        j_free(attrs), j_free(ecm), j_free(init);
        return 0;
      }
    }
    if (!j_set(init, "attributes", attrs)) {
      j_free(ecm), j_free(init);
      return 0;
    }
    if (!set(init, "background", j_int(p->background)) || !set(init, "multicolor1", j_int(p->mc1)) ||
        !set(init, "multicolor2", j_int(p->mc2)) || !j_set(init, "ecmBackgrounds", ecm)) {
      j_free(init);
      return 0;
    }
  }
  cs = c64_charset_create(init);
  if (!cs) return 0;
  if (add_map && p->map_w > 0 && p->map_h > 0) {
    JNode *cells = j_words((size_t)(p->map_w * p->map_h));
    init = j_object();
    if (!cells || !init) {
      j_free(cells), j_free(init), j_free(cs);
      return 0;
    }
    memcpy(cells->u.words.p, p->cells, (size_t)(p->map_w * p->map_h) * sizeof(uint16_t));
    /* createCharmap({ name, charsetId, width, height, cells, blank: 0 }) */
    if (!set(init, "name", j_string(map_name)) || !set(init, "charsetId", j_clone(j_get(cs, "id"))) ||
        !set(init, "width", j_int(p->map_w)) || !set(init, "height", j_int(p->map_h)) ||
        !j_set(init, "cells", cells) || !set(init, "blank", j_int(0))) {
      j_free(init), j_free(cs);
      return 0;
    }
    if (p->koala &&
        !set(init, "cellColors", p->cell_colors ? bytes_node(p->cell_colors, KOALA_CELLS * 3) : j_null())) {
      j_free(init), j_free(cs);
      return 0;
    }
    map = c64_charmap_create(init);
    if (!map) {
      j_free(cs);
      return 0;
    }
  }
  if (!j_push(charsets, cs)) {
    j_free(map);
    return 0;
  }
  if (map && !j_push(maps, map)) {
    j_free(j_take_at(charsets, charsets->u.arr.n - 1));
    return 0;
  }
  return 1;
}

/* ---- names */

void c64_unique_name(const JNode *project, const char *list, const char *base, char *out, size_t size) {
  const JNode *l = j_get(project, list);
  int n;
  for (n = 1;; n++) {
    size_t i;
    int taken = 0;
    if (n == 1) snprintf(out, size, "%s", base);
    else snprintf(out, size, "%s %d", base, n);
    for (i = 0; l && l->type == J_ARRAY && i < l->u.arr.n; i++) {
      if (j_is_string(j_get(l->u.arr.items[i], "name"), out)) taken = 1;
    }
    if (!taken) return;
  }
}

static int ends_with_ci(const char *s, const char *ext) {
  size_t n = strlen(s), e = strlen(ext), i;
  if (n < e) return 0;
  for (i = 0; i < e; i++) {
    char c = s[n - e + i];
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if (c != ext[i]) return 0;
  }
  return 1;
}

void c64_import_base_name(const char *file, char *out, size_t size) {
  size_t n = strlen(file);
  if (ends_with_ci(file, ".ctm") || ends_with_ci(file, ".kla") || ends_with_ci(file, ".koa")) n -= 4;
  if (n == 0) {
    snprintf(out, size, "Imported");
    return;
  }
  if (n >= size) n = size - 1;
  memcpy(out, file, n);
  out[n] = 0;
}
