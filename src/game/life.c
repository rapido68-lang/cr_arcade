/* life.c -- starting a life, changing players, and moving to the next level.
 *
 * When two players alternate, the board of the one who waits is remembered as
 * a compact list of its footprints at 4E80 (inside that player's state). */
#include "cr_boards.h"
#include "cr_frontend.h"
#include "cr_play.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_showcase.h"
#include "cr_screen.h"
#include "cr_sound.h"
#include "cr_system.h"
#include "objects.h"

#include <string.h>

#define R_PRINT_LIST    0x4e80      /* footprints of the current board     */
#define R_PRINT_COPY    0x4f00

static void clear_objects(cr_machine *m)
{
    memset(&RAM(m, 0x4fb0), 0, 0x50);
}

static void save_state(cr_machine *m, uint16_t to)      /* 2DB1 / 2DB9 */
{
    memmove(&RAM(m, to), &RAM(m, R_STATE), 0x40);
}

static void load_state(cr_machine *m, uint16_t from)    /* 2DA1 / 2DA9 */
{
    memmove(&RAM(m, R_STATE), &RAM(m, from), 0x40);
}

/* ------------------------------------------------------- footprint lists   */

/* 2481: record every footprint and remove it from the screen. Each entry packs
 * the row (5 bits) and the tile's position in the table at 24CD modulo 8;
 * a zero ends a column. */
static void collect_footprints(cr_machine *m)
{
    uint16_t list = R_PRINT_LIST;

    for (uint16_t at = 0x4060; at != 0x43bf; ) {
        uint8_t t = cr_read(m, at);

        if (is_footprint(t)) {
            uint8_t c = cr_read(m, (uint16_t)(at + 0x400)) & 0x1f;
            if (c == 6 || c == 2 || c == 4 || c == 3) {         /* 24FD */
                int index = 0;
                cr_write(m, at, 0xff);
                while (m->rom[0x24cd + index] != t)             /* 24B5 */
                    index++;
                uint8_t entry = (uint8_t)((at & 0x1f) | ((index & 7) << 5));
                /* A bug of the original, kept in the classic game: a print on
                 * the top row can pack to 0, the mark that ends a column, and
                 * every later print comes back one column off. The extra mode
                 * stores the next tile of the set instead. */
                if (entry == 0 && m->extra_boards)
                    entry = 0x20;
                cr_write(m, list++, entry);
            }
        }
        at++;
        if ((at & 0x1f) == 0)
            cr_write(m, list++, 0);
    }
    cr_write(m, list++, 0);
    cr_write(m, list, 0);
}

/* 259B: footprints and marker tiles are remembered in the colour byte. */
static uint8_t pack_color(cr_machine *m, uint16_t at, uint8_t tile, uint8_t color)
{
    uint8_t c = color & 0x1f;

    if (tile >= 0xcc && tile <= 0xcf) {
        cr_write(m, at, 0xff);
        return (uint8_t)(0xe0 - (tile - 0xcc) * 0x20);
    }
    if (c == 6 || c == 2 || c == 4)
        return 0x60;
    return c == 3 ? 0x40 : 0x00;
}

/* 25C9: restore what the incoming player's colour byte remembers. */
static void unpack_color(cr_machine *m, uint16_t at, uint16_t color_at, int code)
{
    uint8_t color;

    if (code == 2) {                            /* unpainted floor */
        color = cr_read(m, color_at);
        cr_write(m, color_at, (uint8_t)((color & 0xe0) | 0x03));
        return;
    }
    if (code != 3)
        cr_write(m, at, code == 4 ? 0xcf : code == 5 ? 0xce
                      : code == 6 ? 0xcd : 0xcc);
    color = cr_read(m, color_at);
    cr_write(m, color_at, (uint8_t)((color & 0xe0) | RAM(m, 0x4e19)));
}

