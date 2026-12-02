/* powers.c -- the powerups and bonuses of the extra mode (not part of the
 * original).
 *
 * One thing at a time turns up on painted floor and waits a few seconds: an
 * item to walk over, a prize that runs away, or a trap. None of them is written
 * into video RAM: the tiles decide where one can walk and what is painted, so
 * their pictures are added by the platform layer.
 *
 * Effects on the enemies use what the original already has: the byte where a
 * steering routine leaves the wanted direction, the speed bytes, and the
 * timers that bring a squashed enemy back.
 */
#include "cr_frontend.h"
#include "cr_play.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_showcase.h"
#include "cr_sound.h"
#include "objects.h"
#include "power_walk.h"

#include <stdio.h>
#include <string.h>

/* a game of the extra mode, or its demonstration running a script */
#define PLAYING(m)      ((m)->extra_boards &&                               \
                         ((RAM(m, R_MODE) & 3) || cr_showcase_on(m)))
#define R_LIMIT         (OBJ_PLAYER + OBJ_LIMIT)
#define ENEMY_SPEED     0x4c92          /* 4C92 and 4C94                  */
#define ENEMY_PHASE     0x4ca9          /* 4CA9 and 4CAA                  */
#define ENEMY_FLAT      0x4fee          /* time until a squashed one is back */

static const struct { uint8_t bit; int dx, dy; } way[4] = {
    {1, 0, 1}, {2, 1, 0}, {4, -1, 0}, {8, 0, -1},
};

static int gap(int a, int b)
{
    return a < b ? b - a : a - b;
}

static int player_index(const cr_machine *m)
{
    return (RAM(m, R_MODE) >> 2) & 1;
}

static int random_below(cr_machine *m, unsigned n)
{
    unsigned r = cr_random(m) * 128u;       /* cr_random gives 7 bits    */

    return (int)((r + cr_random(m)) % n);
}

void cr_power_banner_text(const cr_machine *m, char *out, int size)
{
    static const char *const names[CR_POWER_KINDS] = {
        "", "TURBO", "FREEZE", "SHIELD", "PAINT BOMB", "COUNTER ATTACK",
        "DECOY", "GLUE", "LETTER", "PRIZE", "OIL SPILL", "DOUBLE TROUBLE",
        "REVERSE", "DRY ROLLER", "BLACKOUT"
    };
    int what = m->power.banner_text;

    if (what == CR_BANNER_EXTRA_LIFE)
        snprintf(out, (size_t)size, "EXTRA LIFE");
    else if (what == CR_POWER_LETTER)
        snprintf(out, (size_t)size, "LETTER %c",
                 CR_POWER_WORD[m->power.letter % CR_POWER_LETTERS]);
    else
        snprintf(out, (size_t)size, "%s",
                 what < CR_POWER_KINDS ? names[what] : "");
}

static void announce(cr_machine *m, int kind, int text)
{
    m->power.shown = (uint8_t)kind;
    m->power.banner_text = (uint8_t)text;
    m->power.banner = CR_POWER_BANNER_FRAMES;
}

/* Points (a number of tens, as the score counts them) shown where they came. */
static void award(cr_machine *m, int tens, uint8_t x, uint8_t y)
{
    uint16_t bcd = 0;
    int slot = m->power.popup[0].frames <= m->power.popup[1].frames ? 0 : 1;

    for (int shift = 0, v = tens; v; shift += 4, v /= 10)
        bcd |= (uint16_t)((v % 10) << shift);
    if (!cr_showcase_on(m))             /* the demonstration scores nothing */
        cr_add_score(m, bcd, 0x4e02);
    m->power.popup[slot].value = (uint16_t)(tens * 10);
    m->power.popup[slot].x = x;
    m->power.popup[slot].y = y;
    m->power.popup[slot].frames = CR_POWER_POPUP_FRAMES;
}

void cr_power_reset(cr_machine *m)
{
    uint8_t letters[2] = {m->power.letters[0], m->power.letters[1]};

    memset(&m->power, 0, sizeof m->power);
    m->power.letters[0] = letters[0];
    m->power.letters[1] = letters[1];
    m->power.next_frames = CR_POWER_FIRST_FRAMES;
}

