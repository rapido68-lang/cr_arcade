/* enemy.c -- how the two roaming enemies (and the demonstration player) pick
 * their way, how fast everyone moves, and how enemies come back.
 *
 * A steering routine does not move anything: it writes the direction an object
 * wants into the byte after its direction byte, and cr_choose_directions (243F)
 * turns that into movement. Later routines in the frame override earlier ones.
 */
#include "cr_play.h"
#include "cr_screen.h"
#include "objects.h"

#define DIR1(obj) ((uint16_t)((obj) + OBJ_DIR))
#define WANT(obj) ((uint16_t)((obj) + OBJ_DIR + 1))

/* ---------------------------------------------------------------- wandering */

/* 1058: a random direction as the same bit in both nibbles. */
static uint8_t random_direction(uint8_t r, uint8_t dir)
{
    int n = (r & 3) + 1;
    uint8_t bit = (uint8_t)((0x11 >> n) | (0x11 << (8 - n)));

    if (((dir | bit) & 0x0f) == 0 || ((dir | bit) & 0x0f) == 9)
        bit = (uint8_t)((bit << 1) | (bit >> 7));
    return bit;
}

/* 088F: an object that has stopped picks a new direction at random. */
void cr_enemy_wander(cr_machine *m)
{
    for (uint16_t o = OBJ_ENEMY1; o < OBJ_END; o = obj_next(o)) {
        uint8_t dir, open_high, bit;

        if (!obj_aligned(m, o))
            continue;
        dir = RAM(m, DIR1(o));
        if (dir & 0x0f)
            continue;
        open_high = dir & 0xf0;
        bit = random_direction(cr_random(m), dir);
        RAM(m, WANT(o)) = (uint8_t)((bit & cr_swap_nibbles(open_high)) | open_high);
    }
}

/* 08B7: with no game running, the player turns at random at junctions. */
void cr_demo_steering(cr_machine *m)
{
    uint8_t dir = RAM(m, DIR1(OBJ_PLAYER));
    uint8_t across;

    if (RAM(m, R_MODE) & 0x07)
        return;
    if (obj_straight(dir))
        return;
    across = (dir & 0x06) ? 0x09 : 0x06;        /* 08CC: turn sideways */
    across &= (cr_random(m) & 0x02) ? 0x0c : 0x03;
    RAM(m, WANT(OBJ_PLAYER)) = across;
}

/* 08E1: places the pursuer may not turn into. */
void cr_pursuer_limits(cr_machine *m)
{
    uint8_t mask = 0xff;

    if (!obj_aligned(m, OBJ_PURSUER))
        return;
    for (int i = 0; i < 9; i++) {
        const uint8_t *e = &m->rom[0x0908 + i * 3];
        if (e[0] == RAM(m, OBJ_PURSUER) && e[1] == RAM(m, OBJ_PURSUER + 1)) {
            mask = e[2];
            break;
        }
    }
    RAM(m, DIR1(OBJ_PURSUER)) &= mask;
}

/* ------------------------------------------------------------------ chasing */

/* 1948 / 1951: direction bit that leads from `o` towards `t` on one axis. */
static uint8_t towards_y(const cr_machine *m, uint16_t o, uint16_t t)
{
    uint8_t a = RAM(m, t + 1), b = RAM(m, o + 1);
    return a == b ? 0 : a < b ? 0x08 : 0x01;
}

static uint8_t towards_x(const cr_machine *m, uint16_t o, uint16_t t)
{
    uint8_t a = RAM(m, t), b = RAM(m, o);
    return a == b ? 0 : a < b ? 0x04 : 0x02;
}

/* 191C-1940: first choice (low nibble) along the longer axis, second choice
 * (high nibble) along the other one. */
