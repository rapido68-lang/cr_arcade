/* boards.c -- the extra boards of the PC port.
 *
 * The original game has a single board. The player and the enemies find their
 * way by reading the tiles on screen, so another arrangement of walls and
 * corridors needs no changes in the movement code. What these boards keep from
 * the original: the bridges and everything around them, the scenery, the side
 * and top openings, and the places where the enemy routines have fixed rules.
 *
 * Only the map is stored. Wall outlines are chosen here, with the original
 * tiles, for the cells next to a change.
 */
#include "cr_boards.h"
#include "cr_ramdefs.h"
#include "cr_screen.h"

#include <string.h>

static const cr_board boards[CR_BOARD_COUNT - 1] = {
    {"ENCRUCIJADA", 548, {
        "#############..#############",
        "#..........................#",
        "#..........................#",
        "#..####..####..####..####..#",
        "#..####..####..####..####..#",
        "#..####....................#",
        "#..####....................#",
        "#..####..###x..x###..####..#",
        "............x..x............",
        "............x..x............",
        "#....##..###x..x###..####..#",
        "#....##..###x..x###..####..#",
        "#....##..###x..x###..####..#",
        "#...........x..x...........#",
        "#...........x..x...........#",
        "#..####..###x..x#..##..#####",
        "#..####..###xxxx#..##..#####",
        "#......................#####",
        "#......................#####",
        "#..####..xxxxxxxxxx##..#####",
        ".........x..................",
        ".........x..................",
        "#..##..##xxxxxxxxxx..####..#",
        "#..##..######..####..####..#",
        "#..##..######..####..####..#",
        "#..........................#",
        "#..........................#",
        "#####..##..##..####..####..#",
        "#####..##..##..####..####..#",
        "#####......................#",
        "#####......................#",
        "#############..#############",
    }},
    {"ALMENAS", 512, {
        "#############..#############",
        "#........####..####........#",
        "#........####..####........#",
        "#..####..####..####..####..#",
        "#..####..####..####..####..#",
        "#..####....................#",
        "#..####....................#",
        "#..####..###x..x###..####..#",
        "............x..x............",
        "............x..x............",
        "###..##..###x..x###..####..#",
        "###..##..###x..x###..####..#",
        "###..##..###x..x###..####..#",
        "#...........x..x...........#",
        "#...........x..x...........#",
        "#..####..###x..x#..##..#####",
        "#..####..###xxxx#..##..#####",
        "#......................#####",
        "#......................#####",
        "#..####..xxxxxxxxxx##..#####",
        ".........x..................",
        ".........x..................",
        "#..##..##xxxxxxxxxx..#######",
        "#..##..######..####..#######",
        "#..##..######..####..#######",
        "#..........................#",
        "#..........................#",
        "#####..######..##########..#",
        "#####..######..##########..#",
        "#####......................#",
        "#####......................#",
        "#############..#############",
    }},
    {"ZIGZAG", 520, {
        "#############..#############",
        "#........####..............#",
        "#........####..............#",
        "#..####..####..####..####..#",
        "#..####..####..####..####..#",
        "#..####....................#",
        "#..####....................#",
        "#..####..###x..x###..####..#",
        "............x..x............",
        "............x..x............",
        "#######..###x..x###..####..#",
        "#######..###x..x###..####..#",
        "#######..###x..x###..####..#",
        "#...........x..x...........#",
        "#...........x..x...........#",
        "#..####..###x..x#..##..#####",
        "#..####..###xxxx#..##..#####",
        "#......................#####",
        "#......................#####",
        "#..####..xxxxxxxxxx##..#####",
        ".........x..................",
        ".........x..................",
        "#..##..##xxxxxxxxxx..####..#",
        "#..##..######..####..####..#",
        "#..##..######..####..####..#",
        "#....................####..#",
        "#....................####..#",
        "#####..##..##..####..####..#",
        "#####..##..##..####..####..#",
        "#####......................#",
        "#####......................#",
        "#############..#############",
    }},
};

/* Cells the scenery is drawn over: {left, top, right, bottom}. */
static const uint8_t scenery[][4] = {
    {3, 3, 6, 7},     {21, 10, 25, 14}, {23, 15, 27, 18},
    {8, 22, 11, 24},  {21, 22, 23, 24}, {2, 27, 4, 30},
};

const cr_board *cr_board_get(int n)
{
    return n >= 1 && n < CR_BOARD_COUNT ? &boards[n - 1] : 0;
}

int cr_board_number(const cr_machine *m)
{
    return m->extra_boards ? RAM(m, R_LEVEL) % CR_BOARD_COUNT : 0;
}

static int inside(int x, int y)
{
    return x >= 0 && x < CR_BOARD_W && y >= 0 && y < CR_BOARD_H;
}

static int is_floor_tile(uint8_t t)     { return t >= 0xfc || t == 0xd2; }
static int is_wall_tile(uint8_t t)      { return t >= 0xf0 && t < 0xfc; }
static int is_marker_tile(uint8_t t)    { return t >= 0xcc && t <= 0xcf; }