void cr_power_new_game(cr_machine *m)
{
    memset(&m->power, 0, sizeof m->power);
    cr_power_reset(m);
}

/* --------------------------------------------------------- walking the board */

/* 1327 for something that is not one of the game's objects. */
static uint8_t limit_at(const cr_machine *m, int x, int y, uint8_t held)
{
    for (int i = 0; i < 20; i++) {
        const uint8_t *e = &m->rom[0x135f + i * 3];
        if (e[0] == (x & 0xfe) && e[1] == (y & 0xfe))
            return e[2];
    }
    return held;
}

/* The ways out of grid point (x, y), as the game finds them for the player. */
static uint8_t open_at(const cr_machine *m, int x, int y, uint8_t held)
{
    cr_machine probe = *m;
    uint8_t open;

    for (int o = OBJ_ENEMY1; o < OBJ_END; o++)
        RAM(&probe, o) = 1;                 /* look at one place only    */
    RAM(&probe, OBJ_PLAYER) = (uint8_t)x;
    RAM(&probe, OBJ_PLAYER + 1) = (uint8_t)y;
    cr_find_open_directions(&probe);
    open = RAM(&probe, OBJ_PLAYER + OBJ_DIR) >> 4;
    return held ? open & held : open;
}

uint8_t cr_power_limit_at(const cr_machine *m, int x, int y, uint8_t held)
{
    return limit_at(m, x, y, held);
}

uint8_t cr_power_open_at(const cr_machine *m, int x, int y, uint8_t held)
{
    return open_at(m, x, y, held);
}

/* Away from the tunnels and the top and bottom openings. */
static int on_board(int x, int y)
{
    return x >= 0x28 && x <= 0xe8 && y >= 0x18 && y <= 0xf0;
}

/* A speed byte as sixteenths of a pixel per frame, and back (see 2679). */
static int speed_rate(uint8_t speed)
{
    return (speed & 0x80 ? 16 : 0) + (speed & 0x0f) + 1;
}

static uint8_t speed_byte(int rate)
{
    return (uint8_t)(rate > 16 ? 0x80 | (rate - 17) : rate - 1);
}

/* ------------------------------------------------------------- paint bomb  */

/* Walk from the player in each open direction, painting every grid point as if
 * the player had gone there, bridges included. */
static void paint_bomb(cr_machine *m)
{
    uint8_t px = RAM(m, OBJ_PLAYER), py = RAM(m, OBJ_PLAYER + 1);
    uint8_t limit = RAM(m, R_LIMIT);

    if (!obj_aligned(m, OBJ_PLAYER))
        return;
    m->power.painting_bomb = 1;             /* does not count for combos */
    cr_paint(m);
    for (int d = 0; d < 4; d++) {
        int x = px, y = py;
        uint8_t held = limit;

        for (int step = 0; step < CR_POWER_BOMB_REACH; step++) {
            if (!(open_at(m, x, y, held) & way[d].bit))
                break;
            for (int k = 1; k <= 8; k++)    /* pick up bridge limits     */
                held = limit_at(m, x + k * way[d].dx, y + k * way[d].dy, held);
            x += 8 * way[d].dx;
            y += 8 * way[d].dy;
            if (x < 0x28 || x > 0xe8 || y < 0x10 || y > 0xf8)
                break;                      /* not into the tunnels      */
            RAM(m, OBJ_PLAYER) = (uint8_t)x;
            RAM(m, OBJ_PLAYER + 1) = (uint8_t)y;
            RAM(m, R_LIMIT) = held;
            cr_paint(m);
        }
        RAM(m, OBJ_PLAYER) = px;
        RAM(m, OBJ_PLAYER + 1) = py;
        RAM(m, R_LIMIT) = limit;
    }
    m->power.painting_bomb = 0;
}

/* ----------------------------------------------------------- enemy copies  */

static int good_spot(const cr_machine *m, int x, int y, int paint, int apart);
static int find_spot(cr_machine *m, int paint, int apart, uint8_t *sx,
                     uint8_t *sy);

/* A copy starts where its enemy is, if that is a corridor, and elsewhere far
 * from the player if not (the enemy is in its nest or squashed). */
