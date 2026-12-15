/*
 * Charset editing against the app: a script of charset edits
 * (charset-script.txt / .out, written by tools/gen-fixtures.ts with the
 * TypeScript functions), plus undo of charsets.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/core/bitmap.h"
#include "../src/core/charset.h"
#include "../src/core/model.h"
#include "../src/core/sprites.h"
#include "../src/core/undo.h"
#include "test.h"

#define FIXTURES "tests/fixtures/"

static JNode *charset_at(JNode *project, long i) {
  JNode *l = j_get(project, "charsets");
  return l && i >= 0 && (size_t)i < l->u.arr.n ? l->u.arr.items[i] : NULL;
}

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

static char *numbers(const int *v, size_t n) {
  char *out = calloc(1, n * 5 + 1);
  size_t i;
  for (i = 0; i < n; i++) sprintf(out + strlen(out), i ? ",%d" : "%d", v[i]);
  return out;
}

static CharSlot slot_named(const char *s) {
  static const char *const names[] = {"background", "multicolor1", "multicolor2",
                                      "char",       "screen1",     "screen2",
                                      "ecm1",       "ecm2",        "ecm3"};
  int i;
  for (i = 0; i < 9; i++) {
    if (strcmp(s, names[i]) == 0) return (CharSlot)i;
  }
  return SLOT_BACKGROUND;
}

static PetsciiSet petscii_named(const char *s) {
  return strcmp(s, "upper") == 0 ? PETSCII_UPPER : strcmp(s, "lower") == 0 ? PETSCII_LOWER
                                                                            : PETSCII_NONE;
}

/* The text after the first `words` words of rest. */
static const char *after_words(const char *rest, int words) {
  const char *t = rest;
  while (words-- > 0) {
    t = strchr(t, ' ');
    if (!t) return "";
    t++;
  }
  return t;
}

