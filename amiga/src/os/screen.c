/* The C64-Pad screen, its colours, the backdrop window and the menus. */
#include <graphics/displayinfo.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <intuition/screens.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <proto/asl.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <string.h>

#include "os/app.h"
#include "os/trace.h"
#include "os/ws.h"
#include "os/menu_ids.h"

static const uint32_t ui_rgb[UI_PEN_COUNT] = {
    0xe9e7df, /* desk */
    0x2b2b28, /* text */
    0xfdfcf8, /* paper */
    0x2e2c9b, /* primary (C64 blue) */
    0x66645e, /* muted */
    0x8f8d86, /* rule */
    0xc9c7bf, /* rule-soft */
    0xe0ded6, /* grid-minor */
    0x5f5d57, /* tab */
    0xd3d1c9, /* tab-inactive */
    0xeeedf8, /* accent (selected row) */
};

/* Settings > Dark mode: the app's dark theme (src/styles.css), the
   worksheet on a desk at night, with C64 light blue as the accent. */
static const uint32_t ui_rgb_dark[UI_PEN_COUNT] = {
    0x121210, /* desk */
    0xe8e6df, /* text */
    0x1f1e1b, /* paper */
    0x8b88f2, /* primary */
    0xa8a69e, /* muted */
    0x7b7972, /* rule */
    0x3b3a36, /* rule-soft */
    0x34332f, /* grid-minor */
    0xd3d1c9, /* tab */
    0x34332f, /* tab-inactive */
    0x2b2a52, /* accent (selected row) */
};

/* DrawInfo pens for Intuition and GadTools. */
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