static void make_doubles(cr_machine *m)
{
    for (int i = 0; i < 2; i++) {
        uint16_t o = (uint16_t)(OBJ_ENEMY1 + 2 * i);
        int x = (RAM(m, o) + 4) & 0xf8, y = (RAM(m, o + 1) + 4) & 0xf8;
        uint8_t sx = (uint8_t)x, sy = (uint8_t)y;

        m->power.clone[i].alive = 0;
        if (RAM(m, ENEMY_FLAT + i) || !on_board(x, y)
            || !good_spot(m, x, y, 0, 0)) {
            if (!find_spot(m, 0, 64, &sx, &sy))
                continue;
        }
        memset(&m->power.clone[i], 0, sizeof m->power.clone[i]);
        m->power.clone[i].alive = 1;
        m->power.clone[i].x = sx;
        m->power.clone[i].y = sy;
        m->power.clone[i].wait = CR_POWER_DOUBLES_WAIT;
    }
}

static void move_double(cr_machine *m, int i)
{
    cr_powers *p = &m->power;
    int level = RAM(m, R_LEVEL) < 5 ? RAM(m, R_LEVEL) : 5;
    int rate = speed_rate(m->rom[0x1d12 + level * 4]) * 5 / 4;
    int owed;

    if (!p->clone[i].alive)
        return;
    if (p->clone[i].wait) {
        p->clone[i].wait--;
        return;
    }
    if (p->freeze)
        return;
    if (p->counter)
        rate = (rate * 2 + 2) / 3;
    if (p->sticky[(p->clone[i].y + 4) >> 3 & 31][(p->clone[i].x + 4) >> 3 & 31])
        rate = (rate + 1) / 2;
    owed = p->clone[i].pace + (rate > 32 ? 32 : rate);

    for (; owed >= 16; owed -= 16) {
        int x = p->clone[i].x, y = p->clone[i].y;

        if (!((x | y) & 7)) {           /* choose the way                */
            uint8_t open = open_at(m, x, y, p->clone[i].limit);
            uint8_t last = p->clone[i].dir;
            uint8_t back = last == 1 ? 8 : last == 8 ? 1
                           : last == 2 ? 4 : last == 4 ? 2 : 0;
            int tx = p->decoy ? p->decoy_x : RAM(m, OBJ_PLAYER);
            int ty = p->decoy ? p->decoy_y : RAM(m, OBJ_PLAYER + 1);
            int best = -10000;
            uint8_t chosen = 0;

            for (int d = 0; d < 4; d++) {
                int nx = x + 8 * way[d].dx, ny = y + 8 * way[d].dy, score;

                if (!(open & way[d].bit) || !on_board(nx, ny))
                    continue;
                score = gap(nx, tx) + gap(ny, ty);
                /* the second one is less single minded */
                score = (p->counter ? score : -score)
                        + random_below(m, i ? 40 : 8)
                        - (way[d].bit == back ? 1000 : 0);
                if (score > best) {
                    best = score;
                    chosen = way[d].bit;
                }
            }
            p->clone[i].dir = chosen;
        }
        for (int d = 0; d < 4; d++)
            if (p->clone[i].dir == way[d].bit) {
                p->clone[i].x = (uint8_t)(x + way[d].dx);
                p->clone[i].y = (uint8_t)(y + way[d].dy);
            }
        p->clone[i].limit = limit_at(m, p->clone[i].x, p->clone[i].y,
                                     p->clone[i].limit);
    }
    p->clone[i].pace = (uint8_t)owed;
}

/* ----------------------------------------------------------------- picking  */

static void collect_letter(cr_machine *m)
{
    int who = player_index(m);
    uint8_t *have = &m->power.letters[who];

    *have |= (uint8_t)(1 << m->power.letter);
    if (*have != (1 << CR_POWER_LETTERS) - 1) {
        announce(m, CR_POWER_LETTER, CR_POWER_LETTER);
        return;
    }
    if (!cr_showcase_on(m)) {       /* the demonstration leaves the word lit */
        *have = 0;
        RAM(m, who ? R_P2_LIVES : R_P1_LIVES)++;
        cr_draw_lives(m);
    }
    announce(m, CR_POWER_LETTER, CR_BANNER_EXTRA_LIFE);
}

/* What the prize is worth, in tens: 1000 points, 500 more each level. */
static int prize_value(const cr_machine *m)
{
    int level = RAM(m, R_LEVEL) < 8 ? RAM(m, R_LEVEL) : 8;

    return 100 + 50 * level;
}