/* Runs one script command; returns its result (malloc'd). */
static char *run_command(JNode *project, const char *line) {
  char cmd[24], rest[200], word[64];
  long n[8] = {0};
  int r = 1, i;
  JNode *cs;
  uint8_t *d;
  rest[0] = word[0] = 0;
  sscanf(line, "%23s %199[^\n]", cmd, rest);
  sscanf(rest, "%ld %ld %ld %ld %ld", &n[0], &n[1], &n[2], &n[3], &n[4]);
  cs = charset_at(project, n[0]);
  d = cs ? c64_char_data(cs, (size_t)n[1]) : NULL;
#define MC c64_char_mc(cs, (size_t)n[1])
#define NEED_DATA \
  if (!d) {       \
    r = -1;       \
    goto result;  \
  }
  if (strcmp(cmd, "count") == 0) {
    char out[64];
    snprintf(out, sizeof out, "%lu %lu %lu", (unsigned long)c64_charset_size(cs),
             (unsigned long)c64_char_count(cs), (unsigned long)c64_code_count(cs));
    return dup_str(out);
  } else if (strcmp(cmd, "names") == 0) {
    JNode *l = j_get(project, "charsets");
    char *out = calloc(1, 1024);
    size_t k;
    for (k = 0; k < l->u.arr.n; k++) {
      if (k) strcat(out, "|");
      strcat(out, c64_text(l->u.arr.items[k], "name", NULL));
    }
    return out;
  } else if (strcmp(cmd, "pixel") == 0) {
    NEED_DATA
    r = bm_set(d, CHAR_SHAPE, MC, (int)n[2], (int)n[3], (int)n[4]) >= 0 ? 1 : -1;
  } else if (strcmp(cmd, "fill") == 0) {
    NEED_DATA
    bm_fill(d, CHAR_SHAPE, MC, (int)n[2], (int)n[3], (int)n[4]);
  } else if (strcmp(cmd, "fliph") == 0) {
    NEED_DATA
    bm_flip_h(d, CHAR_SHAPE, MC);
  } else if (strcmp(cmd, "flipv") == 0) {
    NEED_DATA
    bm_flip_v(d, CHAR_SHAPE, MC);
  } else if (strcmp(cmd, "shift") == 0) {
    NEED_DATA
    bm_shift(d, CHAR_SHAPE, MC, (int)n[2], (int)n[3]);
  } else if (strcmp(cmd, "invert") == 0) {
    NEED_DATA
    bm_invert(d, CHAR_BYTES);
  } else if (strcmp(cmd, "clear") == 0) {
    NEED_DATA
    memset(d, 0, CHAR_BYTES);
  } else if (strcmp(cmd, "rotate") == 0) {
    r = c64_char_rotate(cs, (size_t)n[1]);
  } else if (strcmp(cmd, "mcflag") == 0) {
    r = c64_char_set_mc(cs, (size_t)n[1], n[2] == 1);
  } else if (strcmp(cmd, "slot") == 0) {
    sscanf(rest, "%*d %*d %63s %ld", word, &n[3]);
    r = c64_set_slot_color(cs, (size_t)n[1], slot_named(word), (int)n[3]);
  } else if (strcmp(cmd, "attr") == 0) {
    r = c64_char_set_attribute(cs, (size_t)n[1], (int)n[2]);
  } else if (strcmp(cmd, "attrname") == 0) {
    r = c64_charset_set_attribute_name(cs, (int)n[1], after_words(rest, 2));
  } else if (strcmp(cmd, "label") == 0) {
    char out[64];
    c64_attribute_label(cs, (int)n[1], out, sizeof out);
    return dup_str(out);
  } else if (strcmp(cmd, "copy") == 0) {
    r = c64_char_copy(cs, (size_t)n[1], (size_t)n[2]);
  } else if (strcmp(cmd, "swap") == 0) {
    r = c64_char_swap(cs, (size_t)n[1], (size_t)n[2]);
  } else if (strcmp(cmd, "paste") == 0) {
    uint8_t clip[CHAR_BYTES];
    const uint8_t *from = c64_char_data(cs, (size_t)n[2]);
    if (!from) {
      r = -1;
    } else {
      memcpy(clip, from, CHAR_BYTES);
      r = c64_char_paste(cs, (size_t)n[1], clip, j_get(cs, "colors")->u.bytes.p[n[2]],
                         c64_char_attribute(cs, (size_t)n[2]));
    }
  } else if (strcmp(cmd, "render") == 0) {
    uint8_t px[64];
    int v[64];
    c64_render_char(cs, (size_t)n[1], (int)n[2], px);
    for (i = 0; i < 64; i++) v[i] = px[i];
    return numbers(v, 64);
  } else if (strcmp(cmd, "look") == 0) {
    int8_t px[64];
    int v[64];
    c64_char_look(cs, (size_t)n[1], px);
    for (i = 0; i < 64; i++) v[i] = px[i];
    return numbers(v, 64);
  } else if (strcmp(cmd, "mode") == 0) {
    CharsetMode m;
    sscanf(rest, "%*d %63s", word);
    for (m = CS_HIRES; m <= CS_BITMAP; m++) {
      if (strcmp(word, c64_charset_mode_name(m)) == 0) break;
    }
    r = c64_charset_set_mode(cs, m);
  } else if (strcmp(cmd, "trimmed") == 0) {
    char out[32];
    snprintf(out, sizeof out, "%lu", (unsigned long)c64_charset_trimmed_size(project, cs));
    return dup_str(out);
  } else if (strcmp(cmd, "trim") == 0) {
    r = c64_charset_resize(cs, c64_charset_trimmed_size(project, cs));
  } else if (strcmp(cmd, "resize") == 0) {
    r = c64_charset_resize(cs, (size_t)n[1]);
  } else if (strcmp(cmd, "fillall") == 0) {
    sscanf(rest, "%*d %63s", word);
    r = c64_charset_fill(cs, petscii_named(word));
  } else if (strcmp(cmd, "cs-add") == 0) {
    const char *name = after_words(rest, 1);
    sscanf(rest, "%63s", word);
    r = c64_add_charset(project, strcmp(name, "-") == 0 ? NULL : name, petscii_named(word));
  } else if (strcmp(cmd, "cs-name") == 0) {
    r = c64_set_text(cs, "name", after_words(rest, 1));
  } else if (strcmp(cmd, "cs-dup") == 0) {
    r = c64_duplicate_asset(project, "charsets", (size_t)n[0]);
  } else if (strcmp(cmd, "cs-remove") == 0) {
    int words = sscanf(rest, "%ld %ld", &n[0], &n[1]);
    r = c64_remove_charset(project, (size_t)n[0], words > 1 ? n[1] : -1);
  } else if (strcmp(cmd, "switchmap") == 0) {
    r = c64_switch_map_charset(project, (size_t)n[0], (size_t)n[1]);
  } else {
    fprintf(stderr, "unknown command %s\n", cmd);
    r = -1;
  }
#undef MC
#undef NEED_DATA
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

static void test_charset_script(void) {
  size_t len;
  char *file = slurp(FIXTURES "full.out.c64pad", &len);
  char *expected = slurp(FIXTURES "charset-script.out", NULL);
  char *script = slurp(FIXTURES "charset-script.txt", NULL);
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
      fprintf(stderr, "charset script out of step at: %s\n", line);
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
  CHECK(steps > 100);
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

/* ---- undo of charsets: steps keep only what changed */

static void test_charset_undo(void) {
  size_t len;
  char *file = slurp(FIXTURES "full.out.c64pad", &len), err[200], id[64], *orig_text, *t;
  JNode *p = NULL, *cs;
  Undo u;
  int i;
  CHECK(file != NULL);
  if (!file) return;
  CHECK(c64_project_load(file, len, &p, err, sizeof err) == MODEL_OK);
  free(file);
  if (!p) return;
  undo_init(&u, 1 << 20, 100);
  cs = charset_at(p, 3); /* the 1024-tile bitmap charset */
  strcpy(id, c64_text(cs, "id", NULL));
  orig_text = project_text(p);

  /* a stroke over two tiles: one small step */
  for (i = 0; i < 4; i++) {
    CHECK(undo_begin(&u, p, "charsets", id, NULL));
    bm_set(c64_char_data(cs, (size_t)(500 + i / 2)), CHAR_SHAPE, 1, i % 4, 3,
           (bm_get(c64_char_data(cs, (size_t)(500 + i / 2)), CHAR_SHAPE, 1, i % 4, 3) + 1) & 3);
    CHECK(undo_commit(&u, p, "stroke-1") == 1);
  }
  CHECK(u.hist[0].n == 1);
  CHECK(u.hist[0].steps[0].patched);
  CHECK(u.bytes < 400); /* not two copies of an 11 KB charset */
  undo_close_group(&u, id);

  /* a register and a char colour: whole values and a byte run */
  undo_begin(&u, p, "charsets", id, NULL);
  CHECK(c64_set_slot_color(cs, 7, SLOT_SCREEN1, 2) == 1);
  CHECK(c64_set_slot_color(cs, 0, SLOT_BACKGROUND, 9) == 1);
  CHECK(undo_commit(&u, p, NULL) == 1);
  CHECK(u.hist[0].n == 2 && u.hist[0].steps[1].n_patches == 2);

  /* resizing changes lengths: whole values, still undone exactly */
  undo_begin(&u, p, "charsets", id, NULL);
  CHECK(c64_charset_resize(cs, 512) == 1);
  CHECK(undo_commit(&u, p, NULL) == 1);
  CHECK(c64_charset_size(charset_at(p, 3)) == 512);

  for (i = 0; i < 3; i++) CHECK(undo_undo(&u, p, id));
  CHECK(!undo_can_undo(&u, id));
  t = project_text(p);
  CHECK(strcmp(t, orig_text) == 0);
  free(t);
  for (i = 0; i < 3; i++) CHECK(undo_redo(&u, p, id));
  CHECK(c64_charset_size(charset_at(p, 3)) == 512);
  CHECK(c64_charset_register(charset_at(p, 3), SLOT_BACKGROUND) == 9);
  for (i = 0; i < 3; i++) CHECK(undo_undo(&u, p, id));
  t = project_text(p);
  CHECK(strcmp(t, orig_text) == 0);
  free(t);

  /* a group that grows a run on both sides, then comes back */
  cs = charset_at(p, 0);
  strcpy(id, c64_text(cs, "id", NULL));
  undo_close_group(&u, id);
  {
    uint8_t *d0 = c64_char_data(cs, 100), *d1 = c64_char_data(cs, 90), *d2 = c64_char_data(cs, 110);
    uint8_t keep = d0[0];
    undo_begin(&u, p, "charsets", id, NULL);
    d0[0] ^= 0xff;
    undo_commit(&u, p, "g");
    undo_begin(&u, p, "charsets", id, NULL);
    d1[3] ^= 0x0f;
    undo_commit(&u, p, "g");
    undo_begin(&u, p, "charsets", id, NULL);
    d2[7] ^= 0xf0;
    undo_commit(&u, p, "g");
    undo_begin(&u, p, "charsets", id, NULL);
    d0[0] = keep;
    undo_commit(&u, p, "g");
    CHECK(undo_undo(&u, p, id));
  }
  t = project_text(p);
  CHECK(strcmp(t, orig_text) == 0);
  free(t);

  free(orig_text);
  undo_clear(&u);
  j_free(p);
}

void test_charsets(void) {
  test_charset_script();
  test_charset_undo();
}
