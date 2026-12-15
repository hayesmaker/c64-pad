/* Tracing paper: see tracing.h. Ported from src/editor/tracing/. */
#include "tracing.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "charmap.h"
#include "model.h"

static long lmin(long a, long b) { return a < b ? a : b; }
static long lmax(long a, long b) { return a > b ? a : b; }
/* Math.round */
static long js_round(double v) { return (long)floor(v + 0.5); }

/* ---- placement */

void c64_trace_defaults(TraceSettings *s) {
  memset(s, 0, sizeof *s);
  s->size = TS_ONE;
  s->custom_percent = 100;
  s->opacity = 50;
  s->visible = 1;
}

TraceCrop c64_trace_clamp_crop(TraceCrop crop, long image_w, long image_h) {
  TraceCrop c;
  c.left = lmin(lmax(0, crop.left), image_w - 1);
  c.right = lmin(lmax(0, crop.right), image_w - 1 - c.left);
  c.top = lmin(lmax(0, crop.top), image_h - 1);
  c.bottom = lmin(lmax(0, crop.bottom), image_h - 1 - c.top);
  return c;
}

void c64_trace_place(long image_w, long image_h, long target_w, long target_h, const TraceSettings *s,
                     TracePlacement *out) {
  TraceCrop crop = c64_trace_clamp_crop(s->crop, image_w, image_h);
  long sw = image_w - crop.left - crop.right, sh = image_h - crop.top - crop.bottom;
  double sx = 1, sy = 1, a, b, ax, ay;
  switch (s->size) {
    case TS_WIDTH: sx = sy = (double)target_w / (double)sw; break;
    case TS_HEIGHT: sx = sy = (double)target_h / (double)sh; break;
    case TS_FIT:
      a = (double)target_w / (double)sw;
      b = (double)target_h / (double)sh;
      sx = sy = a < b ? a : b;
      break;
    case TS_STRETCH:
      sx = (double)target_w / (double)sw;
      sy = (double)target_h / (double)sh;
      break;
    case TS_CUSTOM: sx = sy = (double)lmax(1, s->custom_percent) / 100.0; break;
    case TS_ONE: break;
  }
  ax = (double)(s->anchor % 3) / 2.0;
  ay = (double)(s->anchor / 3) / 2.0;
  out->sx = crop.left;
  out->sy = crop.top;
  out->sw = sw;
  out->sh = sh;
  out->tw = (double)sw * sx;
  out->th = (double)sh * sy;
  out->tx = ((double)target_w - out->tw) * ax + (double)s->nudge_x;
  out->ty = ((double)target_h - out->th) * ay + (double)s->nudge_y;
  out->scale_x = sx;
  out->scale_y = sy;
}

void c64_trace_follow_shift(TraceSettings *s, long image_w, long image_h, long from_w, long from_h, long to_w,
                            long to_h, long dx, long dy) {
  TracePlacement before, after;
  c64_trace_place(image_w, image_h, from_w, from_h, s, &before);
  c64_trace_place(image_w, image_h, to_w, to_h, s, &after);
  s->nudge_x = js_round((double)s->nudge_x + before.tx + (double)dx - after.tx);
  s->nudge_y = js_round((double)s->nudge_y + before.ty + (double)dy - after.ty);
}

void c64_trace_size_check(long image_w, long image_h, long target_w, long target_h, TraceCrop crop, long *w,
                          long *h, long *wider, long *taller) {
  TraceCrop c = c64_trace_clamp_crop(crop, image_w, image_h);
  *w = image_w - c.left - c.right;
  *h = image_h - c.top - c.bottom;
  *wider = *w - target_w;
  *taller = *h - target_h;
}

void c64_trace_shift_to_cell(TracePlacement *p, long x, long y) {
  p->tx -= (double)(x * 8);
  p->ty -= (double)(y * 8);
}

long c64_trace_sample(double u, double t_origin, double t_size, double scale, long s_origin, long s_size) {
  long k;
  u -= t_origin;
  if (u < 0 || u >= t_size) return -1;
  k = (long)floor(u / scale);
  if (k >= s_size) k = s_size - 1;
  return s_origin + k;
}