/* Start an icon on its way from where the player is. Flights never stop the
 * game: they only count frames of play. */
static void start_flight(cr_machine *m, int kind, int letter)
{
    cr_powers *p = &m->power;
    int slot = 0;

    for (int i = 0; i < 6; i++)
        if (!p->flight[i].kind) {
            slot = i;
            break;
        } else if (p->flight[i].age > p->flight[slot].age) {
            slot = i;                       /* all busy: the oldest goes */
        }
    p->flight[slot].kind = (uint8_t)kind;
    p->flight[slot].letter = (uint8_t)letter;
    p->flight[slot].x = RAM(m, OBJ_PLAYER);
    p->flight[slot].y = RAM(m, OBJ_PLAYER + 1);
    p->flight[slot].age = 0;
    p->flight[slot].len = (kind == CR_POWER_BOMB || kind == CR_POWER_PRIZE)
                          ? CR_FLIGHT_BURST_FRAMES : CR_FLIGHT_FRAMES;
}

int cr_power_in_flight(const cr_machine *m, int kind, int letter)
{
    for (int i = 0; i < 6; i++)
        if (m->power.flight[i].kind == kind
            && (kind != CR_POWER_LETTER || m->power.flight[i].letter == letter))
            return 1;
    return 0;
}

static void grant_effect(cr_machine *m, enum cr_power_kind kind);

/* Its own sound in the extra mode; the original's if somebody asks outside. */
static void pick_sound(cr_machine *m, int which)
{
    if (cr_showcase_on(m))              /* the demonstration is silent   */
        return;
    if (m->extra_boards)
        cr_power_sfx_start(m, which);
    else if (which == CR_SFX_TRAP)
        cr_sfx_c_start(m);
    else
        cr_sfx_a_start_85(m);
}

void cr_power_grant(cr_machine *m, enum cr_power_kind kind)
{
    int letter = m->power.letter % CR_POWER_LETTERS;

    if (m->extra_boards && kind > CR_POWER_NONE && kind < CR_POWER_KINDS)
        start_flight(m, kind, letter);
    grant_effect(m, kind);
}

static void grant_effect(cr_machine *m, enum cr_power_kind kind)
{
    cr_powers *p = &m->power;

    switch (kind) {
    case CR_POWER_TURBO:  p->turbo = CR_POWER_TURBO_FRAMES;     break;
    case CR_POWER_FREEZE: p->freeze = CR_POWER_FREEZE_FRAMES;   break;
    case CR_POWER_SHIELD: p->shield = 1;                        break;
    case CR_POWER_BOMB:   paint_bomb(m);                        break;
    case CR_POWER_COUNTER:
        p->counter = CR_POWER_COUNTER_FRAMES;
        p->squashed = 0;
        break;
    case CR_POWER_DECOY:
        p->decoy = CR_POWER_DECOY_FRAMES;
        p->decoy_x = RAM(m, OBJ_PLAYER);
        p->decoy_y = RAM(m, OBJ_PLAYER + 1);
        break;
    case CR_POWER_GLUE:   p->trail = CR_POWER_TRAIL_FRAMES;     break;
    case CR_POWER_LETTER:
        collect_letter(m);
        pick_sound(m, CR_SFX_LETTER);
        return;
    case CR_POWER_PRIZE:
        award(m, prize_value(m), RAM(m, OBJ_PLAYER), RAM(m, OBJ_PLAYER + 1));
        break;
    case CR_POWER_OIL:
    case CR_POWER_DOUBLES:
    case CR_POWER_REVERSE:
    case CR_POWER_DRY:
    case CR_POWER_BLACKOUT:                     /* the traps             */
        if (kind == CR_POWER_OIL) {
            p->slow = CR_POWER_SLOW_FRAMES;
        } else if (kind == CR_POWER_DOUBLES) {
            p->doubles = CR_POWER_DOUBLES_FRAMES;
            make_doubles(m);
        } else if (kind == CR_POWER_REVERSE) {
            p->reverse = CR_POWER_REVERSE_FRAMES;
        } else if (kind == CR_POWER_DRY) {
            p->dry = CR_POWER_DRY_FRAMES;
        } else {
            p->blackout = CR_POWER_BLACKOUT_FRAMES;
        }
        announce(m, kind, kind);
        pick_sound(m, CR_SFX_TRAP);
        return;
    default:              return;
    }
    announce(m, kind, kind);
    pick_sound(m, CR_SFX_POWER);
}

