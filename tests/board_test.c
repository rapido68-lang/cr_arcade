/* board_test.c -- the extra boards have no counterpart in the original, so
 * they are checked by playing them: a player that cannot be caught walks to
 * whatever is left to paint, level after level. */
#include <stdio.h>
#include <string.h>

#include "board_test.h"
#include "cr_boards.h"
#include "cr_demo.h"
#include "cr_showcase.h"
#include "cr_frontend.h"
#include "cr_game.h"
#include "cr_platform.h"
#include "cr_play.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_screen.h"
#include "cr_system.h"

#define CHECK(c)                                                           \
    do {                                                                   \
        if (!(c)) {                                                        \
            printf("FAIL board_test.c:%d: %s (level %d, board %d)\n",      \
                   __LINE__, #c, RAM(m, R_LEVEL), cr_board_number(m));     \
            return 1;                                                      \
        }                                                                  \
    } while (0)

#define PLAYER_X 0x4fe4
#define PLAYER_Y 0x4fe5
#define PURSUER  0x4fec

static const struct { uint8_t bit; int dx, dy; } way[4] = {
    {1, 0, 1}, {2, 1, 0}, {4, -1, 0}, {8, 0, -1},
};

/* Where the player can go. Near the bridges the original forbids some turns,
 * depending on how one got there, so a place is a grid point plus that limit. */
#define LIMITS 8
#define STATES (32 * 32 * LIMITS)

typedef struct {
    uint8_t seen[32][32];           /* grid points reached               */
    int     next[STATES][4];        /* state after each way, or -1       */
    uint8_t limit[LIMITS];
    int     limits, points, dead_ends;
} graph;

static int state_of(graph *g, int x, int y, uint8_t limit)
{
    int i = 0;

    while (i < g->limits && g->limit[i] != limit)
        i++;
    if (i == g->limits && g->limits < LIMITS)
        g->limit[g->limits++] = limit;
    return ((i % LIMITS) * 32 + y) * 32 + x;
}

static void survey(const cr_machine *m, graph *g)
{
    static cr_machine w;
    static int queue[STATES];
    static uint8_t known[STATES];
    int head = 0, tail = 1;

    memset(g, 0, sizeof *g);
    memset(g->next, -1, sizeof g->next);
    memset(known, 0, sizeof known);
    w = *m;
    queue[0] = state_of(g, 0x88 / 8, 0x18 / 8, 0);
    known[queue[0]] = 1;
    while (head < tail) {
        int s = queue[head++];
        int x = s % 32, y = s / 32 % 32, ways = 0;
        uint8_t limit = g->limit[s / 1024], open;

        for (int o = 0x4fe8; o < 0x4fee; o++)
            RAM(&w, o) = 1;                     /* nobody else aligned   */
        RAM(&w, PLAYER_X) = (uint8_t)(x * 8);
        RAM(&w, PLAYER_Y) = (uint8_t)(y * 8);
        cr_find_open_directions(&w);
        open = RAM(&w, 0x4fd4) >> 4;
        if (limit)
            open &= limit;
        for (int i = 0; i < 4; i++) {
            if (!(open & way[i].bit))
                continue;
            /* walk the eight pixels, picking up limits on the way */
            RAM(&w, PLAYER_X - 0x30) = limit;
            for (int k = 1; k <= 8; k++) {
                RAM(&w, PLAYER_X) = (uint8_t)(x * 8 + k * way[i].dx);
                RAM(&w, PLAYER_Y) = (uint8_t)(y * 8 + k * way[i].dy);
                cr_apply_corridor_limits(&w);
            }
            int n = state_of(g, (x + way[i].dx) & 31, (y + way[i].dy) & 31,
                             RAM(&w, PLAYER_X - 0x30));
            g->next[s][i] = n;
            ways++;
            if (!known[n]) {
                known[n] = 1;
                queue[tail++] = n;
            }
        }
        if (!g->seen[y][x]) {
            g->seen[y][x] = 1;
            g->points++;
        }
        g->dead_ends += ways < 2;
    }
}

/* the four cells painted from a grid point, as offsets into video RAM */
static int cells_at(int x, int y, int out[4])
{
    static const int around[4] = {0, -1, 0x1f, 0x20};
    uint8_t high = (uint8_t)(x * 8 - 0x10);
    uint8_t low = (uint8_t)~(y * 8 - 0x10);
    int at;

    if (x * 8 < 0x18 || x * 8 > 0xf8)       /* deep in the tunnels   */
        return 0;
    high = (uint8_t)(((high >> 3) | (high << 5)) & 0x1f);
    at = ((high << 8) | low) >> 3;
    if (at < 0x40 || at >= 0x3a0)
        return 0;
    for (int i = 0; i < 4; i++)
        out[i] = at + around[i];
    return 4;
}

static int floor_tile(uint8_t t)
{
    return t >= 0xfc || t == 0xd2 || (t >= 0xcc && t <= 0xcf);
}

static int painted(const cr_machine *m, int at)
{
    int c = m->cram[at] & 0x1f;
    return c == 2 || c == 4 || c == 6;
}

/* A place not tried yet with unpainted floor, a footprint, or a corner the
 * paint has only half reached (tiles CC-CF count when painted again). Having
 * tried places matters: some cells under a bridge cannot be painted from the
 * lower way, and the player must not walk to and fro between two of them. */
static int wants_visit(const cr_machine *m, int x, int y, int tried)
{
    int cell[4], n = cells_at(x, y, cell);

    for (int i = 0; i < n && !tried; i++) {
        uint8_t t = m->vram[cell[i]];
        if ((floor_tile(t) && !painted(m, cell[i])) || (t >= 0xa7 && t < 0xbe)
            || (t >= 0xcc && t <= 0xcf))
            return 1;
    }
    return 0;
}

static int unpainted_cells(const cr_machine *m, const graph *g)
{
    uint8_t counted[0x400] = {0};
    int left = 0, cell[4];

    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            int n = g->seen[y][x] ? cells_at(x, y, cell) : 0;
            for (int i = 0; i < n; i++)
                if (floor_tile(m->vram[cell[i]]) && !painted(m, cell[i])
                    && !counted[cell[i]]) {
                    counted[cell[i]] = 1;
                    left++;
                }
        }
    return left;
}

/* A blank floor tile painted from only one place can be left half painted for
 * ever, and the level can then never be completed. The original board uses
 * other tiles, which count at once, wherever that would happen. */
static int lonely_cells(const cr_machine *m, const graph *g, int say)
{
    uint8_t from[0x400] = {0};
    int found = 0, cell[4];

    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            int n = g->seen[y][x] ? cells_at(x, y, cell) : 0;
            for (int i = 0; i < n; i++)
                from[cell[i]]++;
        }
    for (int y = 0; y < CR_BOARD_H; y++)
        for (int x = 0; x < CR_BOARD_W; x++) {
            int at = cr_board_cell(x, y) - 0x4000;
            if (m->vram[at] == 0xff && from[at] == 1) {
                found++;
                if (say)
                    printf("     board %d: column %d row %d\n",
                           cr_board_number(m), x, y);
            }
        }
    return found;
}

