/*
 * Run on C64 in VICE 3DS (vice3DS-C64, badda71's port). The program is the
 * app's viewer .prg, built by the core (core/run.c). VICE 3DS reads no
 * command line, but at startup it autostarts a file called autostart.* in
 * its folder (sdmc:/3ds/vice3DS-C64/default), so the .prg is put there,
 * then C64-Pad exits into VICE: a .3dsx through Luma's homebrew loader
 * (hb:ldr, as the Homebrew Launcher starts programs), or the installed
 * .cia through the system's chainloader (always, when C64-Pad is a .cia). C64-Pad takes the autostart file
 * away again the next time it starts, so VICE doesn't keep running it.
 */
#include <3ds.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/charmap.h"
#include "core/export.h"
#include "core/model.h"
#include "core/run.h"
#include "core/sprites.h"
#include "core/text.h"
#include "os/app.h"
#include "os/dialog.h"

#define EXPORTS_DIR APP_DIR "/Exports"
#define VICE_DIR "sdmc:/3ds/vice3DS-C64"
#define VICE_DATA VICE_DIR "/default"
#define VICE_AUTOSTART VICE_DATA "/autostart.prg"
/* C64-Pad's note that it left VICE an autostart file */
#define AUTOSTART_NOTE APP_DIR "/vice-autostart"
/* vice3DS-C64's .cia (its UniqueId 0xFF4BA) */
#define VICE_TITLE_ID 0x000400000FF4BA00ULL

static const char *const vice_paths[] = {VICE_DIR "/vice3DS-C64.3dsx", "sdmc:/3ds/vice3DS-C64.3dsx"};

/* What to start when C64-Pad has exited. */
static struct {
  int pending;
  int cia;
  char path[PATH_MAX_LEN];
} launch;

/* ---- hb:ldr, Luma's homebrew loader (as the Homebrew Launcher uses it) */

static Result hbldr_set_target(Handle h, const char *path) {
  u32 *cmd = getThreadCommandBuffer();
  Result rc;
  cmd[0] = IPC_MakeHeader(2, 0, 2);
  cmd[1] = IPC_Desc_StaticBuffer(strlen(path) + 1, 0);
  cmd[2] = (u32)path;
  rc = svcSendSyncRequest(h);
  return R_SUCCEEDED(rc) ? (Result)cmd[1] : rc;
}

static Result hbldr_set_argv(Handle h, const void *buf, u32 size) {
  u32 *cmd = getThreadCommandBuffer();
  Result rc;
  cmd[0] = IPC_MakeHeader(3, 0, 2);
  cmd[1] = IPC_Desc_StaticBuffer(size, 1);
  cmd[2] = (u32)buf;
  rc = svcSendSyncRequest(h);
  return R_SUCCEEDED(rc) ? (Result)cmd[1] : rc;
}

static int hbldr_available(void) {
  Handle h;
  if (R_FAILED(svcConnectToPort(&h, "hb:ldr"))) return 0;
  svcCloseHandle(h);
  return 1;
}

static int cia_installed(void) {
  AM_TitleEntry info;
  u64 tid = VICE_TITLE_ID;
  int ok;
  if (R_FAILED(amInit())) return 0;
  ok = R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_SD, 1, &tid, &info));
  amExit();
  return ok;
}

void run_c64_launch(void) {
  if (!launch.pending) return;
  launch.pending = 0;
  if (launch.cia) {
    aptSetChainloader(VICE_TITLE_ID, MEDIATYPE_SD);
  } else {
    static u32 args[0x400 / sizeof(u32)];
    char *dst = (char *)&args[1];
    const char *target = launch.path + 5; /* without "sdmc:" */
    Handle h;
    memset(args, 0, sizeof args);
    args[0] = 1; /* argv[0]: the program, as the launcher gives it */
    snprintf(dst, sizeof args - 4, "%s", launch.path);
    if (R_FAILED(svcConnectToPort(&h, "hb:ldr"))) return;
    hbldr_set_target(h, target);
    hbldr_set_argv(h, args, sizeof args);
    svcCloseHandle(h);
  }
}

void run_c64_cleanup(void) {
  if (!file_exists(AUTOSTART_NOTE)) return;
  file_delete(VICE_AUTOSTART);
  file_delete(AUTOSTART_NOTE);
}

/* Another autostart.* in VICE's folder (one of the user's own) would be
   picked instead of ours. */
static int other_autostart(char *name, size_t size) {
  DIR *d = opendir(VICE_DATA);
  struct dirent *de;
  int found = 0;
  if (!d) return 0;
  while ((de = readdir(d))) {
    if (strncmp(de->d_name, "autostart.", 10) == 0 && strcmp(de->d_name, "autostart.prg") != 0) {
      snprintf(name, size, "%.60s", de->d_name);
      found = 1;
      break;
    }
  }
  closedir(d);
  return found;
}

static const char *name_of(const JNode *n) {
  const char *s = c64_text(n, "name", NULL);
  return s ? s : "";
}

/* The sprite to show: when the selected one is half of an overlay pair,
   its base (sprite-designer.tsx's pairBase). */
static long shown_sprite(const JNode *set, long sel) {
  const JNode *s = c64_sprite_at(set, (size_t)sel);
  const JNode *ov = j_get(s, "overlayId");
  long n = (long)c64_sprite_count(set), i;
  if (ov && ov->type == J_STRING && ov->u.text.s[0]) return sel;
  for (i = 0; i < n; i++) {
    const JNode *o = j_get(c64_sprite_at(set, (size_t)i), "overlayId");
    const JNode *id = j_get(s, "id");
    if (o && id && o->type == J_STRING && id->type == J_STRING && strcmp(o->u.text.s, id->u.text.s) == 0) return i;
  }
  return sel;
}