/* ------------------------------------------------------------ what appears  */

/* May something appear at grid point (x, y)? On floor (painted if `paint` is
 * set), not on a bridge and at least `apart` from the player. */
static int good_spot(const cr_machine *m, int x, int y, int paint, int apart)
{
    static const int around[4] = {0, -1, 0x1f, 0x20};
    uint8_t high = (uint8_t)(x - 0x10), low = (uint8_t)~(y - 0x10);
    int at;

    if (x == 0x88 && y >= 0x48 && y <= 0x80)
        return 0;
    if ((y == 0x98 || y == 0xc0) && x >= 0x70 && x <= 0xa0)
        return 0;
    if (gap(x, RAM(m, OBJ_PLAYER)) + gap(y, RAM(m, OBJ_PLAYER + 1)) < apart)
        return 0;
    high = (uint8_t)(((high >> 3) | (high << 5)) & 0x1f);
    at = ((high << 8) | low) >> 3;
    if (at < 0x40 || at >= 0x3a0)
        return 0;
    for (int i = 0; i < 4; i++) {
        uint8_t t = m->vram[at + around[i]];
        uint8_t c = m->cram[at + around[i]] & 0x1f;

        if (!(t >= 0xfc || t == 0xd2 || (t >= 0xcc && t <= 0xcf)))
            return 0;
        if (paint && c != 2 && c != 4 && c != 6)
            return 0;
    }
    return 1;
}

int cr_power_good_spot(const cr_machine *m, int x, int y, int paint, int apart)
{
    return good_spot(m, x, y, paint, apart);
}

/* A random good spot. Returns 0 if there is none. */
static int find_spot(cr_machine *m, int paint, int apart, uint8_t *sx,
                     uint8_t *sy)
{
    uint8_t xs[640], ys[640];
    unsigned n = 0, pick;

    for (int x = 0x28; x <= 0xe8; x += 8)
        for (int y = 0x18; y <= 0xf0; y += 8)
            if (n < sizeof xs && good_spot(m, x, y, paint, apart)) {
                xs[n] = (uint8_t)x;
                ys[n++] = (uint8_t)y;
            }
    if (!n)
        return 0;
    pick = (unsigned)random_below(m, n);
    *sx = xs[pick];
    *sy = ys[pick];
    return 1;
}

/* How often each kind turns up, out of the sum. */
static const uint8_t weight[CR_POWER_KINDS] = {
    0,
    3, 2, 2, 2,             /* turbo, freeze, shield, bomb               */
    2, 2, 2,                /* counterattack, decoy, glue                */
    6,                      /* letters: five are needed                  */
    2, 2,                   /* prize, oil                                */
    2, 2, 1, 1              /* doubles, reverse, dry, blackout           */
};

static int pick_kind(cr_machine *m)
{
    int total = 0, r, kind;

    for (kind = 1; kind < CR_POWER_KINDS; kind++)
        total += weight[kind];
    r = random_below(m, (unsigned)total);
    for (kind = 1; r >= weight[kind]; kind++)
        r -= weight[kind];
    return kind;
}

/* One of the letters the player still lacks. */
static uint8_t pick_letter(cr_machine *m)
{
    uint8_t have = m->power.letters[player_index(m)];
    uint8_t missing[CR_POWER_LETTERS];
    unsigned n = 0;

    for (int i = 0; i < CR_POWER_LETTERS; i++)
        if (!(have & (1 << i)))
            missing[n++] = (uint8_t)i;
    return n ? missing[random_below(m, n)] : 0;
}

/* Put something somewhere. Returns 0 if there is no place for it yet. */
static int appear(cr_machine *m)
{
    cr_powers *p = &m->power;

    if (!find_spot(m, 1, 48, &p->x, &p->y))
        return 0;
    p->item = (uint8_t)pick_kind(m);
    p->item_frames = p->item >= CR_POWER_PRIZE ? CR_POWER_LONG_FRAMES
                     : CR_POWER_ITEM_FRAMES;
    if (p->item == CR_POWER_LETTER)
        p->letter = pick_letter(m);
    p->dir = p->limit = p->step = 0;
    return 1;
}

