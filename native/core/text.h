/* Text helpers: UTF-8 (files) <-> Latin-1 (Amiga fonts), names, times. */
#ifndef C64PAD_TEXT_H
#define C64PAD_TEXT_H

#include <stddef.h>

/*
 * UTF-8 to Latin-1 for display or editing: characters outside Latin-1 become
 * '?'. With one_line, line breaks and tabs become spaces and other control
 * characters are dropped. Always NUL-terminates; returns the length written.
 */
size_t c64_to_latin1(const char *utf8, size_t len, char *out, size_t outsize,
                     int one_line);

/* Latin-1 to UTF-8, malloc'd (NULL when out of memory). */
char *c64_from_latin1(const char *latin1);

/*
 * A file name (without extension) for a project name: Latin-1, no AmigaDOS
 * separators or wildcards, trimmed, at most max_len characters, never empty.
 */
/* strncpy that always ends the string: at most size - 1 bytes of src (NULL
   counts as ""), the rest of dst zeroed. For fixed-size ids and names. */
void c64_copy_cut(char *dst, size_t size, const char *src);

void c64_file_base(const char *utf8_name, char *out, size_t max_len);

/* "YYYY-MM-DDTHH:MM:SS.mmmZ" (toISOString) for seconds since 1970 (UTC). */
void c64_iso_time(unsigned long unix_seconds, unsigned ms, char out[25]);

/* Whether text is a date as YYYY-MM-DD with a real month and day. */
int c64_is_date(const char *s);

#endif
