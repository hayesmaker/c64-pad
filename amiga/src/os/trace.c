/* Tracing paper on the Amiga (see trace.h). */
#include "os/trace.h"

#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <exec/memory.h>
#include <graphics/modeid.h>
#include <intuition/gadgetclass.h>
#include <intuition/intuition.h>
#include <libraries/asl.h>
#include <proto/asl.h>
#include <clib/alib_protos.h>
#include <proto/datatypes.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/charmap.h"
#include "core/charset.h"
#include "core/model.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"
#include "os/menu_ids.h"

#define TRACES_FILE "ENVARC:C64-Pad.traces"
/* Pictures bigger than this are shrunk on loading, to save memory. */
#define MAX_PIC_W 640
#define MAX_PIC_H 512
#define MAX_TABLE 2048

struct Library *DataTypesBase;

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
  if (!text || !file_write_safely(TRACES_FILE, text, len, NULL)) set_status("Could not save the tracings to ENVARC:");
  free(text);
}

/* ---- pictures, grey, a few kept */

typedef struct TracePic {
  char path[PATH_MAX_LEN];
  long full_w, full_h;
  int k; /* shrunk by this */
  TraceImage img;
  ULONG used;
} TracePic;

#define PIC_CACHE 4
static TracePic pics[PIC_CACHE];
static ULONG pic_clock;

static void pic_free(TracePic *p) {
  free(p->img.grey);
  memset(p, 0, sizeof *p);
}

void trace_flush(void) {
  int i;
  for (i = 0; i < PIC_CACHE; i++) pic_free(&pics[i]);
}

static uint32_t rgb_of(const ULONG *cregs, ULONG n, ULONG i) {
  if (!cregs || i >= n) return 0;
  return ((cregs[i * 3] >> 24) << 16) | ((cregs[i * 3 + 1] >> 24) << 8) | (cregs[i * 3 + 2] >> 24);
}

/* One row of a planar picture to RGB: palette, EHB or HAM. */
static void row_rgb(const UBYTE *pens, long w, ULONG mode, int depth, const ULONG *cregs, ULONG n, uint32_t *out) {
  long x;
  uint32_t last = rgb_of(cregs, n, 0);
  int ham = (mode & HAM_KEY) != 0, ehb = (mode & EXTRAHALFBRITE_KEY) != 0 && depth == 6;
  for (x = 0; x < w; x++) {
    ULONG p = pens[x];
    uint32_t c;
    if (ham) {
      int bits = depth == 8 ? 6 : 4;
      ULONG ctl = p >> bits, v = p & ((1UL << bits) - 1);
      ULONG v8 = bits == 6 ? (v << 2) | (v >> 4) : v * 17;
      if (ctl == 0) c = rgb_of(cregs, n, v);
      else if (ctl == 1) c = (last & 0xffff00) | v8;
      else if (ctl == 2) c = (last & 0x00ffff) | (v8 << 16);
      else c = (last & 0xff00ff) | (v8 << 8);
    } else if (ehb && p >= 32) {
      c = (rgb_of(cregs, n, p - 32) >> 1) & 0x7f7f7f;
    } else {
      c = rgb_of(cregs, n, p);
    }
    out[x] = c;
    last = c;
  }
}

/* The picture's size, for the k it is shrunk by. */
static int pic_size(Object *o, long *w, long *h) {
  struct BitMapHeader *bmh = NULL;
  GetDTAttrs(o, PDTA_BitMapHeader, (ULONG)&bmh, TAG_END);
  if (!bmh || bmh->bmh_Width < 1 || bmh->bmh_Height < 1) return 0;
  *w = bmh->bmh_Width;
  *h = bmh->bmh_Height;
  return 1;
}

/* picture.datatype 43: any picture as RGB, a row at a time. It reads the
   picture as loaded, so no layout: laid out in V43 mode with no screen, a
   43.x datatype on AGA wants a true-colour bitmap. */
