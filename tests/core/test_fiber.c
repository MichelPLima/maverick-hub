/* Testes da troca de fiber: ida e volta, várias fibers intercaladas,
 * pilha preservada entre trocas, recursão funda e destruição de fiber
 * suspensa no meio. */

#include <stdlib.h>

#include "fiber/fiber.h"
#include "test_main.h"

/* Gerador: cada troca de volta entrega o próximo número. */
typedef struct Gen {
  CoFiber *self;
  int value;
  int limit;
  bool done;
} Gen;

static void gen_fn(void *arg) {
  Gen *g = (Gen *)arg;
  for (int i = 1; i <= g->limit; i++) {
    g->value = i;
    cofiber_switch(cofiber_main());
  }
  g->done = true;
  for (;;) cofiber_switch(cofiber_main());
}

static void test_round_trip(void) {
  Gen g = {0};
  g.limit = 5;
  g.self = cofiber_create(0, gen_fn, &g);
  CHECK(g.self != NULL);
  int sum = 0;
  while (!g.done) {
    cofiber_switch(g.self);
    if (!g.done) sum += g.value;
    CHECK(cofiber_current() == cofiber_main());
  }
  CHECK(sum == 15);
  cofiber_destroy(g.self);
}

/* Duas fibers intercaladas, cada uma com variáveis locais que precisam
 * sobreviver às trocas. */
typedef struct Acc {
  int step;
  long total;
  bool done;
} Acc;

static void acc_fn(void *arg) {
  Acc *a = (Acc *)arg;
  volatile long local = 0; /* fica na pilha da fiber */
  double fp = 0.5;         /* registrador de ponto flutuante preservado */
  for (int i = 0; i < 1000; i++) {
    local += a->step;
    fp *= 1.0;
    cofiber_switch(cofiber_main());
  }
  a->total = local + (long)(fp * 2.0) - 1;
  a->done = true;
  for (;;) cofiber_switch(cofiber_main());
}

static void test_interleaved(void) {
  Acc a = {1, 0, false}, b = {3, 0, false};
  CoFiber *fa = cofiber_create(0, acc_fn, &a);
  CoFiber *fb = cofiber_create(0, acc_fn, &b);
  CHECK(fa && fb);
  while (!a.done || !b.done) {
    if (!a.done) cofiber_switch(fa);
    if (!b.done) cofiber_switch(fb);
  }
  CHECK(a.total == 1000);
  CHECK(b.total == 3000);
  cofiber_destroy(fa);
  cofiber_destroy(fb);
}

/* Recursão funda dentro da fiber, com troca no fundo. */
static int deep(int n) {
  volatile char pad[256];
  pad[0] = (char)n;
  if (n == 0) {
    cofiber_switch(cofiber_main());
    return pad[0];
  }
  return deep(n - 1) + 1 + pad[0] - (char)n;
}

static int s_deep_result = -1;
static void deep_fn(void *arg) {
  (void)arg;
  s_deep_result = deep(1500); /* ~400 KiB de pilha */
  for (;;) cofiber_switch(cofiber_main());
}

static void test_deep_stack(void) {
  CoFiber *f = cofiber_create(1u << 20, deep_fn, NULL);
  CHECK(f != NULL);
  cofiber_switch(f); /* para no fundo da recursão */
  CHECK(s_deep_result == -1);
  cofiber_switch(f); /* desenrola */
  CHECK(s_deep_result == 1500);
  cofiber_destroy(f);
}

/* Fiber destruída enquanto suspensa: o que ficou pendente não roda. */
static int s_after = 0;
static void abandoned_fn(void *arg) {
  (void)arg;
  cofiber_switch(cofiber_main());
  s_after = 1;
  for (;;) cofiber_switch(cofiber_main());
}

static void test_destroy_suspended(void) {
  for (int i = 0; i < 100; i++) {
    CoFiber *f = cofiber_create(0, abandoned_fn, NULL);
    CHECK(f != NULL);
    cofiber_switch(f);
    cofiber_destroy(f);
  }
  CHECK(s_after == 0);
}

int main(void) {
  CHECK(cofiber_thread_init());
  CHECK(cofiber_thread_init()); /* idempotente */
  CHECK(cofiber_current() == cofiber_main());
  printf("backend: %s\n", cofiber_backend_name());
  test_round_trip();
  test_interleaved();
  test_deep_stack();
  test_destroy_suspended();
  return TEST_RESULT();
}
