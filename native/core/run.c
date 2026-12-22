/* Run on C64: the viewer programs (run.h). */
#include "run.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "charmap.h"
#include "charset.h"
#include "model.h"
#include "sprites.h"

#define LOAD 0x0801
#define AT(a) (2 + (a) - LOAD) /* where address a is in the .prg */

static double js_round(double x) { return floor(x + 0.5); }
/* clamp(n, max): 0..max, rounded as Math.round */
static long clampr(double n, long max) {
  double r = js_round(n);
  if (r > (double)max) r = (double)max;
  if (r < 0) r = 0;
  return (long)r;
}
static long lmin(long a, long b) { return a < b ? a : b; }

static const JNode *bytes_of(const JNode *obj, const char *key) {
  const JNode *b = j_get(obj, key);
  return b && b->type == J_BYTES ? b : NULL;
}

/* A program of `size` bytes from LOAD (2 bytes of load address first),
   the stub at its start. */
static uint8_t *new_prg(const unsigned char *stub, size_t stub_len, size_t size) {
  uint8_t *p = calloc(size, 1);
  if (p) memcpy(p, stub, stub_len < size ? stub_len : size);
  return p;
}

static int finish(uint8_t *prg, size_t size, ExportBuf *out) {
  export_buf_put(out, prg, size);
  free(prg);
  return out->oom ? 0 : 1;
}

/* ---- toScreenCodes: the text upper-cased as JavaScript does, each UTF-16
   unit a screen code (upper case set), unknown ones spaces. */

static size_t utf8_next(const unsigned char *s, unsigned long *cp) {
  if (s[0] < 0x80) {
    *cp = s[0];
    return 1;
  }
  if ((s[0] & 0xe0) == 0xc0 && s[1]) {
    *cp = ((unsigned long)(s[0] & 0x1f) << 6) | (s[1] & 0x3f);
    return 2;
  }
  if ((s[0] & 0xf0) == 0xe0 && s[1] && s[2]) {
    *cp = ((unsigned long)(s[0] & 0x0f) << 12) | ((unsigned long)(s[1] & 0x3f) << 6) | (s[2] & 0x3f);
    return 3;
  }
  if ((s[0] & 0xf8) == 0xf0 && s[1] && s[2] && s[3]) {
    *cp = ((unsigned long)(s[0] & 0x07) << 18) | ((unsigned long)(s[1] & 0x3f) << 12) |
          ((unsigned long)(s[2] & 0x3f) << 6) | (s[3] & 0x3f);
    return 4;
  }
  *cp = 0xfffd;
  return 1;
}

/* The UTF-16 units of cp upper-cased, as far as they matter here: ASCII
   letters, and the few characters whose upper case is (partly) ASCII.
   Anything else non-ASCII is a unit that shows as a space (0). */
static int upper_units(unsigned long cp, unsigned out[3]) {
  static const struct {
    unsigned long cp;
    const char *up;
  } special[] = {{0xdf, "SS"},    {0x131, "I"},   {0x17f, "S"},   {0x149, "\x01N"}, {0xfb00, "FF"},
                 {0xfb01, "FI"},  {0xfb02, "FL"}, {0xfb03, "FFI"}, {0xfb04, "FFL"}, {0xfb05, "ST"},
                 {0xfb06, "ST"}};
  size_t i;
  if (cp < 0x80) {
    out[0] = (unsigned)(cp >= 'a' && cp <= 'z' ? cp - 32 : cp);
    return 1;
  }
  for (i = 0; i < sizeof special / sizeof special[0]; i++) {
    if (special[i].cp == cp) {
      int n = 0;
      const char *u;
      for (u = special[i].up; *u; u++) out[n++] = *u == 1 ? 0 : (unsigned char)*u;
      return n;
    }
  }
  out[0] = 0;
  if (cp > 0xffff) {
    out[1] = 0;
    return 2;
  }
  return 1;
}

static void to_screen_codes(const char *text, uint8_t out[40]) {
  const unsigned char *s = (const unsigned char *)(text ? text : "");
  int n = 0;
  memset(out, 0x20, 40);
  while (*s && n < 40) {
    unsigned long cp;
    unsigned u[3];
    int k, m;
    s += utf8_next(s, &cp);
    m = upper_units(cp, u);
    for (k = 0; k < m && n < 40; k++, n++) {
      unsigned c = u[k];
      if (c == 0x40) out[n] = 0;
      else if (c >= 0x41 && c <= 0x5a) out[n] = (uint8_t)(c - 0x40);
      else if (c >= 0x20 && c <= 0x3f) out[n] = (uint8_t)c;
    }
  }
}