static struct NewMenu new_menus[] = {
    {NM_TITLE, (STRPTR) "Project", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "New project", (STRPTR) "N", 0, 0, (APTR)M_NEW},
    {NM_ITEM, (STRPTR) "Open file...", (STRPTR) "O", 0, 0, (APTR)M_OPEN},
    {NM_ITEM, (STRPTR) "Save", (STRPTR) "S", 0, 0, (APTR)M_SAVE},
    {NM_ITEM, (STRPTR) "Save as...", (STRPTR) "A", 0, 0, (APTR)M_SAVE_AS},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) PRO_LABEL("Import CharPad project..."), NULL, 0, 0, (APTR)M_IMPORT_CTM},
    {NM_ITEM, (STRPTR) PRO_LABEL("Import Koala picture..."), NULL, 0, 0, (APTR)M_IMPORT_KOALA},
    {NM_ITEM, (STRPTR) "Export...", (STRPTR) "E", 0, 0, (APTR)M_EXPORT},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Name...", NULL, 0, 0, (APTR)M_PROJ_NAME},
    {NM_ITEM, (STRPTR) "Notes...", NULL, 0, 0, (APTR)M_PROJ_NOTES},
    {NM_ITEM, (STRPTR) "Palette", NULL, 0, 0, NULL},
    {NM_SUB, (STRPTR) "", NULL, CHECKIT, ~1L, (APTR)(M_PALETTE_0 + 0)},
    {NM_SUB, (STRPTR) "", NULL, CHECKIT, ~2L, (APTR)(M_PALETTE_0 + 1)},
    {NM_SUB, (STRPTR) "", NULL, CHECKIT, ~4L, (APTR)(M_PALETTE_0 + 2)},
    {NM_SUB, (STRPTR) "", NULL, CHECKIT, ~8L, (APTR)(M_PALETTE_0 + 3)},
    {NM_SUB, (STRPTR) "", NULL, CHECKIT, ~16L, (APTR)(M_PALETTE_0 + 4)},
    {NM_SUB, (STRPTR) "", NULL, CHECKIT, ~32L, (APTR)(M_PALETTE_0 + 5)},
    {NM_SUB, (STRPTR) "", NULL, CHECKIT, ~64L, (APTR)(M_PALETTE_0 + 6)},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Close project", (STRPTR) "W", 0, 0, (APTR)M_CLOSE},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "About...", NULL, 0, 0, (APTR)M_ABOUT},
    {NM_ITEM, (STRPTR) "Quit", (STRPTR) "Q", 0, 0, (APTR)M_QUIT},
    {NM_TITLE, (STRPTR) "Edit", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Undo", (STRPTR) "Z", 0, 0, (APTR)M_UNDO},
    {NM_ITEM, (STRPTR) "Redo", (STRPTR) "Y", 0, 0, (APTR)M_REDO},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Copy", (STRPTR) "C", 0, 0, (APTR)M_COPY},
    {NM_ITEM, (STRPTR) "Paste", (STRPTR) "V", 0, 0, (APTR)M_PASTE},
    {NM_TITLE, (STRPTR) "Sprite", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Add sprite", (STRPTR) "+", 0, 0, (APTR)M_SP_ADD},
    {NM_ITEM, (STRPTR) "Duplicate sprite", (STRPTR) "D", 0, 0, (APTR)M_SP_DUP},
    {NM_ITEM, (STRPTR) "Notes...", NULL, 0, 0, (APTR)M_SP_NOTES},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Add hi-res overlay", NULL, 0, 0, (APTR)M_SP_OVERLAY},
    {NM_ITEM, (STRPTR) "Overlay with sprite...", NULL, 0, 0, (APTR)M_SP_OVERLAY_WITH},
    {NM_ITEM, (STRPTR) "Separate overlay", NULL, 0, 0, (APTR)M_SP_SEPARATE},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Move left", (STRPTR) "[", 0, 0, (APTR)M_SP_LEFT},
    {NM_ITEM, (STRPTR) "Move right", (STRPTR) "]", 0, 0, (APTR)M_SP_RIGHT},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Delete sprite", NULL, 0, 0, (APTR)M_SP_DELETE},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "New sprite set", NULL, 0, 0, (APTR)M_SET_NEW},
    {NM_ITEM, (STRPTR) "Duplicate sprite set", NULL, 0, 0, (APTR)M_SET_DUP},
    {NM_ITEM, (STRPTR) "Rename sprite set...", NULL, 0, 0, (APTR)M_SET_RENAME},
    {NM_ITEM, (STRPTR) "Delete sprite set...", NULL, 0, 0, (APTR)M_SET_DELETE},
    {NM_TITLE, (STRPTR) "Chars", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Swap with...", (STRPTR) "S", 0, 0, (APTR)M_CH_SWAP},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Attribute...", NULL, 0, 0, (APTR)M_CH_ATTRIBUTE},
    {NM_ITEM, (STRPTR) "Name attribute...", NULL, 0, 0, (APTR)M_CH_NAME_ATTRIBUTE},
    {NM_ITEM, (STRPTR) "Show attributes", NULL, CHECKIT | MENUTOGGLE, 0, (APTR)M_CH_SHOW_ATTRIBUTES},
    {NM_TITLE, (STRPTR) "Charset", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Mode: Hires", NULL, 0, 0, (APTR)M_CS_HIRES},
    {NM_ITEM, (STRPTR) "Mode: Multicolour", NULL, 0, 0, (APTR)M_CS_MULTICOLOR},
    {NM_ITEM, (STRPTR) "Mode: ECM", NULL, 0, 0, (APTR)M_CS_ECM},
    {NM_ITEM, (STRPTR) "Mode: Multicolour bitmap", NULL, 0, 0, (APTR)M_CS_BITMAP},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) PRO_LABEL("Add 256 tiles"), NULL, 0, 0, (APTR)M_CS_ADD_TILES},
    {NM_ITEM, (STRPTR) "Trim empty tiles", NULL, 0, 0, (APTR)M_CS_TRIM_TILES},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Load PETSCII: upper case + graphics...", NULL, 0, 0, (APTR)M_CH_PETSCII_UPPER},
    {NM_ITEM, (STRPTR) "Load PETSCII: lower + upper case...", NULL, 0, 0, (APTR)M_CH_PETSCII_LOWER},
    {NM_ITEM, (STRPTR) "Clear all characters...", NULL, 0, 0, (APTR)M_CH_CLEAR_ALL},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "New charset...", NULL, 0, 0, (APTR)M_CS_NEW},
    {NM_ITEM, (STRPTR) "Duplicate charset", NULL, 0, 0, (APTR)M_CS_DUP},
    {NM_ITEM, (STRPTR) "Rename charset...", NULL, 0, 0, (APTR)M_CS_RENAME},
    {NM_ITEM, (STRPTR) "Delete charset...", NULL, 0, 0, (APTR)M_CS_DELETE},
    {NM_TITLE, (STRPTR) "Screen", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "New screen...", NULL, 0, 0, (APTR)M_MAP_NEW},
    {NM_ITEM, (STRPTR) "Duplicate screen", NULL, 0, 0, (APTR)M_MAP_DUP},
    {NM_ITEM, (STRPTR) "Rename screen...", NULL, 0, 0, (APTR)M_MAP_RENAME},
    {NM_ITEM, (STRPTR) "Delete screen...", NULL, 0, 0, (APTR)M_MAP_DELETE},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Resize screen...", NULL, 0, 0, (APTR)M_MAP_RESIZE},
    {NM_ITEM, (STRPTR) "Switch charset...", NULL, 0, 0, (APTR)M_MAP_SWITCH},
    {NM_ITEM, (STRPTR) "Use brush as blank char", NULL, 0, 0, (APTR)M_MAP_BLANK},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Selection as brush (B)", NULL, 0, 0, (APTR)M_MAP_SEL_BRUSH},
    {NM_ITEM, (STRPTR) "Clear selection (Del)", NULL, 0, 0, (APTR)M_MAP_SEL_CLEAR},
    {NM_ITEM, (STRPTR) "Drop selected rows", NULL, 0, 0, (APTR)M_MAP_SEL_DROP},
    {NM_ITEM, (STRPTR) "Insert rows at selection", NULL, 0, 0, (APTR)M_MAP_SEL_INSERT},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Grid on/off (G)", NULL, 0, 0, (APTR)M_MAP_GRID},
    {NM_ITEM, (STRPTR) "Rulers on/off (R)", NULL, 0, 0, (APTR)M_MAP_RULERS},
    {NM_ITEM, (STRPTR) "Navigator (N)", NULL, 0, 0, (APTR)M_MAP_NAV},
    {NM_ITEM, (STRPTR) "Zoom in (+)", NULL, 0, 0, (APTR)M_MAP_ZOOM_IN},
    {NM_ITEM, (STRPTR) "Zoom out (-)", NULL, 0, 0, (APTR)M_MAP_ZOOM_OUT},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Next screen", NULL, 0, 0, (APTR)M_MAP_NEXT},
    {NM_TITLE, (STRPTR) "Trace", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) PRO_LABEL("Load picture..."), NULL, 0, 0, (APTR)M_TR_LOAD},
    {NM_ITEM, (STRPTR) "Remove picture", NULL, 0, 0, (APTR)M_TR_REMOVE},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Show tracing", NULL, CHECKIT | MENUTOGGLE, 0, (APTR)M_TR_SHOW},
    {NM_ITEM, (STRPTR) "Only under empty pixels", NULL, CHECKIT | MENUTOGGLE, 0, (APTR)M_TR_UNDER},
    {NM_ITEM, (STRPTR) "Opacity", NULL, 0, 0, NULL},
    {NM_SUB, (STRPTR) "25%", NULL, CHECKIT, 0xeL, (APTR)M_TR_OP25},
    {NM_SUB, (STRPTR) "50%", NULL, CHECKIT, 0xdL, (APTR)M_TR_OP50},
    {NM_SUB, (STRPTR) "75%", NULL, CHECKIT, 0xbL, (APTR)M_TR_OP75},
    {NM_SUB, (STRPTR) "100%", NULL, CHECKIT, 0x7L, (APTR)M_TR_OP100},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Size", NULL, 0, 0, NULL},
    {NM_SUB, (STRPTR) "Actual size", NULL, CHECKIT, 0x3eL, (APTR)M_TR_SIZE_ONE},
    {NM_SUB, (STRPTR) "Fit the width", NULL, CHECKIT, 0x3dL, (APTR)M_TR_SIZE_WIDTH},
    {NM_SUB, (STRPTR) "Fit the height", NULL, CHECKIT, 0x3bL, (APTR)M_TR_SIZE_HEIGHT},
    {NM_SUB, (STRPTR) "Fit inside", NULL, CHECKIT, 0x37L, (APTR)M_TR_SIZE_FIT},
    {NM_SUB, (STRPTR) "Stretch to fill", NULL, CHECKIT, 0x2fL, (APTR)M_TR_SIZE_STRETCH},
    {NM_SUB, (STRPTR) "Custom...", NULL, CHECKIT, 0x1fL, (APTR)M_TR_SIZE_CUSTOM},
    {NM_ITEM, (STRPTR) "Place", NULL, 0, 0, NULL},
    {NM_SUB, (STRPTR) "Top left", NULL, CHECKIT, 0x1feL, (APTR)M_TR_ANCHOR},
    {NM_SUB, (STRPTR) "Top", NULL, CHECKIT, 0x1fdL, (APTR)(M_TR_ANCHOR + 1)},
    {NM_SUB, (STRPTR) "Top right", NULL, CHECKIT, 0x1fbL, (APTR)(M_TR_ANCHOR + 2)},
    {NM_SUB, (STRPTR) "Left", NULL, CHECKIT, 0x1f7L, (APTR)(M_TR_ANCHOR + 3)},
    {NM_SUB, (STRPTR) "Centre", NULL, CHECKIT, 0x1efL, (APTR)(M_TR_ANCHOR + 4)},
    {NM_SUB, (STRPTR) "Right", NULL, CHECKIT, 0x1dfL, (APTR)(M_TR_ANCHOR + 5)},
    {NM_SUB, (STRPTR) "Bottom left", NULL, CHECKIT, 0x1bfL, (APTR)(M_TR_ANCHOR + 6)},
    {NM_SUB, (STRPTR) "Bottom", NULL, CHECKIT, 0x17fL, (APTR)(M_TR_ANCHOR + 7)},
    {NM_SUB, (STRPTR) "Bottom right", NULL, CHECKIT, 0xffL, (APTR)(M_TR_ANCHOR + 8)},
    {NM_ITEM, (STRPTR) "Nudge... (Alt+cursor)", NULL, 0, 0, (APTR)M_TR_NUDGE},
    {NM_ITEM, (STRPTR) "Crop...", NULL, 0, 0, (APTR)M_TR_CROP},
    {NM_ITEM, (STRPTR) "Reset placement", NULL, 0, 0, (APTR)M_TR_RESET},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Next cell (Alt+right)", NULL, 0, 0, (APTR)M_TR_NEXT},
    {NM_ITEM, (STRPTR) "Previous cell (Alt+left)", NULL, 0, 0, (APTR)M_TR_PREV},
    {NM_ITEM, (STRPTR) "Pin char to this cell", NULL, CHECKIT | MENUTOGGLE, 0, (APTR)M_TR_PIN},
    {NM_ITEM, (STRPTR) "Pin chars in the selection", NULL, 0, 0, (APTR)M_TR_PIN_BRUSH},
    {NM_TITLE, (STRPTR) "Settings", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Screen mode...", NULL, 0, 0, (APTR)M_SCREEN_MODE},
    {NM_ITEM, (STRPTR) "Projects drawer...", NULL, 0, 0, (APTR)M_DRAWER},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR) "Show thumbnails", (STRPTR) "T", CHECKIT | MENUTOGGLE, 0, (APTR)M_THUMBNAILS},
    {NM_ITEM, (STRPTR) "Autosave", NULL, CHECKIT | MENUTOGGLE, 0, (APTR)M_AUTOSAVE},
    {NM_ITEM, (STRPTR) "Save icons", NULL, CHECKIT | MENUTOGGLE, 0, (APTR)M_ICONS},
    {NM_ITEM, (STRPTR) "Dark mode", NULL, CHECKIT | MENUTOGGLE, 0, (APTR)M_DARK},
    {NM_END, NULL, NULL, 0, 0, NULL},
};

