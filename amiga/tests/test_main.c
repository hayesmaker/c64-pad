#include "test.h"

int test_failures = 0;
int test_checks = 0;

void test_palette(void);

int main(void) {
  test_palette();
  if (test_failures) {
    fprintf(stderr, "%d of %d checks failed\n", test_failures, test_checks);
    return 1;
  }
  printf("all %d checks passed\n", test_checks);
  return 0;
}
