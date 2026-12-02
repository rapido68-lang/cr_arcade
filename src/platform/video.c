#include "cr_platform.h"

static uint32_t rgb(const cr_assets *a, int index)
{
    const uint8_t *p = a->palette[index & 15];
    return 0xff000000u | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

/* Video RAM offset of the tile at upright column x (0..27), row y (0..35).
 * Rows 0-1 and 34-35 are the horizontal status strips; the rest is stored
 * column by column, right to left. */
static int tile_offset(int x, int y)
{
    if (y < 2)
        return 0x3c0 + y * 32 + (29 - x);
    if (y >= 34)
        return (y - 34) * 32 + (29 - x);
    return 0x40 + (27 - x) * 32 + (y - 2);
}

static void draw_tiles(const cr_machine *m, const cr_assets *a, uint32_t *fb)
{
    for (int ty = 0; ty < 36; ty++)
        for (int tx = 0; tx < 28; tx++) {
            int o = tile_offset(tx, ty);
            const uint8_t *pix = a->tiles[m->vram[o]];
            const uint8_t *pal = &a->clut[(m->cram[o] & 0x1f) * 4];

            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++) {
                    int at = (ty * 8 + y) * CR_SCREEN_W + tx * 8 + x;
                    /* flip latch: the tile layer turns 180 degrees; the game
                     * itself mirrors the sprite coordinates */
                    if (m->latch[CR_LATCH_FLIP])
                        at = CR_SCREEN_W * CR_SCREEN_H - 1 - at;
                    fb[at] = rgb(a, pal[pix[y * 8 + x]]);
                }
        }
}

/* Eight sprites: shape and colour at 4FF0, coordinates at 5060. Sprite 0 has
 * the highest priority; colour index 0 is transparent. */
static void draw_sprites(const cr_machine *m, const cr_assets *a, uint32_t *fb)
{
    for (int n = 7; n >= 0; n--) {
        uint8_t shape = m->ram.b[0x3f0 + n * 2];
        uint8_t color = m->ram.b[0x3f0 + n * 2 + 1] & 0x1f;
        int sx = 239 - m->spr_xy[n * 2];
        int sy = 272 - m->spr_xy[n * 2 + 1];
        int flip_h = shape & 2, flip_v = shape & 1;
        const uint8_t *pix = a->sprites[shape >> 2];

        if (n <= 2)
            sx -= 1;                    /* offset quirk of the board     */
        if (cr_power_draw_sprite(m, a, fb, n, sx, sy))
            continue;
        for (int y = 0; y < 16; y++) {
            int py = sy + y;
            if (py < 16 || py >= CR_SCREEN_H - 16)
                continue;
            for (int x = 0; x < 16; x++) {
                int px = sx + x;
                int pen = pix[(flip_v ? 15 - y : y) * 16 + (flip_h ? 15 - x : x)];
                int index = a->clut[color * 4 + pen] & 15;
                if (index && px >= 0 && px < CR_SCREEN_W)
                    fb[py * CR_SCREEN_W + px] = rgb(a, index);
            }
        }
    }
}

void cr_video_render(const cr_machine *m, const cr_assets *a,
                     uint32_t fb[CR_SCREEN_W * CR_SCREEN_H])
{
    draw_tiles(m, a, fb);
    cr_power_draw_item(m, a, fb);
    draw_sprites(m, a, fb);
    cr_power_draw_effects(m, a, fb);
}
