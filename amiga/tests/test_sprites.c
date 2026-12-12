/*
 * Sprite editing against the app: pixel operations (bitmap-ops.txt) and a
 * script of sprite set edits (sprite-script.txt / .out), both written by
 * tools/gen-fixtures.ts with the TypeScript functions. Plus undo.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/core/bitmap.h"
#include "../src/core/model.h"
#include "../src/core/sprites.h"
#include "../src/core/undo.h"
#include "test.h"

#define FIXTURES "tests/fixtures/"

static char *slurp(const char *path, size_t *len) {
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
    if (len) *len = (size_t)n;
  }
  return buf;
}

static int unhex(const char *s, uint8_t *out, size_t max) {
  size_t n = 0;
  while (s[0] && s[1] && n < max) {
    unsigned v;
    if (sscanf(s, "%2x", &v) != 1) return -1;
    out[n++] = (uint8_t)v;
    s += 2;
  }
  return (int)n;
}

/* ---- bitmap-ops.txt */

static void test_bitmap_ops(void) {
  char *text = slurp(FIXTURES "bitmap-ops.txt", NULL), *line, *save = NULL;
  int count = 0;
  CHECK(text != NULL);
  if (!text) return;
  for (line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
    char op[16], shape_name[16], mode[16], args[32], in_hex[200], out_hex[200];
    uint8_t bytes[64], want[64];
    int n, a = 0, b = 0, c = 0, mc;
    BitmapShape shape;
    if (sscanf(line, "%15s %15s %15s %31s %199s %199s", op, shape_name, mode, args, in_hex,
               out_hex) != 6) {
      CHECK(0);
      continue;
    }
    shape = strcmp(shape_name, "sprite") == 0 ? SPRITE_SHAPE : CHAR_SHAPE;
    mc = strcmp(mode, "multicolor") == 0;
    n = unhex(in_hex, bytes, sizeof bytes);
    CHECK(n == (int)bm_bytes(shape) && unhex(out_hex, want, sizeof want) == n);
    sscanf(args, "%d,%d,%d", &a, &b, &c);
    if (strcmp(op, "fliph") == 0) bm_flip_h(bytes, shape, mc);
    else if (strcmp(op, "flipv") == 0) bm_flip_v(bytes, shape, mc);
    else if (strcmp(op, "invert") == 0) bm_invert(bytes, (size_t)n);
    else if (strcmp(op, "shift") == 0) bm_shift(bytes, shape, mc, a, b);
    else if (strcmp(op, "fill") == 0) bm_fill(bytes, shape, mc, a, b, c);
    else if (strcmp(op, "set") == 0) bm_set(bytes, shape, mc, a, b, c);
    else CHECK(0);
    if (memcmp(bytes, want, (size_t)n) != 0) {
      fprintf(stderr, "bitmap op differs: %s\n", line);
      CHECK(0);
    }
    count++;
  }
  CHECK(count > 300);
  free(text);
}

/* ---- sprite-script */

