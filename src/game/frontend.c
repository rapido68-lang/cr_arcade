/* frontend.c -- "push start" screen, high score table and initials entry. */
#include "cr_frontend.h"
#include "cr_ramdefs.h"
#include "cr_screen.h"

#include <string.h>

/* 069F: the same value in `n` cells $20 apart: a horizontal line on screen. */
void cr_color_line(cr_machine *m, uint16_t at, int n, uint8_t color)
{
    for (; n--; at += 0x20)
        cr_write(m, at, color);
}

/* ------------------------------------------------------------ push start   */

/* 0CBF */
static void draw_title(cr_machine *m)
{
    cr_draw_column(m, 0x0cc2);                  /* "CRUSH ROLLER" */
    cr_color_line(m, 0x4547, 12, 0x01);
}

/* 0CDF */
void cr_draw_game_over_banner(cr_machine *m)
{
    cr_draw_column(m, 0x0ce2);                  /* "GAME OVER" */
    cr_color_line(m, 0x459a, 15, 0x05);
    for (int i = 0; i < 9; i++)
        cr_write(m, (uint16_t)(0x4015 + i), 0x40);
}

/* 0D02 */
void cr_clear_message_lines(cr_machine *m)
{
    cr_draw_column(m, 0x0d05);
    cr_color_line(m, 0x44bc, 24, 0x07);
    /* the copyright sign: position and sprite are immediate bytes of the
     * program (blank in the bootleg) */
    RAM(m, 0x4fe2) = m->rom[0x0d2d];
    RAM(m, 0x4fe3) = m->rom[0x0d30];
    RAM(m, 0x4fc2) = m->rom[0x0d35];
    RAM(m, 0x4fc3) = m->rom[0x0d38];
    cr_draw_column(m, 0x0d3c);
    cr_color_line(m, 0x46fb, 4, 0x07);
}

/* 0C54: shown while there are credits and nobody has pressed start. */
void cr_credit_screen(cr_machine *m)
{
    if (RAM(m, R_ENTRY) != 0) {
        cr_initials_entry(m);
        return;
    }
    if (RAM(m, R_CREDIT_SCREEN) == 0) {
        RAM(m, R_CREDIT_SCREEN) = 1;
        cr_clear_screen(m);
        return;
    }
    /* "PLAYER ONLY" or "PLAYERS OR ..." */
    cr_draw_column(m, RAM(m, R_CREDITS) == 1 ? 0x0c73 : 0x0c88);
    cr_draw_column(m, 0x0c9c);                  /* "PUSH START BUTTON" */
    cr_draw_game_over_banner(m);
    cr_clear_message_lines(m);
    draw_title(m);
    RAM(m, R_CREDIT_SCREEN) = 0xff;
}

/* -------------------------------------------------------- high score table */

/* 1DA8: five entries with no score and the initials the program carries ("KRL"
 * in the original, "HIS" in the bootleg). */
void cr_highscore_reset(cr_machine *m)
{
    for (int i = 0; i < 5; i++) {
        uint16_t e = (uint16_t)(R_HS_TABLE + i * 6);
        RAM(m, e) = m->rom[0x1db0];
        RAM(m, e + 1) = m->rom[0x1db3];
        RAM(m, e + 2) = m->rom[0x1db6];
    }
    RAM(m, R_ATTRACT) = 0x81;
}

/* 3D26: print three BCD bytes without leading zeros, then the final zero. */
static void print_table_score(cr_machine *m, uint16_t dst, uint16_t src)
{
    int started = 0;

    for (int i = 0; i < 3; i++, src++) {
        uint8_t v = cr_read(m, src);
        for (int n = 0; n < 2; n++, dst -= 0x20) {
            uint8_t d = (uint8_t)(n ? v & 0x0f : v >> 4);
            started |= d != 0;
            if (started)
                cr_write(m, dst, d);
        }
    }
    cr_write(m, dst, 0);
}

