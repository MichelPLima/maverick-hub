/* Cenário que brilha: catálogo, por fase, das cores do cenário que são luz
 * (lava, lâmpadas, telas). Cada entrada é uma faixa de índices da CGRAM numa
 * camada (código do mapa de camadas: 1 a 4 = BG1 a BG4). Ver
 * docs/context/mmx1-brilho.md, "Cenário que brilha". */
#ifndef MMX1_SCENERY_H
#define MMX1_SCENERY_H

#include <stdbool.h>
#include <stdint.h>

/* Tabelas da fase atual: glow[código][índice] (0 a 255: quanto o pixel
 * brilha, halo) e emit[código][índice] (quanto ilumina em volta, com a luz
 * no cenário). Códigos 0 a 4. Devolve false se a fase não tem nada no
 * catálogo (ou não é uma fase). */
bool mmx1_scenery_tables(const uint8_t *ram, uint8_t glow[5][256], uint8_t emit[5][256]);

#endif