static uint8_t towards(const cr_machine *m, uint16_t o, uint16_t t)
{
    uint8_t dx = signed_distance(RAM(m, t), RAM(m, o));
    uint8_t dy = signed_distance(RAM(m, t + 1), RAM(m, o + 1));

    if (dy < dx)
        return (uint8_t)(cr_swap_nibbles(towards_y(m, o, t)) | towards_x(m, o, t));
    return (uint8_t)(cr_swap_nibbles(towards_x(m, o, t)) | towards_y(m, o, t));
}

/* 19F6: near some spots, enemies heading for the player may not take every
 * turn; the table depends on where the player is. */
static uint8_t approach_limit(const cr_machine *m, uint16_t o, uint8_t open)
{
    uint8_t px = RAM(m, OBJ_PLAYER), py = RAM(m, OBJ_PLAYER + 1);
    int riding = RAM(m, R_RIDING) != 0;
    uint16_t at;
    int n;

    if (px == 0x88)      { at = riding ? 0x1a54 : 0x1a5a; n = riding ? 13 : 11; }
    else if (py == 0xc0) { at = 0x1a8d; n = 10; }
    else if (py == 0x98) { at = 0x1a99; n = 9; }
    else if (py == 0x60) { at = 0x1a6f; n = riding ? 10 : 8; }
    else
        return open;

    for (; n > 0; n--, at += 3)
        if (m->rom[at] == RAM(m, o) && m->rom[at + 1] == RAM(m, o + 1))
            return open & m->rom[at + 2];
    return open;
}

/* 1907: take the first choice if it is open, otherwise the second. */
static void take_choice(cr_machine *m, uint16_t o, uint8_t choice)
{
    uint8_t open = approach_limit(m, o, RAM(m, DIR1(o)) >> 4);
    uint8_t pick = choice & open;

    if (!pick)
        pick = cr_swap_nibbles(choice) & open;
    if (pick)
        RAM(m, WANT(o)) = pick;
}

/* 1C14: from the second level on, is the player close? */
static int player_near(const cr_machine *m, uint16_t o)
{
    return RAM(m, R_LEVEL) >= 1
        && distance(RAM(m, OBJ_PLAYER), RAM(m, o)) < 0x48
        && distance(RAM(m, OBJ_PLAYER + 1), RAM(m, o + 1)) < 0x48;
}

/* 1C34: choices that lead away from the player. */
static uint8_t away_from_player(const cr_machine *m, uint16_t o)
{
    uint8_t c, flip;

    if (RAM(m, OBJ_PLAYER) == RAM(m, o))
        return 0x24;
    if (RAM(m, OBJ_PLAYER + 1) == RAM(m, o + 1))
        return 0x18;
    c = towards(m, o, OBJ_PLAYER);
    flip = (c & 0x09) ? 0x09 : 0x06;
    c ^= flip;
    flip = (c & 0x90) ? 0x90 : 0x60;
    return c ^ flip;
}

/* 196F/1994: where the pursuer is heading: a fixed home square, except at the
 * start and the end of its visit, when it follows the first enemy. */
static uint16_t pursuer_target(cr_machine *m)
{
    uint16_t at;

    if (ends_match(RAM(m, R_PURSUER)) || (RAM(m, R_PURSUER_LEAVE) & 0xc0))
        return OBJ_ENEMY1;
    at = (uint16_t)(0x19b4 + (RAM(m, R_LEVEL) % 6) * 2);
    RAM(m, 0x4fe0) = m->rom[at];
    RAM(m, 0x4fe1) = m->rom[at + 1];
    return 0x4fe0;
}

/* 18DD: the pursuer. */
static void steer_pursuer(cr_machine *m)
{
    uint8_t choice;

    if (obj_straight(RAM(m, DIR1(OBJ_PURSUER))))
        return;
    if (player_near(m, OBJ_PURSUER))
        choice = away_from_player(m, OBJ_PURSUER);
    else
        choice = towards(m, OBJ_PURSUER, pursuer_target(m));
    take_choice(m, OBJ_PURSUER, choice);
}

static uint8_t enemy_range(const cr_machine *m, uint16_t o)
{
    return (uint8_t)(signed_distance(RAM(m, OBJ_PLAYER), RAM(m, o))
                     + signed_distance(RAM(m, OBJ_PLAYER + 1), RAM(m, o + 1)));
}

