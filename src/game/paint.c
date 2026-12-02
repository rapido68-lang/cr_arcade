/* paint.c -- painting the corridors, scoring and finishing a level. */
#include "cr_boards.h"
#include "cr_frontend.h"
#include "cr_play.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_screen.h"
#include "cr_sound.h"
#include "objects.h"


/* 1D52: the paint colour changes with the level. */
void cr_select_paint_color(cr_machine *m)
{
    static const uint8_t colors[3] = {6, 2, 4};

    RAM(m, R_PAINT_COLOR) = colors[RAM(m, R_LEVEL) % 3];
}

/* 1D47 */
static int is_painted_color(uint8_t color)
{
    uint8_t c = color & 0x1f;
    return c == 6 || c == 2 || c == 4;
}

/* 3A29: add packed BCD `amount` to the three bytes ending at `last_byte`. */
void cr_add_score(cr_machine *m, uint16_t amount, uint16_t last_byte)
{
    const uint8_t add[3] = {(uint8_t)amount, (uint8_t)(amount >> 8), 0};
    int carry = 0;

    for (int i = 0; i < 3; i++, last_byte--) {
        uint8_t v = cr_read(m, last_byte);
        int c = carry;
        int half = (v & 0x0f) + (add[i] & 0x0f) + c > 0x0f;
        unsigned sum = (unsigned)v + add[i] + c;

        carry = sum > 0xff;
        cr_write(m, last_byte, cr_daa((uint8_t)sum, &carry, half, 0));
    }
}

/* 3A39: twice the BCD `value`, at most 9999; remembers the value used. */
uint16_t cr_double_bonus(cr_machine *m, uint16_t value)
{
    uint8_t low = (uint8_t)value, high = (uint8_t)(value >> 8);
    uint8_t twice_low, twice_high;
    int carry, half;
    unsigned sum;

    RAM(m, 0x4e0c) = low;
    twice_low = cr_bcd_add(low, low, &carry);
    RAM(m, 0x4e0b) = high;
    half = (high & 0x0f) * 2 + carry > 0x0f;
    sum = high * 2u + (unsigned)carry;
    carry = sum > 0xff;
    twice_high = cr_daa((uint8_t)sum, &carry, half, 0);
    RAM(m, 0x4e0d) = 0xff;
    return carry ? 0x9999 : (uint16_t)(twice_low | (twice_high << 8));
}

/* 218A: painting over a footprint tile removes it and scores. */
static uint8_t clean_footprint(cr_machine *m, uint16_t at, uint8_t tile)
{
    if (!is_footprint(tile))
        return tile;
    RAM(m, R_PRINTS_LEFT)--;
    cr_write(m, at, 0xff);
    cr_add_score(m, 0x0001, 0x4e02);
    cr_sfx_b_start_82(m);
    return 0xff;
}

/* new colour byte: keeps the high bits */
static uint8_t painted(const cr_machine *m, uint8_t color)
{
    return (uint8_t)((color & 0xe0) | RAM(m, R_PAINT_COLOR));
}

static int is_bay_tile(uint8_t t)       { return t >= 0xd8 && t < 0xe0; }
static int is_bare_tile(uint8_t t)      { return t >= 0xcc && t <= 0xcf; }

/* The cells where an unridden path must not be painted through while the
 * player is under the bridge (13AE). */
static int is_under_bridge(uint16_t at)
{
    static const uint16_t cells[] = {
        0x41e8, 0x41e9, 0x41ed, 0x41ee, 0x41f4, 0x41f5,
        0x4208, 0x4209, 0x420d, 0x420e, 0x4214, 0x4215,
    };

    for (size_t i = 0; i < sizeof cells / sizeof cells[0]; i++)
        if (cells[i] == at)
            return 1;
    return 0;
}

/* 1688: paint one of the four cells around the player. `quadrant` is 1..4;
 * `fresh` counts the cells that changed. */
