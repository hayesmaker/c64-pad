/* Tracing paper on the 3DS (see trace.h). */
#include "os/trace.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "core/charmap.h"
#include "core/model.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"
#include "os/tex.h"
#include "os/ui.h"
#include "stb_image.h"

#define TRACES_FILE APP_DIR "/C64-Pad.traces"
#define PICTURES_DIR APP_DIR "/Pictures"
/* Pictures with more pixels than this are shrunk on loading (a whole
   number of times), to save memory: 4 bytes a pixel kept. */
#define MAX_PIC_PIXELS (2048L * 1024L)
#define MAX_PIC_SIDE 4096L
/* Bigger files aren't decoded at all: stb_image wants the whole picture
   (3 bytes a pixel) before it can be shrunk. */
#define MAX_FILE_PIXELS (16L * 1024L * 1024L)
#define MAX_PICTURES 128

/* ---- the tracings file */

static JNode *doc;
static int doc_tried;

static JNode *the_doc(void) {
  if (!doc && !doc_tried) {
    size_t len;
    char *text = file_read(TRACES_FILE, &len);
    doc_tried = 1;
    if (text) {
      char err[80];
      doc = j_parse(text, len, err, sizeof err);
      free(text);
      if (doc && doc->type != J_OBJECT) {
        j_free(doc);
        doc = NULL;
      }
    }
    if (!doc) doc = c64_trace_doc_new();
  }
  return doc;
}

static void doc_save(void) {
  size_t len;
  char *text;
  if (!doc) return;
  text = j_stringify(doc, &len);
  if (!text || !file_write_safely(TRACES_FILE, text, len, NULL)) set_status("Could not save the tracings to the SD card.");
  free(text);
}

/* ---- pictures, in colour, a few kept */

typedef struct TracePic {
  char path[PATH_MAX_LEN];
  long full_w, full_h; /* as the file is: placement works in these */
  long w, h;           /* as kept, shrunk by k */
  int k;
  uint32_t *px; /* 0xRRGGBBff, w x h */
  unsigned gen; /* changes with each load, for the drawing caches */
  unsigned long used;
} TracePic;

#define PIC_CACHE 2
static TracePic pics[PIC_CACHE];
static unsigned long pic_clock;
static unsigned pic_gen;

static void pic_free(TracePic *p) {
  free(p->px);
  memset(p, 0, sizeof *p);
}

/* Loads path into p. 0 with err set on failure. */
static int load_picture(const char *path, TracePic *p, char *err, size_t errlen) {
  int w, h, n;
  long k, ow, oh, x, y;
  unsigned char *rgb;
  if (!stbi_info(path, &w, &h, &n)) {
    snprintf(err, errlen, "That file couldn't be read as a picture (PNG, JPEG, BMP or GIF).");
    return 0;
  }
  if (w < 1 || h < 1 || (long)w * h > MAX_FILE_PIXELS) {
    snprintf(err, errlen, "That picture is %dx%d: too big to load here. Make it smaller first (at most %ld megapixels).",
             w, h, MAX_FILE_PIXELS / (1024L * 1024L));
    return 0;
  }
  rgb = stbi_load(path, &w, &h, &n, 3);
  if (!rgb) {
    snprintf(err, errlen, "That picture couldn't be loaded (%.60s).", stbi_failure_reason());
    return 0;
  }
  k = 1;
  while ((w / k) * (h / k) > MAX_PIC_PIXELS || w / k > MAX_PIC_SIDE || h / k > MAX_PIC_SIDE) k++;
  ow = w / k;
  oh = h / k;
  p->px = malloc((size_t)(ow * oh) * sizeof *p->px);
  if (!p->px) {
    stbi_image_free(rgb);
    snprintf(err, errlen, "Not enough memory for that picture.");
    return 0;
  }
  for (y = 0; y < oh; y++) {
    const unsigned char *row = rgb + (size_t)(y * k) * (size_t)w * 3;
    for (x = 0; x < ow; x++) {
      const unsigned char *c = row + x * k * 3;
      p->px[y * ow + x] = ((uint32_t)c[0] << 24) | ((uint32_t)c[1] << 16) | ((uint32_t)c[2] << 8) | 0xff;
    }
  }
  stbi_image_free(rgb);
  p->full_w = w;
  p->full_h = h;
  p->w = ow;
  p->h = oh;
  p->k = (int)k;
  p->gen = ++pic_gen;
  return 1;
}