/* 181B */
void cr_enemy_chase(cr_machine *m)
{
    uint16_t nearer, farther;

    /* (a protection poll on frame 1 always passes) */
    steer_pursuer(m);

    if (enemy_range(m, OBJ_ENEMY2) >= enemy_range(m, OBJ_ENEMY1)) {  /* 188E */
        nearer = OBJ_ENEMY1;
        farther = OBJ_ENEMY2;
    } else {
        nearer = OBJ_ENEMY2;
        farther = OBJ_ENEMY1;
    }

    /* the nearer enemy starts chasing first */
    if (RAM(m, 0x4e03) == 1 || RAM(m, R_LEVEL) >= 1 || RAM(m, 0x4e04) >= 0x10)
        if (obj_aligned(m, nearer) && !obj_straight(RAM(m, DIR1(nearer))))
            take_choice(m, nearer, towards(m, nearer, OBJ_PLAYER));

    /* the other one joins in later in the board */
    if (RAM(m, 0x4e03) != 1
        && RAM(m, 0x4e04) < (RAM(m, R_LEVEL) < 1 ? 0x20 : 0x10))
        return;
    if (!obj_aligned(m, farther) || obj_straight(RAM(m, DIR1(farther))))
        return;
    {
        uint8_t choice = towards(m, farther, OBJ_PLAYER);

        /* when the enemies line up, the second one takes the other way */
        if (RAM(m, OBJ_ENEMY1) == RAM(m, OBJ_ENEMY2)
            || RAM(m, OBJ_ENEMY1 + 1) == RAM(m, OBJ_ENEMY2 + 1)) {
            if (RAM(m, OBJ_PLAYER) == RAM(m, OBJ_ENEMY2)
                || RAM(m, OBJ_PLAYER + 1) == RAM(m, OBJ_ENEMY2 + 1))
                return;
            choice = cr_swap_nibbles(choice);
        }
        take_choice(m, farther, choice);
    }
}

/* ------------------------------------------------------- in a straight line */

/* 086B: direction from the enemy to a player in the same row or column. */
static uint8_t sight_line(const cr_machine *m, uint16_t o)
{
    if (RAM(m, OBJ_PLAYER) == RAM(m, o))
        return ((RAM(m, OBJ_PLAYER + 1) - RAM(m, o + 1)) & 0x80) ? 0x08 : 0x01;
    if (RAM(m, OBJ_PLAYER + 1) == RAM(m, o + 1))
        return ((RAM(m, OBJ_PLAYER) - RAM(m, o)) & 0x80) ? 0x04 : 0x02;
    return 0;
}

/* 3AFD/3B1D: after several rides, an enemy at a certain distance from the
 * player turns round instead. */
static uint8_t wary_turn(const cr_machine *m, uint16_t o, uint8_t dir)
{
    uint8_t rides = RAM(m, 0x4c9e);
    uint16_t range;
    uint8_t pos;

    if (RAM(m, o) != 0x88) {
        pos = RAM(m, o);
        range = 0x3b32;
    } else {
        pos = RAM(m, o + 1);
        range = 0x3b3e;
    }
    range = (uint16_t)(range + ((rides < 0x0a ? rides : 0x0a) & 0x0e));
    if (pos < m->rom[range] || pos >= m->rom[range + 1])
        return dir;
    if (RAM(m, R_LEVEL) < 1 && RAM(m, 0x4e0f) < 1)      /* 1AC5 */
        return dir;
    return dir ^ ((dir & 0x06) ? 0x06 : 0x09);
}