static void vanish(cr_machine *m)
{
    m->power.item = CR_POWER_NONE;
    m->power.next_frames = CR_POWER_NEXT_FRAMES;
}

/* The prize wanders the corridors, three pixels every four frames. With the
 * player near it makes for wherever is farther from them, turning back if need
 * be. */
static void run_away(cr_machine *m)
{
    cr_powers *p = &m->power;

    if ((++p->step & 3) == 0)
        return;
    if (!((p->x | p->y) & 7)) {
        uint8_t open = open_at(m, p->x, p->y, p->limit);
        uint8_t back = p->dir == 1 ? 8 : p->dir == 8 ? 1
                       : p->dir == 2 ? 4 : p->dir == 4 ? 2 : 0;
        int near = gap(p->x, RAM(m, OBJ_PLAYER))
                   + gap(p->y, RAM(m, OBJ_PLAYER + 1)) < 80;
        int best = -10000;
        uint8_t chosen = 0;

        for (int d = 0; d < 4; d++) {
            int x = p->x + 8 * way[d].dx, y = p->y + 8 * way[d].dy, score;

            if (!(open & way[d].bit) || !on_board(x, y))
                continue;
            if (near)
                score = gap(x, RAM(m, OBJ_PLAYER))
                        + gap(y, RAM(m, OBJ_PLAYER + 1)) + random_below(m, 12)
                        - (way[d].bit == back ? 20 : 0);
            else
                score = random_below(m, 64) - (way[d].bit == back ? 1000 : 0);
            if (score > best) {
                best = score;
                chosen = way[d].bit;
            }
        }
        p->dir = chosen;
    }
    for (int d = 0; d < 4; d++)
        if (p->dir == way[d].bit) {
            p->x = (uint8_t)(p->x + way[d].dx);
            p->y = (uint8_t)(p->y + way[d].dy);
        }
    p->limit = limit_at(m, p->x, p->y, p->limit);
}

/* Is the player on what lies on the board? */
static int reached(const cr_machine *m)
{
    const cr_powers *p = &m->power;
    uint8_t x = RAM(m, OBJ_PLAYER), y = RAM(m, OBJ_PLAYER + 1);

    if (RAM(m, R_RIDING) != 0)
        return 0;
    if (p->item != CR_POWER_PRIZE)
        return x == p->x && y == p->y;
    /* the prize moves: close enough, and not one over and one under */
    return gap(x, p->x) + gap(y, p->y) < 8
           && !((RAM(m, R_LIMIT) ^ p->limit) & 0x80);
}

static void item_frame(cr_machine *m)
{
    cr_powers *p = &m->power;

    if (!p->item) {
        if (cr_showcase_on(m))          /* the script puts them          */
            return;
        if (p->next_frames)
            p->next_frames--;
        else if (!appear(m))
            p->next_frames = 60;            /* try again in a second     */
        return;
    }
    if (p->item == CR_POWER_PRIZE)
        run_away(m);
    if (reached(m)) {
        enum cr_power_kind kind = (enum cr_power_kind)p->item;

        vanish(m);
        cr_power_grant(m, kind);
    } else if (--p->item_frames == 0) {
        vanish(m);
    }
}

/* ------------------------------------------------------------------ enemies */

/* The grid point an enemy is at or nearest to. */
static int on_trail(const cr_machine *m, uint16_t o)
{
    int x = (RAM(m, o) + 4) >> 3 & 31, y = (RAM(m, o + 1) + 4) >> 3 & 31;

    return m->power.sticky[y][x] != 0;
}

/* Leave a wanted direction that goes towards (tx, ty), or away from it. */
static void head(cr_machine *m, uint16_t o, int tx, int ty, int away)
{
    uint8_t dir = RAM(m, o + OBJ_DIR);
    uint8_t open = dir >> 4;
    uint8_t limit = RAM(m, o + OBJ_LIMIT);
    int x = RAM(m, o), y = RAM(m, o + 1), best = -10000;
    uint8_t chosen = 0;

    if (!obj_aligned(m, o))
        return;
    if (limit)
        open &= limit;
    for (int d = 0; d < 4; d++) {
        int distance, score;

        if (!(open & way[d].bit))
            continue;
        distance = gap(x + 8 * way[d].dx, tx) + gap(y + 8 * way[d].dy, ty);
        score = (away ? distance : -distance)
                + ((dir & 0x0f) == way[d].bit); /* when equal, go on     */
        if (score > best) {
            best = score;
            chosen = way[d].bit;
        }
    }
    if (chosen)
        RAM(m, o + OBJ_DIR + 1) = chosen;
}

