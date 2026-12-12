/*
 * The Amiga's .c64pad reader and writer against the app's own output
 * (tests/fixtures, written by tools/gen-fixtures.ts with the TS code).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/core/model.h"
#include "../src/core/summary.h"
#include "../src/core/text.h"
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

/* ---- the projects page's summary must agree with a full load */

static int full_loads;
static int count_full_load(size_t len) {
  (void)len;
  full_loads++;
  return 1;
}

/* Compares c64_project_summary() with what a full load gives. */
static void check_summary_text(const char *what, const char *in, size_t len,
                               int must_be_fast) {
  ProjectSummary sum;
  char err[256], serr[256];
  JNode *p = NULL;
  ModelStatus st = c64_project_load(in, len, &p, err, sizeof err), sst;
  int before = full_loads;

  sst = c64_project_summary(in, len, &sum, serr, sizeof serr, count_full_load);
  if (must_be_fast && full_loads != before) {
    fprintf(stderr, "%s: summary needed a full load\n", what);
  }
  CHECK(!must_be_fast || full_loads == before);
  if (st != MODEL_OK) {
    /* refused files: either refused the same way, or (damage deep inside)
       left for opening to find */
    if (sst != MODEL_OK) {
      if (strcmp(err, serr) != 0) fprintf(stderr, "%s: %s / %s\n", what, err, serr);
      CHECK(sst == st && strcmp(err, serr) == 0);
    }
    return;
  }
  if (sst != MODEL_OK) fprintf(stderr, "%s: summary refused: %s\n", what, serr);
  CHECK(sst == MODEL_OK);
  if (sst == MODEL_OK) {
    char want[80];
    size_t slen;
    const char *s;
    int same = 1;
    s = c64_text(p, "name", &slen);
    c64_to_latin1(s, slen, want, sizeof want, 1);
    same &= strcmp(want, sum.name) == 0;
    s = c64_text(p, "program", &slen);
    c64_to_latin1(s, slen, want, 64, 1);
    same &= strcmp(want, sum.program) == 0;
    s = c64_text(p, "dateDesigned", &slen);
    c64_to_latin1(s, slen, want, 12, 1);
    same &= strcmp(want, sum.designed) == 0;
    s = c64_text(p, "updatedAt", &slen);
    c64_to_latin1(s, slen, want, 28, 1);
    same &= strcmp(want, sum.updated) == 0;
    same &= (size_t)sum.sprites == c64_count(p, "spriteSets");
    same &= (size_t)sum.charsets == c64_count(p, "charsets");
    same &= (size_t)sum.maps == c64_count(p, "maps");
    if (!same) {
      fprintf(stderr, "%s: summary [%s|%s|%s|%s|%ld %ld %ld] differs\n", what,
              sum.name, sum.program, sum.designed, sum.updated, sum.sprites,
              sum.charsets, sum.maps);
    }
    CHECK(same);
  }
  j_free(p);
}

static void check_summary(const char *name, const char *kind) {
  size_t len;
  char what[96], *text = fixture(name, ".in.c64pad", &len);
  snprintf(what, sizeof what, "%s.in", name);
  if (text) check_summary_text(what, text, len, 0);
  free(text);
  if (strcmp(kind, "ok") == 0) {
    text = fixture(name, ".out.c64pad", &len);
    snprintf(what, sizeof what, "%s.out", name);
    /* the app's own files always take the fast path */
    if (text) check_summary_text(what, text, len, 1);
    free(text);
  }
}

/* Hand-made variations on a real file. */
static void check_summary_edits(void) {
  static const struct {
    const char *from, *to;
  } edits[] = {
      {"\"name\": \"", "\"n\\u0061me\": \""},          /* escaped key */
      {"\"project\": {", "\"project\": {}, \"project\": {"}, /* repeated */
      {"\"format\": \"c64pad-project\"", "\"format\": \"c64pad-projectx\""},
      {"\"version\": 5,\n  \"project\"", "\"version\": 5,\n  \"project\""},
      {"\"spriteSets\": [", "\"spriteSets\": 7, \"x\": ["},
      {"\"program\": \"", "\"program\": null, \"p\": \""},
      {"\n}", "\n} x"},
  };
  size_t len, i;
  char *text = fixture("full", ".out.c64pad", &len);
  CHECK(text != NULL);
  if (!text) return;
  for (i = 0; i < sizeof edits / sizeof edits[0]; i++) {
    char *at = strstr(text, edits[i].from), *buf, what[32];
    size_t fl = strlen(edits[i].from), tl = strlen(edits[i].to), n;
    CHECK(at != NULL);
    if (!at) continue;
    buf = malloc(len + tl + 1);
    n = (size_t)(at - text);
    memcpy(buf, text, n);
    memcpy(buf + n, edits[i].to, tl);
    memcpy(buf + n + tl, at + fl, len - n - fl);
    snprintf(what, sizeof what, "edit %lu", (unsigned long)i);
    check_summary_text(what, buf, len - fl + tl, 0);
    /* and every truncation of the edited file stays safe */
    if (i == 0) {
      size_t cut;
      for (cut = 0; cut < len - fl + tl; cut += 97) {
        check_summary_text("truncated", buf, cut, 0);
      }
    }
    free(buf);
  }
  free(text);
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
    check_summary(name, kind);
  }
  free(index);
  CHECK(cases > 30);
  check_summary_edits();
  check_new_project();
  check_ids();
}