/* ---- sprites (sprite-viewer.ts) */

#define SP_CONFIG 0x0c00
#define SP_SPRITES 0x2000
#define SP_MAX_SPRITES 128
#define SP_MAX_FRAMES 32
#define SP_SLOTS 8

enum {
  O_BORDER = 0,
  O_BACKGROUND = 1,
  O_MC1 = 2,
  O_MC2 = 3,
  O_ENABLE = 4,
  O_XLO = 5,
  O_XMSB = 13,
  O_Y = 14,
  O_FRAME_COUNT = 22,
  O_DELAY = 30,
  O_MODE = 38,
  O_POINTER = 0x40,
  O_COLOR = 0x140,
  O_ATTRIBUTES = 0x240,
  O_CAPTION = 0x340,
  O_CAPTION_COLOR = 0x368
};

typedef struct VFrame {
  long sprite;
  int color, mc, ex, ey;
} VFrame;

typedef struct VSlot {
  double x, y;
  VFrame frames[SP_MAX_FRAMES];
  int nframes;
  long delay;
  int pingpong;
} VSlot;

static VFrame frame_of(long index, const JNode *s) {
  VFrame f;
  f.sprite = index;
  f.color = (int)c64_int(s, "color", 0);
  f.mc = c64_sprite_mc(s);
  f.ex = c64_flag(s, "expandX");
  f.ey = c64_flag(s, "expandY");
  return f;
}

/* index(): where sprite i of the set is among those shown, or -1. */
static long shown_index(long i, long shown) { return i >= 0 && i < shown ? i : -1; }

/* The overlay of sprite i (set index), or -1. */
static long overlay_index(const JNode *set, long i) {
  const JNode *id = j_get(c64_sprite_at(set, (size_t)i), "overlayId");
  if (!id || id->type != J_STRING || !id->u.text.s[0]) return -1;
  return c64_sprite_index(set, id);
}

