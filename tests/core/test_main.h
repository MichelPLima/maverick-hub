#ifndef MMX_TESTS_TEST_MAIN_H
#define MMX_TESTS_TEST_MAIN_H

/* Mini framework de teste: sem dependências, só printf e contagem de falhas. */

#include <stdio.h>
#include <string.h>

static int g_test_failures = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      fprintf(stderr, "%s:%d: falhou: %s\n", __FILE__, __LINE__, #cond);  \
      g_test_failures++;                                                  \
    }                                                                     \
  } while (0)

#define CHECK_STR(actual, expected)                                       \
  do {                                                                    \
    const char *a_ = (actual), *e_ = (expected);                          \
    if (strcmp(a_, e_) != 0) {                                            \
      fprintf(stderr, "%s:%d: esperado \"%s\", veio \"%s\"\n", __FILE__,  \
              __LINE__, e_, a_);                                          \
      g_test_failures++;                                                  \
    }                                                                     \
  } while (0)

#define TEST_RESULT()                                                     \
  (g_test_failures == 0 ? (printf("ok\n"), 0)                             \
                        : (fprintf(stderr, "%d falha(s)\n", g_test_failures), 1))

#endif
