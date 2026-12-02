/* power_art.c -- how the powerups and bonuses of the extra mode look. The
 * original has no such graphics: these were drawn for the port. */
#include "cr_platform.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_showcase.h"
#include "cr_ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <string.h>

/* 16x16 like the game's sprites: a blue outline and a few flat colours of the
 * game's palette. B blue, W white, Y yellow, R red, C cyan, G green,
 * O orange, P pink, K black; '.' transparent. */
typedef const char *const picture[16];

static picture art_turbo = {
    "........BBBBBBB.",
    ".......BWYYYYYB.",
    "......BWYYYYYB..",
    ".....BWYYYYYB...",
    "....BWYYYYYB....",
    "...BWYYYYYBBBB..",
    "..BWYYYYYYYYYB..",
    ".BWYYYYYYYYYB...",
    ".BBBBBWYYYYB....",
    ".....BWYYYB.....",
    "....BWYYYB......",
    "....BWYYB.......",
    "...BWYYB........",
    "...BWYB.........",
    "..BWBB..........",
    "..BB............",
};

static picture art_freeze = {
    ".......BB.......",
    "....BB.WC.BB....",
    "....BCBCCBCB....",
    ".BB..BCCCCB..BB.",
    ".BCB..BCCB..BCB.",
    "..BCCB.CC.BCCB..",
    ".BBBCCCCCCCCBBB.",
    "BWCCCCCWWCCCCCCB",
    "BCCCCCCWWCCCCCWB",
    ".BBBCCCCCCCCBBB.",
    "..BCCB.CC.BCCB..",
    ".BCB..BCCB..BCB.",
    ".BB..BCCCCB..BB.",
    "....BCBCCBCB....",
    "....BB.CW.BB....",
    ".......BB.......",
};

static picture art_shield = {
    "BBBBBBBBBBBBBBBB",
    "BYYYYYYYYYYYYYYB",
    "BYRRRRRYYRRRRRYB",
    "BYRRRRRYYRRRRRYB",
    "BYRRRRRYYRRRRRYB",
    "BYRRRRRYYRRRRRYB",
    "BYYYYYYYYYYYYYYB",
    "BYYYYYYYYYYYYYYB",
    "BYRRRRRYYRRRRRYB",
    ".BYRRRRYYRRRRYB.",
    ".BYRRRRYYRRRRYB.",
    "..BYRRRYYRRRYB..",
    "...BYRRYYRRYB...",
    "....BYRYYRYB....",
    ".....BBYYBB.....",
    ".......BB.......",
};

static picture art_bomb = {
    "............R.R.",
    ".............R..",
    "..........BBR.R.",
    ".........BB.....",
    "......BBBBB.....",
    "....BBBBBBBBB...",
    "...BBBBBBBBBBB..",
    "..BBWWBBBBBBBBB.",
    "..BWWBBBBBBBBBB.",
    "..BWBBBBBBBBBBB.",
    "..BBBBBBBBBBBBB.",
    "..BBBBBBBBBBBBB.",
    "...BBBBBBBBBBB..",
    "....BBBBBBBBB...",
    "......BBBBB.....",
    "................",
};

static picture art_star = {
    ".......BB.......",
    "......BYYB......",
    "......BYYB......",
    ".....BYYYYB.....",
    "BBBBBBYRRYBBBBBB",
    "BYYYYYRRRRYYYYYB",
    ".BYYYRRRRRRYYYB.",
    "..BYYRRRRRRYYB..",
    "...BYYRRRRYYB...",
    "...BYYYRRYYYB...",
    "..BYYYYYYYYYYB..",
    "..BYYYBBBBYYYB..",
    ".BYYBB....BBYYB.",
    ".BYB........BYB.",
    ".BB..........BB.",
    "................",
};

static picture art_glue = {
    "......BB........",
    ".....BRRB.......",
    "......BB........",
    ".....BWWB.......",
    "....BWWWWB......",
    "...BWWWWWWB.....",
    "..BWWWWWWWWB....",
    "..BWRRRRRRWB....",
    "..BWRWWWWRWB....",
    "..BWRRRRRRWB....",
    "..BWWWWWWWWB....",
    "..BWWWWWWWWB....",
    "..BWWWWWWWWB....",
    "...BBBBBBBB.....",
    "................",
    "................",
};

