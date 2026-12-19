#include "text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

size_t c64_to_latin1(const char *s, size_t len, char *out, size_t outsize,
                     int one_line) {
  const unsigned char *u = (const unsigned char *)s;
  size_t i = 0, o = 0;
  if (!outsize) return 0;
  while (i < len && o + 1 < outsize) {
    unsigned long cp = u[i];
    size_t n = 1;
    if (cp >= 0xf0) n = 4;
    else if (cp >= 0xe0) n = 3;
    else if (cp >= 0xc0) n = 2;
    if (i + n > len) break;
    if (n == 2) cp = ((cp & 31) << 6) | (u[i + 1] & 63);
    else if (n > 2) cp = 0x100; /* beyond Latin-1 */
    i += n;
    if (cp < 0x20 || (cp >= 0x7f && cp < 0xa0)) {
      if (!one_line) {
        if (cp == '\n' || cp == '\t') out[o++] = (char)cp;
      } else if (cp == '\n' || cp == '\t' || cp == '\r') {
        if (o == 0 || out[o - 1] != ' ') out[o++] = ' ';
      }
      continue;
    }
    out[o++] = cp > 0xff ? '?' : (char)cp;
  }
  out[o] = 0;
  return o;
}

char *c64_from_latin1(const char *s) {
  size_t i, o = 0, len = strlen(s);
  char *out = malloc(len * 2 + 1);
  if (!out) return NULL;
  for (i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) {
      out[o++] = (char)c;
    } else {
      out[o++] = (char)(0xc0 | (c >> 6));
      out[o++] = (char)(0x80 | (c & 63));
    }
  }
  out[o] = 0;
  return out;
}

void c64_file_base(const char *name, char *out, size_t max_len) {
  char tmp[256];
  size_t i, o = 0, len;
  c64_to_latin1(name, strlen(name), tmp, sizeof tmp, 1);
  for (i = 0; tmp[i] && o < max_len; i++) {
    char c = tmp[i];
    if (strchr(":/\"#?*()|~[]%'`", c)) c = '_';
    if (c == ' ' && o == 0) continue;
    out[o++] = c;
  }
  while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '.')) o--;
  out[o] = 0;
  len = o;
  if (len == 0) {
    strncpy(out, "Untitled", max_len);
    out[max_len < 8 ? max_len : 8] = 0;
  }
}

/* Days since 1970-01-01 to a civil date (Howard Hinnant's algorithm). */
static void civil(long z, int *y, unsigned *m, unsigned *d) {
  long era, yoe, doy, mp;
  z += 719468;
  era = (z >= 0 ? z : z - 146096) / 146097;
  yoe = z - era * 146097;
  yoe = (yoe - yoe / 1460 + yoe / 36524 - yoe / 146096) / 365;
  doy = z - era * 146097 - (365 * yoe + yoe / 4 - yoe / 100);
  mp = (5 * doy + 2) / 153;
  *d = (unsigned)(doy - (153 * mp + 2) / 5 + 1);
  *m = (unsigned)(mp < 10 ? mp + 3 : mp - 9);
  *y = (int)(yoe + era * 400 + (*m <= 2));
}

void c64_iso_time(unsigned long t, unsigned ms, char out[25]) {
  int y;
  unsigned m, d;
  unsigned long secs = t % 86400;
  civil((long)(t / 86400), &y, &m, &d);
  sprintf(out, "%04d-%02u-%02uT%02lu:%02lu:%02lu.%03uZ", y, m, d, secs / 3600,
          secs / 60 % 60, secs % 60, ms % 1000);
}

int c64_is_date(const char *s) {
  static const int days[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int i, y, m, d;
  if (strlen(s) != 10 || s[4] != '-' || s[7] != '-') return 0;
  for (i = 0; i < 10; i++) {
    if (i != 4 && i != 7 && (s[i] < '0' || s[i] > '9')) return 0;
  }
  y = atoi(s);
  m = atoi(s + 5);
  d = atoi(s + 8);
  if (m < 1 || m > 12 || d < 1 || d > days[m - 1]) return 0;
  if (m == 2 && d == 29 && !((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) {
    return 0;
  }
  return 1;
}

void c64_copy_cut(char *dst, size_t size, const char *src) {
  size_t n;
  if (!size) return;
  n = src ? strlen(src) : 0;
  if (n > size - 1) n = size - 1;
  memset(dst, 0, size);
  if (n) memcpy(dst, src, n);
}