/* the direction leading to the nearest place that needs a visit */
static uint8_t search(const cr_machine *m, const graph *g, int from,
                      uint8_t tried[32][32])
{
    static int queue[STATES];
    static uint8_t first[STATES], seen[STATES];
    int head = 0, tail = 1;

    memset(seen, 0, sizeof seen);
    seen[from] = 1;
    queue[0] = from;
    while (head < tail) {
        int s = queue[head++];
        int x = s % 32, y = s / 32 % 32;

        if ((s % 1024 != from % 1024) && wants_visit(m, x, y, tried[y][x]))
            return first[s];
        for (int i = 0; i < 4; i++) {
            int n = g->next[s][i];
            if (n >= 0 && !seen[n]) {
                seen[n] = 1;
                first[n] = s == from ? way[i].bit : first[s];
                queue[tail++] = n;
            }
        }
    }
    return 0;
}

static uint8_t route(const cr_machine *m, graph *g)
{
    static uint8_t tried[32][32];
    int x = RAM(m, PLAYER_X) / 8, y = RAM(m, PLAYER_Y) / 8;
    int from = state_of(g, x, y, RAM(m, PLAYER_X - 0x30));
    uint8_t d;

    tried[y][x] = 1;
    d = search(m, g, from, tried);
    if (!d) {
        memset(tried, 0, sizeof tried);
        d = search(m, g, from, tried);
    }
    return d;
}

/* Wherever the boards differ from one another, the screen must show the one of
 * the current level: its wall tile, or something that lies on a corridor. */
static int walls_match(const cr_machine *m)
{
    static cr_machine want;
    static uint8_t all[CR_BOARD_COUNT][0x400];
    int current = cr_board_number(m);

    for (int n = 0; n < CR_BOARD_COUNT; n++) {
        cr_machine_init(&want, m->rom);
        want.extra_boards = 1;
        RAM(&want, R_LEVEL) = (uint8_t)n;
        cr_fill_video(&want, 0x40);
        cr_draw_board_base(&want);
        cr_board_apply(&want);
        memcpy(all[n], want.vram, 0x400);
    }
    for (int y = 0; y < CR_BOARD_H; y++)
        for (int x = 0; x < CR_BOARD_W; x++) {
            int at = cr_board_cell(x, y) - 0x4000, differs = 0;
            uint8_t t = all[current][at], seen = m->vram[at];

            for (int n = 1; n < CR_BOARD_COUNT; n++)
                differs |= all[n][at] != all[0][at];
            if (!differs || !m->extra_boards)
                continue;
            if (floor_tile(t) ? !(floor_tile(seen)
                                  || (seen >= 0xa7 && seen <= 0xc1))
                              : seen != t) {
                printf("     column %d row %d: tile %02x, board has %02x\n",
                       x, y, seen, t);
                return 0;
            }
        }
    return 1;
}

static void start_game(cr_machine *m, const uint8_t *rom, int players,
                       int extra)
{
    cr_machine_init(m, rom);
    m->extra_boards = extra;
    cr_boot(m);
    for (int f = 0; f < 200; f++) {
        m->in0 = (uint8_t)((f % 20) < 4 && f < 60 ? 0xcf : 0xef);
        m->in1 = 0x6f;
        if (f >= 100 && f < 104)
            m->in1 &= (uint8_t)~(players == 2 ? 0x40 : 0x20);
        cr_interrupt(m);
        cr_main_step(m);
    }
}

static void frame(cr_machine *m, uint8_t stick)
{
    m->in0 = (uint8_t)(0xef & ~stick);
    m->in1 = 0x6f;
    cr_interrupt(m);
    cr_main_step(m);
}

static uint8_t as_pushed(const cr_machine *m, uint8_t stick)
{
    if (!m->power.reverse)
        return stick;
    return stick == 1 ? 8 : stick == 8 ? 1 : stick == 2 ? 4 : stick == 4 ? 2
           : stick;
}

static void spare(cr_machine *m)                /* cancel being caught   */
{
    if (RAM(m, R_MODE) & 0x40) {
        RAM(m, R_MODE) &= (uint8_t)~0x40;
        RAM(m, R_PAUSE) = 0;
        m->ram.v.music_req = 0;
    }
}

/* Look after the items that turn up while a bot plays: they may only appear on
 * painted floor away from the player, and may not stay for ever. */
typedef struct {
    int item, frames, seen, taken, bombs;
    int kinds;              /* one bit for each kind seen        */
} items;

static int watch_items(cr_machine *m, items *w)
{
    const cr_powers *p = &m->power;

    if (p->item && !w->item) {
        int cell[4], n = cells_at(p->x / 8, p->y / 8, cell);
        int dx = p->x - RAM(m, PLAYER_X), dy = p->y - RAM(m, PLAYER_Y);

        w->seen++;
        w->kinds |= 1 << p->item;
        w->frames = 0;
        CHECK(p->item < CR_POWER_KINDS && !((p->x | p->y) & 7) && n == 4);
        for (int i = 0; i < n; i++)
            CHECK(floor_tile(m->vram[cell[i]]) && painted(m, cell[i]));
        /* the player may have moved a step since it was placed */
        CHECK((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) >= 44);
    }
    if (!p->item && w->item && w->frames < CR_POWER_ITEM_FRAMES - 1
        && p->shown == w->item)
        w->taken++;
    w->item = p->item;
    CHECK(++w->frames <= CR_POWER_LONG_FRAMES + 1 || !p->item);
    return 0;
}

/* a paint bomb every few seconds, at a grid point */
static void drop_bombs(cr_machine *m, items *w, long f, int all)
{
    static long last;

    if (f < last)
        last = 0;
    if (f - last > (all ? 150 : 400) && !((RAM(m, PLAYER_X) | RAM(m, PLAYER_Y)) & 7)
        && (RAM(m, R_MODE) & 0x63) && !(RAM(m, R_MODE) & 0x60)
        && RAM(m, R_PAUSE) == 0 && RAM(m, R_MODE_TIMER) == 0
        && RAM(m, 0x4e11) == 0) {
        if (all) {
            int kind = 1 + w->bombs % (CR_POWER_KINDS - 1);
            m->power.letter = (uint8_t)(w->bombs / 3 % CR_POWER_LETTERS);
            cr_power_grant(m, (enum cr_power_kind)kind);
        } else {
            cr_power_grant(m, CR_POWER_BOMB);
        }
        w->bombs++;
        last = f;
    }
}

