/* level.c -- clearing the screen and preparing a level. */
#include "cr_frontend.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_showcase.h"
#include "cr_screen.h"

#include <string.h>

static void fill(cr_machine *m, uint16_t at, int n, uint8_t value)
{
    while (n--)
        cr_write(m, at++, value);
}

/* 0D50: blank the playfield, clear the object table, write GAME OVER. */
void cr_clear_screen(cr_machine *m)
{
    fill(m, 0x4040, 0x7f + 3 * 256, 0x40);
    fill(m, 0x4440, 0x7f + 3 * 256, 0x03);
    memset(&RAM(m, 0x4fb0), 0, 0x50);
    cr_draw_game_over(m);
    cr_draw_level_icons(m);
}

/* 2344: blank both ends of the bottom strip and the column of the icons. */
static void clear_icon_area(cr_machine *m)
{
    uint8_t blank;

    fill(m, 0x4000, 16, 0x40);
    fill(m, 0x4020, 16, 0x40);
    cr_write(m, 0x405f, 0x40);
    blank = cr_read(m, 0x419b);
    for (int i = 1; i <= 11; i++)
        cr_write(m, (uint16_t)(0x405f + i * 0x20), blank);
}

/* 2238: one icon per level played, six at most (one and its number in the
 * extra mode). */
void cr_draw_level_icons(cr_machine *m)
{
    uint8_t level, n;
    uint16_t bottom = 0x4022, top = 0x4002, column = 0x405f, colors;

    clear_icon_area(m);
    level = RAM(m, R_LEVEL_ICONS);
    if (level == 0)
        return;
    n = level < 6 ? level : 6;
    if (m->extra_boards && n > CR_EXTRA_LEVEL_ICONS)    /* port          */
        n = CR_EXTRA_LEVEL_ICONS;

    for (int i = 0; i < n; i++) {
        cr_write(m, bottom++, 0xc2);
        cr_write(m, bottom++, 0xc3);
        cr_write(m, top++, 0xc4);
        cr_write(m, top++, 0xc5);
        cr_write(m, column, 0xc6);
        column += 0x20;
        cr_write(m, column, 0xc7);
        column += 0x20;
    }

    colors = (uint16_t)(0x229c + (level < 0x13 ? level : 0x13));
    bottom = 0x4422;
    top = 0x4402;
    for (int i = 0; i < n; i++) {
        uint8_t c = cr_read(m, colors++);
        cr_write(m, bottom++, c);
        cr_write(m, bottom++, c);
        cr_write(m, top++, c);
        cr_write(m, top++, c);
    }

    if (m->extra_boards) {      /* port: the number of levels finished     */
        uint16_t at = 0x4004;                   /* left of the icon      */
        uint8_t digits[3] = {(uint8_t)(level % 10), (uint8_t)(level / 10 % 10),
                             (uint8_t)(level / 100)};

        for (int i = 0; i < cr_level_digits(level); i++, at++) {
            cr_write(m, at, digits[i]);         /* the game's own digits */
            cr_write(m, (uint16_t)(at + 0x400), 0x43);
        }
    }
}

/* 1000/1029 */
void cr_draw_roller_bays(cr_machine *m)
{
    cr_fill_constant(m, 0x416a, 0x1d, 0x3f, 3);
    cr_fill_constant(m, 0x424a, 0x1d, 0x3f, 3);
    fill(m, 0x41ca, 3, 0x3e);
    fill(m, 0x422a, 3, 0x3d);
    cr_fill_constant(m, 0x456a, 0x1d, 0x1a, 4);
    cr_fill_constant(m, 0x462a, 0x1d, 0x1a, 4);
}

