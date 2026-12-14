/* Fibers: ver fiber.h. */
#include "fiber/fiber.h"

#include <stdio.h>
#include <stdlib.h>

#define COFIBER_DEFAULT_STACK (256u * 1024u)

#if defined(_MSC_VER)
#define COFIBER_TLS __declspec(thread)
#else
#define COFIBER_TLS _Thread_local
#endif

static void cofiber_fn_returned(void) {
  fprintf(stderr, "cofiber: a função de uma fiber retornou; isso não é permitido\n");
  abort();
}

/* ------------------------------------------------------------------------ */
#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

struct CoFiber {
  void *handle;
  CoFiberFn fn;
  void *arg;
};

static COFIBER_TLS CoFiber s_main;
static COFIBER_TLS CoFiber *s_current;

const char *cofiber_backend_name(void) { return "win32"; }

bool cofiber_thread_init(void) {
  if (s_main.handle) return true;
  if (IsThreadAFiber()) {
    s_main.handle = GetCurrentFiber();
  } else {
    s_main.handle = ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH);
  }
  if (!s_main.handle) return false;
  s_current = &s_main;
  return true;
}

CoFiber *cofiber_main(void) { return s_main.handle ? &s_main : NULL; }
CoFiber *cofiber_current(void) { return s_current; }

static VOID CALLBACK cofiber_entry(LPVOID param) {
  CoFiber *self = (CoFiber *)param;
  self->fn(self->arg);
  cofiber_fn_returned();
}

CoFiber *cofiber_create(size_t stack_size, CoFiberFn fn, void *arg) {
  if (!s_main.handle || !fn) return NULL;
  CoFiber *f = (CoFiber *)calloc(1, sizeof(*f));
  if (!f) return NULL;
  f->fn = fn;
  f->arg = arg;
  /* Reserva a pilha inteira e compromete só o começo; o resto cresce sob demanda. */
  f->handle = CreateFiberEx(64 * 1024, stack_size ? stack_size : COFIBER_DEFAULT_STACK,
                            FIBER_FLAG_FLOAT_SWITCH, cofiber_entry, f);
  if (!f->handle) {
    free(f);
    return NULL;
  }
  return f;
}

void cofiber_switch(CoFiber *to) {
  if (to == s_current) return;
  s_current = to;
  SwitchToFiber(to->handle);
}

void cofiber_destroy(CoFiber *fiber) {
  if (!fiber || fiber == &s_main || fiber == s_current) return;
  DeleteFiber(fiber->handle);
  free(fiber);
}

/* ------------------------------------------------------------------------ */
#elif defined(__ANDROID__)

/* O bionic não tem ucontext: falta um backend em assembly (x64 e arm64). */
const char *cofiber_backend_name(void) { return "none"; }
bool cofiber_thread_init(void) { return false; }
CoFiber *cofiber_main(void) { return NULL; }
CoFiber *cofiber_current(void) { return NULL; }
CoFiber *cofiber_create(size_t stack_size, CoFiberFn fn, void *arg) {
  (void)stack_size; (void)fn; (void)arg;
  return NULL;
}
void cofiber_switch(CoFiber *to) { (void)to; abort(); }
void cofiber_destroy(CoFiber *fiber) { (void)fiber; }

/* ------------------------------------------------------------------------ */
#else /* POSIX com ucontext */

#if defined(__APPLE__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 600 /* o macOS só expõe ucontext com isto */
#endif
#include <ucontext.h>

struct CoFiber {
  ucontext_t ctx;
  void *stack;
  CoFiberFn fn;
  void *arg;
  bool started;
};

static COFIBER_TLS CoFiber s_main;
static COFIBER_TLS bool s_ready;
static COFIBER_TLS CoFiber *s_current;
static COFIBER_TLS CoFiber *s_starting; /* makecontext não passa ponteiro de forma portável */

const char *cofiber_backend_name(void) { return "ucontext"; }

bool cofiber_thread_init(void) {
  if (!s_ready) {
    s_ready = true;
    s_current = &s_main;
  }
  return true;
}

CoFiber *cofiber_main(void) { return s_ready ? &s_main : NULL; }
CoFiber *cofiber_current(void) { return s_current; }

static void cofiber_entry(void) {
  CoFiber *self = s_starting;
  s_starting = NULL;
  self->fn(self->arg);
  cofiber_fn_returned();
}

CoFiber *cofiber_create(size_t stack_size, CoFiberFn fn, void *arg) {
  if (!s_ready || !fn) return NULL;
  CoFiber *f = (CoFiber *)calloc(1, sizeof(*f));
  if (!f) return NULL;
  size_t size = stack_size ? stack_size : COFIBER_DEFAULT_STACK;
  f->stack = malloc(size);
  if (!f->stack || getcontext(&f->ctx) != 0) {
    free(f->stack);
    free(f);
    return NULL;
  }
  f->fn = fn;
  f->arg = arg;
  f->ctx.uc_stack.ss_sp = f->stack;
  f->ctx.uc_stack.ss_size = size;
  f->ctx.uc_link = NULL;
  makecontext(&f->ctx, cofiber_entry, 0);
  return f;
}

void cofiber_switch(CoFiber *to) {
  if (to == s_current) return;
  CoFiber *from = s_current;
  s_current = to;
  if (to != &s_main && !to->started) {
    to->started = true; /* a primeira entrada lê s_starting em cofiber_entry */
    s_starting = to;
  }
  swapcontext(&from->ctx, &to->ctx);
}

void cofiber_destroy(CoFiber *fiber) {
  if (!fiber || fiber == &s_main || fiber == s_current) return;
  free(fiber->stack);
  free(fiber);
}

#endif