/* Replaces each distinct UUID with #1, #2, ... in order of appearance. */
static void number_ids(char *s) {
  static char seen[256][37];
  int count = 0, i;
  char *p = s;
  while ((p = strchr(p, '"')) != NULL) {
    char *q = p + 1;
    int len = 0;
    while (q[len] && q[len] != '"') len++;
    if (len == 36 && q[8] == '-' && q[13] == '-' && q[18] == '-' && q[23] == '-') {
      int found = -1;
      for (i = 0; i < count; i++) {
        if (memcmp(seen[i], q, 36) == 0) found = i;
      }
      if (found < 0 && count < 256) {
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

/* Runs one script command; writes its result (malloc'd) to *out. */
static char *run_command(JNode *project, const char *line) {
  char cmd[24], rest[200], word[64];
  long n[8] = {0};
  int i, k, r = 1;
  JNode *sets = j_get(project, "spriteSets"), *set;
  rest[0] = word[0] = 0;
  sscanf(line, "%23s %199[^\n]", cmd, rest);
  k = sscanf(rest, "%ld %ld %ld %ld %ld %ld", &n[0], &n[1], &n[2], &n[3], &n[4], &n[5]);
  (void)k;
  set = n[0] >= 0 && (size_t)n[0] < sets->u.arr.n ? sets->u.arr.items[n[0]] : NULL;
#define SPRITE(i) c64_sprite_at(set, (size_t)(i))
#define DATA(i) c64_sprite_data(SPRITE(i))
#define MC(i) c64_sprite_mc(SPRITE(i))
  if (strcmp(cmd, "pixel") == 0) {
    bm_set(DATA(n[1]), SPRITE_SHAPE, MC(n[1]), (int)n[2], (int)n[3], (int)n[4]);
  } else if (strcmp(cmd, "fill") == 0) {
    bm_fill(DATA(n[1]), SPRITE_SHAPE, MC(n[1]), (int)n[2], (int)n[3], (int)n[4]);
  } else if (strcmp(cmd, "fliph") == 0) {
    bm_flip_h(DATA(n[1]), SPRITE_SHAPE, MC(n[1]));
  } else if (strcmp(cmd, "flipv") == 0) {
    bm_flip_v(DATA(n[1]), SPRITE_SHAPE, MC(n[1]));
  } else if (strcmp(cmd, "shift") == 0) {
    bm_shift(DATA(n[1]), SPRITE_SHAPE, MC(n[1]), (int)n[2], (int)n[3]);
  } else if (strcmp(cmd, "invert") == 0) {
    bm_invert(DATA(n[1]), 63);
  } else if (strcmp(cmd, "clear") == 0) {
    memset(DATA(n[1]), 0, 63);
  } else if (strcmp(cmd, "mode") == 0) {
    sscanf(rest, "%*d %*d %63s", word);
    r = c64_sprite_set_mode(SPRITE(n[1]), strcmp(word, "multicolor") == 0);
  } else if (strcmp(cmd, "color") == 0) {
    r = c64_sprite_set_color(SPRITE(n[1]), (int)n[2]);
  } else if (strcmp(cmd, "mc") == 0) {
    r = c64_sprite_set_multicolor(set, (int)n[1], (int)n[2]);
  } else if (strcmp(cmd, "expand") == 0) {
    sscanf(rest, "%*d %*d %63s", word);
    r = c64_sprite_toggle(SPRITE(n[1]), word);
  } else if (strcmp(cmd, "name") == 0) {
    const char *t = rest;
    for (i = 0; i < 2; i++) t = strchr(t, ' ') + 1;
    r = c64_set_text(SPRITE(n[1]), "name", t);
  } else if (strcmp(cmd, "set-name") == 0) {
    r = c64_set_text(set, "name", strchr(rest, ' ') + 1);
  } else if (strcmp(cmd, "paste") == 0) {
    r = c64_sprite_paste(SPRITE(n[1]), DATA(n[2]), j_get(SPRITE(n[2]), "mode"));
  } else if (strcmp(cmd, "add") == 0) {
    r = c64_add_sprite(set, j_get(SPRITE(n[1]), "mode"));
  } else if (strcmp(cmd, "dup") == 0) {
    r = c64_duplicate_sprite(set, (size_t)n[1]);
  } else if (strcmp(cmd, "remove") == 0) {
    r = c64_remove_sprite(set, (size_t)n[1]);
  } else if (strcmp(cmd, "move") == 0) {
    r = c64_move_sprite(set, (size_t)n[1], (size_t)n[2]);
  } else if (strcmp(cmd, "overlay") == 0) {
    r = c64_set_overlay(set, (size_t)n[1], n[2]);
  } else if (strcmp(cmd, "addoverlay") == 0) {
    r = c64_add_overlay(set, (size_t)n[1], NULL);
  } else if (strcmp(cmd, "anim-add") == 0) {
    r = c64_add_animation(set);
  } else if (strcmp(cmd, "anim-speed") == 0) {
    r = c64_animation_set_speed(set, (size_t)n[1], n[2]);
  } else if (strcmp(cmd, "anim-mode") == 0) {
    sscanf(rest, "%*d %*d %63s", word);
    r = c64_animation_set_loop(set, (size_t)n[1], strcmp(word, "loop") == 0);
  } else if (strcmp(cmd, "anim-frames") == 0) {
    size_t frames[16], nf = 0;
    const char *t = strchr(strchr(rest, ' ') + 1, ' ') + 1;
    while (*t && nf < 16) {
      frames[nf++] = (size_t)strtol(t, (char **)&t, 10);
      if (*t == ',') t++;
    }
    r = c64_animation_set_frames(set, (size_t)n[1], frames, nf);
  } else if (strcmp(cmd, "anim-remove") == 0) {
    r = c64_remove_animation(set, (size_t)n[1]);
  } else if (strcmp(cmd, "seq") == 0) {
    long seq[64];
    size_t len = c64_animation_sequence(set, (size_t)n[1], seq, 64), j;
    char *out = calloc(1, 64 * 6 + 1);
    for (j = 0; j < len && j < 64; j++) {
      sprintf(out + strlen(out), j ? ",%ld" : "%ld", seq[j]);
    }
    return out;
  } else if (strcmp(cmd, "render") == 0) {
    int8_t px[SPRITE_WIDTH * SPRITE_HEIGHT];
    char *out = calloc(1, sizeof px * 4 + 1);
    size_t j;
    c64_render_sprite(set, SPRITE(n[1]), n[2] == 1, px);
    for (j = 0; j < sizeof px; j++) sprintf(out + strlen(out), j ? ",%d" : "%d", px[j]);
    return out;
  } else if (strcmp(cmd, "set-add") == 0) {
    r = c64_add_sprite_set(project);
  } else if (strcmp(cmd, "set-dup") == 0) {
    r = c64_duplicate_asset(project, "spriteSets", (size_t)n[0]);
  } else if (strcmp(cmd, "set-remove") == 0) {
    r = c64_remove_sprite_set(project, (size_t)n[0]);
  } else {
    fprintf(stderr, "unknown command %s\n", cmd);
    r = -1;
  }
#undef SPRITE
#undef DATA
#undef MC
  if (r == 0) fprintf(stderr, "%s: out of memory?\n", line);
  if (r < 0) {
    char *out = malloc(6);
    strcpy(out, "error");
    return out;
  }
  {
    size_t len;
    return j_stringify(j_get(project, "spriteSets"), &len);
  }
}

static void test_sprite_script(void) {
  size_t len;
  char *file = slurp(FIXTURES "full.out.c64pad", &len);
  char *expected = slurp(FIXTURES "sprite-script.out", NULL);
  char *script = slurp(FIXTURES "sprite-script.txt", NULL);
  char err[200], *line, *save = NULL, *cursor;
  JNode *project = NULL;
  int steps = 0;

  CHECK(file && expected && script);
  if (!file || !expected || !script) goto done;
  CHECK(c64_project_load(file, len, &project, err, sizeof err) == MODEL_OK);
  if (!project) goto done;
  cursor = expected;
  for (line = strtok_r(script, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
    char header[256], *block, *next, *got;
    snprintf(header, sizeof header, "=== %s\n", line);
    CHECK(strncmp(cursor, header, strlen(header)) == 0);
    if (strncmp(cursor, header, strlen(header)) != 0) {
      fprintf(stderr, "script out of step at: %s\n", line);
      break;
    }
    block = cursor + strlen(header);
    next = strstr(block, "\n=== ");
    if (next) {
      *next = 0;
      cursor = next + 1;
    } else {
      block[strcspn(block, "")] = 0;
      if (block[0] && block[strlen(block) - 1] == '\n') block[strlen(block) - 1] = 0;
      cursor = block + strlen(block);
    }
    got = run_command(project, line);
    number_ids(got);
    number_ids(block);
    if (strcmp(got, block) != 0) {
      size_t i = 0;
      while (got[i] && got[i] == block[i]) i++;
      fprintf(stderr, "%s: differs at %lu\n  got:      %.80s\n  expected: %.80s\n", line,
              (unsigned long)i, got + (i > 30 ? i - 30 : 0), block + (i > 30 ? i - 30 : 0));
      CHECK(0);
    }
    free(got);
    steps++;
  }
  CHECK(steps > 60);
done:
  j_free(project);
  free(file);
  free(expected);
  free(script);
}

/* ---- undo */

static JNode *sample_project(void) {
  size_t len;
  char *file = slurp(FIXTURES "full.out.c64pad", &len), err[200];
  JNode *p = NULL;
  if (file) c64_project_load(file, len, &p, err, sizeof err);
  free(file);
  return p;
}

static const char *set_id(const JNode *p, size_t i) {
  return j_get(j_get(p, "spriteSets")->u.arr.items[i], "id")->u.text.s;
}

static const char *sprite_id(const JNode *set, size_t i) {
  return j_get(c64_sprite_at(set, i), "id")->u.text.s;
}

static void test_undo(void) {
  JNode *p = sample_project(), *set, *orig;
  Undo u;
  char sid[64], spid[64];
  uint8_t before[63];
  int i;
  CHECK(p != NULL);
  if (!p) return;
  undo_init(&u, 1 << 20, 5);
  set = j_get(p, "spriteSets")->u.arr.items[0];
  orig = j_clone(set);
  strcpy(sid, set_id(p, 0));
  strcpy(spid, sprite_id(set, 2));
  memcpy(before, c64_sprite_data(c64_sprite_at(set, 2)), 63);

  /* a stroke: three pixels in one group, one step */
  for (i = 0; i < 3; i++) {
    CHECK(undo_begin(&u, p, "spriteSets", sid, spid));
    bm_set(c64_sprite_data(c64_sprite_at(set, 2)), SPRITE_SHAPE, 1, i, 0, 3);
    CHECK(undo_commit(&u, p, "stroke-1") >= 0);
  }
  undo_close_group(&u, sid);
  CHECK(undo_can_undo(&u, sid) && !undo_can_redo(&u, sid));
  CHECK(u.hist[0].n == 1);
  /* no change, no step */
  undo_begin(&u, p, "spriteSets", sid, spid);
  CHECK(undo_commit(&u, p, NULL) == 0);
  CHECK(u.hist[0].n == 1);

  /* a structural step */
  undo_begin(&u, p, "spriteSets", sid, NULL);
  c64_duplicate_sprite(set, 0);
  CHECK(undo_commit(&u, p, NULL) == 1);
  CHECK(c64_sprite_count(set) == 7);

  CHECK(undo_undo(&u, p, sid));
  set = j_get(p, "spriteSets")->u.arr.items[0]; /* replaced: look again */
  CHECK(c64_sprite_count(set) == 5);
  CHECK(undo_undo(&u, p, sid));
  set = j_get(p, "spriteSets")->u.arr.items[0];
  CHECK(memcmp(c64_sprite_data(c64_sprite_at(set, 2)), before, 63) == 0);
  CHECK(j_equal(set, orig));
  CHECK(!undo_undo(&u, p, sid));
  CHECK(undo_redo(&u, p, sid) && undo_redo(&u, p, sid));
  set = j_get(p, "spriteSets")->u.arr.items[0];
  CHECK(c64_sprite_count(set) == 7);
  CHECK(!undo_redo(&u, p, sid));

  /* a new change after undo ends the redo steps */
  undo_undo(&u, p, sid);
  set = j_get(p, "spriteSets")->u.arr.items[0];
  undo_begin(&u, p, "spriteSets", sid, NULL);
  c64_sprite_set_multicolor(set, 1, 3);
  undo_commit(&u, p, NULL);
  CHECK(!undo_can_redo(&u, sid));

  /* the per-asset limit */
  for (i = 0; i < 10; i++) {
    undo_begin(&u, p, "spriteSets", sid, NULL);
    c64_sprite_set_multicolor(set, 2, i);
    undo_commit(&u, p, NULL);
  }
  CHECK(u.hist[0].n == 5);

  /* the memory budget keeps the newest step at least */
  undo_trim(&u, (size_t)-1);
  CHECK(u.bytes == 0 && u.hist[0].n == 0);
  u.budget = 1;
  undo_begin(&u, p, "spriteSets", sid, NULL);
  c64_sprite_set_multicolor(set, 2, 12);
  undo_commit(&u, p, NULL);
  CHECK(u.hist[0].n == 1);

  /* a step whose sprite is gone drops that history */
  undo_begin(&u, p, "spriteSets", sid, sprite_id(set, 4));
  bm_set(c64_sprite_data(c64_sprite_at(set, 4)), SPRITE_SHAPE, 1, 0, 0, 1);
  undo_commit(&u, p, NULL);
  c64_remove_sprite(set, 4);
  CHECK(!undo_undo(&u, p, sid));
  CHECK(!undo_can_undo(&u, sid));

  undo_clear(&u);
  CHECK(u.bytes == 0 && u.n_hist == 0);
  j_free(orig);
  j_free(p);
}

static int count_cell(int x, int y, void *ctx) {
  int *n = ctx;
  (void)x, (void)y;
  return ++*n < 100;
}

static void test_line(void) {
  int n = 0;
  bm_line(0, 0, 5, 2, count_cell, &n);
  CHECK(n == 6);
  n = 0;
  bm_line(3, 3, 3, 3, count_cell, &n);
  CHECK(n == 1);
  n = 0;
  bm_line(10, 0, 0, 10, count_cell, &n);
  CHECK(n == 11);
}

void test_sprites(void) {
  test_bitmap_ops();
  test_sprite_script();
  test_undo();
  test_line();
}
