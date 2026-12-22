/*
 * Exports against the app: tools/gen-fixtures.ts runs the app's exporters
 * (src/export) on a few projects and lists each output in export-index.txt;
 * the C exporters must write the same bytes, and the same warnings.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/export.h"
#include "../core/model.h"
#include "../core/run.h"
#include "../core/sprites.h"
#include "test.h"

#define FIXTURES "tests/fixtures/"

#define PROJECTS 3
static JNode *projects[PROJECTS];
static const char *project_files[PROJECTS] = {"full.out.c64pad", "exports.c64pad", "crowded.c64pad"};

static JNode *project(const char *file) {
  int i;
  for (i = 0; i < PROJECTS; i++) {
    if (strcmp(file, project_files[i]) == 0) {
      if (!projects[i]) {
        char path[128], err[200];
        size_t len;
        char *text;
        snprintf(path, sizeof path, FIXTURES "%s", file);
        text = slurp(path, &len);
        CHECK(text != NULL);
        if (!text) return NULL;
        CHECK(c64_project_load(text, len, &projects[i], err, sizeof err) == MODEL_OK);
        free(text);
      }
      return projects[i];
    }
  }
  return NULL;
}

static JNode *item(JNode *p, const char *list, long i) {
  JNode *l = j_get(p, list);
  return l && l->type == J_ARRAY && i >= 0 && (size_t)i < l->u.arr.n ? l->u.arr.items[i] : NULL;
}

/* "" is NULL: a table not exported */
static const char *opt(const char *s) { return s[0] ? s : NULL; }

static void same(const char *name, const ExportBuf *got, const char *file) {
  char path[160];
  size_t len;
  char *want;
  snprintf(path, sizeof path, FIXTURES "export/%s", file);
  want = slurp(path, &len);
  CHECK(want != NULL);
  if (!want) return;
  if (got->n != len || (len && memcmp(got->p, want, len) != 0)) {
    size_t k = 0;
    while (k < len && k < got->n && got->p[k] == (uint8_t)want[k]) k++;
    test_failures++;
    fprintf(stderr, "export %s (%s): %lu bytes, want %lu; first difference at %lu\n", name, file,
            (unsigned long)got->n, (unsigned long)len, (unsigned long)k);
  }
  test_checks++;
  free(want);
}

