/*
 * C64-Pad for AmigaOS 3.1+ (AGA).
 *
 * Phase 0: opens the C64-Pad screen in the Workbench's display mode with the
 * worksheet UI colours and the 16 C64 colours, shows the palette, and quits
 * from the menu (Amiga+Q) or Esc. It proves the build and deploy loop.
 */
#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <libraries/gadtools.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <string.h>

#include "core/palette.h"

#define APP_NAME "C64-Pad"
#define APP_VERSION "0.0.1"
#define APP_DATE "12.12.2026"

static const char version_tag[] __attribute__((used)) =
    "$VER: " APP_NAME " " APP_VERSION " (" APP_DATE ")";

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *GadToolsBase;

/* Worksheet colours from docs/DESIGN.md (light theme). */
enum {
  PEN_DESK,
  PEN_TEXT,
  PEN_PAPER,
  PEN_PRIMARY,
  PEN_MUTED,
  PEN_RULE,
  PEN_RULE_SOFT,
  PEN_GRID_MINOR,
  UI_PEN_COUNT
};
static const uint32_t ui_rgb[UI_PEN_COUNT] = {
    0xe9e7df, 0x2b2b28, 0xfdfcf8, 0x2e2c9b,
    0x66645e, 0x8f8d86, 0xc9c7bf, 0xe0ded6,
};

/* The 16 C64 colours live in pens 16-31 of the 32-colour (5-plane) screen. */
#define PEN_C64(n) (16 + (n))
#define SCREEN_DEPTH 5

/* DrawInfo pens for Intuition and GadTools (menus, requesters). */
static UWORD screen_pens[] = {
    PEN_TEXT,    /* DETAILPEN */
    PEN_PAPER,   /* BLOCKPEN */
    PEN_TEXT,    /* TEXTPEN */
    PEN_PAPER,   /* SHINEPEN */
    PEN_RULE,    /* SHADOWPEN */
    PEN_PRIMARY, /* FILLPEN */
    PEN_PAPER,   /* FILLTEXTPEN */
    PEN_DESK,    /* BACKGROUNDPEN */
    PEN_PRIMARY, /* HIGHLIGHTTEXTPEN */
    PEN_TEXT,    /* BARDETAILPEN */
    PEN_PAPER,   /* BARBLOCKPEN */
    PEN_RULE,    /* BARTRIMPEN */
    (UWORD)~0,
};

enum { MENU_ABOUT = 1, MENU_QUIT };

static struct NewMenu new_menus[] = {
    {NM_TITLE, (STRPTR) "Project", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "About...", NULL, 0, 0, (APTR)MENU_ABOUT},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Quit", (STRPTR) "Q", 0, 0, (APTR)MENU_QUIT},
    {NM_END, NULL, NULL, 0, 0, NULL},
};

static void show_message(struct Window *win, const char *text) {
  struct EasyStruct es = {sizeof(struct EasyStruct), 0, (STRPTR)APP_NAME,
                          (STRPTR)text, (STRPTR) "OK"};
  if (IntuitionBase) {
    EasyRequestArgs(win, &es, NULL, NULL);
  } else if (Output()) {
    PutStr((STRPTR)text);
    PutStr((STRPTR) "\n");
  }
}

static void set_rgb(struct ViewPort *vp, ULONG pen, uint32_t rgb) {
  ULONG r = (rgb >> 16) & 0xff, g = (rgb >> 8) & 0xff, b = rgb & 0xff;
  SetRGB32(vp, pen, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL);
}

/* Opens our screen in the Workbench's mode; PAL hires if that fails. */
static struct Screen *open_screen(void) {
  ULONG mode = (ULONG)INVALID_ID;
  struct Screen *wb = LockPubScreen((STRPTR) "Workbench");
  struct Screen *scr = NULL;