static void set_rgb(struct ViewPort *vp, ULONG pen, uint32_t rgb) {
  ULONG r = (rgb >> 16) & 0xff, g = (rgb >> 8) & 0xff, b = rgb & 0xff;
  SetRGB32(vp, pen, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL);
}

void screen_set_palette(const C64Palette *pal) {
  int i;
  app.pal = pal;
  if (!app.scr) return;
  for (i = 0; i < 16; i++) set_rgb(&app.scr->ViewPort, PEN_C64(i), pal->rgb[i]);
  palette_menu_update();
}

/* Menu titles, long and short (for low resolution screens). */
static const char *const titles[][2] = {{"Project", "File"}, {"Edit", "Edit"},
                                        {"Sprite", "Sprite"}, {"Chars", "Chars"},
                                        {"Charset", "Set"},   {"Screen", "Scrn"},
                                        {"Trace", "Trace"},   {"Settings", "Prefs"}};

static int make_menus(int short_titles) {
  struct NewMenu *nm;
  int t = 0;
  for (nm = new_menus; nm->nm_Type != NM_END; nm++) {
    if (nm->nm_Type == NM_TITLE && t < (int)(sizeof titles / sizeof titles[0]))
      nm->nm_Label = (STRPTR)titles[t++][short_titles];
  }
  if (app.vi) app.menus = CreateMenus(new_menus, TAG_END);
  if (app.menus && !LayoutMenus(app.menus, app.vi, GTMN_NewLookMenus, TRUE, TAG_END)) {
    FreeMenus(app.menus);
    app.menus = NULL;
  }
  return app.menus != NULL;
}