static picture art_candy = {
    "................",
    "................",
    ".....BBBBBB.....",
    "BB..BRRWWRRB..BB",
    "BWBBRRWWRRRRBBWB",
    "BWWBRWWRRRRWBWWB",
    "BWRBWWRRRRWWBRWB",
    "BWWBWRRRRWWRBWWB",
    "BWBBRRRRWWRRBBWB",
    "BB..BRRWWRRB..BB",
    ".....BBBBBB.....",
    "......B..B......",
    ".....B....B.....",
    "....BB....BB....",
    "................",
    "................",
};

static picture art_candy_step = {
    "................",
    "................",
    ".....BBBBBB.....",
    "BB..BRRWWRRB..BB",
    "BWBBRRWWRRRRBBWB",
    "BWWBRWWRRRRWBWWB",
    "BWRBWWRRRRWWBRWB",
    "BWWBWRRRRWWRBWWB",
    "BWBBRRRRWWRRBBWB",
    "BB..BRRWWRRB..BB",
    ".....BBBBBB.....",
    "......B..B......",
    "......B..B......",
    ".....BB..BB.....",
    "................",
    "................",
};

static picture art_oil = {
    "................",
    "................",
    "................",
    "......BBBB......",
    "....BBKKKKB.....",
    "...BKKWWKKKBBB..",
    "..BKKWKKKKKKKKB.",
    ".BKKKKKKKKKKKKB.",
    "BKKKKKKKKKKKKKKB",
    "BKKKKKKKKKKWKKKB",
    ".BBKKKKKKKKKKKB.",
    "...BKKKKBBKKBB..",
    "....BBBB..BB....",
    ".............BB.",
    "............BKKB",
    ".............BB.",
};

static picture art_scared = {
    ".....BBBBBB.....",
    "...BBBBBBBBBB...",
    "..BBBBBBBBBBBB..",
    "..BWWWBBBBWWWB..",
    ".BBWBWBBBBWBWBB.",
    ".BBWWWBBBBWWWBB.",
    ".BBBBBBBBBBBBBB.",
    ".BBWWBBWWBBWWBB.",
    ".BWBBWWBBWWBBWB.",
    ".BBBBBBBBBBBBBB.",
    "..BBBBBBBBBBBB..",
    "...BBBBBBBBBB...",
    "....BBBBBBBB....",
    ".....BBBBBB.....",
    "......BBBB......",
    ".......BB.......",
};

static picture art_doubles = {
    "................",
    "..BBB......BBB..",
    ".BKKKB....BKKKB.",
    "BKKKKKB..BKKKKKB",
    "BKRKRKB..BKRKRKB",
    "BKRKRKB..BKRKRKB",
    "BKKKKKB..BKKKKKB",
    "BKKKKKB..BKKKKKB",
    ".BKKKB....BKKKB.",
    ".BKKKB....BKKKB.",
    "..BKB......BKB..",
    "..BKB......BKB..",
    "...B........B...",
    "................",
    "................",
    "................",
};

static picture art_reverse = {
    ".....BBBBBB.....",
    "...BBKKKKKKBB...",
    "..BKKKKKKKKKKB..",
    ".BKKKKRKKKKKKKB.",
    ".BKKKRRKKKKKKKB.",
    "BKKKRRRRRRRRKKKB",
    "BKKKKRRKKKKKKKKB",
    "BKKKKKRKKRKKKKKB",
    "BKKKKKKKKRRKKKKB",
    "BKKKRRRRRRRRKKKB",
    "BKKKKKKKKRRKKKKB",
    ".BKKKKKKKRKKKKB.",
    ".BKKKKKKKKKKKKB.",
    "..BKKKKKKKKKKB..",
    "...BBKKKKKKBB...",
    ".....BBBBBB.....",
};

static picture art_dry = {
    "................",
    "..BBBBBBBBBBBB..",
    ".BKKKKKKKKKKKKB.",
    ".BKRKKKKKKKKRKB.",
    ".BKKRKKKKKKRKKB.",
    ".BKKKRKKKKRKKKB.",
    ".BKKKKRKKRKKKKB.",
    ".BKKKKKRRKKKKKB.",
    ".BKKKKKRRKKKKKB.",
    ".BKKKKRKKRKKKKB.",
    ".BKKKRKKKKRKKKB.",
    ".BKKRKKKKKKRKKB.",
    "..BBBBBBBBBBBB..",
    ".......BB.......",
    ".......BB.......",
    "......BBBB......",
};