/* 254F: exchange the painted state of every cell. */
static void swap_paint_state(cr_machine *m)
{
    for (uint16_t at = 0x4040; at != 0x43bf; at++) {
        uint16_t color_at = (uint16_t)(at + 0x400);
        uint8_t old = cr_read(m, color_at);
        uint8_t tile = cr_read(m, at);
        uint8_t next = old & 0x1f;
        int listed = 0;

        for (int i = 0; i < m->rom[0x258d]; i++)        /* 2584 */
            listed |= m->rom[0x258e + i] == tile;
        if (listed)
            next |= pack_color(m, at, tile, old);
        cr_write(m, color_at, next);
        if (old & 0xe0)
            unpack_color(m, at, color_at, old >> 5);
    }
}

/* 250B: put the incoming player's footprints back. */
static void restore_footprints(cr_machine *m)
{
    uint16_t list = R_PRINT_COPY;
    uint16_t at = 0x4060;
    uint8_t column = 0x60;

    do {
        uint8_t entry = cr_read(m, list);

        if (entry == 0) {
            at = (uint16_t)(((at & 0xff00) | column) + 0x20);
            column = (uint8_t)at;
        } else {
            at = (uint16_t)((at & 0xffe0) | (entry & 0x1f));
            /* 2536: the tile set depends on the level */
            cr_write(m, at, m->rom[0x24cd + (RAM(m, R_LEVEL) % 6) * 8
                                   + (cr_read(m, list) >> 5)]);
        }
        list++;
    } while ((at >> 8) != 0x43 || (at & 0xff) < 0xbf);
}

/* 246C */
static void swap_boards(cr_machine *m)
{
    memmove(&RAM(m, R_PRINT_COPY), &RAM(m, R_PRINT_LIST), 0x80);
    collect_footprints(m);
    swap_paint_state(m);
    cr_board_apply(m);          /* the other player may be on another board */
    restore_footprints(m);
}

/* 25F1: note which bridge rollers are parked and take them off the board. */
static void lift_bridge_rollers(cr_machine *m)
{
    if (cr_read(m, 0x41e7) == 0xd8) {
        RAM(m, 0x4e14) |= 0x02;
        cr_write(m, 0x41e7, 0xff);
        cr_write(m, 0x4207, 0xff);
    } else {
        RAM(m, 0x4e14) &= (uint8_t)~0x02;
        cr_write(m, 0x41f0, 0xff);
        cr_write(m, 0x4210, 0xff);
    }
    if (cr_read(m, 0x4174) == 0xdc) {
        RAM(m, 0x4e14) |= 0x01;
        cr_write(m, 0x4174, 0xff);
        cr_write(m, 0x4175, 0xff);
    } else {
        RAM(m, 0x4e14) &= (uint8_t)~0x01;
        cr_write(m, 0x4294, 0xff);
        cr_write(m, 0x4295, 0xff);
    }
}

/* 2627: park them where the incoming player left them. */
static void park_bridge_rollers(cr_machine *m)
{
    if (RAM(m, 0x4e14) & 0x01) cr_place_bay_b(m);
    else                       cr_place_bay_a(m);
    if (RAM(m, 0x4e14) & 0x02) cr_place_bay_d(m);
    else                       cr_place_bay_c(m);
}

/* ------------------------------------------------------------- new life    */

static void change_player(cr_machine *m, uint8_t mode, int from_second)
{
    cr_bonus_erase(m);
    lift_bridge_rollers(m);
    if (!from_second) {
        save_state(m, R_PLAYER_STATE);
        load_state(m, R_P2_STATE);
    } else {
        save_state(m, R_P2_STATE);
        load_state(m, R_PLAYER_STATE);
    }
    RAM(m, R_MODE) = mode ^ 0x04;
    swap_boards(m);
    park_bridge_rollers(m);
    cr_bonus_redraw(m);
}