int c64_run_sprites(const JNode *set, long selected, long animation, int background, ExportBuf *out) {
  long count = (long)c64_sprite_count(set), shown = lmin(count, SP_MAX_SPRITES - 1), blank = shown;
  long nsprites = shown + 1, *main_ids, nmain = 0, i, k;
  const JNode *anim = NULL, *frames = NULL;
  VSlot slots[SP_SLOTS];
  int nslots = 0, enable = 0, xmsb = 0, any_overlay = 0, delay_set = 0, pingpong = 0;
  long delay = 1, nothers = 0, others[SP_SLOTS];
  unsigned char *used;
  uint8_t *prg;
  size_t size;
  char caption[256];
  const char *set_name = c64_text(set, "name", NULL);
  memset(slots, 0, sizeof slots);

  if (animation >= 0) {
    const JNode *list = j_get(set, "animations");
    if (list && list->type == J_ARRAY && (size_t)animation < list->u.arr.n) anim = list->u.arr.items[animation];
  }
  main_ids = malloc((size_t)(count + 1) * sizeof *main_ids);
  used = calloc((size_t)count + 1, 1);
  if (!main_ids || !used) {
    free(main_ids);
    free(used);
    return 0;
  }
  if (anim) {
    frames = j_get(anim, "frames");
    delay = c64_int(anim, "speed", 1);
    delay_set = 1;
    {
      const char *mode = c64_text(anim, "mode", NULL);
      pingpong = mode && strcmp(mode, "pingpong") == 0;
    }
  }
  if (frames && frames->type == J_ARRAY && frames->u.arr.n > 0) {
    size_t f;
    main_ids = realloc(main_ids, (frames->u.arr.n + 1) * sizeof *main_ids);
    if (!main_ids) {
      free(used);
      return 0;
    }
    for (f = 0; f < frames->u.arr.n; f++) {
      long idx = c64_sprite_index(set, frames->u.arr.items[f]);
      if (shown_index(idx, shown) >= 0) main_ids[nmain++] = idx;
    }
  } else if (shown_index(selected, shown) >= 0) {
    main_ids[nmain++] = selected;
  }
  if (nmain == 0) {
    free(main_ids);
    free(used);
    return -1; /* Nothing to show */
  }
  (void)delay_set;

  {
    const JNode *first = c64_sprite_at(set, (size_t)main_ids[0]);
    double width = 24 * (c64_flag(first, "expandX") ? 2 : 1);
    double height = 21 * (c64_flag(first, "expandY") ? 2 : 1);
    double x = 184 - width / 2, y = 128 - height / 2;
    VSlot *main_slot;
    for (i = 0; i < nmain; i++) {
      long o = overlay_index(set, main_ids[i]);
      if (o >= 0 && shown_index(o, shown) >= 0) any_overlay = 1;
    }
    if (any_overlay) {
      VSlot *s = &slots[nslots++];
      s->x = x;
      s->y = y;
      s->delay = delay;
      s->pingpong = pingpong;
      for (i = 0; i < nmain && i < SP_MAX_FRAMES; i++) {
        long o = overlay_index(set, main_ids[i]);
        if (o >= 0 && shown_index(o, shown) >= 0) {
          s->frames[i] = frame_of(o, c64_sprite_at(set, (size_t)o));
        } else {
          memset(&s->frames[i], 0, sizeof s->frames[i]);
          s->frames[i].sprite = blank;
        }
      }
      s->nframes = (int)i;
    }
    main_slot = &slots[nslots++];
    main_slot->x = x;
    main_slot->y = y;
    main_slot->delay = delay;
    main_slot->pingpong = pingpong;
    for (i = 0; i < nmain && i < SP_MAX_FRAMES; i++)
      main_slot->frames[i] = frame_of(main_ids[i], c64_sprite_at(set, (size_t)main_ids[i]));
    main_slot->nframes = (int)i;
  }

  /* the rest of the set along the bottom (no expand, so they fit) */
  for (i = 0; i < nmain; i++) {
    long o = overlay_index(set, main_ids[i]);
    used[main_ids[i]] = 1;
    if (o >= 0) used[o] = 1;
  }
  for (i = 0; i < shown && nothers < SP_SLOTS - nslots; i++) {
    if (!used[i]) others[nothers++] = i;
  }
  {
    long spacing = lmin(44, (long)floor(300.0 / (double)(nothers > 1 ? nothers : 1)));
    double row_x = 184 - ((double)(nothers - 1) * spacing + 24) / 2;
    for (k = 0; k < nothers; k++) {
      VSlot *s = &slots[nslots++];
      s->x = js_round(row_x + (double)k * spacing);
      s->y = 208;
      s->delay = 1;
      s->pingpong = 0;
      s->frames[0] = frame_of(others[k], c64_sprite_at(set, (size_t)others[k]));
      s->frames[0].ex = s->frames[0].ey = 0;
      s->nframes = 1;
    }
  }
  free(main_ids);
  free(used);

  /* buildViewerPrg */
  size = (size_t)(2 + SP_SPRITES + nsprites * 64 - LOAD);
  prg = new_prg(c64_sprite_viewer_stub, c64_sprite_viewer_stub_len, size);
  if (!prg) return 0;
#define CFG(o, v) (prg[AT(SP_CONFIG + (o))] = (uint8_t)(v))
  CFG(O_BORDER, 14);
  CFG(O_BACKGROUND, background);
  CFG(O_MC1, c64_int(set, "multicolor1", 0));
  CFG(O_MC2, c64_int(set, "multicolor2", 0));
  {
    const char *an = anim ? c64_text(anim, "name", NULL) : NULL;
    size_t o = 0, cap = sizeof caption;
    caption[o++] = ' ';
    if (set_name) {
      size_t n = strlen(set_name);
      if (n > cap - 1 - o) n = cap - 1 - o;
      memcpy(caption + o, set_name, n);
      o += n;
    }
    if (anim && o + 3 < cap) {
      memcpy(caption + o, " - ", 3);
      o += 3;
      if (an) {
        size_t n = strlen(an);
        if (n > cap - 1 - o) n = cap - 1 - o;
        memcpy(caption + o, an, n);
        o += n;
      }
    }
    caption[o] = 0;
    to_screen_codes(caption, prg + AT(SP_CONFIG + O_CAPTION));
  }
  CFG(O_CAPTION_COLOR, background == 1 ? 0 : 1);
  for (i = 0; i < nslots; i++) {
    const VSlot *s = &slots[i];
    long xi = (long)s->x, yi = (long)s->y; /* JavaScript's & truncates */
    int f;
    if (s->nframes == 0) continue;
    enable |= 1 << i;
    if (s->x >= 256) xmsb |= 1 << i;
    CFG(O_XLO + i, xi & 0xff);
    CFG(O_Y + i, yi & 0xff);
    CFG(O_FRAME_COUNT + i, s->nframes);
    CFG(O_DELAY + i, s->delay < 1 ? 1 : s->delay > 255 ? 255 : s->delay);
    CFG(O_MODE + i, s->pingpong ? 1 : 0);
    for (f = 0; f < s->nframes; f++) {
      const VFrame *fr = &s->frames[f];
      long kk = i * SP_MAX_FRAMES + f;
      CFG(O_POINTER + kk, SP_SPRITES / 64 + fr->sprite);
      CFG(O_COLOR + kk, fr->color);
      CFG(O_ATTRIBUTES + kk, (fr->mc ? 1 : 0) | (fr->ex ? 2 : 0) | (fr->ey ? 4 : 0));
    }
  }
  CFG(O_ENABLE, enable);
  CFG(O_XMSB, xmsb);
  for (i = 0; i < shown; i++) {
    const uint8_t *d = c64_sprite_data(c64_sprite_at(set, (size_t)i));
    if (d) memcpy(prg + AT(SP_SPRITES + i * 64), d, 63);
  }
  /* the blank sprite is zeros already */
#undef CFG
  return finish(prg, size, out);
}