static int in_scenery(int x, int y)
{
    for (size_t i = 0; i < sizeof scenery / sizeof scenery[0]; i++)
        if (x >= scenery[i][0] && y >= scenery[i][1]
            && x <= scenery[i][2] && y <= scenery[i][3])
            return 1;
    return 0;
}

/* 'W' wall, 'F' floor, 0 anything else (also outside the board) */
static char kind(const char (*g)[CR_BOARD_W], int x, int y)
{
    return inside(x, y) ? g[y][x] : 0;
}

/* The tile that outlines a cell, given its neighbours. */
static int outline(const char (*g)[CR_BOARD_W], int x, int y)
{
    if (g[y][x] == 'W') {
        /* bits: floor above, below, left, right */
        static const int16_t wall[16] = {
            0xf0, 0xf7, 0xf8, 0xfb, 0xfa, 0xf3, 0xf4, 0xf6,
            0xf9, 0xf1, 0xf2, 0xf5, -1, -1, -1, -1,
        };
        return wall[(kind(g, x, y - 1) == 'F') | (kind(g, x, y + 1) == 'F') << 1
                    | (kind(g, x - 1, y) == 'F') << 2
                    | (kind(g, x + 1, y) == 'F') << 3];
    }
    /* floor: round the inner corners */
    int up = kind(g, x, y - 1) == 'W', down = kind(g, x, y + 1) == 'W';
    int left = kind(g, x - 1, y) == 'W', right = kind(g, x + 1, y) == 'W';

    if (up && left)    return 0xfe;
    if (up && right)   return 0xd2;
    if (down && left)  return 0xfd;
    if (down && right) return 0xfc;
    return 0xff;
}

/* Tiles of board `n`, made from the original ones in `orig`. A tile is only
 * replaced where the change of the map calls for a different outline: the
 * original uses special floor tiles at some edges, and a plain one there could
 * be left half painted for ever. */
static void board_tiles(const uint8_t *orig, int n, uint8_t *tiles)
{
    char was[CR_BOARD_H][CR_BOARD_W], g[CR_BOARD_H][CR_BOARD_W];
    uint8_t changed[CR_BOARD_H][CR_BOARD_W] = {{0}};
    const cr_board *b = cr_board_get(n);

    memcpy(tiles, orig, 0x400);
    if (!b)
        return;

    for (int y = 0; y < CR_BOARD_H; y++)
        for (int x = 0; x < CR_BOARD_W; x++) {
            uint8_t t = orig[cr_board_cell(x, y) - 0x4000];
            char old = is_floor_tile(t) ? 'F' : is_wall_tile(t) ? 'W' : 0;
            char is = b->map[y][x] == '#' ? 'W' : b->map[y][x] == '.' ? 'F' : 0;

            was[y][x] = old;
            g[y][x] = old && is ? is : old;
            changed[y][x] = g[y][x] != old;
        }

    for (int y = 0; y < CR_BOARD_H; y++)
        for (int x = 0; x < CR_BOARD_W; x++) {
            int near = 0, t;

            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++)
                    near |= inside(x + i, y + j) && changed[y + j][x + i];
            if (!near || !g[y][x] || in_scenery(x, y))
                continue;
            t = outline((const char (*)[CR_BOARD_W])g, x, y);
            if (!changed[y][x]
                && t == outline((const char (*)[CR_BOARD_W])was, x, y))
                continue;
            if (t >= 0)
                tiles[cr_board_cell(x, y) - 0x4000] = (uint8_t)t;
        }
}

void cr_board_apply(cr_machine *m)
{
    cr_machine orig;
    uint8_t all[CR_BOARD_COUNT][0x400];
    int current = cr_board_number(m);

    if (!m->extra_boards)
        return;
    cr_machine_init(&orig, m->rom);
    cr_fill_video(&orig, 0x40);
    cr_draw_board_base(&orig);
    for (int n = 0; n < CR_BOARD_COUNT; n++)
        board_tiles(orig.vram, n, all[n]);

    for (int y = 0; y < CR_BOARD_H; y++)
        for (int x = 0; x < CR_BOARD_W; x++) {
            int at = cr_board_cell(x, y) - 0x4000;
            uint8_t want = all[current][at];
            int differs = 0;

            /* only the cells where some boards disagree are touched */
            for (int n = 1; n < CR_BOARD_COUNT; n++)
                differs |= all[n][at] != all[0][at];
            if (!differs)
                continue;
            if (is_floor_tile(want)) {
                if (!is_marker_tile(m->vram[at]))
                    m->vram[at] = want;
            } else {
                m->vram[at] = want;
                /* a wall shows no paint; keep what the high bits remember */
                m->cram[at] = (uint8_t)((m->cram[at] & 0xe0) | 0x03);
            }
        }
}