/* Whether the last menu title runs off the screen. */
static int menus_overflow(void) {
  struct Menu *m = app.menus;
  while (m && m->NextMenu) m = m->NextMenu;
  return m && m->LeftEdge + m->Width > app.scr->Width;
}

static struct Screen *try_screen(ULONG mode) {
  if (mode == (ULONG)INVALID_ID || ModeNotAvailable(mode)) return NULL;
  return OpenScreenTags(
      NULL, SA_DisplayID, mode, SA_Depth, SCREEN_DEPTH, SA_Width,
      STDSCREENWIDTH, SA_Height, STDSCREENHEIGHT, SA_Overscan, OSCAN_TEXT,
      SA_Title, (ULONG)APP_NAME, SA_Pens, (ULONG)screen_pens, SA_SysFont, 1,
      SA_Type, CUSTOMSCREEN, SA_Interleaved, TRUE, SA_AutoScroll, TRUE,
      TAG_END);
}

static ULONG workbench_mode(void) {
  ULONG mode = (ULONG)INVALID_ID;
  struct Screen *wb = LockPubScreen((STRPTR) "Workbench");
  if (wb) {
    mode = GetVPModeID(&wb->ViewPort);
    UnlockPubScreen(NULL, wb);
  }
  return mode;
}

/* The chosen mode, else the Workbench's, else PAL hires. */
static struct Screen *open_best_screen(void) {
  struct Screen *scr = NULL;
  if (app.prefs.has_screen_mode) {
    scr = try_screen(app.prefs.screen_mode);
    if (!scr) {
      app.prefs.has_screen_mode = 0;
      strcpy(app.status, "The chosen screen mode is not available here; using the Workbench's.");
    }
  }
  if (!scr) scr = try_screen(workbench_mode());
  if (!scr) scr = try_screen(PAL_MONITOR_ID | HIRES_KEY);
  if (!scr) scr = try_screen(NTSC_MONITOR_ID | HIRES_KEY);
  return scr;
}

