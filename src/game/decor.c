/* decor.c -- the animated scenery of each level. Five pieces have two frames
 * each; the one that belongs to the level moves differently from the others. */
#include "cr_play.h"
#include "cr_screen.h"
#include "objects.h"

static void put2(cr_machine *m, uint16_t at, uint8_t a, uint8_t b)
{
    cr_write(m, at, a);
    cr_write(m, (uint16_t)(at + 1), b);
}

/* ------------------------------------------------------------------ piece 0 */

static void piece0_active(cr_machine *m)       /* 28E5 */
{
    cr_fill_constant(m, 0x4276, 0x1e, 0x40, 3);
    cr_write(m, 0x4276, 0xee);
    cr_write(m, 0x4296, 0xee);
    cr_write(m, 0x42b6, 0xf7);
    cr_write(m, 0x46b8, 0x1e);
    cr_write(m, 0x4676, 0x03);
    cr_write(m, 0x4696, 0x03);
    cr_write(m, 0x46b6, 0x03);
}

static void piece0_other(cr_machine *m)        /* 28B8 */
{
    cr_fill_sequence(m, 0x4276, 0x1d, 0x0a, 3);
    cr_fill_constant(m, 0x4676, 0x1d, 0x1d, 3);
    cr_write(m, 0x4678, 0x1f);
    cr_write(m, 0x4698, 0x1f);
    cr_write(m, 0x46b8, 0x1f);
}

static void piece0_second(cr_machine *m)       /* 28DB */
{
    cr_write(m, 0x4297, 0x13);
    cr_write(m, 0x42b7, 0x14);
}

/* ------------------------------------------------------------------ piece 1 */

static void piece1_active(cr_machine *m)       /* 2934 */
{
    cr_fill_constant(m, 0x40d7, 0x1e, 0x40, 3);
    cr_write(m, 0x40d8, 0xf8);
    cr_write(m, 0x40f8, 0xf8);
    put2(m, 0x4117, 0xfa, 0xf4);
    cr_write(m, 0x44d8, 0x03);
    cr_write(m, 0x44f8, 0x03);
    put2(m, 0x4517, 0x03, 0x03);
}

static void piece1_other(cr_machine *m)        /* 2910 */
{
    cr_fill_sequence(m, 0x40d6, 0x1d, 0x16, 3);
    cr_fill_constant(m, 0x44d6, 0x1d, 0x09, 3);
}

static void piece1_second(cr_machine *m)       /* 2927 */
{
    cr_fill_sequence(m, 0x40d7, 0x1e, 0x1f, 3);
}

/* ------------------------------------------------------------------ piece 2 */

static void piece2_active(cr_machine *m)       /* 29A8 */
{
    cr_write(m, 0x42e5, 0xf9);
    put2(m, 0x4304, 0x36, 0x40);
}

static void piece2_other(cr_machine *m)        /* 2962 */
{
    cr_fill_sequence(m, 0x42e3, 0x1c, 0x25, 4);
    cr_write(m, 0x4343, 0xf3);
    cr_write(m, 0x4347, 0x35);
    cr_write(m, 0x4327, 0x31);
    cr_fill_constant(m, 0x46e3, 0x1b, 0x1c, 4);
    cr_write(m, 0x46e7, 0x03);
    cr_write(m, 0x4707, 0x03);
    cr_write(m, 0x4743, 0x03);
    put2(m, 0x4704, 0x0f, 0x14);
    cr_write(m, 0x46e5, 0x1d);
}

static void piece2_second(cr_machine *m)       /* 299F */
{
    put2(m, 0x4304, 0x36, 0x37);
}

/* ------------------------------------------------------------------ piece 3 */

static void piece3_active(cr_machine *m)       /* 2A04 */
{
    cr_fill_sequence(m, 0x406f, 0x1e, 0x7e, 2);
    put2(m, 0x4051, 0x5d, 0x5e);
    put2(m, 0x4071, 0x61, 0x62);
    cr_fill_sequence(m, 0x40b1, 0x1e, 0x76, 2);
}

