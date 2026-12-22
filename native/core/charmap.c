/* Maps: see charmap.h. Ported from src/c64/charmap.ts and project.ts. */
#include "charmap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "charset.h"
#include "model.h"

long c64_map_width(const JNode *map) {
  long v = 0;
  j_as_int(j_get(map, "width"), &v);
  return v;
}

long c64_map_height(const JNode *map) {
  long v = 0;
  j_as_int(j_get(map, "height"), &v);
  return v;
}

uint16_t *c64_map_cells(const JNode *map) {
  const JNode *c = j_get(map, "cells");
  return c && c->type == J_WORDS ? c->u.words.p : NULL;
}

uint8_t *c64_map_cell_colors(const JNode *map) {
  const JNode *c = j_get(map, "cellColors");
  return c && c->type == J_BYTES ? c->u.bytes.p : NULL;
}

int c64_map_blank(const JNode *map) {
  long v = 0;
  j_as_int(j_get(map, "blank"), &v);
  return (int)v;
}

static int in_map(const JNode *map, long x, long y) {
  return x >= 0 && y >= 0 && x < c64_map_width(map) && y < c64_map_height(map);
}

static int code_ok(long code) { return code >= 0 && code <= MAX_CODE; }

long c64_map_cell(const JNode *map, long x, long y) {
  if (!in_map(map, x, y)) return -1;
  return c64_map_cells(map)[y * c64_map_width(map) + x];
}

int c64_map_set_cell(JNode *map, long x, long y, long code) {
  if (!in_map(map, x, y) || !code_ok(code)) return -1;
  c64_map_cells(map)[y * c64_map_width(map) + x] = (uint16_t)code;
  return 1;
}

/* The rectangle clipped to the map, in *x0..*x1, *y0..*y1 (ends exclusive);
   returns whether anything is left. */
static int clip(const JNode *map, long x, long y, long w, long h, long *x0, long *y0, long *x1,
                long *y1) {
  long mw = c64_map_width(map), mh = c64_map_height(map);
  *x0 = x > 0 ? x : 0;
  *y0 = y > 0 ? y : 0;
  *x1 = x + w < mw ? x + w : mw;
  *y1 = y + h < mh ? y + h : mh;
  return *x0 < *x1 && *y0 < *y1;
}

int c64_map_fill_rect(JNode *map, long x, long y, long w, long h, long code) {
  long x0, y0, x1, y1, xx, yy, mw = c64_map_width(map);
  uint16_t *cells = c64_map_cells(map);
  if (!code_ok(code)) return -1;
  if (!clip(map, x, y, w, h, &x0, &y0, &x1, &y1)) return 1;
  for (yy = y0; yy < y1; yy++) {
    for (xx = x0; xx < x1; xx++) cells[yy * mw + xx] = (uint16_t)code;
  }
  return 1;
}

/* A scanline fill: the same 4-connected area as the app's cell stack, with
   far less memory. Out of memory part way leaves part of the area filled
   (still one undo step). */
int c64_map_flood_fill(JNode *map, long x, long y, long code) {
  long mw = c64_map_width(map), mh = c64_map_height(map);
  uint16_t *cells = c64_map_cells(map), target;
  uint32_t *stack = NULL;
  size_t n = 0, cap = 0;
  if (!in_map(map, x, y) || !code_ok(code)) return -1;
  target = cells[y * mw + x];
  if (target == code) return 1;
#define PUSH(px, py)                                                   \
  do {                                                                 \
    if (n == cap) {                                                    \
      size_t c2 = cap ? cap * 2 : 64;                                  \
      uint32_t *g = realloc(stack, c2 * sizeof *stack);                \
      if (!g) {                                                        \
        free(stack);                                                   \
        return 0;                                                      \
      }                                                                \
      stack = g;                                                       \
      cap = c2;                                                        \
    }                                                                  \
    stack[n++] = (uint32_t)(py) * (uint32_t)mw + (uint32_t)(px);        \
  } while (0)
  PUSH(x, y);
  while (n > 0) {
    uint32_t i = stack[--n];
    long cy = (long)(i / (uint32_t)mw), l = (long)(i % (uint32_t)mw), r = l, k, row;
    uint16_t *line = cells + cy * mw;
    if (line[l] != target) continue;
    while (l > 0 && line[l - 1] == target) l--;
    while (r < mw - 1 && line[r + 1] == target) r++;
    for (k = l; k <= r; k++) line[k] = (uint16_t)code;
    for (row = cy - 1; row <= cy + 1; row += 2) {
      uint16_t *other;
      int in_run = 0;
      if (row < 0 || row >= mh) continue;
      other = cells + row * mw;
      for (k = l; k <= r; k++) {
        if (other[k] == target) {
          if (!in_run) PUSH(k, row);
          in_run = 1;
        } else {
          in_run = 0;
        }
      }
    }
  }
#undef PUSH
  free(stack);
  return 1;
}