/* How tall a pixel is compared with its width, from the display database. */
static void measure_aspect(void) {
  struct DisplayInfo di;
  ULONG mode = GetVPModeID(&app.scr->ViewPort);
  app.aspect_x100 = 100;
  if (mode != (ULONG)INVALID_ID &&
      GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof di, DTAG_DISP, mode) &&
      di.Resolution.x > 0 && di.Resolution.y > 0) {
    app.aspect_x100 = di.Resolution.y * 100 / di.Resolution.x;
  }
  if (app.aspect_x100 < 25) app.aspect_x100 = 25;
  if (app.aspect_x100 > 400) app.aspect_x100 = 400;
  app.tall = app.scr->Height >= 400;
}

int screen_open(void) {
  int i;
  /* bevels: lit edges lighter than the paper, shaded ones darker */
  screen_pens[SHINEPEN] = (UWORD)(app.prefs.dark ? PEN_RULE_SOFT : PEN_PAPER);
  screen_pens[SHADOWPEN] = (UWORD)(app.prefs.dark ? PEN_DESK : PEN_RULE);
  app.scr = open_best_screen();
  if (!app.scr) return 0;
  for (i = 0; i < UI_PEN_COUNT; i++)
    set_rgb(&app.scr->ViewPort, i, app.prefs.dark ? ui_rgb_dark[i] : ui_rgb[i]);
  /* tracing paper: greys, dark to light */
  for (i = 0; i < TRACE_LEVELS; i++) set_rgb(&app.scr->ViewPort, PEN_TRACE(i), 0x1c1c1c + 0x2a2a2a * (uint32_t)i);
  screen_set_palette(app.pal ? app.pal : c64_palette_find(NULL));

  app.win = OpenWindowTags(
      NULL, WA_CustomScreen, (ULONG)app.scr, WA_Left, 0, WA_Top,
      app.scr->BarHeight + 1, WA_Width, app.scr->Width, WA_Height,
      app.scr->Height - app.scr->BarHeight - 1, WA_Backdrop, TRUE,
      WA_Borderless, TRUE, WA_Activate, TRUE, WA_NewLookMenus, TRUE,
      WA_SmartRefresh, TRUE, WA_ReportMouse, TRUE,
      WA_IDCMP,
      IDCMP_MENUPICK | IDCMP_VANILLAKEY | IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS |
          IDCMP_MOUSEMOVE |
          IDCMP_INTUITICKS | IDCMP_GADGETUP | IDCMP_REFRESHWINDOW |
          STRINGIDCMP | CYCLEIDCMP,
      TAG_END);
  if (!app.win) {
    CloseScreen(app.scr);
    app.scr = NULL;
    return 0;
  }
  SetDrMd(app.win->RPort, JAM1);
  app.rmb_trapped = 0;
  measure_aspect();

  app.vi = GetVisualInfo(app.scr, TAG_END);
  {
    /* Settings > Show thumbnails and Autosave start ticked as the prefs say */
    struct NewMenu *nm;
    for (nm = new_menus; nm->nm_Type != NM_END; nm++) {
      int on;
      if (nm->nm_Type == NM_SUB && (ULONG)nm->nm_UserData >= M_PALETTE_0 &&
          (ULONG)nm->nm_UserData < M_PALETTE_0 + C64_PALETTE_COUNT) {
        /* Project > Palette: the names, and the project's ticked */
        const C64Palette *pal = &c64_palettes[(ULONG)nm->nm_UserData - M_PALETTE_0];
        nm->nm_Label = (STRPTR)pal->name;
        on = app.pal == pal;
      } else if ((ULONG)nm->nm_UserData == M_THUMBNAILS) on = thumbnails_on();
      else if ((ULONG)nm->nm_UserData == M_AUTOSAVE) on = app.prefs.autosave;
      else if ((ULONG)nm->nm_UserData == M_ICONS) on = app.prefs.icons;
      else if ((ULONG)nm->nm_UserData == M_DARK) on = app.prefs.dark;
      else continue;
      if (on) nm->nm_Flags |= CHECKED;
      else nm->nm_Flags &= ~CHECKED;
    }
  }
  if (make_menus(0) && menus_overflow()) {
    /* a narrow screen: shorter titles, so the last menus can be reached */
    FreeMenus(app.menus);
    app.menus = NULL;
    make_menus(1);
  }
  if (app.menus) SetMenuStrip(app.win, app.menus);
  menus_update();
  return 1;
}