/* ---- sprites placed on a map (map-sprites.ts) */

#define MS_LOAD 0x1000
#define MS_CONFIG 0x17c0
#define MS_TABLES 0x1b00
#define MS_MAX_PLACED 128
#define MS_MAX_IMAGES 96 /* the most any viewer has room for */

typedef struct Placed {
  long x, y;
  const JNode *set, *sprite, *overlay; /* overlay NULL: none */
  int image, overlay_image;
} Placed;

typedef struct ViewerSprites {
  const JNode *images[MS_MAX_IMAGES]; /* the sprites, each once */
  int nimages;
  Placed placed[MS_MAX_PLACED]; /* sorted by row */
  int nplaced;
  int mc1, mc2;
  long off_x, off_y; /* pixels to move them all by */
  long left_out;
} ViewerSprites;

static int image_index(const ViewerSprites *v, const JNode *sprite) {
  int i;
  for (i = 0; i < v->nimages; i++) {
    if (v->images[i] == sprite) return i;
  }
  return -1;
}

/* placedForViewer: 1 with *out (to free), or NULL there for none; 0 when out
   of memory. */
static int placed_for_viewer(const JNode *map, const JNode *project, long start_y, int max_images,
                             ViewerSprites **out) {
  const JNode *list = j_get(map, "sprites");
  const JNode *sets = project ? j_get(project, "spriteSets") : NULL;
  const JNode *offset = project ? j_get(project, "spriteOffset") : NULL;
  size_t i, k, nsets;
  long n = 0, above = 0, from, j;
  int most = 0;
  Placed *all;
  ViewerSprites *v;
  *out = NULL;
  if (!list || list->type != J_ARRAY || list->u.arr.n == 0 || !sets || sets->type != J_ARRAY) return 1;
  nsets = sets->u.arr.n;
  all = malloc(list->u.arr.n * sizeof *all);
  if (!all) return 0;
  for (i = 0; i < list->u.arr.n; i++) {
    const JNode *s = list->u.arr.items[i], *set_id = j_get(s, "setId"), *id = j_get(s, "spriteId");
    const JNode *set = NULL;
    Placed p;
    long at;
    if (!set_id || !id) continue;
    for (k = 0; k < nsets && !set; k++) {
      const JNode *sid = j_get(sets->u.arr.items[k], "id");
      if (sid && j_equal(sid, set_id)) set = sets->u.arr.items[k];
    }
    if (!set || (at = c64_sprite_index(set, id)) < 0) continue; /* deleted */
    memset(&p, 0, sizeof p);
    p.x = c64_int(s, "x", 0);
    p.y = c64_int(s, "y", 0);
    p.set = set;
    p.sprite = c64_sprite_at(set, (size_t)at);
    at = overlay_index(set, at);
    p.overlay = at >= 0 ? c64_sprite_at(set, (size_t)at) : NULL;
    /* sorted by row, in their own order on the same one */
    for (j = n++; j > 0 && all[j - 1].y > p.y; j--) all[j] = all[j - 1];
    all[j] = p;
    if (p.y < start_y) above++;
  }
  if (n == 0) {
    free(all);
    return 1;
  }
  v = calloc(1, sizeof *v);
  if (!v) {
    free(all);
    return 0;
  }
  from = lmin(above - MS_MAX_PLACED / 2, n - MS_MAX_PLACED);
  if (from < 0) from = 0;
  for (j = from; j < n && j < from + MS_MAX_PLACED; j++) {
    Placed p = all[j];
    int added = 0;
    p.image = image_index(v, p.sprite);
    p.overlay_image = p.overlay ? image_index(v, p.overlay) : -1;
    if (p.image < 0) added++;
    if (p.overlay && p.overlay_image < 0) added++;
    if (v->nimages + added > max_images) continue;
    if (p.image < 0) v->images[p.image = v->nimages++] = p.sprite;
    if (p.overlay && p.overlay_image < 0) v->images[p.overlay_image = v->nimages++] = p.overlay;
    v->placed[v->nplaced++] = p;
  }
  v->left_out = n - v->nplaced;
  if (offset) {
    v->off_x = c64_int(offset, "x", 0);
    v->off_y = c64_int(offset, "y", 0);
  }
  free(all);
  /* the multicolours of the set most of them are from */
  for (k = 0; k < nsets; k++) {
    const JNode *set = sets->u.arr.items[k];
    int users = 0;
    for (j = 0; j < v->nplaced; j++) {
      const Placed *p = &v->placed[j];
      if (p->set == set && (c64_sprite_mc(p->sprite) || (p->overlay && c64_sprite_mc(p->overlay)))) users++;
    }
    if (users > most) {
      most = users;
      v->mc1 = (int)c64_int(set, "multicolor1", 0);
      v->mc2 = (int)c64_int(set, "multicolor2", 0);
    }
  }
  *out = v;
  return 1;
}

