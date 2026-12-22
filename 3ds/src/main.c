/*
 * C64-Pad for the New 3DS family: startup and the main loop. The pages are
 * in os/pages.c, the project's life in os/project.c.
 */
#include <3ds.h>

#include "core/model.h"
#include "os/app.h"
#include "os/tex.h"
#include "os/ui.h"

App app;

int main(void) {
  /* The New 3DS's 804 MHz clock and L2 cache. */
  osSetSpeedupEnable(true);
  ui_init();
  tex_init();
  /* undo: 100 steps per asset (as the app), within 4 MB in all */
  undo_init(&app.undo, 4u << 20, UNDO_DEFAULT_LIMIT);
  sprite_view_reset();
  char_view_reset();
  map_view_reset();
  c64_seed_ids(random_seed());
  prefs_load();
  run_c64_cleanup();
  ui_set_dark(app.prefs.dark);
  show_list();

  while (!app.quit) {
    if (!ui_poll()) {
      /* The HOME menu's Close: no time to ask, so keep the changes. */
      app.closing = 1;
      project_emergency_save();
      break;
    }
    if (app.page == PAGE_SPRITES && app.project) sprite_page_frame();
    else if (app.page == PAGE_CHARS && app.project) char_page_frame();
    else if (app.page == PAGE_MAP && app.project) map_page_frame();
    else if (app.page == PAGE_PROJECT && app.project) project_page_frame();
    else list_page_frame();
    if (app.closing) {
      project_emergency_save();
      break;
    }
    project_tick();
  }

  entries_free();
  undo_clear(&app.undo);
  j_free(app.project);
  tex_exit();
  ui_exit();
  /* Run on C64: VICE starts when C64-Pad has gone */
  run_c64_launch();
  return 0;
}