static picture art_blackout = {
    ".....BBBBBB.....",
    "...BBKKKKKKBB...",
    "..BKKOOKKKKKKB..",
    "..BKOKKKKKKKKB..",
    ".BKKOKKKKKKKKKB.",
    ".BKKKKKKKKKKKKB.",
    ".BKKKKKKKKKKKKB.",
    "..BKKKKKKKKKKB..",
    "..BKKKKKKKKKKB..",
    "...BKKKKKKKKB...",
    "....BKKKKKKB....",
    ".....BOOOOB.....",
    ".....BBBBBB.....",
    ".....BOOOOB.....",
    "......BBBB......",
    "................",
};

/* entries of the game's own palette; entry 0 is black */
enum {
    RED = 1, PINK = 3, BLACK = 4, CYAN = 5, SKY = 6, ORANGE = 7, YELLOW = 9,
    BLUE = 11, GREEN = 12, WHITE = 15
};

/* the colour of each kind, for its name and its time bar */
static const uint8_t tint[CR_POWER_KINDS + 1] = {
    0, YELLOW, CYAN, WHITE, RED, YELLOW, CYAN, PINK, YELLOW, RED,
    RED, RED, RED, RED, RED,                    /* the traps             */
    GREEN                                       /* "EXTRA LIFE"          */
};

static uint32_t colour(const cr_assets *a, int index)
{
    const uint8_t *p = a->palette[index];

    return 0xff000000u | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static void dot(uint32_t *fb, int x, int y, uint32_t c)
{
    if (x >= 0 && x < CR_SCREEN_W && y >= 0 && y < CR_SCREEN_H)
        fb[y * CR_SCREEN_W + x] = c;
}

/* A dot that, like the sprites, keeps off the status lines. */
static void field_dot(uint32_t *fb, int x, int y, uint32_t c)
{
    if (y >= 16 && y < CR_SCREEN_H - 16)
        dot(fb, x, y, c);
}

static int palette_of(char c)
{
    switch (c) {
    case 'B': return BLUE;
    case 'W': return WHITE;
    case 'Y': return YELLOW;
    case 'R': return RED;
    case 'C': return CYAN;
    case 'G': return GREEN;
    case 'O': return ORANGE;
    case 'P': return PINK;
    case 'K': return BLACK;
    default:  return -1;
    }
}

/* A picture with its top left corner at (x, y). */
static void draw(const cr_assets *a, uint32_t *fb, picture art, int x, int y)
{
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            int index = palette_of(art[j][i]);
            if (index >= 0)
                dot(fb, x + i, y + j, colour(a, index));
        }
}

/* A coin with a letter of the game on it; unlit, only its outline and the
 * letter in blue. */
static void draw_coin(const cr_assets *a, uint32_t *fb, char letter,
                      int x, int y, int lit)
{
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            double d = hypot(i - 7.5, j - 7.5);
            if (d <= 7.6)
                dot(fb, x + i, y + j,
                    colour(a, d > 6.4 ? BLUE : lit ? YELLOW : BLACK));
        }
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++)
            if (a->tiles[(uint8_t)letter][j * 8 + i])
                dot(fb, x + 4 + i, y + 4 + j, colour(a, lit ? RED : BLUE));
}

/* The decoy: the player's roller in other colours. `plot` decides whether it
 * keeps off the status lines. */
static void draw_decoy(const cr_assets *a, uint32_t *fb, int x, int y,
                       void (*plot)(uint32_t *, int, int, uint32_t))
{
    static const int pens[4] = {-1, CYAN, BLUE, WHITE};

    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            int pen = a->sprites[62][j * 16 + i];
            if (a->clut[1 * 4 + pen] & 15)
                plot(fb, x + i, y + j, colour(a, pens[pen]));
        }
}

