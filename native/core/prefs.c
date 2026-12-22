#include "prefs.h"
#include "text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void prefs_defaults(Prefs *p) {
  memset(p, 0, sizeof *p);
  strcpy(p->projects_dir, DEFAULT_PROJECTS_DIR);
  p->icons = 1;
  p->thumbnails = PREFS_AUTO;
  p->overlay_strength = 35;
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
      c64_copy_cut(p->projects_dir, PREFS_PATH_MAX, value);
    } else if (strcmp(line, "thumbnails") == 0) {
      p->thumbnails = strcmp(value, "auto") == 0 ? PREFS_AUTO : strcmp(value, "1") == 0;
    } else if (strcmp(line, "autosave") == 0) {
      p->autosave = strcmp(value, "1") == 0;
    } else if (strcmp(line, "icons") == 0) {
      p->icons = strcmp(value, "1") == 0;
    } else if (strcmp(line, "dark") == 0) {
      p->dark = strcmp(value, "1") == 0;
    } else if (strcmp(line, "overlay") == 0) {
      int v = atoi(value);
      if (v >= 10 && v <= 90) p->overlay_strength = v;
    }
  }
}

size_t prefs_format(const Prefs *p, char *out, size_t outsize) {
  char mode[32] = "";
  const char *thumbs = p->thumbnails == PREFS_AUTO ? "auto" : p->thumbnails ? "1" : "0";
  int n;
  if (p->has_screen_mode) snprintf(mode, sizeof mode, "screen_mode=%08lx\n", p->screen_mode);
  n = snprintf(out, outsize, "# C64-Pad settings\n%sprojects_dir=%s\nthumbnails=%s\nautosave=%d\nicons=%d\ndark=%d\noverlay=%d\n",
               mode, p->projects_dir, thumbs, p->autosave ? 1 : 0, p->icons ? 1 : 0,
               p->dark ? 1 : 0, p->overlay_strength);
  if (n < 0) n = 0;
  if ((size_t)n >= outsize) n = (int)outsize - 1;
  return (size_t)n;
}
