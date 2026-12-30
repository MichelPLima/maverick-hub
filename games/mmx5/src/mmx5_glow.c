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

static const uint8_t k_near[1][2] = {{0, 0}};

const XpsGlowGame g_mmx5_lights = {
    .engine = X5_ENGINE,
    .playing = X5_PLAYING,
    .player = X5_PLAYER,
    .ride = {X5_BIKE, X5_ARMOR},
    .pools = k_pools,
    .pool_count = sizeof(k_pools) / sizeof(k_pools[0]),
    .clut = 0x7900,
    .near_layers = k_near,
    .stages = 0,
};

const PsxGlowGame g_mmx5_glow = {"mmx5", xps_glow_info};