/* Take a life from whoever was playing. Returns 0 when nobody is left. */
static int next_turn(cr_machine *m, uint8_t mode)
{
    int second = (mode & 0x04) != 0;
    uint16_t lives = second ? R_P2_LIVES : R_P1_LIVES;
    uint8_t mine = second ? 0x02 : 0x01, other = second ? 0x01 : 0x02;

    if (--RAM(m, lives) == 0) {
        mode &= (uint8_t)~mine;
        if (!(mode & other)) {
            save_state(m, second ? R_P2_STATE : R_PLAYER_STATE);
            RAM(m, R_MODE) = mode;              /* completed by the caller */
            return 0;
        }
        change_player(m, mode, second);
    } else if (mode & other) {
        change_player(m, mode, second);
    } else {
        RAM(m, R_MODE) = mode;
    }
    return 1;
}

/* 047F */
void cr_life_start(cr_machine *m)
{
    int playing;

    cr_power_reset(m);
    RAM(m, R_MODE) &= (uint8_t)~0x40;
    playing = RAM(m, R_MODE) & 3;
    if (playing) {
        clear_objects(m);
        if (RAM(m, 0x4e07) != 0) {
            /* keep the pursuer only if enough footprints were left */
            uint8_t v = RAM(m, 0x4e07);
            if (!ends_match(v))
                RAM(m, 0x4e07) = RAM(m, 0x4e12) >= 0x20 ? 0xff : 0x00;
        }
        playing = next_turn(m, RAM(m, R_MODE));
    }

    if (!playing) {                             /* 04DE: back to the demo */
        m->latch[CR_LATCH_SOUND] = 0;
        m->ram.v.music_req = 0;
        RAM(m, R_MODE) = (uint8_t)((RAM(m, R_MODE) | 0x08) & ~0x04);
        cr_flip_screen(m, 0);
        RAM(m, R_ATTRACT) = 0x81;
        cr_showcase_stop(m);                    /* port              */
    } else {
        cr_reset_objects(m);
        if (cr_read(m, IO_IN0) & 0x10)          /* cocktail cabinet */
            cr_flip_screen(m, RAM(m, R_MODE) & 0x04);
        else
            cr_flip_screen(m, 0);
        m->ram.v.music_req = 0x81;
    }

    RAM(m, R_MODE_TIMER) = 0x8f;
    if (RAM(m, R_MODE) & 3)                     /* 39EA */
        RAM(m, R_LEVEL_ICONS) = RAM(m, R_LEVEL);
    cr_draw_level_icons(m);
    cr_draw_lives(m);
    cr_fill_constant(m, 0x456a, 0x1d, 0x1a, 4); /* 1029 */
    cr_fill_constant(m, 0x462a, 0x1d, 0x1a, 4);
    RAM(m, 0x4fce) = 0x80;
}

/* ------------------------------------------------------------- next level  */

/* How long the dissolve takes is part of the game: the tune of a finished
 * level plays meanwhile. The original has no timer for it, it is just slow, so
 * the Z80 clock cycles ("T states") of the paths taken are added up and a video
 * frame goes by each time they fill one. A frame has 50688 of them, of which
 * the video interrupt uses 8314 on average. */
#define T_PER_FRAME     (50688 - 8314)
#define T_DELAY         1794        /* the pause loop at 1305              */

static void spend(cr_machine *m, long *t, int states)
{
    *t += states;
    while (*t >= T_PER_FRAME) {
        *t -= T_PER_FRAME;
        cr_wait_frame(m);
    }
}

/* 131F: subtract D5 and count down twice, returning early on zero. */
static uint8_t countdown(uint8_t a, int *states)
{
    uint8_t v = (uint8_t)(a - 0xd5);
    int k = 0;

    for (; k < 2 && v != 0; k++)
        v--;
    *states = v == 0 ? 18 + 9 * k : 40;
    return v;
}

/* 12DE: every pass walks the whole board and wears down some cells, picked at
 * random; fewer are spared as the passes go by. */
