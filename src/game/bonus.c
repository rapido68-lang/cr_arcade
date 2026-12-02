/* bonus.c -- four 2x2 holes that open on painted floor; walking into one moves
 * the player to the top of the board. Bit 7 of each flag at 4E1E-4E21 means
 * "open", the rest counts how often it opened. */
#include "cr_play.h"
#include "cr_ramdefs.h"

#define R_HOLES 0x4e1e

static const uint16_t hole_cell[4] = {0x42a8, 0x4128, 0x42b1, 0x4131};

static void put_block(cr_machine *m, uint16_t at, uint8_t a, uint8_t b,
                      uint8_t c, uint8_t d)
{
    cr_write(m, at, a);
    cr_write(m, (uint16_t)(at + 1), b);
    cr_write(m, (uint16_t)(at + 0x20), c);
    cr_write(m, (uint16_t)(at + 0x21), d);
}

static void draw_hole(cr_machine *m, uint16_t at)      /* 3B7F */
{
    put_block(m, at, 0xbe, 0xbf, 0xc0, 0xc1);
}

static void erase_hole(cr_machine *m, uint16_t at)     /* 3C01 */
{
    put_block(m, at, 0xff, 0xff, 0xff, 0xff);
}

void cr_bonus_erase(cr_machine *m)
{
    for (int i = 0; i < 4; i++)
        if (RAM(m, R_HOLES + i) & 0x80)
            erase_hole(m, hole_cell[i]);
}

void cr_bonus_redraw(cr_machine *m)
{
    for (int i = 0; i < 4; i++)
        if (RAM(m, R_HOLES + i) & 0x80)
            draw_hole(m, hole_cell[i]);
}

void cr_bonus_close(cr_machine *m)
{
    cr_bonus_erase(m);
    for (int i = 0; i < 4; i++)
        RAM(m, R_HOLES + i) &= 0x7f;
}

/* all four cells of the block equal the same painted colour */
static int block_painted(const cr_machine *m, uint16_t color_at)
{
    uint8_t c = cr_read(m, color_at) & 0x1f;

    return (c == 2 || c == 4 || c == 6)
        && (cr_read(m, (uint16_t)(color_at + 0x01)) & 0x1f) == c
        && (cr_read(m, (uint16_t)(color_at + 0x21)) & 0x1f) == c
        && (cr_read(m, (uint16_t)(color_at + 0x20)) & 0x1f) == c;
}

/* 3B4A: every 128 frames one hole, chosen at random, may open. */
void cr_bonus_open(cr_machine *m)
{
    uint16_t at, flag;
    uint8_t pick, opened;

    if ((m->ram.v.frame_lo & 0x7f) != 0x75)
        return;
    /* the original adds two leftover registers, constant at this point */
    pick = (uint8_t)(cr_random(m) + 0x87 + 0xd4) & 3;
    flag = (uint16_t)(R_HOLES + pick);
    at = hole_cell[pick];
    if (RAM(m, flag) & 0x80)
        return;
    opened = RAM(m, flag);
    if (opened >= 0x10)
        return;
    if ((cr_read(m, at) & cr_read(m, (uint16_t)(at + 1))
         & cr_read(m, (uint16_t)(at + 0x20))
         & cr_read(m, (uint16_t)(at + 0x21))) != 0xff)
        return;
    if (!block_painted(m, (uint16_t)(at + 0x400)))
        return;
    cr_bonus_close(m);                          /* only one at a time */
    RAM(m, flag) = (uint8_t)((RAM(m, flag) + 1) | 0x80);
    draw_hole(m, at);
}

/* 3C17 */
void cr_bonus_enter(cr_machine *m)
{
    static const struct { uint8_t x, y; } where[4] = {
        {0xb8, 0xc0}, {0x58, 0xc0}, {0xb8, 0x78}, {0x58, 0x78},
    };

    for (int i = 0; i < 4; i++) {
        if (RAM(m, 0x4fe4) != where[i].x || RAM(m, 0x4fe5) != where[i].y)
            continue;
        if (!(RAM(m, R_HOLES + i) & 0x80))
            return;
        RAM(m, R_HOLES + i) &= 0x7f;
        erase_hole(m, hole_cell[i]);
        RAM(m, 0x4fe4) = 0x88;
        RAM(m, 0x4fe5) = 0x18;
        return;
    }
}