/* 0D73: with four squashes, an enemy beside a parked roller heads for it. */
static uint8_t guard_roller(const cr_machine *m, uint16_t o, uint8_t dir)
{
    if (RAM(m, R_SQUASHES) < 4 || RAM(m, R_LEVEL) == 0)
        return dir;
    if (RAM(m, o + 1) != 0x60 || RAM(m, OBJ_PLAYER + 1) != 0x60)
        return dir;
    if (RAM(m, OBJ_PLAYER) == 0x58)
        return cr_read(m, 0x4174) == 0xdc ? 0x02 : dir;
    if (RAM(m, OBJ_PLAYER) == 0xb8)
        return cr_read(m, 0x4294) == 0xde ? 0x04 : dir;
    return dir;
}

/* 081A */
static void charge(cr_machine *m, uint16_t o)
{
    uint8_t toward = sight_line(m, o);
    uint8_t squashes, dir;
    int turn_now = 0;

    if (!toward)
        return;
    squashes = RAM(m, R_SQUASHES);
    if (squashes >= 4)
        turn_now = obj_aligned(m, o);
    if (!turn_now && squashes >= 2) {
        uint8_t v = RAM(m, o) != 0x88 ? RAM(m, o) : RAM(m, o + 1);
        turn_now = (v & 0x0f) == 8;
    }
    if (!turn_now && obj_straight(RAM(m, DIR1(o))))
        return;

    if (RAM(m, R_RIDING) != 0)
        toward = wary_turn(m, o, toward);
    else
        toward = guard_roller(m, o, toward);
    dir = RAM(m, DIR1(o));
    if ((dir >> 4) & toward)
        RAM(m, WANT(o)) = toward;
}

/* 0800: only from the three main lines of the board. */
void cr_enemy_charge(cr_machine *m)
{
    uint8_t y = RAM(m, OBJ_PLAYER + 1);

    if (RAM(m, OBJ_PLAYER) != 0x88 && y != 0x60 && y != 0xc0)
        return;
    charge(m, OBJ_ENEMY1);
    charge(m, OBJ_ENEMY2);
}

/* ------------------------------------------------------------- side tunnels */

typedef struct { uint8_t first, second; } choices;

/* 1B33: the way round through a tunnel or the top and bottom openings when
 * player and enemy are on opposite sides. */
static choices wrap_route(const cr_machine *m, uint16_t o)
{
    choices c = {0, 0};
    uint8_t px = RAM(m, OBJ_PLAYER), py = RAM(m, OBJ_PLAYER + 1);
    uint8_t ex = RAM(m, o), ey = RAM(m, o + 1);
    uint8_t line;

    if (!obj_aligned(m, o))
        return c;

    if (px < 0x50) {                            /* player far left  */
        if (ex < 0xc0)
            return c;
        if (py >= 0x90) { if (ey < 0xb0) return c; line = 0xc0; }
        else            { if (ey >= 0xb0) return c; line = 0x60; }
    } else if (px >= 0xc0) {                    /* player far right */
        if (ex >= 0x50)
            return c;
        if (py >= 0xb0) { if (ey < 0x90) return c; line = 0xc0; }
        else            { if (ey >= 0x90) return c; line = 0x60; }
    } else {                                    /* top and bottom   */
        if (py < 0x40) {
            if (ey < 0xd0)
                return c;
        } else if (py < 0xd0 || ey >= 0x40) {
            return c;
        }
        if (ex < 0x88) {
            c.first = 0x02;
        } else {
            c.second = 0x04;
            c.first = (ey & 0x80) ? 0x01 : 0x08;
        }
        return c;
    }

    if (ey < line) {
        c.first = 0x01;
    } else {
        c.second = 0x08;
        c.first = (ex & 0x80) ? 0x02 : 0x04;
    }
    return c;
}

/* 1B14 */
static void use_tunnel(cr_machine *m, uint16_t o)
{
    choices c = wrap_route(m, o);
    uint8_t dir, open;

    if (!c.first)
        return;
    dir = RAM(m, DIR1(o));
    if (obj_straight(dir))
        return;
    open = dir >> 4;
    if (open & c.first)
        RAM(m, WANT(o)) = open & c.first;
    else if (open & c.second)
        RAM(m, WANT(o)) = open & c.second;
}