static int read_rgb(Object *o, long w, long k, long ow, long oh, UBYTE *rgb, uint8_t *grey) {
  long y, x;
  for (y = 0; y < oh; y++) {
    struct pdtBlitPixelArray bpa;
    bpa.MethodID = PDTM_READPIXELARRAY;
    bpa.pbpa_PixelData = rgb;
    bpa.pbpa_PixelFormat = PBPAFMT_RGB;
    bpa.pbpa_PixelArrayMod = (ULONG)(w * 3);
    bpa.pbpa_Left = 0;
    bpa.pbpa_Top = (ULONG)(y * k);
    bpa.pbpa_Width = (ULONG)w;
    bpa.pbpa_Height = 1;
    if (!DoMethodA(o, (Msg)&bpa)) return 0;
    for (x = 0; x < ow; x++) {
      const UBYTE *c = rgb + x * k * 3;
      grey[y * ow + x] = (uint8_t)c64_trace_grey(((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2]);
    }
  }
  return 1;
}

/* 3.1: the picture's own bitmap and colours (palette, EHB or HAM). */
static int read_planar(Object *o, long w, long k, long ow, long oh, UBYTE *pens, uint32_t *row, uint8_t *grey,
                       char *err, size_t errlen) {
  struct BitMap *bm = NULL, *tbm;
  ULONG mode = 0, ncolors = 0, *cregs = NULL;
  struct RastPort rp, trp;
  struct gpLayout gpl;
  long y, x;
  int depth;
  gpl.MethodID = DTM_PROCLAYOUT;
  gpl.gpl_GInfo = NULL;
  gpl.gpl_Initial = 1;
  DoMethodA(o, (Msg)&gpl);
  GetDTAttrs(o, PDTA_ModeID, (ULONG)&mode, PDTA_NumColors, (ULONG)&ncolors, PDTA_CRegs, (ULONG)&cregs, PDTA_BitMap,
             (ULONG)&bm, TAG_END);
  if (!bm) {
    snprintf(err, errlen, "That picture couldn't be read.");
    return 0;
  }
  depth = (int)GetBitMapAttr(bm, BMA_DEPTH);
  if (depth < 1 || depth > 8 || (long)GetBitMapAttr(bm, BMA_WIDTH) < w ||
      (long)GetBitMapAttr(bm, BMA_HEIGHT) < (oh - 1) * k + 1) {
    snprintf(err, errlen, "Pictures with more than 256 colours need picture.datatype 43.");
    return 0;
  }
  if (!cregs && !(mode & HAM_KEY) && depth > 0) {
    snprintf(err, errlen, "That picture has no colours.");
    return 0;
  }
  tbm = AllocBitMap((ULONG)(((w + 15) >> 4) << 4), 1, (ULONG)depth, 0, NULL);
  if (!tbm) {
    snprintf(err, errlen, "Not enough memory for that picture.");
    return 0;
  }
  InitRastPort(&rp);
  rp.BitMap = bm;
  InitRastPort(&trp);
  trp.BitMap = tbm;
  for (y = 0; y < oh; y++) {
    ReadPixelLine8(&rp, 0, (UWORD)(y * k), (UWORD)w, pens, &trp);
    row_rgb(pens, w, mode, depth, cregs, ncolors, row);
    for (x = 0; x < ow; x++) grey[y * ow + x] = (uint8_t)c64_trace_grey(row[x * k]);
  }
  WaitBlit();
  FreeBitMap(tbm);
  return 1;
}

/* Loads path as grey into p. 0 with err set on failure. */
static int load_picture(const char *path, TracePic *p, char *err, size_t errlen) {
  Object *o;
  long w, h, k, ow, oh;
  UBYTE *rgb = NULL, *pens = NULL;
  uint32_t *row = NULL;
  int ok = 0;
  DataTypesBase = OpenLibrary((STRPTR) "datatypes.library", 39);
  if (!DataTypesBase) {
    snprintf(err, errlen, "Tracing pictures needs datatypes.library (Workbench 3.0 or later).");
    return 0;
  }
  /* first the 3.1 way, its planes and colours (proven, and how ILBMs
     come); picture.datatype 43's RGB for true-colour pictures */
  set_status("Loading the tracing picture: opening it...");
  o = NewDTObject((APTR)path, DTA_GroupID, GID_PICTURE, PDTA_Remap, FALSE, TAG_END);
  if (!o) {
    snprintf(err, errlen, "That file couldn't be read as a picture.\nIs a datatype for it installed?");
    goto out;
  }
  if (!pic_size(o, &w, &h)) {
    snprintf(err, errlen, "That picture has no size.");
    goto out;
  }
  k = 1;
  while (w / k > MAX_PIC_W || h / k > MAX_PIC_H) k++;
  ow = w / k;
  oh = h / k;
  p->img.grey = malloc((size_t)(ow * oh));
  row = malloc((size_t)w * sizeof *row);
  rgb = AllocVec((ULONG)(w * 3 + 16), MEMF_ANY);
  pens = AllocVec((ULONG)(((w + 15) >> 4) << 4) + 16, MEMF_ANY);
  if (!p->img.grey || !row || !rgb || !pens) {
    snprintf(err, errlen, "Not enough memory for that picture.");
    goto out;
  }
  set_status("Loading the tracing picture: reading its planes...");
  ok = read_planar(o, w, k, ow, oh, pens, row, p->img.grey, err, errlen);
  if (!ok && DataTypesBase->lib_Version >= 43) {
    DisposeDTObject(o);
    set_status("Loading the tracing picture: reading its colours...");
    o = NewDTObject((APTR)path, DTA_GroupID, GID_PICTURE, PDTA_Remap, FALSE, PDTA_DestMode, PMODE_V43, TAG_END);
    if (!o) goto out;
    ok = read_rgb(o, w, k, ow, oh, rgb, p->img.grey);
    if (!ok) snprintf(err, errlen, "That picture couldn't be read.");
  }
  if (ok) {
    p->img.w = ow;
    p->img.h = oh;
    p->full_w = w;
    p->full_h = h;
    p->k = (int)k;
  }
out:
  if (!ok) {
    free(p->img.grey);
    p->img.grey = NULL;
  }
  free(row);
  FreeVec(rgb);
  FreeVec(pens);
  if (o) DisposeDTObject(o);
  CloseLibrary(DataTypesBase);
  DataTypesBase = NULL;
  return ok;
}

/* The picture at path, loaded if need be (NULL with a message if it can't
   be; quiet: no message). */
static TracePic *picture(const char *path, int quiet) {
  static char failed[PATH_MAX_LEN];
  TracePic *slot = &pics[0];
  char err[160];
  int i;
  for (i = 0; i < PIC_CACHE; i++) {
    if (pics[i].img.grey && strcmp(pics[i].path, path) == 0) {
      pics[i].used = ++pic_clock;
      return &pics[i];
    }
    if (pics[i].used < slot->used) slot = &pics[i];
  }
  /* a picture that failed is tried again only when chosen again */
  if (quiet && strcmp(failed, path) == 0) return NULL;
  pic_free(slot);
  set_status("Loading the tracing picture...");
  draw_status();
  if (!load_picture(path, slot, err, sizeof err)) {
    strncpy(failed, path, sizeof failed - 1);
    pic_free(slot);
    if (!quiet) message(err);
    else set_status("The tracing picture couldn't be loaded (Trace > Load picture... again?)");
    return NULL;
  }
  failed[0] = 0;
  strncpy(slot->path, path, sizeof slot->path - 1);
  slot->used = ++pic_clock;
  set_status("");
  return slot;
}

/* ---- tables */

static long xs[MAX_TABLE], ys[MAX_TABLE];

static void fill_wt(WsTrace *wt, const TracePic *pic, WORD x0, WORD y0, long nx, long ny, int opacity, int under) {
  wt->img = &pic->img;
  wt->k = pic->k;
  wt->xs = xs;
  wt->ys = ys;
  wt->x0 = x0;
  wt->y0 = y0;
  wt->nx = nx;
  wt->ny = ny;
  wt->opacity = opacity;
  wt->under = under;
}

static int grid_tables(WsTrace *wt, const TracePic *pic, const TracePlacement *pl, WORD gx, WORD gy, WORD cw, WORD ch,
                       int w, int h, int opacity, int under) {
  long nx = (long)w * cw, ny = (long)h * ch;
  if (nx > MAX_TABLE) nx = MAX_TABLE;
  if (ny > MAX_TABLE) ny = MAX_TABLE;
  c64_trace_axis(pl->tx, pl->tw, pl->scale_x, pl->sx, pl->sw, 0, (double)cw, nx, xs);
  c64_trace_axis(pl->ty, pl->th, pl->scale_y, pl->sy, pl->sh, 0, (double)ch, ny, ys);
  fill_wt(wt, pic, gx, gy, nx, ny, opacity, under);
  return 1;
}

/* The asset's entry (image set) or 0. */
static int entry_of(const char *id, TraceEntry *e) {
  JNode *d = the_doc();
  memset(e, 0, sizeof *e);
  c64_trace_defaults(&e->settings);
  return d && id && id[0] && c64_trace_entry_get(d, id, e);
}

int trace_grid(WsTrace *wt, const TraceTarget *t, WORD gx, WORD gy, WORD cw, WORD ch, int w, int h) {
  TraceEntry e;
  TracePic *pic;
  TracePlacement pl;
  int r = 0;
  if (!entry_of(t->id, &e)) return 0;
  if (e.settings.visible && (pic = picture(e.image, 1)) != NULL) {
    c64_trace_place(pic->full_w, pic->full_h, t->w, t->h, &e.settings, &pl);
    r = grid_tables(wt, pic, &pl, gx, gy, cw, ch, w, h, e.settings.opacity, e.settings.under);
  }
  c64_trace_entry_free(&e);
  return r;
}

int trace_map_view(WsTrace *wt, const TraceTarget *t, WORD x0, WORD y0, WORD cell_w, WORD cell_h, WORD pitch_x,
                   WORD pitch_y, long vx, long vy, int cols, int rows) {
  TraceEntry e;
  TracePic *pic;
  TracePlacement pl;
  long i, nx = (long)cols * pitch_x, ny = (long)rows * pitch_y;
  int r = 0;
  if (!entry_of(t->id, &e)) return 0;
  if (nx > MAX_TABLE) nx = MAX_TABLE;
  if (ny > MAX_TABLE) ny = MAX_TABLE;
  if (e.settings.visible && (pic = picture(e.image, 1)) != NULL) {
    c64_trace_place(pic->full_w, pic->full_h, t->w, t->h, &e.settings, &pl);
    for (i = 0; i < nx; i++) {
      long cell = i / pitch_x, within = i % pitch_x;
      xs[i] = within >= cell_w ? -1
                               : c64_trace_sample((double)((vx + cell) * 8) + ((double)within + 0.5) * 8.0 / cell_w,
                                                  pl.tx, pl.tw, pl.scale_x, pl.sx, pl.sw);
    }
    for (i = 0; i < ny; i++) {
      long cell = i / pitch_y, within = i % pitch_y;
      ys[i] = within >= cell_h ? -1
                               : c64_trace_sample((double)((vy + cell) * 8) + ((double)within + 0.5) * 8.0 / cell_h,
                                                  pl.ty, pl.th, pl.scale_y, pl.sy, pl.sh);
    }
    fill_wt(wt, pic, x0, y0, nx, ny, e.settings.opacity, e.settings.under);
    r = 1;
  }
  c64_trace_entry_free(&e);
  return r;
}

int trace_map_scaled(WsTrace *wt, const TraceTarget *t, WORD x0, WORD y0, long nx, long ny) {
  TraceEntry e;
  TracePic *pic;
  TracePlacement pl;
  long i;
  int r = 0;
  if (nx < 1 || ny < 1 || !entry_of(t->id, &e)) return 0;
  if (nx > MAX_TABLE) nx = MAX_TABLE;
  if (ny > MAX_TABLE) ny = MAX_TABLE;
  if (e.settings.visible && (pic = picture(e.image, 1)) != NULL) {
    c64_trace_place(pic->full_w, pic->full_h, t->w, t->h, &e.settings, &pl);
    for (i = 0; i < nx; i++)
      xs[i] = c64_trace_sample(((double)i + 0.5) * t->w / nx, pl.tx, pl.tw, pl.scale_x, pl.sx, pl.sw);
    for (i = 0; i < ny; i++)
      ys[i] = c64_trace_sample(((double)i + 0.5) * t->h / ny, pl.ty, pl.th, pl.scale_y, pl.sy, pl.sh);
    fill_wt(wt, pic, x0, y0, nx, ny, e.settings.opacity, e.settings.under);
    r = 1;
  }
  c64_trace_entry_free(&e);
  return r;
}

/* ---- the Trace menu */

static int choose_picture(char *path) {
  struct Library *AslBase = OpenLibrary((STRPTR) "asl.library", 38);
  struct FileRequester *fr;
  static char drawer[PATH_MAX_LEN];
  int ok = 0;
  if (!AslBase) {
    message("This needs asl.library 38 or newer.");
    return 0;
  }
  if (!drawer[0]) strcpy(drawer, app.prefs.projects_dir);
  fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_Screen, (ULONG)app.scr, ASLFR_TitleText,
                           (ULONG) "Tracing picture (ILBM, or any picture datatype)", ASLFR_InitialDrawer,
                           (ULONG)drawer, ASLFR_RejectIcons, TRUE, TAG_END);
  if (fr && AslRequest(fr, NULL) && fr->fr_File[0]) {
    strncpy(drawer, (const char *)fr->fr_Drawer, PATH_MAX_LEN - 1);
    strncpy(path, drawer, PATH_MAX_LEN - 1);
    path[PATH_MAX_LEN - 1] = 0;
    AddPart((STRPTR)path, fr->fr_File, PATH_MAX_LEN);
    ok = 1;
  }
  if (fr) FreeAslRequest(fr);
  CloseLibrary(AslBase);
  return ok;
}

