/* Fibers: ver fiber.h. */
#include "fiber/fiber.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
#elif defined(__ANDROID__) && (defined(__aarch64__) || defined(__x86_64__))

/* O bionic não tem ucontext: troca de contexto própria em assembly. A troca
 * guarda na pilha da fiber que sai os registradores que a ABI manda preservar
 * (AAPCS64: x19-x30 e d8-d15; System V x86-64: rbx, rbp e r12-r15), grava o
 * ponteiro de pilha e carrega o da fiber que entra. Uma fiber nova começa com
 * uma pilha montada como se tivesse acabado de chamar a troca: o retorno cai
 * no trampolim, que passa a fiber (guardada em x19 ou rbx) para
 * cofiber_start. */

struct CoFiber {
  void *sp; /* topo salvo da pilha enquanto não está rodando */
  void *stack;
  CoFiberFn fn;
  void *arg;
};

void mmx_cofiber_swap(void **save_sp, void *load_sp);
void mmx_cofiber_trampoline(void);
void mmx_cofiber_start(CoFiber *self);

#if defined(__aarch64__)
__asm__(
    ".text\n"
    ".p2align 2\n"
    ".global mmx_cofiber_swap\n"
    ".type mmx_cofiber_swap, %function\n"
    "mmx_cofiber_swap:\n"
    "  sub sp, sp, #176\n"
    "  stp x19, x20, [sp, #0]\n"
    "  stp x21, x22, [sp, #16]\n"
    "  stp x23, x24, [sp, #32]\n"
    "  stp x25, x26, [sp, #48]\n"
    "  stp x27, x28, [sp, #64]\n"
    "  stp x29, x30, [sp, #80]\n"
    "  stp d8, d9, [sp, #96]\n"
    "  stp d10, d11, [sp, #112]\n"
    "  stp d12, d13, [sp, #128]\n"
    "  stp d14, d15, [sp, #144]\n"
    "  mov x2, sp\n"
    "  str x2, [x0]\n"
    "  mov sp, x1\n"
    "  ldp x19, x20, [sp, #0]\n"
    "  ldp x21, x22, [sp, #16]\n"
    "  ldp x23, x24, [sp, #32]\n"
    "  ldp x25, x26, [sp, #48]\n"
    "  ldp x27, x28, [sp, #64]\n"
    "  ldp x29, x30, [sp, #80]\n"
    "  ldp d8, d9, [sp, #96]\n"
    "  ldp d10, d11, [sp, #112]\n"
    "  ldp d12, d13, [sp, #128]\n"
    "  ldp d14, d15, [sp, #144]\n"
    "  add sp, sp, #176\n"
    "  ret\n"
    ".size mmx_cofiber_swap, .-mmx_cofiber_swap\n"
    ".p2align 2\n"
    ".global mmx_cofiber_trampoline\n"
    ".type mmx_cofiber_trampoline, %function\n"
    "mmx_cofiber_trampoline:\n"
    "  mov x0, x19\n"
    "  bl mmx_cofiber_start\n"
    "  brk #0\n"
    ".size mmx_cofiber_trampoline, .-mmx_cofiber_trampoline\n");
#define COFIBER_FRAME 176
#else /* x86_64 */
__asm__(
    ".text\n"
    ".p2align 4\n"
    ".global mmx_cofiber_swap\n"
    ".type mmx_cofiber_swap, @function\n"
    "mmx_cofiber_swap:\n"
    "  pushq %rbp\n"
    "  pushq %rbx\n"
    "  pushq %r12\n"
    "  pushq %r13\n"
    "  pushq %r14\n"
    "  pushq %r15\n"
    "  movq %rsp, (%rdi)\n"
    "  movq %rsi, %rsp\n"
    "  popq %r15\n"
    "  popq %r14\n"
    "  popq %r13\n"
    "  popq %r12\n"
    "  popq %rbx\n"
    "  popq %rbp\n"
    "  ret\n"
    ".size mmx_cofiber_swap, .-mmx_cofiber_swap\n"
    ".p2align 4\n"
    ".global mmx_cofiber_trampoline\n"
    ".type mmx_cofiber_trampoline, @function\n"
    "mmx_cofiber_trampoline:\n"
    "  movq %rbx, %rdi\n"
    "  call mmx_cofiber_start\n"
    "  ud2\n"
    ".size mmx_cofiber_trampoline, .-mmx_cofiber_trampoline\n");
#endif

static COFIBER_TLS CoFiber s_main;
static COFIBER_TLS bool s_ready;
static COFIBER_TLS CoFiber *s_current;

const char *cofiber_backend_name(void) {
#if defined(__aarch64__)
  return "asm-arm64";
#else
  return "asm-x86_64";
#endif
}

bool cofiber_thread_init(void) {
  if (!s_ready) {
    s_ready = true;
    s_current = &s_main;
  }
  return true;
}

CoFiber *cofiber_main(void) { return s_ready ? &s_main : NULL; }
CoFiber *cofiber_current(void) { return s_current; }

void mmx_cofiber_start(CoFiber *self) {
  self->fn(self->arg);
  cofiber_fn_returned();
}

CoFiber *cofiber_create(size_t stack_size, CoFiberFn fn, void *arg) {
  if (!s_ready || !fn) return NULL;
  CoFiber *f = (CoFiber *)calloc(1, sizeof(*f));
  if (!f) return NULL;
  size_t size = stack_size ? stack_size : COFIBER_DEFAULT_STACK;
  f->stack = malloc(size);
  if (!f->stack) {
    free(f);
    return NULL;
  }
  f->fn = fn;
  f->arg = arg;
  uintptr_t top = ((uintptr_t)f->stack + size) & ~(uintptr_t)15;
#if defined(__aarch64__)
  /* Quadro da troca: x19..x28, x29, x30, d8..d15 (176 bytes). */
  uint64_t *frame = (uint64_t *)(top - COFIBER_FRAME);
  memset(frame, 0, COFIBER_FRAME);
  frame[0] = (uint64_t)(uintptr_t)f;                      /* x19 */
  frame[11] = (uint64_t)(uintptr_t)mmx_cofiber_trampoline; /* x30 */
  f->sp = frame;
#else
  /* r15 r14 r13 r12 rbx rbp e o retorno. Depois do ret, rsp fica alinhado em
   * 16, como o trampolim espera antes do call. */
  uint64_t *frame = (uint64_t *)(top - 16 - 7 * 8);
  memset(frame, 0, 7 * 8);
  frame[4] = (uint64_t)(uintptr_t)f;                      /* rbx */
  frame[6] = (uint64_t)(uintptr_t)mmx_cofiber_trampoline; /* retorno */
  f->sp = frame;
#endif
  return f;
}

void cofiber_switch(CoFiber *to) {
  if (to == s_current) return;
  CoFiber *from = s_current;
  s_current = to;
  mmx_cofiber_swap(&from->sp, to->sp);
}

void cofiber_destroy(CoFiber *fiber) {
  if (!fiber || fiber == &s_main || fiber == s_current) return;
  free(fiber->stack);
  free(fiber);
}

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