/* The picture at path, loaded if need be (NULL if it can't be; quiet:
   the reason goes to the status line, else a message). */
static TracePic *picture(const char *path, int quiet) {
  static char failed[PATH_MAX_LEN];
  TracePic *slot = &pics[0];
  char err[200];
  int i;
  for (i = 0; i < PIC_CACHE; i++) {
    if (pics[i].px && strcmp(pics[i].path, path) == 0) {
      pics[i].used = ++pic_clock;
      return &pics[i];
    }
    if (pics[i].used < slot->used) slot = &pics[i];
  }
  /* a picture that failed is tried again only when chosen again */
  if (quiet && strcmp(failed, path) == 0) return NULL;
  pic_free(slot);
  if (!load_picture(path, slot, err, sizeof err)) {
    c64_copy_cut(failed, sizeof failed, path);
    pic_free(slot);
    if (!quiet) message(err);
    else set_status("The tracing picture couldn't be loaded (Menu > Tracing to load it again).");
    return NULL;
  }
  failed[0] = 0;
  c64_copy_cut(slot->path, sizeof slot->path, path);
  slot->used = ++pic_clock;
  return slot;
}

void trace_flush(void) {
  int i;
  for (i = 0; i < PIC_CACHE; i++) pic_free(&pics[i]);
}

/* ---- entries */

/* The asset's entry (image set) or 0. */
static int entry_of(const char *id, TraceEntry *e) {
  JNode *d = the_doc();
  memset(e, 0, sizeof *e);
  c64_trace_defaults(&e->settings);
  return d && id && id[0] && c64_trace_entry_get(d, id, e);
}

/* Keeps e for id; saved to the SD card unless `later`. */
static void put_entry(const char *id, const TraceEntry *e, int later) {
  JNode *d = the_doc();
  if (!d || !c64_trace_entry_put(d, id, e)) {
    message("Not enough memory to keep the tracing settings.");
    return;
  }
  if (!later) doc_save();
}

/* ---- drawing: the picture sampled into a texture, a screen pixel each */

typedef struct BuildKey {
  unsigned gen;
  TracePlacement pl;
  long first_x, first_y;
  double px, py;
  int nx, ny;
  uint32_t mask_hash;
  int valid;
} BuildKey;

static BuildKey keys[2]; /* the grid / view texture, the navigator's */
static long xs[512], ys[256];

static uint32_t hash_mask(const uint8_t *mask, size_t n) {
  uint32_t h = 2166136261u;
  size_t i;
  if (!mask) return 0;
  for (i = 0; i < n; i++) h = (h ^ mask[i]) * 16777619u;
  return h | 1;
}

/* Fills the texture for nx x ny screen pixels showing C64 pixels from
   (first_x, first_y), px x py screen pixels each. mask (mcols wide, a byte
   per bw x bh screen pixels) says where it may show. Rebuilt only when
   something changed. */
static PicTex *build(int which, const TracePic *pic, const TracePlacement *pl, long first_x, long first_y, double px,
                     double py, int nx, int ny, const uint8_t *mask, size_t mask_n, int mcols, int bw, int bh) {
  PicTex *t = tex_big(which ? TEX_BIG_TRACE_NAV : TEX_BIG_TRACE);
  BuildKey k;
  uint32_t *d;
  unsigned tw;
  int i, j;
  if (!t) return NULL;
  if (nx > t->tw) nx = t->tw;
  if (ny > t->th) ny = t->th;
  if (nx < 1 || ny < 1) return NULL;
  memset(&k, 0, sizeof k);
  k.gen = pic->gen;
  k.pl = *pl;
  k.first_x = first_x;
  k.first_y = first_y;
  k.px = px;
  k.py = py;
  k.nx = nx;
  k.ny = ny;
  k.mask_hash = hash_mask(mask, mask_n);
  k.valid = 1;
  if (memcmp(&k, &keys[which], sizeof k) == 0) return t;
  keys[which] = k;
  c64_trace_axis(pl->tx, pl->tw, pl->scale_x, pl->sx, pl->sw, first_x, px, nx, xs);
  c64_trace_axis(pl->ty, pl->th, pl->scale_y, pl->sy, pl->sh, first_y, py, ny, ys);
  d = tex_pixels(t);
  tw = (unsigned)t->tw;
  for (j = 0; j < ny; j++) {
    long r = ys[j] < 0 ? -1 : ys[j] / pic->k;
    const uint32_t *row = r < 0 ? NULL : pic->px + (r < pic->h ? r : pic->h - 1) * pic->w;
    const uint8_t *mrow = mask ? mask + (j / bh) * mcols : NULL;
    for (i = 0; i < nx; i++) {
      long c = xs[i];
      uint32_t v = 0;
      if (row && c >= 0 && (!mrow || mrow[i / bw])) {
        c /= pic->k;
        v = row[c < pic->w ? c : pic->w - 1];
      }
      d[tex_tiled((unsigned)i, (unsigned)j, tw)] = v;
    }
  }
  tex_done(t, nx, ny);
  return t;
}

