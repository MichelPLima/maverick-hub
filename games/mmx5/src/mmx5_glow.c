/* Ver mmx5_glow.h. Os tipos dos objetos e o que cada um é estão em
 * docs/context/mmx5-motor.md, "Aprimoramentos visuais". */
#include "mmx5_glow.h"

#include "mmx5_ram.h"

#define ALL XPS_GLOW_ALL
#define END XPS_GLOW_END

/* Tipos que são luz (levantados com psx-run --objects). */
static const XpsGlowType k_weapon_dark[] = {{7, ALL}, {56, ALL}, {57, ALL}, END}; /* Spike Ball e pedaços */
static const XpsGlowType k_shot_dark[] = { /* os tiros são luz, menos estes: mísseis, bombas, pedras, lâminas */
    {4, 1u << 0 | 1u << 2}, {5, ALL}, {7, ALL}, {8, ALL}, {9, ALL}, {23, 0xFFFF}, {28, ALL}, {34, ALL}, END};
static const XpsGlowType k_visual_lit[] = {
    {1, 1u << 0 | 1u << 3 | 1u << 9}, {2, ALL}, {3, 0x30FF}, {4, ~(1u << 3)}, {5, ALL}, {6, ALL}, {8, ALL}, {12, ALL},
    {13, ALL}, {17, ALL}, {33, ALL}, {39, ALL}, END};
static const XpsGlowType k_misc_lit[] = {{17, ALL}, {25, ALL}, {30, ALL}, {47, 1u << 0 | 1u << 1}, {51, 1u << 0},
                                         {63, ALL}, END};
static const XpsGlowType k_quad_lit[] = {{4, ALL}, {6, ALL}, END};
static const XpsGlowType k_main_lit[] = {{25, ALL}, {29, ALL}, {36, ALL}, END}; /* vírus e chamas */
static const XpsGlowType k_items[] = {{47, ALL}, END};

static const XpsGlowPool k_pools[] = {
    {X5_CHARGE_OBJECTS, 2, 0x50, GLOW_CHARGE, true, NULL},
    {X5_WEAPON_OBJECTS, X5_WEAPON_COUNT, X5_WEAPON_SIZE, GLOW_SHOT, true, k_weapon_dark},
    {X5_SHOT_OBJECTS, 32, 0x9C, GLOW_ESHOT, true, k_shot_dark},
    {X5_QUAD_OBJECTS, 64, 0x60, GLOW_ESHOT, false, k_quad_lit},
    {X5_MAIN_OBJECTS, X5_MAIN_COUNT, X5_MAIN_SIZE, GLOW_ITEM, false, k_items},
    {X5_MAIN_OBJECTS, X5_MAIN_COUNT, X5_MAIN_SIZE, GLOW_FX, false, k_main_lit},
    {X5_VISUAL_OBJECTS, X5_VISUAL_COUNT, X5_VISUAL_SIZE, GLOW_FX, false, k_visual_lit},
    {X5_MISC_OBJECTS, 128, 0x60, GLOW_FX, false, k_misc_lit},
};

static const XpsGlowScenery k_scenery[] = {
    /* Opening: painéis */
    {0, 0, 0, 0x05, 0x05, {150, 90, 160, 80}},
    /* Grizzly Slash: lâmpadas e os raios do comboio */
    {1, 0, 0, 0x01, 0x02, {130, 90, 180, 110}},
    {1, 0, 0, 0x03, 0x03, {130, 40, 200, 140}},
    /* Dark Dizzy: lâmpadas, letreiros e estrelas */
    {2, 0, 0, 0x04, 0x04, {150, 110, 190, 120}},
    {2, 0, 1, 0x01, 0x02, {120, 70, 130, 0}},
    {2, 1, 0, 0x05, 0x05, {150, 90, 170, 100}},
    {2, 1, 0, 0x4E, 0x4E, {150, 90, 170, 90}},
    {2, 1, 1, 0x00, 0x00, {150, 50, 130, 50}},
    /* Mattrex: lava e pedra em brasa */
    {4, 0, 0, 0x80, 0x80, {170, 130, 130, 60}},
    {4, 0, 1, 0x81, 0x81, {150, 110, 130, 100}},
    {4, 1, 0, 0x80, 0x80, {170, 130, 130, 60}},
    {4, 1, 0, 0x8D, 0x8D, {150, 110, 180, 110}},
    {4, 1, 1, 0x85, 0x85, {170, 120, 120, 100}},
    /* Squid Adler */
    {5, 0, 0, 0xC1, 0xC1, {150, 90, 170, 90}},
    {5, 0, 0, 0x100, 0x100, {120, 90, 180, 110}},
    {5, 0, 2, 0x45, 0x45, {110, 60, 160, 50}},
    /* Izzy Glow */
    {6, 0, 0, 0x03, 0x03, {130, 110, 180, 100}},
    /* Axle the Red */
    {7, 0, 0, 0x08, 0x08, {130, 110, 180, 110}},
    /* The Skiver */
    {8, 0, 0, 0x00, 0x00, {140, 80, 190, 110}},
    {8, 0, 0, 0x04, 0x04, {150, 110, 190, 110}},
    {8, 0, 0, 0x08, 0x08, {190, 150, 150, 80}},
    {8, 0, 0, 0x40, 0x40, {150, 100, 190, 110}},
    {8, 0, 0, 0x4A, 0x4A, {190, 110, 150, 70}},
    /* Zero Space: as linhas dos circuitos */
    {12, 0, 0, 0x00, 0x00, {130, 60, 150, 70}},
    {16, 0, 0, 0x00, 0x00, {130, 50, 150, 70}},
    {17, 0, 0, 0x03, 0x03, {130, 50, 150, 80}},
};

/* Medido andando pelas fases. */
static const uint8_t k_near[23][2] = {[2] = {2, 0},  [4] = {0, 2}, [5] = {2, 0}, [6] = {0, 2},  [7] = {2, 0},
                                      [8] = {2, 0},  [9] = {6, 0}, [10] = {6, 0}, [22] = {6, 0}};

const XpsGlowGame g_mmx5_lights = {
    .engine = X5_ENGINE,
    .playing = X5_PLAYING,
    .player = X5_PLAYER,
    .ride = {X5_BIKE, X5_ARMOR},
    .pools = k_pools,
    .pool_count = sizeof(k_pools) / sizeof(k_pools[0]),
    .scenery = k_scenery,
    .scenery_count = sizeof(k_scenery) / sizeof(k_scenery[0]),
    .clut = 0x7900,
    .near_layers = k_near,
    .stages = 23,
};

const PsxGlowGame g_mmx5_glow = {"mmx5", xps_glow_info};