/* The icon of a kind, as shown on the board and among the active effects. */
static void draw_icon(const cr_machine *m, const cr_assets *a, uint32_t *fb,
                      int kind, int x, int y)
{
    switch (kind) {
    case CR_POWER_TURBO:   draw(a, fb, art_turbo, x, y);               break;
    case CR_POWER_FREEZE:  draw(a, fb, art_freeze, x, y);              break;
    case CR_POWER_SHIELD:  draw(a, fb, art_shield, x, y);              break;
    case CR_POWER_BOMB:    draw(a, fb, art_bomb, x, y);                break;
    case CR_POWER_COUNTER: draw(a, fb, art_star, x, y);                break;
    case CR_POWER_DECOY:   draw_decoy(a, fb, x, y, dot);               break;
    case CR_POWER_GLUE:    draw(a, fb, art_glue, x, y);                break;
    case CR_POWER_LETTER:
        draw_coin(a, fb,
                  CR_POWER_WORD[m->power.letter % CR_POWER_LETTERS], x, y,
                  1);
        break;
    case CR_POWER_PRIZE:
        draw(a, fb, m->power.item_frames & 8 ? art_candy : art_candy_step,
             x, y);
        break;
    case CR_POWER_OIL:     draw(a, fb, art_oil, x, y);                 break;
    case CR_POWER_DOUBLES: draw(a, fb, art_doubles, x, y);             break;
    case CR_POWER_REVERSE: draw(a, fb, art_reverse, x, y);             break;
    case CR_POWER_DRY:     draw(a, fb, art_dry, x, y);                 break;
    case CR_POWER_BLACKOUT: draw(a, fb, art_blackout, x, y);           break;
    default:               break;
    }
}

/* Where on screen the 16x16 box of an object is. */
static void box(uint8_t ox, uint8_t oy, int *x, int *y)
{
    *x = 240 - ox;
    *y = 272 - oy;
}

static int shown(const cr_machine *m)
{
    return m->extra_boards && ((RAM(m, R_MODE) & 3) || cr_showcase_on(m));
}

/* Inside one of the places where the corridor passes under a bridge. */
static int under_bridge(uint8_t x, uint8_t y, uint8_t limit)
{
    if (!(limit & 0x80))
        return 0;
    return (x == 0x88 && y >= 0x4a && y < 0x78)
           || ((y == 0x98 || y == 0xc0) && x >= 0x76 && x < 0x9a);
}

static void frost(const cr_assets *a, uint32_t *fb, int x, int y);

/* Bubbles on the sticky points. */
static void draw_trail(const cr_machine *m, const cr_assets *a, uint32_t *fb)
{
    static const int at[2][2] = {{2, 3}, {9, 10}};

    for (int gy = 0; gy < 32; gy++)
        for (int gx = 0; gx < 32; gx++) {
            int left = m->power.sticky[gy][gx], x, y;

            if (!left || (left < 45 && !(left & 4)))
                continue;
            box((uint8_t)(gx * 8), (uint8_t)(gy * 8), &x, &y);
            for (int k = 0; k < 2; k++)
                for (int j = 0; j < 4; j++)
                    for (int i = 0; i < 4; i++) {
                        int corner = (i == 0 || i == 3) && (j == 0 || j == 3);
                        int rim = i == 0 || i == 3 || j == 0 || j == 3;
                        if (!corner)
                            field_dot(fb, x + at[k][0] + i, y + at[k][1] + j,
                                      colour(a, rim ? BLUE : PINK));
                    }
        }
}

/* The copies of the enemies: the game's own enemy sprite, turned like theirs. */
static void draw_doubles(const cr_machine *m, const cr_assets *a,
                         uint32_t *fb)
{
    const cr_powers *p = &m->power;

    if (!p->doubles || (p->doubles < 90 && (p->doubles & 8)))
        return;
    for (int i = 0; i < 2; i++) {
        uint8_t dir = p->clone[i].dir, shape = 0xe0;
        int color = i ? 5 : 7, x, y;

        if (!p->clone[i].alive || (p->clone[i].wait & 8)
            || under_bridge(p->clone[i].x, p->clone[i].y, p->clone[i].limit))
            continue;
        if (dir & 0x01)      shape = 0xe4;
        else if (dir & 0x02) shape = 0xe2;
        else if (dir & 0x08) shape = 0xe5;
        box(p->clone[i].x, p->clone[i].y, &x, &y);
        for (int j = 0; j < 16; j++)
            for (int k = 0; k < 16; k++) {
                int pen = a->sprites[shape >> 2][((shape & 1) ? 15 - j : j) * 16
                                                 + ((shape & 2) ? 15 - k : k)];
                int index = p->counter ? palette_of(art_scared[j][k])
                            : a->clut[color * 4 + pen] & 15 ? a->clut[color * 4 + pen] & 15
                            : -1;
                if (index >= 0)
                    field_dot(fb, x + k, y + j, colour(a, index));
            }
        if (p->freeze)
            frost(a, fb, x, y);
    }
}

