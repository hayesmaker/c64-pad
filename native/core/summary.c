/*
 * The projects page's summary of a .c64pad file (see summary.h).
 *
 * The fast path walks the JSON once without building it. Only the few values
 * it shows are decoded, each by handing its token to j_parse(), so escapes,
 * surrogates and bad UTF-8 come out exactly as in a full load. Anything it is
 * not sure of falls back to c64_project_load().
 */
#include "summary.h"

#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "text.h"

#define MAX_DEPTH 64

typedef struct Span {
  const char *s;
  size_t n; /* 0: not seen */
} Span;

typedef struct Scan {
  const char *p, *end;
  int bad; /* not plain JSON as far as this scanner can tell */
} Scan;

/* The fields of the last "project" member, and the file's "format". */
typedef struct Found {
  Span format, version, name, program, designed, updated;
  long counts[3]; /* -1: missing or not an array */
  int has_project, project_ok;
} Found;

static void ws(Scan *sc) {
  while (sc->p < sc->end &&
         (*sc->p == ' ' || *sc->p == '\t' || *sc->p == '\n' || *sc->p == '\r')) {
    sc->p++;
  }
}

/* A string token, quotes included; sc->p is on the opening quote. */
static Span string_token(Scan *sc) {
  Span t = {sc->p, 0};
  const char *q = sc->p + 1;
  while (q < sc->end && *q != '"') {
    unsigned char c = (unsigned char)*q;
    if (c < 0x20) break;
    q += (c == '\\' && q + 1 < sc->end) ? 2 : 1;
  }
  if (q >= sc->end || *q != '"') {
    sc->bad = 1;
    return t;
  }
  t.n = (size_t)(q + 1 - sc->p);
  sc->p = q + 1;
  return t;
}

static void skip_value(Scan *sc, int depth);

/* Skips an array, returning how many items it has. */
static long skip_array(Scan *sc, int depth) {
  long n = 0;
  sc->p++;
  ws(sc);
  if (sc->p < sc->end && *sc->p == ']') {
    sc->p++;
    return 0;
  }
  while (!sc->bad) {
    ws(sc);
    skip_value(sc, depth + 1);
    n++;
    ws(sc);
    if (sc->p < sc->end && *sc->p == ',') {
      sc->p++;
      continue;
    }
    if (sc->p < sc->end && *sc->p == ']') {
      sc->p++;
      break;
    }
    sc->bad = 1;
  }
  return n;
}

/* Walks an object, calling member(key, value start) for each member, which
   must consume the value. With member NULL the values are skipped. */
static void walk_object(Scan *sc, int depth, void (*member)(Scan *, Span, int, void *),
                        void *ctx) {
  sc->p++;
  ws(sc);
  if (sc->p < sc->end && *sc->p == '}') {
    sc->p++;
    return;
  }
  while (!sc->bad) {
    Span key;
    ws(sc);
    if (sc->p >= sc->end || *sc->p != '"') {
      sc->bad = 1;
      break;
    }
    key = string_token(sc);
    ws(sc);
    if (sc->bad || sc->p >= sc->end || *sc->p != ':') {
      sc->bad = 1;
      break;
    }
    sc->p++;
    ws(sc);
    if (member) member(sc, key, depth, ctx);
    else skip_value(sc, depth + 1);
    ws(sc);
    if (sc->p < sc->end && *sc->p == ',') {
      sc->p++;
      continue;
    }
    if (sc->p < sc->end && *sc->p == '}') {
      sc->p++;
      break;
    }
    sc->bad = 1;
  }
}

