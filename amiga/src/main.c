/*
 * C64-Pad for AmigaOS 3.1+ (AGA): startup and the event loop.
 * See docs/PLAN.md, "Amiga Port", for what each phase adds.
 */
#include <devices/inputevent.h>
#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/dos.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <string.h>

#include "core/model.h"
#include "os/app.h"
#include "os/menu_ids.h"
#include "os/icons.h"
#include "os/pad.h"

static const char version_tag[] __attribute__((used)) =
    "$VER: " APP_NAME " " APP_VER " (" APP_DATE ") " APP_EDITION " " APP_VERSION;

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *GadToolsBase;

App app;

/* libnix's startup moves to a stack this big when it starts on a smaller
   one (4 KB from a default CLI or icon): the ASL requesters, EasyRequests
   and DOS calls under the export window need more than that. */
unsigned long __stack = 65536;

static void startup_message(const char *text) {
  if (IntuitionBase) {
    struct EasyStruct es = {sizeof(struct EasyStruct), 0, (STRPTR)APP_NAME,
                            (STRPTR)text, (STRPTR) "OK"};
    EasyRequestArgs(NULL, &es, NULL, NULL);
  } else if (Output()) {
    PutStr((STRPTR)text);
    PutStr((STRPTR) "\n");
  }
}

static void quit(void) {
  if (!project_flush()) return;
  app.quit = 1;
}

static void menu_pick(UWORD code) {
  struct MenuItem *item;
  if (code == MENUNULL || !app.menus) return;
  item = ItemAddress(app.menus, code);
  if (!item) return;
  /* One action per pick: some reopen the screen and its menus. */
  switch ((ULONG)GTMENUITEM_USERDATA(item)) {
    case M_NEW: project_new(); break;
    case M_OPEN: project_open_requester(); break;
    case M_SAVE:
      if (app.project && project_save_now()) set_status("Saved.");
      break;
    case M_SAVE_AS: project_save_as(); break;
    case M_EXPORT: export_dialog(); break;
    case M_IMPORT_CTM: import_file(0); break;
    case M_IMPORT_KOALA: import_file(1); break;
    case M_CLOSE: project_close(); break;
    case M_ABOUT:
      message(APP_NAME " " APP_EDITION " " APP_VERSION "\n"
              "by @hayesmaker64\n\n"
              "Cross platform C64 assets IDE.\n"
              "Edit sprites, charsets and screens\n\n"
              "Projects are .c64pad files, the same as on\n"
              "the tablet and desktop apps.");
      break;
    case M_QUIT: quit(); break;
    case M_SCREEN_MODE: choose_screen_mode(); break;
    case M_DRAWER: choose_projects_dir(); break;
    case M_THUMBNAILS: toggle_thumbnails(1); break;
    case M_AUTOSAVE: toggle_autosave(); break;
    case M_ICONS: toggle_icons(); break;
    case M_DARK: toggle_dark(); break;
    case M_PROJ_NAME: project_edit_name(); break;
    case M_PROJ_NOTES: project_edit_notes(); break;
    default:
      if ((ULONG)GTMENUITEM_USERDATA(item) >= M_PALETTE_0 &&
          (ULONG)GTMENUITEM_USERDATA(item) < M_PALETTE_0 + C64_PALETTE_COUNT) {
        project_choose_palette((int)((ULONG)GTMENUITEM_USERDATA(item) - M_PALETTE_0));
        break;
      }
      if (app.page == PAGE_SPRITES) sprite_page_menu((int)(ULONG)GTMENUITEM_USERDATA(item));
      else if (app.page == PAGE_CHARS) char_page_menu((int)(ULONG)GTMENUITEM_USERDATA(item));
      else if (app.page == PAGE_MAP) map_page_menu((int)(ULONG)GTMENUITEM_USERDATA(item));
      else if ((int)(ULONG)GTMENUITEM_USERDATA(item) == M_CS_NEW) char_new_charset();
      else if ((int)(ULONG)GTMENUITEM_USERDATA(item) == M_MAP_NEW) map_new_map();
  }
}