/* Everything out of the player's reach goes dark; it flickers at both ends. */
static void blackout(const cr_machine *m, uint32_t *fb)
{
    uint16_t left = m->power.blackout;
    int cx, cy;

    if (!left || ((left < 60 || left > CR_POWER_BLACKOUT_FRAMES - 30)
                  && (left & 4)))
        return;
    box(RAM(m, 0x4fe4), RAM(m, 0x4fe5), &cx, &cy);
    cx += 8;
    cy += 8;
    for (int y = 16; y < CR_SCREEN_H - 16; y++)
        for (int x = 0; x < CR_SCREEN_W; x++) {
            int r = (x - cx) * (x - cx) + (y - cy) * (y - cy);

            if (r > 44 * 44 || (r > 34 * 34 && ((x ^ y) & 1)))
                fb[y * CR_SCREEN_W + x] = 0xff000000u;
        }
}

/* What lies, walks or was left on the board: under the sprites. */
void cr_power_draw_item(const cr_machine *m, const cr_assets *a,
                        uint32_t *fb)
{
    const cr_powers *p = &m->power;
    int x, y;

    if (!shown(m))
        return;
    draw_trail(m, a, fb);
    draw_doubles(m, a, fb);
    if (p->decoy && (p->decoy > 90 || (p->decoy & 8))) {
        box(p->decoy_x, p->decoy_y, &x, &y);
        draw_decoy(a, fb, x, y, field_dot);
    }
    if (!p->item)
        return;
    if (p->item_frames < 150 && !(p->item_frames & 8))
        return;                         /* blinks before it goes         */
    if (p->item == CR_POWER_PRIZE && under_bridge(p->x, p->y, p->limit))
        return;
    box(p->x, p->y, &x, &y);
    draw_icon(m, a, fb, p->item, x, y);
}

/* During a counterattack the enemies look frightened: if hardware sprite `n`
 * is one of them, draw that instead and return nonzero. */
int cr_power_draw_sprite(const cr_machine *m, const cr_assets *a,
                         uint32_t *fb, int n, int sx, int sy)
{
    uint8_t shape = m->ram.b[0x3f0 + n * 2];
    uint8_t color = m->ram.b[0x3f0 + n * 2 + 1];
    uint16_t left = m->power.counter;

    if (!shown(m) || !left || (left < 90 && (left & 8)))
        return 0;
    for (int o = 0x4fe8; o <= 0x4fea; o += 2) {
        uint8_t own = RAM(m, o - 0x20);
        int dx = m->spr_xy[n * 2] - RAM(m, o);
        int dy = m->spr_xy[n * 2 + 1] - RAM(m, o + 1);

        /* the registers are a frame behind the object, give or take */
        if ((own & 0x08) || color != RAM(m, o - 0x1f)
            || (shape & 0xfc) != (own & 0xfc)
            || dx < -4 || dx > 4 || dy < -4 || dy > 4)
            continue;
        for (int j = 0; j < 16; j++)
            for (int i = 0; i < 16; i++) {
                int index = palette_of(art_scared[j][i]);
                if (index >= 0)
                    field_dot(fb, sx + i, sy + j, colour(a, index));
            }
        return 1;
    }
    return 0;
}

/* A ring around the player: shielded, or getting away after it broke. */
static void ring(uint32_t *fb, int cx, int cy, uint32_t color)
{
    for (int y = -11; y <= 11; y++)
        for (int x = -11; x <= 11; x++) {
            int r = x * x + y * y;
            if (r >= 90 && r <= 118)
                dot(fb, cx + x, cy + y, color);
        }
}

/* Ice at the corners of a frozen enemy. */
static void frost(const cr_assets *a, uint32_t *fb, int x, int y)
{
    for (int i = 0; i < 5; i++)
        for (int k = 0; k < 4; k++) {
            int px = x + (k & 1 ? 16 - i : i - 1);
            int py = y + (k & 2 ? 16 : -1);
            int qx = x + (k & 1 ? 16 : -1);
            int qy = y + (k & 2 ? 16 - i : i - 1);
            dot(fb, px, py, colour(a, i < 2 ? WHITE : SKY));
            dot(fb, qx, qy, colour(a, i < 2 ? WHITE : SKY));
        }
}

