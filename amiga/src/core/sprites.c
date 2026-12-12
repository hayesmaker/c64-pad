/* Sprite sets, sprites and animations (see sprites.h). */
#include "sprites.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bitmap.h"
#include "model.h"

/* ---- helpers */

/* s.id === id for the ids the app compares (strings, normally). */
static int same_id(const JNode *a, const JNode *b) {
  if (!a || !b || a->type == J_OBJECT || a->type == J_ARRAY || a->type == J_BYTES ||
      a->type == J_WORDS) {
    return 0;
  }
  return j_equal(a, b);
}

static int is_null(const JNode *n) { return n && n->type == J_NULL; }

/* `${value}${suffix}` (a template literal). */
static JNode *suffixed(const JNode *value, const char *suffix) {
  size_t len, slen = strlen(suffix);
  char *s = j_js_string(value, &len), *t;
  JNode *n;
  if (!s) return NULL;
  t = malloc(len + slen + 1);
  if (!t) {
    free(s);
    return NULL;
  }
  memcpy(t, s, len);
  memcpy(t + len, suffix, slen + 1);
  n = j_string_len(t, len + slen);
  free(s);
  free(t);
  return n;
}

static JNode *new_id(void) {
  char id[37];
  c64_new_id(id);
  return j_string(id);
}

/* Replaces obj[key] only when the new value differs (j_set frees it if not). */
static int set_value(JNode *obj, const char *key, JNode *val) {
  if (!val) return 0;
  if (j_equal(j_get(obj, key), val)) {
    j_free(val);
    return 1;
  }
  return j_set(obj, key, val);
}

/* ---- reading */

JNode *c64_sprites(const JNode *set) {
  JNode *s = j_get(set, "sprites");
  return s && s->type == J_ARRAY ? s : NULL;
}

size_t c64_sprite_count(const JNode *set) {
  JNode *s = c64_sprites(set);
  return s ? s->u.arr.n : 0;
}

JNode *c64_sprite_at(const JNode *set, size_t i) {
  JNode *s = c64_sprites(set);
  return s && i < s->u.arr.n ? s->u.arr.items[i] : NULL;
}

long c64_sprite_index(const JNode *set, const JNode *id) {
  size_t i, n = c64_sprite_count(set);
  for (i = 0; i < n; i++) {
    if (same_id(j_get(c64_sprite_at(set, i), "id"), id)) return (long)i;
  }
  return -1;
}

int c64_sprite_mc(const JNode *sprite) { return !j_is_string(j_get(sprite, "mode"), "hires"); }

uint8_t *c64_sprite_data(const JNode *sprite) {
  JNode *d = j_get(sprite, "data");
  return d && d->type == J_BYTES && d->u.bytes.n == 63 ? d->u.bytes.p : NULL;
}

long c64_int(const JNode *obj, const char *key, long fallback) {
  long v;
  return j_as_int(j_get(obj, key), &v) ? v : fallback;
}

int c64_flag(const JNode *obj, const char *key) {
  const JNode *n = j_get(obj, key);
  if (!n || n->type == J_NULL || n->type == J_FALSE) return 0;
  if (n->type == J_NUMBER) return strcmp(n->u.text.s, "0") != 0 && strcmp(n->u.text.s, "NaN") != 0;
  if (n->type == J_STRING) return n->u.text.len != 0;
  return 1;
}

long c64_overlay_of(const JNode *set, size_t i) {
  const JNode *s = c64_sprite_at(set, i);
  const JNode *ov = j_get(s, "overlayId");
  if (!s || !ov || is_null(ov)) return -1;
  return c64_sprite_index(set, ov);
}

long c64_overlay_base(const JNode *set, size_t i) {
  const JNode *id = j_get(c64_sprite_at(set, i), "id");
  size_t k, n = c64_sprite_count(set);
  for (k = 0; k < n; k++) {
    if (same_id(j_get(c64_sprite_at(set, k), "overlayId"), id)) return (long)k;
  }
  return -1;
}