int c64_map_copy_region(const JNode *map, long x, long y, long w, long h, MapRegion *out) {
  long x0, y0, x1, y1, yy, mw = c64_map_width(map);
  const uint16_t *cells = c64_map_cells(map);
  out->width = out->height = 0;
  out->cells = NULL;
  if (!clip(map, x, y, w, h, &x0, &y0, &x1, &y1)) return 1;
  out->cells = malloc((size_t)(x1 - x0) * (size_t)(y1 - y0) * sizeof(uint16_t));
  if (!out->cells) return 0;
  out->width = x1 - x0;
  out->height = y1 - y0;
  for (yy = y0; yy < y1; yy++) {
    memcpy(out->cells + (yy - y0) * out->width, cells + yy * mw + x0,
           (size_t)out->width * sizeof(uint16_t));
  }
  return 1;
}

void c64_map_region_free(MapRegion *r) {
  free(r->cells);
  r->cells = NULL;
  r->width = r->height = 0;
}

int c64_map_paste_region(JNode *map, const MapRegion *r, long x, long y) {
  long rx, ry, mw = c64_map_width(map), mh = c64_map_height(map);
  uint16_t *cells = c64_map_cells(map);
  for (ry = 0; ry < r->height; ry++) {
    long my = y + ry;
    if (my < 0 || my >= mh) continue;
    for (rx = 0; rx < r->width; rx++) {
      long mx = x + rx;
      if (mx >= 0 && mx < mw) cells[my * mw + mx] = r->cells[ry * r->width + rx];
    }
  }
  return 1;
}

/* ---- sprites placed on the map (src/c64/map-sprites.ts): kept, and moved
   with the cells they're on. */

static JNode *map_sprites(const JNode *map) {
  JNode *l = j_get(map, "sprites");
  return l && l->type == J_ARRAY ? l : NULL;
}

static int sprite_cell(const JNode *s, long *x, long *y) {
  return s->type == J_OBJECT && j_as_int(j_get(s, "x"), x) && j_as_int(j_get(s, "y"), y);
}

/* Rows from..to - 1 move by (dx, dy); then those outside w x h go. Returns 0
   when out of memory. */
static int move_sprites(JNode *map, long from, long to, long dx, long dy, long w, long h) {
  JNode *l = map_sprites(map);
  size_t i = 0;
  if (!l) return 1;
  while (i < l->u.arr.n) {
    JNode *s = l->u.arr.items[i];
    long x, y;
    if (!sprite_cell(s, &x, &y)) {
      i++;
      continue;
    }
    if (y >= from && y < to) {
      x += dx;
      y += dy;
      if (dx && !j_set(s, "x", j_int(x))) return 0;
      if (dy && !j_set(s, "y", j_int(y))) return 0;
    }
    if (x < 0 || y < 0 || x >= w || y >= h) {
      j_free(j_take_at(l, i));
    } else {
      i++;
    }
  }
  if (l->u.arr.n == 0) j_remove(map, "sprites");
  return 1;
}

int c64_map_drop_rows(JNode *map, long y, long count) {
  long w = c64_map_width(map), h = c64_map_height(map), i;
  uint16_t *cells = c64_map_cells(map), blank = (uint16_t)c64_map_blank(map);
  uint8_t *cc = c64_map_cell_colors(map);
  if (count < 1 || y < 0 || y + count > h) return -1;
  /* the dropped rows' sprites go off the map, then the rows above move down */
  if (!move_sprites(map, y, y + count, 0, h, w, h)) return 0;
  if (!move_sprites(map, 0, y, 0, count, w, h)) return 0;
  memmove(cells + count * w, cells, (size_t)(y * w) * sizeof(uint16_t));
  for (i = 0; i < count * w; i++) cells[i] = blank;
  if (cc) {
    memmove(cc + count * w * 3, cc, (size_t)(y * w * 3));
    memset(cc, CELL_COLOR_NONE, (size_t)(count * w * 3));
  }
  return 1;
}

