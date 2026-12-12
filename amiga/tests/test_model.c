/*
 * The Amiga's .c64pad reader and writer against the app's own output
 * (tests/fixtures, written by tools/gen-fixtures.ts with the TS code).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/core/model.h"
#include "test.h"

#define FIXTURES "tests/fixtures/"

static char *read_file(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  char *buf;
  long n;
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  n = ftell(f);
  fseek(f, 0, SEEK_SET);
  buf = malloc((size_t)n + 1);
  if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
    free(buf);
    buf = NULL;
  }
  fclose(f);
  if (buf) {
    buf[n] = 0;
    *len = (size_t)n;
  }
  return buf;
}

static char *fixture(const char *name, const char *suffix, size_t *len) {
  char path[256];
  snprintf(path, sizeof path, FIXTURES "%s%s", name, suffix);
  return read_file(path, len);
}

/* Reports where two texts first differ. */
static int same_text(const char *what, const char *a, size_t alen,
                     const char *b, size_t blen) {
  size_t i = 0;
  if (alen == blen && memcmp(a, b, alen) == 0) return 1;
  while (i < alen && i < blen && a[i] == b[i]) i++;
  fprintf(stderr, "%s: differs at byte %lu (lengths %lu / %lu)\n", what,
          (unsigned long)i, (unsigned long)alen, (unsigned long)blen);
  fprintf(stderr, "  got:      %.60s\n", a + (i > 20 ? i - 20 : 0));
  fprintf(stderr, "  expected: %.60s\n", b + (i > 20 ? i - 20 : 0));
  return 0;
}

static void check_ok(const char *name) {
  size_t in_len, out_len, saved_len;
  char *in = fixture(name, ".in.c64pad", &in_len);
  char *out = fixture(name, ".out.c64pad", &out_len);
  char err[256], *saved;
  JNode *p = NULL;
  ModelStatus st;
  char what[96];

  CHECK(in && out);
  if (!in || !out) goto done;
  st = c64_project_load(in, in_len, &p, err, sizeof err);
  if (st != MODEL_OK) fprintf(stderr, "%s: %s\n", name, err);
  CHECK(st == MODEL_OK);
  if (!p) goto done;
  saved = c64_project_save(p, &saved_len);
  CHECK(saved != NULL);
  snprintf(what, sizeof what, "%s (load .in, save)", name);
  CHECK(saved && same_text(what, saved, saved_len, out, out_len));
  free(saved);
  j_free(p);

  /* The app's output is a fixed point. */
  st = c64_project_load(out, out_len, &p, err, sizeof err);
  CHECK(st == MODEL_OK);
  if (p) {
    saved = c64_project_save(p, &saved_len);
    snprintf(what, sizeof what, "%s (load .out, save)", name);
    CHECK(saved && same_text(what, saved, saved_len, out, out_len));
    free(saved);
    j_free(p);
  }
done:
  free(in);
  free(out);
}

static void check_refused(const char *name, int old) {
  size_t in_len, msg_len = 0;
  char *in = fixture(name, ".in.c64pad", &in_len);
  char *msg = old ? NULL : fixture(name, ".err", &msg_len);
  char err[256];
  JNode *p = NULL;
  ModelStatus st;

  CHECK(in != NULL);
  if (!in) return;
  st = c64_project_load(in, in_len, &p, err, sizeof err);
  if (st == MODEL_OK) fprintf(stderr, "%s: opened, but should be refused\n", name);
  CHECK(st != MODEL_OK && p == NULL);
  CHECK(err[0] != 0);
  if (old) {
    CHECK(st == MODEL_TOO_OLD);
  } else if (msg) {
    /* Same message as the app (its JS TypeErrors aside: those are worded
       by the engine, so only the "damaged" category has to match). */
    if (msg_len && msg[msg_len - 1] == '\n') msg[--msg_len] = 0;
    if (strncmp(msg, "Project data is damaged (", 25) == 0) {
      CHECK(strncmp(err, "Project data is damaged (", 25) == 0);
      if (strcmp(err, msg) != 0 && getenv("VERBOSE")) {
        fprintf(stderr, "%s:\n  app:   %s\n  amiga: %s\n", name, msg, err);
      }
    } else if (strncmp(msg, "Not a valid project file (", 26) == 0) {
      CHECK(st == MODEL_NOT_JSON);
    } else {
      if (strcmp(err, msg) != 0) {
        fprintf(stderr, "%s:\n  app:   %s\n  amiga: %s\n", name, msg, err);
      }
      CHECK(strcmp(err, msg) == 0);
    }
  }
  free(in);
  free(msg);
}

/* Replaces each distinct UUID with #1, #2, ... in order of appearance. */
static void number_ids(char *s) {
  char seen[32][37];
  int count = 0, i;
  char *p = s;
  while ((p = strchr(p, '"')) != NULL) {
    char *q = p + 1;
    int len = 0;
    while (q[len] && q[len] != '"') len++;
    if (len == 36 && q[8] == '-' && q[13] == '-' && q[18] == '-' &&
        q[23] == '-') {
      int found = -1;
      for (i = 0; i < count; i++) {
        if (memcmp(seen[i], q, 36) == 0) found = i;
      }
      if (found < 0 && count < 32) {
        memcpy(seen[count], q, 36);
        seen[count][36] = 0;
        found = count++;
      }
      snprintf(q, 37, "#%-35d", found + 1);
      q[36] = '"';
    }
    p = q + len + 1;
  }
}

static void check_new_project(void) {
  size_t want_len, got_len;
  char *want = fixture("new-project", ".c64pad", &want_len);
  JNode *p = c64_project_new("New project", "2026-12-12T03:04:05.678Z");
  char *got = p ? c64_project_save(p, &got_len) : NULL;
  CHECK(want && got);
  if (want && got) {
    number_ids(want);
    number_ids(got);
    CHECK(same_text("new project", got, got_len, want, want_len));
  }
  free(want);
  free(got);
  j_free(p);
}

static void check_ids(void) {
  char a[37], b[37];
  c64_seed_ids(1234);
  c64_new_id(a);
  c64_new_id(b);
  CHECK(strlen(a) == 36 && a[14] == '4');
  CHECK(a[19] == '8' || a[19] == '9' || a[19] == 'a' || a[19] == 'b');
  CHECK(strcmp(a, b) != 0);
}

void test_model(void) {
  size_t len;
  char *index = read_file(FIXTURES "index.txt", &len);
  char *line, *save = NULL;
  int cases = 0;

  CHECK(index != NULL);
  if (!index) {
    fprintf(stderr, "no fixtures: run make fixtures\n");
    return;
  }
  for (line = strtok_r(index, "\n", &save); line;
       line = strtok_r(NULL, "\n", &save)) {
    char name[64], kind[8];
    if (sscanf(line, "%63s %7s", name, kind) != 2) continue;
    cases++;
    if (strcmp(kind, "ok") == 0) check_ok(name);
    else check_refused(name, strcmp(kind, "old") == 0);
  }
  free(index);
  CHECK(cases > 30);
  check_new_project();
  check_ids();
}