int c64_is_frame_sprite(const JNode *set, size_t i) { return c64_overlay_base(set, i) < 0; }

static void render_layer(const JNode *set, const JNode *layer, int8_t *out) {
  const uint8_t *data = c64_sprite_data(layer);
  int mc = c64_sprite_mc(layer), colors[4], x, y, w = mc ? 12 : 24;
  if (!data) return;
  colors[0] = -1;
  if (j_is_string(j_get(layer, "mode"), "multicolor")) {
    colors[1] = (int)c64_int(set, "multicolor1", 0);
    colors[2] = (int)c64_int(layer, "color", 0);
    colors[3] = (int)c64_int(set, "multicolor2", 0);
  } else {
    colors[1] = colors[2] = colors[3] = (int)c64_int(layer, "color", 0);
  }
  for (y = 0; y < SPRITE_HEIGHT; y++) {
    for (x = 0; x < SPRITE_WIDTH; x++) {
      int v = bm_get(data, SPRITE_SHAPE, mc, mc ? x >> 1 : x, y);
      if (colors[v] >= 0) out[y * SPRITE_WIDTH + x] = (int8_t)colors[v];
    }
  }
  (void)w;
}

void c64_render_sprite(const JNode *set, const JNode *sprite, int with_overlay,
                       int8_t out[SPRITE_WIDTH * SPRITE_HEIGHT]) {
  memset(out, -1, SPRITE_WIDTH * SPRITE_HEIGHT);
  render_layer(set, sprite, out);
  if (with_overlay) {
    const JNode *ov = j_get(sprite, "overlayId");
    long k = ov && !is_null(ov) ? c64_sprite_index(set, ov) : -1;
    if (k >= 0) render_layer(set, c64_sprite_at(set, (size_t)k), out);
  }
}

/* ---- one sprite */

int c64_sprite_set_mode(JNode *sprite, int mc) {
  return set_value(sprite, "mode", j_string(mc ? "multicolor" : "hires"));
}

int c64_sprite_set_color(JNode *sprite, int color) {
  if (color < 0 || color > 15) return -1;
  return set_value(sprite, "color", j_int(color));
}

int c64_sprite_toggle(JNode *sprite, const char *key) {
  return j_set(sprite, key, j_bool(!c64_flag(sprite, key)));
}

int c64_sprite_paste(JNode *sprite, const uint8_t data[63], const JNode *mode) {
  JNode *d = j_bytes(63), *m = j_clone(mode);
  if (!d || !m) {
    j_free(d);
    j_free(m);
    return 0;
  }
  memcpy(d->u.bytes.p, data, 63);
  if (!j_set(sprite, "data", d)) {
    j_free(m);
    return 0;
  }
  return j_set(sprite, "mode", m);
}

int c64_set_text(JNode *obj, const char *key, const char *utf8) {
  return set_value(obj, key, j_string(utf8));
}

int c64_sprite_set_multicolor(JNode *set, int which, int color) {
  if (color < 0 || color > 15) return -1;
  return set_value(set, which == 1 ? "multicolor1" : "multicolor2", j_int(color));
}

/* ---- the set's sprites */

/* createSprite({ name: `Sprite ${n}`, mode }) */
static JNode *blank_sprite(size_t n, const JNode *mode) {
  JNode *init = j_object();
  char name[24];
  snprintf(name, sizeof name, "Sprite %lu", (unsigned long)n);
  if (!init || !j_set(init, "name", j_string(name)) ||
      (mode && !j_set(init, "mode", j_clone(mode)))) {
    j_free(init);
    return NULL;
  }
  return c64_sprite_create(init);
}

int c64_add_sprite(JNode *set, const JNode *mode) {
  JNode *sprites = c64_sprites(set);
  JNode *s;
  if (!sprites) return -1;
  s = blank_sprite(sprites->u.arr.n, mode);
  return s && j_push(sprites, s) ? 1 : 0;
}