/* 21AC: a tamper check left from the protection, then the spare lives. */
void cr_draw_lives(cr_machine *m)
{
    uint16_t at, a, b;
    uint8_t spare;

    if (RAM(m, R_PROGRESS) >= 0x20 && (m->ram.v.frame_lo & 0x3f) == 0x35) {
        uint8_t ticks = m->ram.v.prot_ticks;

        if (RAM(m, R_TAMPER) != ticks) {
            RAM(m, R_TAMPER) = ticks;
            RAM(m, R_TAMPER + 1) = 0;
        } else {
            /* the counter has stopped: the original corrupts the game mode
             * once this has happened 256 times */
            if (++RAM(m, R_TAMPER + 1) != 0)
                return;
            RAM(m, R_MODE) = ticks;
            RAM(m, R_TAMPER + 1) = ticks;
            RAM(m, R_TAMPER + 2) = 0;
        }
    }

    fill(m, 0x4012, 12, 0x40);
    at = 0x425f;
    for (int i = 0; i < 12; i++, at += 0x20)
        cr_write(m, at, i < 7 ? 0xf7 : 0x40);

    spare = (uint8_t)(RAM(m, (RAM(m, R_MODE) & 0x04) ? R_P2_LIVES : R_P1_LIVES) - 1);
    if (spare == 0 || (spare & 0x80))
        return;
    if (spare > 6)
        spare = 6;

    a = 0x401d;
    b = 0x43bf;
    for (int i = 0; i < spare; i++) {
        cr_write(m, a--, 0xc8);
        cr_write(m, a--, 0xc9);
        cr_write(m, b, 0xca);
        b -= 0x20;
        cr_write(m, b, 0xcb);
        b -= 0x20;
    }
    a = 0x47bf;
    b = 0x441d;
    for (int i = 0; i < spare; i++) {
        cr_write(m, a, 0x01);
        a -= 0x20;
        cr_write(m, a, 0x01);
        a -= 0x20;
        cr_write(m, b--, 0x01);
        cr_write(m, b--, 0x01);
    }
}

/* 2C5A */
void cr_reset_objects(cr_machine *m)
{
    cr_copy_block(m, 0x2c5d);
    cr_copy_block(m, 0x2c6f);
}

/* 39EA */
static void update_level_icons(cr_machine *m)
{
    if (RAM(m, R_MODE) & 3)
        RAM(m, R_LEVEL_ICONS) = RAM(m, R_LEVEL);
}

/* 039F: new game (mode bit 7). */
void cr_level_setup(cr_machine *m)
{
    int playing;

    cr_power_new_game(m);
    cr_fill_color(m, 0x43);
    RAM(m, 0x4ca2) = 0;
    cr_draw_credit_labels(m);
    memset(&RAM(m, 0x4fb0), 0, 0x50);
    memset(&RAM(m, 0x4e80), 0, 0x100);  /* B is left at 0: 256 bytes */
    RAM(m, 0x4c8e) = 0;
    cr_draw_board_base(m);
    cr_draw_roller_bays(m);
    cr_reset_objects(m);
    RAM(m, 0x4fce) = 0x80;
    memset(&RAM(m, R_STATE), 0, 0x40);
    cr_draw_level_icons(m);
    RAM(m, 0x4e0e) = 0x05;

    playing = RAM(m, R_MODE) & 3;
    RAM(m, R_MODE) &= 0x7f;
    if (!playing) {
        cr_draw_game_over(m);
        if (m->extra_boards)                    /* port              */
            cr_showcase_begin(m);
        return;
    }
    cr_showcase_stop(m);                        /* port              */
    memcpy(&RAM(m, R_PLAYER_STATE), &RAM(m, R_STATE), 0x40);    /* 2DB1 */
    memcpy(&RAM(m, R_P2_STATE), &RAM(m, R_STATE), 0x40);        /* 2DB9 */
    RAM(m, R_MODE_TIMER) = 0xc0;
    fill(m, 0x4010, 16, 0x40);
    cr_draw_lives(m);
    update_level_icons(m);
    cr_draw_level_icons(m);
    m->ram.v.music_req = 0x81;
    RAM(m, R_ENTRY) = 0xc7;
    cr_flip_screen(m, 0);

    /* protection check, never true with this ROM set's wiring */
    if ((cr_read(m, IO_DSW2) & 0x30) == 0x10 && (cr_read(m, IO_DSW1) & 0xc0))
        cr_write(m, 0x4e12, 0x30);
}