static void put_entry(const char *id, const TraceEntry *e) {
  JNode *d = the_doc();
  if (!d || !c64_trace_entry_put(d, id, e)) {
    message("Not enough memory to keep the tracing settings.");
    return;
  }
  doc_save();
}

/* "a b c ..." into up to n longs; the count read. */
static int read_longs(const char *s, long *out, int n) {
  int k = 0;
  char *end;
  while (k < n) {
    long v = strtol(s, &end, 10);
    if (end == s) break;
    out[k++] = v;
    s = end;
    while (*s == ' ' || *s == ',') s++;
  }
  return *s ? -1 : k;
}

static void size_status(const TracePic *pic, const TraceTarget *t, const TraceSettings *s) {
  long w, h, wider, taller;
  char text[128];
  c64_trace_size_check(pic->full_w, pic->full_h, t->w, t->h, s->crop, &w, &h, &wider, &taller);
  if (!wider && !taller) {
    snprintf(text, sizeof text, "The picture is %ld x %ld, the same as the %s.", w, h, t->h == 21 ? "sprite" : "screen");
  } else {
    snprintf(text, sizeof text, "The picture is %ld x %ld, the %s %ld x %ld: crop, size or place it to line up.", w,
             h, t->h == 21 && t->w == 24 ? "sprite" : "screen", t->w, t->h);
  }
  set_status(text);
}

