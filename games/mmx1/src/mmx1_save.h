/*
 * Salvamento automático do X1 (o original só tem senha).
 *
 * Grava o que a senha guarda: corações, sub-tanques, peças da armadura,
 * chefes vencidos (as armas) e a fase de introdução concluída. Grava quando
 * isso muda durante o jogo: ao pegar um item e ao vencer um chefe (fim da
 * fase). Carregar reinicia o console e, logo depois de ligar o som, segue o
 * caminho da senha aceita: desmonta o título e vai para a seleção de fases
 * com o progresso escrito como o decodificador da senha escreve (sub-tanques
 * vazios, armas cheias, duas vidas). As fases do Sigma não entram, como na
 * senha.
 *
 * Detalhes (endereços, rotina da senha) em docs/context/mmx1-salvamento.md.
 *
 * Opção: mmx1.autosave = on|off (padrão off). Carregar funciona com ela
 * desligada, se houver um arquivo.
 */
#ifndef MMX1_SAVE_H
#define MMX1_SAVE_H

#include <stdbool.h>

/* path: arquivo do salvamento. Registra os ganchos do carregamento. */
void mmx1_save_init(const char *path);
void mmx1_save_set_auto(bool on);
bool mmx1_save_exists(void);
/* O que o arquivo guarda, contado para mostrar: chefes vencidos (0 a 8),
 * corações (0 a 8), sub-tanques (0 a 4) e peças da armadura (0 a 4). false
 * se não há arquivo válido. */
typedef struct Mmx1SaveSummary {
  int bosses, hearts, tanks, armor;
} Mmx1SaveSummary;
bool mmx1_save_summary(Mmx1SaveSummary *out);
/* Depois de cada quadro. Devolve true se gravou agora. */
bool mmx1_save_after_frame(void);
/* Lê o arquivo e arma o carregamento; quem chama reinicia o console em
 * seguida. false se não há arquivo válido. */
bool mmx1_save_load(void);

#endif