/* { ...s, id: newId(), name: `${s.name} copy`, data: slice, overlayId } */
static JNode *copy_of(const JNode *s, const JNode *overlay_id) {
  JNode *c = j_clone(s);
  if (!c || !j_set(c, "id", new_id()) ||
      !j_set(c, "name", suffixed(j_get(s, "name"), " copy")) ||
      !j_set(c, "overlayId", overlay_id ? j_clone(overlay_id) : j_null())) {
    j_free(c);
    return NULL;
  }
  if (!j_get(c, "data")) { /* `data: s.data.slice()` adds the key if missing */
    j_free(c);
    return NULL;
  }
  return c;
}

int c64_duplicate_sprite(JNode *set, size_t i) {
  JNode *sprites = c64_sprites(set), *original = c64_sprite_at(set, i);
  JNode *base = NULL, *overlay = NULL;
  long k;
  if (!original) return -1;
  if (c64_flag(original, "overlayId")) {
    base = original;
  } else {
    k = c64_overlay_base(set, i);
    if (k >= 0) base = c64_sprite_at(set, (size_t)k);
  }
  if (base && c64_flag(base, "overlayId")) {
    k = c64_sprite_index(set, j_get(base, "overlayId"));
    if (k >= 0) overlay = c64_sprite_at(set, (size_t)k);
  }
  if (!base || !overlay) {
    JNode *c = copy_of(original, NULL);
    return c && j_insert(sprites, i + 1, c) ? 1 : 0;
  }
  {
    JNode *overlay_copy = copy_of(overlay, NULL), *base_copy;
    long bi = c64_sprite_index(set, j_get(base, "id"));
    long oi = c64_sprite_index(set, j_get(overlay, "id"));
    size_t after = (size_t)((bi > oi ? bi : oi) + 1);
    if (!overlay_copy) return 0;
    base_copy = copy_of(base, j_get(overlay_copy, "id"));
    if (!base_copy) {
      j_free(overlay_copy);
      return 0;
    }
    if (!j_insert(sprites, after, base_copy)) {
      j_free(overlay_copy);
      return 0;
    }
    if (!j_insert(sprites, after + 1, overlay_copy)) {
      j_free(j_take_at(sprites, after));
      return 0;
    }
    return 1;
  }
}

/* frames.filter((f) => f !== id) as a new array, or NULL when out of memory. */
static JNode *frames_without(const JNode *frames, const JNode *id) {
  JNode *out = j_array();
  size_t i;
  for (i = 0; out && i < frames->u.arr.n; i++) {
    if (!same_id(frames->u.arr.items[i], id) &&
        !j_push(out, j_clone(frames->u.arr.items[i]))) {
      j_free(out);
      return NULL;
    }
  }
  return out;
}

static int frames_include(const JNode *frames, const JNode *id) {
  size_t i;
  if (!frames || frames->type != J_ARRAY) return 0;
  for (i = 0; i < frames->u.arr.n; i++) {
    if (same_id(frames->u.arr.items[i], id)) return 1;
  }
  return 0;
}

int c64_remove_sprite(JNode *set, size_t i) {
  JNode *sprites = c64_sprites(set), *anims = c64_animations(set);
  JNode *id, *work;
  size_t k;
  if (!sprites || i >= sprites->u.arr.n || sprites->u.arr.n <= 1) return -1;
  /* Work on a copy so running out of memory changes nothing. */
  work = j_clone(set);
  if (!work) return 0;
  sprites = c64_sprites(work);
  anims = c64_animations(work);
  id = j_clone(j_get(sprites->u.arr.items[i], "id"));
  if (!id) goto oom;
  for (k = sprites->u.arr.n; k-- > 0;) {
    if (same_id(j_get(sprites->u.arr.items[k], "id"), id)) {
      j_free(j_take_at(sprites, k));
    }
  }
  for (k = 0; k < sprites->u.arr.n; k++) {
    JNode *s = sprites->u.arr.items[k];
    if (same_id(j_get(s, "overlayId"), id) && !j_set(s, "overlayId", j_null())) goto oom;
  }
  for (k = 0; anims && k < anims->u.arr.n; k++) {
    JNode *a = anims->u.arr.items[k], *frames = j_get(a, "frames");
    if (frames_include(frames, id) && !j_set(a, "frames", frames_without(frames, id))) {
      goto oom;
    }
  }
  j_free(id);
  /* swap the edited copy in */
  for (k = 0; k < set->u.obj.n; k++) {
    JNode *t = set->u.obj.vals[k];
    set->u.obj.vals[k] = work->u.obj.vals[k];
    work->u.obj.vals[k] = t;
  }
  j_free(work);
  return 1;
oom:
  j_free(id);
  j_free(work);
  return 0;
}

