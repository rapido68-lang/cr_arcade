/* pursuer.c -- the third character of each level: it shows up late in a board,
 * walks over the paint leaving footprints, and can be caught for points. */
#include "cr_play.h"
#include "cr_screen.h"
#include "cr_sound.h"
#include "cr_system.h"
#include "objects.h"

/* 10CC: it appears once part of the board is painted. */
void cr_pursuer_appear(cr_machine *m)
{
    /* sprite shape and colour, then the starting place, by level */
    static const struct { uint8_t shape, color, x, y; } start[6] = {
        {0xc0, 0x07, 0xb8, 0x50}, {0x80, 0x07, 0x48, 0x48},
        {0x60, 0x09, 0xc8, 0xd8}, {0xa0, 0x07, 0x38, 0x78},
        {0x40, 0x16, 0xd8, 0x28}, {0x20, 0x10, 0x48, 0xa8},
    };
    int k;

    if (RAM(m, 0x4e03) < 1 || (RAM(m, R_PURSUER) & 0x01))
        return;
    RAM(m, R_PURSUER) = 0x01;
    RAM(m, R_PURSUER_WAIT) = 0xff;
    RAM(m, R_PURSUER_LEAVE) = 0xff;
    k = RAM(m, R_LEVEL) % 6;
    RAM(m, 0x4fcc) = start[k].shape;
    RAM(m, 0x4fcd) = start[k].color;
    RAM(m, OBJ_PURSUER) = start[k].x;
    RAM(m, OBJ_PURSUER + 1) = start[k].y;
}

static void remove_pursuer(cr_machine *m)
{
    RAM(m, R_PURSUER_WAIT) = 0;
    RAM(m, R_PURSUER_LEAVE) = 0;
    RAM(m, OBJ_PURSUER) = RAM(m, OBJ_PURSUER + 1) = 0;
    RAM(m, 0x4fcc) = RAM(m, 0x4fcd) = 0;
    RAM(m, R_PURSUER) = 0xff;
}

/* 1075: every 16 frames, two countdowns after which it gives up. */
void cr_pursuer_timeout(cr_machine *m)
{
    int expired = 0;

    if (m->ram.v.frame_lo & 0x0f)       /* (frame 3 polls the protection) */
        return;
    if (RAM(m, R_PURSUER_LEAVE) != 0)
        expired = --RAM(m, R_PURSUER_LEAVE) == 0;
    if (!expired) {
        if (RAM(m, R_PURSUER_WAIT) == 0 || --RAM(m, R_PURSUER_WAIT) != 0)
            return;
        if (RAM(m, R_LEVEL) >= 3)       /* it stays on later levels */
            return;
    }
    remove_pursuer(m);
    cr_sfx_c_start(m);
}

/* 116A: the player runs into it. */
void cr_pursuer_catch(cr_machine *m)
{
    /* the "caught" sprite by level */
    static const struct { uint8_t shape, color; } caught[6] = {
        {0xcc, 0x09}, {0x88, 0x14}, {0x68, 0x09},
        {0xa8, 0x07}, {0xcc, 0x09}, {0x24, 0x19},
    };
    uint8_t a, b, saved_shape, saved_color;
    int k;

    if (ends_match(RAM(m, R_PURSUER)))
        return;
    a = RAM(m, OBJ_PURSUER + OBJ_LIMIT);
    b = RAM(m, OBJ_PLAYER + OBJ_LIMIT);
    if ((a ^ b) & 0x80) {
        uint8_t v = (a | b) & 0x0f;
        if (!(v == 9 || v == 6 || v == 1 || v == 2 || v == 4 || v == 8))
            return;
    }
    if (signed_distance(RAM(m, OBJ_PURSUER), RAM(m, OBJ_PLAYER)) >= 4
        || signed_distance(RAM(m, OBJ_PURSUER + 1), RAM(m, OBJ_PLAYER + 1)) >= 4)
        return;

    k = RAM(m, R_LEVEL) % 6;
    RAM(m, 0x4fcc) = caught[k].shape;
    RAM(m, 0x4fcd) = caught[k].color;
    RAM(m, R_PURSUER) |= 0x80;
    RAM(m, R_PURSUER_WAIT) = 0x1f;
    RAM(m, R_PURSUER_LEAVE) = 0x1f;
    cr_add_score(m, 0x0100, 0x4e02);
    cr_double_bonus(m, 0x0100);
    cr_sfx_a_start_85(m);

    /* show the points where the roller was while the game holds */
    saved_shape = RAM(m, 0x4fc4);
    saved_color = RAM(m, 0x4fc5);
    RAM(m, 0x4fc4) = 0x54;
    RAM(m, 0x4fc5) = 0x01;
    cr_wait_ticks(m, 0x60);
    RAM(m, 0x4fc4) = saved_shape;
    RAM(m, 0x4fc5) = saved_color;
}