  if (wb) {
    mode = GetVPModeID(&wb->ViewPort);
    UnlockPubScreen(NULL, wb);
  }
  if (mode != (ULONG)INVALID_ID) {
    scr = OpenScreenTags(NULL, SA_DisplayID, mode, SA_Depth, SCREEN_DEPTH,
                         SA_Width, STDSCREENWIDTH, SA_Height, STDSCREENHEIGHT,
                         SA_Overscan, OSCAN_TEXT, SA_Title, (ULONG)APP_NAME,
                         SA_Pens, (ULONG)screen_pens, SA_SysFont, 1,
                         SA_Type, CUSTOMSCREEN, SA_Interleaved, TRUE,
                         SA_AutoScroll, TRUE, TAG_END);
  }
  if (!scr) {
    scr = OpenScreenTags(NULL, SA_DisplayID, PAL_MONITOR_ID | HIRES_KEY,
                         SA_Depth, SCREEN_DEPTH, SA_Width, STDSCREENWIDTH,
                         SA_Height, STDSCREENHEIGHT, SA_Overscan, OSCAN_TEXT,
                         SA_Title, (ULONG)APP_NAME, SA_Pens, (ULONG)screen_pens,
                         SA_SysFont, 1, SA_Type, CUSTOMSCREEN,
                         SA_Interleaved, TRUE, TAG_END);
  }
  return scr;
}

static void text_at(struct RastPort *rp, WORD x, WORD y, ULONG pen,
                    const char *s) {
  SetAPen(rp, pen);
  Move(rp, x, y + rp->TxBaseline);
  Text(rp, (STRPTR)s, strlen(s));
}

static void frame(struct RastPort *rp, WORD x0, WORD y0, WORD x1, WORD y1,
                  ULONG pen) {
  SetAPen(rp, pen);
  Move(rp, x0, y0);
  Draw(rp, x1, y0);
  Draw(rp, x1, y1);
  Draw(rp, x0, y1);
  Draw(rp, x0, y0);
}

/* Draws a paper sheet with a double-ruled title and the C64 palette. */
static void draw_sheet(struct Window *win, const C64Palette *pal) {
  struct RastPort *rp = win->RPort;
  WORD w = win->Width, h = win->Height;
  WORD th = rp->TxHeight;
  WORD sx0 = 8, sy0 = 4, sx1 = w - 9, sy1 = h - 5;
  WORD gx0, gy0, gx1, gy1, cw, ch, i;

  SetDrMd(rp, JAM1);
  SetAPen(rp, PEN_DESK);
  RectFill(rp, 0, 0, w - 1, h - 1);
  SetAPen(rp, PEN_PAPER);
  RectFill(rp, sx0, sy0, sx1, sy1);
  frame(rp, sx0, sy0, sx1, sy1, PEN_RULE);

  text_at(rp, sx0 + 8, sy0 + 4, PEN_TEXT, "C64-PAD  /  PALETTE WORKSHEET");
  SetAPen(rp, PEN_RULE);
  Move(rp, sx0 + 8, sy0 + th + 6);
  Draw(rp, sx1 - 8, sy0 + th + 6);
  Move(rp, sx0 + 8, sy0 + th + 8);
  Draw(rp, sx1 - 8, sy0 + th + 8);

  gx0 = sx0 + 8;
  gx1 = sx1 - 8;
  gy0 = sy0 + th + 14;
  gy1 = sy1 - th - 8;
  cw = (gx1 - gx0) / 4;
  ch = (gy1 - gy0) / 4;

  for (i = 0; i < 16; i++) {
    WORD cx = gx0 + (i % 4) * cw, cy = gy0 + (i / 4) * ch;
    WORD bx1 = cx + cw - 4, by1 = cy + ch - th - 6;
    char label[24];
    label[0] = (char)('0' + (i / 10));
    label[1] = (char)('0' + (i % 10));
    label[2] = ' ';
    strncpy(label + 3, c64_color_names[i], sizeof label - 4);
    label[sizeof label - 1] = 0;

    if (by1 > cy + 2) {
      SetAPen(rp, PEN_C64(i));
      RectFill(rp, cx, cy, bx1, by1);
      frame(rp, cx, cy, bx1, by1, PEN_RULE_SOFT);
    }
    text_at(rp, cx, by1 + 3, PEN_MUTED, label);
  }

  text_at(rp, sx0 + 8, sy1 - th - 3, PEN_MUTED, "Palette: ");
  text_at(rp, sx0 + 8 + TextLength(rp, (STRPTR) "Palette: ", 9), sy1 - th - 3,
          PEN_PRIMARY, pal->name);
  {
    const char *hint = "Esc or Amiga+Q quits";
    WORD tw = TextLength(rp, (STRPTR)hint, strlen(hint));
    text_at(rp, sx1 - 8 - tw, sy1 - th - 3, PEN_MUTED, hint);
  }
}