void trace_draw_grid(const TraceTarget *t, float x, float y, int px, int when, const uint8_t *mask) {
  TraceEntry e;
  TracePic *pic;
  TracePlacement pl;
  if (!entry_of(t->id, &e)) return;
  if (e.settings.visible && (mask ? when == TRACE_OVER : (when == TRACE_UNDER) == (e.settings.under != 0)) &&
      (pic = picture(e.image, 1)) != NULL) {
    PicTex *tx;
    const uint8_t *m = mask && e.settings.under ? mask : NULL;
    c64_trace_place(pic->full_w, pic->full_h, t->w, t->h, &e.settings, &pl);
    tx = build(0, pic, &pl, 0, 0, px, px, (int)(t->w * px), (int)(t->h * px), m, (size_t)(t->w * t->h), (int)t->w,
               px, px);
    if (tx) tex_draw_alpha(tx, x, y, 1, 1, e.settings.opacity / 100.0f);
  }
  c64_trace_entry_free(&e);
}

void trace_draw_map_view(const TraceTarget *t, long vx, long vy, int zoom, int cols, int rows,
                         const uint8_t *blank_mask) {
  TraceEntry e;
  TracePic *pic;
  TracePlacement pl;
  if (!entry_of(t->id, &e)) return;
  if (e.settings.visible && (pic = picture(e.image, 1)) != NULL) {
    PicTex *tx;
    const uint8_t *m = e.settings.under ? blank_mask : NULL;
    int cell = 8 * zoom;
    c64_trace_place(pic->full_w, pic->full_h, t->w, t->h, &e.settings, &pl);
    tx = build(0, pic, &pl, vx * 8, vy * 8, zoom, zoom, cols * cell, rows * cell, m, (size_t)(cols * rows), cols,
               cell, cell);
    if (tx) tex_draw_alpha(tx, 0, 0, 1, 1, e.settings.opacity / 100.0f);
  }
  c64_trace_entry_free(&e);
}

void trace_draw_map_nav(const TraceTarget *t, float x, float y, int nw, int nh, int step, float s) {
  TraceEntry e;
  TracePic *pic;
  TracePlacement pl;
  if (nw < 1 || nh < 1 || !entry_of(t->id, &e)) return;
  if (e.settings.visible && (pic = picture(e.image, 1)) != NULL) {
    PicTex *tx;
    c64_trace_place(pic->full_w, pic->full_h, t->w, t->h, &e.settings, &pl);
    tx = build(1, pic, &pl, 0, 0, 1.0 / (8 * step), 1.0 / (8 * step), nw, nh, NULL, 0, 1, 1, 1);
    if (tx) tex_draw_alpha(tx, x, y, s, s, e.settings.opacity / 100.0f);
  }
  c64_trace_entry_free(&e);
}

/* ---- labels */

static const char *const size_names[6] = {"Actual size", "Fit the width", "Fit the height",
                                          "Fit inside",  "Stretch to fill", "Custom size"};
static const char *const anchor_names[9] = {"Top left",    "Top",    "Top right",
                                            "Left",        "Middle", "Right",
                                            "Bottom left", "Bottom", "Bottom right"};