/* 1AE0: second level on. */
void cr_enemy_tunnels(cr_machine *m)
{
    /* tamper check left over from the protection, player 2 only */
    if ((RAM(m, R_MODE) & 0x04) && (m->ram.v.frame_lo & 0x3f) == 0x31) {
        uint8_t ticks = m->ram.v.prot_ticks;

        if (RAM(m, 0x4cda) != ticks) {
            RAM(m, 0x4cda) = ticks;
            RAM(m, 0x4cdb) = 0;
        } else if (++RAM(m, 0x4cdb) == 0) {
            RAM(m, 0x4c1f) = 0xdb;              /* corrupts the mode */
            RAM(m, R_MODE) = 0x4c;
            RAM(m, 0x4cdb) = ticks;
            RAM(m, 0x4cdc) = 0;
        }
    }
    use_tunnel(m, OBJ_ENEMY1);
    use_tunnel(m, OBJ_ENEMY2);
}

/* ------------------------------------------------------------ special spots */

/* 0DF9: one record of the table: if a given tile is at a given cell, the enemy
 * is at a given place and the player inside a box (but not right next to the
 * enemy), these are the directions to take. */
static uint8_t dodge_directions(const cr_machine *m, uint16_t rec, uint16_t o)
{
    uint8_t px = RAM(m, OBJ_PLAYER), py = RAM(m, OBJ_PLAYER + 1);
    const uint8_t *r = &m->rom[rec];

    if (distance(px, RAM(m, o)) < 0x14 && distance(py, RAM(m, o + 1)) < 0x14)
        return 0;
    if (cr_read(m, (uint16_t)(r[0] | (r[1] << 8))) != r[2])
        return 0;
    if (r[3] ? RAM(m, o) != r[3] : RAM(m, o + 1) != r[4])
        return 0;
    if (px >= r[5] || px < r[6] || py >= r[7] || py < r[8])
        return 0;
    return r[9];
}

/* 0DAA: after five squashes the enemies learn to avoid loaded bridges. */
void cr_enemy_dodge(cr_machine *m)
{
    uint8_t squashes = RAM(m, R_SQUASHES);
    uint16_t table;

    if (squashes < 5)
        return;
    table = squashes < 7 ? 0x0e45 : squashes < 9 ? 0x0e6d : 0x0e95;
    for (uint16_t o = OBJ_ENEMY1; o <= OBJ_ENEMY2; o += 2)
        for (int i = 0; i < 4; i++) {
            uint8_t want = dodge_directions(m, (uint16_t)(table + i * 10), o);
            if (want) {
                want &= RAM(m, DIR1(o)) >> 4;
                if (want)
                    RAM(m, WANT(o)) = want;
                break;
            }
        }
}

/* 1C5B: with the player waiting at one side, an enemy on the other side does
 * not stay on its line. */
void cr_enemy_side_step(cr_machine *m)
{
    uint8_t px = RAM(m, OBJ_PLAYER), py = RAM(m, OBJ_PLAYER + 1);

    for (uint16_t o = OBJ_ENEMY1; o <= OBJ_ENEMY2; o += 2) {
        uint8_t ex = RAM(m, o), ey = RAM(m, o + 1);
        int hit;

        if (py >= 0x61)
            continue;
        if (px == 0x58)
            hit = ex == 0x48 && (ey == 0x78 || ey == 0x98);
        else if (px == 0xc8)
            hit = ex == 0xb8 && (ey == 0xc0 || ey == 0x98 || ey == 0x78);
        else
            hit = 0;
        if (hit)
            RAM(m, WANT(o)) = 0x08;
    }
}

/* ------------------------------------------------------------------- speeds */

