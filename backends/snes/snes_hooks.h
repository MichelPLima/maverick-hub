/*
 * Ganchos de PC para as melhorias: quando a CPU do LakeSnes vai executar a
 * instrução de um endereço registrado, o callback roda antes. Ele pode só
 * observar (registradores, RAM) ou desviar a execução (mudar A, X, Y e o PC).
 *
 * Os ganchos só valem para código que roda na CPU emulada: o original no modo
 * timed e o interpretado pelo fallback (backends/snes/snes_call). Código
 * recompilado não passa pela CPU, então a rotina que contém um gancho precisa
 * ficar em [recomp.exclude] no recomp.toml do jogo, com o motivo.
 *
 * O comparador por quadro (frame_compare) roda a referência sem ganchos.
 * Uma melhoria que desvia a execução muda o estado do jogo: por isso toda
 * melhoria fica atrás de uma opção desligada por padrão.
 */
#ifndef MMX_BACKENDS_SNES_HOOKS_H
#define MMX_BACKENDS_SNES_HOOKS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SnesHookCpu SnesHookCpu; /* a Cpu do LakeSnes */

/* Devolve true se mudou o PC (a instrução no endereço do gancho não roda; a
 * CPU continua do PC novo). false: a instrução roda normalmente. */
typedef bool (*SnesHookFn)(SnesHookCpu *cpu, void *user);

/* Registra um gancho em BBAAAA (até 64). Instale depois de ligar a
 * recompilação e as fibers, para ficar por fora dos ganchos delas. */
bool snes_hooks_add(uint32_t addr, SnesHookFn fn, void *user);
void snes_hooks_install(void);
/* Tira todos os ganchos (troca de jogo pelo hub). Continua instalado. */
void snes_hooks_clear(void);
/* Depuração: avisa no stderr cada mudança de um byte da WRAM e a instrução
 * que o gravou (só código que passa pela CPU emulada; até 8 endereços). */
void snes_hooks_watch(uint32_t wram_addr);

/* Registradores. A e índices sempre em 16 bits; o chamador sabe a largura
 * pelo código original. */
uint16_t snes_hook_a(const SnesHookCpu *c);
uint16_t snes_hook_x(const SnesHookCpu *c);
uint16_t snes_hook_y(const SnesHookCpu *c);
uint16_t snes_hook_dp(const SnesHookCpu *c); /* página direta (D) */
void snes_hook_set_a8(SnesHookCpu *c, uint8_t v); /* só o byte baixo */
void snes_hook_set_a(SnesHookCpu *c, uint16_t v);  /* os 16 bits */
void snes_hook_set_y(SnesHookCpu *c, uint16_t v);
/* Desvia para BBAAAA. */
void snes_hook_jump(SnesHookCpu *c, uint32_t addr);
/* Lê um byte do barramento sem gastar ciclos (ROM e RAM; registradores de
 * hardware podem ter efeito colateral). Endereço de 24 bits. */
uint8_t snes_hook_read8(SnesHookCpu *c, uint32_t addr);
uint8_t snes_hook_db(const SnesHookCpu *c);
/* Flag de carry (para devolver o resultado de uma comparação trocada). */
void snes_hook_set_carry(SnesHookCpu *c, bool on);

#ifdef __cplusplus
}
#endif

#endif
