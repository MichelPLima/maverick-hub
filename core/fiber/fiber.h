/*
 * Fibers: pilhas de execução cooperativas no mesmo thread.
 *
 * Uma fiber guarda uma pilha nativa própria. cofiber_switch suspende quem
 * chama e continua outra fiber de onde ela parou. Não há escalonador: quem
 * chama decide sempre para onde ir.
 *
 * Backends:
 *   Windows (x64 e arm64): fibers do Win32 (CreateFiberEx/SwitchToFiber).
 *   POSIX com ucontext (Linux e macOS de desktop): makecontext/swapcontext.
 *   Android (arm64 e x86_64): troca de contexto própria em assembly (o bionic
 *   não tem ucontext). Compilada com o NDK, ainda não executada num aparelho.
 *
 * Uso típico:
 *   cofiber_thread_init();                       // uma vez, no thread
 *   CoFiber *f = cofiber_create(1 << 20, fn, arg);
 *   cofiber_switch(f);                           // roda fn até ela trocar de volta
 *
 * A função da fiber nunca pode retornar: ela termina trocando para outra
 * fiber, e a fiber pode ser destruída depois por quem ficou com o controle.
 */
#ifndef MMX_CORE_FIBER_H
#define MMX_CORE_FIBER_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CoFiber CoFiber;
typedef void (*CoFiberFn)(void *arg);

/* Prepara o thread atual para trocar de fiber. Pode ser chamada mais de uma
 * vez. Devolve false se o backend não estiver disponível. */
bool cofiber_thread_init(void);

/* Fiber que representa o thread (a pilha original), válida depois de
 * cofiber_thread_init. */
CoFiber *cofiber_main(void);

/* Fiber que está rodando agora. */
CoFiber *cofiber_current(void);

/* Cria uma fiber com pilha de stack_size bytes (0 = padrão de 256 KiB).
 * Ela só começa a rodar no primeiro cofiber_switch para ela. */
CoFiber *cofiber_create(size_t stack_size, CoFiberFn fn, void *arg);

/* Suspende a fiber atual e continua `to`. Volta quando alguém trocar de novo
 * para a fiber que chamou. */
void cofiber_switch(CoFiber *to);

/* Libera uma fiber que não está rodando. A pilha dela é descartada como está:
 * nada do que estava pendente nela roda. Não use com cofiber_main(). */
void cofiber_destroy(CoFiber *fiber);

/* Nome do backend em uso, para log. */
const char *cofiber_backend_name(void);

#ifdef __cplusplus
}
#endif

#endif /* MMX_CORE_FIBER_H */
