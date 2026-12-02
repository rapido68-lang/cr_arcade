/* collision.c -- squashing enemies, being caught, and the high score. */
#include "cr_play.h"
#include "cr_power.h"
#include "cr_showcase.h"
#include "cr_sound.h"
#include "cr_system.h"
#include "objects.h"

/* 3A7E: pairs of direction (or level) bits that can touch each other. */
static int bits_meet(uint8_t a, uint8_t b)
{
    uint8_t v = (a | b) & 0x0f;
    return v == 9 || v == 6 || v == 1 || v == 2 || v == 4 || v == 8;
}

/* 39F7: the sprite that shows the points of a squash. */
static uint8_t points_shape(uint16_t points)
{
    uint8_t low = (uint8_t)points, high = (uint8_t)(points >> 8);

    switch (low) {
    case 0x05: return 0x10;
    case 0x10: return 0x14;
    case 0x20: return high ? 0x38 : 0x18;
    case 0x40: return high ? 0x3c : 0x1c;
    case 0x80: return 0x30;
    case 0x60: return 0x34;
    default:   return 0x50;
    }
}

/* 2F57: score the squash and show the points while everything stands still.
 * Returns the frame counter value the wait ends on. */
static uint8_t award_squash(cr_machine *m)
{
    uint16_t points = (uint16_t)(RAM(m, 0x4e0e) | (RAM(m, 0x4e0f) << 8));
    uint16_t next;
    uint8_t saved[4], shape, until;

    if ((points >> 8) >= 0x10)
        points = 0x0900;
    cr_add_score(m, points, 0x4e02);
    next = cr_double_bonus(m, points);          /* worth twice next time */
    RAM(m, 0x4e0e) = (uint8_t)next;
    RAM(m, 0x4e0f) = (uint8_t)(next >> 8);
    shape = points_shape(points);

    for (int i = 0; i < 4; i++)
        saved[i] = RAM(m, 0x4fc4 + i);
    RAM(m, 0x4fc7) = 0;
    RAM(m, 0x4fc4) = shape;
    RAM(m, 0x4fc5) = 0x01;
    until = (uint8_t)(m->ram.v.frame_lo + 0x60);
    cr_wait_ticks(m, 0x60);
    for (int i = 0; i < 4; i++)
        RAM(m, 0x4fc4 + i) = saved[i];
    return until;
}

/* 2D55/2D6B: a moving bridge roller flattens the enemies it touches.
 *
 * The original counts its two enemies in register B, which the wait inside the
 * scoring routine overwrites. After a squash the loop therefore runs on over
 * the memory that follows the enemies, and anything there that looks close
 * enough counts as a touch on the second enemy. That is reproduced here. */
void cr_squash_enemies(cr_machine *m)
{
    uint16_t o = OBJ_ENEMY1;
    uint8_t count = 2;

    do {
        uint16_t dir = (uint16_t)((o & 0xff00) | ((o + OBJ_DIR) & 0xff));
        uint8_t dx, dy;
        int which;

        if (!bits_meet(RAM(m, OBJ_BRIDGE + OBJ_DIR), cr_read(m, dir)))
            continue;
        dx = signed_distance(RAM(m, OBJ_BRIDGE), cr_read(m, o));
        dy = signed_distance(RAM(m, OBJ_BRIDGE + 1),
                             cr_read(m, (uint16_t)(o + 1)));
        if (dx + dy >= 5)
            continue;
        if ((RAM(m, 0x4fc6) & 0xf8) != 0xb8)    /* roller not rolling */
            continue;
        which = (uint8_t)(o + 2) == 0xea ? 0 : 1;
        if (RAM(m, 0x4fc8 + which * 2) & 0x08)  /* already flat */
            continue;
        RAM(m, 0x4fee + which) = 0xff;          /* time until it is back */
        RAM(m, 0x4fc8 + which * 2) |= 0x08;
        RAM(m, 0x4fc9 + which * 2) = 0x10;
        cr_sfx_a_start_81(m);
        count = award_squash(m);
        RAM(m, R_SQUASHES)++;
    } while (o += 2, --count != 0);
}

/* 2BA8: the player has been caught. */
static void lose_life(cr_machine *m)
{
    m->ram.v.music_req = 0x83;
    RAM(m, R_PAUSE) = 0xff;
    RAM(m, R_MODE) |= 0x40;
}

/* 3806/2BA8 and 2BC3: an enemy touching the player costs a life. */
void cr_check_caught(cr_machine *m)
{
    if (cr_showcase_over(m)) {          /* port: the script has ended    */
        lose_life(m);
        return;
    }
    if (RAM(m, R_RIDING) != 0)
        return;
    for (uint16_t o = OBJ_ENEMY1; o <= OBJ_ENEMY2; o += 2) {
        uint8_t a = RAM(m, o + OBJ_LIMIT), b = RAM(m, OBJ_PLAYER + OBJ_LIMIT);
        int sum;

        /* on different levels of a bridge they only meet at some places */
        if (((a ^ b) & 0x80) && !bits_meet(a, b))
            continue;
        sum = signed_distance(RAM(m, OBJ_PLAYER), RAM(m, o))
            + signed_distance(RAM(m, OBJ_PLAYER + 1), RAM(m, o + 1));
        if (sum >= 8)
            continue;
        if (RAM(m, o + OBJ_SHAPE) & 0x08)       /* flattened enemies */
            continue;
        if (cr_power_touch(m, o))               /* port: extra mode      */
            return;
        lose_life(m);
        return;
    }
    if (m->extra_boards && cr_power_double_touch(m))    /* port          */
        lose_life(m);
}

/* 2A93: keep the high score up to date. */
void cr_update_hiscore(cr_machine *m)
{
    if (cr_showcase_on(m))              /* port: its demo sets no record */
        return;
    for (int i = 0; i < 3; i++) {
        uint8_t best = RAM(m, R_HISCORE + i), score = RAM(m, R_STATE + i);

        if (best == score)
            continue;
        if (best < score)
            for (int k = 0; k < 3; k++)
                RAM(m, R_HISCORE + k) = RAM(m, R_STATE + k);
        return;
    }
}