void trace_describe(const TraceTarget *t, char *out, size_t size) {
  TraceEntry e;
  *out = 0;
  if (!t->id || !entry_of(t->id, &e)) return;
  if (!e.settings.visible) {
    snprintf(out, size, "Tracing %.60s: hidden", path_file(e.image));
  } else if (e.settings.size == TS_CUSTOM) {
    snprintf(out, size, "Tracing %.60s: %ld%%, %d%% %s", path_file(e.image), e.settings.custom_percent,
             e.settings.opacity, e.settings.under ? "under" : "over");
  } else {
    snprintf(out, size, "Tracing %.60s: %s, %d%% %s", path_file(e.image), size_names[e.settings.size],
             e.settings.opacity, e.settings.under ? "under" : "over");
  }
  c64_trace_entry_free(&e);
}

static void size_status(const TracePic *pic, const TraceTarget *t, const TraceSettings *s) {
  long w, h, wider, taller;
  char text[160];
  const char *what = t->w == 24 && t->h == 21 ? "sprite" : "screen";
  c64_trace_size_check(pic->full_w, pic->full_h, t->w, t->h, s->crop, &w, &h, &wider, &taller);
  if (!wider && !taller) {
    snprintf(text, sizeof text, "The picture is %ldx%ld, the same as the %s.", w, h, what);
  } else {
    snprintf(text, sizeof text, "The picture is %ldx%ld, the %s %ldx%ld: crop, size or place it to line up.", w, h,
             what, t->w, t->h);
  }
  set_status(text);
}

/* ---- choosing a picture */

typedef struct PicFile {
  char name[256];
} PicFile;

static int is_picture(const char *name) {
  const char *dot = strrchr(name, '.');
  if (!dot) return 0;
  return strcasecmp(dot, ".png") == 0 || strcasecmp(dot, ".jpg") == 0 || strcasecmp(dot, ".jpeg") == 0 ||
         strcasecmp(dot, ".bmp") == 0 || strcasecmp(dot, ".gif") == 0;
}

static int by_name(const void *a, const void *b) {
  return strcasecmp(((const PicFile *)a)->name, ((const PicFile *)b)->name);
}

/* A picture from the Pictures folder into path (1), or 0. */
static int choose_picture(const char *current, char *path, size_t size) {
  PicFile *files = malloc(MAX_PICTURES * sizeof *files);
  const char **items = malloc(MAX_PICTURES * sizeof *items);
  DIR *d;
  struct dirent *de;
  int n = 0, k, sel = 0;
  if (!files || !items) {
    free(files);
    free(items);
    return 0;
  }
  dir_ensure(PICTURES_DIR);
  if ((d = opendir(PICTURES_DIR)) != NULL) {
    while (n < MAX_PICTURES && (de = readdir(d))) {
      if (de->d_name[0] == '.' || !is_picture(de->d_name)) continue;
      c64_copy_cut(files[n++].name, sizeof files[0].name, de->d_name);
    }
    closedir(d);
  }
  if (n == 0) {
    message("No pictures found. Copy PNG or JPEG pictures to 3ds/C64-Pad/Pictures on the SD card (by FTP or "
            "the card itself), then try again.");
    free(files);
    free(items);
    return 0;
  }
  qsort(files, (size_t)n, sizeof *files, by_name);
  for (k = 0; k < n; k++) {
    items[k] = files[k].name;
    if (current && strcmp(path_file(current), files[k].name) == 0) sel = k;
  }
  k = choose("Tracing picture (3ds/C64-Pad/Pictures)", items, n, sel);
  if (k >= 0) snprintf(path, size, "%s/%.255s", PICTURES_DIR, files[k].name);
  free(files);
  free(items);
  return k >= 0;
}

/* "a b c ..." into up to n longs; the count read (-1: junk after). */
static int read_longs(const char *s, long *out, int n) {
  int k = 0;
  char *end;
  while (*s == ' ' || *s == ',') s++;
  while (k < n) {
    long v = strtol(s, &end, 10);
    if (end == s) break;
    out[k++] = v;
    s = end;
    while (*s == ' ' || *s == ',') s++;
  }
  return *s ? -1 : k;
}

/* ---- nudging */

static struct {
  int on;
  char id[64];
  TraceEntry e;
  int dragging;
  long from_x, from_y;
} N;

int trace_nudging(void) { return N.on; }

static void nudge_status(void) {
  char text[160];
  snprintf(text, sizeof text, "Nudge: %ld, %ld. Drag the picture or use the d-pad (hold R: 8 at a time). A: done.",
           N.e.settings.nudge_x, N.e.settings.nudge_y);
  set_status(text);
}