void c64_trace_axis(double t_origin, double t_size, double scale, long s_origin, long s_size, long first,
                    double px, long n, long *out) {
  long i;
  for (i = 0; i < n; i++)
    out[i] = c64_trace_sample((double)first + ((double)i + 0.5) / px, t_origin, t_size, scale, s_origin, s_size);
}

/* ---- grey and dither */

int c64_trace_grey(uint32_t rgb) {
  long r = (long)((rgb >> 16) & 255), g = (long)((rgb >> 8) & 255), b = (long)(rgb & 255);
  return (int)((299 * r + 587 * g + 114 * b + 500) / 1000);
}

int c64_trace_level(int g, int levels) {
  int l = g * levels / 256;
  return l < 0 ? 0 : l >= levels ? levels - 1 : l;
}

int c64_trace_dither(long x, long y, int opacity) {
  static const unsigned char bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  int on = (opacity * 16 + 50) / 100;
  return bayer[y & 3][x & 3] < on;
}

/* ---- char tracing */

void c64_char_trace_defaults(CharTracePrefs *p) {
  memset(p, 0, sizeof *p);
  p->opacity = 50;
  p->visible = 1;
}

void c64_char_trace_free(CharTracePrefs *p) {
  free(p->pins);
  p->pins = NULL;
  p->n_pins = 0;
}

static size_t pin_index(const CharTracePrefs *p, long ch, int *found) {
  size_t i;
  for (i = 0; i < p->n_pins && p->pins[i].ch < ch; i++) {
  }
  *found = i < p->n_pins && p->pins[i].ch == ch;
  return i;
}

const CharPin *c64_char_pin(const CharTracePrefs *p, long ch) {
  int found;
  size_t i = pin_index(p, ch, &found);
  return found ? &p->pins[i] : NULL;
}

static void copy_id(char *out, const char *id) {
  strncpy(out, id, TRACE_MAP_ID - 1);
  out[TRACE_MAP_ID - 1] = 0;
}

int c64_char_set_pin(CharTracePrefs *p, long ch, const char *map_id, long x, long y) {
  int found;
  size_t i = pin_index(p, ch, &found);
  if (!map_id) {
    if (found) {
      memmove(&p->pins[i], &p->pins[i + 1], (p->n_pins - i - 1) * sizeof *p->pins);
      p->n_pins--;
    }
    return 1;
  }
  if (!found) {
    CharPin *grown = realloc(p->pins, (p->n_pins + 1) * sizeof *p->pins);
    if (!grown) return 0;
    p->pins = grown;
    memmove(&p->pins[i + 1], &p->pins[i], (p->n_pins - i) * sizeof *p->pins);
    p->n_pins++;
  }
  p->pins[i].ch = ch;
  copy_id(p->pins[i].map_id, map_id);
  p->pins[i].x = x;
  p->pins[i].y = y;
  return 1;
}

long c64_char_of_code(long code, int ecm) { return ecm ? code & 63 : code; }

static const char *map_id(const JNode *map) {
  const char *id = c64_text(map, "id", NULL);
  return id ? id : "";
}

static int same_id(const JNode *map, const char *id) { return strncmp(map_id(map), id, TRACE_MAP_ID - 1) == 0; }