/* Math.floor(n / 8) */
static long cells_of(long n) { return n >= 0 ? n / 8 : -((-n + 7) / 8); }

/* writeMapSprites */
static void write_map_sprites(uint8_t *prg, const ViewerSprites *v, long images_at, long first_row, long rows) {
  int i, n = 0;
  long cells_x = cells_of(v->off_x), cells_y = cells_of(v->off_y);
  long right = v->off_x - cells_x * 8, down = v->off_y - cells_y * 8;
  memcpy(prg + AT(MS_LOAD), c64_map_sprites_stub + 2, c64_map_sprites_stub_len - 2);
  for (i = 0; i < v->nplaced; i++) {
    const Placed *p = &v->placed[i];
    long row = p->y - first_row, column = p->x + cells_x;
    int layer;
    if (row < 0 || row >= rows) continue;
    row += cells_y; /* may be negative: 16-bit two's complement */
#define PUT(table, value) (prg[AT(MS_TABLES + (table) * MS_MAX_PLACED + n)] = (uint8_t)(value))
    PUT(0, column & 0xff);
    PUT(1, column < 0 ? 0xff : column >> 8);
    PUT(2, row & 0xff);
    PUT(3, row < 0 ? 0xff : row >> 8);
    for (layer = 0; layer < (p->overlay ? 2 : 1); layer++) {
      VFrame f = frame_of(layer ? p->overlay_image : p->image, layer ? p->overlay : p->sprite);
      PUT(4 + layer * 3, images_at / 64 + f.sprite);
      PUT(5 + layer * 3, f.color);
      PUT(6 + layer * 3, (f.mc ? 1 : 0) | (f.ex ? 2 : 0) | (f.ey ? 4 : 0));
    }
#undef PUT
    n++;
  }
  prg[AT(MS_CONFIG)] = (uint8_t)n;
  prg[AT(MS_CONFIG + 1)] = (uint8_t)v->mc1;
  prg[AT(MS_CONFIG + 2)] = (uint8_t)v->mc2;
  prg[AT(MS_CONFIG + 3)] = (uint8_t)(24 + right);
  prg[AT(MS_CONFIG + 4)] = (uint8_t)(53 + down);
  prg[AT(MS_CONFIG + 5)] = right ? 0xfd : 0xfe;
  prg[AT(MS_CONFIG + 6)] = right ? 0xfa : 0xfb;
  prg[AT(MS_CONFIG + 7)] = down ? 0xfd : 0xfe;
  prg[AT(MS_CONFIG + 8)] = down ? 0xfa : 0xfb;
  for (i = 0; i < v->nimages; i++) {
    const uint8_t *d = c64_sprite_data(v->images[i]);
    if (d) memcpy(prg + AT(images_at + i * 64), d, 63);
  }
}

