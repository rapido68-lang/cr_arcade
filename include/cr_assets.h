/* cr_assets.h -- data produced by tools/extract_assets (assets/gfx.dat). */
#ifndef CR_ASSETS_H
#define CR_ASSETS_H

#include <stdint.h>
#include "cr_machine.h"

#define CR_NUM_TILES   256
#define CR_NUM_SPRITES 64
#define CR_NUM_WAVES   8

typedef struct {
    uint8_t palette[16][3];                 /* RGB                       */
    uint8_t clut[256];                      /* colour code * 4 + pen     */
    uint8_t tiles[CR_NUM_TILES][8 * 8];     /* pens 0..3, upright        */
    uint8_t sprites[CR_NUM_SPRITES][16 * 16];
    uint8_t waves[CR_NUM_WAVES][32];        /* 4-bit samples             */
    uint8_t program[CR_ROM_SIZE];           /* data tables of the game   */
} cr_assets;

/* Returns 0 on success. */
int cr_assets_load(cr_assets *a, const char *path);

#endif