static void dissolve_pass(cr_machine *m, uint8_t pass, long *t)
{
    for (uint16_t column = 0x4040; column != 0x4060; column++) {
        spend(m, t, 11);
        for (uint16_t at = column; at < 0x4400; at += 0x20) {
            uint8_t r = cr_random(m);
            int carry = r < 0xd5;
            int used, states;
            uint8_t v = countdown(r, &used);
            uint8_t tile;

            states = 11 + 9 + 17 + used + 4 + 4;
            if ((uint8_t)(v + (uint8_t)at + carry) & pass) {
                states += 12;
            } else {
                tile = cr_read(m, at);
                states += 7 + 7 + 7;
                if (tile == 0xff) {
                    cr_write(m, at, 0xd7);
                    states += 7 + 10 + 12 + T_DELAY;
                } else {
                    states += 12 + 7;
                    if (tile == 0xd4) {
                        uint16_t color_at = (uint16_t)(at + 0x400);
                        tile = (uint8_t)((cr_read(m, color_at) & 0xe0) | 0x03);
                        cr_write(m, color_at, tile);
                        states += 7 + 11 + 4 + 7 + 4 + 17 + 38 + 10;
                    } else {
                        states += 12;
                    }
                    countdown(tile, &used);
                    states += 17 + used;
                    if (tile >= 0xd5 && tile <= 0xd7) {
                        cr_write(m, at, (uint8_t)(cr_read(m, at) - 1));
                        states += 7 + 11 + T_DELAY;
                    } else {
                        states += 12;
                    }
                }
            }
            /* on to the next cell of the column */
            states += 10 + 4 + 7 + 4;
            states += (at & 0xff) + 0x20 > 0xff ? 7 + 4 : 12;
            states += 4 + 7 + (at + 0x20 < 0x4400 ? 12 : 7);
            spend(m, t, states);
        }
        spend(m, t, 10 + 6 + 4 + 7 + (column == 0x405f ? 11 : 5 + 12));
    }
}

/* 12C6 */
void cr_dissolve(cr_machine *m)
{
    long t = 0;

    m->ram.v.music_req = 0x82;
    for (uint8_t pass = 0x25; pass != 0; pass--) {
        spend(m, &t, 11 + 10 + 17);
        dissolve_pass(m, pass, &t);
        spend(m, &t, 10 + (pass != 1 ? 13 : 8));
    }
    m->ram.v.music_req = 0x81;
}

/* 239D: a bonus value that doubles with each level, up to 900. */
static void set_level_bonus(cr_machine *m)
{
    uint8_t level = RAM(m, R_LEVEL);
    uint8_t low = 0x05, high = 0x00;

    if (level >= 8) {
        low = 0x00;
        high = 0x09;
    } else {
        while (level--) {
            int carry, carry_high;
            low = cr_bcd_add(low, low, &carry);
            {
                int half = (high & 0x0f) * 2 + carry > 0x0f;
                unsigned sum = high * 2u + carry;
                carry_high = sum > 0xff;
                high = cr_daa((uint8_t)sum, &carry_high, half, 0);
            }
        }
    }
    RAM(m, 0x4e0e) = low;
    RAM(m, 0x4e0f) = high;
}

/* 0424 */
void cr_level_next(cr_machine *m)
{
    RAM(m, R_MODE) &= (uint8_t)~0x20;
    cr_power_reset(m);
    cr_dissolve(m);
    clear_objects(m);
    cr_recolor_playfield(m);
    cr_draw_board_base(m);
    cr_draw_roller_bays(m);
    cr_reset_objects(m);
    memset(&RAM(m, 0x4e03), 0, 3);
    RAM(m, R_LEVEL)++;
    cr_board_apply(m);
    RAM(m, 0x4e07) = RAM(m, 0x4e08) = 0;
    RAM(m, 0x4e10) = RAM(m, 0x4e11) = RAM(m, 0x4e1b) = 0;
    RAM(m, R_MODE_TIMER) = 0xc0;
    if (RAM(m, R_MODE) & 3)                     /* 39EA */
        RAM(m, R_LEVEL_ICONS) = RAM(m, R_LEVEL);
    cr_draw_level_icons(m);
    set_level_bonus(m);
    cr_draw_lives(m);
    RAM(m, 0x4fce) = 0x80;
    /* the protection check that follows cannot trigger on this board */
}
