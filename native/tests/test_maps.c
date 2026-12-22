/*
 * Map editing against the app: a script of map edits (map-script.txt /
 * .out, written by tools/gen-fixtures.ts with the TypeScript functions),
 * plus undo of maps (word runs).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/charmap.h"
#include "../core/model.h"
#include "../core/sprites.h"
#include "../core/undo.h"
#include "test.h"

#define FIXTURES "tests/fixtures/"

static char *dup_str(const char *s) {
  char *o = malloc(strlen(s) + 1);
  strcpy(o, s);
  return o;
}

static unsigned long fnv(const char *s, size_t n) {
  unsigned long h = 2166136261UL;
  size_t i;
  for (i = 0; i < n; i++) h = ((h ^ (unsigned char)s[i]) * 16777619UL) & 0xffffffffUL;
  return h;
}

static char *project_text(JNode *project) {
  size_t len;
  char *t = c64_project_save(project, &len);
  number_uuids(t);
  return t;
}

static char *number(long v) {
  char out[24];
  snprintf(out, sizeof out, "%ld", v);
  return dup_str(out);
}

/* Runs one script command; returns its result (malloc'd). */
static char *run_command(JNode *project, const char *line) {
  char cmd[24], rest[200];
  long n[8] = {0};
  int r = 1;
  JNode *map;
  rest[0] = 0;
  sscanf(line, "%23s %199[^\n]", cmd, rest);
  sscanf(rest, "%ld %ld %ld %ld %ld %ld %ld", &n[0], &n[1], &n[2], &n[3], &n[4], &n[5], &n[6]);
  map = n[0] >= 0 ? c64_map_at(project, (size_t)n[0]) : NULL;
#define NEED_MAP \
  if (!map) {    \
    r = -1;      \
    goto result; \
  }
  if (strcmp(cmd, "names") == 0) {
    JNode *l = j_get(project, "maps");
    char *out = calloc(1, 1024);
    size_t k;
    for (k = 0; k < l->u.arr.n; k++) {
      if (k) strcat(out, "|");
      strcat(out, c64_text(l->u.arr.items[k], "name", NULL));
    }
    return out;
  } else if (strcmp(cmd, "size") == 0) {
    char out[48];
    NEED_MAP
    snprintf(out, sizeof out, "%ld %ld", c64_map_width(map), c64_map_height(map));
    return dup_str(out);
  } else if (strcmp(cmd, "highest") == 0) {
    NEED_MAP
    return number(c64_map_highest_code(map));
  } else if (strcmp(cmd, "fits") == 0) {
    NEED_MAP
    return number(c64_map_fits_charset(map, c64_map_charset(project, map)));
  } else if (strcmp(cmd, "get") == 0) {
    long v;
    NEED_MAP
    v = c64_map_cell(map, n[1], n[2]);
    if (v < 0) {
      r = -1;
      goto result;
    }
    return number(v);
  } else if (strcmp(cmd, "cell") == 0) {
    NEED_MAP
    r = c64_map_set_cell(map, n[1], n[2], n[3]);
  } else if (strcmp(cmd, "rect") == 0) {
    NEED_MAP
    r = c64_map_fill_rect(map, n[1], n[2], n[3], n[4], n[5]);
  } else if (strcmp(cmd, "flood") == 0) {
    NEED_MAP
    r = c64_map_flood_fill(map, n[1], n[2], n[3]);
  } else if (strcmp(cmd, "paste") == 0) {
    MapRegion reg;
    NEED_MAP
    r = c64_map_copy_region(map, n[1], n[2], n[3], n[4], &reg);
    if (r == 1) r = c64_map_paste_region(map, &reg, n[5], n[6]);
    c64_map_region_free(&reg);
  } else if (strcmp(cmd, "drop") == 0) {
    NEED_MAP
    r = c64_map_drop_rows(map, n[1], n[2]);
  } else if (strcmp(cmd, "insert") == 0) {
    NEED_MAP
    r = c64_map_insert_rows(map, n[1], n[2]);
  } else if (strcmp(cmd, "resize") == 0) {
    long ax, ay;
    NEED_MAP
    c64_map_anchor_offset((int)n[3], c64_map_width(map), c64_map_height(map), n[1], n[2], &ax,
                          &ay);
    r = c64_map_resize(map, n[1], n[2], ax, ay, c64_map_blank(map));
  } else if (strcmp(cmd, "blank") == 0) {
    NEED_MAP
    r = c64_map_set_blank(map, n[1]);
  } else if (strcmp(cmd, "ccolor") == 0) {
    NEED_MAP
    r = c64_map_set_cell_color(map, n[1], n[2], (int)n[3], (int)n[4], n[5], n[6]);
  } else if (strcmp(cmd, "get-cc") == 0) {
    NEED_MAP
    if (c64_map_cell(map, n[1], n[2]) < 0) {
      r = -1;
      goto result;
    }
    return number(c64_map_cell_color(map, n[1], n[2], (int)n[3]));
  } else if (strcmp(cmd, "map-add") == 0) {
    /* map-add <name or ->|<width> <height> <charset index> */
    const char *args = line + strlen("map-add ");
    const char *bar = strrchr(args, '|');
    char name[100];
    long w = 0, h = 0, cs = 0;
    size_t len = (size_t)(bar - args);
    memcpy(name, args, len);
    name[len] = 0;
    sscanf(bar + 1, "%ld %ld %ld", &w, &h, &cs);
    r = c64_add_map(project, strcmp(name, "-") == 0 ? NULL : name, w, h, (size_t)cs);
  } else if (strcmp(cmd, "map-name") == 0) {
    NEED_MAP
    r = c64_set_text(map, "name", strchr(rest, ' ') ? strchr(rest, ' ') + 1 : "");
  } else if (strcmp(cmd, "map-dup") == 0) {
    NEED_MAP
    r = c64_duplicate_asset(project, "maps", (size_t)n[0]);
  } else if (strcmp(cmd, "map-remove") == 0) {
    r = c64_remove_map(project, (size_t)n[0]);
  } else {
    fprintf(stderr, "unknown command %s\n", cmd);
    r = -1;
  }
#undef NEED_MAP
result:
  if (r == 0) fprintf(stderr, "%s: out of memory?\n", line);
  if (r < 0) return dup_str("error");
  {
    char *t = project_text(project), out[32];
    snprintf(out, sizeof out, "file %08lx", fnv(t, strlen(t)));
    free(t);
    return dup_str(out);
  }
}