static int run(void) {
  struct Screen *scr;
  struct Window *win;
  APTR vi = NULL;
  struct Menu *menus = NULL;
  const C64Palette *pal = c64_palette_find(NULL);
  BOOL done = FALSE;
  int i;

  if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) {
    show_message(NULL, APP_NAME " needs an AGA Amiga (A1200, A4000 or CD32).");
    return RETURN_FAIL;
  }

  scr = open_screen();
  if (!scr) {
    show_message(NULL, "Could not open the " APP_NAME " screen.");
    return RETURN_FAIL;
  }
  for (i = 0; i < UI_PEN_COUNT; i++) set_rgb(&scr->ViewPort, i, ui_rgb[i]);
  for (i = 0; i < 16; i++) set_rgb(&scr->ViewPort, PEN_C64(i), pal->rgb[i]);

  win = OpenWindowTags(
      NULL, WA_CustomScreen, (ULONG)scr, WA_Left, 0, WA_Top,
      scr->BarHeight + 1, WA_Width, scr->Width, WA_Height,
      scr->Height - scr->BarHeight - 1, WA_Backdrop, TRUE, WA_Borderless,
      TRUE, WA_Activate, TRUE, WA_RMBTrap, FALSE, WA_NewLookMenus, TRUE,
      WA_IDCMP, IDCMP_MENUPICK | IDCMP_VANILLAKEY, TAG_END);
  if (!win) {
    CloseScreen(scr);
    show_message(NULL, "Could not open the " APP_NAME " window.");
    return RETURN_FAIL;
  }

  vi = GetVisualInfo(scr, TAG_END);
  if (vi) menus = CreateMenus(new_menus, TAG_END);
  if (menus && LayoutMenus(menus, vi, GTMN_NewLookMenus, TRUE, TAG_END)) {
    SetMenuStrip(win, menus);
  }

  draw_sheet(win, pal);

  while (!done) {
    struct IntuiMessage *msg;
    WaitPort(win->UserPort);
    while ((msg = (struct IntuiMessage *)GetMsg(win->UserPort))) {
      ULONG cls = msg->Class;
      UWORD code = msg->Code;
      ReplyMsg((struct Message *)msg);

      if (cls == IDCMP_VANILLAKEY && code == 27) done = TRUE;
      if (cls == IDCMP_MENUPICK) {
        while (code != MENUNULL && menus) {
          struct MenuItem *item = ItemAddress(menus, code);
          if (!item) break;
          switch ((ULONG)GTMENUITEM_USERDATA(item)) {
            case MENU_ABOUT:
              show_message(win, APP_NAME " " APP_VERSION "\n"
                                "Commodore 64 graphics editor\n"
                                "AmigaOS port, phase 0");
              break;
            case MENU_QUIT:
              done = TRUE;
              break;
          }
          code = item->NextSelect;
        }
      }
    }
  }

  ClearMenuStrip(win);
  if (menus) FreeMenus(menus);
  if (vi) FreeVisualInfo(vi);
  CloseWindow(win);
  CloseScreen(scr);
  return RETURN_OK;
}

int main(void) {
  int rc = RETURN_FAIL;

  IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR) "intuition.library", 39);
  GfxBase = (struct GfxBase *)OpenLibrary((STRPTR) "graphics.library", 39);
  GadToolsBase = OpenLibrary((STRPTR) "gadtools.library", 39);

  if (IntuitionBase && GfxBase && GadToolsBase) {
    rc = run();
  } else {
    if (IntuitionBase) {
      show_message(NULL, APP_NAME " needs AmigaOS 3.0 or newer.");
    } else if (Output()) {
      PutStr((STRPTR)APP_NAME " needs AmigaOS 3.0 or newer.\n");
    }
  }

  if (GadToolsBase) CloseLibrary(GadToolsBase);
  if (GfxBase) CloseLibrary((struct Library *)GfxBase);
  if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
  return rc;
}
