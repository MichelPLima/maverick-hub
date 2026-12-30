/*
 * Modo Reforma: o Nightmare com escolha. O efeito de uma fase só aparece quando
 * o jogador tem a arma que o enfrenta (ou sempre, ou nunca: é uma opção), e
 * enquanto ele dura as almas valem o dobro. O escuro fica menos escuro, e a Ray
 * Arrow em punho o clareia. O hub mostra que efeito é, de que fase veio e com
 * que arma se enfrenta (mmx6_notice.c).
 */
#ifndef MMX6_NIGHTMARE_H
#define MMX6_NIGHTMARE_H

#include "psx.h"

typedef enum Mmx6NightmareWhen {
  MMX6_NIGHTMARE_ARMED, /* só com a arma que o enfrenta */
  MMX6_NIGHTMARE_ALWAYS,
  MMX6_NIGHTMARE_NEVER
} Mmx6NightmareWhen;

/* 1: Bug, 2: Ice, 3: Fire, 4: Iron, 5: Cube, 6: Rain, 7: Mirror, 8: Dark. É
 * também a fase de onde vem e a arma que o enfrenta. */
typedef struct Mmx6NightmareState {
  uint8_t stage, effect;
  bool selecting; /* na escolha de fase; senão, a fase acabou de começar */
  bool awake;     /* aparece (ou vai aparecer) */
  bool off;       /* a opção é nunca */
} Mmx6NightmareState;

void mmx6_nightmare_set_enabled(bool enabled);
void mmx6_nightmare_set_when(Mmx6NightmareWhen when);
/* false: nada a mostrar agora. */
bool mmx6_nightmare_state(const Psx *p, Mmx6NightmareState *out);
void mmx6_nightmare_install(PsxBlockFn *table);

#endif
