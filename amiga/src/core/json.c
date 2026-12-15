#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- growable output buffer */

typedef struct Buf {
  char *p;
  size_t n, cap;
  int oom;
} Buf;

static void buf_put(Buf *b, const char *s, size_t len) {
  if (b->oom) return;
  if (b->n + len + 1 > b->cap) {
    size_t cap = b->cap ? b->cap : 256;
    char *p;
    while (cap < b->n + len + 1) cap *= 2;
    p = realloc(b->p, cap);
    if (!p) {
      b->oom = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  memcpy(b->p + b->n, s, len);
  b->n += len;
  b->p[b->n] = 0;
}

static void buf_str(Buf *b, const char *s) { buf_put(b, s, strlen(s)); }
static void buf_ch(Buf *b, char c) { buf_put(b, &c, 1); }

/* Encodes a code point (surrogates included: WTF-8). */
static void buf_cp(Buf *b, unsigned long cp) {
  char u[4];
  if (cp < 0x80) {
    buf_ch(b, (char)cp);
  } else if (cp < 0x800) {
    u[0] = (char)(0xc0 | (cp >> 6));
    u[1] = (char)(0x80 | (cp & 0x3f));
    buf_put(b, u, 2);
  } else if (cp < 0x10000) {
    u[0] = (char)(0xe0 | (cp >> 12));
    u[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
    u[2] = (char)(0x80 | (cp & 0x3f));
    buf_put(b, u, 3);
  } else {
    u[0] = (char)(0xf0 | (cp >> 18));
    u[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
    u[2] = (char)(0x80 | ((cp >> 6) & 0x3f));
    u[3] = (char)(0x80 | (cp & 0x3f));
    buf_put(b, u, 4);
  }
}

static JStr jstr_take(Buf *b) {
  JStr s;
  if (!b->p && !b->oom) buf_put(b, "", 0);
  s.s = b->p;
  s.len = b->n;
  return s;
}

static int jstr_dup(JStr *out, const char *s, size_t len) {
  out->s = malloc(len + 1);
  if (!out->s) return 0;
  memcpy(out->s, s, len);
  out->s[len] = 0;
  out->len = len;
  return 1;
}

/* ---- nodes */

static JNode *node_new(JType type) {
  JNode *n = calloc(1, sizeof(JNode));
  if (n) n->type = type;
  return n;
}

void j_free(JNode *n) {
  size_t i;
  if (!n) return;
  switch (n->type) {
    case J_NUMBER:
    case J_STRING:
      free(n->u.text.s);
      break;
    case J_ARRAY:
      for (i = 0; i < n->u.arr.n; i++) j_free(n->u.arr.items[i]);
      free(n->u.arr.items);
      break;
    case J_OBJECT:
      for (i = 0; i < n->u.obj.n; i++) {
        free(n->u.obj.keys[i].s);
        j_free(n->u.obj.vals[i]);
      }
      free(n->u.obj.keys);
      free(n->u.obj.vals);
      break;
    case J_BYTES:
      free(n->u.bytes.p);
      break;
    case J_WORDS:
      free(n->u.words.p);
      break;
    default:
      break;
  }
  free(n);
}

JNode *j_null(void) { return node_new(J_NULL); }
JNode *j_bool(int v) { return node_new(v ? J_TRUE : J_FALSE); }
JNode *j_array(void) { return node_new(J_ARRAY); }
JNode *j_object(void) { return node_new(J_OBJECT); }

static JNode *text_node(JType type, const char *s, size_t len) {
  JNode *n = node_new(type);
  if (n && !jstr_dup(&n->u.text, s, len)) {
    free(n);
    return NULL;
  }
  return n;
}

JNode *j_string_len(const char *s, size_t len) {
  return text_node(J_STRING, s, len);
}
JNode *j_string(const char *s) { return j_string_len(s, strlen(s)); }

JNode *j_int(long v) {
  char t[24];
  sprintf(t, "%ld", v);
  return text_node(J_NUMBER, t, strlen(t));
}

JNode *j_bytes(size_t count) {
  JNode *n = node_new(J_BYTES);
  if (!n) return NULL;
  n->u.bytes.p = calloc(count ? count : 1, 1);
  n->u.bytes.n = count;
  if (!n->u.bytes.p) {
    free(n);
    return NULL;
  }
  return n;
}

JNode *j_words(size_t count) {
  JNode *n = node_new(J_WORDS);
  if (!n) return NULL;
  n->u.words.p = calloc(count ? count : 1, 2);
  n->u.words.n = count;
  if (!n->u.words.p) {
    free(n);
    return NULL;
  }
  return n;
}

static int find_key(const JNode *obj, const char *key, size_t klen) {
  size_t i;
  for (i = 0; i < obj->u.obj.n; i++) {
    const JStr *k = &obj->u.obj.keys[i];
    if (k->len == klen && memcmp(k->s, key, klen) == 0) return (int)i;
  }
  return -1;
}

JNode *j_get(const JNode *obj, const char *key) {
  int i;
  if (!obj || obj->type != J_OBJECT) return NULL;
  i = find_key(obj, key, strlen(key));
  return i < 0 ? NULL : obj->u.obj.vals[i];
}

int j_set_len(JNode *obj, const char *key, size_t klen, JNode *val) {
  int i;
  if (!val) return 0;
  i = find_key(obj, key, klen);
  if (i >= 0) {
    if (obj->u.obj.vals[i] != val) j_free(obj->u.obj.vals[i]);
    obj->u.obj.vals[i] = val;
    return 1;
  }
  if (obj->u.obj.n == obj->u.obj.cap) {
    size_t cap = obj->u.obj.cap ? obj->u.obj.cap * 2 : 8;
    JStr *keys = realloc(obj->u.obj.keys, cap * sizeof(JStr));
    JNode **vals;
    if (!keys) goto oom;
    obj->u.obj.keys = keys;
    vals = realloc(obj->u.obj.vals, cap * sizeof(JNode *));
    if (!vals) goto oom;
    obj->u.obj.vals = vals;
    obj->u.obj.cap = cap;
  }
  if (!jstr_dup(&obj->u.obj.keys[obj->u.obj.n], key, klen)) goto oom;
  obj->u.obj.vals[obj->u.obj.n++] = val;
  return 1;
oom:
  j_free(val);
  return 0;
}

int j_set(JNode *obj, const char *key, JNode *val) {
  return j_set_len(obj, key, strlen(key), val);
}

int j_remove(JNode *obj, const char *key) {
  int i = find_key(obj, key, strlen(key));
  size_t rest;
  if (i < 0) return 0;
  free(obj->u.obj.keys[i].s);
  j_free(obj->u.obj.vals[i]);
  rest = obj->u.obj.n - (size_t)i - 1;
  memmove(&obj->u.obj.keys[i], &obj->u.obj.keys[i + 1], rest * sizeof(JStr));
  memmove(&obj->u.obj.vals[i], &obj->u.obj.vals[i + 1],
          rest * sizeof(JNode *));
  obj->u.obj.n--;
  return 1;
}

int j_push(JNode *arr, JNode *val) {
  if (!val) return 0;
  if (arr->u.arr.n == arr->u.arr.cap) {
    size_t cap = arr->u.arr.cap ? arr->u.arr.cap * 2 : 8;
    JNode **items = realloc(arr->u.arr.items, cap * sizeof(JNode *));
    if (!items) {
      j_free(val);
      return 0;
    }
    arr->u.arr.items = items;
    arr->u.arr.cap = cap;
  }
  arr->u.arr.items[arr->u.arr.n++] = val;
  return 1;
}

JNode *j_clone(const JNode *n) {
  JNode *c;
  size_t i;
  if (!n) return NULL;
  switch (n->type) {
    case J_NUMBER:
    case J_STRING:
      return text_node(n->type, n->u.text.s, n->u.text.len);
    case J_ARRAY:
      c = j_array();
      for (i = 0; c && i < n->u.arr.n; i++) {
        if (!j_push(c, j_clone(n->u.arr.items[i]))) {
          j_free(c);
          return NULL;
        }
      }
      return c;
    case J_OBJECT:
      c = j_object();
      for (i = 0; c && i < n->u.obj.n; i++) {
        const JStr *k = &n->u.obj.keys[i];
        if (!j_set_len(c, k->s, k->len, j_clone(n->u.obj.vals[i]))) {
          j_free(c);
          return NULL;
        }
      }
      return c;
    case J_BYTES:
      c = j_bytes(n->u.bytes.n);
      if (c) memcpy(c->u.bytes.p, n->u.bytes.p, n->u.bytes.n);
      return c;
    case J_WORDS:
      c = j_words(n->u.words.n);
      if (c) memcpy(c->u.words.p, n->u.words.p, n->u.words.n * 2);
      return c;
    default:
      return node_new(n->type);
  }
}

int j_equal(const JNode *a, const JNode *b) {
  size_t i;
  if (a == b) return 1;
  if (!a || !b || a->type != b->type) return 0;
  switch (a->type) {
    case J_NUMBER:
    case J_STRING:
      return a->u.text.len == b->u.text.len &&
             memcmp(a->u.text.s, b->u.text.s, a->u.text.len) == 0;
    case J_ARRAY:
      if (a->u.arr.n != b->u.arr.n) return 0;
      for (i = 0; i < a->u.arr.n; i++) {
        if (!j_equal(a->u.arr.items[i], b->u.arr.items[i])) return 0;
      }
      return 1;
    case J_OBJECT:
      if (a->u.obj.n != b->u.obj.n) return 0;
      for (i = 0; i < a->u.obj.n; i++) {
        const JStr *ka = &a->u.obj.keys[i], *kb = &b->u.obj.keys[i];
        if (ka->len != kb->len || memcmp(ka->s, kb->s, ka->len) != 0) return 0;
        if (!j_equal(a->u.obj.vals[i], b->u.obj.vals[i])) return 0;
      }
      return 1;
    case J_BYTES:
      return a->u.bytes.n == b->u.bytes.n &&
             memcmp(a->u.bytes.p, b->u.bytes.p, a->u.bytes.n) == 0;
    case J_WORDS:
      return a->u.words.n == b->u.words.n &&
             memcmp(a->u.words.p, b->u.words.p, a->u.words.n * 2) == 0;
    default:
      return 1;
  }
}

size_t j_mem_size(const JNode *n) {
  size_t size, i;
  if (!n) return 0;
  size = sizeof(JNode) + 8; /* allocator overhead, roughly */
  switch (n->type) {
    case J_NUMBER:
    case J_STRING:
      return size + n->u.text.len + 1 + 8;
    case J_ARRAY:
      size += n->u.arr.cap * sizeof(JNode *) + 8;
      for (i = 0; i < n->u.arr.n; i++) size += j_mem_size(n->u.arr.items[i]);
      return size;
    case J_OBJECT:
      size += n->u.obj.cap * (sizeof(JStr) + sizeof(JNode *)) + 16;
      for (i = 0; i < n->u.obj.n; i++) {
        size += n->u.obj.keys[i].len + 1 + 8 + j_mem_size(n->u.obj.vals[i]);
      }
      return size;
    case J_BYTES:
      return size + n->u.bytes.n + 8;
    case J_WORDS:
      return size + n->u.words.n * 2 + 8;
    default:
      return size;
  }
}

int j_insert(JNode *arr, size_t index, JNode *val) {
  size_t n;
  if (!j_push(arr, val)) return 0;
  n = arr->u.arr.n;
  if (index < n - 1) {
    memmove(&arr->u.arr.items[index + 1], &arr->u.arr.items[index],
            (n - 1 - index) * sizeof(JNode *));
    arr->u.arr.items[index] = val;
  }
  return 1;
}

JNode *j_take_at(JNode *arr, size_t index) {
  JNode *v;
  if (!arr || arr->type != J_ARRAY || index >= arr->u.arr.n) return NULL;
  v = arr->u.arr.items[index];
  memmove(&arr->u.arr.items[index], &arr->u.arr.items[index + 1],
          (arr->u.arr.n - index - 1) * sizeof(JNode *));
  arr->u.arr.n--;
  return v;
}

int j_is_string(const JNode *n, const char *s) {
  return n && n->type == J_STRING && n->u.text.len == strlen(s) &&
         memcmp(n->u.text.s, s, n->u.text.len) == 0;
}

int j_as_int(const JNode *n, long *out) {
  const char *s;
  size_t i = 0, digits;
  if (!n || n->type != J_NUMBER) return 0;
  s = n->u.text.s;
  if (s[0] == '-') i = 1;
  for (digits = 0; s[i + digits]; digits++) {
    if (s[i + digits] < '0' || s[i + digits] > '9') return 0;
  }
  if (digits == 0 || digits > 9) return 0;
  *out = strtol(s, NULL, 10);
  return 1;
}

/* ---- base64 (src/storage/bytes.ts) */

static const char B64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int b64_index(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

char *j_base64_encode(const uint8_t *p, size_t n, size_t *out_len) {
  size_t i, o = 0, len = (n + 2) / 3 * 4;
  char *out = malloc(len + 1);
  if (!out) return NULL;
  for (i = 0; i < n; i += 3) {
    unsigned long v = (unsigned long)p[i] << 16;
    if (i + 1 < n) v |= (unsigned long)p[i + 1] << 8;
    if (i + 2 < n) v |= p[i + 2];
    out[o++] = B64[(v >> 18) & 63];
    out[o++] = B64[(v >> 12) & 63];
    out[o++] = i + 1 < n ? B64[(v >> 6) & 63] : '=';
    out[o++] = i + 2 < n ? B64[v & 63] : '=';
  }
  out[o] = 0;
  if (out_len) *out_len = o;
  return out;
}

int j_base64_decode(const char *s, size_t len, uint8_t **out, size_t *out_n) {
  size_t i, o = 0, n;
  uint8_t *p;
  while (len > 0 && s[len - 1] == '=') len--;
  for (i = 0; i < len; i++) {
    if (b64_index(s[i]) < 0) return 0;
  }
  if (len % 4 == 1) return 0;
  n = len * 3 / 4;
  p = malloc(n ? n : 1);
  if (!p) return 0;
  for (i = 0; i < len; i += 4) {
    unsigned long v = (unsigned long)b64_index(s[i]) << 18 |
                      (unsigned long)b64_index(s[i + 1]) << 12;
    if (i + 2 < len) v |= (unsigned long)b64_index(s[i + 2]) << 6;
    if (i + 3 < len) v |= (unsigned long)b64_index(s[i + 3]);
    p[o++] = (uint8_t)(v >> 16);
    if (o < n) p[o++] = (uint8_t)(v >> 8);
    if (o < n) p[o++] = (uint8_t)v;
  }
  *out = p;
  *out_n = n;
  return 1;
}

/* ---- numbers: JSON token -> JS Number::toString */

/*
 * Exact for tokens with up to 15 significant digits (every double with that
 * many digits prints back the same digits). Longer ones, and subnormals, are
 * kept as written: files from the app never contain them.
 */
static int number_text(const char *t, size_t len, Buf *out) {
  char *d = malloc(len + 1);
  size_t i = 0, k = 0, start;
  long exp = 0, frac = 0, n;
  int neg = 0, eneg = 0;
  if (!d) return 0;
  if (t[i] == '-') {
    neg = 1;
    i++;
  }
  for (; i < len && t[i] >= '0' && t[i] <= '9'; i++) d[k++] = t[i];
  if (i < len && t[i] == '.') {
    for (i++; i < len && t[i] >= '0' && t[i] <= '9'; i++) {
      d[k++] = t[i];
      frac++;
    }
  }
  if (i < len && (t[i] == 'e' || t[i] == 'E')) {
    i++;
    if (t[i] == '+' || t[i] == '-') eneg = t[i++] == '-';
    for (; i < len; i++) {
      if (exp < 100000) exp = exp * 10 + (t[i] - '0');
    }
    if (eneg) exp = -exp;
  }
  d[k] = 0;
  for (start = 0; start < k && d[start] == '0'; start++) {
  }
  while (k > start && d[k - 1] == '0') {
    k--;
    exp++;
  }
  d[k] = 0;
  if (k == start) { /* zero, including -0 */
    buf_ch(out, '0');
    free(d);
    return 1;
  }
  memmove(d, d + start, k - start + 1);
  k -= start;
  n = (long)k + exp - frac;
  if (k > 15 || n <= -307) {
    buf_put(out, t, len);
  } else if (n > 309 ||
             (n == 309 && strncmp(d, "17976931348623157", k) > 0)) {
    buf_str(out, "null"); /* Infinity */
  } else {
    if (neg) buf_ch(out, '-');
    if ((long)k <= n && n <= 21) {
      buf_put(out, d, k);
      for (; n > (long)k; n--) buf_ch(out, '0');
    } else if (0 < n && n <= 21) {
      buf_put(out, d, (size_t)n);
      buf_ch(out, '.');
      buf_str(out, d + n);
    } else if (-6 < n && n <= 0) {
      buf_str(out, "0.");
      for (; n < 0; n++) buf_ch(out, '0');
      buf_str(out, d);
    } else {
      char e[16];
      buf_ch(out, d[0]);
      if (k > 1) {
        buf_ch(out, '.');
        buf_str(out, d + 1);
      }
      sprintf(e, "e%c%ld", n - 1 < 0 ? '-' : '+', n - 1 < 0 ? 1 - n : n - 1);
      buf_str(out, e);
    }
  }
  free(d);
  return 1;
}

/* ---- parser (JSON.parse) */

typedef struct Parser {
  const char *s;
  size_t i, len;
  char *err;
  size_t errlen;
  int failed;
  int depth;
  size_t next_report; /* j_progress: the position of the next call */
} Parser;

JProgress j_progress = NULL;

#define MAX_DEPTH 64

static void fail(Parser *p, const char *what) {
  if (p->failed) return;
  p->failed = 1;
  if (p->err && p->errlen) {
    snprintf(p->err, p->errlen, "%s at position %lu", what,
             (unsigned long)p->i);
  }
}

static void skip_ws(Parser *p) {
  while (p->i < p->len) {
    char c = p->s[p->i];
    if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
    p->i++;
  }
}

static int hex4(Parser *p, unsigned long *out) {
  unsigned long v = 0;
  int j;
  if (p->i + 4 > p->len) return 0;
  for (j = 0; j < 4; j++) {
    char c = p->s[p->i + j];
    v <<= 4;
    if (c >= '0' && c <= '9') v |= (unsigned long)(c - '0');
    else if (c >= 'a' && c <= 'f') v |= (unsigned long)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') v |= (unsigned long)(c - 'A' + 10);
    else return 0;
  }
  p->i += 4;
  *out = v;
  return 1;
}

static int parse_string(Parser *p, JStr *out) {
  Buf b = {0};
  p->i++; /* opening quote */
  for (;;) {
    unsigned char c;
    if (p->i >= p->len) {
      fail(p, "Unterminated string");
      break;
    }
    c = (unsigned char)p->s[p->i];
    if (c == '"') {
      p->i++;
      *out = jstr_take(&b);
      if (b.oom) {
        free(b.p);
        fail(p, "Out of memory");
        return 0;
      }
      return 1;
    }
    if (c < 0x20) {
      fail(p, "Bad control character in string");
      break;
    }
    if (c != '\\') {
      size_t run = p->i;
      while (run < p->len && p->s[run] != '"' && p->s[run] != '\\' &&
             (unsigned char)p->s[run] >= 0x20) {
        run++;
      }
      buf_put(&b, p->s + p->i, run - p->i);
      p->i = run;
      continue;
    }
    p->i++;
    if (p->i >= p->len) {
      fail(p, "Bad escape");
      break;
    }
    c = (unsigned char)p->s[p->i++];
    switch (c) {
      case '"': buf_ch(&b, '"'); break;
      case '\\': buf_ch(&b, '\\'); break;
      case '/': buf_ch(&b, '/'); break;
      case 'b': buf_ch(&b, '\b'); break;
      case 'f': buf_ch(&b, '\f'); break;
      case 'n': buf_ch(&b, '\n'); break;
      case 'r': buf_ch(&b, '\r'); break;
      case 't': buf_ch(&b, '\t'); break;
      case 'u': {
        unsigned long u, lo;
        if (!hex4(p, &u)) {
          fail(p, "Bad Unicode escape");
          goto out;
        }
        if (u >= 0xd800 && u <= 0xdbff && p->i + 6 <= p->len &&
            p->s[p->i] == '\\' && p->s[p->i + 1] == 'u') {
          size_t save = p->i;
          p->i += 2;
          if (hex4(p, &lo) && lo >= 0xdc00 && lo <= 0xdfff) {
            u = 0x10000 + ((u - 0xd800) << 10) + (lo - 0xdc00);
          } else {
            p->i = save; /* lone high surrogate; the next escape stands alone */
          }
        }
        buf_cp(&b, u);
        break;
      }
      default:
        fail(p, "Bad escape");
        goto out;
    }
  }
out:
  free(b.p);
  return 0;
}

static JNode *parse_value(Parser *p);

/* {"$bytes": "..."} / {"$words": "..."}, as the app's JSON.parse reviver. */
static JNode *revive(Parser *p, JNode *obj) {
  JNode *v, *out;
  const JStr *k;
  uint8_t *bytes;
  size_t n, i;
  int words;
  if (obj->u.obj.n != 1) return obj;
  k = &obj->u.obj.keys[0];
  v = obj->u.obj.vals[0];
  if (v->type != J_STRING) return obj;
  if (k->len == 6 && memcmp(k->s, "$bytes", 6) == 0) words = 0;
  else if (k->len == 6 && memcmp(k->s, "$words", 6) == 0) words = 1;
  else return obj;
  if (!j_base64_decode(v->u.text.s, v->u.text.len, &bytes, &n)) {
    fail(p, "Invalid base64 data");
    j_free(obj);
    return NULL;
  }
  if (!words) {
    out = node_new(J_BYTES);
    if (out) {
      out->u.bytes.p = bytes;
      out->u.bytes.n = n;
    } else {
      free(bytes);
    }
  } else if (n % 2) {
    free(bytes);
    fail(p, "Odd number of bytes in a word array");
    j_free(obj);
    return NULL;
  } else {
    out = j_words(n / 2);
    if (out) {
      for (i = 0; i < n / 2; i++) {
        out->u.words.p[i] = (uint16_t)(bytes[i * 2] | bytes[i * 2 + 1] << 8);
      }
    }
    free(bytes);
  }
  j_free(obj);
  if (!out) fail(p, "Out of memory");
  return out;
}

static JNode *parse_object(Parser *p) {
  JNode *obj = j_object();
  if (!obj) {
    fail(p, "Out of memory");
    return NULL;
  }
  p->i++;
  skip_ws(p);
  if (p->i < p->len && p->s[p->i] == '}') {
    p->i++;
    return obj;
  }
  for (;;) {
    JStr key;
    JNode *val;
    skip_ws(p);
    if (p->i >= p->len || p->s[p->i] != '"') {
      fail(p, "Expected a property name");
      break;
    }
    if (!parse_string(p, &key)) break;
    skip_ws(p);
    if (p->i >= p->len || p->s[p->i] != ':') {
      free(key.s);
      fail(p, "Expected ':'");
      break;
    }
    p->i++;
    val = parse_value(p);
    if (!val) {
      free(key.s);
      break;
    }
    if (!j_set_len(obj, key.s, key.len, val)) {
      free(key.s);
      fail(p, "Out of memory");
      break;
    }
    free(key.s);
    skip_ws(p);
    if (p->i < p->len && p->s[p->i] == ',') {
      p->i++;
      continue;
    }
    if (p->i < p->len && p->s[p->i] == '}') {
      p->i++;
      return revive(p, obj);
    }
    fail(p, "Expected ',' or '}'");
    break;
  }
  j_free(obj);
  return NULL;
}

static JNode *parse_array(Parser *p) {
  JNode *arr = j_array();
  if (!arr) {
    fail(p, "Out of memory");
    return NULL;
  }
  p->i++;
  skip_ws(p);
  if (p->i < p->len && p->s[p->i] == ']') {
    p->i++;
    return arr;
  }
  for (;;) {
    JNode *val = parse_value(p);
    if (!val) break;
    if (!j_push(arr, val)) {
      fail(p, "Out of memory");
      break;
    }
    skip_ws(p);
    if (p->i < p->len && p->s[p->i] == ',') {
      p->i++;
      continue;
    }
    if (p->i < p->len && p->s[p->i] == ']') {
      p->i++;
      return arr;
    }
    fail(p, "Expected ',' or ']'");
    break;
  }
  j_free(arr);
  return NULL;
}

static int is_digit(Parser *p) {
  return p->i < p->len && p->s[p->i] >= '0' && p->s[p->i] <= '9';
}

static JNode *parse_number(Parser *p) {
  size_t start = p->i;
  Buf b = {0};
  JNode *n;
  if (p->s[p->i] == '-') p->i++;
  if (!is_digit(p)) {
    fail(p, "Bad number");
    return NULL;
  }
  if (p->s[p->i] == '0') {
    p->i++;
  } else {
    while (is_digit(p)) p->i++;
  }
  if (p->i < p->len && p->s[p->i] == '.') {
    p->i++;
    if (!is_digit(p)) {
      fail(p, "Bad number");
      return NULL;
    }
    while (is_digit(p)) p->i++;
  }
  if (p->i < p->len && (p->s[p->i] == 'e' || p->s[p->i] == 'E')) {
    p->i++;
    if (p->i < p->len && (p->s[p->i] == '+' || p->s[p->i] == '-')) p->i++;
    if (!is_digit(p)) {
      fail(p, "Bad number");
      return NULL;
    }
    while (is_digit(p)) p->i++;
  }
  if (!number_text(p->s + start, p->i - start, &b) || b.oom) {
    free(b.p);
    fail(p, "Out of memory");
    return NULL;
  }
  if (b.n == 4 && memcmp(b.p, "null", 4) == 0) {
    free(b.p);
    return j_null(); /* JSON.stringify(Infinity) */
  }
  n = node_new(J_NUMBER);
  if (!n) {
    free(b.p);
    fail(p, "Out of memory");
    return NULL;
  }
  n->u.text = jstr_take(&b);
  return n;
}

static JNode *literal(Parser *p, const char *word, JType type) {
  size_t len = strlen(word);
  if (p->i + len <= p->len && memcmp(p->s + p->i, word, len) == 0) {
    JNode *n = node_new(type);
    p->i += len;
    if (!n) fail(p, "Out of memory");
    return n;
  }
  fail(p, "Unexpected token");
  return NULL;
}

static JNode *parse_value(Parser *p) {
  JNode *v = NULL;
  skip_ws(p);
  if (j_progress && p->i >= p->next_report) {
    j_progress(p->i, p->len);
    p->next_report = p->i + 4096;
  }
  if (p->i >= p->len) {
    fail(p, "Unexpected end of JSON input");
    return NULL;
  }
  if (++p->depth > MAX_DEPTH) {
    fail(p, "Nested too deeply");
    return NULL;
  }
  switch (p->s[p->i]) {
    case '{': v = parse_object(p); break;
    case '[': v = parse_array(p); break;
    case '"': {
      JStr s;
      if (parse_string(p, &s)) {
        v = node_new(J_STRING);
        if (v) v->u.text = s;
        else {
          free(s.s);
          fail(p, "Out of memory");
        }
      }
      break;
    }
    case 't': v = literal(p, "true", J_TRUE); break;
    case 'f': v = literal(p, "false", J_FALSE); break;
    case 'n': v = literal(p, "null", J_NULL); break;
    default:
      if (p->s[p->i] == '-' || is_digit(p)) v = parse_number(p);
      else fail(p, "Unexpected token");
  }
  p->depth--;
  return v;
}

/*
 * The app reads files with TextDecoder: a UTF-8 BOM is dropped and invalid
 * UTF-8 becomes U+FFFD (WHATWG decoder). Returns a malloc'd copy.
 */
static char *decode_utf8(const char *s, size_t len, size_t *out_len) {
  Buf b = {0};
  size_t i = 0, seq = 0;
  int needed = 0, seen = 0;
  unsigned char lower = 0x80, upper = 0xbf;
  if (len >= 3 && memcmp(s, "\xef\xbb\xbf", 3) == 0) i = 3;
  buf_put(&b, "", 0);
  for (; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    if (needed == 0) {
      seq = i;
      if (c <= 0x7f) {
        buf_ch(&b, (char)c);
      } else if (c >= 0xc2 && c <= 0xdf) {
        needed = 1;
      } else if (c >= 0xe0 && c <= 0xef) {
        if (c == 0xe0) lower = 0xa0;
        if (c == 0xed) upper = 0x9f;
        needed = 2;
      } else if (c >= 0xf0 && c <= 0xf4) {
        if (c == 0xf0) lower = 0x90;
        if (c == 0xf4) upper = 0x8f;
        needed = 3;
      } else {
        buf_str(&b, "\xef\xbf\xbd");
      }
      continue;
    }
    if (c < lower || c > upper) {
      needed = seen = 0;
      lower = 0x80;
      upper = 0xbf;
      buf_str(&b, "\xef\xbf\xbd");
      i--; /* this byte starts afresh */
      continue;
    }
    lower = 0x80;
    upper = 0xbf;
    if (++seen == needed) {
      buf_put(&b, s + seq, (size_t)needed + 1);
      needed = seen = 0;
    }
  }
  if (needed) buf_str(&b, "\xef\xbf\xbd");
  if (b.oom) {
    free(b.p);
    return NULL;
  }
  *out_len = b.n;
  return b.p;
}

JNode *j_parse(const char *text, size_t len, char *err, size_t errlen) {
  Parser p;
  JNode *v;
  size_t dlen;
  char *d = decode_utf8(text, len, &dlen);
  if (err && errlen) err[0] = 0;
  if (!d) {
    if (err && errlen) snprintf(err, errlen, "Out of memory");
    return NULL;
  }
  memset(&p, 0, sizeof p);
  p.s = d;
  p.len = dlen;
  p.err = err;
  p.errlen = errlen;
  v = parse_value(&p);
  if (v && j_progress) j_progress(p.len, p.len);
  if (v) {
    skip_ws(&p);
    if (p.i < p.len) {
      fail(&p, "Unexpected data after JSON");
      j_free(v);
      v = NULL;
    }
  }
  free(d);
  return v;
}

/* ---- JSON.stringify(value, null, 2) */

static const char HEX[] = "0123456789abcdef";

static void write_escaped(Buf *b, const char *s, size_t len) {
  size_t i = 0, run;
  buf_ch(b, '"');
  while (i < len) {
    unsigned char c = (unsigned char)s[i];
    char esc[8];
    if (c >= 0x20 && c != '"' && c != '\\' && c != 0xed) {
      run = i;
      while (run < len) {
        unsigned char r = (unsigned char)s[run];
        if (r < 0x20 || r == '"' || r == '\\' || r == 0xed) break;
        run++;
      }
      buf_put(b, s + i, run - i);
      i = run;
      continue;
    }
    if (c == 0xed && i + 2 < len && (unsigned char)s[i + 1] >= 0xa0) {
      /* A lone surrogate (WTF-8): \udxxx, as well-formed JSON.stringify. */
      unsigned long u = 0xd000 | ((unsigned long)(s[i + 1] & 0x3f) << 6) |
                        (unsigned long)(s[i + 2] & 0x3f);
      sprintf(esc, "\\u%04lx", u);
      buf_str(b, esc);
      i += 3;
      continue;
    }
    i++;
    switch (c) {
      case '"': buf_str(b, "\\\""); break;
      case '\\': buf_str(b, "\\\\"); break;
      case '\b': buf_str(b, "\\b"); break;
      case '\f': buf_str(b, "\\f"); break;
      case '\n': buf_str(b, "\\n"); break;
      case '\r': buf_str(b, "\\r"); break;
      case '\t': buf_str(b, "\\t"); break;
      default:
        if (c < 0x20) {
          esc[0] = '\\';
          esc[1] = 'u';
          esc[2] = '0';
          esc[3] = '0';
          esc[4] = HEX[c >> 4];
          esc[5] = HEX[c & 15];
          buf_put(b, esc, 6);
        } else {
          buf_ch(b, (char)c); /* 0xed starting an ordinary character */
        }
    }
  }
  buf_ch(b, '"');
}

static void indent(Buf *b, int depth) {
  int i;
  buf_ch(b, '\n');
  for (i = 0; i < depth; i++) buf_put(b, "  ", 2);
}

static void write_value(Buf *b, const JNode *n, int depth) {
  size_t i;
  switch (n->type) {
    case J_NULL: buf_str(b, "null"); break;
    case J_TRUE: buf_str(b, "true"); break;
    case J_FALSE: buf_str(b, "false"); break;
    case J_NUMBER: buf_put(b, n->u.text.s, n->u.text.len); break;
    case J_STRING: write_escaped(b, n->u.text.s, n->u.text.len); break;
    case J_ARRAY:
      if (n->u.arr.n == 0) {
        buf_str(b, "[]");
        break;
      }
      buf_ch(b, '[');
      for (i = 0; i < n->u.arr.n; i++) {
        if (i) buf_ch(b, ',');
        indent(b, depth + 1);
        write_value(b, n->u.arr.items[i], depth + 1);
      }
      indent(b, depth);
      buf_ch(b, ']');
      break;
    case J_OBJECT:
      if (n->u.obj.n == 0) {
        buf_str(b, "{}");
        break;
      }
      buf_ch(b, '{');
      for (i = 0; i < n->u.obj.n; i++) {
        if (i) buf_ch(b, ',');
        indent(b, depth + 1);
        write_escaped(b, n->u.obj.keys[i].s, n->u.obj.keys[i].len);
        buf_put(b, ": ", 2);
        write_value(b, n->u.obj.vals[i], depth + 1);
      }
      indent(b, depth);
      buf_ch(b, '}');
      break;
    case J_BYTES:
    case J_WORDS: {
      char *s;
      size_t len;
      if (n->type == J_BYTES) {
        s = j_base64_encode(n->u.bytes.p, n->u.bytes.n, &len);
      } else {
        uint8_t *tmp = malloc(n->u.words.n * 2 + 1);
        s = NULL;
        if (tmp) {
          for (i = 0; i < n->u.words.n; i++) {
            tmp[i * 2] = (uint8_t)(n->u.words.p[i] & 0xff);
            tmp[i * 2 + 1] = (uint8_t)(n->u.words.p[i] >> 8);
          }
          s = j_base64_encode(tmp, n->u.words.n * 2, &len);
          free(tmp);
        }
      }
      if (!s) {
        b->oom = 1;
        break;
      }
      buf_ch(b, '{');
      indent(b, depth + 1);
      buf_str(b, n->type == J_BYTES ? "\"$bytes\": \"" : "\"$words\": \"");
      buf_put(b, s, len);
      buf_ch(b, '"');
      indent(b, depth);
      buf_ch(b, '}');
      free(s);
      break;
    }
  }
}

char *j_stringify(const JNode *n, size_t *out_len) {
  Buf b = {0};
  write_value(&b, n, 0);
  if (b.oom) {
    free(b.p);
    return NULL;
  }
  if (out_len) *out_len = b.n;
  return b.p;
}

/* ---- JS String(value) */

static void js_string(Buf *b, const JNode *n, int in_array) {
  size_t i;
  char t[8];
  if (!n) {
    if (!in_array) buf_str(b, "undefined");
    return;
  }
  switch (n->type) {
    case J_NULL:
      if (!in_array) buf_str(b, "null");
      break;
    case J_TRUE: buf_str(b, "true"); break;
    case J_FALSE: buf_str(b, "false"); break;
    case J_NUMBER:
    case J_STRING: buf_put(b, n->u.text.s, n->u.text.len); break;
    case J_ARRAY:
      for (i = 0; i < n->u.arr.n; i++) {
        if (i) buf_ch(b, ',');
        js_string(b, n->u.arr.items[i], 1);
      }
      break;
    case J_OBJECT: buf_str(b, "[object Object]"); break;
    case J_BYTES:
      for (i = 0; i < n->u.bytes.n; i++) {
        sprintf(t, i ? ",%u" : "%u", n->u.bytes.p[i]);
        buf_str(b, t);
      }
      break;
    case J_WORDS:
      for (i = 0; i < n->u.words.n; i++) {
        sprintf(t, i ? ",%u" : "%u", n->u.words.p[i]);
        buf_str(b, t);
      }
      break;
  }
}

char *j_js_string(const JNode *n, size_t *out_len) {
  Buf b = {0};
  buf_put(&b, "", 0);
  js_string(&b, n, 0);
  if (b.oom) {
    free(b.p);
    return NULL;
  }
  if (out_len) *out_len = b.n;
  return b.p;
}