/* ---- text charsets and maps (charmap-viewer.ts) */

#define CM_CONFIG 0x0c00
#define CM_COLOURS 0x0d00
#define CM_CHARSET 0x2000
#define CM_MAP 0x2800
#define CM_MAP_MAX_BYTES (0xd000 - 0x2800)
#define CM_MAX_IMAGES ((0x4000 - 0x2800) / 64)

typedef struct CharmapView {
  const uint8_t *cells;
  long width, height;
  int centre;
  long fill_code; /* -1: the first empty char */
  int has_start;
  long start_x, start_y;
  const ViewerSprites *sprites; /* NULL: none */
} CharmapView;

/* emptyChar: the first char with no pixels set, else 0. */
static long empty_char(const JNode *cs) {
  const JNode *d = bytes_of(cs, "data");
  size_t i, n = c64_char_count(cs), len = d ? d->u.bytes.n : 0;
  for (i = 0; i < n; i++) {
    size_t k, from = i * 8, to = i * 8 + 8;
    int blank = 1;
    for (k = from; k < to && k < len; k++) {
      if (d->u.bytes.p[k]) {
        blank = 0;
        break;
      }
    }
    if (blank) return (long)i;
  }
  return 0;
}

static int build_charmap(const JNode *cs, const CharmapView *v, ExportBuf *out, long *rows_out, long *first_out) {
  long width = v->width, rows, start_y, first_row, view_w, view_h, fill;
  long image_bytes = v->sprites ? v->sprites->nimages * 64L : 0, map_at = CM_MAP + image_bytes;
  CharsetMode m = c64_charset_mode(cs);
  ExportBuf colours = {0};
  const JNode *data = bytes_of(cs, "data");
  uint8_t *prg;
  size_t size;
  if (width < 1) return -1;
  rows = lmin(v->height, (CM_MAP_MAX_BYTES - image_bytes) / width);
  if (rows < 1) return -1; /* too wide for the viewer */
  if (m == CS_BITMAP) return -1;
  start_y = clampr(v->has_start ? (double)v->start_y : 0, v->height - 1);
  first_row = clampr((double)start_y - (double)(rows - lmin(25, rows)) / 2, v->height - rows);
  if (c64_export_char_colors(cs, &colours) != 1) {
    export_buf_free(&colours);
    return 0;
  }
  size = (size_t)(2 + map_at + width * rows - LOAD);
  prg = new_prg(c64_charmap_viewer_stub, c64_charmap_viewer_stub_len, size);
  if (!prg) {
    export_buf_free(&colours);
    return 0;
  }
#define CFG(o, v) (prg[AT(CM_CONFIG + (o))] = (uint8_t)(v))
#define WORD(o, v) (CFG(o, (v) & 0xff), CFG((o) + 1, ((v) >> 8)))
  view_w = lmin(40, width);
  view_h = lmin(25, rows);
  fill = v->fill_code >= 0 ? v->fill_code : empty_char(cs);
  CFG(0, 14);
  CFG(1, c64_charset_register(cs, SLOT_BACKGROUND));
  if (m == CS_ECM) {
    CFG(2, c64_charset_register(cs, SLOT_ECM1));
    CFG(3, c64_charset_register(cs, SLOT_ECM2));
    CFG(4, c64_charset_register(cs, SLOT_ECM3));
  } else {
    CFG(2, c64_charset_register(cs, SLOT_MULTICOLOR1));
    CFG(3, c64_charset_register(cs, SLOT_MULTICOLOR2));
    CFG(4, 0);
  }
  CFG(5, m == CS_HIRES ? 0 : m == CS_MULTICOLOR ? 1 : 2);
  WORD(6, width);
  CFG(10, view_w);
  CFG(11, view_h);
  CFG(12, v->centre ? (40 - view_w) >> 1 : 0);
  CFG(13, v->centre ? (25 - view_h) >> 1 : 0);
  WORD(14, width - view_w);
  WORD(16, rows - view_h);
  WORD(20, clampr(v->has_start ? (double)v->start_x : 0, width - view_w));
  WORD(22, clampr((double)(start_y - first_row), rows - view_h));
  CFG(18, fill);
  CFG(19, fill >= 0 && (size_t)fill < colours.n ? colours.p[fill] : 0);
  WORD(24, map_at);
  if (v->sprites) CFG(26, 1);
#undef WORD
#undef CFG
  memcpy(prg + AT(CM_COLOURS), colours.p, colours.n);
  if (data) memcpy(prg + AT(CM_CHARSET), data->u.bytes.p, data->u.bytes.n);
  memcpy(prg + AT(map_at), v->cells + first_row * width, (size_t)(width * rows));
  if (v->sprites) write_map_sprites(prg, v->sprites, CM_MAP, first_row, rows);
  export_buf_free(&colours);
  if (rows_out) *rows_out = rows;
  if (first_out) *first_out = first_row;
  return finish(prg, size, out);
}

