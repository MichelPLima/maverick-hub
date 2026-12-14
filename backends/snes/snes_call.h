/*
 * Chamadas do código gerado (JSR/JSL e chamadas de cauda) com fallback para o
 * interpretador sem retorno sentinela.
 *
 * O código gerado empilha o endereço de retorno na pilha emulada, chama a
 * rotina pela tabela de despacho e depois desempilha (g_cpu.S += 2 ou 3). Numa
 * chamada de cauda (JML, ou JMP para um ponto de troca) não empilha nada: a
 * pilha já tem o retorno do chamador. Nos dois casos a pilha emulada é a mesma
 * da ROM no momento em que a rotina chamada começa.
 *
 * O fallback do snesrecomp (recomp_interp_call) empilha mais um retorno
 * sentinela antes de interpretar. Se a rotina interpretada cede a vez ao
 * escalonador do jogo lá dentro, o S salvo da tarefa e a pilha ficam 2 ou 3
 * bytes diferentes da ROM, e a ROM não consegue continuar daquele estado (no
 * X1: $80EE85 e $80EFBE, que despacham por JSR ($xxxx,X) para alvos que cedem
 * a vez). Ele também atende NMI e IRQ no meio da rotina, sem avançar o tempo
 * (proposta 8 em docs/upstream/snesrecomp-propostas.md).
 *
 * Aqui:
 *   - rotina com versão nativa: chama direto (como func_table_call);
 *   - sem versão nativa: interpreta a partir do S como está e termina quando
 *     um RTS/RTL/RTI leva o S acima do S de entrada; depois devolve o S de
 *     entrada, para o código gerado desempilhar como sempre;
 *   - interrupções pedidas durante a interpretação ficam guardadas e voltam
 *     para a CPU no fim, para o laço temporizado atendê-las;
 *   - ler $4212 avança a posição do PPU e também o contador da leitura
 *     automática do controle (bit 0), que de outro modo nunca baixaria.
 *
 * O build_gen.py troca func_table_call_jsr/func_table_call por estas funções
 * no C gerado. Com recomp_interp_force ligado (validação lockstep), o caminho
 * do snesrecomp é usado como antes.
 */
#ifndef MMX_BACKENDS_SNES_SNES_CALL_H
#define MMX_BACKENDS_SNES_SNES_CALL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Chamada por JSR (ou JMP de cauda no mesmo banco). */
bool snes_call_jsr(uint32_t snes_addr);
/* Chamada por JSL (ou JML de cauda). */
bool snes_call_jsl(uint32_t snes_addr);

/* Resumo no stderr: chamadas interpretadas, interrupções adiadas, abortos. */
void snes_call_report(void);

#ifdef __cplusplus
}
#endif

#endif