size_t c64_char_trace_sources(JNode *const *maps, size_t n_maps, long ch, int ecm, const CharPin *pin,
                              CharTraceSpot *out) {
  size_t n = 0, m, found = 0;
  int pin_ok = 0;
  if (pin) {
    for (m = 0; m < n_maps; m++) {
      if (same_id(maps[m], pin->map_id)) {
        pin_ok = pin->x < c64_map_width(maps[m]) && pin->y < c64_map_height(maps[m]);
        break;
      }
    }
  }
  if (pin_ok) {
    copy_id(out[0].map_id, pin->map_id);
    out[0].x = pin->x;
    out[0].y = pin->y;
    out[0].pinned = 1;
    n = 1;
  }
  for (m = 0; m < n_maps && found < MAX_TRACE_SPOTS; m++) {
    const uint16_t *cells = c64_map_cells(maps[m]);
    long w = c64_map_width(maps[m]), h = c64_map_height(maps[m]), i, blank = c64_map_blank(maps[m]);
    int is_pin_map = pin_ok && same_id(maps[m], pin->map_id);
    if (!cells) continue;
    for (i = 0; i < w * h && found < MAX_TRACE_SPOTS; i++) {
      long code = cells[i], x = i % w, y = i / w;
      if (code == blank || c64_char_of_code(code, ecm) != ch) continue;
      found++;
      if (is_pin_map && x == pin->x && y == pin->y) continue;
      copy_id(out[n].map_id, map_id(maps[m]));
      out[n].x = x;
      out[n].y = y;
      out[n].pinned = 0;
      n++;
    }
  }
  return n;
}

void c64_char_shift_pins(CharTracePrefs *p, const char *id, long dx, long dy, long width, long height) {
  size_t i, o = 0;
  for (i = 0; i < p->n_pins; i++) {
    CharPin pin = p->pins[i];
    if (strncmp(pin.map_id, id, TRACE_MAP_ID - 1) == 0) {
      pin.x += dx;
      pin.y += dy;
      if (pin.x < 0 || pin.y < 0 || pin.x >= width || pin.y >= height) continue;
    }
    p->pins[o++] = pin;
  }
  p->n_pins = o;
}

void c64_char_drop_pin_rows(CharTracePrefs *p, const char *id, long y, long count, int undo) {
  size_t i, o = 0;
  for (i = 0; i < p->n_pins; i++) {
    CharPin pin = p->pins[i];
    if (strncmp(pin.map_id, id, TRACE_MAP_ID - 1) == 0) {
      long sy = pin.y;
      if (!undo) {
        if (sy < y) sy += count;
        else if (sy < y + count) continue;
      } else {
        if (sy < count) continue;
        if (sy < y + count) sy -= count;
      }
      pin.y = sy;
    }
    p->pins[o++] = pin;
  }
  p->n_pins = o;
}

int c64_char_pin_brush(CharTracePrefs *p, const JNode *map, long bw, long bh, const uint16_t *cells, long x,
                       long y, int ecm, long *pinned, size_t *n) {
  long bx, by, w = c64_map_width(map), h = c64_map_height(map), blank = c64_map_blank(map);
  *n = 0;
  for (by = 0; by < bh; by++) {
    for (bx = 0; bx < bw; bx++) {
      long mx = x + bx, my = y + by, code = cells[by * bw + bx], ch;
      size_t k;
      if (mx >= w || my >= h) continue;
      if (code == blank) continue;
      ch = c64_char_of_code(code, ecm);
      if (!c64_char_set_pin(p, ch, map_id(map), mx, my)) return 0;
      for (k = 0; k < *n && pinned[k] != ch; k++) {
      }
      if (k == *n) pinned[(*n)++] = ch;
    }
  }
  return 1;
}

/* ---- the sidecar */

static const char *const size_names[] = {"one", "width", "height", "fit", "stretch", "custom"};

JNode *c64_trace_doc_new(void) {
  JNode *doc = j_object();
  if (!doc) return NULL;
  if (!j_set(doc, "version", j_int(1)) || !j_set(doc, "assets", j_object()) || !j_set(doc, "chars", j_object())) {
    j_free(doc);
    return NULL;
  }
  return doc;
}

static long int_or(const JNode *obj, const char *key, long fallback) {
  long v;
  return j_as_int(j_get(obj, key), &v) ? v : fallback;
}

static long int_in(const JNode *obj, const char *key, long lo, long hi, long fallback) {
  long v = int_or(obj, key, fallback);
  return v < lo || v > hi ? fallback : v;
}

static int layer_under(const JNode *obj) { return j_is_string(j_get(obj, "layer"), "under"); }