/* ---- bitmap charsets and maps (bitmap-viewer.ts) */

#define BM_CONFIG 0x0c00
#define BM_TILES 0x4000
#define BM_MAP 0x4800
#define BM_BIG_MAP 0x6000
#define BM_SCREEN 0x0400
#define BM_BITMAP 0x2000
#define BM_MAP_END 0xd000
#define BM_IMAGES 0x0c40
#define BM_MAX_IMAGES ((0x1000 - 0x0c40) / 64)

typedef struct BitmapView {
  const uint16_t *cells;
  const uint8_t *screen, *colours;
  long width, height;
  int centre;
  int has_start;
  long start_x, start_y;
  const ViewerSprites *sprites;
} BitmapView;

static int build_bitmap(const JNode *cs, const BitmapView *v, ExportBuf *out, long *rows_out, long *first_out) {
  long width = v->width, rows, start_y, first_row, n, view_w, view_h, off_x, off_y, i;
  int big = c64_charset_size(cs) > CHARSET_SIZE;
  long map_at = big ? BM_BIG_MAP : BM_MAP, arrays = big ? 4 : 3;
  const JNode *data = bytes_of(cs, "data");
  uint8_t *prg;
  size_t size;
  if (width < 1) return -1;
  rows = lmin(v->height, (BM_MAP_END - map_at) / (arrays * width));
  if (rows < 1) return -1;
  start_y = clampr(v->has_start ? (double)v->start_y : 0, v->height - 1);
  first_row = clampr((double)start_y - (double)(rows - lmin(25, rows)) / 2, v->height - rows);
  n = width * rows;
  size = (size_t)(2 + map_at + arrays * n - LOAD);
  prg = new_prg(c64_bitmap_viewer_stub, c64_bitmap_viewer_stub_len, size);
  if (!prg) return 0;
#define CFG(o, v) (prg[AT(BM_CONFIG + (o))] = (uint8_t)(v))
#define WORD(o, v) (CFG(o, (v) & 0xff), CFG((o) + 1, ((v) >> 8)))
  view_w = lmin(40, width);
  view_h = lmin(25, rows);
  off_x = v->centre ? (40 - view_w) >> 1 : 0;
  off_y = v->centre ? (25 - view_h) >> 1 : 0;
  CFG(0, 0);
  CFG(1, c64_charset_register(cs, SLOT_BACKGROUND));
  WORD(2, width);
  CFG(4, view_w);
  CFG(5, view_h);
  WORD(6, width - view_w);
  WORD(8, rows - view_h);
  WORD(10, clampr(v->has_start ? (double)v->start_x : 0, width - view_w));
  WORD(12, clampr((double)(start_y - first_row), rows - view_h));
  WORD(14, n);
  WORD(16, 2 * n);
  WORD(18, BM_SCREEN + off_y * 40 + off_x);
  WORD(20, BM_BITMAP + off_y * 320 + off_x * 8);
  WORD(22, map_at);
  WORD(24, big ? 3 * n : 0);
  if (v->sprites) CFG(26, 1);
#undef WORD
#undef CFG
  if (data) memcpy(prg + AT(BM_TILES), data->u.bytes.p, data->u.bytes.n);
  for (i = 0; i < n; i++) {
    long k = first_row * width + i;
    prg[AT(map_at) + i] = (uint8_t)(v->cells[k] & 0xff);
    prg[AT(map_at + n) + i] = v->screen[k];
    prg[AT(map_at + 2 * n) + i] = v->colours[k];
    if (big) prg[AT(map_at + 3 * n) + i] = (uint8_t)(v->cells[k] >> 8);
  }
  if (v->sprites) write_map_sprites(prg, v->sprites, BM_IMAGES, first_row, rows);
  if (rows_out) *rows_out = rows;
  if (first_out) *first_out = first_row;
  return finish(prg, size, out);
}