/* The game's letters with a blue outline, centred on `cx`. */
static void outlined(const cr_assets *a, uint32_t *fb, const char *text,
                     int cx, int y, int index)
{
    int width = 8 * (int)strlen(text);
    int x = cx - width / 2;

    if (x < 1)
        x = 1;
    if (x + width > CR_SCREEN_W - 1)
        x = CR_SCREEN_W - 1 - width;
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; text[k]; k++) {
            char c = text[k];
            int tile = c >= '0' && c <= '9' ? c - '0' : (uint8_t)c;

            for (int j = 0; j < 8 && c != ' '; j++)
                for (int i = 0; i < 8; i++) {
                    int px = x + k * 8 + i, py = y + j;
                    if (!a->tiles[tile][j * 8 + i])
                        continue;
                    if (pass) {
                        dot(fb, px, py, colour(a, index));
                    } else {
                        dot(fb, px - 1, py, colour(a, BLUE));
                        dot(fb, px + 1, py, colour(a, BLUE));
                        dot(fb, px, py - 1, colour(a, BLUE));
                        dot(fb, px, py + 1, colour(a, BLUE));
                    }
                }
        }
}

/* Where the word PAINT starts: as far right as the level icon and the number
 * of levels finished allow. */
static int paint_left(const cr_machine *m)
{
    int finished = RAM(m, R_LEVEL_ICONS);
    int taken = finished ? 16 * CR_EXTRA_LEVEL_ICONS
                           + 8 * cr_level_digits(finished) : 0;

    return CR_SCREEN_W - taken - 16 * CR_POWER_LETTERS;
}

typedef struct { int kind, left, full; } effect;

/* What is active, in the order it is shown. */
static int active_effects(const cr_machine *m, effect *out)
{
    const cr_powers *p = &m->power;
    const effect active[] = {
        {CR_POWER_DOUBLES, p->doubles, CR_POWER_DOUBLES_FRAMES},
        {CR_POWER_REVERSE, p->reverse, CR_POWER_REVERSE_FRAMES},
        {CR_POWER_DRY, p->dry, CR_POWER_DRY_FRAMES},
        {CR_POWER_BLACKOUT, p->blackout, CR_POWER_BLACKOUT_FRAMES},
        {CR_POWER_TURBO, p->turbo, CR_POWER_TURBO_FRAMES},
        {CR_POWER_FREEZE, p->freeze, CR_POWER_FREEZE_FRAMES},
        {CR_POWER_COUNTER, p->counter, CR_POWER_COUNTER_FRAMES},
        {CR_POWER_DECOY, p->decoy, CR_POWER_DECOY_FRAMES},
        {CR_POWER_GLUE, p->trail, CR_POWER_TRAIL_FRAMES},
        {CR_POWER_OIL, p->slow, CR_POWER_SLOW_FRAMES},
        {CR_POWER_SHIELD, p->shield, 1},
    };
    int n = 0;

    for (size_t i = 0; i < sizeof active / sizeof active[0] && n < 2; i++)
        if (active[i].left)
            out[n++] = active[i];
    return n;
}

static int effect_x(const cr_machine *m, int slot)
{
    return paint_left(m) - 16 * (slot + 1);
}

/* What is active, with the time left: just left of PAINT, room for two. An
 * icon still flying there is left out until it lands. */
static void indicators(const cr_machine *m, const cr_assets *a, uint32_t *fb)
{
    effect list[2];
    int n = active_effects(m, list);

    for (int slot = 0; slot < n; slot++) {
        int x = effect_x(m, slot), y = CR_SCREEN_H - 18;

        if (cr_power_in_flight(m, list[slot].kind, 0))
            continue;
        draw_icon(m, a, fb, list[slot].kind, x, y);
        for (int k = 0; k < list[slot].left * 14 / list[slot].full; k++)
            dot(fb, x + 1 + k, y + 17, colour(a, tint[list[slot].kind]));
    }
}

/* PAINT in the coins that turn up on the board, the player's ones lit: in the
 * two bottom rows, as far right as the level icon and number allow. A letter
 * still flying there lights up when it lands. */
static void letters(const cr_machine *m, const cr_assets *a, uint32_t *fb)
{
    uint8_t have = m->power.letters[(RAM(m, R_MODE) >> 2) & 1];
    int left = paint_left(m);

    for (int n = 0; n < CR_POWER_LETTERS; n++)
        draw_coin(a, fb, CR_POWER_WORD[n], left + 16 * n, CR_SCREEN_H - 16,
                  ((have >> n) & 1) && !cr_power_in_flight(m, CR_POWER_LETTER, n));
}

/* ------------------------------------------------------------------ flights */

static uint32_t scratch[CR_SCREEN_W * 16];