/* Complete `levels` boards in a row. */
static int play_levels(const uint8_t *rom, int extra, int levels, int bombs)
{
    static cr_machine machine;
    cr_machine *m = &machine;
    static graph g;
    int done = 0, level = -1;
    uint8_t stick = 0;
    items seen = {0, 0, 0, 0, 0, 0};

    start_game(m, rom, 1, extra);
    CHECK(RAM(m, R_MODE) & 3);
    for (long f = 0; done < levels; f++) {
        if (RAM(m, R_LEVEL) != level) {
            level = RAM(m, R_LEVEL);
            CHECK(level == done);
            CHECK(walls_match(m));
            survey(m, &g);
            CHECK(g.points > 250 && g.dead_ends == 0);
            if (level < CR_BOARD_COUNT) {
                static int original;
                int here = lonely_cells(m, &g, level > 0);
                if (!extra || level == 0)
                    original = here;
                CHECK(here <= original);
            }
            f = 0;
        }
        if (!((RAM(m, PLAYER_X) | RAM(m, PLAYER_Y)) & 7))
            stick = route(m, &g);
        frame(m, as_pushed(m, stick));
        spare(m);
        if (watch_items(m, &seen))
            return 1;
        if (bombs)
            drop_bombs(m, &seen, f, bombs == 2);
        RAM(m, R_P1_LIVES) = 3;
        if ((RAM(m, R_MODE) & 0x20) && RAM(m, R_LEVEL) == done) {
            CHECK(unpainted_cells(m, &g) == 0);     /* not too early     */
            done++;
        }
        if (f >= 60000) {
            printf("     stuck: player (%02x,%02x) stick %x, %d cells left, "
                   "%d prints, counter %x%02x+%d\n", RAM(m, PLAYER_X),
                   RAM(m, PLAYER_Y), stick, unpainted_cells(m, &g),
                   RAM(m, 0x4e12), RAM(m, 0x4e03), RAM(m, 0x4e04),
                   RAM(m, 0x4e05));
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 32; x++)
                    if (g.seen[y][x] && wants_visit(m, x, y, 0)) {
                        int c[4], n = cells_at(x, y, c);
                        printf("     at (%02x,%02x):", x * 8, y * 8);
                        for (int i = 0; i < n; i++)
                            printf(" %02x/%02x", m->vram[c[i]], m->cram[c[i]]);
                        printf("\n");
                    }
        }
        CHECK(f < 60000);                           /* nor never         */
        CHECK(!m->fault);
    }
    CHECK(extra ? seen.seen >= levels : seen.seen == 0);
    CHECK(!bombs || seen.bombs >= levels);
    printf("ok   %s: %d boards painted to completion (%d items seen, %d "
           "collected, %d %s)\n", extra ? "extra mode " : "classic    ",
           done, seen.seen, seen.taken, seen.bombs,
           bombs == 2 ? "bonuses given" : "bombs");
    return 0;
}

/* Two players on different boards taking turns: each must find their own walls
 * and their own paint again. */
static int play_turns(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;
    static graph g;
    static uint8_t mine[2][0x400];
    int known[2] = {0, 0}, changes = 0, mixed = 0, levels = 0;
    int key = -1;
    uint8_t stick = 0;
    long turn = 0;

    start_game(m, rom, 2, 1);
    CHECK((RAM(m, R_MODE) & 3) == 3);
    for (long f = 0; f < 600000 && changes < 120; f++, turn++) {
        int who = (RAM(m, R_MODE) >> 2) & 1;

        if (key != (who << 8 | RAM(m, R_LEVEL))) {
            if (key >= 0 && (key >> 8) != who) {        /* a new turn    */
                changes++;
                mixed += (key & 0xff) % CR_BOARD_COUNT
                         != cr_board_number(m);
                CHECK(walls_match(m));
                if (known[who])
                    for (int y = 0; y < CR_BOARD_H; y++)
                        for (int x = 0; x < CR_BOARD_W; x++) {
                            int at = cr_board_cell(x, y) - 0x4000;
                            if (floor_tile(m->vram[at]))
                                CHECK(painted(m, at) == mine[who][at]);
                        }
                turn = 0;
            } else if (key >= 0) {
                levels++;
                CHECK(walls_match(m));
            }
            key = who << 8 | RAM(m, R_LEVEL);
            survey(m, &g);
            CHECK(g.dead_ends == 0);
        }
        if (!((RAM(m, PLAYER_X) | RAM(m, PLAYER_Y)) & 7))
            stick = route(m, &g);
        frame(m, as_pushed(m, stick));
        spare(m);
        RAM(m, R_P1_LIVES) = RAM(m, R_P2_LIVES) = 3;
        /* end the turn now and then, sooner for the second player */
        if (turn > (who ? 700 : 2500) && !(RAM(m, R_MODE) & 0x60)
            && RAM(m, R_PAUSE) == 0 && RAM(m, R_MODE_TIMER) == 0) {
            for (int at = 0; at < 0x400; at++)
                mine[who][at] = (uint8_t)painted(m, at);
            known[who] = 1;
            m->ram.v.music_req = 0x83;                  /* as when caught */
            RAM(m, R_PAUSE) = 0xff;
            RAM(m, R_MODE) |= 0x40;
            while (RAM(m, R_MODE) & 0x40)
                frame(m, 0);
            turn = 0;
        }
        CHECK(!m->fault);
    }
    CHECK(changes >= 40 && mixed >= 10 && levels >= 6);
    printf("ok   two players: %d turns (%d between different boards), "
           "%d level changes\n", changes, mixed, levels);
    return 0;
}

/* On every board the third character, which starts inside its picture, must
 * come out, and it and both enemies must walk the corridors. */
static int test_pursuer(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;
    static graph g;

    for (int level = 0; level < 12; level++) {
        static const uint16_t who[3] = {PURSUER, 0x4fe8, 0x4fea};
        uint8_t visited[3][32][32] = {{{0}}};
        int places[3] = {0, 0, 0};

        start_game(m, rom, 1, 1);
        if (level) {
            RAM(m, R_LEVEL) = (uint8_t)(level - 1);
            cr_level_next(m);
        }
        survey(m, &g);
        for (int f = 0; f < 200; f++)           /* the level starts      */
            frame(m, 0), spare(m);
        RAM(m, 0x4e03) = 1;                     /* far enough painted    */
        cr_pursuer_appear(m);
        RAM(m, 0x4e03) = 0;
        for (int f = 0; f < 1500; f++) {
            frame(m, 0);
            spare(m);
            for (int i = 0; i < 3; i++) {
                int x = RAM(m, who[i]) / 8, y = RAM(m, who[i] + 1) / 8;
                if (!((RAM(m, who[i]) | RAM(m, who[i] + 1)) & 7)
                    && g.seen[y][x] && !visited[i][y][x]) {
                    visited[i][y][x] = 1;
                    places[i]++;
                }
            }
        }
        CHECK(places[0] >= 12 && places[1] >= 12 && places[2] >= 12);
    }
    printf("ok   enemies and third character move about on 12 levels\n");
    return 0;
}

/* ---------------------------------------------------------------- powerups */

static void warm_up(cr_machine *m, int frames)
{
    while (frames--) {
        frame(m, 0);
        spare(m);
        m->power.item = 0;                      /* none by chance        */
    }
}

static int painted_count(const cr_machine *m)
{
    int n = 0;

    for (int y = 0; y < CR_BOARD_H; y++)
        for (int x = 0; x < CR_BOARD_W; x++)
            n += painted(m, cr_board_cell(x, y) - 0x4000);
    return n;
}

static uint32_t score(const cr_machine *m)     /* in points             */
{
    uint32_t v = 0;

    for (int a = 0x4e00; a < 0x4e03; a++)
        v = v * 100 + (RAM(m, a) >> 4) * 10 + (RAM(m, a) & 15);
    return v * 10;
}