void test_export(void) {
  size_t len;
  char *index = slurp(FIXTURES "export-index.txt", &len), *ln, *next;
  int count = 0;
  CHECK(index != NULL);
  if (!index) return;
  for (ln = index; ln && *ln; ln = next) {
    char *f[12], *p, file[24];
    int nf = 0, r = -2;
    JNode *proj, *a;
    ExportBuf out = {0}, warn = {0};
    long asset;
    next = strchr(ln, '\n');
    if (next) *next++ = 0;
    /* split on '|', keeping empty fields */
    f[nf++] = ln;
    for (p = ln; *p && nf < 12; p++) {
      if (*p == '|') {
        *p = 0;
        f[nf++] = p + 1;
      }
    }
    strncpy(file, f[nf - 1], sizeof file - 1);
    file[sizeof file - 1] = 0;
    proj = project(f[0]);
    CHECK(proj != NULL); /* a project this test doesn't know */
    if (!proj) continue;
    asset = atol(f[2]);
#define CMD(s) (strcmp(f[1], s) == 0)
    if (strncmp(f[1], "run-", 4) == 0) {
      /* Run on C64: "-err" cases are ones the app refuses */
      int want_err = strstr(f[1], "-err") != NULL;
      if (strncmp(f[1], "run-sprites", 11) == 0) {
        r = c64_run_sprites(item(proj, "spriteSets", asset), atol(f[3]), atol(f[4]), atoi(f[5]), &out);
      } else if (strncmp(f[1], "run-charset", 11) == 0) {
        r = c64_run_charset(item(proj, "charsets", asset), &out);
      } else {
        const JNode *m = item(proj, "maps", asset);
        long rows = -1, first = -1, left = -1;
        r = c64_run_map(m, c64_map_charset(proj, m), j_get(proj, "spriteSets"), atoi(f[3]), atol(f[4]),
                        atol(f[5]), &out, &rows, &first, &left);
        if (r == 1) {
          char tail[64];
          int n = snprintf(tail, sizeof tail, "|%ld|%ld|%ld", rows, first, left);
          export_buf_put(&out, tail, (size_t)n);
        }
      }
      if (want_err) {
        if (r != -1) {
          test_failures++;
          fprintf(stderr, "export %s %s: returned %d, want -1\n", f[1], file, r);
        }
        test_checks++;
        export_buf_free(&out);
        count++;
        continue;
      }
    } else if (strncmp(f[1], "sprites-", 8) == 0) {
      a = item(proj, "spriteSets", asset);
      if (CMD("sprites-bin")) r = c64_export_sprites_bin(a, atol(f[3]), atol(f[4]), strcmp(f[5], "attributes") == 0, &out);
      if (CMD("sprites-asm"))
        r = c64_export_sprites_kickass(a, atol(f[3]), atol(f[4]), strcmp(f[5], "attributes") == 0, atoi(f[6]),
                                       f[7], &out);
      if (CMD("sprites-program"))
        r = c64_export_sprites_bins_program(a, f[5], atol(f[3]), atol(f[4]), atoi(f[6]), f[7], &out);
      if (CMD("sprites-import")) r = c64_export_sprites_import(a, f[5], atol(f[3]), atol(f[4]), &out);
      if (CMD("sprites-spd")) r = c64_export_sprites_spd(a, atoi(f[3]), &out, &warn);
    } else if (strncmp(f[1], "charset-", 8) == 0) {
      a = item(proj, "charsets", asset);
      if (CMD("charset-bin")) r = c64_export_charset_bin(a, &out);
      if (CMD("charset-colours")) r = c64_export_char_colors(a, &out);
      if (CMD("charset-screen")) r = c64_export_char_screen_colors(a, &out);
      if (CMD("charset-attributes")) r = c64_export_char_attributes(a, &out);
      if (CMD("charset-asm")) r = c64_export_charset_kickass(a, f[3], &out);
      if (CMD("charset-import"))
        r = c64_export_charset_bins_import(a, opt(f[3]), opt(f[4]), opt(f[5]), opt(f[6]), &out);
      else if (CMD("charset-program"))
        r = c64_export_charset_bins_program(a, opt(f[3]), opt(f[4]), opt(f[5]), opt(f[6]), f[7], &out);
    } else {
      const JNode *cs;
      a = item(proj, "maps", asset);
      cs = c64_map_charset(proj, a);
      if (CMD("map-low")) r = c64_export_map_low(a, &out);
      if (CMD("map-high")) r = c64_export_map_high(a, &out);
      if (CMD("map-colours")) r = c64_export_map_colors(a, cs, &out);
      if (CMD("map-screen")) r = c64_export_map_screen_ram(a, cs, &out);
      if (CMD("map-attributes")) r = c64_export_map_attributes(a, cs, &out);
      if (CMD("map-asm")) r = c64_export_map_kickass(a, cs, f[6], atoi(f[3]), atoi(f[4]), atoi(f[5]), &out);
      if (CMD("map-import"))
        r = c64_export_map_bins_import(a, cs, opt(f[3]), opt(f[4]), opt(f[5]), opt(f[6]), opt(f[7]), &out);
      else if (CMD("map-program"))
        r = c64_export_map_bins_program(a, cs, opt(f[3]), opt(f[4]), opt(f[5]), opt(f[6]), opt(f[7]), opt(f[8]),
                                        f[9], &out);
      if (CMD("koala")) r = c64_export_koala(a, cs, atol(f[3]), atol(f[4]), &out);
      if (CMD("ctm")) r = c64_export_ctm(a, cs, &out, &warn);
    }
#undef CMD
    if (r != 1) {
      test_failures++;
      fprintf(stderr, "export %s %s: returned %d\n", f[1], file, r);
    } else {
      same(f[1], &out, file);
      if (strcmp(f[1], "sprites-spd") == 0 || strcmp(f[1], "ctm") == 0) {
        char wf[32];
        snprintf(wf, sizeof wf, "%s.warn", file);
        same("warnings", &warn, wf);
      }
    }
    export_buf_free(&out);
    export_buf_free(&warn);
    count++;
  }
  CHECK(count > 150);
  free(index);
  {
    int i;
    for (i = 0; i < PROJECTS; i++) {
      j_free(projects[i]);
      projects[i] = NULL;
    }
  }
}