const char *trace_nudge_hint(void) { return N.on ? app.status : NULL; }

static void nudge_start(const char *id, const TraceEntry *e) {
  c64_copy_cut(N.id, sizeof N.id, id);
  N.e = *e; /* takes the image string */
  N.e.settings.visible = 1;
  N.dragging = 0;
  N.on = 1;
  put_entry(N.id, &N.e, 1);
  nudge_status();
}

int trace_nudge_frame(const TraceTarget *t, float px) {
  long step = ui_in.held & (KEY_R | KEY_L) ? 8 : 1;
  int moved = 0;
  if (!N.on) return 0;
  if (!t->id || strcmp(t->id, N.id) != 0) {
    /* the page changed under us: keep what was done */
    put_entry(N.id, &N.e, 0);
    c64_trace_entry_free(&N.e);
    N.on = 0;
    return 0;
  }
  if (ui_in.down & (KEY_A | KEY_B | KEY_START | KEY_X)) {
    char text[96];
    put_entry(N.id, &N.e, 0);
    snprintf(text, sizeof text, "Picture nudged to %ld, %ld.", N.e.settings.nudge_x, N.e.settings.nudge_y);
    c64_trace_entry_free(&N.e);
    N.on = 0;
    set_status(text);
    return 1;
  }
  if (ui_in.repeat & KEY_LEFT) N.e.settings.nudge_x -= step, moved = 1;
  if (ui_in.repeat & KEY_RIGHT) N.e.settings.nudge_x += step, moved = 1;
  if (ui_in.repeat & KEY_UP) N.e.settings.nudge_y -= step, moved = 1;
  if (ui_in.repeat & KEY_DOWN) N.e.settings.nudge_y += step, moved = 1;
  if (ui_in.down & KEY_TOUCH) {
    N.dragging = 1;
    N.from_x = N.e.settings.nudge_x;
    N.from_y = N.e.settings.nudge_y;
  } else if (N.dragging && ui_in.touching) {
    long nx = N.from_x + lroundf((ui_in.tx - ui_in.press_x) / px);
    long ny = N.from_y + lroundf((ui_in.ty - ui_in.press_y) / px);
    if (nx != N.e.settings.nudge_x || ny != N.e.settings.nudge_y) {
      N.e.settings.nudge_x = nx;
      N.e.settings.nudge_y = ny;
      moved = 1;
    }
  } else if (!ui_in.touching) {
    N.dragging = 0;
  }
  if (moved) {
    put_entry(N.id, &N.e, 1);
    nudge_status();
  }
  return 1;
}

/* ---- the Tracing menu */

