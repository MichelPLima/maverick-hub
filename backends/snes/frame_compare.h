/*
 * Comparador por quadro: o código recompilado contra a ROM original.
 *
 * A cada quadro de vídeo:
 *   1. salva o estado da máquina (S0);
 *   2. desliga o gancho da CPU e roda o quadro só com a ROM original;
 *      guarda WRAM, VRAM, OAM e CGRAM (referência);
 *   3. restaura S0, religa o gancho e deixa o laço normal rodar o quadro com
 *      o código recompilado;
 *   4. compara o resultado com a referência.
 *
 * Os dois lados partem do mesmo estado e recebem a mesma entrada, então a
 * deriva de tempo do código gerado não se acumula: cada quadro é conferido
 * isolado. O jogo segue pelo caminho do código recompilado. As fibers
 * suspensas não são tocadas pela passada original (o gancho fica desligado),
 * então continuam válidas quando o estado S0 volta.
 *
 * Isso aplica a decisão 2 do projeto (estado ao fim de cada quadro), com uma
 * diferença: a referência roda no mesmo processo, a partir do mesmo estado.
 */
#ifndef MMX_BACKENDS_SNES_FRAME_COMPARE_H
#define MMX_BACKENDS_SNES_FRAME_COMPARE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SnesCompareConfig {
  /* Endereços de WRAM ignorados: "7E0100-7E02FF,7E0B9E" (24 bits, faixas
   * inclusivas). NULL ou vazio = nenhum. */
  const char *ignore;
  /* Endereço de 24 bits de um contador de quadros lógicos (no X1, $7E0B9B),
   * para separar quadros em que um lado teve lag. 0 = não usar. */
  uint32_t logical_frame_addr;
  /* Quantos quadros divergentes detalhar no stderr (o resto só conta). */
  int max_report;
  /* Para no primeiro quadro divergente (depuração). */
  bool stop_on_diff;
  /* Opcional: o jogo marca, a cada quadro, endereços de WRAM cujo conteúdo
   * não importa naquele momento (pilha abaixo do S de cada tarefa, buffers
   * ainda em preenchimento). `ignore` tem um bit por byte de WRAM
   * ($7E0000 = bit 0 do byte 0) e chega zerado; marque com snes_compare_mark. */
  /* `before` é a WRAM no início do quadro, igual para os dois lados. */
  void (*frame_mask)(const uint8_t *rom_wram, const uint8_t *recomp_wram, const uint8_t *before,
                     uint8_t *ignore);
  /* Opcional: o jogo diz se a lógica do quadro terminou (as tarefas cederam
   * a vez). Se um dos lados não terminou, o estado é de um ponto qualquer no
   * meio do trabalho e depende da temporização: o quadro conta como lag. */
  bool (*frame_done)(const uint8_t *wram);
} SnesCompareConfig;

/* Marca [first, last] (endereços de 24 bits, $7E0000-$7FFFFF) em `ignore`. */
void snes_compare_mark(uint8_t *ignore, uint32_t first, uint32_t last);

bool snes_compare_init(const SnesCompareConfig *cfg);

/* Chame depois de snesrecomp_realframe_begin e antes de
 * snesrecomp_realframe_end: roda a passada de referência. */
void snes_compare_before_frame(void);

/* Chame depois de snesrecomp_realframe_end: compara. Devolve false se o
 * quadro divergiu e stop_on_diff está ligado. */
bool snes_compare_after_frame(void);

void snes_compare_report(void);

#ifdef __cplusplus
}
#endif

#endif /* MMX_BACKENDS_SNES_FRAME_COMPARE_H */
