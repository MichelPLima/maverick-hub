/*
 * Modo Corrigido do X6: tira as injustiças do jogo sem mudar as fases nem o
 * ritmo. Cada correção tem a sua opção (mmx6.fix.*) e só vale com o modo
 * ligado (mmx6.mode). O motivo de cada uma está em
 * docs/context/mmx6-problemas.md; as rotinas, em docs/context/mmx6-motor.md.
 *
 * Os endereços vêm da documentação de acediez (X6 Tweaks), conferidos no
 * disco. O código daqui é nosso.
 */
#ifndef MMX6_FIX_H
#define MMX6_FIX_H

#include "psx.h"

typedef enum Mmx6Fix {
  MMX6_FIX_REPLOIDS, /* Reploid perdido volta quando a fase recomeça */
  MMX6_FIX_EXIT,     /* Exit Stage em qualquer fase depois da introdução */
  MMX6_FIX_LIVES,    /* cada fase começa com pelo menos as vidas padrão */
  MMX6_FIX_PARTS,    /* um espaço para peça desde o primeiro rank */
  MMX6_FIX_MAPS,     /* laboratórios do Gate: o X sem peça nenhuma consegue passar */
  MMX6_FIX_PRESS,    /* não levanta debaixo da prensa ao soltar o baixo */
  MMX6_FIX_DIVE,     /* Zero: soltar o ataque interrompe o Sentsuizan */
  MMX6_FIX_SHIELD,   /* Guard Shell encostado não multiplica os outros golpes */
  MMX6_FIX_BLADE,    /* Blade Armor: carregado nunca vale menos que sem carregar */
  MMX6_FIX_FALCON,   /* Falcon Armor: tiro que atravessa e dash na diagonal */
  MMX6_FIX_ERRORS,   /* erros pequenos do original: relatório e nível de chefe */
  MMX6_FIX_VOICES,   /* falas japonesas que ficaram no disco: nome dos chefes e vida baixa */
  MMX6_FIX_TITLE,    /* idem, na tela de título: "Rockman X6" */
  MMX6_FIX_FADES,    /* sem lentidão enquanto a tela escurece */
  MMX6_FIX_COUNT
} Mmx6Fix;

/* Nome de cada correção na opção mmx6.fix.<nome>. */
extern const char *const mmx6_fix_names[MMX6_FIX_COUNT + 1];
/* As que o modo Corrigido liga sozinho. O Guard Shell fica de fora: aquele
 * erro ajuda o jogador. A fala do título também: ela diz outro nome. */
#define MMX6_FIX_DEFAULT ((1u << MMX6_FIX_COUNT) - 1u - (1u << MMX6_FIX_SHIELD) - (1u << MMX6_FIX_TITLE))

void mmx6_fix_set(uint32_t mask); /* bit 1 << Mmx6Fix; 0: o jogo original */
/* "all" ou nomes separados por vírgula. false: nome desconhecido. */
bool mmx6_fix_parse(const char *text, uint32_t *mask);
void mmx6_fix_install(PsxBlockFn *table);

#endif