static void skip_value(Scan *sc, int depth) {
  if (depth > MAX_DEPTH || sc->p >= sc->end) {
    sc->bad = 1;
    return;
  }
  switch (*sc->p) {
    case '"': string_token(sc); return;
    case '[': skip_array(sc, depth); return;
    case '{': walk_object(sc, depth, NULL, NULL); return;
    case 't':
    case 'f':
    case 'n': {
      static const char *words[3] = {"true", "false", "null"};
      int i;
      for (i = 0; i < 3; i++) {
        size_t n = strlen(words[i]);
        if ((size_t)(sc->end - sc->p) >= n && memcmp(sc->p, words[i], n) == 0) {
          sc->p += n;
          return;
        }
      }
      sc->bad = 1;
      return;
    }
    default:
      if (*sc->p == '-' || (*sc->p >= '0' && *sc->p <= '9')) {
        while (sc->p < sc->end &&
               ((*sc->p >= '0' && *sc->p <= '9') || *sc->p == '-' || *sc->p == '+' ||
                *sc->p == '.' || *sc->p == 'e' || *sc->p == 'E')) {
          sc->p++;
        }
        return;
      }
      sc->bad = 1;
  }
}

/* Whether a key token is `want`. Keys with escapes are left to a full load. */
static int key_is(Scan *sc, Span key, const char *want) {
  size_t n = strlen(want);
  if (memchr(key.s, '\\', key.n)) sc->bad = 1;
  return key.n == n + 2 && memcmp(key.s + 1, want, n) == 0;
}

/* A value that must be a string to take the fast path. */
static void take_string(Scan *sc, Span *out) {
  if (sc->p < sc->end && *sc->p == '"') {
    *out = string_token(sc);
  } else {
    out->n = 0;
    out->s = NULL;
    skip_value(sc, 1);
    sc->bad = 1; /* String(value) and friends: leave it to a full load */
  }
}

static void project_member(Scan *sc, Span key, int depth, void *ctx) {
  static const char *lists[3] = {"spriteSets", "charsets", "maps"};
  Found *f = ctx;
  int i;
  if (key_is(sc, key, "version")) {
    Span t = {sc->p, 0};
    skip_value(sc, depth + 1);
    t.n = (size_t)(sc->p - t.s);
    f->version = t;
    return;
  }
  if (key_is(sc, key, "name")) {
    take_string(sc, &f->name);
    return;
  }
  if (key_is(sc, key, "program")) {
    take_string(sc, &f->program);
    return;
  }
  if (key_is(sc, key, "dateDesigned")) {
    take_string(sc, &f->designed);
    return;
  }
  if (key_is(sc, key, "updatedAt")) {
    take_string(sc, &f->updated);
    return;
  }
  for (i = 0; i < 3; i++) {
    if (key_is(sc, key, lists[i])) {
      if (sc->p < sc->end && *sc->p == '[') {
        f->counts[i] = skip_array(sc, depth + 1);
      } else {
        f->counts[i] = -1;
        skip_value(sc, depth + 1);
      }
      return;
    }
  }
  skip_value(sc, depth + 1);
}

static void file_member(Scan *sc, Span key, int depth, void *ctx) {
  Found *f = ctx;
  if (key_is(sc, key, "format")) {
    Span t = {sc->p, 0};
    skip_value(sc, depth + 1);
    t.n = (size_t)(sc->p - t.s);
    f->format = t;
  } else if (key_is(sc, key, "project")) {
    /* a repeated member replaces the earlier one entirely */
    Found fresh;
    memset(&fresh, 0, sizeof fresh);
    fresh.format = f->format;
    fresh.counts[0] = fresh.counts[1] = fresh.counts[2] = -1;
    *f = fresh;
    f->has_project = 1;
    if (sc->p < sc->end && *sc->p == '{') {
      walk_object(sc, depth + 1, project_member, f);
      f->project_ok = 1;
    } else {
      skip_value(sc, depth + 1);
    }
  } else {
    skip_value(sc, depth + 1);
  }
}

/* A token decoded by the real parser: the string it holds, or NULL. */
static JNode *decode(Span t, JType want) {
  JNode *n;
  if (!t.n) return NULL;
  n = j_parse(t.s, t.n, NULL, 0);
  if (n && n->type != want) {
    j_free(n);
    n = NULL;
  }
  return n;
}

