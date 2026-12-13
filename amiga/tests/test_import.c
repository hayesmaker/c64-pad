/*
 * Imports against the app: tools/gen-fixtures.ts reads CharPad and Koala
 * files with the app's own code (src/import) and writes what it makes of
 * them (<case>.plan) and the project with the import added
 * (<case>.out.c64pad). The C port must say and build exactly the same.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/core/export.h"
#include "../src/core/import.h"
#include "../src/core/model.h"
#include "test.h"

#define DIR "tests/fixtures/import/"

static void append(char **buf, size_t *n, const char *s) {
  size_t l = strlen(s);
  *buf = realloc(*buf, *n + l + 2);
  memcpy(*buf + *n, s, l);
  (*buf)[*n + l] = '\n';
  *n += l + 1;
  (*buf)[*n] = 0;
}

static void check_text(const char *what, const char *got, const char *path) {
  size_t len;
  char *want = slurp(path, &len);
  test_checks++;
  if (!want || strcmp(want, got) != 0) {
    test_failures++;
    fprintf(stderr, "import %s (%s) differs:\n--- got\n%s--- want\n%s", what, path, got, want ? want : "(none)\n");
  }
  free(want);
}

static void safe_name(const char *in, const char *want) {
  char out[64];
  c64_safe_file_name(in, out, sizeof out);
  test_checks++;
  if (strcmp(out, want) != 0) {
    test_failures++;
    fprintf(stderr, "safe file name of \"%s\": got \"%s\", want \"%s\"\n", in, out, want);
  }
}

void test_import(void) {
  size_t len;
  char *index = slurp("tests/fixtures/import-index.txt", &len), *ln, *next;
  int count = 0;
  CHECK(index != NULL);
  if (!index) return;
  for (ln = index; ln && *ln; ln = next) {
    char *f[5], *p, path[96], line[300], *plan_text = NULL;
    size_t n = 0, in_len;
    int nf = 0, r, i;
    uint8_t *in;
    ImportPlan plan;
    next = strchr(ln, '\n');
    if (next) *next++ = 0;
    f[nf++] = ln;
    for (p = ln; *p && nf < 5; p++) {
      if (*p == '|') {
        *p = 0;
        f[nf++] = p + 1;
      }
    }
    snprintf(path, sizeof path, DIR "%s", f[1]);
    in = (uint8_t *)slurp(path, &in_len);
    CHECK(in != NULL);
    if (!in) continue;
    r = strcmp(f[0], "ctm") == 0 ? c64_import_ctm(in, in_len, &plan) : c64_import_koala(in, in_len, &plan);
    CHECK(r != 0);
    if (r < 0) {
      snprintf(line, sizeof line, "error %s", plan.error);
      append(&plan_text, &n, line);
    } else {
      snprintf(line, sizeof line, "description %s", plan.description);
      append(&plan_text, &n, line);
      for (i = 0; i < plan.n_facts; i++) {
        snprintf(line, sizeof line, "fact %s", plan.facts[i]);
        append(&plan_text, &n, line);
      }
      for (i = 0; i < plan.n_notes; i++) {
        snprintf(line, sizeof line, "note %s", plan.notes[i]);
        append(&plan_text, &n, line);
      }
      if (plan.error[0]) {
        snprintf(line, sizeof line, "error %s", plan.error);
        append(&plan_text, &n, line);
      }
      if (plan.map_w) {
        snprintf(line, sizeof line, "mode %s chars %ld map %ldx%ld", c64_charset_mode_name(plan.mode), plan.chars,
                 plan.map_w, plan.map_h);
      } else {
        snprintf(line, sizeof line, "mode %s chars %ld map none", c64_charset_mode_name(plan.mode), plan.chars);
      }
      append(&plan_text, &n, line);
    }
    snprintf(path, sizeof path, DIR "%s.plan", f[4]);
    check_text("plan", plan_text, path);
    if (r > 0 && !plan.error[0]) {
      char err[200], base[64], cs_name[80], map_name[80], *text, *s;
      size_t plen, slen;
      JNode *project = NULL;
      text = slurp("tests/fixtures/full.out.c64pad", &plen);
      CHECK(text && c64_project_load(text, plen, &project, err, sizeof err) == MODEL_OK);
      free(text);
      c64_import_base_name(f[2], base, sizeof base);
      c64_unique_name(project, "charsets", base, cs_name, sizeof cs_name);
      c64_unique_name(project, "maps", base, map_name, sizeof map_name);
      CHECK(c64_import_build(&plan, project, cs_name, map_name, atoi(f[3])) == 1);
      s = c64_project_save(project, &slen);
      number_uuids(s);
      snprintf(path, sizeof path, DIR "%s.out.c64pad", f[4]);
      {
        size_t wl;
        char *want = slurp(path, &wl);
        test_checks++;
        if (!want || wl != strlen(s) || memcmp(want, s, wl) != 0) {
          size_t k = 0;
          while (want && k < wl && s[k] == want[k]) k++;
          test_failures++;
          fprintf(stderr, "import build %s differs at byte %lu: ...%.80s\n", f[4], (unsigned long)k, s + k);
        }
        free(want);
      }
      free(s);
      j_free(project);
    }
    c64_import_free(&plan);
    free(plan_text);
    free(in);
    count++;
  }
  CHECK(count > 25);
  free(index);

  /* safeFileName, worked out by hand from its two replaces */
  safe_name("  My Game! ", "My-Game");
  safe_name("H\303\253ro \342\230\240 2", "H-ro-2");
  safe_name("", "untitled");
  safe_name("!!!", "untitled");
  safe_name("--a--b--", "a--b");
  safe_name("x.y_z-1", "x.y_z-1");
  {
    char out[80];
    c64_import_base_name("Level1.CTM", out, sizeof out);
    CHECK(strcmp(out, "Level1") == 0);
    c64_import_base_name(".kla", out, sizeof out);
    CHECK(strcmp(out, "Imported") == 0);
    c64_import_base_name("pic.koa.bak", out, sizeof out);
    CHECK(strcmp(out, "pic.koa.bak") == 0);
  }
}