void screen_close(void) {
  page_leave();
  ws_trace_free();
  if (app.win) {
    if (app.menus) ClearMenuStrip(app.win);
    CloseWindow(app.win);
    app.win = NULL;
  }
  if (app.menus) {
    FreeMenus(app.menus);
    app.menus = NULL;
  }
  if (app.vi) {
    FreeVisualInfo(app.vi);
    app.vi = NULL;
  }
  if (app.scr) {
    CloseScreen(app.scr);
    app.scr = NULL;
  }
}

int screen_reopen(void) {
  PageId page = app.page;
  screen_close();
  if (!screen_open()) return 0;
  page_show(page);
  return 1;
}

/* Project > Palette ticks the project's palette. */
void palette_menu_update(void) {
  int i;
  if (!app.win || !app.menus) return;
  ClearMenuStrip(app.win);
  for (i = 0; i < C64_PALETTE_COUNT; i++) {
    struct MenuItem *it = ItemAddress(app.menus, FULLMENUNUM(MENU_PROJECT, ITEM_PALETTE, i));
    if (!it) continue;
    if (app.pal == &c64_palettes[i]) it->Flags |= CHECKED;
    else it->Flags &= ~CHECKED;
  }
  ResetMenuStrip(app.win, app.menus);
}

void menus_update(void) {
  if (!app.win || !app.menus) return;
  trace_menu_target(NULL, NULL, 0);
  sprite_menus_update();
  char_menus_update();
  map_menus_update();
  trace_menus_update();
  {
    static const int need_project[] = {ITEM_SAVE,      ITEM_SAVE_AS,    ITEM_IMPORT_CTM, ITEM_IMPORT_KOALA,
                                       ITEM_PROJ_NAME, ITEM_PROJ_NOTES, ITEM_PALETTE,    ITEM_CLOSE};
    int i, sheet = app.page == PAGE_SPRITES || app.page == PAGE_CHARS || app.page == PAGE_MAP;
    palette_menu_update();
    for (i = 0; i < 8; i++) {
      if (app.project) OnMenu(app.win, FULLMENUNUM(MENU_PROJECT, need_project[i], NOSUB));
      else OffMenu(app.win, FULLMENUNUM(MENU_PROJECT, need_project[i], NOSUB));
    }
    if (app.project && sheet) OnMenu(app.win, FULLMENUNUM(MENU_PROJECT, ITEM_EXPORT, NOSUB));
    else OffMenu(app.win, FULLMENUNUM(MENU_PROJECT, ITEM_EXPORT, NOSUB));
  }
}

