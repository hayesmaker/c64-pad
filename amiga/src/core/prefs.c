#include "prefs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void prefs_defaults(Prefs *p) {
  memset(p, 0, sizeof *p);
  strcpy(p->projects_dir, DEFAULT_PROJECTS_DIR);
}

void prefs_parse(Prefs *p, const char *text, size_t len) {
  size_t i = 0;
  while (i < len) {
    char line[PREFS_PATH_MAX + 32];
    size_t n = 0;
    char *eq, *value;
    while (i < len && text[i] != '\n') {
      if (n + 1 < sizeof line && text[i] != '\r') line[n++] = text[i];
      i++;
    }
    i++;
    line[n] = 0;
    eq = strchr(line, '=');
    if (!eq || line[0] == '#') continue;
    *eq = 0;
    value = eq + 1;
    if (strcmp(line, "screen_mode") == 0) {
      char *end;
      unsigned long id = strtoul(value, &end, 16);
      if (end != value && *end == 0) {
        p->screen_mode = id;
        p->has_screen_mode = 1;
      }
    } else if (strcmp(line, "projects_dir") == 0 && value[0]) {
      strncpy(p->projects_dir, value, PREFS_PATH_MAX - 1);
      p->projects_dir[PREFS_PATH_MAX - 1] = 0;
    }
  }
}

size_t prefs_format(const Prefs *p, char *out, size_t outsize) {
  int n;
  if (p->has_screen_mode) {
    n = snprintf(out, outsize, "# C64-Pad settings\nscreen_mode=%08lx\nprojects_dir=%s\n",
                 p->screen_mode, p->projects_dir);
  } else {
    n = snprintf(out, outsize, "# C64-Pad settings\nprojects_dir=%s\n",
                 p->projects_dir);
  }
  if (n < 0) n = 0;
  if ((size_t)n >= outsize) n = (int)outsize - 1;
  return (size_t)n;
}
