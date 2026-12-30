/* Os números do executável que o modo Reforma troca: ver mmx6_reform.h. */
#include "mmx6_reform.h"

/* --- High Max -------------------------------------------------------------------- */

/* Por ataque, na ordem do jogo: reação (0: acusa o golpe; FF: rebate) e vida
 * que tira. Uma tabela vale com ele em guarda; a outra, nos dois segundos em
 * que um golpe forte o deixa aberto. No original nenhum golpe tirava vida com
 * ele em guarda, e com ele aberto o buster do X, até carregado, rebatia: só com
 * as armas dos chefes ele era vencível, e nada dizia isso. */
#define GUARD(attack, now) {MMX6_REFORM_BOSSES, 0x8007523Cu + (attack) * 2u, 0x0000u, (now) << 8}
#define OPEN(attack, now) {MMX6_REFORM_BOSSES, 0x800752DCu + (attack) * 2u, 0x00FFu, (now) << 8}

const Mmx6NumberEdit mmx6_number_edits[] = {
    /* Secret Lab 2: o teto da última prensa (addiu v1,v1), 32 pixels acima */
    {MMX6_REFORM_LABS, 0x80047224u, 0x0831u, 0x0811u},
    /* os que o abrem passam a tirar vida, e a barra dele mostra o caminho */
    GUARD(18, 2), GUARD(19, 2), GUARD(20, 2), /* buster carregado, por armadura */
    GUARD(43, 2), GUARD(46, 2), GUARD(56, 2), /* Blade e Shadow: tiro e sabre carregados */
    GUARD(33, 1), GUARD(34, 1), GUARD(35, 1), GUARD(36, 1), GUARD(42, 1), /* técnicas do Zero */
    GUARD(44, 4),                                                         /* Rekkoha */
    /* e com ele aberto tudo o que rebatia entra */
    OPEN(0, 1), OPEN(9, 2),                                                      /* buster: simples e meia carga */
    OPEN(18, 4), OPEN(19, 4), OPEN(20, 4), OPEN(43, 4), OPEN(56, 4),             /* carregado */
    OPEN(2, 3), OPEN(54, 2),                                                     /* Ice Burst e Yammar Option */
    OPEN(45, 1), OPEN(50, 2), OPEN(51, 2),                                       /* Shadow Buster e o sabre do X */
    OPEN(34, 3), OPEN(44, 8), OPEN(47, 8), OPEN(49, 4), OPEN(57, 8),             /* Shoenzan e os ataques especiais */
    /* --- ranks ------------------------------------------------------------------ */
    /* Almas para o UH e para o PA. O Zero Nightmare de nível 4, que pede PA, some
     * com 3000 almas: no original ninguém chegava a ele. */
    {MMX6_REFORM_RANKS, 0x8006D624u, 9999u, 4000u},
    {MMX6_REFORM_RANKS, 0x8006D626u, 5000u, 2000u},
};
const int mmx6_number_edit_count = (int)(sizeof(mmx6_number_edits) / sizeof(mmx6_number_edits[0]));
