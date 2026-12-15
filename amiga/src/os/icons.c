/* Workbench icons for projects, and the project given at startup (see icons.h). */
#include "os/icons.h"

#include <dos/dos.h>
#include <stdio.h>
#include <string.h>
#include <workbench/icon.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/icon.h>

#include "os/app.h"

/* Set by libnix's startup when Workbench started C64-Pad. */
extern struct WBStartup *_WBenchMsg;

struct Library *IconBase;

/* The project icon C64-Pad's own drawer holds (copied by the Installer). */
#define PROJECT_ICON "PROGDIR:Icons/Project"

/* The program's full path, for a project icon's default tool. */
static int program_path(char *out) {
  char name[108];
  BPTR dir = GetProgramDir();
  if (!dir || !NameFromLock(dir, (STRPTR)out, PATH_MAX_LEN)) return 0;
  if (_WBenchMsg && _WBenchMsg->sm_NumArgs > 0 && _WBenchMsg->sm_ArgList[0].wa_Name) {
    strncpy(name, (const char *)_WBenchMsg->sm_ArgList[0].wa_Name, sizeof name - 1);
    name[sizeof name - 1] = 0;
  } else if (!GetProgramName((STRPTR)name, sizeof name)) {
    strcpy(name, APP_NAME);
  }
  return AddPart((STRPTR)out, FilePart((STRPTR)name), PATH_MAX_LEN) ? 1 : 0;
}

void project_icon_saved(const char *path, const char *old) {
  char info[PATH_MAX_LEN + 8], tool[PATH_MAX_LEN];
  struct DiskObject *dob;
  STRPTR was_tool;
  LONG was_x, was_y;
  snprintf(info, sizeof info, "%s.info", path);
  /* The name would be cut short on FFS (a long name from Save as) */
  if (strlen((const char *)FilePart((STRPTR)info)) > FFS_NAME_MAX) return;
  if (old && old[0] && Stricmp_like(old, path) != 0) {
    char old_info[PATH_MAX_LEN + 8];
    snprintf(old_info, sizeof old_info, "%s.info", old);
    if (file_exists(old_info) && !file_exists(old)) {
      if (file_exists(info)) DeleteFile((STRPTR)old_info);
      else Rename((STRPTR)old_info, (STRPTR)info);
    }
  }
  if (!app.prefs.icons || file_exists(info)) return;
  IconBase = OpenLibrary((STRPTR) "icon.library", 37);
  if (!IconBase) return;
  dob = GetDiskObject((STRPTR)PROJECT_ICON);
  if (!dob) dob = GetDefDiskObject(WBPROJECT);
  if (dob) {
    was_tool = dob->do_DefaultTool;
    was_x = dob->do_CurrentX;
    was_y = dob->do_CurrentY;
    if (program_path(tool)) dob->do_DefaultTool = (STRPTR)tool;
    /* Workbench finds it a place */
    dob->do_CurrentX = dob->do_CurrentY = NO_ICON_POSITION;
    PutDiskObject((STRPTR)path, dob);
    dob->do_DefaultTool = was_tool;
    dob->do_CurrentX = was_x;
    dob->do_CurrentY = was_y;
    FreeDiskObject(dob);
  }
  CloseLibrary(IconBase);
  IconBase = NULL;
}

int start_project(int argc, char **argv, char *out) {
  if (argc == 0) {
    struct WBArg *wa;
    if (!_WBenchMsg || _WBenchMsg->sm_NumArgs < 2) return 0;
    wa = &_WBenchMsg->sm_ArgList[1];
    /* a drawer or disk has no name of its own */
    if (!wa->wa_Lock || !wa->wa_Name || !wa->wa_Name[0]) return 0;
    if (!NameFromLock(wa->wa_Lock, (STRPTR)out, PATH_MAX_LEN)) return 0;
    return AddPart((STRPTR)out, wa->wa_Name, PATH_MAX_LEN) ? 1 : 0;
  }
  if (argc >= 2 && argv[1] && argv[1][0]) {
    strncpy(out, argv[1], PATH_MAX_LEN - 1);
    out[PATH_MAX_LEN - 1] = 0;
    return 1;
  }
  return 0;
}