static int visible_of(const JNode *obj) {
  const JNode *v = j_get(obj, "visible");
  return !(v && v->type == J_FALSE);
}

/* An object to fill (made if missing), or NULL. */
static JNode *child(JNode *obj, const char *key) {
  JNode *c = j_get(obj, key);
  if (c && c->type == J_OBJECT) return c;
  if (!j_set(obj, key, j_object())) return NULL;
  return j_get(obj, key);
}

int c64_trace_entry_get(const JNode *doc, const char *id, TraceEntry *out) {
  const JNode *e = j_get(j_get(doc, "assets"), id), *crop, *nudge;
  const char *image;
  int i;
  memset(out, 0, sizeof *out);
  c64_trace_defaults(&out->settings);
  if (!e || e->type != J_OBJECT) return 0;
  image = c64_text(e, "image", NULL);
  if (!image || !image[0]) return 0;
  out->image = malloc(strlen(image) + 1);
  if (!out->image) return 0;
  strcpy(out->image, image);
  crop = j_get(e, "crop");
  out->settings.crop.top = int_in(crop, "top", 0, 1L << 20, 0);
  out->settings.crop.bottom = int_in(crop, "bottom", 0, 1L << 20, 0);
  out->settings.crop.left = int_in(crop, "left", 0, 1L << 20, 0);
  out->settings.crop.right = int_in(crop, "right", 0, 1L << 20, 0);
  for (i = 0; i < 6; i++) {
    if (j_is_string(j_get(e, "size"), size_names[i])) out->settings.size = (TraceSize)i;
  }
  out->settings.custom_percent = int_in(e, "customPercent", 1, 10000, 100);
  out->settings.anchor = (int)int_in(e, "anchor", 0, 8, 0);
  nudge = j_get(e, "nudge");
  out->settings.nudge_x = int_in(nudge, "x", -(1L << 20), 1L << 20, 0);
  out->settings.nudge_y = int_in(nudge, "y", -(1L << 20), 1L << 20, 0);
  out->settings.opacity = (int)int_in(e, "opacity", 10, 100, 50);
  out->settings.under = layer_under(e);
  out->settings.visible = visible_of(e);
  return 1;
}

void c64_trace_entry_free(TraceEntry *e) {
  free(e->image);
  e->image = NULL;
}

static int set_int(JNode *obj, const char *key, long v) { return j_set(obj, key, j_int(v)); }

int c64_trace_entry_put(JNode *doc, const char *id, const TraceEntry *e) {
  JNode *assets = child(doc, "assets"), *o, *crop, *nudge;
  const TraceSettings *s = &e->settings;
  if (!assets) return 0;
  if (!e->image) {
    j_remove(assets, id);
    return 1;
  }
  o = j_object();
  if (!o) return 0;
  /* each j_set owns its value from here, freeing it when it fails */
  if (!j_set(o, "image", j_string(e->image)) || !j_set(o, "crop", j_object()) ||
      !j_set(o, "size", j_string(size_names[s->size])) || !set_int(o, "customPercent", s->custom_percent) ||
      !set_int(o, "anchor", s->anchor) || !j_set(o, "nudge", j_object()) || !set_int(o, "opacity", s->opacity) ||
      !j_set(o, "layer", j_string(s->under ? "under" : "over")) || !j_set(o, "visible", j_bool(s->visible))) {
    j_free(o);
    return 0;
  }
  crop = j_get(o, "crop");
  nudge = j_get(o, "nudge");
  if (!set_int(crop, "top", s->crop.top) || !set_int(crop, "bottom", s->crop.bottom) ||
      !set_int(crop, "left", s->crop.left) || !set_int(crop, "right", s->crop.right) ||
      !set_int(nudge, "x", s->nudge_x) || !set_int(nudge, "y", s->nudge_y)) {
    j_free(o);
    return 0;
  }
  return j_set(assets, id, o);
}

