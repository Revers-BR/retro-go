#pragma once
// Controle virtual (tela retrato 240x320). Fonte unica de verdade da geometria:
// usada pelo overlay de video (ili9341.h) e pela leitura do touch (rg_input.c).
//
//   MENU (topo direito)
//                                              (A)
//                                       (B)
//   (D-PAD)            SELECT START
//
// O FT6336U funde dois dedos que estao na mesma linha (so reporta 1 ponto). Por isso A/B ficam
// bem acima do D-pad: a combinacao mais comum (direcao + acao) tem os dedos em alturas diferentes.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Teclas pressionadas no momento (escrito por rg_input.c, lido pelo overlay para dar feedback visual)
extern volatile uint32_t rg_touch_pressed;

// Margem extra (px) em volta dos botoes, para tolerar dedos imprecisos
#ifndef RG_TOUCH_SLOP
#define RG_TOUCH_SLOP 6
#endif

// D-pad: area circular unica; a direcao vem do angulo (permite diagonais)
#define TL_DPAD_CX      54
#define TL_DPAD_CY      276
#define TL_DPAD_R       48      // raio externo da area sensivel
#define TL_DPAD_DEAD    10      // zona morta no centro
#define TL_DPAD_ARM_W   24      // desenho: largura do braco da cruz
#define TL_DPAD_ARM_L   44      // desenho: comprimento do centro ate a ponta

// Botoes de acao (circulares)
#define TL_A_CX         206
#define TL_A_CY         184
#define TL_B_CX         146
#define TL_B_CY         218
#define TL_ACTION_R     26      // raio desenhado
#define TL_ACTION_SLOP  12      // folga de acerto: com 2 dedos o FT6336 desloca o 2o ponto ate ~30 px,
                                // entao a area e grande e o botao mais proximo vence

// Botoes retangulares pequenos
typedef struct { int16_t x, y, w, h; uint32_t key; const char *label; } tl_pill_t;
#define TL_PILLS(X)                                              \
    X( 74, 300, 48, 16, RG_KEY_SELECT, "SELECT")                 \
    X(126, 300, 48, 16, RG_KEY_START,  "START")                  \
    X(184,   2, 52, 18, RG_KEY_MENU,   "MENU")

static const tl_pill_t tl_pills[] = {
#define TL_PILL_ITEM(x, y, w, h, key, label) {x, y, w, h, key, label},
    TL_PILLS(TL_PILL_ITEM)
#undef TL_PILL_ITEM
};
#define TL_PILL_COUNT (sizeof(tl_pills) / sizeof(tl_pills[0]))

static inline int tl_abs(int v) { return v < 0 ? -v : v; }

// Teclas acionadas por um ponto de toque
static inline uint32_t tl_hit(int x, int y)
{
    uint32_t keys = 0;

    int dx = x - TL_DPAD_CX, dy = y - TL_DPAD_CY;
    int d2 = dx * dx + dy * dy;
    if (d2 <= TL_DPAD_R * TL_DPAD_R && d2 >= TL_DPAD_DEAD * TL_DPAD_DEAD)
    {
        int ax = tl_abs(dx), ay = tl_abs(dy);
        // Direcao pura ate ~31 graus do eixo; diagonal so na faixa estreita entre 31 e 59 graus
        if (ax * 5 >= ay * 3) keys |= dx > 0 ? RG_KEY_RIGHT : RG_KEY_LEFT;
        if (ay * 5 >= ax * 3) keys |= dy > 0 ? RG_KEY_DOWN : RG_KEY_UP;
    }

    // A/B: um dedo aciona no maximo um deles (o mais proximo), mesmo se as areas de acerto se tocarem
    const int ar = TL_ACTION_R + TL_ACTION_SLOP;
    int da = (x - TL_A_CX) * (x - TL_A_CX) + (y - TL_A_CY) * (y - TL_A_CY);
    int db = (x - TL_B_CX) * (x - TL_B_CX) + (y - TL_B_CY) * (y - TL_B_CY);
    if (da <= ar * ar && da <= db) keys |= RG_KEY_A;
    else if (db <= ar * ar) keys |= RG_KEY_B;

    for (size_t i = 0; i < TL_PILL_COUNT; ++i)
    {
        const tl_pill_t *p = &tl_pills[i];
        if (x >= p->x - RG_TOUCH_SLOP && x < p->x + p->w + RG_TOUCH_SLOP &&
            y >= p->y - RG_TOUCH_SLOP && y < p->y + p->h + RG_TOUCH_SLOP)
            keys |= p->key;
    }
    return keys;
}

// Fonte 5x7 minima (so as letras usadas nos rotulos). Cada linha = 5 bits, bit 4 = coluna da esquerda.
static inline const uint8_t *tl_glyph(char c)
{
    static const uint8_t G[][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // A
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // B
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // C
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // E
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // L
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // M
        {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, // N
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // R
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // S
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // T
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // U
    };
    switch (c)
    {
    case 'A': return G[0];  case 'B': return G[1];  case 'C': return G[2];
    case 'E': return G[3];  case 'L': return G[4];  case 'M': return G[5];
    case 'N': return G[6];  case 'R': return G[7];  case 'S': return G[8];
    case 'T': return G[9];  case 'U': return G[10];
    default:  return 0;
    }
}