static void paint_cell(cr_machine *m, uint16_t at, uint16_t side_a,
                       uint16_t side_b, int quadrant, uint8_t *fresh)
{
    uint16_t color_at = (uint16_t)(at + 0x400);
    uint8_t ta = cr_read(m, side_a), tb = cr_read(m, side_b);
    uint8_t ca = cr_read(m, (uint16_t)(side_a + 0x400));
    uint8_t cb = cr_read(m, (uint16_t)(side_b + 0x400));
    uint8_t tile, color;
    int along_edge;

    if (is_under_bridge(at) && (RAM(m, 0x4fb4) & 0x80) && (RAM(m, 0x4fb4) & 0x7f))
        return;

    /* does a neighbour block the paint from spreading? */
    if (is_bay_tile(ta) || is_bay_tile(tb))
        along_edge = 1;
    else if (is_bare_tile(ta) && is_bare_tile(tb))
        along_edge = 0;
    else
        along_edge = is_painted_color(ca) || is_painted_color(cb);

    tile = cr_read(m, at);
    color = cr_read(m, color_at);
    tile = clean_footprint(m, at, tile);

    if (along_edge) {                                   /* 16B9 */
        if (tile != 0xff && is_bare_tile(tile))
            cr_write(m, at, 0xff);
        else if (is_painted_color(color))
            return;
        cr_write(m, color_at, painted(m, color));
        (*fresh)++;
        return;
    }
    if (is_painted_color(color))                        /* 16E7 */
        return;
    if (tile != 0xff) {
        cr_write(m, color_at, painted(m, color));
        (*fresh)++;
        return;
    }
    /* blank floor away from any edge gets a marker tile (1713) */
    cr_write(m, at, quadrant == 1 ? 0xcd : quadrant == 2 ? 0xcc
                  : quadrant == 3 ? 0xce : 0xcf);
    cr_write(m, color_at, painted(m, cr_read(m, color_at)));
}

/* 15C6: paint the 2x2 block around the player at every grid point. */
void cr_paint(cr_machine *m)
{
    uint16_t offset, at;
    uint8_t high, low, fresh = 0;
    int wrapped = 0;

    /* port: a dry roller does not paint (a paint bomb still does) */
    if (m->extra_boards && m->power.dry && !m->power.painting_bomb)
        return;

    /* the original also polls the protection chip here; the check always
     * passes on this board */
    if ((RAM(m, 0x4fe4) | RAM(m, 0x4fe5)) & 0x07)
        return;
    offset = obj_cell(m, OBJ_PLAYER);
    high = offset >> 8;
    low = (uint8_t)offset;
    if ((high == 0 && low < 0x40) || (high == 3 && low >= 0xa0))
        return;
    at = (uint16_t)(0x4000 + offset);

    paint_cell(m, at, at - 0x20, at + 0x01, 1, &fresh);

    at--;
    if (at == 0x41df) {             /* skip the centre of the board */
        at += 0x20;
        wrapped = 1;
    }
    paint_cell(m, at, at - 0x20, at - 0x01, 2, &fresh);

    at += 0x20;
    paint_cell(m, at, at - 0x01, at + 0x20, 3, &fresh);

    at++;
    if (wrapped)
        at -= 0x20;
    paint_cell(m, at, at + 0x20, at + 0x01, 4, &fresh);

    cr_add_paint(m, fresh);
    if (m->extra_boards)                        /* port: paint combo  */
        cr_power_painted(m, fresh);
}

/* The paint counter as a number: 4E03-4E04 count groups of four in BCD, 4E05
 * the rest. */
static int painted_units(const cr_machine *m)
{
    uint8_t low = RAM(m, 0x4e04);

    return (RAM(m, 0x4e03) * 100 + (low >> 4) * 10 + (low & 0x0f)) * 4
           + RAM(m, 0x4e05);
}

/* 127D */
void cr_check_level_done(cr_machine *m)
{
    /* tamper check left over from the protection */
    if (RAM(m, R_PROGRESS) >= 0x15 && (m->ram.v.frame_lo & 0x3f) == 0x13) {
        uint8_t ticks = m->ram.v.prot_ticks;

        if (RAM(m, 0x4cde) != ticks) {
            RAM(m, 0x4cde) = ticks;
            RAM(m, 0x4cdf) = 0;
        } else {
            if (++RAM(m, 0x4cdf) != 0)
                return;
            RAM(m, R_MODE) = ticks;
            RAM(m, R_LIVES_SETTING) = 1;
            RAM(m, 0x4cdf) = 1;
            RAM(m, 0x4ce0) = 0;
        }
    }

    /* painted counter at 134/2 or more, and no footprint left */
    if (cr_board_number(m) != 0) {          /* port: the extra boards */
        if (RAM(m, 0x4e03) != 1
            || painted_units(m) < cr_board_get(cr_board_number(m))->paint)
            return;
    } else if (RAM(m, 0x4e03) != 1 || RAM(m, 0x4e04) < 0x34
               || RAM(m, 0x4e05) < 2) {
        return;
    }
    if (RAM(m, R_PRINTS_LEFT) != 0)
        return;
    cr_bonus_close(m);
    RAM(m, R_MODE) |= 0x20;
}

/* 236C: one extra life when the second score byte reaches $10. */
void cr_award_extra_life(cr_machine *m)
{
    if (RAM(m, 0x4e16) != 0 || RAM(m, 0x4e01) < 0x10)
        return;
    RAM(m, 0x4e16) = 0xff;
    RAM(m, (RAM(m, R_MODE) & 0x04) ? R_P2_LIVES : R_P1_LIVES)++;
    cr_draw_lives(m);
    /* followed in the original by an unreachable protection check */
}
