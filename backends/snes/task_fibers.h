/*
 * Tarefas cooperativas de jogos de SNES com código recompilado em fibers.
 *
 * Vários jogos (o X1, e provavelmente o X2 e o X3) rodam a lógica em tarefas
 * que trocam de pilha: uma rotina chama um "yield" que guarda o S da tarefa e
 * volta ao escalonador, que mais tarde retoma a tarefa com um RTS. Código
 * recompilado não consegue fazer isso numa função C comum, porque a pilha C
 * da chamada precisa sobreviver até a tarefa ser retomada.
 *
 * Este módulo resolve assim, no modo timed do snesrecomp:
 *
 *  - Toda rotina interceptada roda numa fiber própria (core/fiber).
 *  - Os pontos de yield do jogo ficam registrados na tabela de despacho com
 *    um tratador nativo. Quando o código recompilado chama um deles, a fiber
 *    é suspensa e a CPU emulada passa a executar o yield ORIGINAL da ROM,
 *    com a temporização real. O escalonador original continua no comando.
 *  - Quando o escalonador retoma a tarefa, o RTS do yield cai no endereço de
 *    retorno que o código recompilado empilhou, com o S esperado. O gancho
 *    da CPU reconhece esse par (PC, S) na tarefa certa e continua a fiber.
 *  - O mesmo vale quando o yield é alcançado pelo interpretador de fallback
 *    dentro de uma rotina recompilada.
 *
 * Como o código gerado empilha na pilha emulada exatamente o que a ROM
 * empilharia, a memória fica idêntica à execução original. Se uma fiber
 * suspensa ficar órfã (tarefa encerrada ou reiniciada), a tarefa pode seguir
 * no interpretador sem ela; a fiber é descartada.
 *
 * Nada aqui depende de um jogo: os endereços vêm de SnesTaskConfig.
 */
#ifndef MMX_BACKENDS_SNES_TASK_FIBERS_H
#define MMX_BACKENDS_SNES_TASK_FIBERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SNES_TASKS_MAX_POINTS 16

typedef struct SnesTaskConfig {
  /* Endereço de 24 bits do byte com o identificador da tarefa atual
   * (no X1, $7E00A0). Distingue as tarefas suspensas. */
  uint32_t task_id_addr;
  /* PC em que o escalonador inicia uma tarefa nova, com o identificador
   * dela no byte baixo de X. Uma fiber que estava suspensa para aquela
   * tarefa é descartada. 0 = não usar. */
  uint32_t task_start_pc;
  /* Pontos de yield, chamados com JSR (o topo da pilha é o retorno). */
  uint32_t yield_points[SNES_TASKS_MAX_POINTS];
  int yield_count;
  /* Pontos de saída de tarefa, alcançados com JMP e sem retorno. */
  uint32_t exit_points[SNES_TASKS_MAX_POINTS];
  int exit_count;
  /* Tamanho reservado da pilha de cada fiber (0 = 1 MiB). */
  size_t fiber_stack;
} SnesTaskConfig;

/* Liga o modo de fibers: registra os tratadores dos pontos de yield e de
 * saída na tabela de despacho e instala o gancho da CPU. Chame depois de
 * registrar as rotinas geradas e de recomp_timed_recomp_enable (o gancho
 * anterior continua sendo chamado para o profiler). */
bool snes_tasks_enable(const SnesTaskConfig *cfg);

/* Intercepta uma rotina recompilada (já registrada na tabela de despacho).
 * entry_mx: bits M ($20) e X ($10) do P com que o código foi gerado. Se a CPU
 * chegar ao endereço com outras larguras (por JMP ou queda de fluxo, que o
 * profiler não vê), a rotina original roda no lugar. Sem limite de quantidade. */
void snes_tasks_add_intercept(uint32_t addr, bool is_long, uint8_t entry_mx);

/* Estatísticas no stderr. */
void snes_tasks_report(void);

#ifdef __cplusplus
}
#endif

#endif /* MMX_BACKENDS_SNES_TASK_FIBERS_H */
