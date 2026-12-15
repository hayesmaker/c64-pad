#include "test.h"

int test_failures = 0;
int test_checks = 0;

void test_palette(void);
void test_json(void);
void test_model(void);
void test_text(void);
void test_sprites(void);
void test_charsets(void);
void test_maps(void);
void test_export(void);
void test_import(void);
void test_tracing(void);

int main(void) {
  test_palette();
  test_json();
  test_model();
  test_text();
  test_sprites();
  test_charsets();
  test_maps();
  test_export();
  test_import();
  test_tracing();
  if (test_failures) {
    fprintf(stderr, "%d of %d checks failed\n", test_failures, test_checks);
    return 1;
  }
  printf("all %d checks passed\n", test_checks);
  return 0;
}