static void piece3_other(cr_machine *m)        /* 29B6 */
{
    uint16_t at;

    put2(m, 0x4050, 0x5c, 0x5d);
    cr_write(m, 0x4052, 0x5e);
    at = (uint16_t)(cr_fill_sequence(m, 0x406f, 0x1c, 0x5f, 3) + 1);
    cr_write(m, at, 0x6b);
    put2(m, (uint16_t)(at + 1), 0x6c, 0x6d);
    cr_fill_constant(m, 0x444f, 0x1c, 0x0d, 5);
    cr_write(m, 0x446f, 0x0b);
    cr_write(m, 0x448f, 0x0b);
    cr_write(m, 0x4490, 0x0c);
}

static void piece3_second_active(cr_machine *m) /* 2A2A */
{
    cr_write(m, 0x408f, 0x82);
    cr_fill_sequence(m, 0x4051, 0x1e, 0x6e, 2);
    cr_fill_sequence(m, 0x40b1, 0x1e, 0x7a, 2);
}

static void piece3_second(cr_machine *m)       /* 29ED */
{
    cr_fill_sequence(m, 0x4051, 0x1e, 0x6e, 2);
    cr_fill_sequence(m, 0x40b1, 0x1e, 0x72, 2);
}

/* ------------------------------------------------------------------ piece 4 */

static void piece4_active(cr_machine *m)       /* 2A66 */
{
    cr_fill_sequence(m, 0x433b, 0x1c, 0x95, 3);
    cr_fill_constant(m, 0x473b, 0x1c, 0x09, 3);
}

static void piece4_other(cr_machine *m)        /* 2A46 */
{
    cr_fill_sequence(m, 0x433b, 0x1c, 0x83, 3);
    cr_fill_constant(m, 0x473b, 0x1c, 0x1b, 3);
}

static void piece4_second_active(cr_machine *m) /* 2A7D */
{
    cr_fill_sequence(m, 0x433d, 0x1e, 0xa1, 3);
    put2(m, 0x435c, 0xa3, 0x9b);
}

static void piece4_second(cr_machine *m)       /* 2A5D */
{
    put2(m, 0x433c, 0x8f, 0x90);
}

/* ----------------------------------------------------------- spinning marks */

/* 22EC/2307: two marks that move around, from a table of positions. */
static void spin(cr_machine *m)
{
    uint8_t f = m->ram.v.frame_lo;
    const uint8_t *e;
    uint16_t a, b;

    e = &m->rom[0x2324 + ((uint8_t)((cr_swap_nibbles(f) << 1)
                                    | (cr_swap_nibbles(f) >> 7)) & 0x1c)];
    a = (uint16_t)(((e[0] < 0xa0 ? 0x41 : 0x40) << 8) | e[0]);
    b = (uint16_t)(((e[1] < 0xa0 ? 0x41 : 0x40) << 8) | e[1]);
    cr_write(m, a, e[2]);
    cr_write(m, b, e[3]);
    cr_write(m, (uint16_t)(b + 0x400), 0x19);
    cr_write(m, (uint16_t)(a + 0x400), 0x03);
}

/* 11F6: every sixteenth frame. */
void cr_animate_scenery(cr_machine *m)
{
    static void (*const first[5][2])(cr_machine *) = {  /* active, other */
        {piece0_active, piece0_other}, {piece1_active, piece1_other},
        {piece2_active, piece2_other}, {piece3_active, piece3_other},
        {piece4_active, piece4_other},
    };
    static void (*const second[5][2])(cr_machine *) = {
        {0, piece0_second}, {0, piece1_second}, {0, piece2_second},
        {piece3_second_active, piece3_second},
        {piece4_second_active, piece4_second},
    };
    uint8_t f = m->ram.v.frame_lo;
    uint8_t pick, low;
    int other_frame;

    if (f & 0x0f)
        return;
    low = RAM(m, R_PURSUER) & 0x03;
    pick = (low == 1 || low == 2) ? (uint8_t)(RAM(m, R_LEVEL) % 6) : 0xff;
    pick &= 0x87;
    other_frame = !(f & 0x10);

    for (int i = 0; i < 5; i++, pick--) {
        if (!other_frame) {
            first[i][pick == 0 ? 0 : 1](m);
        } else {
            int which = pick == 0 ? 0 : 1;
            if (second[i][which])
                second[i][which](m);
        }
    }
    if (pick != 0)
        spin(m);
}
