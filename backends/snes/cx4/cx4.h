/*
 * Cx4 (Hitachi HG51B S169), o coprocessador do Mega Man X2 e do X3.
 *
 * Emulação no nível de instrução, portada para C do ares (ISC; ver
 * third_party/NOTICES.md e LICENSE-ares.txt ao lado). O programa do chip vem
 * da própria ROM do jogo. A tabela matemática interna (1024 constantes de 24
 * bits: recíproco, raiz, seno, arco seno, tangente e cosseno) é calculada
 * por fórmula na inicialização; nenhum dump entra no repositório.
 *
 * O chip só enxerga a ROM do cartucho e a própria RAM, e a CPU só fala com
 * ele por $6000-$7FFF (bancos $00-$3F e $80-$BF). Por isso ele roda em
 * atraso: a cada acesso da CPU (ou do DMA), anda até o instante atual do
 * console (snes->cycles). Só existe um cartucho por processo, como no dsp1
 * do LakeSnes.
 */
#ifndef MMX_BACKENDS_SNES_CX4_H
#define MMX_BACKENDS_SNES_CX4_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct StateHandler;

/* A ROM (LoROM, já com tamanho de potência de 2) tem um Cx4 no cabeçalho? */
bool cx4_detect(const uint8_t *rom, uint32_t size);

/* Zera o chip. rom precisa continuar válida. irq liga e desliga a linha de
 * IRQ da CPU (pode ser NULL). */
void cx4_init(const uint8_t *rom, uint32_t size, void (*irq)(void *user, bool on), void *user);
void cx4_reset(void);

/* Anda até o instante now (ciclos do clock mestre do console, 21,477 MHz). */
void cx4_sync(uint64_t now);

/* Acesso da CPU em $6000-$7FFF (adr é o endereço baixo). Sincroniza antes. */
uint8_t cx4_read(uint16_t adr, uint8_t open_bus, uint64_t now);
void cx4_write(uint16_t adr, uint8_t val, uint64_t now);

/* Com o barramento da ROM ocupado pelo chip (DMA ou carga de programa), a
 * CPU lê os vetores ($00:FFE0-$FFFF) dos registradores dele. Devolve true e
 * o valor nesse caso. */
bool cx4_vector(uint16_t adr, uint8_t *val, uint64_t now);

/* Save state (StateHandler do LakeSnes). */
void cx4_handle_state(struct StateHandler *sh);

/* A tabela matemática (1024 valores de 24 bits), para os testes. */
const uint32_t *cx4_data_rom(void);

/* Instruções executadas desde o começo (depuração e desempenho). */
uint64_t cx4_instructions(void);

/*
 * Ganchos no programa do chip, para as melhorias: o callback roda antes da
 * instrução pc (0 a 255) da página do programa que começa no endereço page da
 * ROM. Pode observar ou mudar registradores e RAM. Devolve true se desviou
 * (cx4_hook_jump): a instrução do endereço não roda. Até 16.
 */
typedef bool (*Cx4HookFn)(void *user);
bool cx4_hooks_add(uint32_t page, uint8_t pc, Cx4HookFn fn, void *user);
void cx4_hooks_clear(void);
/* Registradores gerais (0 a 15, 24 bits) e os 3 KiB de RAM do chip
 * ($6000-$6BFF da CPU). */
uint32_t cx4_hook_reg(int r);
void cx4_hook_set_reg(int r, uint32_t v);
void cx4_hook_jump(uint8_t pc); /* na mesma página */
uint8_t *cx4_ram(void);

#ifdef __cplusplus
}
#endif

#endif