int c64_map_can_insert_rows(const JNode *map, long y, long count) {
  long w = c64_map_width(map), h = c64_map_height(map), blank = c64_map_blank(map), i;
  const uint16_t *cells = c64_map_cells(map);
  const JNode *l = map_sprites(map);
  size_t k;
  if (!cells || count < 1 || y < 1 || count > h || y > h - count) return 0;
  for (i = 0; i < count * w; i++) {
    if (cells[i] != blank) return 0;
  }
  for (k = 0; l && k < l->u.arr.n; k++) {
    long sx, sy;
    if (sprite_cell(l->u.arr.items[k], &sx, &sy) && sy < count) return 0;
  }
  return 1;
}

int c64_map_insert_rows(JNode *map, long y, long count) {
  long w = c64_map_width(map), i;
  uint16_t *cells = c64_map_cells(map), blank = (uint16_t)c64_map_blank(map);
  uint8_t *cc = c64_map_cell_colors(map);
  if (!c64_map_can_insert_rows(map, y, count)) return -1;
  if (!move_sprites(map, 0, y + count, 0, -count, w, c64_map_height(map))) return 0;
  memmove(cells, cells + count * w, (size_t)(y * w) * sizeof(uint16_t));
  for (i = y * w; i < (y + count) * w; i++) cells[i] = blank;
  if (cc) {
    memmove(cc, cc + count * w * 3, (size_t)(y * w * 3));
    memset(cc + y * w * 3, CELL_COLOR_NONE, (size_t)(count * w * 3));
  }
  return 1;
}

int c64_map_resize(JNode *map, long width, long height, long at_x, long at_y, long fill) {
  long ow = c64_map_width(map), oh = c64_map_height(map), sx0, sx1, sy0, sy1, sy;
  const uint16_t *old = c64_map_cells(map);
  const uint8_t *occ = c64_map_cell_colors(map);
  size_t count, i;
  JNode *cells, *cc = NULL, *wn, *hn;
  if (width < 1 || height < 1 || width > MAX_MAP_SIZE || height > MAX_MAP_SIZE) return -1;
  if (!code_ok(fill)) return -1;
  count = (size_t)width * (size_t)height;
  cells = j_words(count);
  wn = j_int(width);
  hn = j_int(height);
  if (!cells || !wn || !hn) {
    j_free(cells);
    j_free(wn);
    j_free(hn);
    return 0;
  }
  for (i = 0; i < count; i++) cells->u.words.p[i] = (uint16_t)fill;
  if (occ) {
    cc = j_bytes(count * 3);
    if (!cc) {
      j_free(cells);
      j_free(wn);
      j_free(hn);
      return 0;
    }
    memset(cc->u.bytes.p, CELL_COLOR_NONE, count * 3);
  }
  sx0 = at_x < 0 ? -at_x : 0;
  sx1 = ow < width - at_x ? ow : width - at_x;
  sy0 = at_y < 0 ? -at_y : 0;
  sy1 = oh < height - at_y ? oh : height - at_y;
  for (sy = sy0; sy < sy1 && sx0 < sx1; sy++) {
    long from = sy * ow, to = (sy + at_y) * width + at_x;
    memcpy(cells->u.words.p + to + sx0, old + from + sx0, (size_t)(sx1 - sx0) * sizeof(uint16_t));
    if (cc) memcpy(cc->u.bytes.p + (to + sx0) * 3, occ + (from + sx0) * 3, (size_t)(sx1 - sx0) * 3);
  }
  if (!move_sprites(map, 0, oh, at_x, at_y, width, height)) {
    j_free(cells);
    j_free(cc);
    j_free(wn);
    j_free(hn);
    return 0;
  }
  /* all the allocations are done: the sets below replace existing keys */
  j_set(map, "width", wn);
  j_set(map, "height", hn);
  j_set(map, "cells", cells);
  if (cc) j_set(map, "cellColors", cc);
  return 1;
}

/* Math.floor(a / 2) */
static long half_down(long a) { return a >= 0 ? a / 2 : -((-a + 1) / 2); }

void c64_map_anchor_offset(int anchor, long from_w, long from_h, long to_w, long to_h, long *x,
                           long *y) {
  int ax = anchor % 3, ay = anchor / 3;
  *x = half_down((to_w - from_w) * ax);
  *y = half_down((to_h - from_h) * ay);
}

