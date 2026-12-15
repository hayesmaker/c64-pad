/* A tiny test harness for the portable core, built with the host compiler. */
#ifndef C64PAD_TEST_H
#define C64PAD_TEST_H

#include <stdio.h>

extern int test_failures;
extern int test_checks;

#define CHECK(cond)                                                    \
  do {                                                                 \
    test_checks++;                                                     \
    if (!(cond)) {                                                     \
      test_failures++;                                                 \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, \
              #cond);                                                  \
    }                                                                  \
  } while (0)

#define CHECK_EQ_UINT(a, b)                                                   \
  do {                                                                        \
    unsigned long a_ = (unsigned long)(a), b_ = (unsigned long)(b);           \
    test_checks++;                                                            \
    if (a_ != b_) {                                                           \
      test_failures++;                                                        \
      fprintf(stderr, "%s:%d: %s == %s failed: 0x%lx != 0x%lx\n", __FILE__,   \
              __LINE__, #a, #b, a_, b_);                                      \
    }                                                                         \
  } while (0)

#include <stddef.h>

/* Shared by the fixture tests (test_sprites.c). */
char *slurp(const char *path, size_t *len);
/* Replaces each distinct UUID with #1, #2, ... in order of appearance. */
void number_uuids(char *s);

#endif