int trace_menu(int id, const TraceTarget *t) {
  TraceEntry e;
  int has = entry_of(t->id, &e), changed = 1;
  char path[PATH_MAX_LEN], buf[64];
  long v[4];
  if (id == M_TR_LOAD) {
    TracePic *pic;
    if (!pro_gate("Tracing paper")) {
      if (has) c64_trace_entry_free(&e);
      return 0;
    }
    if (!choose_picture(path)) {
      if (has) c64_trace_entry_free(&e);
      return 0;
    }
    if (!(pic = picture(path, 0))) {
      if (has) c64_trace_entry_free(&e);
      return 0;
    }
    /* a new picture keeps the old settings, so the next section of a
       reference lines up the same way */
    if (has) free(e.image);
    e.image = path;
    e.settings.visible = 1;
    put_entry(t->id, &e);
    size_status(pic, t, &e.settings);
    e.image = NULL;
    trace_menus_update();
    return 1;
  }
  if (!has) {
    set_status("No tracing picture: Trace > Load picture... first.");
    return 0;
  }
  switch (id) {
    case M_TR_REMOVE:
      free(e.image);
      e.image = NULL;
      put_entry(t->id, &e);
      set_status("Tracing picture removed.");
      break;
    case M_TR_SHOW: e.settings.visible = !e.settings.visible; break;
    case M_TR_UNDER: e.settings.under = !e.settings.under; break;
    case M_TR_OP25: e.settings.opacity = 25; break;
    case M_TR_OP50: e.settings.opacity = 50; break;
    case M_TR_OP75: e.settings.opacity = 75; break;
    case M_TR_OP100: e.settings.opacity = 100; break;
    case M_TR_SIZE_CUSTOM:
      snprintf(buf, sizeof buf, "%ld", e.settings.custom_percent);
      if (!prompt_text("Custom size", "Size in percent (100 = picture pixel per C64 pixel)", buf, sizeof buf, 0) ||
          read_longs(buf, v, 1) != 1 || v[0] < 1 || v[0] > 10000) {
        changed = 0;
        break;
      }
      e.settings.size = TS_CUSTOM;
      e.settings.custom_percent = v[0];
      break;
    case M_TR_NUDGE:
      snprintf(buf, sizeof buf, "%ld %ld", e.settings.nudge_x, e.settings.nudge_y);
      if (!prompt_text("Nudge", "Move by x y C64 pixels (Alt+cursor keys too)", buf, sizeof buf, 0) ||
          read_longs(buf, v, 2) != 2) {
        changed = 0;
        break;
      }
      e.settings.nudge_x = v[0];
      e.settings.nudge_y = v[1];
      break;
    case M_TR_CROP:
      snprintf(buf, sizeof buf, "%ld %ld %ld %ld", e.settings.crop.top, e.settings.crop.bottom, e.settings.crop.left,
               e.settings.crop.right);
      if (!prompt_text("Crop", "Picture pixels off the top, bottom, left and right", buf, sizeof buf, 0) ||
          read_longs(buf, v, 4) != 4 || v[0] < 0 || v[1] < 0 || v[2] < 0 || v[3] < 0) {
        changed = 0;
        break;
      }
      e.settings.crop.top = v[0];
      e.settings.crop.bottom = v[1];
      e.settings.crop.left = v[2];
      e.settings.crop.right = v[3];
      break;
    case M_TR_RESET: {
      int vis = e.settings.visible, under = e.settings.under, op = e.settings.opacity;
      c64_trace_defaults(&e.settings);
      e.settings.visible = vis;
      e.settings.under = under;
      e.settings.opacity = op;
      break;
    }
    default:
      if (id >= M_TR_SIZE_ONE && id < M_TR_SIZE_CUSTOM) {
        e.settings.size = (TraceSize)(id - M_TR_SIZE_ONE);
      } else if (id >= M_TR_ANCHOR && id < M_TR_ANCHOR + 9) {
        e.settings.anchor = id - M_TR_ANCHOR;
        e.settings.nudge_x = e.settings.nudge_y = 0;
      } else {
        changed = 0;
      }
  }
  if (changed && e.image) {
    TracePic *pic;
    put_entry(t->id, &e);
    if (id == M_TR_CROP && (pic = picture(e.image, 1)) != NULL) size_status(pic, t, &e.settings);
  }
  c64_trace_entry_free(&e);
  trace_menus_update();
  return changed;
}