int c64_map_set_blank(JNode *map, long code) {
  JNode *v;
  if (!code_ok(code)) return -1;
  if (code == c64_map_blank(map)) return 1;
  v = j_int(code);
  return v ? j_set(map, "blank", v) : 0;
}

int c64_map_cell_color(const JNode *map, long x, long y, int slot) {
  const uint8_t *cc = c64_map_cell_colors(map);
  int c;
  if (!in_map(map, x, y) || slot < 1 || slot > 3) return -1;
  if (!cc) return -1;
  c = cc[(y * c64_map_width(map) + x) * 3 + slot - 1];
  return c == CELL_COLOR_NONE ? -1 : c;
}

int c64_map_set_cell_color(JNode *map, long x, long y, int slot, int color, long w, long h) {
  long x0, y0, x1, y1, xx, yy, mw = c64_map_width(map);
  uint8_t *cc = c64_map_cell_colors(map), value;
  if (color < -1 || color > 15 || slot < 1 || slot > 3) return -1;
  if (color < 0 && !cc) return 1;
  if (!clip(map, x, y, w, h, &x0, &y0, &x1, &y1)) return 1;
  value = color < 0 ? CELL_COLOR_NONE : (uint8_t)color;
  if (!cc) {
    size_t n = (size_t)mw * (size_t)c64_map_height(map) * 3;
    JNode *b = j_bytes(n);
    if (!b) return 0;
    memset(b->u.bytes.p, CELL_COLOR_NONE, n);
    if (!j_set(map, "cellColors", b)) return 0;
    cc = c64_map_cell_colors(map);
  }
  for (yy = y0; yy < y1; yy++) {
    for (xx = x0; xx < x1; xx++) cc[(yy * mw + xx) * 3 + slot - 1] = value;
  }
  return 1;
}

long c64_map_highest_code(const JNode *map) {
  const uint16_t *cells = c64_map_cells(map);
  size_t n = (size_t)c64_map_width(map) * (size_t)c64_map_height(map), i;
  long max = c64_map_blank(map);
  for (i = 0; i < n; i++) {
    if (cells[i] > max) max = cells[i];
  }
  return max;
}

int c64_map_fits_charset(const JNode *map, const JNode *cs) {
  return c64_map_highest_code(map) < (long)c64_code_count(cs);
}

int c64_encode_ecm(int ch, int background) {
  if (ch < 0 || ch > 63 || background < 0 || background > 3) return -1;
  return (background << 6) | ch;
}

int c64_ecm_char(long code) { return (int)(code & 63); }
int c64_ecm_background(long code) { return (int)(code >> 6); }

/* ---- maps in a project */

static JNode *maps_of(const JNode *project) {
  JNode *l = j_get(project, "maps");
  return l && l->type == J_ARRAY ? l : NULL;
}

JNode *c64_map_at(const JNode *project, size_t i) {
  JNode *l = maps_of(project);
  return l && i < l->u.arr.n ? l->u.arr.items[i] : NULL;
}

int c64_add_map(JNode *project, const char *name_utf8, long width, long height, size_t cs) {
  JNode *list = maps_of(project), *charsets = j_get(project, "charsets"), *init, *name, *map;
  char buf[32];
  if (!list || !charsets || charsets->type != J_ARRAY || cs >= charsets->u.arr.n) return -1;
  if (width < 1 || height < 1 || width > MAX_MAP_SIZE || height > MAX_MAP_SIZE) return -1;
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
    /* nextName('Map', maps) */
    size_t n = list->u.arr.n + 1, i;
    int taken;
    do {
      snprintf(buf, sizeof buf, "Map %lu", (unsigned long)n);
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
  if (!init) {
    j_free(name);
    return 0;
  }
  if (!j_set(init, "name", name) || !j_set(init, "width", j_int(width)) ||
      !j_set(init, "height", j_int(height)) ||
      !j_set(init, "charsetId", j_clone(j_get(charsets->u.arr.items[cs], "id")))) {
    j_free(init);
    return 0;
  }
  map = c64_charmap_create(init);
  if (!map) return 0;
  return j_push(list, map);
}

int c64_remove_map(JNode *project, size_t i) {
  JNode *list = maps_of(project);
  if (!list || i >= list->u.arr.n) return -1;
  j_free(j_take_at(list, i));
  return 1;
}