/* 1CB6: speeds for the level; the player is slower on unpainted floor. */
void cr_set_speeds(cr_machine *m)
{
    uint8_t level = RAM(m, R_LEVEL), step = level;
    const uint8_t *entry;
    uint16_t at;
    uint8_t speed;

    if (level >= 2 && level < 5                         /* 1D8C */
        && RAM(m, 0x4e03) != 0 && RAM(m, 0x4e04) >= 0x10)
        step++;
    if (step >= 6)
        step = 5;
    entry = &m->rom[0x1d11 + step * 4];
    speed = entry[0];

    at = (uint16_t)(0x4000 + obj_cell(m, OBJ_PLAYER));  /* 1D29 */
    if ((cr_read(m, at) & cr_read(m, (uint16_t)(at - 1))
         & cr_read(m, (uint16_t)(at + 0x1f))
         & cr_read(m, (uint16_t)(at + 0x20))) == 0xff) {
        speed--;                                        /* 1D77 */
        if (!(cr_read(m, IO_DSW1) & 0x10) || level >= 1)
            speed--;
    } else if (level >= 5 && (level & 3)) {
        speed--;
    }
    RAM(m, 0x4fce) = speed;
    RAM(m, 0x4c92) = entry[1];
    RAM(m, 0x4c94) = entry[2];
    RAM(m, 0x4c96) = entry[3];
    /* the protection poll that follows always passes */
}

/* ------------------------------------------------------------------ revival */

/* 39AE: bring a squashed enemy back at the top of the board. */
static void revive(cr_machine *m, int which)
{
    uint16_t o = (uint16_t)(OBJ_ENEMY1 + which * 2);

    RAM(m, 0x4ff0 + which) = 0;                 /* restart its sequence */
    RAM(m, o + OBJ_SHAPE) = 0x48;
    RAM(m, o + OBJ_SHAPE + 1) = 0x09;
    RAM(m, o) = which ? 0x70 : 0xa0;
    RAM(m, o + 1) = 0xb0;
    RAM(m, o + OBJ_LIMIT) = 0;
    RAM(m, DIR1(o)) = 0x10;
    cr_fill_constant(m, 0x456a, 0x1d, 0x1a, 4); /* 1029 */
    cr_fill_constant(m, 0x462a, 0x1d, 0x1a, 4);
}

/* 3986: the timers at 4FEE/4FEF, started when an enemy is squashed. */
void cr_enemy_revive(cr_machine *m)
{
    if (RAM(m, 0x4fee) != 0) {
        if (--RAM(m, 0x4fee) == 0)
            revive(m, 0);
        else
            RAM(m, 0x4c92) = 0;                 /* frozen meanwhile */
    }
    if (RAM(m, 0x4fef) != 0) {
        if (--RAM(m, 0x4fef) == 0)
            revive(m, 1);
        else
            RAM(m, 0x4c94) = 0;
    }
}

/* 1BCD */
static void leave_nest(cr_machine *m, int which)
{
    uint16_t o = (uint16_t)(OBJ_ENEMY1 + which * 2);

    RAM(m, o + 1) = 0xb0;
    if ((uint8_t)(RAM(m, 0x4ff0 + which) + 1) != 0)
        return;
    RAM(m, o + OBJ_SHAPE) = 0xe0;
    if (which == 0) {
        RAM(m, o + OBJ_SHAPE + 1) = 0x07;
        cr_fill_constant(m, 0x462a, 0x1d, 0x19, 4);
    } else {
        RAM(m, o + OBJ_SHAPE + 1) = 0x05;
        cr_fill_constant(m, 0x456a, 0x1d, 0x19, 4);
    }
}

/* 1BB0: while the counters at 4FF0/4FF1 run, each enemy waits in its nest. */
void cr_enemy_release(cr_machine *m)
{
    if ((uint8_t)(RAM(m, 0x4ff0) + 1) != 0) {
        RAM(m, 0x4ff0)++;
        RAM(m, OBJ_ENEMY1) = 0xa0;
        leave_nest(m, 0);
    }
    if ((uint8_t)(RAM(m, 0x4ff1) + 1) != 0) {
        RAM(m, 0x4ff1)++;
        RAM(m, OBJ_ENEMY2) = 0x70;
        leave_nest(m, 1);
    }
}
