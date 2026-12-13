/*
 * Tracing against the app: tools/gen-fixtures.ts runs the app's placement
 * and char tracing code (src/editor/tracing) on a few hundred cases and
 * writes tracing.txt, one "<inputs> => <result>" a line. The C port must
 * give the same results (placement numbers to within 1e-9).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/core/charmap.h"
#include "../src/core/model.h"
#include "../src/core/tracing.h"
#include "test.h"

#define FIXTURES "tests/fixtures/"

static JNode *maps[3];

static TraceSize size_of(const char *s) {
  static const char *const names[] = {"one", "width", "height", "fit", "stretch", "custom"};
  int i;
  for (i = 0; i < 6; i++) {
    if (strcmp(s, names[i]) == 0) return (TraceSize)i;
  }
  return TS_ONE;
}

static int map_index(const char *id) {
  int i;
  for (i = 0; i < 3; i++) {
    if (strcmp(c64_text(maps[i], "id", NULL), id) == 0) return i;
  }
  return -1;
}

/* "ch:map:x:y,..." or "-" */
static void pins_of(const char *text, CharTracePrefs *p) {
  c64_char_trace_defaults(p);
  while (text && *text && *text != '-') {
    long ch, m, x, y;
    if (sscanf(text, "%ld:%ld:%ld:%ld", &ch, &m, &x, &y) != 4) break;
    c64_char_set_pin(p, ch, c64_text(maps[m], "id", NULL), x, y);
    text = strchr(text, ',');
    if (text) text++;
  }
}

static void pins_text(const CharTracePrefs *p, char *out) {
  size_t i;
  *out = 0;
  if (!p->n_pins) strcpy(out, "-");
  for (i = 0; i < p->n_pins; i++) {
    sprintf(out + strlen(out), "%s%ld:%d:%ld:%ld", i ? "," : "", p->pins[i].ch, map_index(p->pins[i].map_id),
            p->pins[i].x, p->pins[i].y);
  }
}

static void check_line(const char *line, const char *got, const char *want) {
  test_checks++;
  if (strcmp(got, want) != 0) {
    test_failures++;
    fprintf(stderr, "tracing: %s\n  got  %s\n  want %s\n", line, got, want);
  }
}

static void place_case(char *in, const char *want, const char *line) {
  long iw, ih, tw, th, ct, cb, cl, cr, cp, an, nx, ny;
  char size[16];
  TraceSettings s;
  TracePlacement p;
  double w[10], g[10];
  int i, ok = 1;
  sscanf(in, "%ld %ld %ld %ld %ld %ld %ld %ld %15s %ld %ld %ld %ld", &iw, &ih, &tw, &th, &ct, &cb, &cl, &cr, size,
         &cp, &an, &nx, &ny);
  c64_trace_defaults(&s);
  s.crop.top = ct;
  s.crop.bottom = cb;
  s.crop.left = cl;
  s.crop.right = cr;
  s.size = size_of(size);
  s.custom_percent = cp;
  s.anchor = (int)an;
  s.nudge_x = nx;
  s.nudge_y = ny;
  c64_trace_place(iw, ih, tw, th, &s, &p);
  sscanf(want, "%lf %lf %lf %lf %lf %lf %lf %lf %lf %lf", &w[0], &w[1], &w[2], &w[3], &w[4], &w[5], &w[6], &w[7],
         &w[8], &w[9]);
  g[0] = (double)p.sx;
  g[1] = (double)p.sy;
  g[2] = (double)p.sw;
  g[3] = (double)p.sh;
  g[4] = p.tx;
  g[5] = p.ty;
  g[6] = p.tw;
  g[7] = p.th;
  g[8] = p.scale_x;
  g[9] = p.scale_y;
  for (i = 0; i < 10; i++) {
    if (fabs(g[i] - w[i]) > 1e-9 * (1 + fabs(w[i]))) ok = 0;
  }
  test_checks++;
  if (!ok) {
    test_failures++;
    fprintf(stderr, "tracing: %s\n  got  %g %g %g %g %g %g %g %g %g %g\n", line, g[0], g[1], g[2], g[3], g[4],
            g[5], g[6], g[7], g[8], g[9]);
  }
}

static void follow_case(char *in, const char *want, const char *line) {
  long iw, ih, tw, th, ct, cb, cl, cr, cp, an, nx, ny, tw2, th2, dx, dy;
  char size[16], got[64];
  TraceSettings s;
  sscanf(in, "%ld %ld %ld %ld %ld %ld %ld %ld %15s %ld %ld %ld %ld %ld %ld %ld %ld", &iw, &ih, &tw, &th, &ct, &cb,
         &cl, &cr, size, &cp, &an, &nx, &ny, &tw2, &th2, &dx, &dy);
  c64_trace_defaults(&s);
  s.crop.top = ct;
  s.crop.bottom = cb;
  s.crop.left = cl;
  s.crop.right = cr;
  s.size = size_of(size);
  s.custom_percent = cp;
  s.anchor = (int)an;
  s.nudge_x = nx;
  s.nudge_y = ny;
  c64_trace_follow_shift(&s, iw, ih, tw, th, tw2, th2, dx, dy);
  sprintf(got, "%ld %ld", s.nudge_x, s.nudge_y);
  check_line(line, got, want);
}