/* The block after "=== line\n" in *cursor (cut off in place); NULL if the
   expected file is out of step. */
static char *next_block(char **cursor, const char *line) {
  char header[256], *block, *next;
  snprintf(header, sizeof header, "=== %s\n", line);
  if (strncmp(*cursor, header, strlen(header)) != 0) return NULL;
  block = *cursor + strlen(header);
  next = strstr(block, "\n=== ");
  if (next) {
    *next = 0;
    *cursor = next + 1;
  } else {
    size_t n = strlen(block);
    if (n && block[n - 1] == '\n') block[n - 1] = 0;
    *cursor = block + strlen(block);
  }
  return block;
}

static void test_map_script(void) {
  size_t len;
  char *file = slurp(FIXTURES "full.out.c64pad", &len);
  char *expected = slurp(FIXTURES "map-script.out", NULL);
  char *script = slurp(FIXTURES "map-script.txt", NULL);
  char err[200], *line, *save = NULL, *cursor, *block;
  JNode *project = NULL;
  int steps = 0;

  CHECK(file && expected && script);
  if (!file || !expected || !script) goto done;
  CHECK(c64_project_load(file, len, &project, err, sizeof err) == MODEL_OK);
  if (!project) goto done;
  cursor = expected;
  for (line = strtok_r(script, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
    char *got;
    block = next_block(&cursor, line);
    CHECK(block != NULL);
    if (!block) {
      fprintf(stderr, "map script out of step at: %s\n", line);
      break;
    }
    got = run_command(project, line);
    if (strcmp(got, block) != 0) {
      fprintf(stderr, "%s:\n  got:      %.100s\n  expected: %.100s\n", line, got, block);
      CHECK(0);
    }
    free(got);
    steps++;
  }
  CHECK(steps > 80);
  block = next_block(&cursor, "final");
  CHECK(block != NULL);
  if (block) {
    char *t = project_text(project);
    if (strcmp(t, block) != 0) {
      size_t i = 0;
      while (t[i] && t[i] == block[i]) i++;
      fprintf(stderr, "final project differs at %lu\n  got:      %.80s\n  expected: %.80s\n",
              (unsigned long)i, t + (i > 30 ? i - 30 : 0), block + (i > 30 ? i - 30 : 0));
      CHECK(0);
    }
    free(t);
  }
done:
  j_free(project);
  free(file);
  free(expected);
  free(script);
}

/* ---- undo of maps: a stroke keeps only the changed run of cells */

static void test_map_undo(void) {
  size_t len;
  char *file = slurp(FIXTURES "full.out.c64pad", &len), err[200], id[64], *orig_text, *t;
  JNode *p = NULL, *map;
  Undo u;
  int i;
  CHECK(file != NULL);
  if (!file) return;
  CHECK(c64_project_load(file, len, &p, err, sizeof err) == MODEL_OK);
  free(file);
  if (!p) return;
  undo_init(&u, 1 << 20, 100);
  map = c64_map_at(p, 3); /* 1024 x 2 */
  strcpy(id, c64_text(map, "id", NULL));
  orig_text = project_text(p);

  /* a stroke of four cells in a row: one step of a few words */
  for (i = 0; i < 4; i++) {
    CHECK(undo_begin(&u, p, "maps", id, NULL));
    CHECK(c64_map_set_cell(map, 600 + i, 1, 40 + i) == 1);
    CHECK(undo_commit(&u, p, "stroke-1") == 1);
  }
  CHECK(u.hist[0].n == 1);
  CHECK(u.hist[0].steps[0].patched);
  CHECK(u.bytes < 300); /* not two copies of 4 KB of cells */
  undo_close_group(&u, id);

  /* cell colours appear (null to bytes), then a resize: whole values */
  undo_begin(&u, p, "maps", id, NULL);
  CHECK(c64_map_set_cell_color(map, 0, 0, 2, 5, 3, 1) == 1);
  CHECK(undo_commit(&u, p, NULL) == 1);
  undo_begin(&u, p, "maps", id, NULL);
  CHECK(c64_map_resize(map, 30, 30, 0, 0, 0) == 1);
  CHECK(undo_commit(&u, p, NULL) == 1);
  CHECK(c64_map_width(c64_map_at(p, 3)) == 30);
  {
    /* the resize's number: what Undo takes next, then what Redo does */
    unsigned long resize = undo_step_seq(&u, id, 0), before;
    CHECK(resize != 0);
    CHECK(undo_step_seq(&u, id, 1) == 0);
    CHECK(undo_undo(&u, p, id));
    CHECK(undo_step_seq(&u, id, 1) == resize);
    before = undo_step_seq(&u, id, 0);
    CHECK(before != 0 && before < resize);
    CHECK(undo_redo(&u, p, id));
    CHECK(undo_step_seq(&u, id, 0) == resize);
    CHECK(undo_step_seq(&u, "nope", 0) == 0);
  }

  for (i = 0; i < 3; i++) CHECK(undo_undo(&u, p, id));
  CHECK(!undo_can_undo(&u, id));
  t = project_text(p);
  CHECK(strcmp(t, orig_text) == 0);
  free(t);
  for (i = 0; i < 3; i++) CHECK(undo_redo(&u, p, id));
  map = c64_map_at(p, 3);
  CHECK(c64_map_height(map) == 30 && c64_map_cell_color(map, 1, 0, 2) == 5);
  for (i = 0; i < 3; i++) CHECK(undo_undo(&u, p, id));
  t = project_text(p);
  CHECK(strcmp(t, orig_text) == 0);
  free(t);

  free(orig_text);
  undo_clear(&u);
  j_free(p);
}

static void test_ecm_codes(void) {
  CHECK(c64_encode_ecm(5, 2) == 133);
  CHECK(c64_encode_ecm(64, 0) == -1 && c64_encode_ecm(0, 4) == -1);
  CHECK(c64_ecm_char(133) == 5 && c64_ecm_background(133) == 2);
}

void test_maps(void) {
  test_map_script();
  test_map_undo();
  test_ecm_codes();
}