/* 3CC7/3D0F */
void cr_highscore_draw_table(cr_machine *m)
{
    uint16_t src = R_HS_TABLE;
    uint16_t row = 0x42cb;

    for (int rank = 1; rank <= 5; rank++, row += 2) {
        uint16_t dst = row;

        cr_write(m, dst, (uint8_t)rank);
        dst -= 0x40;
        for (int i = 0; i < 3; i++, dst -= 0x20)
            cr_write(m, dst, cr_read(m, src++));
        dst -= 0x20;
        print_table_score(m, dst, src);
        src += 3;
    }
}

/* 3CE3 */
static void draw_table_title(cr_machine *m)
{
    cr_draw_column(m, 0x3ce6);                  /* "FAR OUT PLAYERS" */
    cr_color_line(m, 0x4508, 15, 0x01);
    for (int i = 0; i < 12; i++)
        cr_write(m, (uint16_t)(0x46cb + i), 0x05);
}

/* 3C80: the high score screen of the demonstration. */
void cr_highscore_screen(cr_machine *m)
{
    if (RAM(m, R_ENTRY) != 0) {
        cr_initials_entry(m);
        return;
    }
    if (!(RAM(m, R_ATTRACT) & 0x80)) {
        if (--RAM(m, R_ENTRY_TIMER) == 0)
            RAM(m, R_ATTRACT) = 0;
        return;
    }
    RAM(m, R_ATTRACT) = 1;
    RAM(m, R_ENTRY_TIMER) = 0xff;
    memset(&RAM(m, 0x4fe0), 0, 0x20);
    cr_fill_color(m, 0x03);
    cr_clear_screen(m);
    cr_draw_level_icons(m);
    cr_draw_game_over_banner(m);                   /* 3CDD */
    cr_clear_message_lines(m);
    draw_table_title(m);
    cr_highscore_draw_table(m);
}

/* -------------------------------------------------------------- insertion  */

/* 1E6C: is the score at a strictly higher than the one at b? Returns -1 if a is
 * lower, 0 if equal, 1 if higher. */