static void size_case(char *in, const char *want, const char *line) {
  long iw, ih, tw, th, w, h, wider, taller;
  TraceCrop c;
  char got[64];
  sscanf(in, "%ld %ld %ld %ld %ld %ld %ld %ld", &iw, &ih, &tw, &th, &c.top, &c.bottom, &c.left, &c.right);
  c64_trace_size_check(iw, ih, tw, th, c, &w, &h, &wider, &taller);
  sprintf(got, "%ld %ld %ld %ld", w, h, wider, taller);
  check_line(line, got, want);
}

static void sources_case(char *in, const char *want, const char *line) {
  static CharTraceSpot out[MAX_TRACE_SPOTS + 1];
  char list[16], pin_text[24], got[400];
  JNode *ms[3];
  size_t n_ms = 0, n, i;
  long ch, ecm, pm, px, py;
  CharPin pin;
  const char *l;
  sscanf(in, "%15s %ld %ld %23s", list, &ch, &ecm, pin_text);
  for (l = list; *l; l++) {
    if (*l >= '0' && *l <= '2') ms[n_ms++] = maps[*l - '0'];
  }
  if (strcmp(pin_text, "-") != 0) {
    sscanf(pin_text, "%ld:%ld:%ld", &pm, &px, &py);
    strcpy(pin.map_id, c64_text(maps[pm], "id", NULL));
    pin.x = px;
    pin.y = py;
    pin.ch = ch;
  }
  n = c64_char_trace_sources(ms, n_ms, ch, (int)ecm, strcmp(pin_text, "-") ? &pin : NULL, out);
  sprintf(got, "%lu ", (unsigned long)n);
  for (i = 0; i < n && i < 6; i++) {
    sprintf(got + strlen(got), "%s%d:%ld:%ld:%d", i ? "," : "", map_index(out[i].map_id), out[i].x, out[i].y,
            out[i].pinned);
  }
  if (n) sprintf(got + strlen(got), " %d:%ld:%ld", map_index(out[n - 1].map_id), out[n - 1].x, out[n - 1].y);
  else strcat(got, " -");
  check_line(line, got, want);
}

static void pins_case(const char *kind, char *in, const char *want, const char *line) {
  char pins[200], got[400];
  long a[4];
  CharTracePrefs p;
  sscanf(in, "%199s %ld %ld %ld %ld", pins, &a[0], &a[1], &a[2], &a[3]);
  pins_of(pins, &p);
  if (strcmp(kind, "shift") == 0) {
    long w, h;
    sscanf(in, "%*s %*d %*d %*d %ld %ld", &w, &h);
    c64_char_shift_pins(&p, c64_text(maps[a[0]], "id", NULL), a[1], a[2], w, h);
    pins_text(&p, got);
  } else if (strcmp(kind, "drop") == 0) {
    c64_char_drop_pin_rows(&p, c64_text(maps[a[0]], "id", NULL), a[1], a[2], (int)a[3]);
    pins_text(&p, got);
  } else {
    static const uint16_t cells[6] = {2, 65, 1, 2, 7, 129};
    long pinned[6];
    size_t n, i;
    c64_char_pin_brush(&p, maps[a[0]], 3, 2, cells, a[1], a[2], (int)a[3], pinned, &n);
    pins_text(&p, got);
    strcat(got, " ");
    if (!n) strcat(got, "-");
    for (i = 0; i < n; i++) sprintf(got + strlen(got), "%s%ld", i ? "," : "", pinned[i]);
  }
  c64_char_trace_free(&p);
  check_line(line, got, want);
}