/* The icon, alone on a transparent 16x16 square (0 is transparent). */
static void sample(const cr_machine *m, const cr_assets *a, int kind,
                   int letter)
{
    cr_machine look = *m;                   /* draw_icon reads the item  */

    memset(scratch, 0, sizeof scratch);
    look.power.letter = (uint8_t)letter;
    look.power.item_frames = 8;
    draw_icon(&look, a, scratch, kind, 0, 0);
}

static unsigned hash(unsigned v)
{
    v ^= v >> 15; v *= 0x2c1b3c6du;
    v ^= v >> 12; v *= 0x297a2d39u;
    return v ^ (v >> 15);
}

/* The sampled icon at `size` pixels wide, centred on (cx, cy); `shine` is the
 * diagonal that turns white, -1 for none. */
static void blit_scaled(const cr_assets *a, uint32_t *fb, int cx, int cy,
                        int size, int shine)
{
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            int si = i * 16 / size, sj = j * 16 / size;
            uint32_t c = scratch[sj * CR_SCREEN_W + si];

            if (!c)
                continue;
            if (shine >= 0 && abs(si + sj - shine) < 2)
                c = colour(a, WHITE);
            dot(fb, cx - size / 2 + i, cy - size / 2 + j, c);
        }
}

static void circle(uint32_t *fb, int cx, int cy, int r, uint32_t c)
{
    for (int y = -r - 1; y <= r + 1; y++)
        for (int x = -r - 1; x <= r + 1; x++) {
            double d = hypot(x, y);

            if (d >= r - 0.5 && d < r + 0.5)
                dot(fb, cx + x, cy + y, c);
        }
}

static void spark(const cr_assets *a, uint32_t *fb, int x, int y, int big,
                  int index)
{
    for (int j = 0; j < (big ? 2 : 1); j++)
        for (int i = 0; i < (big ? 2 : 1); i++)
            dot(fb, x + i, y + j, colour(a, index));
}

/* Where the icon is `t` frames into its flight: top left of the 16x16 box. */
static void flight_path(int sx, int sy, int dx, int dy, int len, int t,
                        int *x, int *y)
{
    double u = (double)(t - 6) / (len - 12);
    double e;

    if (u < 0)
        u = 0;
    if (u > 1)
        u = 1;
    e = u < 0.5 ? 2 * u * u : 1 - 2 * (1 - u) * (1 - u);    /* ease in/out */
    *x = (int)(sx + (dx - sx) * e + 0.5);
    *y = (int)(sy - 8 + (dy - sy + 8) * e - 10 * sin(M_PI * e) + 0.5);
}

/* One icon on its way: a burst where it was picked up, a pop, the flight with
 * a trail of coloured squares, and a landing with ring, sparks and a shine. */
