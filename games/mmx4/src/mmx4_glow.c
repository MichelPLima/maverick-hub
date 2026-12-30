/* Ver mmx4_glow.h. Os tipos dos objetos e o que cada um é estão em
 * docs/context/mmx4-motor.md, "Aprimoramentos visuais". */
#include "mmx4_glow.h"

#include "mmx4_ram.h"

#define ALL XPS_GLOW_ALL
#define END XPS_GLOW_END

/* Tipos que são luz (levantados com psx-run --objects). */
static const XpsGlowType k_main_lit[] = {{20, ALL}, {42, ALL}, {59, ALL}, {62, ALL}, END};
static const XpsGlowType k_shot_dark[] = { /* os tiros são luz, menos estes: lâminas, bombas, gelo, pedaços, mísseis */
    {0, ALL}, {1, ALL}, {5, ALL}, {7, ALL}, {8, ALL}, {9, ALL}, {10, ALL}, {12, ALL}, {17, ALL}, {19, ALL}, {21, ALL},
    {25, ALL}, {28, ALL}, {29, ALL}, {30, ALL}, {35, ALL}, {37, ALL}, {38, ALL}, {39, ALL}, {43, ALL}, {57, ALL}, END};
static const XpsGlowType k_visual_lit[] = {
    {1, 1u << 0}, {2, ALL}, {3, 1u << 0 | 1u << 1 | 1u << 4 | 1u << 12}, {4, ALL}, {11, ALL}, {12, 0x5Eu}, {13, ALL},
    {15, ALL}, {16, ALL}, {20, ALL}, {21, ALL}, {25, ALL}, {26, ALL}, {30, ALL}, {31, ALL}, {32, ALL}, {33, ALL},
    {37, ALL}, END};
static const XpsGlowType k_misc_lit[] = {{11, ALL}, {17, ALL}, {24, ALL}, {25, ALL}, {27, ALL},
                                     {33, ALL}, {36, ALL}, {38, ALL}, {39, ALL}, {55, ALL}, END};
static const XpsGlowType k_quad_lit[] = {{4, ALL}, {9, ALL}, {10, ALL}, {14, ALL}, {15, ALL}, {16, ALL}, END};
static const XpsGlowType k_item_lit[] = {{2, ALL}, END};

static const XpsGlowPool k_pools[] = {
    {X4_CHARGE_OBJECTS, 2, 0x50, GLOW_CHARGE, true, NULL},
    {X4_WEAPON_OBJECTS, X4_WEAPON_COUNT, X4_WEAPON_SIZE, GLOW_SHOT, true, NULL},
    {X4_SHOT_OBJECTS, 32, 0x9C, GLOW_ESHOT, true, k_shot_dark},
    {X4_QUAD_OBJECTS, 32, 0x60, GLOW_ESHOT, false, k_quad_lit},
    {X4_MAIN_OBJECTS, X4_MAIN_COUNT, X4_MAIN_SIZE, GLOW_FX, false, k_main_lit},
    {X4_VISUAL_OBJECTS, X4_VISUAL_COUNT, X4_VISUAL_SIZE, GLOW_FX, false, k_visual_lit},
    {X4_MISC_OBJECTS, 64, 0x60, GLOW_FX, false, k_misc_lit},
    {X4_ITEM_OBJECTS, 32, 0x8C, GLOW_ITEM, false, k_item_lit},
};