static int compare_score(const cr_machine *m, uint16_t a, uint16_t b)
{
    for (int i = 0; i < 3; i++) {
        uint8_t x = cr_read(m, (uint16_t)(a + i)), y = cr_read(m, (uint16_t)(b + i));
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

/* 1E20: put the score at `src` in the sixth slot and bubble it up while it
 * beats the entry above. Returns how many entries it passed, plus `moves`. */
static uint8_t insert_score(cr_machine *m, uint16_t src, uint8_t moves)
{
    uint16_t above = 0x4e5b, mine = 0x4e61;     /* score fields */

    memset(&RAM(m, R_HS_NEW), 0x40, 3);
    for (int i = 0; i < 3; i++)
        RAM(m, R_HS_NEW + 3 + i) = cr_read(m, (uint16_t)(src + i));

    while (compare_score(m, mine, above) > 0) {
        for (int i = 0; i < 6; i++) {           /* swap whole entries */
            uint8_t *x = &RAM(m, above - 3 + i), *y = &RAM(m, mine - 3 + i);
            uint8_t t = *x;
            *x = *y;
            *y = t;
        }
        if (++moves == 5)
            break;
        mine -= 6;
        above -= 6;
    }
    return moves;
}

/* 1DF1: insert both players' scores, the higher one first. */
void cr_highscore_insert(cr_machine *m, uint8_t *rank_p1, uint8_t *rank_p2)
{
    *rank_p1 = *rank_p2 = 0;
    if (compare_score(m, R_PLAYER_STATE, R_P2_STATE) >= 0) {
        *rank_p1 = insert_score(m, R_PLAYER_STATE, 0);
        if (*rank_p1)
            *rank_p2 = insert_score(m, R_P2_STATE, 0);
    } else {
        *rank_p2 = insert_score(m, R_P2_STATE, 0);
        if (*rank_p2)
            *rank_p1 = insert_score(m, R_PLAYER_STATE, 0);
    }
}

/* ---------------------------------------------------------- initials entry */

/* 3DF1 */
static void draw_entry_help(cr_machine *m)
{
    cr_draw_column(m, 0x3df4);          /* "TO SIGN YOUR INITIALS" */
    cr_color_line(m, 0x44c6, 21, 0x05);
    cr_draw_column(m, 0x3e1b);          /* "SELECT INITIAL WITH"   */
    cr_draw_column(m, 0x3e34);          /* "RIGHT  AND  LEFT"      */
    cr_draw_column(m, 0x3e4a);          /* "RUB WITH DOWN"         */
    cr_draw_column(m, 0x3e5d);          /* "WRITE WITH UP"         */
    for (int i = 0; i < 5; i++)
        cr_color_line(m, (uint16_t)(0x44d5 + i), 19, 0x05);
    cr_draw_column(m, 0x3e84);          /* "TIME" */
    cr_color_line(m, 0x4584, 7, 0x07);
}

/* 3DD8/3E9B: the table with the player's line highlighted. */
static void draw_entry_screen(cr_machine *m, uint8_t rank)
{
    cr_fill_color(m, 0x03);
    cr_clear_screen(m);
    cr_draw_level_icons(m);
    draw_table_title(m);
    cr_highscore_draw_table(m);
    draw_entry_help(m);
    cr_color_line(m, (uint16_t)(0x450b + (uint8_t)((5 - rank) * 2)), 15, 0x01);
}

/* 0F6B: address of the entry being edited; the cursor (0..2) is returned. */
static uint8_t edited_entry(cr_machine *m, uint16_t *entry)
{
    uint8_t row = (uint8_t)(5 - RAM(m, R_ENTRY_RANK));

    *entry = (uint16_t)(R_HS_TABLE + (uint8_t)(row * 6));
    return RAM(m, R_ENTRY_CURSOR);
}

/* 0F35: down rubs out the previous letter. */
static void entry_delete(cr_machine *m)
{
    uint16_t e;
    uint8_t cursor;

    if (RAM(m, R_ENTRY_REPEAT))
        return;
    cursor = edited_entry(m, &e);
    if (cursor == 0)
        return;
    RAM(m, R_ENTRY_CURSOR) = (uint8_t)(cursor - 1);
    cr_write(m, (uint16_t)(e + cursor), 0x40);
    RAM(m, R_ENTRY_REPEAT) = 0x10;
}

/* 0F4D: up accepts the letter and moves on. */
static void entry_accept(cr_machine *m)
{
    uint16_t e;
    uint8_t cursor;

    if (RAM(m, R_ENTRY_REPEAT))
        return;
    cursor = edited_entry(m, &e);
    if (cursor == 2) {                  /* last letter: end the countdown */
        RAM(m, R_ENTRY_TIMER) = 1;
        return;
    }
    RAM(m, R_ENTRY_CURSOR) = ++cursor;
    cr_write(m, (uint16_t)(e + cursor), 0x41);
    RAM(m, R_ENTRY_REPEAT) = 0x10;
}

/* 0F80 / 0F99: right and left roll the letter between '@' (blank) and 'Z'. */
static void entry_roll(cr_machine *m, int forward)
{
    uint16_t timer = (uint16_t)(R_ENTRY_REPEAT + (forward ? 1 : 2));
    uint16_t at;
    uint8_t letter;

    if (RAM(m, timer))
        return;
    letter = edited_entry(m, &at);
    at = (uint16_t)(at + letter);
    letter = cr_read(m, at);
    if (forward)
        letter = letter == 0x5a ? 0x41 : (uint8_t)(letter + 1);
    else
        letter = letter == 0x41 ? 0x5a : (uint8_t)(letter - 1);
    cr_write(m, at, letter);
    RAM(m, timer) = 0x10;
}

/* 3EB0: BCD countdown, shown next to "TIME". */
static void entry_countdown(cr_machine *m)
{
    uint8_t t, tens;
    int carry;

    if ((m->ram.v.frame_lo & 0x3f) != 0x17)
        return;
    t = RAM(m, R_ENTRY_TIMER);
    carry = t < 1;
    t = cr_daa((uint8_t)(t - 1), &carry, (t & 0x0f) == 0, 1);
    RAM(m, R_ENTRY_TIMER) = t;
    tens = t >> 4;
    cr_write(m, 0x41fb, tens ? tens : 0x40);
    cr_write(m, 0x41db, t & 0x0f);
}

/* 0EF9: one frame of editing. */
static void entry_frame(cr_machine *m)
{
    uint8_t in;

    entry_countdown(m);
    in = cr_read(m, IO_IN0);
    if ((in & 0x10) && !(RAM(m, R_ENTRY) & 0x02))
        in = cr_read(m, IO_IN1);        /* cocktail, second player */

    if ((in & 0x0f) != 0x0f) {
        if (!(in & 0x01))      entry_accept(m);
        else if (!(in & 0x02)) entry_roll(m, 0);
        else if (!(in & 0x04)) entry_roll(m, 1);
        else                   entry_delete(m);
    }
    cr_highscore_draw_table(m);
    for (int i = 0; i < 3; i++)         /* 0FB2 */
        if (RAM(m, R_ENTRY_REPEAT + i))
            RAM(m, R_ENTRY_REPEAT + i)--;
}

/* 3D8F / 3DAF: start editing one player's entry. */
static void entry_begin(cr_machine *m, uint8_t rank, int second_player)
{
    uint16_t e;

    RAM(m, R_ENTRY) &= (uint8_t)(second_player ? ~0x40 : ~0x80);
    if (!second_player)
        cr_flip_screen(m, 0);
    else if (cr_read(m, IO_IN0) & 0x10)
        cr_flip_screen(m, 1);
    draw_entry_screen(m, rank);
    edited_entry(m, &e);
    cr_write(m, e, 0x41);
    RAM(m, R_ENTRY_CURSOR) = 0;
    /* "PLAYER 1" / "PLAYER 2" */
    cr_draw_column(m, second_player ? 0x3dc8 : 0x3da3);
    RAM(m, R_ENTRY_TIMER) = 0x40;
}

/* 1DC4: bits of R_ENTRY: 2 insert scores, 7 start player 1, 1 player 1
 * editing, 6 start player 2, 0 player 2 editing. */
void cr_initials_entry(cr_machine *m)
{
    uint8_t flags = RAM(m, R_ENTRY);
    uint8_t rank_p1, rank_p2;

    if (flags == 0)
        return;
    if (flags & 0x04) {
        RAM(m, R_ENTRY) = flags & (uint8_t)~0x04;
        cr_highscore_insert(m, &rank_p1, &rank_p2);
        RAM(m, R_ENTRY_RANKS) = rank_p2;
        RAM(m, R_ENTRY_RANKS + 1) = rank_p1;
    }
    rank_p2 = RAM(m, R_ENTRY_RANKS);
    rank_p1 = RAM(m, R_ENTRY_RANKS + 1);
    if (rank_p1 == 0 && rank_p2 == 0) {
        RAM(m, R_ENTRY) = 0;
        return;
    }

    flags = RAM(m, R_ENTRY);
    if (flags & 0x82) {                                 /* 3D52 */
        RAM(m, R_ENTRY_RANK) = rank_p1;
        if (rank_p1 != 0) {
            if (flags & 0x80) {
                entry_begin(m, rank_p1, 0);
                return;
            }
            entry_frame(m);
            if (RAM(m, R_ENTRY_TIMER) != 0)
                return;
        }
        RAM(m, R_ENTRY) &= 0x7d;
    } else if (flags & 0x41) {                          /* 3D6F */
        RAM(m, R_ENTRY_RANK) = rank_p2;
        if (rank_p2 != 0) {
            if (flags & 0x40) {
                entry_begin(m, rank_p2, 1);
                return;
            }
            entry_frame(m);
            if (RAM(m, R_ENTRY_TIMER) != 0)
                return;
        }
        RAM(m, R_ENTRY) &= 0x86;
        cr_flip_screen(m, 0);
    }
}