int ask(const char *text, const char *buttons) {
  struct EasyStruct es;
  es.es_StructSize = sizeof es;
  es.es_Flags = 0;
  es.es_Title = (STRPTR)APP_NAME;
  es.es_TextFormat = (STRPTR) "%s";
  es.es_GadgetFormat = (STRPTR)buttons;
  return (int)EasyRequest(app.win, &es, NULL, (ULONG)text);
}

void message(const char *text) { ask(text, "OK"); }

/* Settings > Screen mode...: the ASL requester, then reopen in that mode. */
void choose_screen_mode(void) {
  struct Library *AslBase = OpenLibrary((STRPTR) "asl.library", 38);
  struct ScreenModeRequester *req;
  ULONG old_mode = GetVPModeID(&app.scr->ViewPort);
  int had_mode = app.prefs.has_screen_mode;
  ULONG chosen;
  if (!AslBase) {
    message("Choosing a screen mode needs asl.library 38 or newer.");
    return;
  }
  req = AllocAslRequestTags(ASL_ScreenModeRequest, ASLSM_Screen, (ULONG)app.scr,
                            ASLSM_TitleText, (ULONG) "C64-Pad screen mode",
                            ASLSM_InitialDisplayID, old_mode,
                            /* 32 colours, no HAM or EHB */
                            ASLSM_PropertyFlags, 0, ASLSM_PropertyMask,
                            DIPF_IS_HAM | DIPF_IS_EXTRAHALFBRITE,
                            ASLSM_MinDepth, SCREEN_DEPTH, TAG_END);
  if (req && AslRequest(req, NULL)) {
    chosen = req->sm_DisplayID;
    FreeAslRequest(req);
    req = NULL;
    CloseLibrary(AslBase);
    AslBase = NULL;
    if (chosen != old_mode) {
      app.prefs.has_screen_mode = 1;
      app.prefs.screen_mode = chosen;
      if (!screen_reopen()) {
        app.prefs.has_screen_mode = had_mode;
        app.prefs.screen_mode = old_mode;
        if (!screen_reopen()) {
          app.quit = 1;
          return;
        }
        message("C64-Pad could not open a screen in that mode.");
        return;
      }
      prefs_save();
    }
  }
  if (req) FreeAslRequest(req);
  if (AslBase) CloseLibrary(AslBase);
}