int trace_key(UWORD raw, UWORD qual, const TraceTarget *t) {
  TraceEntry e;
  long step = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? 8 : 1;
  char text[64];
  if (!(qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) || raw < 0x4c || raw > 0x4f) return 0;
  if (!entry_of(t->id, &e)) {
    set_status("No tracing picture: Trace > Load picture... first.");
    return 0;
  }
  if (raw == 0x4f) e.settings.nudge_x -= step;
  if (raw == 0x4e) e.settings.nudge_x += step;
  if (raw == 0x4c) e.settings.nudge_y -= step;
  if (raw == 0x4d) e.settings.nudge_y += step;
  e.settings.visible = 1;
  put_entry(t->id, &e);
  snprintf(text, sizeof text, "Tracing nudged to %ld, %ld (Shift: 8 at a time).", e.settings.nudge_x,
           e.settings.nudge_y);
  set_status(text);
  c64_trace_entry_free(&e);
  return 1;
}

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

void trace_pin_brush(const JNode *map, int ecm, long bw, long bh, const uint16_t *cells, long x, long y) {
  CharTracePrefs p;
  const JNode *cs = c64_map_charset(app.project, map);
  long *pinned = malloc((size_t)(bw * bh) * sizeof *pinned);
  size_t n = 0;
  char text[96];
  if (!cs || !pinned) {
    free(pinned);
    return;
  }
  char_prefs(cs, &p);
  if (c64_char_pin_brush(&p, map, bw, bh, cells, x, y, ecm, pinned, &n)) {
    char_prefs_put(cs, &p);
    snprintf(text, sizeof text, "%lu char%s pinned to these cells for tracing.", (unsigned long)n,
             n == 1 ? "" : "s");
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

void trace_char_sources(CharTrace *ct, const JNode *cs, long ch, int ecm) {
  JNode *maps[64];
  size_t n;
  CharTracePrefs p;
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

int trace_char_grid(WsTrace *wt, const CharTrace *ct, const JNode *cs, WORD gx, WORD gy, WORD cw, WORD ch) {
  CharTracePrefs p;
  const CharTraceSpot *s;
  JNode *map;
  TraceEntry e;
  TracePic *pic;
  TracePlacement pl;
  int r = 0;
  if (!ct->n || !cs) return 0;
  s = &ct->spots[ct->index];
  map = map_by_id(s->map_id);
  if (!map || !entry_of(s->map_id, &e)) return 0;
  char_prefs(cs, &p);
  if (p.visible && (pic = picture(e.image, 1)) != NULL) {
    c64_trace_place(pic->full_w, pic->full_h, c64_map_width(map) * 8, c64_map_height(map) * 8, &e.settings, &pl);
    c64_trace_shift_to_cell(&pl, s->x, s->y);
    r = grid_tables(wt, pic, &pl, gx, gy, cw, ch, 8, 8, p.opacity, p.under);
  }
  c64_char_trace_free(&p);
  c64_trace_entry_free(&e);
  return r;
}

int trace_char_under(const JNode *cs) {
  CharTracePrefs p;
  int under;
  char_prefs(cs, &p);
  under = p.under;
  c64_char_trace_free(&p);
  return under;
}

void trace_char_status(const CharTrace *ct, char *out, size_t size) {
  const CharTraceSpot *s;
  JNode *map;
  char name[64];
  *out = 0;
  if (!ct->n) return;
  s = &ct->spots[ct->index];
  map = map_by_id(s->map_id);
  if (!map) return;
  {
    const char *nm = c64_text(map, "name", NULL);
    if (!nm) nm = "";
    c64_to_latin1(nm, strlen(nm), name, sizeof name, 0);
  }
  snprintf(out, size, "Traced from %s (%ld, %ld), %lu of %lu%s. Alt+cursor: another cell.", name, s->x, s->y,
           (unsigned long)ct->index + 1, (unsigned long)ct->n, s->pinned ? ", pinned" : "");
}

int trace_char_menu(int id, CharTrace *ct, const JNode *cs, long ch) {
  CharTracePrefs p;
  int changed = 1;
  if (!cs) return 0;
  char_prefs(cs, &p);
  switch (id) {
    case M_TR_SHOW: p.visible = !p.visible; break;
    case M_TR_UNDER: p.under = !p.under; break;
    case M_TR_OP25: p.opacity = 25; break;
    case M_TR_OP50: p.opacity = 50; break;
    case M_TR_OP75: p.opacity = 75; break;
    case M_TR_OP100: p.opacity = 100; break;
    case M_TR_NEXT:
    case M_TR_PREV:
      c64_char_trace_free(&p);
      return trace_char_key(id == M_TR_NEXT ? 0x4e : 0x4f, IEQUALIFIER_LALT, ct);
    case M_TR_PIN:
      if (ct->n && ct->spots[ct->index].pinned) {
        c64_char_set_pin(&p, ch, NULL, 0, 0);
        set_status("Unpinned.");
      } else if (ct->n) {
        const CharTraceSpot *s = &ct->spots[ct->index];
        if (!c64_char_set_pin(&p, ch, s->map_id, s->x, s->y)) changed = 0;
        else set_status("Pinned: this char is traced from this cell first.");
      } else {
        set_status("Nothing to pin: no screen with a tracing picture uses this char.");
        changed = 0;
      }
      break;
    default:
      set_status("On the Character Worksheet, the picture is the screen's: load it on the Screen Worksheet.");
      changed = 0;
  }
  if (changed) char_prefs_put(cs, &p);
  c64_char_trace_free(&p);
  trace_menus_update();
  return changed;
}

int trace_char_key(UWORD raw, UWORD qual, CharTrace *ct) {
  if (!(qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) || (raw != 0x4e && raw != 0x4f)) return 0;
  if (!ct->n) {
    set_status("No screen with a tracing picture uses this char.");
    return 0;
  }
  ct->index = (ct->index + (raw == 0x4e ? 1 : ct->n - 1)) % ct->n;
  return 1;
}

/* ---- menu ticks */

static void tick(struct MenuItem *it, int on) {
  if (!it) return;
  if (on) it->Flags |= CHECKED;
  else it->Flags &= ~CHECKED;
}

static void enable(int item, int on) {
  if (on) OnMenu(app.win, FULLMENUNUM(MENU_TRACE, item, NOSUB));
  else OffMenu(app.win, FULLMENUNUM(MENU_TRACE, item, NOSUB));
}

/* The asset the page shows: set by the pages before updating menus. */
static TraceTarget menu_target;
static const JNode *menu_cs;
static int menu_pinned;

void trace_menu_target(const TraceTarget *t, const JNode *cs, int pinned) {
  if (t) menu_target = *t;
  else menu_target.id = NULL;
  menu_cs = cs;
  menu_pinned = pinned;
}

void trace_menus_update(void) {
  int sheet = app.project && (app.page == PAGE_SPRITES || app.page == PAGE_MAP) && menu_target.id;
  int chars = app.project && app.page == PAGE_CHARS && menu_cs;
  TraceEntry e;
  CharTracePrefs p;
  int has = sheet && entry_of(menu_target.id, &e), i, op = 50, size = -1, anchor = -1, vis = 0, under = 0;
  if (!app.win || !app.menus) {
    if (has) c64_trace_entry_free(&e);
    return;
  }
  if (has) {
    op = e.settings.opacity;
    size = e.settings.size;
    anchor = e.settings.anchor;
    vis = e.settings.visible;
    under = e.settings.under;
    c64_trace_entry_free(&e);
  } else if (chars) {
    char_prefs(menu_cs, &p);
    op = p.opacity;
    vis = p.visible;
    under = p.under;
    c64_char_trace_free(&p);
  }
  ClearMenuStrip(app.win);
  tick(ItemAddress(app.menus, FULLMENUNUM(MENU_TRACE, ITEM_TR_SHOW, NOSUB)), vis);
  tick(ItemAddress(app.menus, FULLMENUNUM(MENU_TRACE, ITEM_TR_UNDER, NOSUB)), under);
  for (i = 0; i < 4; i++) tick(ItemAddress(app.menus, FULLMENUNUM(MENU_TRACE, ITEM_TR_OPACITY, i)), op == 25 * (i + 1));
  for (i = 0; i < 6; i++) tick(ItemAddress(app.menus, FULLMENUNUM(MENU_TRACE, ITEM_TR_SIZE, i)), size == i);
  for (i = 0; i < 9; i++) tick(ItemAddress(app.menus, FULLMENUNUM(MENU_TRACE, ITEM_TR_PLACE, i)), anchor == i);
  tick(ItemAddress(app.menus, FULLMENUNUM(MENU_TRACE, ITEM_TR_PIN, NOSUB)), chars && menu_pinned);
  ResetMenuStrip(app.win, app.menus);
  enable(ITEM_TR_LOAD, sheet);
  enable(ITEM_TR_REMOVE, has);
  enable(ITEM_TR_SHOW, has || chars);
  enable(ITEM_TR_UNDER, has || chars);
  enable(ITEM_TR_OPACITY, has || chars);
  enable(ITEM_TR_SIZE, has);
  enable(ITEM_TR_PLACE, has);
  enable(ITEM_TR_NUDGE, has);
  enable(ITEM_TR_CROP, has);
  enable(ITEM_TR_RESET, has);
  enable(ITEM_TR_NEXT, chars);
  enable(ITEM_TR_PREV, chars);
  enable(ITEM_TR_PIN, chars);
  enable(ITEM_TR_PIN_BRUSH, app.project && app.page == PAGE_MAP);
}
