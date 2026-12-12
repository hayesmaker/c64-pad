#include <stdlib.h>
#include <string.h>

#include "../src/core/json.h"
#include "test.h"

/* Parses text and checks JSON.stringify would print want. */
static void roundtrip(const char *text, const char *want) {
  char err[96];
  size_t len;
  JNode *n = j_parse(text, strlen(text), err, sizeof err);
  char *out = n ? j_stringify(n, &len) : NULL;
  CHECK(out != NULL);
  if (out && strcmp(out, want) != 0) {
    fprintf(stderr, "json %s: got %s, want %s\n", text, out, want);
    CHECK(0);
  }
  free(out);
  j_free(n);
}

static void refused(const char *text) {
  char err[96];
  JNode *n = j_parse(text, strlen(text), err, sizeof err);
  if (n) fprintf(stderr, "json %s: should be refused\n", text);
  CHECK(n == NULL && err[0]);
  j_free(n);
}

void test_json(void) {
  JNode *o, *v;
  long i;

  /* Numbers print as JS Number::toString. */
  roundtrip("0", "0");
  roundtrip("-0", "0");
  roundtrip("1.0", "1");
  roundtrip("1.50", "1.5");
  roundtrip("150e-1", "15");
  roundtrip("1e21", "1e+21");
  roundtrip("1E20", "100000000000000000000");
  roundtrip("1e-7", "1e-7");
  roundtrip("0.000001", "0.000001");
  roundtrip("-123.456e2", "-12345.6");
  roundtrip("12e-1", "1.2");
  roundtrip("1.5e300", "1.5e+300");
  roundtrip("2e308", "null");

  /* Layout. */
  roundtrip("[]", "[]");
  roundtrip("{}", "{}");
  roundtrip(" [1, [2, {}], {\"a\": []}] ",
            "[\n  1,\n  [\n    2,\n    {}\n  ],\n  {\n    \"a\": []\n  }\n]");

  /* Strings: escapes in, JSON.stringify's escapes out. */
  roundtrip("\"\\u0041\\/\\b\\f\\n\\r\\t\\\"\\\\\"", "\"A/\\b\\f\\n\\r\\t\\\"\\\\\"");
  roundtrip("\"\\u0001\\u001f\\u007f\"", "\"\\u0001\\u001f\x7f\"");
  roundtrip("\"\\ud83d\\ude00\"", "\"\xf0\x9f\x98\x80\"");
  roundtrip("\"\\ud800 \\udc00\\ud800\"", "\"\\ud800 \\udc00\\ud800\"");
  roundtrip("\"\xed\x9f\xbf\"", "\"\xed\x9f\xbf\""); /* U+D7FF stays raw */

  /* Duplicate keys: first position, last value. */
  roundtrip("{\"a\":1,\"b\":2,\"a\":3}", "{\n  \"a\": 3,\n  \"b\": 2\n}");

  /* $bytes / $words. */
  roundtrip("{\"$bytes\":\"AQID\"}", "{\n  \"$bytes\": \"AQID\"\n}");
  roundtrip("{\"$bytes\":\"AQI\"}", "{\n  \"$bytes\": \"AQI=\"\n}");
  roundtrip("{\"$words\":\"AQACAA==\"}", "{\n  \"$words\": \"AQACAA==\"\n}");
  roundtrip("{\"$bytes\":\"AQID\",\"x\":1}",
            "{\n  \"$bytes\": \"AQID\",\n  \"x\": 1\n}");

  refused("");
  refused("[1,]");
  refused("{\"a\" 1}");
  refused("01");
  refused("1.");
  refused("\"tab\there\"");
  refused("[1] x");
  refused("{\"$bytes\":\"A\"}");
  refused("{\"$words\":\"AQID\"}");
  refused("tru");

  /* Object editing keeps positions as JS objects do. */
  o = j_object();
  j_set(o, "a", j_int(1));
  j_set(o, "b", j_int(2));
  j_set(o, "a", j_int(3));
  CHECK(o->u.obj.n == 2 && strcmp(o->u.obj.keys[0].s, "a") == 0);
  CHECK(j_as_int(j_get(o, "a"), &i) && i == 3);
  CHECK(j_remove(o, "a") && o->u.obj.n == 1);
  v = j_clone(o);
  CHECK(v && j_as_int(j_get(v, "b"), &i) && i == 2);
  j_free(v);
  j_free(o);
}
