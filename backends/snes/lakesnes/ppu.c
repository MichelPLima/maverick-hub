/*
 * Fork do ppu.c do LakeSnes (MIT, aviso em LICENSE-LakeSnes.txt nesta
 * pasta), tirado do commit f07a9e0 do submódulo ext/LakeSnes do snesrecomp.
 *
 * Mudança: com ppu_wide_set_extra(E) > 0, cada linha também é desenhada de
 * x = -E a 256 + E - 1 numa imagem à parte (ppu_wide_image), para o
 * widescreen. A imagem de 256 pixels (pixelBuffer), o estado da PPU e os
 * save states continuam iguais aos do original. Nas bordas novas:
 *   - os planos de fundo seguem a rolagem (x + scroll);
 *   - os sprites usam o X de 9 bits: 256..256+E-1 é a borda direita e
 *     512-E..511 (x negativo) a esquerda, sem os limites de 32 sprites e 34
 *     tiles por linha (o centro continua com os limites do original);
 *   - as janelas valem como na coluna 0 ou 255 mais próxima.
 *   - com ppu_wide_set_fill(true), as colunas da margem em que um plano de
 *     fundo não tem tile (o mapa acabou: sala de chefe) são desenhadas, nesse
 *     plano, com o espelho do cenário ao lado (sprites ficam onde estão).
 *   - com ppu_wide_set_map_edges, o que fica antes do começo (ou depois do
 *     fim) do mapa de um plano é desenhado com o espelho do lado de dentro.
 *   - com ppu_wide_set_margin_hide, os planos marcados não são desenhados;
 *   - com ppu_wide_set_window_lines, uma janela cortada pelo jogo em 0-255
 *     segue até onde acabaria.
 * Com E = 0 (padrão), o comportamento é o do original.
 *
 * Segunda mudança (120 fps): com ppu_interp_set_enabled(true), os
 * registradores de cada linha e o OAM de cada quadro ficam gravados, e
 * ppu_interp_pass redesenha, numa cópia da PPU, um quadro entre o anterior
 * e o último, com a rolagem dos planos e a posição dos sprites interpoladas.
 * O jogo pode dizer quanto cada entrada do OAM andou (ppu_interp_set_motion);
 * sem isso, o par de cada sprite é procurado no quadro anterior.
 * O que andou um número ímpar de pixels para em meio pixel: ppu_interp_begin
 * diz se há algo assim, e ppu_interp_pass desenha o quadro com essas posições
 * arredondadas para baixo ou para cima. Intercaladas, as passadas são a imagem
 * com o dobro da resolução; ppu_interp_phase diz que pixel está na metade.
 *
 * Terceira mudança (brilho, aprimoramentos visuais): com
 * ppu_glow_set_enabled(true), os pixels da tela principal que vêm de sprites
 * marcados em ppu_glow_set_sprites ficam marcados num mapa à parte
 * (ppu_glow_map: a entrada do OAM + 1), do tamanho da imagem larga. A imagem
 * não muda.
 *
 * Quarta mudança (camadas, para a luz no cenário): com
 * ppu_layers_set_enabled(true), cada pixel da tela principal guarda de onde
 * veio num mapa à parte (ppu_layer_map, mesmo formato do do brilho): 0 fundo
 * (backdrop), 1 a 4 os planos BG1 a BG4 (| 0x40 com o bit de prioridade do
 * tile), 0x80 | entrada do OAM para sprites.
 * Junto, ppu_color_map guarda o índice da CGRAM de cada pixel (a cor da
 * paleta que ele usou, antes da matemática de cor).
 * A imagem não muda; os buffers ficam fora da struct (save state igual).
 *
 * Quinta mudança (sprites sem limite): com ppu_sprite_limit_set(false), cada
 * linha desenha todos os sprites que a tocam, e não só os 32 primeiros e 34
 * tiles. As flags de excesso ($213E: rangeOver e timeOver) continuam
 * calculadas como no original, para o jogo ler o mesmo valor.
 *
 * Sexta mudança (velocidade): os registradores não mudam no meio de uma linha,
 * então cada plano de fundo é decodificado uma vez por linha, de tile em tile,
 * e as telas principal e secundária são montadas por plano (ppu_fastSpan). O
 * original faz tudo isso por pixel, e de novo a cada prioridade. A imagem e os
 * mapas saem iguais: tests/snes/test_ppu.c compara os dois caminhos. O original
 * continua valendo para os modos 2, 4, 5, 6 e 7, a cor direta e a alta
 * resolução, e para tudo com ppu_fast_set(false).
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "ppu.h"
#include "snes.h"
#include "statehandler.h"
#include "ppu_wide.h"

// widescreen: pixels a mais de cada lado (0 = desligado) e a imagem larga
static int wideExtra = 0;
static int wideLineExtra = 0; // o valor usado na linha em andamento
static int wideFrameScroll[4]; // rolagem horizontal de cada BG na linha 1 do quadro
static uint32_t wideImage[239 * PPU_WIDE_MAX_WIDTH];
static int wideHeight = 224;
// sprites da linha na faixa larga (índice x + wideLineExtra)
static uint8_t wideObjPixel[PPU_WIDE_MAX_WIDTH];
static uint8_t wideObjPriority[PPU_WIDE_MAX_WIDTH];
// sprites marcados em ppu_wide_set_keep: a tarja das margens não os cobre
static uint8_t wideKeepSprites[16];
static uint8_t wideObjKeep[PPU_WIDE_MAX_WIDTH];
static uint8_t wideKeep[239 * PPU_WIDE_MAX_WIDTH]; // pixel da imagem larga é de um sprite marcado
// preenchimento do vazio: margens além destas colunas (da tela) repetem em espelho o cenário vizinho
#define WIDE_FILL_PERIOD 16
static bool wideFillOn = false; // algum lado
static bool wideFillOnLeft = false, wideFillOnRight = false;
static int wideFillLimitLeft = 0, wideFillLimitRight = 256; // ppu_wide_set_fill_limits
static int wideFillLeft[4]; // por plano de fundo: x < left lê o espelho de left..left+15
static int wideFillRight[4]; // x >= right lê o espelho de right-16..right-1
static int wideFillLeftPeriod[4]; // faixa do espelho da esquerda (WIDE_FILL_PERIOD ou a beira do mapa inteira)
static int wideFillRightPeriod[4];
// beiras do mapa (ppu_wide_set_map_edges): câmera do jogo de cada plano, para achar o x do mapa
#define WIDE_EDGE_PERIOD 4096
#define WIDE_EDGE_SHAKE 16 // até onde um tremor de tela leva a beira do mapa para dentro do 4:3
static bool wideEdgeOn[4];
static int wideEdgeCam[4];
static int wideEdgeStart[4];
static int wideEdgeEnd[4]; // < 0: sem fim
static int wideEdgeSplitY[4] = {-1, -1, -1, -1}; // ppu_wide_set_map_edge_split
static int wideEdgeSplitStart[4], wideEdgeSplitEnd[4];
static int wideEdgeSplitLine[4]; // primeira linha da tela com as beiras de baixo (0: nenhuma)
static int wideEdgeSkipLeft[4], wideEdgeSkipRight[4]; // ppu_wide_set_map_edge_skip
static int wideEdgePeriod[4]; // ppu_wide_set_map_edge_period
static uint8_t wideMarginHide = 0; // ppu_wide_set_margin_hide: bit por plano
static int wideRangeFrom[4], wideRangeTo[4]; // ppu_wide_set_margin_range
static const PpuWideWindow* wideWindowLines[2]; // ppu_wide_set_window_lines
static int wideWindowCount[2];
static const PpuWideWindow* wideWindowLine[2]; // as da linha em andamento (NULL: nenhuma)
static uint8_t wideSparse = 0; // planos fora da margem nesta linha (ppu_wideFindSparse)
static int wideFillLeftSkip[4], wideFillRightSkip[4]; // o salto do quadro (só nas beiras do mapa)
// de onde ppu_getPixel tira os sprites: buffers do original ou os largos
static const uint8_t* curObjPixel;
static const uint8_t* curObjPriority;
static int curObjOffset;
// brilho (aprimoramentos visuais): sprites marcados em ppu_glow_set_sprites
// ficam marcados por pixel em glowMap, no mesmo formato da imagem larga
static bool glowOn = false;
static uint8_t glowSprites[16];
static uint8_t glowObjLine[256]; // entrada do OAM + 1 do sprite marcado em cada x da linha (256 do original)
static uint8_t wideObjGlow[PPU_WIDE_MAX_WIDTH]; // o mesmo na faixa larga (x + wideLineExtra)
static uint8_t glowMap[239 * PPU_WIDE_MAX_WIDTH];
static const uint8_t* curObjGlow;
// camadas (luz no cenário): de onde veio cada pixel, no formato da imagem larga
static bool layersOn = false;
static uint8_t objEntryLine[256]; // entrada do OAM do sprite em cada x da linha (256 do original)
static uint8_t wideObjEntry[PPU_WIDE_MAX_WIDTH]; // o mesmo na faixa larga (x + wideLineExtra)
static uint8_t layerMap[239 * PPU_WIDE_MAX_WIDTH];
static uint8_t colorMap[239 * PPU_WIDE_MAX_WIDTH]; // índice da CGRAM de cada pixel
static uint8_t mainCgram; // índice da CGRAM do último pixel da tela principal
static uint8_t mainPrio; // prioridade do último pixel (bit do tile nos planos de fundo)
static const uint8_t* curObjEntry;
// sprites sem limite: false desenha todos os sprites da linha
static bool spriteLimitOn = true;

void ppu_wide_set_extra(int extra) {
  if(extra < 0) extra = 0;
  if(extra > PPU_WIDE_MAX_EXTRA) extra = PPU_WIDE_MAX_EXTRA;
  wideExtra = extra;
}

void ppu_wide_set_fill(bool on) {
  ppu_wide_set_fill_sides(on, on);
}

void ppu_wide_set_fill_sides(bool left, bool right) {
  wideFillOnLeft = left;
  wideFillOnRight = right;
  wideFillOn = left || right;
  wideFillLimitLeft = 0;
  wideFillLimitRight = 256;
}

void ppu_wide_set_fill_limits(int left, int right) {
  wideFillLimitLeft = left > 0 ? 0 : left;
  wideFillLimitRight = right < 256 ? 256 : right;
}

void ppu_wide_set_map_edges(int layer, bool on, int cam, int start, int end) {
  if(layer < 0 || layer >= 4) return;
  wideEdgeOn[layer] = on;
  wideEdgeCam[layer] = cam;
  wideEdgeStart[layer] = start;
  wideEdgeEnd[layer] = end;
}

void ppu_wide_set_map_edge_split(int layer, int y, int start, int end) {
  if(layer < 0 || layer >= 4) return;
  wideEdgeSplitY[layer] = y;
  wideEdgeSplitStart[layer] = start;
  wideEdgeSplitEnd[layer] = end;
}

void ppu_wide_set_map_edge_skip(int layer, int left, int right) {
  if(layer < 0 || layer >= 4) return;
  wideEdgeSkipLeft[layer] = left < 0 ? 0 : left;
  wideEdgeSkipRight[layer] = right < 0 ? 0 : right;
}

void ppu_wide_set_map_edge_period(int layer, int px) {
  if(layer < 0 || layer > 3) return;
  wideEdgePeriod[layer] = px < 0 ? 0 : px;
}

void ppu_wide_set_window_lines(int window, const PpuWideWindow* lines, int count) {
  if(window < 0 || window > 1) return;
  wideWindowLines[window] = lines;
  wideWindowCount[window] = lines ? count : 0;
}

void ppu_wide_set_margin_hide(uint8_t layers) {
  wideMarginHide = layers;
}

void ppu_wide_set_margin_range(int layer, int x0, int x1) {
  if(layer < 0 || layer >= 4) return;
  wideRangeFrom[layer] = x0;
  wideRangeTo[layer] = x1;
}

void ppu_wide_fill_edges(int layer, int* left, int* right) {
  *left = layer >= 0 && layer < 4 ? wideFillLeft[layer] : -PPU_WIDE_MAX_EXTRA - 1;
  *right = layer >= 0 && layer < 4 ? wideFillRight[layer] : 256 + PPU_WIDE_MAX_EXTRA;
}

int ppu_wide_get_extra(void) {
  return wideExtra;
}

int ppu_wide_frame_scroll(int layer) {
  return layer >= 0 && layer < 4 ? wideFrameScroll[layer] : 0;
}

void ppu_wide_set_keep(const uint8_t mask[16]) {
  if(mask) memcpy(wideKeepSprites, mask, 16);
  else memset(wideKeepSprites, 0, 16);
}

void ppu_wide_apply_mask(uint32_t* image, int stride, int left, int right) {
  int w = 256 + 2 * wideLineExtra;
  if(left > w) left = w;
  if(right > w) right = w;
  for(int y = 0; y < wideHeight; y++) {
    uint32_t* row = image + (size_t) y * stride;
    const uint8_t* keep = wideKeep + (size_t) y * PPU_WIDE_MAX_WIDTH;
    for(int x = 0; x < left; x++) if(!keep[x]) row[x] = 0xff000000u;
    for(int x = w - right; x < w; x++) if(!keep[x]) row[x] = 0xff000000u;
  }
}

void ppu_glow_set_enabled(bool on) {
  if(on && !glowOn) memset(glowMap, 0, sizeof(glowMap));
  glowOn = on;
}

void ppu_glow_set_sprites(const uint8_t mask[16]) {
  if(mask) memcpy(glowSprites, mask, 16);
  else memset(glowSprites, 0, 16);
}

const uint8_t* ppu_glow_map(int* width, int* height) {
  *width = 256 + 2 * wideLineExtra;
  *height = wideHeight;
  return glowOn ? glowMap : NULL;
}

void ppu_sprite_limit_set(bool on) {
  spriteLimitOn = on;
}

void ppu_layers_set_enabled(bool on) {
  if(on && !layersOn) {
    memset(layerMap, 0, sizeof(layerMap));
    memset(colorMap, 0, sizeof(colorMap));
  }
  layersOn = on;
}

const uint8_t* ppu_color_map(int* width, int* height) {
  *width = 256 + 2 * wideLineExtra;
  *height = wideHeight;
  return layersOn ? colorMap : NULL;
}

const uint8_t* ppu_layer_map(int* width, int* height) {
  *width = 256 + 2 * wideLineExtra;
  *height = wideHeight;
  return layersOn ? layerMap : NULL;
}

const uint32_t* ppu_wide_image(int* width, int* height) {
  *width = 256 + 2 * wideLineExtra;
  *height = wideHeight;
  return wideImage;
}

static void ppu_evaluateSpritesWide(Ppu* ppu, int line);
static void ppu_renderLine(Ppu* ppu, int line);

// 120 fps: registradores de cada linha (de objPriority até pixelBuffer) e o
// OAM de cada quadro, dos dois últimos quadros
#define INTERP_REG_BEGIN offsetof(Ppu, objPriority)
#define INTERP_REG_SIZE (offsetof(Ppu, pixelBuffer) - offsetof(Ppu, objPriority))
static bool interpOn = false;
static bool interpRendering = false;
static uint8_t* interpLines[2]; // [quadro] 240 linhas de INTERP_REG_SIZE
static int interpCount[2];
static uint16_t interpOam[2][0x100];
static uint8_t interpHighOam[2][0x20];
static int interpCur = 0;
static Ppu* interpPpu; // cópia onde o quadro intermediário é desenhado
// O quadro intermediário que ppu_interp_begin preparou: quanto cada sprite e
// cada plano (por linha) voltam, em meios pixels, e a tabela de cada linha com
// quem fica em meio pixel, pelo código do mapa das camadas.
static int interpBackX[128], interpBackY[128];
static int8_t interpBackBg[240][4][2];
static uint8_t interpPhase[240][256];
static uint8_t interpRow[240]; // direções com alguma coisa em meio pixel na linha
// Movimento de cada entrada dado pelo jogo: o pendente (do quadro que vai ser
// desenhado) e o de cada quadro gravado, copiado junto com o OAM.
static int16_t interpMotionNext[128][2];
static uint8_t interpMotionNextValid[16];
static int16_t interpMotion[2][128][2];
static uint8_t interpMotionValid[2][16];

void ppu_interp_set_motion(const int16_t motion[128][2], const uint8_t valid[16]) {
  if(!motion || !valid) {
    memset(interpMotionNextValid, 0, sizeof(interpMotionNextValid));
    return;
  }
  memcpy(interpMotionNext, motion, sizeof(interpMotionNext));
  memcpy(interpMotionNextValid, valid, sizeof(interpMotionNextValid));
}

void ppu_interp_set_enabled(bool on) {
  if(on && !interpLines[0]) {
    interpLines[0] = malloc(240 * INTERP_REG_SIZE);
    interpLines[1] = malloc(240 * INTERP_REG_SIZE);
    interpPpu = malloc(sizeof(Ppu));
    if(!interpLines[0] || !interpLines[1] || !interpPpu) return;
  }
  if(on && !interpOn) interpCount[0] = interpCount[1] = 0;
  interpOn = on;
}

// array for layer definitions per mode:
//   0-7: mode 0-7; 8: mode 1 + l3prio; 9: mode 7 + extbg

//   0-3; layers 1-4; 4: sprites; 5: nonexistent
static const int layersPerMode[10][12] = {
  {4, 0, 1, 4, 0, 1, 4, 2, 3, 4, 2, 3},
  {4, 0, 1, 4, 0, 1, 4, 2, 4, 2, 5, 5},
  {4, 0, 4, 1, 4, 0, 4, 1, 5, 5, 5, 5},
  {4, 0, 4, 1, 4, 0, 4, 1, 5, 5, 5, 5},
  {4, 0, 4, 1, 4, 0, 4, 1, 5, 5, 5, 5},
  {4, 0, 4, 1, 4, 0, 4, 1, 5, 5, 5, 5},
  {4, 0, 4, 4, 0, 4, 5, 5, 5, 5, 5, 5},
  {4, 4, 4, 0, 4, 5, 5, 5, 5, 5, 5, 5},
  {2, 4, 0, 1, 4, 0, 1, 4, 4, 2, 5, 5},
  {4, 4, 1, 4, 0, 4, 1, 5, 5, 5, 5, 5}
};

static const int prioritysPerMode[10][12] = {
  {3, 1, 1, 2, 0, 0, 1, 1, 1, 0, 0, 0},
  {3, 1, 1, 2, 0, 0, 1, 1, 0, 0, 5, 5},
  {3, 1, 2, 1, 1, 0, 0, 0, 5, 5, 5, 5},
  {3, 1, 2, 1, 1, 0, 0, 0, 5, 5, 5, 5},
  {3, 1, 2, 1, 1, 0, 0, 0, 5, 5, 5, 5},
  {3, 1, 2, 1, 1, 0, 0, 0, 5, 5, 5, 5},
  {3, 1, 2, 1, 0, 0, 5, 5, 5, 5, 5, 5},
  {3, 2, 1, 0, 0, 5, 5, 5, 5, 5, 5, 5},
  {1, 3, 1, 1, 2, 0, 0, 1, 0, 0, 5, 5},
  {3, 2, 1, 1, 0, 0, 0, 5, 5, 5, 5, 5}
};

static const int layerCountPerMode[10] = {
  12, 10, 8, 8, 8, 8, 6, 5, 10, 7
};

static const int bitDepthsPerMode[10][4] = {
  {2, 2, 2, 2},
  {4, 4, 2, 5},
  {4, 4, 5, 5},
  {8, 4, 5, 5},
  {8, 2, 5, 5},
  {4, 2, 5, 5},
  {4, 5, 5, 5},
  {8, 5, 5, 5},
  {4, 4, 2, 5},
  {8, 7, 5, 5}
};

static const int spriteSizes[8][2] = {
  {8, 16}, {8, 32}, {8, 64}, {16, 32},
  {16, 64}, {32, 64}, {16, 32}, {16, 32}
};

static void ppu_handlePixel(Ppu* ppu, int x, int y);
static int ppu_getPixel(Ppu* ppu, int x, int y, bool sub, int* r, int* g, int* b);
static uint16_t ppu_getOffsetValue(Ppu* ppu, int col, int row);
static int ppu_getPixelForBgLayer(Ppu* ppu, int x, int y, int layer, bool priority);
static void ppu_handleOPT(Ppu* ppu, int layer, int* lx, int* ly);
static void ppu_calculateMode7Starts(Ppu* ppu, int y);
static int ppu_getPixelForMode7(Ppu* ppu, int x, int layer, bool priority);
static bool ppu_getWindowState(Ppu* ppu, int layer, int x);
static void ppu_evaluateSprites(Ppu* ppu, int line);
static uint16_t ppu_getVramRemap(Ppu* ppu);
static void ppu_drawSpan(Ppu* ppu, int x0, int x1, int line);
static void ppu_fastInit(void);

Ppu* ppu_init(Snes* snes) {
  ppu_fastInit();
  Ppu* ppu = malloc(sizeof(Ppu));
  ppu->snes = snes;
  ppu_setPixelOutputFormat(ppu, ppu_pixelOutputFormatBGRX);
  return ppu;
}

void ppu_free(Ppu* ppu) {
  free(ppu);
}

void ppu_reset(Ppu* ppu) {
  memset(ppu->vram, 0, sizeof(ppu->vram));
  ppu->vramPointer = 0;
  ppu->vramIncrementOnHigh = false;
  ppu->vramIncrement = 1;
  ppu->vramRemapMode = 0;
  ppu->vramReadBuffer = 0;
  memset(ppu->cgram, 0, sizeof(ppu->cgram));
  ppu->cgramPointer = 0;
  ppu->cgramSecondWrite = false;
  ppu->cgramBuffer = 0;
  memset(ppu->oam, 0, sizeof(ppu->oam));
  memset(ppu->highOam, 0, sizeof(ppu->highOam));
  ppu->oamAdr = 0;
  ppu->oamAdrWritten = 0;
  ppu->oamInHigh = false;
  ppu->oamInHighWritten = false;
  ppu->oamSecondWrite = false;
  ppu->oamBuffer = 0;
  ppu->objPriority = false;
  ppu->objTileAdr1 = 0;
  ppu->objTileAdr2 = 0;
  ppu->objSize = 0;
  memset(ppu->objPixelBuffer, 0, sizeof(ppu->objPixelBuffer));
  memset(ppu->objPriorityBuffer, 0, sizeof(ppu->objPriorityBuffer));
  ppu->timeOver = false;
  ppu->rangeOver = false;
  ppu->objInterlace = false;
  for(int i = 0; i < 4; i++) {
    ppu->bgLayer[i].hScroll = 0;
    ppu->bgLayer[i].vScroll = 0;
    ppu->bgLayer[i].tilemapWider = false;
    ppu->bgLayer[i].tilemapHigher = false;
    ppu->bgLayer[i].tilemapAdr = 0;
    ppu->bgLayer[i].tileAdr = 0;
    ppu->bgLayer[i].bigTiles = false;
    ppu->bgLayer[i].mosaicEnabled = false;
  }
  ppu->scrollPrev = 0;
  ppu->scrollPrev2 = 0;
  ppu->mosaicSize = 1;
  ppu->mosaicStartLine = 1;
  for(int i = 0; i < 5; i++) {
    ppu->layer[i].mainScreenEnabled = false;
    ppu->layer[i].subScreenEnabled = false;
    ppu->layer[i].mainScreenWindowed = false;
    ppu->layer[i].subScreenWindowed = false;
  }
  memset(ppu->m7matrix, 0, sizeof(ppu->m7matrix));
  ppu->m7prev = 0;
  ppu->m7largeField = false;
  ppu->m7charFill = false;
  ppu->m7xFlip = false;
  ppu->m7yFlip = false;
  ppu->m7extBg = false;
  ppu->m7startX = 0;
  ppu->m7startY = 0;
  for(int i = 0; i < 6; i++) {
    ppu->windowLayer[i].window1enabled = false;
    ppu->windowLayer[i].window2enabled = false;
    ppu->windowLayer[i].window1inversed = false;
    ppu->windowLayer[i].window2inversed = false;
    ppu->windowLayer[i].maskLogic = 0;
  }
  ppu->window1left = 0;
  ppu->window1right = 0;
  ppu->window2left = 0;
  ppu->window2right = 0;
  ppu->clipMode = 0;
  ppu->preventMathMode = 0;
  ppu->addSubscreen = false;
  ppu->subtractColor = false;
  ppu->halfColor = false;
  memset(ppu->mathEnabled, 0, sizeof(ppu->mathEnabled));
  ppu->fixedColorR = 0;
  ppu->fixedColorG = 0;
  ppu->fixedColorB = 0;
  ppu->forcedBlank = true;
  ppu->brightness = 0;
  ppu->mode = 0;
  ppu->bg3priority = false;
  ppu->evenFrame = false;
  ppu->pseudoHires = false;
  ppu->overscan = false;
  ppu->frameOverscan = false;
  ppu->interlace = false;
  ppu->frameInterlace = false;
  ppu->directColor = false;
  ppu->hCount = 0;
  ppu->vCount = 0;
  ppu->hCountSecond = false;
  ppu->vCountSecond = false;
  ppu->countersLatched = false;
  ppu->ppu1openBus = 0;
  ppu->ppu2openBus = 0;
  memset(ppu->pixelBuffer, 0, sizeof(ppu->pixelBuffer));
}

void ppu_handleState(Ppu* ppu, StateHandler* sh) {
  sh_handleBools(sh,
    &ppu->vramIncrementOnHigh, &ppu->cgramSecondWrite, &ppu->oamInHigh, &ppu->oamInHighWritten, &ppu->oamSecondWrite,
    &ppu->objPriority, &ppu->timeOver, &ppu->rangeOver, &ppu->objInterlace, &ppu->m7largeField, &ppu->m7charFill,
    &ppu->m7xFlip, &ppu->m7yFlip, &ppu->m7extBg, &ppu->addSubscreen, &ppu->subtractColor, &ppu->halfColor,
    &ppu->mathEnabled[0], &ppu->mathEnabled[1], &ppu->mathEnabled[2], &ppu->mathEnabled[3], &ppu->mathEnabled[4],
    &ppu->mathEnabled[5], &ppu->forcedBlank, &ppu->bg3priority, &ppu->evenFrame, &ppu->pseudoHires, &ppu->overscan,
    &ppu->frameOverscan, &ppu->interlace, &ppu->frameInterlace, &ppu->directColor, &ppu->hCountSecond, &ppu->vCountSecond,
    &ppu->countersLatched, NULL
  );
  sh_handleBytes(sh,
    &ppu->vramRemapMode, &ppu->cgramPointer, &ppu->cgramBuffer, &ppu->oamAdr, &ppu->oamAdrWritten, &ppu->oamBuffer,
    &ppu->objSize, &ppu->scrollPrev, &ppu->scrollPrev2, &ppu->mosaicSize, &ppu->mosaicStartLine, &ppu->m7prev,
    &ppu->window1left, &ppu->window1right, &ppu->window2left, &ppu->window2right, &ppu->clipMode, &ppu->preventMathMode,
    &ppu->fixedColorR, &ppu->fixedColorG, &ppu->fixedColorB, &ppu->brightness, &ppu->mode,
    &ppu->ppu1openBus, &ppu->ppu2openBus, NULL
  );
  sh_handleWords(sh,
    &ppu->vramPointer, &ppu->vramIncrement, &ppu->vramReadBuffer, &ppu->objTileAdr1, &ppu->objTileAdr2,
    &ppu->hCount, &ppu->vCount, NULL
  );
  sh_handleWordsS(sh,
    &ppu->m7matrix[0], &ppu->m7matrix[1], &ppu->m7matrix[2], &ppu->m7matrix[3], &ppu->m7matrix[4], &ppu->m7matrix[5],
    &ppu->m7matrix[6], &ppu->m7matrix[7], NULL
  );
  sh_handleIntsS(sh, &ppu->m7startX, &ppu->m7startY, NULL);
  for(int i = 0; i < 4; i++) {
    sh_handleBools(sh,
      &ppu->bgLayer[i].tilemapWider, &ppu->bgLayer[i].tilemapHigher, &ppu->bgLayer[i].bigTiles,
      &ppu->bgLayer[i].mosaicEnabled, NULL
    );
    sh_handleWords(sh,
      &ppu->bgLayer[i].hScroll, &ppu->bgLayer[i].vScroll, &ppu->bgLayer[i].tilemapAdr, &ppu->bgLayer[i].tileAdr, NULL
    );
  }
  for(int i = 0; i < 5; i++) {
    sh_handleBools(sh,
      &ppu->layer[i].mainScreenEnabled, &ppu->layer[i].subScreenEnabled, &ppu->layer[i].mainScreenWindowed,
      &ppu->layer[i].subScreenWindowed, NULL
    );
  }
  for(int i = 0; i < 6; i++) {
    sh_handleBools(sh,
      &ppu->windowLayer[i].window1enabled, &ppu->windowLayer[i].window1inversed, &ppu->windowLayer[i].window2enabled,
      &ppu->windowLayer[i].window2inversed, NULL
    );
    sh_handleBytes(sh, &ppu->windowLayer[i].maskLogic, NULL);
  }
  sh_handleWordArray(sh, ppu->vram, 0x8000);
  sh_handleWordArray(sh, ppu->cgram, 0x100);
  sh_handleWordArray(sh, ppu->oam, 0x100);
  sh_handleByteArray(sh, ppu->highOam, 0x20);
  sh_handleByteArray(sh, ppu->objPixelBuffer, 256);
  sh_handleByteArray(sh, ppu->objPriorityBuffer, 256);
}

bool ppu_checkOverscan(Ppu* ppu) {
  // called at (0,225)
  ppu->frameOverscan = ppu->overscan; // set if we have a overscan-frame
  return ppu->frameOverscan;
}

void ppu_handleVblank(Ppu* ppu) {
  // called either right after ppu_checkOverscan at (0,225), or at (0,240)
  if(!ppu->forcedBlank) {
    ppu->oamAdr = ppu->oamAdrWritten;
    ppu->oamInHigh = ppu->oamInHighWritten;
    ppu->oamSecondWrite = false;
  }
  ppu->frameInterlace = ppu->interlace; // set if we have a interlaced frame
}

void ppu_handleFrameStart(Ppu* ppu) {
  // called at (0, 0)
  ppu->mosaicStartLine = 1;
  ppu->rangeOver = false;
  ppu->timeOver = false;
  ppu->evenFrame = !ppu->evenFrame;
  if(interpOn) {
    interpCur ^= 1;
    interpCount[interpCur] = 0;
  }
}

// O tile do plano de fundo na posição (x, y) do mapa (já com a rolagem).
static uint16_t ppu_wideTileAt(Ppu* ppu, int layer, int x, int y) {
  int tileBits = ppu->bgLayer[layer].bigTiles ? 4 : 3;
  int tileHighBit = ppu->bgLayer[layer].bigTiles ? 0x200 : 0x100;
  uint16_t adr = ppu->bgLayer[layer].tilemapAdr + (((y >> tileBits) & 0x1f) << 5 | ((x >> tileBits) & 0x1f));
  if((x & tileHighBit) && ppu->bgLayer[layer].tilemapWider) adr += 0x400;
  if((y & tileHighBit) && ppu->bgLayer[layer].tilemapHigher) adr += ppu->bgLayer[layer].tilemapWider ? 0x800 : 0x400;
  return ppu->vram[adr & 0x7fff];
}

// Planos cujo mapa tem uma tela de largura (o BG3 dos dois Mega Man) dão a volta
// dentro da margem. Água e céu enchem a linha do mapa e devem continuar; texto
// e objetos desenhados nele (a seta das falas, a espada em linhas do X2)
// deixam tiles vazios na linha, e a cópia deles não pode aparecer.
static void ppu_wideFindSparse(Ppu* ppu, int line) {
  wideSparse = 0;
  if(ppu->mode == 7) return;
  for(int layer = 0; layer < 4; layer++) {
    if(ppu->bgLayer[layer].tilemapWider || ppu->bgLayer[layer].bigTiles) continue;
    int y = (line + ppu->bgLayer[layer].vScroll) & 0x3ff;
    for(int x = 0; x < 256; x += 8) {
      if(ppu_wideTileAt(ppu, layer, x, y) == 0) {
        wideSparse |= (uint8_t) (1 << layer);
        break;
      }
    }
  }
}

// A coluna x da tela está vazia nesse plano de fundo (tile 0 em todas as
// linhas visíveis)?
static bool ppu_wideColumnVoid(Ppu* ppu, int layer, int x) {
  int lx = (x + ppu->bgLayer[layer].hScroll) & 0x3ff;
  int step = ppu->bgLayer[layer].bigTiles ? 16 : 8;
  int top = ppu->bgLayer[layer].vScroll;
  for(int y = 0; y < 224 + step; y += step) {
    if(ppu_wideTileAt(ppu, layer, lx, (top + (y < 224 ? y : 223)) & 0x3ff) != 0) return false;
  }
  return true;
}

// No começo do quadro: onde começa o vazio de cada plano de fundo, de cada
// lado da margem. Cada plano é espelhado por conta própria: numa sala de
// chefe o mapa da frente acaba e o fundo pode continuar (fase do Launch
// Octopus). Repete na linha em que as beiras de um plano mudam.
static void ppu_wideFindFill(Ppu* ppu, int line) {
  int e = wideLineExtra;
  for(int layer = 0; layer < 4; layer++) {
    wideFillLeft[layer] = -PPU_WIDE_MAX_EXTRA - 1;
    wideFillRight[layer] = 256 + PPU_WIDE_MAX_EXTRA;
    wideFillLeftPeriod[layer] = WIDE_FILL_PERIOD;
    wideFillRightPeriod[layer] = WIDE_FILL_PERIOD;
    wideFillLeftSkip[layer] = 0;
    wideFillRightSkip[layer] = 0;
  }
  if(e <= 0 || ppu->forcedBlank || ppu->mode >= 5) return;
  // Beiras do mapa: x do mapa = x da tela + rolagem. A rolagem tem 10 bits;
  // os de cima vêm da câmera do jogo (o valor mais perto dela). Fora das
  // beiras o plano lê o lado de dentro em espelho, inteiro (sem faixas). Os
  // planos de trás não passam das beiras do primeiro plano ligado aqui (BG1
  // no X1): a imagem acaba numa linha só, mesmo com a rolagem em paralaxe.
  bool haveFront = false;
  int frontLeft = 0, frontRight = 0;
  for(int layer = 0; layer < 4; layer++) {
    if(!wideEdgeOn[layer]) continue;
    int hs = ppu->bgLayer[layer].hScroll & 0x3ff, hint = wideEdgeCam[layer];
    int cam = (hint & ~0x3ff) | hs;
    if(cam - hint > 512) cam -= 1024;
    else if(hint - cam > 512) cam += 1024;
    bool low = wideEdgeSplitLine[layer] > 0 && line >= wideEdgeSplitLine[layer];
    int start = low ? wideEdgeSplitStart[layer] : wideEdgeStart[layer];
    int end = low ? wideEdgeSplitEnd[layer] : wideEdgeEnd[layer];
    int left = start - cam;
    int right = end < 0 ? 256 + PPU_WIDE_MAX_EXTRA : end - cam;
    if(!haveFront) {
      haveFront = true;
      frontLeft = left;
      frontRight = right;
    } else {
      if(left < frontLeft) left = frontLeft;
      if(right > frontRight) right = frontRight;
    }
    // Um tremor de tela põe a beira uns pixels para dentro do 4:3; a margem
    // continua em espelho (o 4:3 nunca muda).
    if(left > -e && left < WIDE_EDGE_SHAKE) {
      wideFillLeft[layer] = left;
      wideFillLeftPeriod[layer] = wideEdgePeriod[layer] ? wideEdgePeriod[layer] : WIDE_EDGE_PERIOD;
      wideFillLeftSkip[layer] = wideEdgeSkipLeft[layer];
    }
    if(right > 256 - WIDE_EDGE_SHAKE && right < 256 + e) {
      wideFillRight[layer] = right;
      wideFillRightPeriod[layer] = wideEdgePeriod[layer] ? wideEdgePeriod[layer] : WIDE_EDGE_PERIOD;
      wideFillRightSkip[layer] = wideEdgeSkipRight[layer];
    }
  }
  if(!wideFillOn) return;
  int actMode = ppu->mode == 1 && ppu->bg3priority ? 8 : ppu->mode;
  for(int i = 0; i < layerCountPerMode[actMode]; i++) {
    int layer = layersPerMode[actMode][i];
    if(layer >= 4 || !ppu->layer[layer].mainScreenEnabled) continue;
    if(wideFillOnRight && wideFillRight[layer] == 256 + PPU_WIDE_MAX_EXTRA) {
      int from = wideFillLimitRight - 8 < 256 ? 256 : wideFillLimitRight - 8;
      for(int x = 256; x < 256 + e; x += 8) {
        if(x + 7 < from) continue;
        if(ppu_wideColumnVoid(ppu, layer, x) && ppu_wideColumnVoid(ppu, layer, x + 7)) {
          int r = x;
          while(r > from && ppu_wideColumnVoid(ppu, layer, r - 1)) r--;
          wideFillRight[layer] = r;
          break;
        }
      }
    }
    if(wideFillOnLeft && wideFillLeft[layer] == -PPU_WIDE_MAX_EXTRA - 1) {
      int upto = wideFillLimitLeft + 8 > 0 ? 0 : wideFillLimitLeft + 8;
      for(int x = -8; x >= -e; x -= 8) {
        if(x + 8 > upto) continue;
        if(ppu_wideColumnVoid(ppu, layer, x) && ppu_wideColumnVoid(ppu, layer, x + 7)) {
          int l = x + 8;
          while(l < upto && ppu_wideColumnVoid(ppu, layer, l)) l++;
          wideFillLeft[layer] = l;
          break;
        }
      }
    }
  }
}

// x da tela de onde o plano de fundo é lido (o espelho, no vazio).
static int ppu_wideFillX(int layer, int x) {
  int right = wideFillRight[layer], left = wideFillLeft[layer];
  if(x >= right) {
    int p = wideFillRightPeriod[layer];
    int m = (x - right) % (2 * p);
    return m < p ? right - 1 - wideFillRightSkip[layer] - m : right - 2 * p + m;
  }
  if(x < left) {
    int p = wideFillLeftPeriod[layer];
    int m = (left - 1 - x) % (2 * p);
    return m < p ? left + wideFillLeftSkip[layer] + m : left + 2 * p - 1 - m;
  }
  return x;
}

void ppu_runLine(Ppu* ppu, int line) {
  // called for lines 1-224/239
  if(line == 1) {
    wideLineExtra = wideExtra; // a largura só muda entre quadros
    for(int i = 0; i < 4; i++) wideFrameScroll[i] = ppu->bgLayer[i].hScroll;
  }
  if(interpOn && line >= 1 && line < 240) {
    if(line == 1) {
      memcpy(interpOam[interpCur], ppu->oam, sizeof(ppu->oam));
      memcpy(interpHighOam[interpCur], ppu->highOam, sizeof(ppu->highOam));
      memcpy(interpMotion[interpCur], interpMotionNext, sizeof(interpMotionNext));
      memcpy(interpMotionValid[interpCur], interpMotionNextValid, sizeof(interpMotionNextValid));
      memset(interpMotionNextValid, 0, sizeof(interpMotionNextValid)); // vale um quadro
    }
    memcpy(interpLines[interpCur] + (size_t) line * INTERP_REG_SIZE, (uint8_t*) ppu + INTERP_REG_BEGIN, INTERP_REG_SIZE);
    if(line > interpCount[interpCur]) interpCount[interpCur] = line;
  }
  ppu_renderLine(ppu, line);
}

static bool skipDraw = false;
void ppu_skip_set(bool on) { skipDraw = on; }

static void ppu_renderLine(Ppu* ppu, int line) {
  if(skipDraw) {
    // sem imagem: só o que o jogo pode ler ($213E, sprites demais na linha)
    memset(ppu->objPixelBuffer, 0, sizeof(ppu->objPixelBuffer));
    if(!ppu->forcedBlank) ppu_evaluateSprites(ppu, line - 1);
    return;
  }
  bool edges = line == 1;
  for(int i = 0; i < 4; i++) {
    if(line == 1) {
      int at = (wideEdgeSplitY[i] - ppu->bgLayer[i].vScroll) & 0x3ff;
      wideEdgeSplitLine[i] = wideEdgeOn[i] && wideEdgeSplitY[i] >= 0 && at > 1 && at < 240 ? at : 0;
    }
    edges = edges || line == wideEdgeSplitLine[i];
  }
  // Tela ainda apagada nas primeiras linhas (o jogo passou do VBlank): as
  // beiras são achadas na primeira linha acesa.
  static bool fillPending = false;
  if(edges || (fillPending && !ppu->forcedBlank)) {
    ppu_wideFindFill(ppu, line);
    fillPending = ppu->forcedBlank;
  }
  // evaluate sprites
  memset(ppu->objPixelBuffer, 0, sizeof(ppu->objPixelBuffer));
  if(glowOn) memset(glowObjLine, 0, sizeof(glowObjLine));
  if(!ppu->forcedBlank) ppu_evaluateSprites(ppu, line - 1);
  // actual line
  if(ppu->mode == 7) ppu_calculateMode7Starts(ppu, line);
  curObjPixel = ppu->objPixelBuffer;
  curObjPriority = ppu->objPriorityBuffer;
  curObjGlow = glowObjLine;
  curObjEntry = objEntryLine;
  curObjOffset = 0;
  ppu_drawSpan(ppu, 0, 256, line);
  if(wideLineExtra > 0) {
    // bordas do widescreen: sprites sem limite nas bordas, os do original no centro
    int e = wideLineExtra;
    for(int w = 0; w < 2; w++) wideWindowLine[w] = line - 1 < wideWindowCount[w] ? &wideWindowLines[w][line - 1] : NULL;
    ppu_wideFindSparse(ppu, line);
    memset(wideObjPixel, 0, sizeof(wideObjPixel));
    memset(wideObjPriority, 0, sizeof(wideObjPriority));
    memset(wideObjKeep, 0, sizeof(wideObjKeep));
    if(glowOn) memset(wideObjGlow, 0, sizeof(wideObjGlow));
    if(!ppu->forcedBlank) ppu_evaluateSpritesWide(ppu, line - 1);
    memcpy(wideObjPixel + e, ppu->objPixelBuffer, 256);
    memcpy(wideObjPriority + e, ppu->objPriorityBuffer, 256);
    if(glowOn) memcpy(wideObjGlow + e, glowObjLine, 256);
    if(layersOn) memcpy(wideObjEntry + e, objEntryLine, 256);
    curObjPixel = wideObjPixel;
    curObjPriority = wideObjPriority;
    curObjGlow = wideObjGlow;
    curObjEntry = wideObjEntry;
    curObjOffset = e;
    ppu_drawSpan(ppu, -e, 0, line);
    ppu_drawSpan(ppu, 256, 256 + e, line);
    curObjPixel = ppu->objPixelBuffer;
    curObjPriority = ppu->objPriorityBuffer;
    curObjGlow = glowObjLine;
    curObjEntry = objEntryLine;
    curObjOffset = 0;
  }
  wideHeight = ppu->frameOverscan ? 239 : 224;
}

void ppu_setPixelOutputFormat(Ppu* ppu, int pixelOutputFormat) {
  ppu->pixelOutputFormat = pixelOutputFormat;
}

static void ppu_handlePixel(Ppu* ppu, int x, int y) {
  int r = 0, r2 = 0;
  int g = 0, g2 = 0;
  int b = 0, b2 = 0;
  int mainLayer = 5;
  mainCgram = 0;
  mainPrio = 0;
  if(!ppu->forcedBlank) {
    mainLayer = ppu_getPixel(ppu, x, y, false, &r, &g, &b);
    int mainIndex = mainCgram;
    int mainPriority = mainPrio;
    bool colorWindowState = ppu_getWindowState(ppu, 5, x);
    bool clipped = ppu->clipMode == 3 ||
      (ppu->clipMode == 2 && colorWindowState) ||
      (ppu->clipMode == 1 && !colorWindowState);
    if(clipped) {
      r = 0;
      g = 0;
      b = 0;
    }
    int secondLayer = 5; // backdrop
    bool mathEnabled = mainLayer < 6 && ppu->mathEnabled[mainLayer] && !(
      ppu->preventMathMode == 3 ||
      (ppu->preventMathMode == 2 && colorWindowState) ||
      (ppu->preventMathMode == 1 && !colorWindowState)
    );
    if((mathEnabled && ppu->addSubscreen) || ppu->pseudoHires || ppu->mode == 5 || ppu->mode == 6) {
      secondLayer = ppu_getPixel(ppu, x, y, true, &r2, &g2, &b2);
    }
    mainCgram = (uint8_t) mainIndex;
    mainPrio = (uint8_t) mainPriority;
    // TODO: subscreen pixels can be clipped to black as well
    // TODO: math for subscreen pixels (add/sub sub to main)
    if(mathEnabled) {
      if(ppu->subtractColor) {
        r -= (ppu->addSubscreen && secondLayer != 5) ? r2 : ppu->fixedColorR;
        g -= (ppu->addSubscreen && secondLayer != 5) ? g2 : ppu->fixedColorG;
        b -= (ppu->addSubscreen && secondLayer != 5) ? b2 : ppu->fixedColorB;
      } else {
        r += (ppu->addSubscreen && secondLayer != 5) ? r2 : ppu->fixedColorR;
        g += (ppu->addSubscreen && secondLayer != 5) ? g2 : ppu->fixedColorG;
        b += (ppu->addSubscreen && secondLayer != 5) ? b2 : ppu->fixedColorB;
      }
      // No console, o pixel que a janela forçou a preto não é dividido por dois
      // (o feixe da Ride Armor do X3 saía com metade da luz).
      if(ppu->halfColor && !clipped && (secondLayer != 5 || !ppu->addSubscreen)) {
        r >>= 1;
        g >>= 1;
        b >>= 1;
      }
      if(r > 31) r = 31;
      if(g > 31) g = 31;
      if(b > 31) b = 31;
      if(r < 0) r = 0;
      if(g < 0) g = 0;
      if(b < 0) b = 0;
    }
    if(!(ppu->pseudoHires || ppu->mode == 5 || ppu->mode == 6)) {
      r2 = r; g2 = g; b2 = b;
    }
  }
  if(wideLineExtra > 0 && y >= 1 && y <= 239) {
    // imagem larga: só a tela principal, em bytes R,G,B,A
    int wr = ((r << 3) | (r >> 2)) * ppu->brightness / 15;
    int wg = ((g << 3) | (g >> 2)) * ppu->brightness / 15;
    int wb = ((b << 3) | (b >> 2)) * ppu->brightness / 15;
    wideImage[(y - 1) * PPU_WIDE_MAX_WIDTH + x + wideLineExtra] =
      (uint32_t) wr | ((uint32_t) wg << 8) | ((uint32_t) wb << 16) | 0xff000000u;
    // O BG3 na frente do sprite (a água da fase do Bubble Crab, transparente)
    // conta: a barra de vida aparece tingida, como no 4:3.
    wideKeep[(y - 1) * PPU_WIDE_MAX_WIDTH + x + wideLineExtra] =
      (x < 0 || x >= 256) && (mainLayer == 4 || mainLayer == 6 || mainLayer == 2) && wideObjKeep[x + wideLineExtra];
  }
  if(glowOn && y >= 1 && y <= 239) {
    // brilho: o pixel da tela principal é de um sprite marcado
    glowMap[(y - 1) * PPU_WIDE_MAX_WIDTH + x + wideLineExtra] =
      (mainLayer == 4 || mainLayer == 6) ? curObjGlow[x + curObjOffset] : 0;
  }
  if(layersOn && y >= 1 && y <= 239) {
    // camadas: plano de fundo 1-4, sprite 0x80 | entrada, fundo 0
    layerMap[(y - 1) * PPU_WIDE_MAX_WIDTH + x + wideLineExtra] =
      mainLayer < 4 ? (uint8_t) ((mainLayer + 1) | (mainPrio ? 0x40 : 0)) :
      (mainLayer == 4 || mainLayer == 6) ? (uint8_t) (0x80 | curObjEntry[x + curObjOffset]) : 0;
    colorMap[(y - 1) * PPU_WIDE_MAX_WIDTH + x + wideLineExtra] = mainCgram;
  }
  if(x < 0 || x >= 256) return;
  int row = (y - 1) + (ppu->evenFrame ? 0 : 239);
  ppu->pixelBuffer[row * 2048 + x * 8 + 0 + ppu->pixelOutputFormat] = ((b2 << 3) | (b2 >> 2)) * ppu->brightness / 15;
  ppu->pixelBuffer[row * 2048 + x * 8 + 1 + ppu->pixelOutputFormat] = ((g2 << 3) | (g2 >> 2)) * ppu->brightness / 15;
  ppu->pixelBuffer[row * 2048 + x * 8 + 2 + ppu->pixelOutputFormat] = ((r2 << 3) | (r2 >> 2)) * ppu->brightness / 15;
  ppu->pixelBuffer[row * 2048 + x * 8 + 4 + ppu->pixelOutputFormat] = ((b << 3) | (b >> 2)) * ppu->brightness / 15;
  ppu->pixelBuffer[row * 2048 + x * 8 + 5 + ppu->pixelOutputFormat] = ((g << 3) | (g >> 2)) * ppu->brightness / 15;
  ppu->pixelBuffer[row * 2048 + x * 8 + 6 + ppu->pixelOutputFormat] = ((r << 3) | (r >> 2)) * ppu->brightness / 15;
}

static int ppu_getPixel(Ppu* ppu, int x, int y, bool sub, int* r, int* g, int* b) {
  // figure out which color is on this location on main- or subscreen, sets it in r, g, b
  // returns which layer it is: 0-3 for bg layer, 4 or 6 for sprites (depending on palette), 5 for backdrop
  int actMode = ppu->mode == 1 && ppu->bg3priority ? 8 : ppu->mode;
  actMode = ppu->mode == 7 && ppu->m7extBg ? 9 : actMode;
  int layer = 5;
  int pixel = 0;
  for(int i = 0; i < layerCountPerMode[actMode]; i++) {
    int curLayer = layersPerMode[actMode][i];
    int curPriority = prioritysPerMode[actMode][i];
    bool layerActive = false;
    if(!sub) {
      layerActive = ppu->layer[curLayer].mainScreenEnabled && (
        !ppu->layer[curLayer].mainScreenWindowed || !ppu_getWindowState(ppu, curLayer, x)
      );
    } else {
      layerActive = ppu->layer[curLayer].subScreenEnabled && (
        !ppu->layer[curLayer].subScreenWindowed || !ppu_getWindowState(ppu, curLayer, x)
      );
    }
    if((x < 0 || x >= 256) && curLayer < 4 && (((wideMarginHide | wideSparse) >> curLayer) & 1)) layerActive = false;
    if((x < 0 || x >= 256) && curLayer < 4 && wideRangeTo[curLayer] > wideRangeFrom[curLayer]) {
      int mx = (x + ppu->bgLayer[curLayer].hScroll) & 0x1ff;
      if(mx < wideRangeFrom[curLayer] || mx >= wideRangeTo[curLayer]) layerActive = false;
    }
    if(layerActive) {
      if(curLayer < 4) {
        // bg layer
        bool figure = wideRangeTo[curLayer] > wideRangeFrom[curLayer];
        int lx = (x < 0 || x >= 256) && !figure ? ppu_wideFillX(curLayer, x) : x;
        int ly = y;
        if(ppu->bgLayer[curLayer].mosaicEnabled && ppu->mosaicSize > 1) {
          lx -= ((lx % ppu->mosaicSize) + ppu->mosaicSize) % ppu->mosaicSize;
          ly -= (ly - ppu->mosaicStartLine) % ppu->mosaicSize;
        }
        if(ppu->mode == 7) {
          pixel = ppu_getPixelForMode7(ppu, lx, curLayer, curPriority);
        } else {
          lx += ppu->bgLayer[curLayer].hScroll;
          if(ppu->mode == 5 || ppu->mode == 6) {
            lx *= 2;
            lx += (sub || ppu->bgLayer[curLayer].mosaicEnabled) ? 0 : 1;
            if(ppu->interlace) {
              ly *= 2;
              ly += (ppu->evenFrame || ppu->bgLayer[curLayer].mosaicEnabled) ? 0 : 1;
            }
          }
          ly += ppu->bgLayer[curLayer].vScroll;
          if(ppu->mode == 2 || ppu->mode == 4 || ppu->mode == 6) {
            ppu_handleOPT(ppu, curLayer, &lx, &ly);
          }
          pixel = ppu_getPixelForBgLayer(
            ppu, lx & 0x3ff, ly & 0x3ff,
            curLayer, curPriority
          );
        }
      } else {
        // get a pixel from the sprite buffer
        pixel = 0;
        if(curObjPriority[x + curObjOffset] == curPriority) pixel = curObjPixel[x + curObjOffset];
      }
    }
    if(pixel > 0) {
      layer = curLayer;
      mainPrio = (uint8_t) curPriority;
      break;
    }
  }
  if(ppu->directColor && layer < 4 && bitDepthsPerMode[actMode][layer] == 8) {
    *r = ((pixel & 0x7) << 2) | ((pixel & 0x100) >> 7);
    *g = ((pixel & 0x38) >> 1) | ((pixel & 0x200) >> 8);
    *b = ((pixel & 0xc0) >> 3) | ((pixel & 0x400) >> 8);
  } else {
    uint16_t color = ppu->cgram[pixel & 0xff];
    mainCgram = (uint8_t) (pixel & 0xff);
    *r = color & 0x1f;
    *g = (color >> 5) & 0x1f;
    *b = (color >> 10) & 0x1f;
  }
  if(layer == 4 && pixel < 0xc0) layer = 6; // sprites with palette color < 0xc0
  return layer;
}

static void ppu_handleOPT(Ppu* ppu, int layer, int* lx, int* ly) {
  int x = *lx;
  int y = *ly;
  int column = 0;
  if(ppu->mode == 6) {
    column = ((x - (x & 0xf)) - ((ppu->bgLayer[layer].hScroll * 2) & 0xfff0)) >> 4;
  } else {
    column = ((x - (x & 0x7)) - (ppu->bgLayer[layer].hScroll & 0xfff8)) >> 3;
  }
  if(column > 0) {
    // fetch offset values from layer 3 tilemap
    int valid = layer == 0 ? 0x2000 : 0x4000;
    uint16_t hOffset = ppu_getOffsetValue(ppu, column - 1, 0);
    uint16_t vOffset = 0;
    if(ppu->mode == 4) {
      if(hOffset & 0x8000) {
        vOffset = hOffset;
        hOffset = 0;
      }
    } else {
      vOffset = ppu_getOffsetValue(ppu, column - 1, 1);
    }
    if(ppu->mode == 6) {
      // TODO: not sure if correct
      if(hOffset & valid) *lx = (((hOffset & 0x3f8) + (column * 8)) * 2) | (x & 0xf);
    } else {
      if(hOffset & valid) *lx = ((hOffset & 0x3f8) + (column * 8)) | (x & 0x7);
    }
    // TODO: not sure if correct for interlace
    if(vOffset & valid) *ly = (vOffset & 0x3ff) + (y - ppu->bgLayer[layer].vScroll);
  }
}

static uint16_t ppu_getOffsetValue(Ppu* ppu, int col, int row) {
  int x = col * 8 + ppu->bgLayer[2].hScroll;
  int y = row * 8 + ppu->bgLayer[2].vScroll;
  int tileBits = ppu->bgLayer[2].bigTiles ? 4 : 3;
  int tileHighBit = ppu->bgLayer[2].bigTiles ? 0x200 : 0x100;
  uint16_t tilemapAdr = ppu->bgLayer[2].tilemapAdr + (((y >> tileBits) & 0x1f) << 5 | ((x >> tileBits) & 0x1f));
  if((x & tileHighBit) && ppu->bgLayer[2].tilemapWider) tilemapAdr += 0x400;
  if((y & tileHighBit) && ppu->bgLayer[2].tilemapHigher) tilemapAdr += ppu->bgLayer[2].tilemapWider ? 0x800 : 0x400;
  return ppu->vram[tilemapAdr & 0x7fff];
}

static int ppu_getPixelForBgLayer(Ppu* ppu, int x, int y, int layer, bool priority) {
  // figure out address of tilemap word and read it
  bool wideTiles = ppu->bgLayer[layer].bigTiles || ppu->mode == 5 || ppu->mode == 6;
  int tileBitsX = wideTiles ? 4 : 3;
  int tileHighBitX = wideTiles ? 0x200 : 0x100;
  int tileBitsY = ppu->bgLayer[layer].bigTiles ? 4 : 3;
  int tileHighBitY = ppu->bgLayer[layer].bigTiles ? 0x200 : 0x100;
  uint16_t tilemapAdr = ppu->bgLayer[layer].tilemapAdr + (((y >> tileBitsY) & 0x1f) << 5 | ((x >> tileBitsX) & 0x1f));
  if((x & tileHighBitX) && ppu->bgLayer[layer].tilemapWider) tilemapAdr += 0x400;
  if((y & tileHighBitY) && ppu->bgLayer[layer].tilemapHigher) tilemapAdr += ppu->bgLayer[layer].tilemapWider ? 0x800 : 0x400;
  uint16_t tile = ppu->vram[tilemapAdr & 0x7fff];
  // check priority, get palette
  if(((bool) (tile & 0x2000)) != priority) return 0; // wrong priority
  int paletteNum = (tile & 0x1c00) >> 10;
  // figure out position within tile
  int row = (tile & 0x8000) ? 7 - (y & 0x7) : (y & 0x7);
  int col = (tile & 0x4000) ? (x & 0x7) : 7 - (x & 0x7);
  int tileNum = tile & 0x3ff;
  if(wideTiles) {
    // if unflipped right half of tile, or flipped left half of tile
    if(((bool) (x & 8)) ^ ((bool) (tile & 0x4000))) tileNum += 1;
  }
  if(ppu->bgLayer[layer].bigTiles) {
    // if unflipped bottom half of tile, or flipped upper half of tile
    if(((bool) (y & 8)) ^ ((bool) (tile & 0x8000))) tileNum += 0x10;
  }
  // read tiledata, ajust palette for mode 0
  int bitDepth = bitDepthsPerMode[ppu->mode][layer];
  if(ppu->mode == 0) paletteNum += 8 * layer;
  // plane 1 (always)
  int paletteSize = 4;
  uint16_t plane1 = ppu->vram[(ppu->bgLayer[layer].tileAdr + ((tileNum & 0x3ff) * 4 * bitDepth) + row) & 0x7fff];
  int pixel = (plane1 >> col) & 1;
  pixel |= ((plane1 >> (8 + col)) & 1) << 1;
  // plane 2 (for 4bpp, 8bpp)
  if(bitDepth > 2) {
    paletteSize = 16;
    uint16_t plane2 = ppu->vram[(ppu->bgLayer[layer].tileAdr + ((tileNum & 0x3ff) * 4 * bitDepth) + 8 + row) & 0x7fff];
    pixel |= ((plane2 >> col) & 1) << 2;
    pixel |= ((plane2 >> (8 + col)) & 1) << 3;
  }
  // plane 3 & 4 (for 8bpp)
  if(bitDepth > 4) {
    paletteSize = 256;
    uint16_t plane3 = ppu->vram[(ppu->bgLayer[layer].tileAdr + ((tileNum & 0x3ff) * 4 * bitDepth) + 16 + row) & 0x7fff];
    pixel |= ((plane3 >> col) & 1) << 4;
    pixel |= ((plane3 >> (8 + col)) & 1) << 5;
    uint16_t plane4 = ppu->vram[(ppu->bgLayer[layer].tileAdr + ((tileNum & 0x3ff) * 4 * bitDepth) + 24 + row) & 0x7fff];
    pixel |= ((plane4 >> col) & 1) << 6;
    pixel |= ((plane4 >> (8 + col)) & 1) << 7;
  }
  // return cgram index, or 0 if transparent, palette number in bits 10-8 for 8-color layers
  return pixel == 0 ? 0 : paletteSize * paletteNum + pixel;
}

// ---- uma linha de cada vez ------------------------------------------------

// Um pixel já escolhido: índice da CGRAM (8 bits), o plano nos bits 8 a 10 (0-3
// planos de fundo, 4 ou 6 sprites, 5 fundo) e a prioridade nos bits 12 e 13. O
// índice nunca é 0 num pixel desenhado, então 0 é transparente.
#define FAST_BACKDROP (5 << 8)

static bool fastOn = true;
static uint8_t fastSpread[2][256][8]; // [1]: tile espelhado; os 8 bits de um byte, um por coluna
static uint8_t fastBright[16][32]; // cor de 5 bits com o brilho aplicado

void ppu_fast_set(bool on) { fastOn = on; }

static void ppu_fastInit(void) {
  for(int v = 0; v < 256; v++) {
    for(int i = 0; i < 8; i++) {
      fastSpread[0][v][i] = (v >> (7 - i)) & 1;
      fastSpread[1][v][i] = (v >> i) & 1;
    }
  }
  for(int b = 0; b < 16; b++) {
    for(int c = 0; c < 32; c++) fastBright[b][c] = ((c << 3) | (c >> 2)) * b / 15;
  }
}

static bool ppu_fastLine(const Ppu* ppu) {
  if(!fastOn || ppu->pseudoHires) return false;
  return ppu->mode == 0 || ppu->mode == 1 || (ppu->mode == 3 && !ppu->directColor);
}

// Os 8 pixels do plano a partir de (x, y) do mapa, com x múltiplo de 8; o mesmo
// cálculo de ppu_getPixelForBgLayer. Devolve 0 se são todos transparentes, ou o
// bit da prioridade deles (1 << prioridade).
static int ppu_fastTile(const Ppu* ppu, int layer, int x, int y, uint16_t* out) {
  const BgLayer* bg = &ppu->bgLayer[layer];
  int tileBits = bg->bigTiles ? 4 : 3;
  int tileHighBit = bg->bigTiles ? 0x200 : 0x100;
  uint16_t tilemapAdr = bg->tilemapAdr + (((y >> tileBits) & 0x1f) << 5 | ((x >> tileBits) & 0x1f));
  if((x & tileHighBit) && bg->tilemapWider) tilemapAdr += 0x400;
  if((y & tileHighBit) && bg->tilemapHigher) tilemapAdr += bg->tilemapWider ? 0x800 : 0x400;
  uint16_t tile = ppu->vram[tilemapAdr & 0x7fff];
  int row = (tile & 0x8000) ? 7 - (y & 0x7) : (y & 0x7);
  int tileNum = tile & 0x3ff;
  if(bg->bigTiles) {
    if(((bool) (x & 8)) ^ ((bool) (tile & 0x4000))) tileNum += 1;
    if(((bool) (y & 8)) ^ ((bool) (tile & 0x8000))) tileNum += 0x10;
  }
  int bitDepth = bitDepthsPerMode[ppu->mode][layer];
  int adr = bg->tileAdr + ((tileNum & 0x3ff) * 4 * bitDepth) + row;
  uint64_t planes = 0;
  int any = 0;
  for(int i = 0; i < bitDepth; i += 2) {
    uint16_t plane = ppu->vram[(adr + i * 4) & 0x7fff];
    if(plane == 0) continue;
    any = 1;
    uint64_t low, high;
    memcpy(&low, fastSpread[(tile >> 14) & 1][plane & 0xff], 8);
    memcpy(&high, fastSpread[(tile >> 14) & 1][plane >> 8], 8);
    planes |= (low << i) | (high << (i + 1));
  }
  if(!any) {
    memset(out, 0, 8 * sizeof(uint16_t));
    return 0;
  }
  uint8_t pixels[8];
  memcpy(pixels, &planes, 8);
  int palette = (tile & 0x1c00) >> 10;
  if(ppu->mode == 0) palette += 8 * layer;
  int priority = (tile >> 13) & 1;
  // com 8 bits por pixel a paleta não entra no índice da CGRAM
  int base = (bitDepth > 4 ? 0 : palette << bitDepth) | layer << 8 | priority << 12;
  for(int i = 0; i < 8; i++) out[i] = pixels[i] ? (uint16_t) (base + pixels[i]) : 0;
  return 1 << priority;
}

// O plano de fundo nas colunas x0 a x1 - 1 da tela. Devolve as prioridades que
// aparecem (1 << prioridade).
static int ppu_fastBg(const Ppu* ppu, int layer, int x0, int x1, int line, uint16_t* out) {
  const BgLayer* bg = &ppu->bgLayer[layer];
  bool margin = x0 < 0 || x0 >= 256;
  if(margin && (((wideMarginHide | wideSparse) >> layer) & 1)) {
    memset(out, 0, (size_t) (x1 - x0) * sizeof(uint16_t));
    return 0;
  }
  int mosaic = bg->mosaicEnabled && ppu->mosaicSize > 1 ? ppu->mosaicSize : 0;
  int y = line;
  if(mosaic) y -= (y - ppu->mosaicStartLine) % mosaic;
  y = (y + bg->vScroll) & 0x3ff;
  int seen = 0;
  if(!margin && !mosaic) {
    uint16_t tiles[33 * 8];
    int fine = bg->hScroll & 7;
    for(int i = 0; i < 33; i++) {
      seen |= ppu_fastTile(ppu, layer, (bg->hScroll - fine + i * 8) & 0x3ff, y, tiles + i * 8);
    }
    memcpy(out, tiles + fine, 256 * sizeof(uint16_t));
    return seen;
  }
  bool figure = wideRangeTo[layer] > wideRangeFrom[layer];
  uint16_t tile[8];
  int key = -1;
  for(int x = x0; x < x1; x++) {
    if(margin && figure) {
      int mx = (x + bg->hScroll) & 0x1ff;
      if(mx < wideRangeFrom[layer] || mx >= wideRangeTo[layer]) {
        out[x - x0] = 0;
        continue;
      }
    }
    int lx = margin && !figure ? ppu_wideFillX(layer, x) : x;
    if(mosaic) lx -= ((lx % mosaic) + mosaic) % mosaic;
    lx = (lx + bg->hScroll) & 0x3ff;
    if(lx >> 3 != key) {
      key = lx >> 3;
      seen |= ppu_fastTile(ppu, layer, lx & ~7, y, tile);
    }
    out[x - x0] = tile[lx & 7];
  }
  return seen;
}

// O que uma linha já calculou, para a tela principal e a secundária.
typedef struct FastSpan {
  int x0, count, line;
  uint16_t pixels[5][256]; // planos de fundo e sprites
  int seen[5]; // prioridades presentes; -1: ainda não calculado
  uint16_t pass[6][256]; // 0xffff fora da janela, 0 dentro; [5] é a da cor
  bool passDone[6];
} FastSpan;

static const uint16_t* ppu_fastWindow(Ppu* ppu, FastSpan* span, int layer) {
  uint16_t* pass = span->pass[layer];
  if(!span->passDone[layer]) {
    span->passDone[layer] = true;
    if(!ppu->windowLayer[layer].window1enabled && !ppu->windowLayer[layer].window2enabled) {
      memset(pass, 0xff, (size_t) span->count * sizeof(uint16_t));
      return pass;
    }
    for(int i = 0; i < span->count; i++) pass[i] = ppu_getWindowState(ppu, layer, span->x0 + i) ? 0 : 0xffff;
  }
  return pass;
}

static void ppu_fastLayer(Ppu* ppu, FastSpan* span, int layer) {
  if(span->seen[layer] >= 0) return;
  uint16_t* out = span->pixels[layer];
  if(layer < 4) {
    span->seen[layer] = ppu_fastBg(ppu, layer, span->x0, span->x0 + span->count, span->line, out);
    return;
  }
  int seen = 0;
  const uint8_t* pixel = curObjPixel + span->x0 + curObjOffset;
  const uint8_t* priority = curObjPriority + span->x0 + curObjOffset;
  for(int i = 0; i < span->count; i++) {
    if(pixel[i] == 0) {
      out[i] = 0;
      continue;
    }
    // sprites com paleta abaixo de 0xc0 são o plano 6
    out[i] = (uint16_t) (pixel[i] | (pixel[i] < 0xc0 ? 6 : 4) << 8 | priority[i] << 12);
    seen |= 1 << priority[i];
  }
  span->seen[layer] = seen;
}

// A tela principal ou a secundária (sub): do plano de trás para o da frente.
static void ppu_fastScreen(Ppu* ppu, FastSpan* span, bool sub, uint16_t* restrict out) {
  int count = span->count;
  for(int i = 0; i < count; i++) out[i] = FAST_BACKDROP;
  int actMode = ppu->mode == 1 && ppu->bg3priority ? 8 : ppu->mode;
  for(int k = layerCountPerMode[actMode] - 1; k >= 0; k--) {
    int layer = layersPerMode[actMode][k];
    if(!(sub ? ppu->layer[layer].subScreenEnabled : ppu->layer[layer].mainScreenEnabled)) continue;
    int priority = prioritysPerMode[actMode][k];
    ppu_fastLayer(ppu, span, layer);
    if(!((span->seen[layer] >> priority) & 1)) continue;
    const uint16_t* restrict in = span->pixels[layer];
    const WindowLayer* window = &ppu->windowLayer[layer];
    if((sub ? ppu->layer[layer].subScreenWindowed : ppu->layer[layer].mainScreenWindowed) &&
       (window->window1enabled || window->window2enabled)) {
      const uint16_t* restrict pass = ppu_fastWindow(ppu, span, layer);
      for(int i = 0; i < count; i++) {
        uint16_t p = in[i] & pass[i];
        out[i] = p != 0 && (p >> 12) == priority ? p : out[i];
      }
    } else {
      for(int i = 0; i < count; i++) {
        uint16_t p = in[i];
        out[i] = p != 0 && (p >> 12) == priority ? p : out[i];
      }
    }
  }
}

static int ppu_fastClamp(int c) { return c < 0 ? 0 : c > 31 ? 31 : c; }

// O mesmo que ppu_handlePixel em cada x de x0 a x1 - 1.
static void ppu_fastSpan(Ppu* ppu, int x0, int x1, int line) {
  FastSpan span;
  uint16_t screen[256];
  uint32_t color[256]; // R, G e B em bytes, com o brilho
  int count = x1 - x0;
  const uint8_t* bright = fastBright[ppu->brightness & 15];
  if(ppu->forcedBlank) {
    for(int i = 0; i < count; i++) screen[i] = FAST_BACKDROP;
    memset(color, 0, sizeof(color));
  } else {
    span.x0 = x0;
    span.count = count;
    span.line = line;
    for(int i = 0; i < 5; i++) span.seen[i] = -1;
    for(int i = 0; i < 6; i++) span.passDone[i] = false;
    ppu_fastScreen(ppu, &span, false, screen);
    bool anyMath = false;
    bool math[8] = {false}; // por plano (o 6, sprites de paleta baixa, nunca)
    if(ppu->preventMathMode != 3) {
      for(int i = 0; i < 6; i++) {
        math[i] = ppu->mathEnabled[i];
        anyMath = anyMath || math[i];
      }
    }
    if(!anyMath && ppu->clipMode == 0) {
      for(int i = 0; i < count; i++) {
        uint16_t c = ppu->cgram[screen[i] & 0xff];
        color[i] = (uint32_t) bright[c & 0x1f] | (uint32_t) bright[(c >> 5) & 0x1f] << 8 | (uint32_t) bright[(c >> 10) & 0x1f] << 16;
      }
    } else {
      uint16_t second[256];
      if(anyMath && ppu->addSubscreen) ppu_fastScreen(ppu, &span, true, second);
      // janela da cor: [0] fora dela, [1] dentro
      const uint16_t* pass = ppu_fastWindow(ppu, &span, 5);
      bool clip[2] = {ppu->clipMode == 3 || ppu->clipMode == 1, ppu->clipMode == 3 || ppu->clipMode == 2};
      bool prevent[2] = {ppu->preventMathMode == 1, ppu->preventMathMode == 2};
      int sign = ppu->subtractColor ? -1 : 1;
      for(int i = 0; i < count; i++) {
        int inside = pass[i] == 0;
        bool clipped = clip[inside];
        uint16_t c = clipped ? 0 : ppu->cgram[screen[i] & 0xff];
        int r = c & 0x1f, g = (c >> 5) & 0x1f, b = (c >> 10) & 0x1f;
        if(math[(screen[i] >> 8) & 7] && !prevent[inside]) {
          int r2 = ppu->fixedColorR, g2 = ppu->fixedColorG, b2 = ppu->fixedColorB;
          bool half = ppu->halfColor && !clipped;
          if(ppu->addSubscreen) {
            if(((second[i] >> 8) & 7) != 5) {
              uint16_t c2 = ppu->cgram[second[i] & 0xff];
              r2 = c2 & 0x1f;
              g2 = (c2 >> 5) & 0x1f;
              b2 = (c2 >> 10) & 0x1f;
            } else {
              half = false;
            }
          }
          r = ppu_fastClamp((r + sign * r2) >> half);
          g = ppu_fastClamp((g + sign * g2) >> half);
          b = ppu_fastClamp((b + sign * b2) >> half);
        }
        color[i] = (uint32_t) bright[r] | (uint32_t) bright[g] << 8 | (uint32_t) bright[b] << 16;
      }
    }
  }
  if(line >= 1 && line <= 239) {
    size_t at = (size_t) ((line - 1) * PPU_WIDE_MAX_WIDTH + x0 + wideLineExtra);
    if(wideLineExtra > 0) {
      for(int i = 0; i < count; i++) wideImage[at + i] = color[i] | 0xff000000u;
      if(x0 >= 0 && x0 < 256) {
        memset(wideKeep + at, 0, (size_t) count);
      } else {
        for(int i = 0; i < count; i++) {
          int layer = (screen[i] >> 8) & 7;
          wideKeep[at + i] = (layer == 4 || layer == 6 || layer == 2) && wideObjKeep[x0 + i + wideLineExtra];
        }
      }
    }
    if(glowOn) {
      for(int i = 0; i < count; i++) {
        int layer = (screen[i] >> 8) & 7;
        glowMap[at + i] = layer == 4 || layer == 6 ? curObjGlow[x0 + i + curObjOffset] : 0;
      }
    }
    if(layersOn) {
      for(int i = 0; i < count; i++) {
        int layer = (screen[i] >> 8) & 7;
        layerMap[at + i] = layer < 4 ? (uint8_t) ((layer + 1) | (screen[i] >> 12 ? 0x40 : 0)) :
          layer == 5 ? 0 : (uint8_t) (0x80 | curObjEntry[x0 + i + curObjOffset]);
        colorMap[at + i] = (uint8_t) screen[i];
      }
    }
  }
  if(x0 < 0 || x0 >= 256) return;
  int row = (line - 1) + (ppu->evenFrame ? 0 : 239);
  uint8_t* out = &ppu->pixelBuffer[row * 2048 + x0 * 8 + ppu->pixelOutputFormat];
  for(int i = 0; i < count; i++, out += 8) {
    out[0] = out[4] = (uint8_t) (color[i] >> 16);
    out[1] = out[5] = (uint8_t) (color[i] >> 8);
    out[2] = out[6] = (uint8_t) color[i];
  }
}

// As colunas x0 a x1 - 1 de uma linha: o 4:3 inteiro ou uma das margens.
static void ppu_drawSpan(Ppu* ppu, int x0, int x1, int line) {
  if(ppu_fastLine(ppu)) {
    ppu_fastSpan(ppu, x0, x1, line);
    return;
  }
  for(int x = x0; x < x1; x++) ppu_handlePixel(ppu, x, line);
}

static void ppu_calculateMode7Starts(Ppu* ppu, int y) {
  // expand 13-bit values to signed values
  int hScroll = ((int16_t) (ppu->m7matrix[6] << 3)) >> 3;
  int vScroll = ((int16_t) (ppu->m7matrix[7] << 3)) >> 3;
  int xCenter = ((int16_t) (ppu->m7matrix[4] << 3)) >> 3;
  int yCenter = ((int16_t) (ppu->m7matrix[5] << 3)) >> 3;
  // do calculation
  int clippedH = hScroll - xCenter;
  int clippedV = vScroll - yCenter;
  clippedH = (clippedH & 0x2000) ? (clippedH | ~1023) : (clippedH & 1023);
  clippedV = (clippedV & 0x2000) ? (clippedV | ~1023) : (clippedV & 1023);
  if(ppu->bgLayer[0].mosaicEnabled && ppu->mosaicSize > 1) {
    y -= (y - ppu->mosaicStartLine) % ppu->mosaicSize;
  }
  uint8_t ry = ppu->m7yFlip ? 255 - y : y;
  ppu->m7startX = (
    ((ppu->m7matrix[0] * clippedH) & ~63) +
    ((ppu->m7matrix[1] * ry) & ~63) +
    ((ppu->m7matrix[1] * clippedV) & ~63) +
    (xCenter << 8)
  );
  ppu->m7startY = (
    ((ppu->m7matrix[2] * clippedH) & ~63) +
    ((ppu->m7matrix[3] * ry) & ~63) +
    ((ppu->m7matrix[3] * clippedV) & ~63) +
    (yCenter << 8)
  );
}

static int ppu_getPixelForMode7(Ppu* ppu, int x, int layer, bool priority) {
  int rx = ppu->m7xFlip ? 255 - x : x;
  if(x >= 0 && x < 256) rx &= 0xff;
  int xPos = (ppu->m7startX + ppu->m7matrix[0] * rx) >> 8;
  int yPos = (ppu->m7startY + ppu->m7matrix[2] * rx) >> 8;
  bool outsideMap = xPos < 0 || xPos >= 1024 || yPos < 0 || yPos >= 1024;
  xPos &= 0x3ff;
  yPos &= 0x3ff;
  if(!ppu->m7largeField) outsideMap = false;
  uint8_t tile = outsideMap ? 0 : ppu->vram[(yPos >> 3) * 128 + (xPos >> 3)] & 0xff;
  uint8_t pixel = outsideMap && !ppu->m7charFill ? 0 : ppu->vram[tile * 64 + (yPos & 7) * 8 + (xPos & 7)] >> 8;
  if(layer == 1) {
    if(((bool) (pixel & 0x80)) != priority) return 0;
    return pixel & 0x7f;
  }
  return pixel;
}

// Na margem vale o que a janela faz na beira do 4:3. Uma janela de 1 pixel na
// beira (0-0, 255-255) é o jeito de os jogos a deixarem fechada (o pixel some
// na borda da TV): com a tela larga ela não apaga nada (a última luta do X2
// perdia a margem esquerda inteira, e o pixel virava um risco no meio).
// Uma janela que o jogo cortou em 0-255 segue os valores sem corte
// (ppu_wide_set_window_lines).
static bool ppu_inWindow(int window, int x, int left, int right) {
  const PpuWideWindow* wide = wideWindowLine[window];
  if((x < 0 || x > 255) && wide && wide->reg_left == left && wide->reg_right == right)
    return x >= wide->left && x <= wide->right;
  if(wideLineExtra > 0 && left == right && (left == 0 || left == 255)) return false;
  if(x < 0) return left == 0 && left <= right;
  if(x > 255) return right == 255 && left <= right;
  return x >= left && x <= right;
}

static bool ppu_getWindowState(Ppu* ppu, int layer, int x) {
  if(!ppu->windowLayer[layer].window1enabled && !ppu->windowLayer[layer].window2enabled) {
    return false;
  }
  if(ppu->windowLayer[layer].window1enabled && !ppu->windowLayer[layer].window2enabled) {
    bool test = ppu_inWindow(0, x, ppu->window1left, ppu->window1right);
    return ppu->windowLayer[layer].window1inversed ? !test : test;
  }
  if(!ppu->windowLayer[layer].window1enabled && ppu->windowLayer[layer].window2enabled) {
    bool test = ppu_inWindow(1, x, ppu->window2left, ppu->window2right);
    return ppu->windowLayer[layer].window2inversed ? !test : test;
  }
  bool test1 = ppu_inWindow(0, x, ppu->window1left, ppu->window1right);
  bool test2 = ppu_inWindow(1, x, ppu->window2left, ppu->window2right);
  if(ppu->windowLayer[layer].window1inversed) test1 = !test1;
  if(ppu->windowLayer[layer].window2inversed) test2 = !test2;
  switch(ppu->windowLayer[layer].maskLogic) {
    case 0: return test1 || test2;
    case 1: return test1 && test2;
    case 2: return test1 != test2;
    case 3: return test1 == test2;
  }
  return false;
}

static void ppu_evaluateSprites(Ppu* ppu, int line) {
  // TODO: rectangular sprites, wierdness with sprites at -256
  uint8_t index = ppu->objPriority ? (ppu->oamAdr & 0xfe) : 0;
  int spritesFound = 0;
  int tilesFound = 0;
  uint8_t foundSprites[128] = {};
  int maxSprites = spriteLimitOn ? 32 : 128;
  // iterate over oam to find sprites in range
  for(int i = 0; i < 128; i++) {
    uint8_t y = ppu->oam[index] >> 8;
    // check if the sprite is on this line and get the sprite size
    uint8_t row = line - y;
    int spriteSize = spriteSizes[ppu->objSize][(ppu->highOam[index >> 3] >> ((index & 7) + 1)) & 1];
    int spriteHeight = ppu->objInterlace ? spriteSize / 2 : spriteSize;
    if(row < spriteHeight) {
      // in y-range, get the x location, using the high bit as well
      int x = ppu->oam[index] & 0xff;
      x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;
      if(x > 255) x -= 512;
      // if in x-range, record
      if(x > -spriteSize) {
        // break if we found 32 sprites already (sem limite: só marca e segue)
        if(spritesFound == 32) ppu->rangeOver = true;
        if(spritesFound == maxSprites) break;
        foundSprites[spritesFound++] = index;
      }
    }
    index += 2;
  }
  if(!spriteLimitOn) {
    // sem limite: a flag timeOver como no original (tiles dos 32 primeiros)
    int tiles = 0;
    for(int i = 0; i < spritesFound && i < 32; i++) {
      index = foundSprites[i];
      int spriteSize = spriteSizes[ppu->objSize][(ppu->highOam[index >> 3] >> ((index & 7) + 1)) & 1];
      int x = ppu->oam[index] & 0xff;
      x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;
      if(x > 255) x -= 512;
      for(int col = 0; col < spriteSize; col += 8)
        if(col + x > -8 && col + x < 256) tiles++;
    }
    if(tiles > 34) ppu->timeOver = true;
  }
  int maxTiles = spriteLimitOn ? 34 : 128 * 8;
  // iterate over found sprites backwards to fetch max 34 tile slivers
  for(int i = spritesFound; i > 0; i--) {
    index = foundSprites[i - 1];
    uint8_t y = ppu->oam[index] >> 8;
    uint8_t row = line - y;
    int spriteSize = spriteSizes[ppu->objSize][(ppu->highOam[index >> 3] >> ((index & 7) + 1)) & 1];
    int x = ppu->oam[index] & 0xff;
    x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;
    if(x > 255) x -= 512;
    if(x > -spriteSize) {
      // update row according to obj-interlace
      if(ppu->objInterlace) row = row * 2 + (ppu->evenFrame ? 0 : 1);
      // get some data for the sprite and y-flip row if needed
      int tile = ppu->oam[index + 1] & 0xff;
      int palette = (ppu->oam[index + 1] & 0xe00) >> 9;
      bool hFlipped = ppu->oam[index + 1] & 0x4000;
      if(ppu->oam[index + 1] & 0x8000) row = spriteSize - 1 - row;
      // fetch all tiles in x-range
      for(int col = 0; col < spriteSize; col += 8) {
        if(col + x > -8 && col + x < 256) {
          // break if we found > 34 8*1 slivers already
          tilesFound++;
          if(tilesFound > maxTiles) {
            ppu->timeOver = true;
            break;
          }
          // figure out which tile this uses, looping within 16x16 pages, and get it's data
          int usedCol = hFlipped ? spriteSize - 1 - col : col;
          uint8_t usedTile = (((tile >> 4) + (row / 8)) << 4) | (((tile & 0xf) + (usedCol / 8)) & 0xf);
          uint16_t objAdr = (ppu->oam[index + 1] & 0x100) ? ppu->objTileAdr2 : ppu->objTileAdr1;
          uint16_t plane1 = ppu->vram[(objAdr + usedTile * 16 + (row & 0x7)) & 0x7fff];
          uint16_t plane2 = ppu->vram[(objAdr + usedTile * 16 + 8 + (row & 0x7)) & 0x7fff];
          // go over each pixel
          for(int px = 0; px < 8; px++) {
            int shift = hFlipped ? px : 7 - px;
            int pixel = (plane1 >> shift) & 1;
            pixel |= ((plane1 >> (8 + shift)) & 1) << 1;
            pixel |= ((plane2 >> shift) & 1) << 2;
            pixel |= ((plane2 >> (8 + shift)) & 1) << 3;
            // draw it in the buffer if there is a pixel here
            int screenCol = col + x + px;
            if(pixel > 0 && screenCol >= 0 && screenCol < 256) {
              ppu->objPixelBuffer[screenCol] = 0x80 + 16 * palette + pixel;
              ppu->objPriorityBuffer[screenCol] = (ppu->oam[index + 1] & 0x3000) >> 12;
              if(glowOn) glowObjLine[screenCol] = (glowSprites[index >> 4] >> ((index >> 1) & 7)) & 1 ? (uint8_t)((index >> 1) + 1) : 0;
              if(layersOn) objEntryLine[screenCol] = (uint8_t)(index >> 1);
            }
          }
        }
      }
      if(tilesFound > maxTiles) break; // break out of sprite-loop if max tiles found
    }
  }
}

// Sprites da linha só nas bordas do widescreen (x < 0 ou x >= 256), sem os
// limites de quantidade. Mesma ordem de prioridade de ppu_evaluateSprites.
static void ppu_evaluateSpritesWide(Ppu* ppu, int line) {
  int e = wideLineExtra;
  uint8_t index = ppu->objPriority ? (ppu->oamAdr & 0xfe) : 0;
  int found = 0;
  uint8_t foundSprites[128];
  for(int i = 0; i < 128; i++) {
    uint8_t y = ppu->oam[index] >> 8;
    uint8_t row = line - y;
    int spriteSize = spriteSizes[ppu->objSize][(ppu->highOam[index >> 3] >> ((index & 7) + 1)) & 1];
    int spriteHeight = ppu->objInterlace ? spriteSize / 2 : spriteSize;
    if(row < spriteHeight) {
      int x = ppu->oam[index] & 0xff;
      x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;
      if(x >= 256 + e) x -= 512;
      // só interessa quem encosta numa borda
      if(x < 0 || x + spriteSize > 256) foundSprites[found++] = index;
    }
    index += 2;
  }
  for(int i = found; i > 0; i--) {
    index = foundSprites[i - 1];
    uint8_t y = ppu->oam[index] >> 8;
    uint8_t row = line - y;
    int spriteSize = spriteSizes[ppu->objSize][(ppu->highOam[index >> 3] >> ((index & 7) + 1)) & 1];
    int x = ppu->oam[index] & 0xff;
    x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;
    if(x >= 256 + e) x -= 512;
    if(ppu->objInterlace) row = row * 2 + (ppu->evenFrame ? 0 : 1);
    int tile = ppu->oam[index + 1] & 0xff;
    int palette = (ppu->oam[index + 1] & 0xe00) >> 9;
    bool hFlipped = ppu->oam[index + 1] & 0x4000;
    if(ppu->oam[index + 1] & 0x8000) row = spriteSize - 1 - row;
    for(int col = 0; col < spriteSize; col += 8) {
      if(col + x <= -8 - e || col + x >= 256 + e) continue;
      int usedCol = hFlipped ? spriteSize - 1 - col : col;
      uint8_t usedTile = (((tile >> 4) + (row / 8)) << 4) | (((tile & 0xf) + (usedCol / 8)) & 0xf);
      uint16_t objAdr = (ppu->oam[index + 1] & 0x100) ? ppu->objTileAdr2 : ppu->objTileAdr1;
      uint16_t plane1 = ppu->vram[(objAdr + usedTile * 16 + (row & 0x7)) & 0x7fff];
      uint16_t plane2 = ppu->vram[(objAdr + usedTile * 16 + 8 + (row & 0x7)) & 0x7fff];
      for(int px = 0; px < 8; px++) {
        int shift = hFlipped ? px : 7 - px;
        int pixel = (plane1 >> shift) & 1;
        pixel |= ((plane1 >> (8 + shift)) & 1) << 1;
        pixel |= ((plane2 >> shift) & 1) << 2;
        pixel |= ((plane2 >> (8 + shift)) & 1) << 3;
        int screenCol = col + x + px;
        if(pixel > 0 && screenCol >= -e && screenCol < 256 + e && (screenCol < 0 || screenCol >= 256)) {
          wideObjPixel[screenCol + e] = 0x80 + 16 * palette + pixel;
          wideObjPriority[screenCol + e] = (ppu->oam[index + 1] & 0x3000) >> 12;
          wideObjKeep[screenCol + e] = (wideKeepSprites[index >> 4] >> ((index >> 1) & 7)) & 1;
          if(glowOn) wideObjGlow[screenCol + e] = (glowSprites[index >> 4] >> ((index >> 1) & 7)) & 1 ? (uint8_t)((index >> 1) + 1) : 0;
          if(layersOn) wideObjEntry[screenCol + e] = (uint8_t)(index >> 1);
        }
      }
    }
  }
}

static uint16_t ppu_getVramRemap(Ppu* ppu) {
  uint16_t adr = ppu->vramPointer;
  switch(ppu->vramRemapMode) {
    case 0: return adr;
    case 1: return (adr & 0xff00) | ((adr & 0xe0) >> 5) | ((adr & 0x1f) << 3);
    case 2: return (adr & 0xfe00) | ((adr & 0x1c0) >> 6) | ((adr & 0x3f) << 3);
    case 3: return (adr & 0xfc00) | ((adr & 0x380) >> 7) | ((adr & 0x7f) << 3);
  }
  return adr;
}

uint8_t ppu_read(Ppu* ppu, uint8_t adr) {
  switch(adr) {
    case 0x04: case 0x14: case 0x24:
    case 0x05: case 0x15: case 0x25:
    case 0x06: case 0x16: case 0x26:
    case 0x08: case 0x18: case 0x28:
    case 0x09: case 0x19: case 0x29:
    case 0x0a: case 0x1a: case 0x2a: {
      return ppu->ppu1openBus;
    }
    case 0x34:
    case 0x35:
    case 0x36: {
      int result = ppu->m7matrix[0] * (ppu->m7matrix[1] >> 8);
      ppu->ppu1openBus = (result >> (8 * (adr - 0x34))) & 0xff;
      return ppu->ppu1openBus;
    }
    case 0x37: {
      // TODO: only when ppulatch is set
      ppu->hCount = ppu->snes->hPos / 4;
      ppu->vCount = ppu->snes->vPos;
      ppu->countersLatched = true;
      return ppu->snes->openBus;
    }
    case 0x38: {
      uint8_t ret = 0;
      if(ppu->oamInHigh) {
        ret = ppu->highOam[((ppu->oamAdr & 0xf) << 1) | ppu->oamSecondWrite];
        if(ppu->oamSecondWrite) {
          ppu->oamAdr++;
          if(ppu->oamAdr == 0) ppu->oamInHigh = false;
        }
      } else {
        if(!ppu->oamSecondWrite) {
          ret = ppu->oam[ppu->oamAdr] & 0xff;
        } else {
          ret = ppu->oam[ppu->oamAdr++] >> 8;
          if(ppu->oamAdr == 0) ppu->oamInHigh = true;
        }
      }
      ppu->oamSecondWrite = !ppu->oamSecondWrite;
      ppu->ppu1openBus = ret;
      return ret;
    }
    case 0x39: {
      uint16_t val = ppu->vramReadBuffer;
      if(!ppu->vramIncrementOnHigh) {
        ppu->vramReadBuffer = ppu->vram[ppu_getVramRemap(ppu) & 0x7fff];
        ppu->vramPointer += ppu->vramIncrement;
      }
      ppu->ppu1openBus = val & 0xff;
      return val & 0xff;
    }
    case 0x3a: {
      uint16_t val = ppu->vramReadBuffer;
      if(ppu->vramIncrementOnHigh) {
        ppu->vramReadBuffer = ppu->vram[ppu_getVramRemap(ppu) & 0x7fff];
        ppu->vramPointer += ppu->vramIncrement;
      }
      ppu->ppu1openBus = val >> 8;
      return val >> 8;
    }
    case 0x3b: {
      uint8_t ret = 0;
      if(!ppu->cgramSecondWrite) {
        ret = ppu->cgram[ppu->cgramPointer] & 0xff;
      } else {
        ret = ((ppu->cgram[ppu->cgramPointer++] >> 8) & 0x7f) | (ppu->ppu2openBus & 0x80);
      }
      ppu->cgramSecondWrite = !ppu->cgramSecondWrite;
      ppu->ppu2openBus = ret;
      return ret;
    }
    case 0x3c: {
      uint8_t val = 0;
      if(ppu->hCountSecond) {
        val = ((ppu->hCount >> 8) & 1) | (ppu->ppu2openBus & 0xfe);
      } else {
        val = ppu->hCount & 0xff;
      }
      ppu->hCountSecond = !ppu->hCountSecond;
      ppu->ppu2openBus = val;
      return val;
    }
    case 0x3d: {
      uint8_t val = 0;
      if(ppu->vCountSecond) {
        val = ((ppu->vCount >> 8) & 1) | (ppu->ppu2openBus & 0xfe);
      } else {
        val = ppu->vCount & 0xff;
      }
      ppu->vCountSecond = !ppu->vCountSecond;
      ppu->ppu2openBus = val;
      return val;
    }
    case 0x3e: {
      uint8_t val = 0x1; // ppu1 version (4 bit)
      val |= ppu->ppu1openBus & 0x10;
      val |= ppu->rangeOver << 6;
      val |= ppu->timeOver << 7;
      ppu->ppu1openBus = val;
      return val;
    }
    case 0x3f: {
      uint8_t val = 0x3; // ppu2 version (4 bit)
      val |= ppu->snes->palTiming << 4; // ntsc/pal
      val |= ppu->ppu2openBus & 0x20;
      val |= ppu->countersLatched << 6;
      val |= ppu->evenFrame << 7;
      ppu->countersLatched = false; // TODO: only when ppulatch is set
      ppu->hCountSecond = false;
      ppu->vCountSecond = false;
      ppu->ppu2openBus = val;
      return val;
    }
    default: {
      return ppu->snes->openBus;
    }
  }
}

void ppu_write(Ppu* ppu, uint8_t adr, uint8_t val) {
  switch(adr) {
    case 0x00: {
      // TODO: oam address reset when written on first line of vblank, (and when forced blank is disabled?)
      ppu->brightness = val & 0xf;
      ppu->forcedBlank = val & 0x80;
      break;
    }
    case 0x01: {
      ppu->objSize = val >> 5;
      ppu->objTileAdr1 = (val & 7) << 13;
      ppu->objTileAdr2 = ppu->objTileAdr1 + (((val & 0x18) + 8) << 9);
      break;
    }
    case 0x02: {
      ppu->oamAdr = val;
      ppu->oamAdrWritten = ppu->oamAdr;
      ppu->oamInHigh = ppu->oamInHighWritten;
      ppu->oamSecondWrite = false;
      break;
    }
    case 0x03: {
      ppu->objPriority = val & 0x80;
      ppu->oamInHigh = val & 1;
      ppu->oamInHighWritten = ppu->oamInHigh;
      ppu->oamAdr = ppu->oamAdrWritten;
      ppu->oamSecondWrite = false;
      break;
    }
    case 0x04: {
      if(ppu->oamInHigh) {
        ppu->highOam[((ppu->oamAdr & 0xf) << 1) | ppu->oamSecondWrite] = val;
        if(ppu->oamSecondWrite) {
          ppu->oamAdr++;
          if(ppu->oamAdr == 0) ppu->oamInHigh = false;
        }
      } else {
        if(!ppu->oamSecondWrite) {
          ppu->oamBuffer = val;
        } else {
          ppu->oam[ppu->oamAdr++] = (val << 8) | ppu->oamBuffer;
          if(ppu->oamAdr == 0) ppu->oamInHigh = true;
        }
      }
      ppu->oamSecondWrite = !ppu->oamSecondWrite;
      break;
    }
    case 0x05: {
      ppu->mode = val & 0x7;
      ppu->bg3priority = val & 0x8;
      ppu->bgLayer[0].bigTiles = val & 0x10;
      ppu->bgLayer[1].bigTiles = val & 0x20;
      ppu->bgLayer[2].bigTiles = val & 0x40;
      ppu->bgLayer[3].bigTiles = val & 0x80;
      break;
    }
    case 0x06: {
      // TODO: mosaic line reset specifics
      ppu->bgLayer[0].mosaicEnabled = val & 0x1;
      ppu->bgLayer[1].mosaicEnabled = val & 0x2;
      ppu->bgLayer[2].mosaicEnabled = val & 0x4;
      ppu->bgLayer[3].mosaicEnabled = val & 0x8;
      ppu->mosaicSize = (val >> 4) + 1;
      ppu->mosaicStartLine = ppu->snes->vPos;
      break;
    }
    case 0x07:
    case 0x08:
    case 0x09:
    case 0x0a: {
      ppu->bgLayer[adr - 7].tilemapWider = val & 0x1;
      ppu->bgLayer[adr - 7].tilemapHigher = val & 0x2;
      ppu->bgLayer[adr - 7].tilemapAdr = (val & 0xfc) << 8;
      break;
    }
    case 0x0b: {
      ppu->bgLayer[0].tileAdr = (val & 0xf) << 12;
      ppu->bgLayer[1].tileAdr = (val & 0xf0) << 8;
      break;
    }
    case 0x0c: {
      ppu->bgLayer[2].tileAdr = (val & 0xf) << 12;
      ppu->bgLayer[3].tileAdr = (val & 0xf0) << 8;
      break;
    }
    case 0x0d: {
      ppu->m7matrix[6] = ((val << 8) | ppu->m7prev) & 0x1fff;
      ppu->m7prev = val;
      // fallthrough to normal layer BG-HOFS
    }
    case 0x0f:
    case 0x11:
    case 0x13: {
      ppu->bgLayer[(adr - 0xd) / 2].hScroll = ((val << 8) | (ppu->scrollPrev & 0xf8) | (ppu->scrollPrev2 & 0x7)) & 0x3ff;
      ppu->scrollPrev = val;
      ppu->scrollPrev2 = val;
      break;
    }
    case 0x0e: {
      ppu->m7matrix[7] = ((val << 8) | ppu->m7prev) & 0x1fff;
      ppu->m7prev = val;
      // fallthrough to normal layer BG-VOFS
    }
    case 0x10:
    case 0x12:
    case 0x14: {
      ppu->bgLayer[(adr - 0xe) / 2].vScroll = ((val << 8) | ppu->scrollPrev) & 0x3ff;
      ppu->scrollPrev = val;
      break;
    }
    case 0x15: {
      if((val & 3) == 0) {
        ppu->vramIncrement = 1;
      } else if((val & 3) == 1) {
        ppu->vramIncrement = 32;
      } else {
        ppu->vramIncrement = 128;
      }
      ppu->vramRemapMode = (val & 0xc) >> 2;
      ppu->vramIncrementOnHigh = val & 0x80;
      break;
    }
    case 0x16: {
      ppu->vramPointer = (ppu->vramPointer & 0xff00) | val;
      ppu->vramReadBuffer = ppu->vram[ppu_getVramRemap(ppu) & 0x7fff];
      break;
    }
    case 0x17: {
      ppu->vramPointer = (ppu->vramPointer & 0x00ff) | (val << 8);
      ppu->vramReadBuffer = ppu->vram[ppu_getVramRemap(ppu) & 0x7fff];
      break;
    }
    case 0x18: {
      // TODO: vram access during rendering (also cgram and oam)
      uint16_t vramAdr = ppu_getVramRemap(ppu);
      ppu->vram[vramAdr & 0x7fff] = (ppu->vram[vramAdr & 0x7fff] & 0xff00) | val;
      if(!ppu->vramIncrementOnHigh) ppu->vramPointer += ppu->vramIncrement;
      break;
    }
    case 0x19: {
      uint16_t vramAdr = ppu_getVramRemap(ppu);
      ppu->vram[vramAdr & 0x7fff] = (ppu->vram[vramAdr & 0x7fff] & 0x00ff) | (val << 8);
      if(ppu->vramIncrementOnHigh) ppu->vramPointer += ppu->vramIncrement;
      break;
    }
    case 0x1a: {
      ppu->m7largeField = val & 0x80;
      ppu->m7charFill = val & 0x40;
      ppu->m7yFlip = val & 0x2;
      ppu->m7xFlip = val & 0x1;
      break;
    }
    case 0x1b:
    case 0x1c:
    case 0x1d:
    case 0x1e: {
      ppu->m7matrix[adr - 0x1b] = (val << 8) | ppu->m7prev;
      ppu->m7prev = val;
      break;
    }
    case 0x1f:
    case 0x20: {
      ppu->m7matrix[adr - 0x1b] = ((val << 8) | ppu->m7prev) & 0x1fff;
      ppu->m7prev = val;
      break;
    }
    case 0x21: {
      ppu->cgramPointer = val;
      ppu->cgramSecondWrite = false;
      break;
    }
    case 0x22: {
      if(!ppu->cgramSecondWrite) {
        ppu->cgramBuffer = val;
      } else {
        ppu->cgram[ppu->cgramPointer++] = (val << 8) | ppu->cgramBuffer;
      }
      ppu->cgramSecondWrite = !ppu->cgramSecondWrite;
      break;
    }
    case 0x23:
    case 0x24:
    case 0x25: {
      ppu->windowLayer[(adr - 0x23) * 2].window1inversed = val & 0x1;
      ppu->windowLayer[(adr - 0x23) * 2].window1enabled = val & 0x2;
      ppu->windowLayer[(adr - 0x23) * 2].window2inversed = val & 0x4;
      ppu->windowLayer[(adr - 0x23) * 2].window2enabled = val & 0x8;
      ppu->windowLayer[(adr - 0x23) * 2 + 1].window1inversed = val & 0x10;
      ppu->windowLayer[(adr - 0x23) * 2 + 1].window1enabled = val & 0x20;
      ppu->windowLayer[(adr - 0x23) * 2 + 1].window2inversed = val & 0x40;
      ppu->windowLayer[(adr - 0x23) * 2 + 1].window2enabled = val & 0x80;
      break;
    }
    case 0x26: {
      ppu->window1left = val;
      break;
    }
    case 0x27: {
      ppu->window1right = val;
      break;
    }
    case 0x28: {
      ppu->window2left = val;
      break;
    }
    case 0x29: {
      ppu->window2right = val;
      break;
    }
    case 0x2a: {
      ppu->windowLayer[0].maskLogic = val & 0x3;
      ppu->windowLayer[1].maskLogic = (val >> 2) & 0x3;
      ppu->windowLayer[2].maskLogic = (val >> 4) & 0x3;
      ppu->windowLayer[3].maskLogic = (val >> 6) & 0x3;
      break;
    }
    case 0x2b: {
      ppu->windowLayer[4].maskLogic = val & 0x3;
      ppu->windowLayer[5].maskLogic = (val >> 2) & 0x3;
      break;
    }
    case 0x2c: {
      ppu->layer[0].mainScreenEnabled = val & 0x1;
      ppu->layer[1].mainScreenEnabled = val & 0x2;
      ppu->layer[2].mainScreenEnabled = val & 0x4;
      ppu->layer[3].mainScreenEnabled = val & 0x8;
      ppu->layer[4].mainScreenEnabled = val & 0x10;
      break;
    }
    case 0x2d: {
      ppu->layer[0].subScreenEnabled = val & 0x1;
      ppu->layer[1].subScreenEnabled = val & 0x2;
      ppu->layer[2].subScreenEnabled = val & 0x4;
      ppu->layer[3].subScreenEnabled = val & 0x8;
      ppu->layer[4].subScreenEnabled = val & 0x10;
      break;
    }
    case 0x2e: {
      ppu->layer[0].mainScreenWindowed = val & 0x1;
      ppu->layer[1].mainScreenWindowed = val & 0x2;
      ppu->layer[2].mainScreenWindowed = val & 0x4;
      ppu->layer[3].mainScreenWindowed = val & 0x8;
      ppu->layer[4].mainScreenWindowed = val & 0x10;
      break;
    }
    case 0x2f: {
      ppu->layer[0].subScreenWindowed = val & 0x1;
      ppu->layer[1].subScreenWindowed = val & 0x2;
      ppu->layer[2].subScreenWindowed = val & 0x4;
      ppu->layer[3].subScreenWindowed = val & 0x8;
      ppu->layer[4].subScreenWindowed = val & 0x10;
      break;
    }
    case 0x30: {
      ppu->directColor = val & 0x1;
      ppu->addSubscreen = val & 0x2;
      ppu->preventMathMode = (val & 0x30) >> 4;
      ppu->clipMode = (val & 0xc0) >> 6;
      break;
    }
    case 0x31: {
      ppu->subtractColor = val & 0x80;
      ppu->halfColor = val & 0x40;
      for(int i = 0; i < 6; i++) {
        ppu->mathEnabled[i] = val & (1 << i);
      }
      break;
    }
    case 0x32: {
      if(val & 0x80) ppu->fixedColorB = val & 0x1f;
      if(val & 0x40) ppu->fixedColorG = val & 0x1f;
      if(val & 0x20) ppu->fixedColorR = val & 0x1f;
      break;
    }
    case 0x33: {
      ppu->interlace = val & 0x1;
      ppu->objInterlace = val & 0x2;
      ppu->overscan = val & 0x4;
      ppu->pseudoHires = val & 0x8;
      ppu->m7extBg = val & 0x40;
      break;
    }
    default: {
      break;
    }
  }
}

void ppu_putPixels(Ppu* ppu, uint8_t* pixels) {
  for(int y = 0; y < (ppu->frameOverscan ? 239 : 224); y++) {
    int dest = y * 2 + (ppu->frameOverscan ? 2 : 16);
    int y1 = y, y2 = y + 239;
    if(!ppu->frameInterlace) {
      y1 = y + (ppu->evenFrame ? 0 : 239);
      y2 = y1;
    }
    memcpy(pixels + (dest * 2048), &ppu->pixelBuffer[y1 * 2048], 2048);
    memcpy(pixels + ((dest + 1) * 2048), &ppu->pixelBuffer[y2 * 2048], 2048);
  }
  // clear top 2 lines, and following 14 and last 16 lines if not overscanning
  memset(pixels, 0, 2048 * 2);
  if(!ppu->frameOverscan) {
    memset(pixels + (2 * 2048), 0, 2048 * 14);
    memset(pixels + (464 * 2048), 0, 2048 * 16);
  }
}

// ---- 120 fps -------------------------------------------------------------

// x de 9 bits do OAM como posição na tela larga
static int interp_decodeX(int raw) {
  return raw >= 256 + wideExtra ? raw - 512 : raw;
}

static int interp_wrap(int d, int range) {
  // diferença com sinal num contador que dá a volta em range
  d %= range;
  if(d >= range / 2) d -= range;
  if(d < -range / 2) d += range;
  return d;
}

typedef struct InterpSprite {
  int x, y;
  uint16_t attr; // tile, tabela, paleta, prioridade e espelhos
  int size;
  bool visible;
} InterpSprite;

static void interp_decode(const uint16_t* oam, const uint8_t* hi, InterpSprite* out) {
  for(int i = 0; i < 128; i++) {
    int idx = i * 2;
    InterpSprite* sp = &out[i];
    sp->y = oam[idx] >> 8;
    sp->x = interp_decodeX((oam[idx] & 0xff) | (((hi[idx >> 3] >> (idx & 7)) & 1) << 8));
    sp->attr = oam[idx + 1];
    sp->size = (hi[idx >> 3] >> ((idx & 7) + 1)) & 1;
    sp->visible = !(sp->y >= 224 && sp->y < 240);
  }
}

// Quanto voltar, em meios pixels, de um movimento de d pixels.
static int interp_halves(int d, float back) {
  float v = (float) d * back * 2.0f;
  return (int) (v + (v >= 0 ? 0.5f : -0.5f));
}

// Quanto cada sprite do quadro intermediário volta. O jogo muda a ordem das entradas do OAM de
// um quadro para outro, então o par de cada sprite é procurado no quadro
// anterior pelo desenho (tile, paleta, prioridade, espelhos e tamanho iguais),
// o mais perto, em qualquer entrada (a mesma entrada desempata). Sem par (o
// desenho mudou, como na troca de pose), o sprite anda como o vizinho com par
// mais perto (a outra parte do mesmo personagem); sem vizinho, fica onde está.
// O casamento pelo desenho erra quando o jogo grava cada pose do personagem nos
// mesmos tiles da VRAM (o X1 faz isso com o X): o mesmo tile vira outra parte
// do corpo e o par fica errado. Por isso o movimento dado pelo jogo
// (ppu_interp_set_motion) vem antes: a entrada com movimento não procura par.
// heights: a altura dos sprites pequenos e dos grandes. Marca em interpRow as
// linhas dos que param em meio pixel.
static void interp_sprites(int prev, float back, const int heights[2]) {
  static InterpSprite n[128], p[128];
  interp_decode(interpOam[interpCur], interpHighOam[interpCur], n);
  interp_decode(interpOam[prev], interpHighOam[prev], p);
  bool used[128] = {false};
  bool matched[128] = {false};
  int mdx[128], mdy[128];
  const uint8_t* given = interpMotionValid[interpCur];
  for(int i = 0; i < 128; i++) {
    mdx[i] = mdy[i] = 0;
    interpBackX[i] = interpBackY[i] = 0;
    if(!n[i].visible) continue;
    if(given[i >> 3] & (1 << (i & 7))) {
      matched[i] = true;
      mdx[i] = interpMotion[interpCur][i][0];
      mdy[i] = interpMotion[interpCur][i][1];
      continue;
    }
  }
  for(int i = 0; i < 128; i++) {
    if(!n[i].visible || matched[i]) continue;
    int best = -1, bestD = 1 << 30;
    for(int j = 0; j < 128; j++) {
      if(used[j] || !p[j].visible || p[j].attr != n[i].attr || p[j].size != n[i].size) continue;
      int dx = n[i].x - p[j].x, dy = interp_wrap(n[i].y - p[j].y, 256);
      if(dx < -24 || dx > 24 || dy < -24 || dy > 24) continue;
      int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
      d = d * 2 + (j == i ? 0 : 1);
      if(d < bestD) {
        bestD = d;
        best = j;
      }
    }
    if(best < 0) continue;
    used[best] = true;
    matched[i] = true;
    mdx[i] = n[i].x - p[best].x;
    mdy[i] = interp_wrap(n[i].y - p[best].y, 256);
  }
  for(int i = 0; i < 128; i++) {
    if(!n[i].visible) continue;
    int dx = mdx[i], dy = mdy[i];
    if(!matched[i]) {
      int bestD = 1 << 30;
      for(int j = 0; j < 128; j++) {
        if(!matched[j]) continue;
        int ex = n[j].x - n[i].x, ey = interp_wrap(n[j].y - n[i].y, 256);
        int d = (ex < 0 ? -ex : ex) + (ey < 0 ? -ey : ey);
        if(d <= 32 && d < bestD) {
          bestD = d;
          dx = mdx[j];
          dy = mdy[j];
        }
      }
    }
    interpBackX[i] = interp_halves(dx, back);
    interpBackY[i] = interp_halves(dy, back);
    if(n[i].x <= -64 - wideExtra - 32 || n[i].x >= 256 + wideExtra + 32) continue;
    uint8_t half = (uint8_t) ((interpBackX[i] & 1 ? PPU_INTERP_HALF_X : 0) | (interpBackY[i] & 1 ? PPU_INTERP_HALF_Y : 0));
    int top = (2 * n[i].y - interpBackY[i]) >> 1;
    for(int y = top; half && y <= top + heights[n[i].size]; y++) {
      if((y & 0xff) < 240) interpRow[y & 0xff] |= half;
    }
  }
}

// Quantos planos de fundo com rolagem cada modo tem (o 7 não rola assim).
static const uint8_t interpLayers[8] = {4, 3, 2, 2, 2, 2, 1, 0};

int ppu_interp_begin(float t) {
  if(!interpOn || !interpPpu || interpRendering) return -1;
  int prev = interpCur ^ 1;
  int count = interpCount[interpCur];
  if(count < 1 || interpCount[prev] < count) return -1;
  float back = 1.0f - t; // quanto voltar do último quadro para o anterior
  int heights[2] = {0, 0};
  for(int line = 1; line <= count; line++) {
    const Ppu* np = (const Ppu*) (interpLines[interpCur] + (size_t) line * INTERP_REG_SIZE - INTERP_REG_BEGIN);
    for(int big = 0; big < 2; big++) {
      if(spriteSizes[np->objSize][big] > heights[big]) heights[big] = spriteSizes[np->objSize][big];
    }
  }
  memset(interpRow, 0, sizeof(interpRow));
  interp_sprites(prev, back, heights);
  int halves = 0;
  uint8_t sprite[128];
  for(int i = 0; i < 128; i++) sprite[i] = (uint8_t) ((interpBackX[i] & 1) | (interpBackY[i] & 1) << 1);
  for(int line = 1; line <= count; line++) {
    const Ppu* np = (const Ppu*) (interpLines[interpCur] + (size_t) line * INTERP_REG_SIZE - INTERP_REG_BEGIN);
    const Ppu* lp = (const Ppu*) (interpLines[prev] + (size_t) line * INTERP_REG_SIZE - INTERP_REG_BEGIN);
    uint8_t* phase = interpPhase[line - 1];
    memset(phase, 0, 128);
    memcpy(phase + 128, sprite, 128);
    for(int i = 0; i < 4; i++) {
      int dh = interp_wrap(np->bgLayer[i].hScroll - lp->bgLayer[i].hScroll, 1024);
      int dv = interp_wrap(np->bgLayer[i].vScroll - lp->bgLayer[i].vScroll, 1024);
      if(dh < -32 || dh > 32) dh = 0;
      if(dv < -32 || dv > 32) dv = 0;
      int bh = interp_halves(dh, back), bv = interp_halves(dv, back);
      interpBackBg[line][i][0] = (int8_t) bh;
      interpBackBg[line][i][1] = (int8_t) bv;
      if(i >= interpLayers[np->mode & 7]) continue;
      if(!np->layer[i].mainScreenEnabled && !np->layer[i].subScreenEnabled) continue;
      uint8_t half = (uint8_t) ((bh & 1) | (bv & 1) << 1);
      phase[i + 1] = phase[(i + 1) | 0x40] = half; // com e sem o bit de prioridade
      interpRow[line - 1] |= half;
    }
    halves |= interpRow[line - 1];
  }
  return halves;
}

const uint8_t* ppu_interp_phase(int row) {
  return interpPhase[row];
}

int ppu_interp_row(int row) {
  return interpRow[row];
}

Ppu* ppu_interp_pass(Ppu* ppu, int up) {
  if(!interpOn || !interpPpu || interpRendering) return NULL;
  int count = interpCount[interpCur];
  int upX = up & PPU_INTERP_HALF_X ? 1 : 0, upY = up & PPU_INTERP_HALF_Y ? 1 : 0;
  Ppu* out = interpPpu;
  memcpy(out, ppu, offsetof(Ppu, pixelBuffer));
  out->pixelOutputFormat = ppu->pixelOutputFormat;
  memcpy(out->oam, interpOam[interpCur], sizeof(out->oam));
  memcpy(out->highOam, interpHighOam[interpCur], sizeof(out->highOam));
  for(int i = 0; i < 128; i++) {
    if(!interpBackX[i] && !interpBackY[i]) continue;
    int idx = i * 2;
    uint8_t bit = (uint8_t) (1 << (idx & 7));
    int x = interp_decodeX((out->oam[idx] & 0xff) | (out->highOam[idx >> 3] & bit ? 256 : 0)), y = out->oam[idx] >> 8;
    int nx = (2 * x - interpBackX[i] + upX) >> 1, ny = (2 * y - interpBackY[i] + upY) >> 1;
    out->oam[idx] = (uint16_t) ((nx & 0xff) | ((ny & 0xff) << 8));
    out->highOam[idx >> 3] = (uint8_t) ((out->highOam[idx >> 3] & ~bit) | (((nx >> 8) & 1) ? bit : 0));
  }
  bool layers = layersOn;
  interpRendering = true;
  layersOn = true; // para saber de quem é cada pixel
  for(int line = 1; line <= count; line++) {
    if(up & ~interpRow[line - 1]) continue; // sairia igual à de outra passada
    uint8_t* regs = (uint8_t*) out + INTERP_REG_BEGIN;
    memcpy(regs, interpLines[interpCur] + (size_t) line * INTERP_REG_SIZE, INTERP_REG_SIZE);
    for(int i = 0; i < 4; i++) {
      // o plano anda para o lado contrário da rolagem: para cima, a rolagem para baixo
      out->bgLayer[i].hScroll = (uint16_t) (((2 * out->bgLayer[i].hScroll - interpBackBg[line][i][0] + !upX) >> 1) & 0x3ff);
      out->bgLayer[i].vScroll = (uint16_t) (((2 * out->bgLayer[i].vScroll - interpBackBg[line][i][1] + !upY) >> 1) & 0x3ff);
    }
    ppu_renderLine(out, line);
  }
  layersOn = layers;
  interpRendering = false;
  return out;
}

const uint8_t* ppu_interp_layer_map(void) {
  return layerMap;
}