static void run(void) {
  while (!app.quit && app.win) {
    struct Window *win = app.win;
    struct IntuiMessage *msg;
    /* Mouse moves still queued behind one another are stale: only the last
       is handled (strokes join the points up), so drawing never lags. */
    int moved = 0;
    WORD move_x = 0, move_y = 0;
    {
      ULONG pad = pad_signal(), got = Wait((1UL << win->UserPort->mp_SigBit) | pad);
      if (got & pad) pad_tick();
      if (app.quit || app.win != win) continue;
    }
    while (!app.quit && app.win == win) {
      ULONG cls, secs, micros;
      UWORD code, qual;
      WORD mx, my;
      APTR iaddr;
      msg = GT_GetIMsg(win->UserPort);
      if (!msg) {
        if (!moved) break;
        moved = 0;
        page_move(move_x, move_y);
        continue;
      }
      cls = msg->Class;
      secs = msg->Seconds;
      micros = msg->Micros;
      code = msg->Code;
      qual = msg->Qualifier;
      mx = msg->MouseX;
      my = msg->MouseY;
      iaddr = msg->IAddress;
      GT_ReplyIMsg(msg);
      if (cls == IDCMP_MOUSEMOVE) {
        moved = 1;
        move_x = mx;
        move_y = my;
        continue;
      }
      if (moved && cls != IDCMP_INTUITICKS) {
        moved = 0;
        page_move(move_x, move_y);
        if (app.quit || app.win != win) break;
      }

      switch (cls) {
        case IDCMP_MENUPICK: menu_pick(code); break;
        case IDCMP_MOUSEBUTTONS: page_button(code, mx, my, secs, micros); break;
        case IDCMP_RAWKEY:
          if (!(code & IECODE_UP_PREFIX)) page_key(code, qual);
          break;
        case IDCMP_VANILLAKEY:
          if (code == 27) {
            if (app.page == PAGE_CHARS && char_page_escape()) break;
            if (app.page == PAGE_SPRITES && sprite_page_escape()) break;
            if (app.page == PAGE_MAP && map_page_escape()) break;
            if (app.page == PAGE_SPRITES || app.page == PAGE_CHARS || app.page == PAGE_MAP)
              page_show(PAGE_PROJECT);
            else if (app.page == PAGE_PROJECT) show_projects();
            else quit();
          } else if (code == 13) {
            page_key(0x44, qual);
          } else if (app.page == PAGE_SPRITES) {
            sprite_page_vanilla(code, qual);
          } else if (app.page == PAGE_CHARS) {
            char_page_vanilla(code, qual);
          } else if (app.page == PAGE_MAP) {
            map_page_vanilla(code, qual);
          } else if (app.page == PAGE_PROJECT && (code == 't' || code == 'T')) {
            toggle_thumbnails(0);
          }
          break;
        case IDCMP_GADGETUP: page_gadget((struct Gadget *)iaddr, code); break;
        case IDCMP_INTUITICKS: page_tick(); break;
        case IDCMP_REFRESHWINDOW:
          GT_BeginRefresh(win);
          GT_EndRefresh(win, TRUE);
          break;
      }
    }
  }
}

int main(int argc, char **argv) {
  int rc = RETURN_FAIL;
  char start[PATH_MAX_LEN];

  IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR) "intuition.library", 39);
  GfxBase = (struct GfxBase *)OpenLibrary((STRPTR) "graphics.library", 39);
  GadToolsBase = OpenLibrary((STRPTR) "gadtools.library", 39);

  if (!IntuitionBase || !GfxBase || !GadToolsBase) {
    startup_message(APP_NAME " needs AmigaOS 3.0 or newer.");
  } else if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) {
    startup_message(APP_NAME " needs an AGA Amiga (A1200, A4000 or CD32).");
  } else {
    c64_seed_ids(random_seed());
    prefs_load();
    app.pal = c64_palette_find(NULL);
    app.click_row = -1;
    {
      /* undo may use an eighth of the free memory, 64 KB to 1 MB */
      ULONG budget = AvailMem(MEMF_ANY) / 8;
      if (budget < 65536) budget = 65536;
      if (budget > 1048576) budget = 1048576;
      undo_init(&app.undo, budget, UNDO_DEFAULT_LIMIT);
    }
    sprite_view_reset();
    char_view_reset();
    if (!screen_open()) {
      startup_message("Could not open the " APP_NAME " screen.");
    } else {
      splash_begin();
      if (!projects_dir_ensure()) {
        message("Could not find or make the projects drawer.\n"
                "Choose one under Settings > Projects drawer.");
      }
      show_projects();
      /* a project's icon double-clicked, or a file named in the Shell */
      if (start_project(argc, argv, start)) project_open_path(start);
      pad_open();
      run();
      pad_close();
      screen_close();
      rc = RETURN_OK;
    }
    entries_free();
    undo_clear(&app.undo);
    j_free(app.project);
  }

  if (GadToolsBase) CloseLibrary(GadToolsBase);
  if (GfxBase) CloseLibrary((struct Library *)GfxBase);
  if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
  return rc;
}