/* The joystick the other way round. Every interrupt leaves the direction the
 * stick asks for at 4FD5 (10 when it is centred). */
static void reverse_stick(cr_machine *m)
{
    uint8_t d = RAM(m, R_DIR_BIT);

    RAM(m, R_DIR_BIT) = d == 1 ? 8 : d == 8 ? 1 : d == 2 ? 4 : d == 4 ? 2 : d;
}

/* After the original's steering, which these effects override. */
void cr_power_steer(cr_machine *m)
{
    const cr_powers *p = &m->power;

    if (!PLAYING(m))
        return;
    if (p->reverse && !cr_showcase_on(m))   /* it has no joystick: see
                                             * showcase.c             */
        reverse_stick(m);
    if (!p->counter && !p->decoy && !p->doubles)
        return;
    for (uint16_t o = OBJ_ENEMY1; o <= OBJ_ENEMY2; o += 2) {
        if (p->counter)
            head(m, o, RAM(m, OBJ_PLAYER), RAM(m, OBJ_PLAYER + 1), 1);
        else if (p->decoy)
            head(m, o, p->decoy_x, p->decoy_y, 0);
        else                            /* doubled: straight at the player */
            head(m, o, RAM(m, OBJ_PLAYER), RAM(m, OBJ_PLAYER + 1), 0);
    }
}

/* ------------------------------------------------------------------ speeds  */

/* The original sets the speeds again at the end of every frame, so what is
 * written here lasts for one movement. */
static void set_pace(cr_machine *m)
{
    const cr_powers *p = &m->power;
    int rate = speed_rate(RAM(m, 0x4fce));

    if (p->turbo) {             /* half a pixel more than on painted floor */
        int level = RAM(m, R_LEVEL) < 5 ? RAM(m, R_LEVEL) : 5;
        int usual = speed_rate(m->rom[0x1d11 + level * 4]);

        rate = (usual > rate ? usual : rate) + 8;
        if (rate > 32)
            rate = 32;
    }
    if (p->slow)
        rate = (rate + 1) / 2;
    if (p->turbo || p->slow)
        RAM(m, 0x4fce) = speed_byte(rate);

    for (int i = 0; i < 2; i++) {
        uint16_t o = (uint16_t)(OBJ_ENEMY1 + 2 * i);
        uint16_t at = (uint16_t)(ENEMY_SPEED + 2 * i);
        int enemy = speed_rate(RAM(m, at)), changed = 0;

        if (RAM(m, ENEMY_FLAT + i))         /* squashed: stays put       */
            continue;
        if (p->doubles) {                   /* a quarter faster          */
            enemy = enemy * 5 / 4;
            if (enemy > 32)
                enemy = 32;
            changed = 1;
        }
        if (p->counter) {                   /* frightened: two thirds    */
            enemy = (enemy * 2 + 2) / 3;
            changed = 1;
        }
        if (on_trail(m, o)) {
            enemy = (enemy + 1) / 2;
            changed = 1;
        }
        if (changed)
            RAM(m, at) = speed_byte(enemy);
        if (p->freeze) {
            RAM(m, at) = 0;
            /* even speed 0 creeps: keep the step pattern at its start */
            RAM(m, ENEMY_PHASE + i) = 0;
        }
    }
}

/* ------------------------------------------------------------------- frame  */

static void count_down(uint16_t *t)
{
    if (*t)
        (*t)--;
}