void trace_menu(const TraceTarget *t) {
  enum { M_LOAD, M_SHOW, M_UNDER, M_OPACITY, M_SIZE, M_PLACE, M_NUDGE, M_CROP, M_RESET, M_REMOVE };
  const char *items[12];
  int ids[12], n = 0, pick, has, changed = 1;
  TraceEntry e;
  char path[PATH_MAX_LEN], buf[64], label[3][80];
  long v[4];
  if (!t->id || !t->id[0]) return;
  has = entry_of(t->id, &e);
#define ITEM(id, text) (items[n] = (text), ids[n++] = (id))
  ITEM(M_LOAD, has ? "Load another picture..." : (EDITION_PRO ? "Load a picture..." : "Load a picture... (Pro)"));
  if (has) {
    ITEM(M_SHOW, e.settings.visible ? "Hide the picture" : "Show the picture");
    ITEM(M_UNDER, e.settings.under ? "Show it over the drawing" : "Show it under the drawing");
    snprintf(label[0], sizeof label[0], "Opacity: %d%%...", e.settings.opacity);
    ITEM(M_OPACITY, label[0]);
    if (e.settings.size == TS_CUSTOM) snprintf(label[1], sizeof label[1], "Size: %ld%%...", e.settings.custom_percent);
    else snprintf(label[1], sizeof label[1], "Size: %s...", size_names[e.settings.size]);
    ITEM(M_SIZE, label[1]);
    snprintf(label[2], sizeof label[2], "Place: %s...", anchor_names[e.settings.anchor % 9]);
    ITEM(M_PLACE, label[2]);
    ITEM(M_NUDGE, "Nudge (drag it or use the d-pad)");
    ITEM(M_CROP, "Crop...");
    ITEM(M_RESET, "Reset size, place, nudge and crop");
    ITEM(M_REMOVE, "Remove the picture");
  }
#undef ITEM
  pick = choose("Tracing", items, n, 0);
  if (pick < 0) {
    if (has) c64_trace_entry_free(&e);
    return;
  }
  if (ids[pick] == M_LOAD) {
    TracePic *pic;
    if (!pro_gate("Tracing paper") || !choose_picture(has ? e.image : NULL, path, sizeof path) ||
        !(pic = picture(path, 0))) {
      if (has) c64_trace_entry_free(&e);
      return;
    }
    /* a new picture keeps the old settings, so the next part of a
       reference lines up the same way */
    if (has) free(e.image);
    e.image = path;
    e.settings.visible = 1;
    put_entry(t->id, &e, 0);
    size_status(pic, t, &e.settings);
    return;
  }
  switch (ids[pick]) {
    case M_SHOW: e.settings.visible = !e.settings.visible; break;
    case M_UNDER: e.settings.under = !e.settings.under; break;
    case M_OPACITY: {
      static const char *const ops[4] = {"25%", "50%", "75%", "100%"};
      int k = choose("Opacity", ops, 4, e.settings.opacity / 25 - 1);
      if (k < 0) changed = 0;
      else e.settings.opacity = 25 * (k + 1);
      break;
    }
    case M_SIZE: {
      int k = choose("Size", size_names, 6, (int)e.settings.size);
      if (k < 0) {
        changed = 0;
      } else if (k == TS_CUSTOM) {
        snprintf(buf, sizeof buf, "%ld", e.settings.custom_percent);
        if (!prompt("Size in percent (100: a picture pixel a C64 pixel)", buf, buf, sizeof buf, 5, 0) ||
            read_longs(buf, v, 1) != 1 || v[0] < 1 || v[0] > 10000) {
          changed = 0;
          break;
        }
        e.settings.size = TS_CUSTOM;
        e.settings.custom_percent = v[0];
      } else {
        e.settings.size = (TraceSize)k;
      }
      break;
    }
    case M_PLACE: {
      int k = choose("Place the picture at", anchor_names, 9, e.settings.anchor % 9);
      if (k < 0) {
        changed = 0;
      } else {
        e.settings.anchor = k;
        e.settings.nudge_x = e.settings.nudge_y = 0;
      }
      break;
    }
    case M_NUDGE:
      nudge_start(t->id, &e); /* keeps e's image */
      return;
    case M_CROP:
      snprintf(buf, sizeof buf, "%ld %ld %ld %ld", e.settings.crop.top, e.settings.crop.bottom, e.settings.crop.left,
               e.settings.crop.right);
      if (!prompt("Crop: picture pixels off the top, bottom, left and right", buf, buf, sizeof buf, 40, 0) ||
          read_longs(buf, v, 4) != 4 || v[0] < 0 || v[1] < 0 || v[2] < 0 || v[3] < 0) {
        changed = 0;
        break;
      }
      e.settings.crop.top = v[0];
      e.settings.crop.bottom = v[1];
      e.settings.crop.left = v[2];
      e.settings.crop.right = v[3];
      break;
    case M_RESET: {
      int vis = e.settings.visible, under = e.settings.under, op = e.settings.opacity;
      c64_trace_defaults(&e.settings);
      e.settings.visible = vis;
      e.settings.under = under;
      e.settings.opacity = op;
      break;
    }
    case M_REMOVE:
      if (ask("Remove the tracing picture? (The file stays on the SD card.)", "Remove|Keep it") != 1) {
        changed = 0;
        break;
      }
      free(e.image);
      e.image = NULL;
      put_entry(t->id, &e, 0);
      set_status("Tracing picture removed.");
      changed = 0;
      break;
  }
  if (changed && e.image) {
    TracePic *pic;
    put_entry(t->id, &e, 0);
    if (ids[pick] == M_CROP && (pic = picture(e.image, 1)) != NULL) size_status(pic, t, &e.settings);
  }
  c64_trace_entry_free(&e);
}

/* ---- maps changing shape */