/* 19C0: on its way out it vanishes on reaching its home square. */
void cr_pursuer_leave(cr_machine *m)
{
    uint16_t home;

    if (ends_match(RAM(m, R_PURSUER)) || (RAM(m, R_PURSUER_LEAVE) & 0xc0))
        return;
    home = (uint16_t)(0x19b4 + (RAM(m, R_LEVEL) % 6) * 2);
    if (RAM(m, OBJ_PURSUER) != m->rom[home]
        || RAM(m, OBJ_PURSUER + 1) != m->rom[home + 1])
        return;
    remove_pursuer(m);
}

/* ---------------------------------------------------------------- footprints */

/* 20CA: on floor or on an older footprint, put `tile`. */
static void stamp(cr_machine *m, uint16_t at, uint8_t tile, uint8_t *added)
{
    if (cr_read(m, at) == 0xff) {
        cr_write(m, at, tile);
        (*added)++;
    } else if (is_footprint(cr_read(m, at))) {
        cr_write(m, at, tile);
    }
}

/* 2132: wide prints: complete a `half` already there, or start on floor. */
static void stamp_half(cr_machine *m, uint16_t at, uint8_t half, uint8_t whole,
                       uint8_t alone, uint8_t *added)
{
    if (cr_read(m, at) == half) {
        cr_write(m, at, whole);
    } else if (cr_read(m, at) == 0xff) {
        cr_write(m, at, alone);
        (*added)++;
    }
}

/* 209D-214F: returns how many new cells were marked. */
static uint8_t draw_print(cr_machine *m, int kind, uint8_t first, uint8_t second)
{
    uint16_t at = (uint16_t)(0x4000 + obj_cell(m, OBJ_PURSUER));
    uint8_t dir, added = 0;

    if (kind != 3) {                    /* two cells */
        stamp(m, at, first, &added);
        stamp(m, (uint16_t)(at + 0x1f), second, &added);
        return added;
    }
    dir = RAM(m, OBJ_PURSUER + OBJ_DIR);
    if (dir & 0x01) {
        stamp_half(m, at, 0xaf, 0xba, 0xac, &added);
        stamp_half(m, (uint16_t)(at + 0x20), 0xaf, 0xbc, 0xad, &added);
    } else if (dir & 0x02) {
        stamp_half(m, at, 0xad, 0xbd, 0xae, &added);
        stamp_half(m, (uint16_t)(at - 1), 0xad, 0xbc, 0xaf, &added);
    } else if (dir & 0x04) {
        stamp_half(m, (uint16_t)(at + 0x20), 0xac, 0xbb, 0xae, &added);
        stamp_half(m, (uint16_t)(at + 0x1f), 0xac, 0xba, 0xaf, &added);
    } else if (dir & 0x08) {
        stamp_half(m, (uint16_t)(at - 1), 0xae, 0xbb, 0xac, &added);
        stamp_half(m, (uint16_t)(at + 0x1f), 0xae, 0xbd, 0xad, &added);
    }
    return added;
}

/* 2157: is any of the four cells around the object already marked? */
static int marked_here(const cr_machine *m)
{
    uint16_t at = (uint16_t)(0x4000 + obj_cell(m, OBJ_PURSUER));

    return is_footprint(cr_read(m, at))
        || is_footprint(cr_read(m, (uint16_t)(at - 1)))
        || is_footprint(cr_read(m, (uint16_t)(at + 0x1f)))
        || is_footprint(cr_read(m, (uint16_t)(at + 0x20)));
}

/* 200A */
void cr_pursuer_footprints(cr_machine *m)
{
    int kind, facing = 0;
    uint8_t dir, entry;
    uint16_t table;

    if (ends_match(RAM(m, R_PURSUER)))
        return;
    cr_sfx_a_start_82(m);
    if (RAM(m, R_PRINTS_LEFT) >= 0x55)          /* enough of them */
        return;
    if (!obj_aligned(m, OBJ_PURSUER))
        return;
    kind = RAM(m, R_LEVEL) % 6;
    if (kind != 3 && marked_here(m))
        return;

    dir = RAM(m, OBJ_PURSUER + OBJ_DIR) & 0x0f;         /* 20C0 */
    if (dir)
        while (!(dir & 1)) {
            dir >>= 1;
            facing++;
        }
    entry = (uint8_t)((kind * 4 + facing) * 2);
    table = (uint16_t)(0x206d + entry);
    RAM(m, R_PRINTS_LEFT) += draw_print(m, kind, m->rom[table], m->rom[table + 1]);
}