static void draw_flight(const cr_machine *m, const cr_assets *a, uint32_t *fb,
                        int f)
{
    const cr_powers *p = &m->power;
    int kind = p->flight[f].kind, t = p->flight[f].age, len = p->flight[f].len;
    int trap = kind >= CR_POWER_OIL;
    int hues[3] = {trap ? RED : YELLOW, WHITE, trap ? ORANGE : CYAN};
    int sx, sy, dx, dy, x, y, slot = 0, land = len - 6;
    effect list[2];

    box(p->flight[f].x, p->flight[f].y, &sx, &sy);
    if (kind == CR_POWER_LETTER) {
        dx = paint_left(m) + 16 * p->flight[f].letter;
        dy = CR_SCREEN_H - 16;
    } else {
        int n = active_effects(m, list);

        slot = 1;                       /* not shown: it ends up at the edge */
        for (int i = 0; i < n; i++)
            if (list[i].kind == kind)
                slot = i;
        dx = effect_x(m, slot);
        dy = CR_SCREEN_H - 18;
    }
    sample(m, a, kind, p->flight[f].letter);

    /* the shockwave and the sparks where it was picked up */
    if (t < 12) {
        circle(fb, sx + 8, sy + 8, 4 + t * 2, colour(a, hues[t & 1 ? 1 : 0]));
        for (int i = 0; i < 8; i++) {
            double ang = i * M_PI / 4 + (hash((unsigned)(kind * 7 + i)) & 7) / 20.0;
            int r = 5 + t * 2;

            spark(a, fb, sx + 8 + (int)(cos(ang) * r),
                  sy + 8 + (int)(sin(ang) * r), t < 6, hues[i % 3]);
        }
    }
    if (len == CR_FLIGHT_BURST_FRAMES) {                /* bursts only       */
        if (t < 8)
            blit_scaled(a, fb, sx + 8, sy + 8 - t, 16 + t * 2, -1);
        return;
    }
    if (t < 6) {                                        /* the pop           */
        blit_scaled(a, fb, sx + 8, sy + 8 - t * 8 / 6, 16 + t * 2, -1);
        return;
    }
    if (t < land) {                                     /* the flight        */
        int size = 24 - 8 * (t - 6) / (land - 6);

        for (int k = 6; k >= 1; k--) {                  /* the trail         */
            int px, py, s = 6 - k;

            flight_path(sx, sy, dx, dy, len, t - k * 2, &px, &py);
            if (t - k * 2 < 6)
                continue;
            spark(a, fb, px + 8 - s / 2, py + 8 - s / 2, s > 2,
                  hues[k % 3]);
            if (s > 2)
                spark(a, fb, px + 7, py + 7, 1, hues[(k + 1) % 3]);
        }
        flight_path(sx, sy, dx, dy, len, t, &x, &y);
        blit_scaled(a, fb, x + 8, y + 8, size, -1);
        return;
    }
    {                                                   /* the landing       */
        int lt = t - land, bounce = lt < 3 ? 1 : 0;

        blit_scaled(a, fb, dx + 8, dy + 8 - bounce, 22 - lt, lt * 6);
        circle(fb, dx + 8, dy + 8, 6 + lt * 2, colour(a, hues[0]));
        for (int i = 0; i < 4; i++) {
            int r = 6 + lt * 3;

            spark(a, fb, dx + 8 + (i & 1 ? r : -r), dy + 8 + (i & 2 ? r : -r),
                  lt < 3, hues[(i + lt) % 3]);
        }
    }
}

static void draw_flights(const cr_machine *m, const cr_assets *a, uint32_t *fb)
{
    for (int f = 0; f < 6; f++)
        if (m->power.flight[f].kind)
            draw_flight(m, a, fb, f);
}

void cr_power_draw_effects(const cr_machine *m, const cr_assets *a,
                           uint32_t *fb)
{
    const cr_powers *p = &m->power;
    int x, y;

    if (!shown(m))
        return;
    if (p->freeze && (p->freeze > 90 || (p->freeze & 8)))
        for (int o = 0x4fe8; o <= 0x4fea; o += 2) {
            box(RAM(m, o), RAM(m, o + 1), &x, &y);
            frost(a, fb, x, y);
        }
    blackout(m, fb);
    box(RAM(m, 0x4fe4), RAM(m, 0x4fe5), &x, &y);
    if (p->shield || (p->grace && (p->grace & 4)))
        ring(fb, x + 7, y + 8, colour(a, p->shield ? BLUE : RED));
    if (cr_power_combo(m) > 1) {
        char text[3] = {'X', (char)('0' + cr_power_combo(m)), 0};
        outlined(a, fb, text, x + 8, y - 10, YELLOW);
    }
    for (int i = 0; i < 2; i++)
        if (p->popup[i].frames) {
            char text[8];
            int rise = (CR_POWER_POPUP_FRAMES - p->popup[i].frames) / 5;

            snprintf(text, sizeof text, "%d", p->popup[i].value % 100000);
            box(p->popup[i].x, p->popup[i].y, &x, &y);
            outlined(a, fb, text, x + 8, y + 4 - rise, RED);
        }
    indicators(m, a, fb);
    letters(m, a, fb);
    draw_flights(m, a, fb);
    if (p->banner) {                    /* the name of the last one      */
        char name[24];
        int n, col, kind;

        cr_power_banner_text(m, name, sizeof name);
        n = (int)strlen(name);
        col = (CR_SCREEN_W / 8 - n) / 2;
        kind = p->banner_text <= CR_POWER_KINDS ? p->banner_text : 0;
        /* on the bottom wall, where it hides nothing that moves */
        cr_text_box(fb, col - 1, 33, n + 2, 1);
        cr_text_draw(a, fb, col, 33, name, colour(a, tint[kind]));
    }
    if (cr_showcase_caption(m)) {       /* what it is for, on the top    */
        const char *text = cr_showcase_caption(m);
        int n = (int)strlen(text), col = (CR_SCREEN_W / 8 - n) / 2;

        cr_text_box(fb, col, 2, n, 1);
        cr_text_draw(a, fb, col, 2, text, colour(a, WHITE));
    }
}