static const XpsGlowScenery k_scenery[] = {
    /* Sky Lagoon */
    {0, 0, 0, 0xCF, 0xCF, {170, 100, 150, 110}},
    {0, 0, 1, 0xCF, 0xCF, {170, 100, 150, 110}},
    {0, 0, 0, 0x86, 0x86, {170, 120, 190, 130}},
    {0, 0, 1, 0xC8, 0xC8, {150, 100, 180, 60}},
    {0, 0, 2, 0x43, 0x45, {140, 40, 120, 0}},
    {0, 1, 1, 0x80, 0x80, {170, 140, 170, 120}},
    {0, 1, 1, 0x87, 0x87, {150, 130, 150, 90}},
    /* Jungle */
    {1, 0, 2, 0x8A, 0x8B, {140, 100, 200, 100}},
    {1, 1, 1, 0x8C, 0x8C, {140, 100, 200, 110}},
    /* Snow Base */
    {2, 1, 0, 0x40, 0x40, {180, 110, 160, 100}},
    {2, 1, 1, 0x40, 0x40, {180, 110, 160, 100}},
    {2, 1, 2, 0x40, 0x40, {180, 110, 160, 100}},
    {2, 1, 2, 0x83, 0x83, {110, 110, 160, 50}},
    /* Bio Laboratory: a coluna de luz, os degraus e as lâmpadas */
    {3, 0, 1, 0x01, 0x01, {120, 0, 120, 110}},
    {3, 0, 1, 0x03, 0x05, {180, 150, 180, 90}},
    {3, 0, 0, 0x81, 0x81, {170, 120, 200, 140}},
    {3, 0, 1, 0xC8, 0xC9, {130, 110, 200, 80}},
    {3, 1, 1, 0x01, 0x01, {120, 0, 120, 110}},
    {3, 1, 1, 0x03, 0x05, {180, 150, 180, 90}},
    {3, 1, 0, 0x46, 0x46, {170, 120, 200, 140}},
    {3, 1, 0, 0x81, 0x81, {150, 120, 200, 140}},
    {3, 1, 0, 0x85, 0x85, {150, 120, 200, 120}},
    {3, 1, 0, 0x43, 0x43, {160, 110, 160, 90}},
    {3, 1, 1, 0xC8, 0xC9, {130, 110, 200, 80}},
    /* Volcano */
    {4, 0, 1, 0x4B, 0x4B, {130, 100, 130, 110}},
    {4, 0, 2, 0x48, 0x49, {120, 100, 170, 120}},
    {4, 1, 1, 0x43, 0x43, {130, 80, 110, 90}},
    {4, 1, 2, 0x48, 0x49, {120, 100, 170, 120}},
    /* Marine Base */
    {5, 0, 0, 0x02, 0x02, {130, 100, 200, 120}},
    {5, 0, 2, 0x4C, 0x4C, {150, 110, 140, 70}},
    {5, 0, 2, 0xC0, 0xC0, {150, 110, 160, 90}},
    /* Cyber Space */
    {6, 0, 1, 0x03, 0x05, {130, 90, 180, 70}},
    {6, 0, 1, 0xC6, 0xC6, {150, 90, 180, 70}},
    {6, 0, 2, 0x0F, 0x0F, {110, 80, 150, 0}},
    {6, 0, 0, 0x0E, 0x0E, {170, 120, 120, 60}},
    {6, 1, 0, 0x06, 0x06, {140, 100, 200, 130}},
    {6, 1, 0, 0x09, 0x09, {170, 120, 120, 60}},
    {6, 1, 0, 0x0B, 0x0B, {140, 120, 190, 120}},
    {6, 1, 1, 0x41, 0x41, {150, 90, 180, 70}},
    {6, 1, 1, 0x43, 0x43, {130, 90, 180, 70}},
    {6, 1, 1, 0x0F, 0x0F, {130, 90, 150, 60}},
    {6, 1, 2, 0x44, 0x44, {110, 80, 150, 0}},
    /* Air Force */
    {7, 0, 0, 0xC4, 0xC5, {150, 90, 160, 70}},
    {7, 0, 0, 0xC7, 0xC8, {150, 90, 160, 70}},
    {7, 0, 2, 0xCF, 0xCF, {150, 0, 100, 0}},
    {7, 1, 0, 0x08, 0x0A, {170, 100, 160, 80}},
    {7, 1, 0, 0x83, 0x84, {130, 80, 170, 60}},
    {7, 1, 2, 0xCF, 0xCF, {150, 0, 100, 0}},
    /* Military Train: o túnel */
    {8, 1, 1, 0x85, 0x85, {160, 120, 220, 180}},
    {8, 1, 1, 0x8A, 0x8A, {150, 80, 160, 100}},
    {8, 1, 1, 0xC4, 0xC4, {150, 110, 220, 180}},
    /* Space Port */
    {10, 0, 0, 0x0E, 0x0E, {150, 110, 180, 110}},
    {10, 0, 0, 0x43, 0x43, {160, 110, 180, 80}},
    {10, 0, 0, 0x47, 0x47, {170, 120, 170, 60}},
    {10, 0, 0, 0x4F, 0x4F, {160, 120, 180, 80}},
    {10, 0, 1, 0x08, 0x08, {140, 110, 170, 60}},
    {10, 0, 1, 0x8C, 0x8C, {140, 90, 170, 60}},
    /* Final Weapon */
    {11, 0, 0, 0x4C, 0x4C, {170, 90, 180, 110}},
    {11, 0, 0, 0x4D, 0x4E, {130, 70, 130, 100}},
    {11, 1, 0, 0x01, 0x02, {160, 130, 190, 140}},
    {11, 1, 0, 0x4D, 0x4E, {130, 70, 130, 100}},
    {11, 1, 0, 0x83, 0x83, {130, 110, 180, 60}},
    {12, 0, 1, 0x05, 0x05, {130, 80, 120, 100}},
    {12, 0, 0, 0x06, 0x06, {130, 110, 120, 100}},
    {12, 0, 0, 0xC7, 0xC7, {160, 80, 200, 110}},
    {12, 0, 0, 0xCC, 0xCE, {150, 110, 160, 50}},
    {12, 1, 1, 0x48, 0x48, {160, 130, 170, 110}},
};

/* Medido andando pelas fases. */
static const uint8_t k_near[13][2] = {{2, 2}, {2, 2}, {0, 6}, {2, 2}, {0, 2}, {0, 2}, {0, 0},
                                      {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {2, 2}};

const XpsGlowGame g_mmx4_lights = {
    .engine = X4_ENGINE,
    .playing = 6,
    .player = X4_PLAYER,
    .ride = {X4_RIDE},
    .pools = k_pools,
    .pool_count = sizeof(k_pools) / sizeof(k_pools[0]),
    .scenery = k_scenery,
    .scenery_count = sizeof(k_scenery) / sizeof(k_scenery[0]),
    .clut = 0x7900,
    .near_layers = k_near,
    .stages = 13,
};

const PsxGlowGame g_mmx4_glow = {"mmx4", xps_glow_info};