/* The sidecar round trip, the dither, the sampling axis and the grey. */
static void own_checks(void) {
  JNode *doc = c64_trace_doc_new();
  TraceEntry e, back;
  CharTracePrefs p, q;
  long out[8];
  int x, y, on;
  char *text;
  memset(&e, 0, sizeof e);
  c64_trace_defaults(&e.settings);
  e.image = "Work:Pics/ref.iff";
  e.settings.size = TS_FIT;
  e.settings.anchor = 4;
  e.settings.nudge_x = -3;
  e.settings.crop.left = 5;
  e.settings.opacity = 70;
  e.settings.under = 1;
  e.settings.visible = 0;
  CHECK(c64_trace_entry_put(doc, "sprite-1", &e));
  CHECK(c64_trace_entry_get(doc, "sprite-1", &back));
  CHECK(back.image && strcmp(back.image, e.image) == 0);
  CHECK(memcmp(&back.settings, &e.settings, sizeof e.settings) == 0);
  c64_trace_entry_free(&back);
  CHECK(!c64_trace_entry_get(doc, "nope", &back));
  e.image = NULL;
  CHECK(c64_trace_entry_put(doc, "sprite-1", &e));
  CHECK(!c64_trace_entry_get(doc, "sprite-1", &back));

  c64_char_trace_defaults(&p);
  CHECK(c64_char_set_pin(&p, 9, "map-b", 1, 2));
  CHECK(c64_char_set_pin(&p, 3, "map-a", 4, 5));
  CHECK(c64_char_set_pin(&p, 9, "map-c", 6, 7));
  CHECK(p.n_pins == 2 && p.pins[0].ch == 3 && strcmp(p.pins[1].map_id, "map-c") == 0);
  p.under = 1;
  CHECK(c64_char_trace_put(doc, "cs-1", &p));
  CHECK(c64_char_trace_get(doc, "cs-1", &q));
  CHECK(q.n_pins == 2 && q.pins[1].x == 6 && q.under == 1 && q.visible == 1);
  c64_char_trace_free(&q);
  CHECK(c64_char_trace_shift_all(doc, "map-a", 0, -10, 40, 25));
  CHECK(c64_char_trace_get(doc, "cs-1", &q));
  CHECK(q.n_pins == 1 && q.pins[0].ch == 9);
  c64_char_trace_free(&q);
  text = j_stringify(doc, NULL);
  CHECK(text && strstr(text, "\"9\": [") != NULL);
  free(text);
  CHECK(c64_char_set_pin(&p, 9, NULL, 0, 0) && p.n_pins == 1);
  c64_char_trace_free(&p);
  j_free(doc);

  for (on = 0, y = 0; y < 4; y++) {
    for (x = 0; x < 4; x++) on += c64_trace_dither(x, y, 50);
  }
  CHECK(on == 8);
  for (on = 0, y = 0; y < 4; y++) {
    for (x = 0; x < 4; x++) on += c64_trace_dither(x + 4, y + 8, 100);
  }
  CHECK(on == 16);
  CHECK(c64_trace_dither(1, 1, 10) == 0 && c64_trace_dither(0, 0, 10) == 1);

  /* a 4-pixel image at 2x on a grid 3 screen pixels per C64 pixel, from 1 */
  c64_trace_axis(1.0, 8.0, 2.0, 10, 4, 1, 3.0, 8, out);
  CHECK(out[0] == 10 && out[5] == 10 && out[6] == 11 && out[7] == 11);
  c64_trace_axis(2.0, 2.0, 1.0, 0, 2, 0, 1.0, 6, out);
  CHECK(out[1] == -1 && out[2] == 0 && out[3] == 1 && out[4] == -1);
  /* zoom 1/2 rows: two C64 rows per screen row */
  c64_trace_axis(0.0, 4.0, 1.0, 0, 4, 0, 0.5, 3, out);
  CHECK(out[0] == 1 && out[1] == 3 && out[2] == -1);

  CHECK(c64_trace_grey(0xffffff) == 255 && c64_trace_grey(0) == 0 && c64_trace_grey(0xff0000) == 76);
  CHECK(c64_trace_level(0, 5) == 0 && c64_trace_level(255, 5) == 4 && c64_trace_level(128, 5) == 2);
}

void test_tracing(void) {
  size_t len;
  char *file = slurp(FIXTURES "tracing.c64pad", &len), *cases = slurp(FIXTURES "tracing.txt", NULL), *l, *next;
  char err[200];
  JNode *project = NULL;
  int i;
  CHECK(file && cases);
  if (!file || !cases) return;
  CHECK(c64_project_load(file, len, &project, err, sizeof err) == MODEL_OK);
  if (!project) return;
  for (i = 0; i < 3; i++) maps[i] = c64_map_at(project, (size_t)i);
  for (l = cases; *l; l = next) {
    char line[600], *arrow, *in, *kind;
    next = strchr(l, '\n');
    if (!next) break;
    *next++ = 0;
    strncpy(line, l, sizeof line - 1);
    line[sizeof line - 1] = 0;
    arrow = strstr(l, " => ");
    if (!arrow) continue;
    *arrow = 0;
    kind = l;
    in = strchr(l, ' ');
    *in++ = 0;
    if (strcmp(kind, "place") == 0) place_case(in, arrow + 4, line);
    else if (strcmp(kind, "follow") == 0) follow_case(in, arrow + 4, line);
    else if (strcmp(kind, "size") == 0) size_case(in, arrow + 4, line);
    else if (strcmp(kind, "sources") == 0) sources_case(in, arrow + 4, line);
    else pins_case(kind, in, arrow + 4, line);
  }
  own_checks();
  j_free(project);
  free(file);
  free(cases);
}