int c64_move_sprite(JNode *set, size_t from, size_t to) {
  JNode *sprites = c64_sprites(set), *moved;
  if (!sprites || from >= sprites->u.arr.n || to >= sprites->u.arr.n) return -1;
  moved = j_take_at(sprites, from);
  return j_insert(sprites, to, moved); /* cannot fail: the array has room */
}

int c64_set_overlay(JNode *set, size_t base, long overlay) {
  JNode *b = c64_sprite_at(set, base), *o;
  if (!b) return -1;
  if (overlay >= 0) {
    o = c64_sprite_at(set, (size_t)overlay);
    if (!o || (size_t)overlay == base) return -1;
    if (!is_null(j_get(o, "overlayId"))) return -1; /* no chains */
    if (c64_overlay_base(set, base) >= 0) return -1;
    return j_set(b, "overlayId", j_clone(j_get(o, "id")));
  }
  return j_set(b, "overlayId", j_null());
}

int c64_add_overlay(JNode *set, size_t base, size_t *made) {
  JNode *sprites = c64_sprites(set), *b = c64_sprite_at(set, base), *init, *ov;
  if (!b || !is_null(j_get(b, "overlayId")) || c64_overlay_base(set, base) >= 0) return -1;
  init = j_object();
  if (!init || !j_set(init, "name", suffixed(j_get(b, "name"), " overlay")) ||
      !j_set(init, "mode", j_string("hires")) || !j_set(init, "color", j_int(0))) {
    j_free(init);
    return 0;
  }
  ov = c64_sprite_create(init);
  if (!ov) return 0;
  if (!j_insert(sprites, base + 1, ov)) return 0;
  if (!j_set(b, "overlayId", j_clone(j_get(ov, "id")))) {
    j_free(j_take_at(sprites, base + 1));
    return 0;
  }
  if (made) *made = base + 1;
  return 1;
}

/* ---- animations */

JNode *c64_animations(const JNode *set) {
  JNode *a = j_get(set, "animations");
  return a && a->type == J_ARRAY ? a : NULL;
}

static JNode *animation_at(const JNode *set, size_t a) {
  JNode *anims = c64_animations(set);
  return anims && a < anims->u.arr.n ? anims->u.arr.items[a] : NULL;
}

int c64_add_animation(JNode *set) {
  JNode *anims = c64_animations(set), *anim, *frames;
  char name[32];
  size_t i, n = c64_sprite_count(set);
  if (!anims) return -1;
  /* the editor makes the id first; addAnimation's default id goes unused */
  anim = j_object();
  frames = j_array();
  snprintf(name, sizeof name, "Animation %lu", (unsigned long)anims->u.arr.n + 1);
  for (i = 0; frames && i < n && frames->u.arr.n < 2; i++) {
    if (c64_is_frame_sprite(set, i) &&
        !j_push(frames, j_clone(j_get(c64_sprite_at(set, i), "id")))) {
      j_free(frames);
      frames = NULL;
    }
  }
  if (!anim || !frames || !j_set(anim, "id", new_id()) ||
      !j_set(anim, "name", j_string(name))) {
    j_free(anim);
    j_free(frames);
    return 0;
  }
  if (!j_set(anim, "frames", frames) || !j_set(anim, "speed", j_int(8)) ||
      !j_set(anim, "mode", j_string("loop")) || !j_push(anims, anim)) {
    return 0;
  }
  return 1;
}

