/*
 * Salvamento automático do X1, do X2 e do X3 (os originais só têm senha).
 *
 * Grava o que a senha guarda: corações, sub-tanques, peças da armadura,
 * chefes vencidos (as armas), a fase de introdução concluída e, no X2, os
 * X-Hunters; no X3, chips, Ride Armors, Bit, Byte e Vile, o Zero e a fase do
 * laboratório do Doppler. Grava quando isso muda durante o jogo: ao pegar um item e ao
 * vencer um chefe (fim da fase). Carregar reinicia o console e, logo depois
 * de ligar o som, segue o caminho da senha aceita: desmonta o título e vai
 * para a seleção de fases com o progresso escrito como o decodificador da
 * senha escreve (sub-tanques vazios, armas cheias, duas vidas).
 *
 * Detalhes (endereços, rotina da senha) em docs/context/mmx1-salvamento.md e
 * docs/context/mmx2-motor.md.
 *
 * Opção: <id>.autosave = on|off (padrão off). Carregar funciona com ela
 * desligada, se houver um arquivo.
 */
#ifndef MMX_SAVE_H
#define MMX_SAVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MMX_SAVE_MAX_FIELDS 8

/* O que muda de um jogo para o outro. */
typedef struct MmxSaveGame {
  const char *id; /* vai na primeira linha do arquivo */
  /* Um byte cada, na ordem do arquivo ("nome=XX"). */
  int field_count;
  const char *fields[MMX_SAVE_MAX_FIELDS];
  /* Bits que só aparecem, nunca somem: um jogo novo que não tem todos os do
   * arquivo guarda o arquivo antigo como .bak. 0: o campo pode mudar. */
  uint8_t keeps[MMX_SAVE_MAX_FIELDS];
  void (*read)(const uint8_t *ram, uint8_t *v);
  /* Escreve o progresso como o decodificador da senha. */
  void (*write)(uint8_t *ram, const uint8_t *v);
  uint16_t ram_mode; /* modo do jogo: 2 da seleção de fases em diante */
  /* Caminho do carregamento. */
  uint32_t hook_wait;        /* a tarefa dorme A quadros */
  uint32_t hook_logo;        /* a abertura pergunta se apertaram um botão */
  uint32_t logo_exit;        /* fim da abertura (o caminho do botão) */
  uint32_t hook_title;       /* o salto para o título */
  uint32_t password_accepted; /* fim da senha aceita */
  uint32_t hook_password_screen, after_password_screen; /* a tela da senha, pulada */
} MmxSaveGame;

/* path: arquivo do salvamento. Registra os ganchos do carregamento. game
 * precisa continuar válido. */
void mmx_save_init(const MmxSaveGame *game, const char *path);
void mmx_save_set_auto(bool on);
bool mmx_save_exists(void);
/* Os bytes do arquivo, para o resumo da tela. false: sem arquivo válido. */
bool mmx_save_peek(uint8_t *v);
int mmx_save_bits(unsigned v);
/* Depois de cada quadro. Devolve true se gravou agora. */
bool mmx_save_after_frame(void);
/* Lê o arquivo e arma o carregamento; quem chama reinicia o console em
 * seguida. false se não há arquivo válido. */
bool mmx_save_load(void);
/* O mesmo com um progresso dado (treino de chefes), sem ler nem gravar o
 * arquivo. */
void mmx_save_load_values(const uint8_t *v);

#endif