static int test_pickup(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;

    for (int kind = 1; kind < CR_POWER_KINDS; kind++) {
        start_game(m, rom, 1, 1);
        warm_up(m, 300);
        uint32_t before = score(m);
        m->power.item = (uint8_t)kind;
        m->power.item_frames = 100;
        m->power.x = RAM(m, PLAYER_X);
        m->power.y = RAM(m, PLAYER_Y);
        m->power.limit = RAM(m, 0x4fb4);
        m->power.letter = 2;
        CHECK(!((m->power.x | m->power.y) & 7));
        frame(m, 0);
        CHECK(!m->power.item && m->power.shown == kind && m->power.banner);
        CHECK((m->power.turbo != 0) == (kind == CR_POWER_TURBO));
        CHECK((m->power.freeze != 0) == (kind == CR_POWER_FREEZE));
        CHECK((m->power.shield != 0) == (kind == CR_POWER_SHIELD));
        CHECK((m->power.counter != 0) == (kind == CR_POWER_COUNTER));
        CHECK((m->power.decoy != 0) == (kind == CR_POWER_DECOY));
        CHECK((m->power.trail != 0) == (kind == CR_POWER_GLUE));
        CHECK((m->power.slow != 0) == (kind == CR_POWER_OIL));
        CHECK((m->power.doubles != 0) == (kind == CR_POWER_DOUBLES));
        CHECK((m->power.reverse != 0) == (kind == CR_POWER_REVERSE));
        CHECK((m->power.dry != 0) == (kind == CR_POWER_DRY));
        CHECK((m->power.blackout != 0) == (kind == CR_POWER_BLACKOUT));
        CHECK((m->power.letters[0] == 4) == (kind == CR_POWER_LETTER));
        if (kind == CR_POWER_PRIZE)
            CHECK(score(m) == before + 1000);
    }
    /* left alone, an item goes away */
    m->power.item = CR_POWER_TURBO;
    m->power.item_frames = 50;
    m->power.x = 0x28;
    m->power.y = 0xf0;
    for (int f = 0; f < 50; f++)
        frame(m, 0), spare(m);
    CHECK(!m->power.item && !m->power.turbo);
    /* between games things turn up only when a script puts them */
    cr_machine_init(m, rom);
    m->extra_boards = 1;
    cr_boot(m);
    for (int f = 0; f < 20000; f++) {
        frame(m, 0);
        CHECK(!m->power.item || cr_showcase_on(m));
    }
    printf("ok   powerups: picked up, expire, none by chance between games\n");
    return 0;
}

/* turbo and oil: pixels moved along the bottom corridor */
static int test_turbo(const uint8_t *rom)
{
    static cr_machine start, run_;
    cr_machine *m = &run_;

    for (int level = 0; level < 7; level++) {
        int moved[3];

        start_game(&start, rom, 1, 1);
        RAM(&start, R_LEVEL) = (uint8_t)level;
        warm_up(&start, 200);
        RAM(&start, PLAYER_X) = 0x88;
        RAM(&start, PLAYER_Y) = 0x18;
        for (int how = 0; how < 3; how++) {
            run_ = start;
            if (how == 1)
                cr_power_grant(m, CR_POWER_TURBO);
            if (how == 2)
                cr_power_grant(m, CR_POWER_OIL);
            for (int f = 0; f < 36; f++)
                frame(m, 2), spare(m), m->power.item = 0;
            moved[how] = RAM(m, PLAYER_X) - 0x88;
        }
        CHECK(moved[0] > 20 && moved[1] * 10 >= moved[0] * 11);
        CHECK(moved[1] <= 72);                  /* two pixels a frame    */
        CHECK(moved[2] * 10 <= moved[0] * 7 && moved[2] > 5);
    }
    for (int f = 0; f < CR_POWER_TURBO_FRAMES; f++)
        frame(m, 0), spare(m), m->power.item = 0;
    CHECK(!m->power.turbo && !m->power.slow);
    printf("ok   turbo and oil: faster and slower on 7 levels, then over\n");
    return 0;
}

static int test_freeze(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;
    uint8_t at[4];

    start_game(m, rom, 1, 1);
    warm_up(m, 700);
    cr_power_grant(m, CR_POWER_FREEZE);
    frame(m, 0), spare(m);
    memcpy(at, &RAM(m, 0x4fe8), 4);
    for (int f = 0; f < CR_POWER_FREEZE_FRAMES - 2; f++) {
        frame(m, 0), spare(m);
        m->power.item = 0;
        CHECK(!memcmp(at, &RAM(m, 0x4fe8), 4));
    }
    warm_up(m, 120);
    CHECK(memcmp(at, &RAM(m, 0x4fe8), 4));      /* on the move again     */
    printf("ok   freeze: enemies stand still, then go on\n");
    return 0;
}

static void touch(cr_machine *m)                /* an enemy on the player */
{
    RAM(m, 0x4fe8) = RAM(m, PLAYER_X);
    RAM(m, 0x4fe9) = RAM(m, PLAYER_Y);
    RAM(m, 0x4fb8) = RAM(m, 0x4fb4);
    RAM(m, 0x4fc8) &= (uint8_t)~0x08;
    RAM(m, 0x4e11) = 0;
    cr_check_caught(m);
}

static int test_shield(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;

    start_game(m, rom, 1, 1);
    warm_up(m, 300);
    cr_power_grant(m, CR_POWER_SHIELD);
    touch(m);
    CHECK(!(RAM(m, R_MODE) & 0x40) && !m->power.shield);
    CHECK(m->power.grace == CR_POWER_GRACE_FRAMES);
    touch(m);                                   /* still getting away    */
    CHECK(!(RAM(m, R_MODE) & 0x40));
    m->power.grace = 0;
    touch(m);
    CHECK(RAM(m, R_MODE) & 0x40);

    start_game(m, rom, 1, 0);                   /* classic: no such thing */
    warm_up(m, 300);
    m->power.shield = 1;
    touch(m);
    CHECK(RAM(m, R_MODE) & 0x40);
    printf("ok   shield: one touch forgiven, only in the extra mode\n");
    return 0;
}

static int test_bomb(const uint8_t *rom)
{
    static cr_machine machine, before;
    cr_machine *m = &machine;

    for (int level = 0; level < CR_BOARD_COUNT; level++) {
        start_game(m, rom, 1, 1);
        if (level) {
            RAM(m, R_LEVEL) = (uint8_t)(level - 1);
            cr_level_next(m);
        }
        warm_up(m, 700);                        /* well into the level   */
        CHECK(RAM(m, 0x4e19) != 0);             /* paint colour chosen   */
        RAM(m, PLAYER_X) = 0x88;                /* bottom centre         */
        RAM(m, PLAYER_Y) = 0x18;
        RAM(m, 0x4fb4) = 0;
        before = *m;
        cr_power_grant(m, CR_POWER_BOMB);
        CHECK(RAM(m, PLAYER_X) == 0x88 && RAM(m, PLAYER_Y) == 0x18);
        CHECK(RAM(m, 0x4fb4) == 0);
        CHECK(painted_count(m) >= painted_count(&before) + 30);
        for (int at = 0x40; at < 0x3c0; at++)
            if (painted(m, at) && !painted(&before, at)) {
                uint8_t t = m->vram[at];                /* never a wall  */
                CHECK(!(t >= 0xf0 && t < 0xfc));
            }
        for (int side = -6; side <= 6; side += 12) {   /* both ways      */
            int cell[4], n = cells_at(0x88 / 8 + side, 0x18 / 8, cell);
            CHECK(n == 4);
            for (int i = 0; i < n; i++)
                CHECK(painted(m, cell[i]));
        }
    }
    printf("ok   paint bomb: paints floor around, on 4 boards\n");
    return 0;
}