int c64_animation_set_speed(JNode *set, size_t a, long speed) {
  JNode *anim = animation_at(set, a);
  if (!anim || speed < 1 || speed > 255) return -1;
  return set_value(anim, "speed", j_int(speed));
}

int c64_animation_set_loop(JNode *set, size_t a, int loop) {
  JNode *anim = animation_at(set, a);
  if (!anim) return -1;
  return set_value(anim, "mode", j_string(loop ? "loop" : "pingpong"));
}

int c64_animation_set_frames(JNode *set, size_t a, const size_t *frames, size_t n) {
  JNode *anim = animation_at(set, a), *list;
  size_t i, count = c64_sprite_count(set);
  if (!anim) return -1;
  list = j_array();
  for (i = 0; list && i < n; i++) {
    if (frames[i] >= count) {
      j_free(list);
      return -1;
    }
    if (!j_push(list, j_clone(j_get(c64_sprite_at(set, frames[i]), "id")))) {
      j_free(list);
      list = NULL;
    }
  }
  return set_value(anim, "frames", list);
}

int c64_remove_animation(JNode *set, size_t a) {
  JNode *anims = c64_animations(set);
  if (!anims || a >= anims->u.arr.n) return -1;
  j_free(j_take_at(anims, a));
  return 1;
}

size_t c64_animation_sequence(const JNode *set, size_t a, long *out, size_t max) {
  const JNode *anim = animation_at(set, a), *frames = j_get(anim, "frames");
  size_t n, len, i, k = 0;
  if (!frames || frames->type != J_ARRAY) return 0;
  n = frames->u.arr.n;
  /* pingpong plays back without repeating the ends */
  len = (!j_is_string(j_get(anim, "mode"), "loop") && n >= 3) ? n + n - 2 : n;
  for (i = 0; i < len && k < max; i++) {
    size_t f = i < n ? i : n - 2 - (i - n);
    out[k++] = c64_sprite_index(set, frames->u.arr.items[f]);
  }
  return len;
}

/* ---- sprite sets in a project */

int c64_add_sprite_set(JNode *project) {
  JNode *sets = j_get(project, "spriteSets"), *init, *set;
  char name[32];
  size_t n, i;
  int taken;
  if (!sets || sets->type != J_ARRAY) return -1;
  n = sets->u.arr.n + 1;
  do {
    snprintf(name, sizeof name, "Sprites %lu", (unsigned long)n);
    taken = 0;
    for (i = 0; i < sets->u.arr.n; i++) {
      if (j_is_string(j_get(sets->u.arr.items[i], "name"), name)) taken = 1;
    }
    if (taken) n++;
  } while (taken);
  init = j_object();
  if (!init || !j_set(init, "name", j_string(name))) {
    j_free(init);
    return 0;
  }
  set = c64_sprite_set_create(init);
  return set && j_push(sets, set) ? 1 : 0;
}

int c64_duplicate_asset(JNode *project, const char *kind, size_t i) {
  JNode *list = j_get(project, kind), *copy;
  if (!list || list->type != J_ARRAY || i >= list->u.arr.n) return -1;
  copy = j_clone(list->u.arr.items[i]);
  if (!copy || !j_set(copy, "id", new_id()) ||
      !j_set(copy, "name", suffixed(j_get(list->u.arr.items[i], "name"), " copy"))) {
    j_free(copy);
    return 0;
  }
  return j_insert(list, i + 1, copy);
}

int c64_remove_sprite_set(JNode *project, size_t i) {
  JNode *list = j_get(project, "spriteSets");
  if (!list || list->type != J_ARRAY || i >= list->u.arr.n) return -1;
  j_free(j_take_at(list, i));
  return 1;
}
