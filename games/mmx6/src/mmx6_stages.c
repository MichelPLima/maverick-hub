/* O que muda em cada fase no modo Reforma: ver mmx6_reform.h. */
#include "mmx6_ram.h"
#include "mmx6_reform.h"

#define COUNT(a) (uint16_t)(sizeof(a) / sizeof((a)[0]))
#define OUT(i, t, s, k, x, y) {i, {t, s, k, x, y}, {t, s, k, MMX6_NOWHERE, MMX6_NOWHERE}}

/* --- Amazon Area ----------------------------------------------------------------- */

/* A caverna dos espinhos. O fosso do meio era largo demais para o X sem
 * armadura; a mariposa e o besouro dele empurravam para baixo. */
static const Mmx6RecordEdit k_amazon_records[] = {
    OUT(64, 7, 0, 0, 1888, 1820),
    OUT(82, 4, 0, 0, 2032, 1696),
};
static const Mmx6BlockCopy k_amazon_blocks[] = {
    /* uma ilha igual à que fica logo antes */
    {116, 112, 6, 8, 107, 112},
    /* a descida às cegas depois dos fossos: chão no lugar dos espinhos */
    {150, 116, 4, 1, 150, 111}, {150, 117, 4, 2, 146, 111},
    {154, 118, 4, 1, 150, 111}, {154, 119, 4, 2, 146, 111},
    {158, 121, 4, 1, 150, 111}, {158, 122, 4, 2, 146, 111},
    {162, 121, 4, 1, 150, 111}, {162, 122, 4, 2, 146, 111},
};

/* --- North Pole Area ------------------------------------------------------------- */

static const Mmx6BlockCopy k_north_blocks[] = {
    /* os dois primeiros fossos da subida com avalanche: neve no lugar dos
     * espinhos, e eles viram abrigo */
    {73, 62, 4, 3, 178, 24},
    {107, 48, 4, 3, 178, 24},
    /* as duas passagens que só o Nightmare Fire abria */
    {313, 33, 2, 5, 283, 39},
    {313, 46, 2, 5, 285, 39},
};
/* e a da área secreta */
static const Mmx6BlockCopy k_north_secret_blocks[] = {{132, 67, 2, 5, 132, 76}};

/* --- Inami Temple ---------------------------------------------------------------- */

/* A chuva ácida: metade do ritmo, e para no último ponto de vida em vez de
 * matar. Os alvos que a desligam caem com metade dos tiros. */
#define RAIN(period, kill, target)                                                                                                    \
  {period, 0x2C4200B4u, 0x2C420168u} /* sltiu v0,v0,180 -> 360 */, {kill, 0x2402FF80u, 0x24020001u} /* li v0,-128 (morto) -> 1 */, { \
    target, 0x24020010u, 0x24020008u                                                                                                  \
  } /* li v0,16 -> 8 */
static const Mmx6WordEdit k_inami_words[] = {RAIN(0x800ED478u, 0x800ED4A8u, 0x800EB5A0u)};
static const Mmx6WordEdit k_inami_secret_words[] = {RAIN(0x800ECD68u, 0x800ECD98u, 0x800EB0E8u)};
/* os espinhos no teto dos vãos onde se pula: ficam a pedra e a queda */
static const Mmx6BlockCopy k_inami_blocks[] = {
    {488, 32, 4, 1, 488, 33}, {488, 41, 4, 1, 488, 33}, {488, 50, 4, 1, 488, 33},
    {536, 50, 4, 1, 488, 33}, {534, 22, 6, 1, 534, 23}, {544, 22, 6, 1, 534, 23},
};

/* --- Laser Institute ------------------------------------------------------------- */

/* Área secreta: os dois Reploids em cima de colunas entre espinhos. O nicho
 * vira um piso só. */
static const Mmx6BlockCopy k_laser_secret_blocks[] = {
    {41, 16, 2, 2, 43, 16}, {45, 16, 1, 2, 44, 16}, {46, 16, 2, 2, 43, 16}, {48, 16, 1, 2, 44, 16},
};

/* --- Secret Lab 2 ---------------------------------------------------------------- */

/* A última prensa da rota do Zero (camada 1) encostava no chão: só escapava
 * quem ficasse pendurado num fosso. Sobe dois blocos, como a segunda, e quem
 * se agacha no chão está a salvo; o teto dela está em mmx6_numbers.c. */