void run_on_c64(void) {
  ExportBuf prg = {0};
  const JNode *asset = NULL;
  char base[96], asset_name[96], file[PATH_MAX_LEN], msg[600], other[64];
  long rows = 0, first = 0, height = 0, left_out = 0;
  int r = -1, cia = 0, vice = -1, i;
  if (!app.project) return;
  if (!pro_gate("Run on C64")) return;

  if (app.page == PAGE_SPRITES) {
    JNode *list = j_get(app.project, "spriteSets");
    asset = list && list->type == J_ARRAY && (size_t)app.sv.set < list->u.arr.n ? list->u.arr.items[app.sv.set] : NULL;
    if (asset)
      r = c64_run_sprites(asset, shown_sprite(asset, app.sv.sprite), app.sv.anim,
                          app.sv.bg >= 0 ? app.sv.bg : 6, &prg);
  } else if (app.page == PAGE_CHARS) {
    JNode *list = j_get(app.project, "charsets");
    asset = list && list->type == J_ARRAY && (size_t)app.cv.cs < list->u.arr.n ? list->u.arr.items[app.cv.cs] : NULL;
    if (asset) r = c64_run_charset(asset, &prg);
  } else if (app.page == PAGE_MAP) {
    long x, y;
    asset = c64_map_at(app.project, (size_t)app.mv.map);
    if (asset) {
      map_view_start(&x, &y);
      height = c64_map_height(asset);
      r = c64_run_map(asset, c64_map_charset(app.project, asset), app.project, 1, x, y, &prg,
                      &rows, &first, &left_out);
    }
  }
  if (r == 0) {
    message("Not enough memory to build the program.");
    export_buf_free(&prg);
    return;
  }
  if (r < 0) {
    message(app.page == PAGE_MAP ? "This screen is too wide for the C64 viewer." : "There's nothing to show yet.");
    export_buf_free(&prg);
    return;
  }

  /* a copy in Exports, to keep or open from VICE by hand */
  c64_safe_file_name(name_of(app.project), base, sizeof base);
  c64_safe_file_name(name_of(asset), asset_name, sizeof asset_name);
  dir_ensure(EXPORTS_DIR);
  snprintf(file, sizeof file, "%s/%.90s-%.90s.prg", EXPORTS_DIR, base, asset_name);
  if (!file_write_safely(file, (const char *)prg.p, prg.n, NULL)) {
    message("Could not save the program to the SD card.");
    export_buf_free(&prg);
    return;
  }

  /* hb:ldr only starts a .3dsx when C64-Pad is one itself: from the HOME
     menu (a .cia) it has to be the installed VICE. */
  for (i = 0; envIsHomebrew() && i < (int)(sizeof vice_paths / sizeof vice_paths[0]); i++) {
    if (file_exists(vice_paths[i])) {
      vice = i;
      break;
    }
  }
  if (vice < 0) cia = cia_installed();
  if ((vice < 0 && !cia) || (vice >= 0 && !hbldr_available() && !(cia = cia_installed()))) {
    snprintf(msg, sizeof msg,
             envIsHomebrew()
                 ? "Saved 3ds/C64-Pad/Exports/%s.\n\nVICE 3DS wasn't found (3ds/vice3DS-C64/vice3DS-C64.3dsx, or "
                   "installed), or can't be started from here: open the .prg from VICE's menu yourself."
                 : "Saved 3ds/C64-Pad/Exports/%s.\n\nVICE 3DS isn't installed on the HOME menu (its .cia), which "
                   "C64-Pad needs when it's started from there: open the .prg from VICE's menu yourself.",
             path_file(file));
    message(msg);
    export_buf_free(&prg);
    return;
  }

  /* VICE autostarts it */
  dir_ensure(VICE_DATA);
  if (!file_write_safely(VICE_AUTOSTART, (const char *)prg.p, prg.n, NULL) ||
      !file_write_safely(AUTOSTART_NOTE, "1\n", 2, NULL)) {
    message("Could not write the program to VICE's folder on the SD card.");
    export_buf_free(&prg);
    return;
  }
  export_buf_free(&prg);

  {
    size_t o = (size_t)snprintf(msg, sizeof msg, "Saved 3ds/C64-Pad/Exports/%s, and VICE 3DS will run it.",
                                path_file(file));
    if (app.page == PAGE_MAP && rows < height && o < sizeof msg)
      o += (size_t)snprintf(msg + o, sizeof msg - o, " Rows %ld-%ld fit in the C64's memory.", first,
                            first + rows - 1);
    if (left_out > 0 && o < sizeof msg)
      o += (size_t)snprintf(msg + o, sizeof msg - o, " No memory for %ld of its placed sprites.", left_out);
    if (app.page == PAGE_MAP && o < sizeof msg)
      o += (size_t)snprintf(msg + o, sizeof msg - o, " Scroll with the joystick in port 2.");
    if (other_autostart(other, sizeof other) && o < sizeof msg)
      o += (size_t)snprintf(msg + o, sizeof msg - o,
                            "\n\nVICE's folder also has %s, which it may start instead: move it away first.", other);
    if (o < sizeof msg)
      snprintf(msg + o, sizeof msg - o, "\n\nStart VICE now? C64-Pad closes; start it again to carry on.");
  }
  if (ask(msg, "Start VICE|Not now") != 1) {
    set_status("VICE 3DS runs the program the next time it starts (until C64-Pad starts again).");
    return;
  }
  if (!project_flush()) return;
  launch.pending = 1;
  launch.cia = vice < 0;
  if (vice >= 0) c64_copy_cut(launch.path, sizeof launch.path, vice_paths[vice]);
  app.quit = 1;
}