static int bitmap_charset(const JNode *cs, ExportBuf *out) {
  long size = (long)c64_charset_size(cs), width = size > CHARSET_SIZE ? 32 : 16, height, i;
  const JNode *sc = bytes_of(cs, "screenColors"), *co = bytes_of(cs, "colors");
  uint16_t *cells;
  uint8_t *screen, *colours;
  BitmapView v;
  int r;
  if (size < 1) return -1;
  height = (size + width - 1) / width;
  cells = malloc((size_t)(width * height) * sizeof *cells);
  screen = malloc((size_t)(width * height));
  colours = malloc((size_t)(width * height));
  if (!cells || !screen || !colours) {
    free(cells);
    free(screen);
    free(colours);
    return 0;
  }
  for (i = 0; i < width * height; i++) {
    long t = i < size - 1 ? i : size - 1;
    cells[i] = (uint16_t)t;
    screen[i] = i < size && sc && (size_t)t < sc->u.bytes.n ? sc->u.bytes.p[t] : 0;
    colours[i] = i < size && co && (size_t)t < co->u.bytes.n ? (uint8_t)(co->u.bytes.p[t] & 15) : 0;
  }
  memset(&v, 0, sizeof v);
  v.cells = cells;
  v.screen = screen;
  v.colours = colours;
  v.width = width;
  v.height = height;
  v.centre = 1;
  r = build_bitmap(cs, &v, out, NULL, NULL);
  free(cells);
  free(screen);
  free(colours);
  return r;
}

int c64_run_charset(const JNode *cs, ExportBuf *out) {
  uint8_t cells[256];
  CharmapView v;
  int i;
  if (c64_charset_mode(cs) == CS_BITMAP) return bitmap_charset(cs, out);
  for (i = 0; i < 256; i++) cells[i] = (uint8_t)i;
  memset(&v, 0, sizeof v);
  v.cells = cells;
  v.width = 16;
  v.height = 16;
  v.centre = 1;
  v.fill_code = -1;
  return build_charmap(cs, &v, out, NULL, NULL);
}

int c64_run_map(const JNode *map, const JNode *cs, const JNode *project, int has_start, long start_x,
                long start_y, ExportBuf *out, long *rows, long *first_row, long *left_out) {
  long w = c64_map_width(map), h = c64_map_height(map), i;
  const uint16_t *cells = c64_map_cells(map);
  int r;
  ViewerSprites *sprites;
  if (!cells || w < 1 || h < 1) return -1;
  if (!placed_for_viewer(map, project, has_start ? start_y : 0,
                         c64_charset_mode(cs) == CS_BITMAP ? BM_MAX_IMAGES : CM_MAX_IMAGES, &sprites))
    return 0;
  if (left_out) *left_out = sprites ? sprites->left_out : 0;
  if (c64_charset_mode(cs) == CS_BITMAP) {
    ExportBuf screen = {0}, colours = {0};
    BitmapView v;
    if (c64_export_map_screen_ram(map, cs, &screen) != 1 || c64_export_map_colors(map, cs, &colours) != 1) {
      export_buf_free(&screen);
      export_buf_free(&colours);
      free(sprites);
      return 0;
    }
    memset(&v, 0, sizeof v);
    v.cells = cells;
    v.screen = screen.p;
    v.colours = colours.p;
    v.width = w;
    v.height = h;
    v.has_start = has_start;
    v.start_x = start_x;
    v.start_y = start_y;
    v.sprites = sprites;
    r = build_bitmap(cs, &v, out, rows, first_row);
    export_buf_free(&screen);
    export_buf_free(&colours);
    free(sprites);
    return r;
  } else {
    uint8_t *low = malloc((size_t)(w * h));
    CharmapView v;
    if (!low) {
      free(sprites);
      return 0;
    }
    for (i = 0; i < w * h; i++) low[i] = (uint8_t)(cells[i] & 0xff);
    memset(&v, 0, sizeof v);
    v.cells = low;
    v.width = w;
    v.height = h;
    v.fill_code = c64_map_blank(map) & 0xff;
    v.has_start = has_start;
    v.start_x = start_x;
    v.start_y = start_y;
    v.sprites = sprites;
    r = build_charmap(cs, &v, out, rows, first_row);
    free(low);
    free(sprites);
    return r;
  }
}