static const Mmx6BlockCopy k_labs_press[] = {{260, 116, 120, 13, 260, 118}, {260, 129, 120, 2, 260, 132}};
/* as caixas sólidas que descem com ela */
#define PRESS_BOX(i, x) {MMX6_FIXED | (i), {9, 2, 4, x, 2000}, {9, 2, 4, x, 1968}}
static const Mmx6RecordEdit k_labs_boxes[] = {
    PRESS_BOX(19, 4280), PRESS_BOX(20, 4520), PRESS_BOX(21, 4760), PRESS_BOX(22, 5000),
    PRESS_BOX(23, 5240), PRESS_BOX(24, 5480), PRESS_BOX(25, 5720), PRESS_BOX(26, 5960),
};

/* --- chefes ---------------------------------------------------------------------- */

/* Vida de cada um. Os fáceis ganham um pouco, o mais difícil perde um pouco, e
 * os três que só arrastavam a luta ficam com dois terços dela. */
#define SNAKE_HP 0x4Fu /* o anel (Nightmare Snake) tinha 0x7F, repetido em cada barra */
static const Mmx6WordEdit k_snake[] = {
    {0x800ED688u, 0x2402007Fu, 0x24020000u | SNAKE_HP}, {0x800ED6A4u, 0x2402007Fu, 0x24020000u | SNAKE_HP},
    {0x800ED740u, 0x2403007Fu, 0x24030000u | SNAKE_HP}, {0x800ED918u, 0x2403007Fu, 0x24030000u | SNAKE_HP},
    {0x800ED9C0u, 0x2403007Fu, 0x24030000u | SNAKE_HP}, {0x800EB49Cu, 0x2402007Fu, 0x24020000u | SNAKE_HP},
    {0x800EB494u, 0x2403FF80u, 0x24040000u - (SNAKE_HP + 1u)}, /* li v1,-(vida + 1) */
    {0x800EAB78u, 0x24020020u, 0x24020000u | (SNAKE_HP + 1u) / 4u}, {0x800EAB8Cu, 0x24020020u, 0x24020000u | (SNAKE_HP + 1u) / 4u},
};
static const Mmx6WordEdit k_yammark[] = {{0x800EFA1Cu, 0x24020020u, 0x24020028u}};
static const Mmx6WordEdit k_scaravich[] = {{0x800F2BD4u, 0x24020028u, 0x24020030u}};
static const Mmx6WordEdit k_mijinion[] = {{0x800F6788u, 0x24420030u, 0x24420026u}};
static const Mmx6WordEdit k_mother[] = {{0x800F62C0u, 0x24020074u, 0x24020048u}}; /* Nightmare Mother */
static const Mmx6WordEdit k_gate[] = {{0x800EF490u, 0x24020030u, 0x24020020u}};
#define WORDS(part, stage, area, words) {part, stage, area, 0, 0, NULL, NULL, words, 0, 0, COUNT(words)}

const Mmx6StageEdit mmx6_stage_edits[] = {
    {MMX6_REFORM_AMAZON, 1, 0, 0, 0x9BBDB354u, k_amazon_records, k_amazon_blocks, NULL, COUNT(k_amazon_records), COUNT(k_amazon_blocks), 0},
    {MMX6_REFORM_NORTH, 2, 0, 0, 0x3EF46E21u, NULL, k_north_blocks, NULL, 0, COUNT(k_north_blocks), 0},
    {MMX6_REFORM_NORTH, 0x13, 1, 0, 0x2039DBA1u, NULL, k_north_secret_blocks, NULL, 0, COUNT(k_north_secret_blocks), 0},
    {MMX6_REFORM_INAMI, 6, 0, 0, 0x3C757905u, NULL, k_inami_blocks, k_inami_words, 0, COUNT(k_inami_blocks), COUNT(k_inami_words)},
    {MMX6_REFORM_INAMI, 0x15, 1, 0, 0, NULL, NULL, k_inami_secret_words, 0, 0, COUNT(k_inami_secret_words)},
    {MMX6_REFORM_LASER, 0x16, 0, 0, 0x13D9594Fu, NULL, k_laser_secret_blocks, NULL, 0, COUNT(k_laser_secret_blocks), 0},
    {MMX6_REFORM_LABS, 0x12, 0, 1, 0xF5D3018Bu, k_labs_boxes, k_labs_press, NULL, COUNT(k_labs_boxes), COUNT(k_labs_press), 0},
    WORDS(MMX6_REFORM_BOSSES, 1, 0, k_yammark), WORDS(MMX6_REFORM_BOSSES, 3, 0, k_snake),
    WORDS(MMX6_REFORM_BOSSES, 5, 0, k_scaravich), WORDS(MMX6_REFORM_BOSSES, 8, 0, k_mijinion),
    WORDS(MMX6_REFORM_BOSSES, 0x10, 0, k_mother), WORDS(MMX6_REFORM_BOSSES, 0x12, 0, k_gate),
};
const int mmx6_stage_edit_count = COUNT(mmx6_stage_edits);
