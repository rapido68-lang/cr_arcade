/* gallery.c -- shows the ROM graphics and plays the sounds on demand. */
#include "cr_gallery.h"

#include <string.h>

#include "cr_platform.h"
#include "cr_screen.h"
#include "cr_sound.h"

void cr_gallery_build(cr_machine *m, enum cr_view view)
{
    cr_fill_video(m, 0x40);                     /* 0x40 = blank tile     */
    memset(m->spr_xy, 0, sizeof m->spr_xy);
    memset(&m->ram.b[0x3f0], 0, 16);

    if (view == CR_VIEW_BOARD) {
        cr_fill_color(m, 0x43);                 /* as the ROM does at 039F */
        cr_draw_credit_labels(m);
        cr_draw_board_base(m);
        return;
    }
    cr_fill_color(m, 0x01);
    cr_draw_hiscore_label(m);
    cr_draw_column(m, 0x0cc2);                  /* "CRUSH ROLLER"        */
    if (view == CR_VIEW_TILES)
        for (int t = 0; t < 256; t++) {         /* 16 x 16 grid          */
            int x = 6 + t % 16, y = 14 + t / 16;
            m->vram[0x40 + (27 - x) * 32 + (y - 2)] = (uint8_t)t;
        }
}

/* The sprite sheet does not fit in the 8 hardware sprites. */
static void overlay_sprites(const cr_assets *a, uint32_t *fb)
{
    for (int s = 0; s < CR_NUM_SPRITES; s++) {
        int ox = 40 + (s % 8) * 18, oy = 112 + (s / 8) * 18;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) {
                int index = a->clut[4 + a->sprites[s][y * 16 + x]] & 15;
                const uint8_t *p = a->palette[index];
                if (index)
                    fb[(oy + y) * CR_SCREEN_W + ox + x] =
                        0xff000000u | (p[0] << 16) | (p[1] << 8) | p[2];
            }
    }
}

void cr_gallery_render(const cr_machine *m, const cr_assets *a,
                       enum cr_view view, uint32_t *fb)
{
    cr_video_render(m, a, fb);
    if (view == CR_VIEW_SPRITES)
        overlay_sprites(a, fb);
}

void cr_gallery_key(cr_machine *m, enum cr_view *view, int key)
{
    static const struct { int key; void (*start)(cr_machine *); } sfx[] = {
        {'q', cr_sfx_a_start_81}, {'w', cr_sfx_a_start_82},
        {'e', cr_sfx_a_start_85}, {'r', cr_sfx_b_start_81},
        {'t', cr_sfx_b_start_82}, {'y', cr_sfx_c_start},
    };

    if (key >= '1' && key <= '3') {
        cr_music_start(m, key - '0');
    } else if (key == ' ') {
        m->ram.v.music_req = m->ram.v.sfx_a_req = 0;
        m->ram.v.sfx_b_req = m->ram.v.sfx_c_req = 0;
    } else if (key == 'v') {
        *view = (enum cr_view)((*view + 1) % CR_VIEW_COUNT);
        cr_gallery_build(m, *view);
    } else {
        /* effects only play while no tune owns the sound chip */
        for (size_t i = 0; i < sizeof sfx / sizeof sfx[0]; i++)
            if (sfx[i].key == key) {
                m->ram.v.music_req = 0;
                sfx[i].start(m);
            }
    }
}