void trace_map_resized(const char *map_id, long from_w, long from_h, long to_w, long to_h, long dx, long dy) {
  TraceEntry e;
  JNode *d = the_doc();
  int changed = 0;
  if (!d) return;
  if (entry_of(map_id, &e)) {
    TracePic *pic = picture(e.image, 1);
    if (pic) {
      c64_trace_follow_shift(&e.settings, pic->full_w, pic->full_h, from_w * 8, from_h * 8, to_w * 8, to_h * 8,
                             dx * 8, dy * 8);
      c64_trace_entry_put(d, map_id, &e);
      changed = 1;
    }
    c64_trace_entry_free(&e);
  }
  if (c64_char_trace_shift_all(d, map_id, dx, dy, to_w, to_h)) changed = 1;
  if (changed) doc_save();
}

void trace_map_rows_dropped(const char *map_id, long y, long count, int undo) {
  JNode *d = the_doc();
  if (d && c64_char_trace_drop_rows_all(d, map_id, y, count, undo)) doc_save();
}

/* ---- chars */

static const char *id_of(const JNode *n) {
  const char *id = c64_text(n, "id", NULL);
  return id ? id : "";
}

static void char_prefs(const JNode *cs, CharTracePrefs *p) {
  JNode *d = the_doc();
  if (!d || !c64_char_trace_get(d, id_of(cs), p)) c64_char_trace_defaults(p);
}

static void char_prefs_put(const JNode *cs, const CharTracePrefs *p) {
  JNode *d = the_doc();
  if (!d || !c64_char_trace_put(d, id_of(cs), p)) {
    message("Not enough memory to keep the tracing settings.");
    return;
  }
  doc_save();
}

void trace_pin_region(const JNode *map, int ecm, long w, long h, const uint16_t *cells, long x, long y) {
  CharTracePrefs p;
  const JNode *cs = c64_map_charset(app.project, map);
  long *pinned = malloc((size_t)(w * h) * sizeof *pinned);
  size_t n = 0;
  char text[96];
  if (!cs || !pinned) {
    free(pinned);
    return;
  }
  char_prefs(cs, &p);
  if (c64_char_pin_brush(&p, map, w, h, cells, x, y, ecm, pinned, &n)) {
    char_prefs_put(cs, &p);
    snprintf(text, sizeof text, "%lu char%s pinned to these cells for tracing.", (unsigned long)n, n == 1 ? "" : "s");
    set_status(text);
  }
  c64_char_trace_free(&p);
  free(pinned);
}

/* Maps of the project using charset cs that have a tracing picture. */
static size_t traced_maps(const JNode *cs, JNode **out, size_t max) {
  size_t i, n = 0, count = c64_count(app.project, "maps");
  for (i = 0; i < count && n < max; i++) {
    JNode *m = c64_map_at(app.project, i);
    TraceEntry e;
    if (c64_map_charset(app.project, m) != cs) continue;
    if (!entry_of(id_of(m), &e)) continue;
    c64_trace_entry_free(&e);
    out[n++] = m;
  }
  return n;
}

void trace_char_stale(CharTrace *ct) { ct->ch = -1; }

void trace_char_update(CharTrace *ct, const JNode *cs, long ch, int ecm) {
  JNode *maps[64];
  size_t n;
  CharTracePrefs p;
  if (ct->ch == ch && ct->cs == cs) return;
  ct->ch = ch;
  ct->cs = cs;
  ct->n = ct->index = 0;
  if (!cs || !app.project) return;
  n = traced_maps(cs, maps, 64);
  if (!n) return;
  char_prefs(cs, &p);
  ct->n = c64_char_trace_sources(maps, n, ch, ecm, c64_char_pin(&p, ch), ct->spots);
  c64_char_trace_free(&p);
}

static JNode *map_by_id(const char *id) {
  size_t i, count = c64_count(app.project, "maps");
  for (i = 0; i < count; i++) {
    JNode *m = c64_map_at(app.project, i);
    if (strcmp(id_of(m), id) == 0) return m;
  }
  return NULL;
}

