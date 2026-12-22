#include <stdlib.h>
#include <string.h>

#include "../core/model.h"
#include "../core/prefs.h"
#include "../core/text.h"
#include "test.h"

static void text_tests(void) {
  char out[64], iso[25];
  char *u;

  c64_to_latin1("Caf\xc3\xa9 \xf0\x9f\x98\x80!", 11, out, sizeof out, 1);
  CHECK(strcmp(out, "Caf\xe9 ?!") == 0);
  c64_to_latin1("a\nb\r\n\tc\x01", 9, out, sizeof out, 1);
  CHECK(strcmp(out, "a b c") == 0);
  c64_to_latin1("a\nb\x01", 4, out, sizeof out, 0);
  CHECK(strcmp(out, "a\nb") == 0);
  c64_to_latin1("abcdef", 6, out, 4, 1);
  CHECK(strcmp(out, "abc") == 0);
  c64_to_latin1("\xe2\x82", 2, out, sizeof out, 1); /* truncated */
  CHECK(strcmp(out, "") == 0);

  u = c64_from_latin1("Caf\xe9");
  CHECK(u && strcmp(u, "Caf\xc3\xa9") == 0);
  free(u);

  c64_file_base("  Legend: of/Wilf?  ", out, 23);
  CHECK(strcmp(out, "Legend_ of_Wilf_") == 0);
  c64_file_base("A very long project name indeed", out, 10);
  CHECK(strcmp(out, "A very lon") == 0);
  c64_file_base("   ", out, 23);
  CHECK(strcmp(out, "Untitled") == 0);
  c64_file_base("dots...", out, 23);
  CHECK(strcmp(out, "dots") == 0);

  c64_iso_time(0, 0, iso);
  CHECK(strcmp(iso, "1970-01-01T00:00:00.000Z") == 0);
  c64_iso_time(1797044645UL, 678, iso); /* 2026-12-12T03:04:05.678Z */
  CHECK(strcmp(iso, "2026-12-12T03:04:05.678Z") == 0);
  c64_iso_time(951782400UL, 5, iso); /* leap day */
  CHECK(strcmp(iso, "2000-02-29T00:00:00.005Z") == 0);

  CHECK(c64_is_date("2026-11-06"));
  CHECK(c64_is_date("2024-02-29"));
  CHECK(!c64_is_date("2026-02-29"));
  CHECK(!c64_is_date("2026-13-01"));
  CHECK(!c64_is_date("2026-1-01"));
  CHECK(!c64_is_date(""));

  {
    char cut[6];
    memset(cut, 'x', sizeof cut);
    c64_copy_cut(cut, sizeof cut, "abcdefgh"); /* cut, ended */
    CHECK(memcmp(cut, "abcde", 6) == 0);
    memset(cut, 'x', sizeof cut);
    c64_copy_cut(cut, sizeof cut, "ab"); /* rest zeroed */
    CHECK(memcmp(cut, "ab\0\0\0\0", 6) == 0);
    c64_copy_cut(cut, sizeof cut, NULL);
    CHECK(cut[0] == 0);
  }
}

static void prefs_tests(void) {
  Prefs p;
  char buf[512];
  const char *text =
      "# hi\r\nscreen_mode=00029004\r\nprojects_dir=Work:C64\nbogus\nx=1\nthumbnails=1\nautosave=1\n";

  prefs_defaults(&p);
  CHECK(!p.has_screen_mode && strcmp(p.projects_dir, DEFAULT_PROJECTS_DIR) == 0);
  prefs_parse(&p, text, strlen(text));
  CHECK(p.has_screen_mode && p.screen_mode == 0x29004UL);
  CHECK(strcmp(p.projects_dir, "Work:C64") == 0);
  CHECK(p.thumbnails);
  CHECK(p.autosave);
  CHECK(p.icons); /* not in the file: the default */

  p.icons = 0;
  prefs_format(&p, buf, sizeof buf);
  prefs_defaults(&p);
  prefs_parse(&p, buf, strlen(buf));
  CHECK(p.has_screen_mode && p.screen_mode == 0x29004UL);
  CHECK(strcmp(p.projects_dir, "Work:C64") == 0);
  CHECK(p.thumbnails);
  CHECK(p.autosave);
  CHECK(!p.icons);

  prefs_defaults(&p);
  CHECK(p.icons); /* on: projects open from Workbench */
  CHECK(p.thumbnails == PREFS_AUTO); /* by screen size */
  CHECK(!p.autosave);
  prefs_format(&p, buf, sizeof buf);
  CHECK(strstr(buf, "thumbnails=auto\n") != NULL);
  p.thumbnails = 0;
  prefs_parse(&p, buf, strlen(buf));
  CHECK(p.thumbnails == PREFS_AUTO);
  prefs_parse(&p, "thumbnails=0\n", 13);
  CHECK(p.thumbnails == 0); /* off unless chosen: saving a big project is slow on a 68020/030 */
  CHECK(!p.dark);
  p.dark = 1;
  prefs_format(&p, buf, sizeof buf);
  CHECK(strstr(buf, "dark=1\n") != NULL);
  prefs_defaults(&p);
  prefs_parse(&p, buf, strlen(buf));
  CHECK(p.dark);
  prefs_parse(&p, "screen_mode=zz\n", 15);
  CHECK(!p.has_screen_mode);

  /* the overlay partner's strength in the grid: 10-90%, else the default */
  prefs_defaults(&p);
  CHECK(p.overlay_strength == 35);
  p.overlay_strength = 65;
  prefs_format(&p, buf, sizeof buf);
  CHECK(strstr(buf, "overlay=65\n") != NULL);
  prefs_defaults(&p);
  prefs_parse(&p, buf, strlen(buf));
  CHECK(p.overlay_strength == 65);
  prefs_parse(&p, "overlay=5\noverlay=x\n", 20);
  CHECK(p.overlay_strength == 65);
}

static void edit_tests(void) {
  JNode *p = c64_project_new("Edit me", "2026-12-12T03:04:05.678Z");
  const JNode *maps, *cs;
  size_t len;
  CHECK(p != NULL);
  if (!p) return;
  CHECK(c64_count(p, "spriteSets") == 1 && c64_count(p, "maps") == 1);
  CHECK(strcmp(c64_text(p, "name", &len), "Edit me") == 0 && len == 7);
  CHECK(strcmp(c64_text(p, "nope", &len), "") == 0 && len == 0);
  CHECK(c64_project_set_text(p, "name", "Edit me") == 0);
  CHECK(c64_project_set_text(p, "name", "Renamed") == 1);
  CHECK(strcmp(c64_text(p, "name", NULL), "Renamed") == 0);
  /* name keeps its place: third key, after version and id */
  CHECK(strcmp(p->u.obj.keys[2].s, "name") == 0);
  CHECK(c64_project_set_palette(p, "pepto") == 1);
  CHECK(c64_project_set_palette(p, "pepto") == 0);
  CHECK(c64_project_set_palette(p, "bogus") == -1);
  maps = j_get(p, "maps");
  cs = c64_map_charset(p, maps->u.arr.items[0]);
  CHECK(cs && strcmp(c64_text(cs, "name", NULL), "Charset 1") == 0);
  CHECK(c64_project_touch(p, "2027-01-01T00:00:00.000Z"));
  CHECK(strcmp(c64_text(p, "updatedAt", NULL), "2027-01-01T00:00:00.000Z") == 0);
  j_free(p);
}

void test_text(void) {
  text_tests();
  prefs_tests();
  edit_tests();
}