/* Sum of the distances from both enemies to (x, y) over `frames` frames. */
static long follow(cr_machine *m, int x, int y, int frames)
{
    long sum = 0;

    for (int f = 0; f < frames; f++) {
        frame(m, 0);
        spare(m);
        m->power.item = 0;
        for (int o = 0x4fe8; o <= 0x4fea; o += 2) {
            int dx = RAM(m, o) - (x < 0 ? RAM(m, PLAYER_X) : x);
            int dy = RAM(m, o + 1) - (y < 0 ? RAM(m, PLAYER_Y) : y);
            sum += (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        }
    }
    return sum;
}

static int test_counter(const uint8_t *rom)
{
    static cr_machine machine, plain;
    cr_machine *m = &machine;
    long near = 0, far = 0;

    for (int level = 0; level < 8; level++) {
        start_game(m, rom, 1, 1);
        RAM(m, R_LEVEL) = (uint8_t)level;
        warm_up(m, 500 + 37 * level);
        plain = *m;
        near += follow(&plain, -1, -1, 300);
        cr_power_grant(m, CR_POWER_COUNTER);
        far += follow(m, -1, -1, 300);
    }
    CHECK(far * 100 > near * 115);              /* they keep away        */

    start_game(m, rom, 1, 1);
    warm_up(m, 600);
    cr_power_grant(m, CR_POWER_COUNTER);
    uint32_t before = score(m);
    touch(m);
    CHECK(!(RAM(m, R_MODE) & 0x40));
    CHECK((RAM(m, 0x4fc8) & 0x08) && RAM(m, 0x4fee) == 0xff);
    CHECK(score(m) == before + 200);
    RAM(m, 0x4fea) = RAM(m, PLAYER_X);
    RAM(m, 0x4feb) = RAM(m, PLAYER_Y);
    RAM(m, 0x4fba) = RAM(m, 0x4fb4);
    RAM(m, 0x4fe8) = 0x28;                      /* the first one is away */
    cr_check_caught(m);
    CHECK(!(RAM(m, R_MODE) & 0x40) && score(m) == before + 600);
    for (int f = 0; f < 700; f++)               /* back, and out again   */
        frame(m, 0), spare(m), m->power.item = 0;
    CHECK(!RAM(m, 0x4fee) && !RAM(m, 0x4fef));
    CHECK(!(RAM(m, 0x4fc8) & 0x08) && !m->power.counter);
    printf("ok   counterattack: they flee, are squashed and come back\n");
    return 0;
}

static int test_decoy(const uint8_t *rom)
{
    static cr_machine machine, plain;
    cr_machine *m = &machine;
    static const uint8_t spot[4][2] = {
        {0x28, 0xf0}, {0xe8, 0xf0}, {0x28, 0x18}, {0xe8, 0x18},
    };
    long without = 0, with = 0;

    for (int i = 0; i < 16; i++) {
        int x = spot[i % 4][0], y = spot[i % 4][1];

        start_game(m, rom, 1, 1);
        RAM(m, R_LEVEL) = (uint8_t)(i % 6);
        warm_up(m, 500 + 23 * i);
        plain = *m;
        without += follow(&plain, x, y, CR_POWER_DECOY_FRAMES);
        cr_power_grant(m, CR_POWER_DECOY);
        m->power.decoy_x = (uint8_t)x;
        m->power.decoy_y = (uint8_t)y;
        with += follow(m, x, y, CR_POWER_DECOY_FRAMES);
        CHECK(!m->power.decoy);
    }
    CHECK(with * 100 < without * 85);           /* drawn towards it      */
    printf("ok   decoy: enemies go for it (%ld%% of the usual distance)\n",
           with * 100 / without);
    return 0;
}

static int test_trail(const uint8_t *rom)
{
    static cr_machine machine, other;
    cr_machine *m = &machine;
    long free_run = 0, stuck = 0;

    start_game(m, rom, 1, 1);
    warm_up(m, 700);
    cr_power_grant(m, CR_POWER_GLUE);
    RAM(m, PLAYER_X) = 0x88;
    RAM(m, PLAYER_Y) = 0x18;
    for (int f = 0; f < 40; f++)
        frame(m, 2), spare(m), m->power.item = 0;
    CHECK(m->power.sticky[3][0x88 / 8] && m->power.sticky[3][0x90 / 8]);
    for (int f = 0; f < 2 * CR_POWER_TRAIL_FRAMES + 20; f++)
        frame(m, 0), spare(m), m->power.item = 0;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            CHECK(!m->power.sticky[y][x]);      /* it wears off          */

    for (int i = 0; i < 12; i++) {
        start_game(m, rom, 1, 1);
        warm_up(m, 600 + 19 * i);
        other = *m;
        for (int f = 0; f < 200; f++) {
            uint8_t a[4], b[4];

            memcpy(a, &RAM(m, 0x4fe8), 4);
            memcpy(b, &RAM(&other, 0x4fe8), 4);
            memset(other.power.sticky, 0xff, sizeof other.power.sticky);
            frame(m, 0), spare(m), m->power.item = 0;
            frame(&other, 0), spare(&other), other.power.item = 0;
            for (int k = 0; k < 4; k++) {
                int d = RAM(m, 0x4fe8 + k) - a[k];
                int e = RAM(&other, 0x4fe8 + k) - b[k];
                if (d >= -3 && d <= 3)
                    free_run += d < 0 ? -d : d;
                if (e >= -3 && e <= 3)
                    stuck += e < 0 ? -e : e;
            }
        }
    }
    CHECK(stuck * 100 < free_run * 70);
    printf("ok   sticky trail: enemies on it move at %ld%%\n",
           stuck * 100 / free_run);
    return 0;
}

static int test_prize(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;
    static graph g;

    for (int level = 0; level < 8; level++) {
        uint8_t visited[32][32] = {{0}};
        int places = 0;

        start_game(m, rom, 1, 1);
        if (level) {
            RAM(m, R_LEVEL) = (uint8_t)(level - 1);
            cr_level_next(m);
        }
        warm_up(m, 400);
        survey(m, &g);
        m->power.item = CR_POWER_PRIZE;
        m->power.item_frames = CR_POWER_LONG_FRAMES;
        m->power.x = 0x28;
        m->power.y = 0xf0;
        m->power.dir = m->power.limit = 0;
        for (int f = 0; f < CR_POWER_LONG_FRAMES - 1; f++) {
            frame(m, 0);
            spare(m);
            if (!m->power.item)
                break;                          /* ran into the player   */
            int x = m->power.x, y = m->power.y;
            CHECK(x >= 0x28 && x <= 0xe8 && y >= 0x18 && y <= 0xf0);
            if (!((x | y) & 7)) {
                CHECK(g.seen[y / 8][x / 8]);    /* keeps to corridors    */
                places += !visited[y / 8][x / 8];
                visited[y / 8][x / 8] = 1;
            }
        }
        CHECK(places >= 15);
        warm_up(m, 2);
        /* caught: more points on later levels */
        uint32_t before = score(m);
        m->power.item = CR_POWER_PRIZE;
        m->power.item_frames = 100;
        m->power.x = RAM(m, PLAYER_X);
        m->power.y = RAM(m, PLAYER_Y);
        m->power.limit = RAM(m, 0x4fb4);
        frame(m, 0);
        CHECK(!m->power.item);
        CHECK(score(m) == before + 1000 + 500u * (unsigned)level);
    }
    printf("ok   runaway prize: walks the corridors and scores, 8 levels\n");
    return 0;
}

static void letter(cr_machine *m, int i)
{
    m->power.letter = (uint8_t)i;
    cr_power_grant(m, CR_POWER_LETTER);
}

static int test_letters(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;
    char text[24];

    start_game(m, rom, 2, 1);
    warm_up(m, 300);
    uint8_t lives = RAM(m, R_P1_LIVES);
    for (int i = 0; i < 4; i++)
        letter(m, i);
    CHECK(m->power.letters[0] == 0x0f && RAM(m, R_P1_LIVES) == lives);
    cr_power_reset(m);                          /* a life or a level     */
    CHECK(m->power.letters[0] == 0x0f);
    RAM(m, R_MODE) ^= 0x04;                     /* the other player      */
    letter(m, 4);
    CHECK(m->power.letters[1] == 0x10 && m->power.letters[0] == 0x0f);
    RAM(m, R_MODE) ^= 0x04;
    letter(m, 4);
    CHECK(RAM(m, R_P1_LIVES) == lives + 1 && !m->power.letters[0]);
    cr_power_banner_text(m, text, sizeof text);
    CHECK(!strcmp(text, "EXTRA LIFE"));
    cr_power_new_game(m);
    CHECK(!m->power.letters[1]);

    /* letters that turn up are ones still missing */
    start_game(m, rom, 1, 1);
    warm_up(m, 700);
    for (int at = 0x40; at < 0x3c0; at++)       /* somewhere to appear   */
        if (m->vram[at] == 0xff)
            m->cram[at] = (uint8_t)((m->cram[at] & 0xe0) | 6);
    m->power.letters[0] = 0x1b;                 /* only the N is missing */
    for (int n = 0, f = 0; n < 5; f++) {
        CHECK(f < 200000);
        m->power.next_frames = 0;
        frame(m, 0);
        spare(m);
        if (m->power.item == CR_POWER_LETTER) {
            CHECK(m->power.letter == 2);
            n++;
        }
        m->power.item = 0;
    }
    printf("ok   letters: five give a life, kept per player\n");
    return 0;
}

static int test_combo(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;

    start_game(m, rom, 1, 1);
    warm_up(m, 700);
    cr_power_reset(m);
    uint32_t before = score(m);
    uint32_t extra = 0;
    for (int n = 1; n <= 40; n++) {
        cr_power_painted(m, 4);
        int cells = 4 * n;
        int mult = cells >= CR_COMBO_X3 ? 3 : cells >= CR_COMBO_X2 ? 2 : 1;
        CHECK(cr_power_combo(m) == mult);
        extra += 10u * (unsigned)(mult - 1);
        CHECK(score(m) == before + extra);
    }
    for (int f = 0; f < CR_COMBO_PAUSE; f++)
        cr_power_frame(m), m->power.item = 0;
    CHECK(cr_power_combo(m) == 3);              /* a short pause is fine */
    cr_power_frame(m);
    CHECK(cr_power_combo(m) == 1);
    RAM(m, PLAYER_X) = 0x88;                    /* bombs do not count    */
    RAM(m, PLAYER_Y) = 0x18;
    RAM(m, 0x4fb4) = 0;
    cr_power_grant(m, CR_POWER_BOMB);
    CHECK(m->power.combo_cells == 0 && !m->power.painting_bomb);
    printf("ok   paint combo: doubles, triples and breaks\n");
    return 0;
}

/* ------------------------------------------------------- doubles and traps */

static int floor_block(const cr_machine *m, int x, int y)
{
    int cell[4], n = cells_at((x + 4) / 8, (y + 4) / 8, cell);

    for (int i = 0; i < n; i++) {
        uint8_t t = m->vram[cell[i]];
        if (!floor_tile(t) && !(t >= 0xa7 && t <= 0xc1)
            && !(t >= 0xd0 && t < 0xf0))
            return 0;
    }
    return n == 4;
}

static int test_doubles(const uint8_t *rom)
{
    static cr_machine machine, plain;
    static graph g;
    cr_machine *m = &machine;
    long without = 0, with = 0, quick = 0, usual = 0;
    int moved = 0;

    for (int level = 0; level < 8; level++) {
        start_game(m, rom, 1, 1);
        if (level) {
            RAM(m, R_LEVEL) = (uint8_t)(level - 1);
            cr_level_next(m);
        }
        warm_up(m, 600 + 31 * level);
        survey(m, &g);
        plain = *m;
        cr_power_grant(m, CR_POWER_DOUBLES);
        CHECK(m->power.clone[0].alive && m->power.clone[1].alive);
        CHECK(floor_block(m, m->power.clone[0].x, m->power.clone[0].y));
        CHECK(floor_block(m, m->power.clone[1].x, m->power.clone[1].y));

        for (int f = 0; f < CR_POWER_DOUBLES_FRAMES - 1; f++) {
            uint8_t a[4], b[4];

            memcpy(a, &RAM(m, 0x4fe8), 4);
            memcpy(b, &RAM(&plain, 0x4fe8), 4);
            frame(m, 0), spare(m), m->power.item = 0;
            frame(&plain, 0), spare(&plain), plain.power.item = 0;
            for (int k = 0; k < 4; k++) {
                int d = RAM(m, 0x4fe8 + k) - a[k];
                int e = RAM(&plain, 0x4fe8 + k) - b[k];
                if (d >= -3 && d <= 3)
                    quick += d < 0 ? -d : d;
                if (e >= -3 && e <= 3)
                    usual += e < 0 ? -e : e;
            }
            for (int i = 0; i < 2; i++) {
                int x = m->power.clone[i].x, y = m->power.clone[i].y;
                int dx = x - RAM(m, PLAYER_X), dy = y - RAM(m, PLAYER_Y);

                if (!((x | y) & 7)) {
                    CHECK(g.seen[y / 8][x / 8]);        /* in corridors  */
                    moved++;
                }
                with += (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
            }
            for (int o = 0x4fe8; o <= 0x4fea; o += 2) {
                int dx = RAM(&plain, o) - RAM(&plain, PLAYER_X);
                int dy = RAM(&plain, o + 1) - RAM(&plain, PLAYER_Y);
                without += (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
            }
        }
        warm_up(m, 3);
        CHECK(!m->power.doubles);
    }
    CHECK(moved > 800);
    CHECK(quick * 100 > usual * 108);           /* the enemies hurry     */
    CHECK(with * 100 < without * 95);           /* the copies close in   */

    start_game(m, rom, 1, 1);
    warm_up(m, 600);
    cr_power_grant(m, CR_POWER_DOUBLES);
    RAM(m, 0x4fe8) = RAM(m, 0x4fea) = 0x28;     /* the originals away    */
    RAM(m, 0x4fe9) = RAM(m, 0x4feb) = 0xf0;
    m->power.clone[1].alive = 0;
    m->power.clone[0].x = RAM(m, PLAYER_X);
    m->power.clone[0].y = RAM(m, PLAYER_Y);
    m->power.clone[0].limit = RAM(m, 0x4fb4);
    cr_check_caught(m);
    CHECK(!(RAM(m, R_MODE) & 0x40));            /* still appearing       */
    m->power.clone[0].wait = 0;
    plain = *m;
    cr_check_caught(m);
    CHECK(RAM(m, R_MODE) & 0x40);               /* costs a life          */
    *m = plain;
    m->power.shield = 1;
    cr_check_caught(m);
    CHECK(!(RAM(m, R_MODE) & 0x40) && !m->power.shield && m->power.grace);
    *m = plain;
    uint32_t before = score(m);
    cr_power_grant(m, CR_POWER_COUNTER);
    cr_check_caught(m);
    CHECK(!(RAM(m, R_MODE) & 0x40) && !m->power.clone[0].alive);
    CHECK(score(m) == before + 200);
    printf("ok   enemy doubles: hurry %ld%%, copies at %ld%% of the distance\n",
           quick * 100 / usual, with * 100 / without);
    return 0;
}

static int test_traps(const uint8_t *rom)
{
    static cr_machine start, run_, before;
    cr_machine *m = &run_;

    start_game(&start, rom, 1, 1);
    warm_up(&start, 700);
    RAM(&start, PLAYER_X) = 0x88;
    RAM(&start, PLAYER_Y) = 0x18;
    RAM(&start, 0x4fb4) = 0;
    RAM(&start, 0x4fd4) = 0;

    run_ = start;                               /* reversed joystick     */
    cr_power_grant(m, CR_POWER_REVERSE);
    for (int f = 0; f < 30; f++)
        frame(m, 2), spare(m), m->power.item = 0;
    CHECK(RAM(m, PLAYER_X) < 0x88 - 15);        /* pushed left, went right */
    for (int f = 0; f < CR_POWER_REVERSE_FRAMES; f++)
        frame(m, 0), spare(m), m->power.item = 0;
    CHECK(!m->power.reverse);
    int x = RAM(m, PLAYER_X);
    for (int f = 0; f < 30; f++)
        frame(m, 2), spare(m), m->power.item = 0;
    CHECK(RAM(m, PLAYER_X) > x + 10);           /* as usual again        */

    run_ = start;                               /* dry roller            */
    for (int at = 0x40; at < 0x3c0; at++)       /* nothing painted yet   */
        if (painted(m, at))
            m->cram[at] = (uint8_t)((m->cram[at] & 0xe0) | 3);
    cr_power_grant(m, CR_POWER_DRY);
    before = *m;
    for (int f = 0; f < 60; f++)
        frame(m, 2), spare(m), m->power.item = 0;
    CHECK(RAM(m, PLAYER_X) != 0x88);
    CHECK(painted_count(m) == painted_count(&before));
    for (int f = 0; f < CR_POWER_DRY_FRAMES; f++)
        frame(m, 0), spare(m), m->power.item = 0;
    for (int f = 0; f < 60; f++)
        frame(m, 4), spare(m), m->power.item = 0;
    CHECK(painted_count(m) > painted_count(&before));
    run_ = start;
    for (int at = 0x40; at < 0x3c0; at++)
        if (painted(m, at))
            m->cram[at] = (uint8_t)((m->cram[at] & 0xe0) | 3);
    cr_power_grant(m, CR_POWER_DRY);
    before = *m;
    cr_power_grant(m, CR_POWER_BOMB);           /* a bomb still paints   */
    CHECK(painted_count(m) >= painted_count(&before) + 30);
    CHECK(m->power.dry && !m->power.painting_bomb);

    printf("ok   traps: reversed joystick and dry roller, then over\n");
    return 0;
}

static int test_pictures(const uint8_t *rom)
{
    static cr_assets assets;
    static cr_machine machine;
    static uint32_t fb[CR_SCREEN_W * CR_SCREEN_H];
    cr_machine *m = &machine;

    CHECK(cr_assets_load(&assets, "assets/gfx.dat") == 0);
    uint32_t yellow = 0xffffff00u;
    for (int level = 0; level < 9; level += 4) {
        start_game(m, rom, 1, 1);
        RAM(m, R_LEVEL) = RAM(m, R_LEVEL_ICONS) = (uint8_t)level;
        cr_draw_level_icons(m);
        warm_up(m, 600);
        m->power.letters[0] = 0x01;             /* only the P            */
        m->power.banner = 0;
        cr_video_render(m, &assets, fb);
        int taken = level ? 16 + 8 * cr_level_digits(level) : 0;
        int left = CR_SCREEN_W - taken - 80;
        int lit = 0, unlit = 0;
        for (int y = CR_SCREEN_H - 16; y < CR_SCREEN_H; y++)
            for (int i = left; i < left + 80; i++)
                if (fb[y * CR_SCREEN_W + i] == yellow)
                    i < left + 16 ? lit++ : unlit++;
        CHECK(lit > 60 && unlit == 0);
        /* nothing of the game lies under the word or the indicators */
        for (int row = 0; row < 2; row++)
            for (int col = 10; col < (left + 80) / 8; col++)
                CHECK(m->vram[row * 32 + 29 - col] == 0x40);
    }
    /* the number of levels finished, up to what the counter holds */
    start_game(m, rom, 1, 1);
    RAM(m, R_LEVEL_ICONS) = 0;                  /* none finished: nothing */
    cr_draw_level_icons(m);
    CHECK(m->vram[0x04] == 0x40);
    for (int level = 1; level < 256; level += level < 12 ? 1 : level < 99 ? 29 : 50) {
        RAM(m, R_LEVEL_ICONS) = (uint8_t)level;
        cr_draw_level_icons(m);
        int shown = 0, power = 1;
        for (int d = 0; d < cr_level_digits(level); d++, power *= 10) {
            CHECK(m->vram[0x04 + d] == level / power % 10);
            shown += level / power % 10 * power;
        }
        CHECK(shown == level);
        CHECK(m->vram[0x04 + cr_level_digits(level)] == 0x40);   /* nothing more */
    }
    RAM(m, R_LEVEL_ICONS) = 255;
    cr_draw_level_icons(m);
    CHECK(m->vram[0x04] == 5 && m->vram[0x05] == 5 && m->vram[0x06] == 2);
    start_game(m, rom, 1, 0);                   /* classic: all six      */
    RAM(m, R_LEVEL_ICONS) = 9;
    cr_draw_level_icons(m);
    CHECK(m->vram[0x22 + 10] != 0x40 && m->vram[0x04] == 0xc4);   /* icons, no number */
    start_game(m, rom, 1, 1);
    warm_up(m, 600);
    /* in the dark only the surroundings of the player show */
    cr_power_grant(m, CR_POWER_BLACKOUT);
    for (int f = 0; f < 60; f++)
        frame(m, 0), spare(m), m->power.item = 0;
    m->power.banner = 0;
    cr_video_render(m, &assets, fb);
    int px = 248 - RAM(m, PLAYER_X), py = 280 - RAM(m, PLAYER_Y);
    int seen = 0, dark = 0;
    for (int y = 16; y < CR_SCREEN_H - 16; y++)
        for (int i = 0; i < CR_SCREEN_W; i++) {
            int r = (i - px) * (i - px) + (y - py) * (y - py);
            int black = fb[y * CR_SCREEN_W + i] == 0xff000000u;
            if (r > 50 * 50)
                CHECK(black);
            else if (r < 30 * 30)
                seen += !black;
            dark += black;
        }
    CHECK(seen > 400 && dark > 40000);
    printf("ok   pictures: PAINT at the bottom right, and blackout\n");
    return 0;
}

/* Picking something up sends its icon to the status area without stopping
 * anything: the place shows only once it lands. */
static int test_flights(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;
    uint8_t x;

    start_game(m, rom, 1, 1);
    warm_up(m, 300);
    m->power.letter = 2;
    cr_power_grant(m, CR_POWER_LETTER);
    cr_power_grant(m, CR_POWER_SHIELD);
    CHECK(m->power.letters[0] & 4);             /* the game already has it */
    CHECK(cr_power_in_flight(m, CR_POWER_LETTER, 2));
    CHECK(!cr_power_in_flight(m, CR_POWER_LETTER, 1));
    CHECK(cr_power_in_flight(m, CR_POWER_SHIELD, 0));
    x = RAM(m, PLAYER_X);
    warm_up(m, CR_FLIGHT_FRAMES / 2);
    CHECK(cr_power_in_flight(m, CR_POWER_SHIELD, 0));
    CHECK(RAM(m, PLAYER_X) != x || RAM(m, R_MODE) & 3);     /* play goes on */
    warm_up(m, CR_FLIGHT_FRAMES);
    CHECK(!cr_power_in_flight(m, CR_POWER_LETTER, 2));
    CHECK(!cr_power_in_flight(m, CR_POWER_SHIELD, 0));
    CHECK(m->power.shield);

    cr_power_grant(m, CR_POWER_BOMB);           /* only a burst: short   */
    warm_up(m, CR_FLIGHT_BURST_FRAMES + 1);
    CHECK(!cr_power_in_flight(m, CR_POWER_BOMB, 0));

    /* the pick-up sounds: each takes voices for a while, then lets go */
    for (int kind = CR_POWER_TURBO; kind <= CR_POWER_BLACKOUT; kind++) {
        int heard = 0, seen = 0;

        warm_up(m, 120);
        m->latch[CR_LATCH_SOUND] = 1;
        cr_power_grant(m, (enum cr_power_kind)kind);
        CHECK(m->power.sfx);
        for (int f = 0; f < 60; f++) {
            warm_up(m, 1);
            if (m->power.sfx)
                seen++;
            for (int v = 0; v < 3; v++)
                heard |= m->wsg[0x15 + v * 5] != 0;
        }
        CHECK(heard && seen > 20 && !m->power.sfx);
    }

    start_game(m, rom, 1, 0);                   /* classic: none at all  */
    warm_up(m, 300);
    cr_power_grant(m, CR_POWER_SHIELD);
    CHECK(!cr_power_in_flight(m, CR_POWER_SHIELD, 0));
    CHECK(!m->power.sfx);
    printf("ok   flights: icons fly to their place, play never stops\n");
    return 0;
}

/* One frame with nobody at the controls. */
static void idle(cr_machine *m)
{
    m->in0 = 0xef;
    m->in1 = 0x7f;
    cr_interrupt(m);
    cr_main_step(m);
}

/* The extra mode's demonstration game runs a script: every thing in it is
 * picked up, nothing is heard or scored, and the attract goes on. */
static int test_scripts(const uint8_t *rom)
{
    static cr_machine machine;
    cr_machine *m = &machine;

    for (int s = 1; s <= cr_showcase_count(); s++) {
        uint8_t best[3];
        int frames = 0, started = 0, got = 0, wanted = 0, lives = -1;
        int shield = 0, broke = 0, squashed = 0, extra_life = 0;

        cr_machine_init(m, rom);
        m->extra_boards = 1;
        cr_attract_start(m, 1, s);
        memcpy(best, &RAM(m, R_HISCORE), 3);
        while (cr_showcase_kind(s, wanted))
            wanted++;
        for (; frames < 9000; frames++) {
            idle(m);
            if (!cr_showcase_on(m)) {
                if (started)
                    break;
                continue;
            }
            if (!started++)
                lives = RAM(m, R_P1_LIVES);
            CHECK(m->show.script == s);
            for (int n = 0; n < wanted; n++) {
                int kind = cr_showcase_kind(s, n);
                int letter = kind == CR_POWER_LETTER ? CR_POWER_LETTERS - 1 : 0;

                if (cr_power_in_flight(m, kind, letter))
                    got |= 1 << n;
            }
            shield |= m->power.shield;
            broke |= shield && !m->power.shield;
            squashed |= m->power.squashed;
            extra_life |= m->power.banner
                          && m->power.banner_text == CR_BANNER_EXTRA_LIFE;
            CHECK(!m->power.sfx && !m->latch[CR_LATCH_SOUND]);
            CHECK(RAM(m, R_P1_LIVES) == lives);
        }
        printf("     demo %d: %d of %d picked up, %.1f s\n", s,
               __builtin_popcount((unsigned)got), wanted, started / 60.6);
        CHECK(started && frames < 9000);
        CHECK(got == (1 << wanted) - 1);
        CHECK(started < 60 * 60);
        CHECK(!memcmp(best, &RAM(m, R_HISCORE), 3));
        CHECK(RAM(m, R_ATTRACT) != 0);          /* on to the high scores */
        for (int n = 0; n < wanted; n++) {
            if (cr_showcase_kind(s, n) == CR_POWER_SHIELD)
                CHECK(broke);
            if (cr_showcase_kind(s, n) == CR_POWER_COUNTER)
                printf("     demo %d: enemies squashed: %d\n", s, squashed);
            if (cr_showcase_kind(s, n) == CR_POWER_LETTER)
                CHECK(extra_life);
        }
    }

    /* at random, every script before any comes again */
    cr_machine_init(m, rom);
    m->extra_boards = 1;
    {
        unsigned seen = 0;
        int last = 0;

        for (int i = 0; i < 3 * cr_showcase_count(); i++) {
            cr_attract_start(m, 1, 0);
            for (int f = 0; f < 600 && !cr_showcase_on(m); f++)
                idle(m);
            CHECK(cr_showcase_on(m) && m->show.script != last);
            if (i % cr_showcase_count() == 0)
                seen = 0;
            CHECK(!(seen & 1u << m->show.script));
            seen |= 1u << m->show.script;
            last = m->show.script;
        }
    }

    /* left alone from power on it gets there by itself; classic never does */
    for (int extra = 0; extra < 2; extra++) {
        int on = 0;

        cr_machine_init(m, rom);
        m->extra_boards = extra;
        cr_boot(m);
        for (int f = 0; f < 6000 && !on; f++) {
            idle(m);
            on = cr_showcase_on(m);
        }
        CHECK(on == extra);
    }

    /* a coin ends it at once, and the game that follows starts clean */
    cr_machine_init(m, rom);
    m->extra_boards = 1;
    cr_attract_start(m, 1, 5);
    for (int f = 0; f < 3000 && !m->power.slow; f++)
        idle(m);
    CHECK(m->power.slow && cr_showcase_on(m));
    for (int f = 0; f < 200; f++) {
        m->in0 = (uint8_t)((f % 20) < 4 && f < 60 ? 0xcf : 0xef);
        m->in1 = 0x7f;
        if (f >= 100 && f < 104)
            m->in1 &= (uint8_t)~0x20;
        cr_interrupt(m);
        cr_main_step(m);
        if (f == 90)
            CHECK(!cr_showcase_on(m));
    }
    CHECK((RAM(m, R_MODE) & 3) && !cr_showcase_on(m));
    CHECK(!m->power.slow && !m->power.item && !m->power.letters[0]);

    printf("ok   scripts: %d demonstrations of the extra mode\n",
           cr_showcase_count());
    return 0;
}

int test_boards(const uint8_t *rom)
{
    return play_levels(rom, 0, 4, 0) || play_levels(rom, 1, 14, 0)
           || play_levels(rom, 1, 14, 1) || play_levels(rom, 1, 14, 2)
           || play_turns(rom) || test_pursuer(rom) || test_pickup(rom)
           || test_turbo(rom) || test_freeze(rom) || test_shield(rom)
           || test_bomb(rom) || test_counter(rom) || test_decoy(rom)
           || test_trail(rom) || test_prize(rom) || test_letters(rom)
           || test_combo(rom) || test_doubles(rom) || test_traps(rom)
           || test_pictures(rom) || test_flights(rom)
           || test_scripts(rom);
}