void cr_power_frame(cr_machine *m)
{
    cr_powers *p = &m->power;

    if (!PLAYING(m))
        return;
    count_down(&p->banner);
    count_down(&p->grace);
    for (int i = 0; i < 6; i++)
        if (p->flight[i].kind && ++p->flight[i].age >= p->flight[i].len)
            p->flight[i].kind = 0;
    for (int i = 0; i < 2; i++)
        if (p->popup[i].frames)
            p->popup[i].frames--;
    if (p->combo_idle < CR_COMBO_PAUSE) {
        p->combo_idle++;
    } else {
        p->combo_cells = 0;
        p->combo_bonus = 0;
    }
    if (m->ram.v.frame_lo & 1)              /* the marks wear off        */
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++)
                if (p->sticky[y][x])
                    p->sticky[y][x]--;

    item_frame(m);

    if (p->trail && obj_aligned(m, OBJ_PLAYER))
        p->sticky[RAM(m, OBJ_PLAYER + 1) >> 3][RAM(m, OBJ_PLAYER) >> 3] =
            CR_POWER_TRAIL_FRAMES / 2;
    set_pace(m);
    if (p->doubles) {
        move_double(m, 0);
        move_double(m, 1);
    }
    count_down(&p->doubles);
    count_down(&p->reverse);
    count_down(&p->dry);
    count_down(&p->blackout);
    count_down(&p->turbo);
    count_down(&p->slow);
    count_down(&p->freeze);
    count_down(&p->counter);
    count_down(&p->decoy);
    count_down(&p->trail);
}

/* ------------------------------------------------------------------- combo  */

int cr_power_combo(const cr_machine *m)
{
    int cells = m->power.combo_cells;

    return cells >= CR_COMBO_X3 ? 3 : cells >= CR_COMBO_X2 ? 2 : 1;
}

/* The game scores one ten for every four new cells; a combo adds one or two
 * tens more. */
void cr_power_painted(cr_machine *m, int cells)
{
    cr_powers *p = &m->power;
    int bonus;

    if (!PLAYING(m) || !cells || p->painting_bomb)
        return;
    p->combo_idle = 0;
    if (p->combo_cells < 1000)
        p->combo_cells = (uint16_t)(p->combo_cells + cells);
    bonus = p->combo_bonus + cells * (cr_power_combo(m) - 1);
    for (; bonus >= 4; bonus -= 4)
        if (!cr_showcase_on(m))
            cr_add_score(m, 0x0001, 0x4e02);
    p->combo_bonus = (uint8_t)bonus;
}

/* ------------------------------------------------------------------- touch  */

static void break_shield(cr_machine *m)
{
    m->power.shield = 0;
    m->power.grace = CR_POWER_GRACE_FRAMES;
    cr_sfx_c_start(m);
}

int cr_power_double_touch(cr_machine *m)
{
    cr_powers *p = &m->power;

    if (!PLAYING(m) || !p->doubles)
        return 0;
    for (int i = 0; i < 2; i++) {
        if (!p->clone[i].alive || p->clone[i].wait
            || gap(RAM(m, OBJ_PLAYER), p->clone[i].x)
               + gap(RAM(m, OBJ_PLAYER + 1), p->clone[i].y) >= 8
            || ((RAM(m, R_LIMIT) ^ p->clone[i].limit) & 0x80))
            continue;
        if (p->counter) {                       /* a copy just goes      */
            p->clone[i].alive = 0;
            cr_sfx_a_start_81(m);
            award(m, p->squashed++ ? 40 : 20, p->clone[i].x, p->clone[i].y);
        } else if (p->shield) {
            break_shield(m);
        } else if (!p->grace && !cr_showcase_on(m)) {
            return 1;
        }
    }
    return 0;
}

int cr_power_touch(cr_machine *m, uint16_t enemy)
{
    cr_powers *p = &m->power;
    int which = enemy == OBJ_ENEMY2;

    if (!PLAYING(m))
        return 0;
    if (p->counter) {                       /* squash it, as a roller does */
        RAM(m, ENEMY_FLAT + which) = 0xff;
        RAM(m, enemy + OBJ_SHAPE) |= 0x08;
        RAM(m, enemy + OBJ_SHAPE + 1) = 0x10;
        cr_sfx_a_start_81(m);
        award(m, p->squashed++ ? 40 : 20, RAM(m, enemy), RAM(m, enemy + 1));
        return 1;
    }
    if (p->grace)
        return 1;
    if (!p->shield)
        return cr_showcase_on(m);       /* its roller is not caught      */
    break_shield(m);
    return 1;
}