int c64_char_trace_get(const JNode *doc, const char *id, CharTracePrefs *out) {
  const JNode *c = j_get(j_get(doc, "chars"), id), *pins;
  size_t i;
  c64_char_trace_defaults(out);
  if (!c || c->type != J_OBJECT) return 1;
  out->opacity = (int)int_in(c, "opacity", 10, 100, 50);
  out->under = layer_under(c);
  out->visible = visible_of(c);
  pins = j_get(c, "pins");
  if (!pins || pins->type != J_OBJECT) return 1;
  for (i = 0; i < pins->u.obj.n; i++) {
    const JNode *v = pins->u.obj.vals[i];
    char *end;
    long ch = strtol(pins->u.obj.keys[i].s, &end, 10), x, y;
    if (*end || ch < 0 || ch >= 1024 || !v || v->type != J_ARRAY || v->u.arr.n != 3) continue;
    if (v->u.arr.items[0]->type != J_STRING || !j_as_int(v->u.arr.items[1], &x) ||
        !j_as_int(v->u.arr.items[2], &y) || x < 0 || y < 0)
      continue;
    if (!c64_char_set_pin(out, ch, v->u.arr.items[0]->u.text.s, x, y)) {
      c64_char_trace_free(out);
      return 0;
    }
  }
  return 1;
}

int c64_char_trace_put(JNode *doc, const char *id, const CharTracePrefs *p) {
  JNode *chars = child(doc, "chars"), *o, *pins;
  size_t i;
  if (!chars) return 0;
  o = j_object();
  pins = j_object();
  if (!o || !pins) {
    j_free(o);
    j_free(pins);
    return 0;
  }
  for (i = 0; i < p->n_pins; i++) {
    char key[16];
    JNode *a = j_array();
    int ok = a != NULL;
    sprintf(key, "%ld", p->pins[i].ch);
    ok = ok && j_push(a, j_string(p->pins[i].map_id)) && j_push(a, j_int(p->pins[i].x)) &&
         j_push(a, j_int(p->pins[i].y));
    if (!ok) j_free(a);
    if (!ok || !j_set(pins, key, a)) { /* j_set frees a when it fails */
      j_free(o);
      j_free(pins);
      return 0;
    }
  }
  if (!j_set(o, "pins", pins) || !set_int(o, "opacity", p->opacity) ||
      !j_set(o, "layer", j_string(p->under ? "under" : "over")) || !j_set(o, "visible", j_bool(p->visible))) {
    j_free(o);
    return 0;
  }
  return j_set(chars, id, o);
}

/* Each charset's prefs, changed by fn and written back. */
static int change_all(JNode *doc, void (*fn)(CharTracePrefs *, const long *), const long *args) {
  JNode *chars = j_get(doc, "chars");
  size_t i;
  if (!chars || chars->type != J_OBJECT) return 1;
  for (i = 0; i < chars->u.obj.n; i++) {
    CharTracePrefs p;
    char id[TRACE_MAP_ID];
    copy_id(id, chars->u.obj.keys[i].s);
    if (!c64_char_trace_get(doc, id, &p)) return 0;
    fn(&p, args);
    if (!c64_char_trace_put(doc, id, &p)) {
      c64_char_trace_free(&p);
      return 0;
    }
    c64_char_trace_free(&p);
  }
  return 1;
}

static const char *all_map_id;

static void shift_fn(CharTracePrefs *p, const long *a) { c64_char_shift_pins(p, all_map_id, a[0], a[1], a[2], a[3]); }

static void drop_fn(CharTracePrefs *p, const long *a) { c64_char_drop_pin_rows(p, all_map_id, a[0], a[1], (int)a[2]); }

int c64_char_trace_shift_all(JNode *doc, const char *id, long dx, long dy, long width, long height) {
  long a[4];
  a[0] = dx;
  a[1] = dy;
  a[2] = width;
  a[3] = height;
  all_map_id = id;
  return change_all(doc, shift_fn, a);
}

int c64_char_trace_drop_rows_all(JNode *doc, const char *id, long y, long count, int undo) {
  long a[3];
  a[0] = y;
  a[1] = count;
  a[2] = undo;
  all_map_id = id;
  return change_all(doc, drop_fn, a);
}
