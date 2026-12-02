#include "cr_screen.h"
#include "cr_sound.h"

/* 2880: bytes go to dst, dst+$20, ... which on the rotated monitor is a
 * horizontal line running right to left (hence the reversed strings). */
void cr_draw_column(cr_machine *m, uint16_t block)
{
    int n = m->rom[block] ? m->rom[block] : 256;
    uint16_t dst = cr_rom_word(m, (uint16_t)(block + 1));

    for (int i = 0; i < n; i++, dst = (uint16_t)(dst + 0x20))
        cr_write(m, dst, cr_read(m, (uint16_t)(block + 3 + i)));
}

/* 2DE9 */
void cr_copy_block(cr_machine *m, uint16_t block)
{
    int n = m->rom[block] ? m->rom[block] : 256;
    uint16_t dst = cr_rom_word(m, (uint16_t)(block + 1));

    for (int i = 0; i < n; i++)
        cr_write(m, (uint16_t)(dst + i), cr_read(m, (uint16_t)(block + 3 + i)));
}

/* 2895 / 28A7 */
static uint16_t fill_runs(cr_machine *m, uint16_t dst, uint16_t skip,
                          uint8_t value, uint8_t runs, int step)
{
    int len = (uint8_t)(0x20 - (skip & 0xff));

    if (len == 0)
        len = 256;
    do {
        for (int i = 0; i < len; i++) {
            cr_write(m, dst++, value);
            value = (uint8_t)(value + step);
        }
        dst = (uint16_t)(dst + skip);
    } while (--runs);
    return dst;
}

uint16_t cr_fill_sequence(cr_machine *m, uint16_t dst, uint16_t skip,
                          uint8_t first, uint8_t runs)
{
    return fill_runs(m, dst, skip, first, runs, 1);
}

uint16_t cr_fill_constant(cr_machine *m, uint16_t dst, uint16_t skip,
                          uint8_t value, uint8_t runs)
{
    return fill_runs(m, dst, skip, value, runs, 0);
}

void cr_fill_video(cr_machine *m, uint8_t tile)
{
    for (int i = 0; i < 0x400; i++)
        m->vram[i] = tile;
}

void cr_fill_color(cr_machine *m, uint8_t color)
{
    for (int i = 0; i < 0x400; i++)
        m->cram[i] = color;
}

void cr_flip_screen(cr_machine *m, int on)
{
    m->latch[CR_LATCH_FLIP] = on ? 1 : 0;
}

void cr_draw_hiscore_label(cr_machine *m)
{
    cr_copy_block(m, 0x2e4f);               /* "HI SCORE" */
}

void cr_draw_credit_labels(cr_machine *m)
{
    cr_copy_block(m, 0x2e2d);               /* "CREDIT" */
    cr_draw_hiscore_label(m);
    cr_copy_block(m, 0x2e3c);               /* player 1 "UP" */
    cr_copy_block(m, 0x2e45);               /* player 2 "UP" */
}

/* 241B: "GAME OVER" on the bottom row. */
void cr_draw_game_over(cr_machine *m)
{
    for (int i = 0; i < 10; i++)
        cr_write(m, (uint16_t)(0x401d - i), m->rom[0x2435 + i]);
    for (int i = 0; i < 10; i++)
        cr_write(m, (uint16_t)(0x4414 + i), 0x03);
}

/* 2F42: give every cell from 4440 to 47BF colour 3, keeping the top bits. */
void cr_recolor_playfield(cr_machine *m)
{
    for (uint16_t a = 0x4440; a != 0x47c0; a++)
        cr_write(m, a, (uint8_t)((cr_read(m, a) & 0xe0) | 0x03));
}

/* ------------------------------------------------------------------ board  */

/* 2ADA: add one to a packed-BCD number; `top` is the address just above it. */
static uint16_t bcd_increment(cr_machine *m, uint16_t top, int bytes)
{
    int carry = 1;

    while (bytes--) {
        uint8_t v = cr_read(m, --top);
        int c = carry;
        int half = (v & 0x0f) + c > 0x0f;
        unsigned sum = (unsigned)v + c;

        carry = sum > 0xff;
        cr_write(m, top, cr_daa((uint8_t)sum, &carry, half, 0));
    }
    return top;
}

/* 2AC3: the paint counter. Every fourth unit adds one to the counter at 4E03
 * and to the score at 4E00-4E02, and requests a sound. */
void cr_add_paint(cr_machine *m, uint8_t cells)
{
    uint8_t v = (uint8_t)(cr_read(m, 0x4e05) + cells);

    if (v >= 4) {
        v = (uint8_t)(v - 4);
        cr_write(m, 0x4e05, v);
        bcd_increment(m, bcd_increment(m, 0x4e05, 2), 3);
        cr_sfx_b_start_82(m);
        return;
    }
    cr_write(m, 0x4e05, v);
}

void cr_count_painted_cell(cr_machine *m)
{
    cr_add_paint(m, 1);
}

/* 2F0F: before overwriting a cell, count it if it still holds tile CC-CF. */
static void put_over_cell(cr_machine *m, uint16_t at, uint8_t tile)
{
    uint8_t old = cr_read(m, at);

    if (old >= 0xcc && old <= 0xcf)
        cr_count_painted_cell(m);
    cr_write(m, at, tile);
}

static void place_pair(cr_machine *m, uint16_t at, uint16_t step,
                       uint8_t first, uint8_t second)
{
    put_over_cell(m, at, first);
    put_over_cell(m, (uint16_t)(at + step), second);
}

void cr_place_bay_a(cr_machine *m) { place_pair(m, 0x4294, 0x01, 0xde, 0xdf); }
void cr_place_bay_b(cr_machine *m) { place_pair(m, 0x4174, 0x01, 0xdc, 0xdd); }
void cr_place_bay_c(cr_machine *m) { place_pair(m, 0x41f0, 0x20, 0xda, 0xdb); }
void cr_place_bay_d(cr_machine *m) { place_pair(m, 0x41e7, 0x20, 0xd8, 0xd9); }

/* 2E6F: the playfield is stored as one nibble per cell (tiles F0-FF). */
void cr_draw_board_base(cr_machine *m)
{
    uint16_t dst = 0x4040;

    for (int i = 0; i < 448; i++) {
        uint8_t b = m->rom[0x3000 + i];
        cr_write(m, dst++, (uint8_t)(cr_swap_nibbles(b) | 0xf0));
        cr_write(m, dst++, (uint8_t)(b | 0xf0));
    }
    cr_copy_block(m, 0x2e8c);
    cr_copy_block(m, 0x2e9c);
    cr_write(m, 0x4048, 0xd2);
    cr_write(m, 0x4054, 0xd2);
    cr_write(m, 0x4061, 0xd2);
    cr_write(m, 0x41e0, 0xd2);
    cr_place_bay_c(m);
    cr_draw_column(m, 0x2ebd);
    cr_draw_column(m, 0x2ecd);
    cr_place_bay_a(m);                      /* the original falls into 2EDA */
}