void trace_char_draw(const CharTrace *ct, const JNode *cs, float x, float y, int px, const uint8_t *mask) {
  CharTracePrefs p;
  const CharTraceSpot *s;
  JNode *map;
  TraceEntry e;
  TracePic *pic;
  TracePlacement pl;
  if (!ct->n || !cs) return;
  s = &ct->spots[ct->index];
  map = map_by_id(s->map_id);
  if (!map || !entry_of(s->map_id, &e)) return;
  char_prefs(cs, &p);
  if (p.visible && (pic = picture(e.image, 1)) != NULL) {
    PicTex *tx;
    c64_trace_place(pic->full_w, pic->full_h, c64_map_width(map) * 8, c64_map_height(map) * 8, &e.settings, &pl);
    c64_trace_shift_to_cell(&pl, s->x, s->y);
    tx = build(0, pic, &pl, 0, 0, px, px, 8 * px, 8 * px, p.under ? mask : NULL, 64, 8, px, px);
    if (tx) tex_draw_alpha(tx, x, y, 1, 1, p.opacity / 100.0f);
  }
  c64_char_trace_free(&p);
  c64_trace_entry_free(&e);
}

void trace_char_status(const CharTrace *ct, char *out, size_t size) {
  const CharTraceSpot *s;
  JNode *map;
  const char *nm;
  *out = 0;
  if (!ct->n) return;
  s = &ct->spots[ct->index];
  map = map_by_id(s->map_id);
  if (!map) return;
  nm = c64_text(map, "name", NULL);
  snprintf(out, size, "Traced from %.60s (%ld, %ld), %lu of %lu%s", nm ? nm : "", s->x, s->y,
           (unsigned long)ct->index + 1, (unsigned long)ct->n, s->pinned ? ", pinned" : "");
}

void trace_char_step(CharTrace *ct, int dir) {
  if (!ct->n) {
    set_status("No screen with a tracing picture uses this char.");
    return;
  }
  ct->index = (ct->index + (dir > 0 ? 1 : ct->n - 1)) % ct->n;
}

void trace_char_menu(CharTrace *ct, const JNode *cs, long ch) {
  enum { M_SHOW, M_UNDER, M_OPACITY, M_NEXT, M_PREV, M_PIN };
  const char *items[8];
  int ids[8], n = 0, pick, changed = 1;
  int pinned = ct->n && ct->ch == ch && ct->spots[ct->index].pinned;
  CharTracePrefs p;
  char label[2][64];
  if (!cs) return;
  if (!ct->n) {
    message("No screen using this charset has a tracing picture. Load one on the Screen Worksheet (Menu > "
            "Tracing), and each char is traced from the cells that hold it.");
    return;
  }
  char_prefs(cs, &p);
#define ITEM(id, text) (items[n] = (text), ids[n++] = (id))
  ITEM(M_SHOW, p.visible ? "Hide the picture" : "Show the picture");
  ITEM(M_UNDER, p.under ? "Show it over the char" : "Show it under the char (on its background)");
  snprintf(label[0], sizeof label[0], "Opacity: %d%%...", p.opacity);
  ITEM(M_OPACITY, label[0]);
  snprintf(label[1], sizeof label[1], "Next cell (%lu of %lu)", (unsigned long)ct->index + 1, (unsigned long)ct->n);
  ITEM(M_NEXT, label[1]);
  ITEM(M_PREV, "Previous cell");
  ITEM(M_PIN, pinned ? "Unpin this char" : "Pin this char to this cell");
#undef ITEM
  pick = choose("Tracing", items, n, 0);
  if (pick < 0) {
    c64_char_trace_free(&p);
    return;
  }
  switch (ids[pick]) {
    case M_SHOW: p.visible = !p.visible; break;
    case M_UNDER: p.under = !p.under; break;
    case M_OPACITY: {
      static const char *const ops[4] = {"25%", "50%", "75%", "100%"};
      int k = choose("Opacity", ops, 4, p.opacity / 25 - 1);
      if (k < 0) changed = 0;
      else p.opacity = 25 * (k + 1);
      break;
    }
    case M_NEXT:
    case M_PREV:
      trace_char_step(ct, ids[pick] == M_NEXT ? 1 : -1);
      changed = 0;
      break;
    case M_PIN:
      if (pinned) {
        c64_char_set_pin(&p, ch, NULL, 0, 0);
        set_status("Unpinned.");
      } else {
        const CharTraceSpot *s = &ct->spots[ct->index];
        if (!c64_char_set_pin(&p, ch, s->map_id, s->x, s->y)) changed = 0;
        else set_status("Pinned: this char is traced from this cell first.");
      }
      trace_char_stale(ct);
      break;
  }
  if (changed) char_prefs_put(cs, &p);
  c64_char_trace_free(&p);
}
