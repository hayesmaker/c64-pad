/* C64-Pad settings, stored as "key=value" lines in a file the port chooses
   (ENVARC:C64-Pad.prefs on the Amiga, sdmc:/3ds/C64-Pad/C64-Pad.prefs on the 3DS). */
#ifndef C64PAD_PREFS_H
#define C64PAD_PREFS_H

#include <stddef.h>

#define PREFS_PATH_MAX 256
/* Each port can set its own (the 3DS: sdmc:/3ds/C64-Pad/Projects). */
#ifndef DEFAULT_PROJECTS_DIR
#define DEFAULT_PROJECTS_DIR "PROGDIR:Projects"
#endif
#define PREFS_AUTO (-1)

typedef struct Prefs {
  int has_screen_mode;         /* 0: use the Workbench's mode */
  unsigned long screen_mode;   /* display ID */
  char projects_dir[PREFS_PATH_MAX];
  int thumbnails;              /* the project page shows pictures: 1, 0, or
                                  PREFS_AUTO (on bigger than PAL lores) */
  int autosave;                /* save a moment after editing stops (off: Project > Save) */
  int icons;                   /* projects are saved with a Workbench icon (on by default) */
  int dark;                    /* the dark theme (the app's dark colours) */
  int overlay_strength;        /* percent: how strongly a sprite's overlay partner
                                  shows in the grid (the 3DS draws it see-through) */
} Prefs;

void prefs_defaults(Prefs *p);
/* Reads what it understands; unknown keys and bad lines are ignored. */
void prefs_parse(Prefs *p, const char *text, size_t len);
/* Returns the length written (always NUL-terminated). */
size_t prefs_format(const Prefs *p, char *out, size_t outsize);

#endif
