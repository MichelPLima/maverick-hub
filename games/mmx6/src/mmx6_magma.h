/*
 * Magma Area refeita (modo Reforma). A fase original tem cinco lutas contra o
 * mesmo subchefe, um anel, em cada caminho; aqui fica uma, a da bifurcação. O
 * poço vira uma fuga: o magma sobe preso ao mapa, logo atrás do jogador, e a
 * câmera o acompanha. A travessia antes do chefe ganha uma maré de magma e uma
 * ilha para esperar por ela.
 *
 * O repositório só guarda a instrução de montagem (qual bloco e qual objeto vai
 * onde); os desenhos são os do disco. O motivo de cada mudança está em
 * docs/context/mmx6-problemas.md; os endereços, em docs/context/mmx6-motor.md.
 */
#ifndef MMX6_MAGMA_H
#define MMX6_MAGMA_H

#include "psx.h"

/* Vale a partir da próxima vez que a fase for carregada. */
void mmx6_magma_set_enabled(bool enabled);
void mmx6_magma_install(PsxBlockFn *table);

#endif