void toggle_autosave(void) {
  struct MenuItem *it = app.menus ? ItemAddress(app.menus, FULLMENUNUM(MENU_SETTINGS, ITEM_AUTOSAVE, NOSUB)) : NULL;
  /* Intuition has ticked or unticked it already */
  if (it) app.prefs.autosave = (it->Flags & CHECKED) != 0;
  prefs_save();
  app.idle_ticks = 0;
  set_status(app.prefs.autosave ? "Autosave on: changes are saved a moment after you stop."
                                : "Autosave off: Project > Save (Amiga+S) saves.");
}

/* The theme's colours are the screen's own pens, but the bevels' light and
   shade (DrawInfo) are fixed when it opens: the screen opens again. */
void toggle_dark(void) {
  struct MenuItem *it = app.menus ? ItemAddress(app.menus, FULLMENUNUM(MENU_SETTINGS, ITEM_DARK, NOSUB)) : NULL;
  if (it) app.prefs.dark = (it->Flags & CHECKED) != 0;
  else app.prefs.dark = !app.prefs.dark;
  prefs_save();
  if (!screen_reopen()) app.quit = 1;
}

void toggle_icons(void) {
  struct MenuItem *it = app.menus ? ItemAddress(app.menus, FULLMENUNUM(MENU_SETTINGS, ITEM_ICONS, NOSUB)) : NULL;
  if (it) app.prefs.icons = (it->Flags & CHECKED) != 0;
  prefs_save();
  set_status(app.prefs.icons ? "Projects are saved with an icon, to open them from Workbench."
                             : "Projects are saved without icons.");
}

/* Thumbnails unless chosen otherwise: on any screen bigger than PAL lores
   (320x256), where the project page has room for more than one picture. */
int thumbnails_on(void) {
  if (app.prefs.thumbnails != PREFS_AUTO) return app.prefs.thumbnails;
  return app.scr && (long)app.scr->Width * app.scr->Height > 320L * 256;
}

void toggle_thumbnails(int from_menu) {
  struct MenuItem *it = app.menus ? ItemAddress(app.menus, FULLMENUNUM(MENU_SETTINGS, ITEM_THUMBNAILS, NOSUB)) : NULL;
  if (from_menu && it) {
    /* Intuition has ticked or unticked it already */
    app.prefs.thumbnails = (it->Flags & CHECKED) != 0;
  } else {
    app.prefs.thumbnails = !thumbnails_on();
    if (it) {
      ClearMenuStrip(app.win);
      if (app.prefs.thumbnails) it->Flags |= CHECKED;
      else it->Flags &= ~CHECKED;
      ResetMenuStrip(app.win, app.menus);
    }
  }
  prefs_save();
  if (app.page == PAGE_PROJECT) page_draw();
  set_status(app.prefs.thumbnails ? "Thumbnails on (T hides them)." : "Thumbnails off (T shows them).");
}