static int copy_text(Span t, char *out, size_t size) {
  JNode *n = decode(t, J_STRING);
  if (!n) return 0;
  c64_to_latin1(n->u.text.s, n->u.text.len, out, size, 1);
  j_free(n);
  return 1;
}

static int fast_path(const char *text, size_t len, ProjectSummary *out) {
  Scan sc;
  Found f;
  JNode *n;
  long v = 0;
  int ok;

  memset(&f, 0, sizeof f);
  f.counts[0] = f.counts[1] = f.counts[2] = -1;
  sc.p = text;
  sc.end = text + len;
  sc.bad = 0;
  if (len >= 3 && memcmp(text, "\xef\xbb\xbf", 3) == 0) sc.p += 3;
  ws(&sc);
  if (sc.p >= sc.end || *sc.p != '{') return 0;
  walk_object(&sc, 1, file_member, &f);
  ws(&sc);
  if (sc.bad || sc.p != sc.end || !f.project_ok) return 0;
  if (f.counts[0] < 0 || f.counts[1] < 0 || f.counts[2] < 0) return 0;
  if (!f.name.n || !f.updated.n) return 0; /* String(undefined) */

  n = decode(f.format, J_STRING);
  ok = n && n->u.text.len == strlen(PROJECT_FILE_FORMAT) &&
       memcmp(n->u.text.s, PROJECT_FILE_FORMAT, n->u.text.len) == 0;
  j_free(n);
  if (!ok) return 0;
  n = decode(f.version, J_NUMBER);
  ok = n && j_as_int(n, &v) && v == PROJECT_VERSION;
  j_free(n);
  if (!ok) return 0;

  memset(out, 0, sizeof *out);
  if (!copy_text(f.name, out->name, sizeof out->name) ||
      !copy_text(f.updated, out->updated, sizeof out->updated)) {
    return 0;
  }
  /* String(value ?? ''): missing is "", anything else must be a string */
  if (f.program.n && !copy_text(f.program, out->program, sizeof out->program)) return 0;
  if (f.designed.n && !copy_text(f.designed, out->designed, sizeof out->designed)) {
    return 0;
  }
  out->sprites = f.counts[0];
  out->charsets = f.counts[1];
  out->maps = f.counts[2];
  return 1;
}

ModelStatus c64_project_summary(const char *text, size_t len, ProjectSummary *out,
                                char *err, size_t errlen,
                                int (*full_load_ok)(size_t len)) {
  JNode *p = NULL;
  ModelStatus st;
  size_t slen;
  const char *s;

  if (err && errlen) err[0] = 0;
  if (fast_path(text, len, out)) return MODEL_OK;

  memset(out, 0, sizeof *out);
  if (full_load_ok && !full_load_ok(len)) {
    if (err && errlen) {
      strncpy(err, "Not enough memory to read this project", errlen - 1);
      err[errlen - 1] = 0;
    }
    return MODEL_NO_MEMORY;
  }
  st = c64_project_load(text, len, &p, err, errlen);
  if (st != MODEL_OK) return st;
  s = c64_text(p, "name", &slen);
  c64_to_latin1(s, slen, out->name, sizeof out->name, 1);
  s = c64_text(p, "program", &slen);
  c64_to_latin1(s, slen, out->program, sizeof out->program, 1);
  s = c64_text(p, "dateDesigned", &slen);
  c64_to_latin1(s, slen, out->designed, sizeof out->designed, 1);
  s = c64_text(p, "updatedAt", &slen);
  c64_to_latin1(s, slen, out->updated, sizeof out->updated, 1);
  out->sprites = (long)c64_count(p, "spriteSets");
  out->charsets = (long)c64_count(p, "charsets");
  out->maps = (long)c64_count(p, "maps");
  j_free(p);
  return MODEL_OK;
}
