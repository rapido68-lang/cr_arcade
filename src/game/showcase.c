/* showcase.c -- the extra mode's demonstration game (not part of the original).
 *
 * The machine plays itself as in the original, but following one of the scripts
 * below: something turns up a few steps away, the roller goes for it, and then
 * plays on for a while so that its effect can be seen. Meanwhile it cannot be
 * caught; when the script ends it is, and the original's attract goes on.
 *
 * To change the demonstrations edit `scripts`; each entry is a demonstration of
 * up to MAX_STEPS things. */
#include "cr_showcase.h"

#include "cr_power.h"
#include "cr_ramdefs.h"
#include "objects.h"
#include "power_walk.h"

#include <stddef.h>
#include <string.h>

#define MAX_STEPS 3

/* what the roller does after picking it up */
enum { ROAM, HUNT, CONFUSED };

typedef struct {
    uint8_t     kind;           /* what turns up, 0 ends the script          */
    uint8_t     then;           /* ROAM, HUNT the enemies or CONFUSED        */
    uint16_t    delay;          /* frames of play before it turns up         */
    uint16_t    watch;          /* frames of play after it is picked up      */
    const char *caption;        /* 28 columns; capitals, digits and spaces   */
} step;

typedef struct { step steps[MAX_STEPS]; } script;

static const script scripts[] = {
    {{  /* defence */
        {CR_POWER_SHIELD, HUNT, 60, 330, "SHIELD SAVES ONE HIT"},
        {CR_POWER_FREEZE, ROAM, 30, CR_POWER_FREEZE_FRAMES + 40,
         "ENEMIES STAND STILL"},
    }},
    {{  /* counterattack */
        {CR_POWER_COUNTER, HUNT, 300, CR_POWER_COUNTER_FRAMES + 20,
         "NOW CHASE THE ENEMIES"},
        {CR_POWER_TURBO, ROAM, 30, CR_POWER_TURBO_FRAMES,
         "THE ROLLER GOES FASTER"},
    }},
    {{  /* tricks */
        {CR_POWER_DECOY, ROAM, 240, CR_POWER_DECOY_FRAMES + 30,
         "ENEMIES CHASE THE DECOY"},
        {CR_POWER_GLUE, ROAM, 30, CR_POWER_TRAIL_FRAMES + 120,
         "THE TRAIL SLOWS ENEMIES"},
    }},
    {{  /* points */
        {CR_POWER_BOMB, ROAM, 120, 200, "PAINTS ALL AROUND YOU"},
        {CR_POWER_PRIZE, ROAM, 30, 180, "CATCH IT FOR POINTS"},
        {CR_POWER_LETTER, ROAM, 30, 220, "ALL OF PAINT GIVES A LIFE"},
    }},
    {{  /* traps */
        {CR_POWER_OIL, ROAM, 120, CR_POWER_SLOW_FRAMES + 60,
         "TRAP  YOU SLOW DOWN"},
        {CR_POWER_REVERSE, CONFUSED, 30, CR_POWER_REVERSE_FRAMES + 40,
         "TRAP  CONTROLS REVERSED"},
    }},
    {{  /* more traps */
        {CR_POWER_DOUBLES, ROAM, 240, CR_POWER_DOUBLES_FRAMES,
         "TRAP  TWICE THE ENEMIES"},
        {CR_POWER_DRY, ROAM, 30, CR_POWER_DRY_FRAMES + 40,
         "TRAP  THE ROLLER RUNS DRY"},
        {CR_POWER_BLACKOUT, ROAM, 30, CR_POWER_BLACKOUT_FRAMES + 20,
         "TRAP  LIGHTS OUT"},
    }},
};

#define SCRIPTS ((int)(sizeof scripts / sizeof scripts[0]))

enum { WAIT, FETCH, WATCH, OVER };

#define FETCH_LIMIT 900             /* give up if it cannot be reached       */

int cr_showcase_count(void)
{
    return SCRIPTS;
}

int cr_showcase_kind(int number, int n)
{
    if (number < 1 || number > SCRIPTS || n < 0 || n >= MAX_STEPS)
        return 0;
    return scripts[number - 1].steps[n].kind;
}

int cr_showcase_on(const cr_machine *m)
{
    return m->extra_boards && m->show.script && !(RAM(m, R_MODE) & 3);
}

int cr_showcase_over(const cr_machine *m)
{
    return cr_showcase_on(m) && m->show.stage == OVER;
}

static const step *current(const cr_machine *m)
{
    return &scripts[m->show.script - 1].steps[m->show.step];
}

const char *cr_showcase_caption(const cr_machine *m)
{
    if (!cr_showcase_on(m) || (m->show.stage != FETCH && m->show.stage != WATCH))
        return NULL;
    return current(m)->caption;
}

void cr_showcase_stop(cr_machine *m)
{
    m->show.script = 0;
}

/* At random among those not shown yet; when all have been, a new round, which
 * does not start with the one just seen. */
static int choose(cr_machine *m)
{
    uint8_t left[SCRIPTS];
    unsigned n = 0, r;

    if (m->show.used == (1u << SCRIPTS) - 1)
        m->show.used = 0;
    for (int i = 0; i < SCRIPTS; i++)
        if (!(m->show.used & (1u << i))
            && (i + 1 != m->show.last || SCRIPTS == 1))
            left[n++] = (uint8_t)i;
    r = cr_random(m) * 128u;
    r += cr_random(m);
    m->show.seed = m->show.seed * 1103515245u + 12345u;
    r += m->show.seed >> 16;
    return left[r % n] + 1;
}

void cr_showcase_begin(cr_machine *m)
{
    int number = m->show.forced;

    m->show.forced = 0;
    if (number < 1 || number > SCRIPTS)
        number = choose(m);
    m->show.script = m->show.last = (uint8_t)number;
    m->show.used |= 1u << (number - 1);
    m->show.step = 0;
    m->show.stage = WAIT;
    m->show.t = 0;
}

/* ------------------------------------------------------------ finding a way */

#define LIMITS 8

typedef struct {
    uint8_t x, y, limit;        /* a grid point and the limit held there     */
    uint8_t first;              /* the way taken to get there                */
    uint8_t depth;
} place;

static const struct { uint8_t bit; int dx, dy; } way[4] = {
    {1, 0, 1}, {2, 1, 0}, {4, -1, 0}, {8, 0, -1},
};

static int gap(int a, int b)
{
    return a < b ? b - a : a - b;
}

/* Every place the roller can walk to, nearest first. Returns how many. */
static int walk(const cr_machine *m, place *list, int size)
{
    uint8_t limits[LIMITS];
    uint8_t seen[32][32];           /* one bit for each limit            */
    int head = 0, tail = 1, known = 1;

    memset(seen, 0, sizeof seen);
    list[0].x = RAM(m, OBJ_PLAYER);
    list[0].y = RAM(m, OBJ_PLAYER + 1);
    list[0].limit = limits[0] = RAM(m, OBJ_PLAYER + OBJ_LIMIT);
    list[0].first = list[0].depth = 0;
    seen[list[0].y >> 3][list[0].x >> 3] = 1;
    while (head < tail) {
        place at = list[head++];
        uint8_t open = cr_power_open_at(m, at.x, at.y, at.limit);

        for (int d = 0; d < 4 && tail < size; d++) {
            int x = at.x + 8 * way[d].dx, y = at.y + 8 * way[d].dy, i = 0;
            uint8_t held = at.limit;

            if (!(open & way[d].bit) || x < 0x28 || x > 0xe8 || y < 0x10
                || y > 0xf8)
                continue;               /* not into the tunnels      */
            for (int k = 1; k <= 8; k++)
                held = cr_power_limit_at(m, at.x + k * way[d].dx,
                                         at.y + k * way[d].dy, held);
            while (i < known && limits[i] != held)
                i++;
            if (i == known && known < LIMITS)
                limits[known++] = held;
            i %= LIMITS;
            if (seen[y >> 3][x >> 3] & (1 << i))
                continue;
            seen[y >> 3][x >> 3] |= (uint8_t)(1 << i);
            list[tail].x = (uint8_t)x;
            list[tail].y = (uint8_t)y;
            list[tail].limit = held;
            list[tail].first = at.depth ? at.first : way[d].bit;
            list[tail].depth = (uint8_t)(at.depth < 255 ? at.depth + 1 : 255);
            tail++;
        }
    }
    return tail;
}

static place places[640];

/* The way that gets nearest to (x, y), or 0 if that is where we are. */
static uint8_t way_to(const cr_machine *m, int x, int y)
{
    int n = walk(m, places, (int)(sizeof places / sizeof places[0]));
    int best = 0, near = 100000;

    for (int i = 0; i < n; i++) {
        int d = gap(places[i].x, x) + gap(places[i].y, y);

        if (d < near) {
            near = d;
            best = i;
        }
    }
    return places[best].first;
}

/* Something turns up a few steps away. Returns 0 if there is no room. */
static int put_item(cr_machine *m, const step *s)
{
    cr_powers *p = &m->power;
    int n, pick = -1;

    if (!obj_aligned(m, OBJ_PLAYER))
        return 0;
    n = walk(m, places, (int)(sizeof places / sizeof places[0]));
    for (int i = 0; i < n; i++)
        if (places[i].depth >= 4
            && cr_power_good_spot(m, places[i].x, places[i].y, 0, 24)) {
            pick = i;
            if (places[i].depth >= 7)
                break;
        }
    if (pick < 0)
        return 0;
    p->item = s->kind;
    p->x = places[pick].x;
    p->y = places[pick].y;
    p->item_frames = CR_POWER_LONG_FRAMES;
    p->dir = p->limit = p->step = 0;
    if (s->kind == CR_POWER_LETTER)         /* the last one of the word  */
        p->letter = CR_POWER_LETTERS - 1;
    return 1;
}

/* The nearest enemy that is walking about. Returns 0 if both are flat. */
static int enemy_at(const cr_machine *m, int *x, int *y)
{
    int near = 100000;

    for (uint16_t o = OBJ_ENEMY1; o <= OBJ_ENEMY2; o += 2) {
        int d = gap(RAM(m, o), RAM(m, OBJ_PLAYER))
                + gap(RAM(m, o + 1), RAM(m, OBJ_PLAYER + 1));

        if (!(RAM(m, o + OBJ_SHAPE) & 0x08) && d < near) {
            near = d;
            *x = RAM(m, o);
            *y = RAM(m, o + 1);
        }
    }
    return near < 100000;
}

/* ------------------------------------------------------------------ frame  */

/* Where the roller wants to go: the original's demonstration leaves it to
 * chance, which stays so unless there is somewhere to be. */
static void steer(cr_machine *m)
{
    const cr_powers *p = &m->power;
    uint8_t way_wanted = 0;
    int x = 0, y = 0;

    if (!obj_aligned(m, OBJ_PLAYER))
        return;
    if (m->show.stage == FETCH) {
        way_wanted = way_to(m, p->x, p->y);
    } else if (m->show.stage == WATCH && current(m)->then == HUNT
               && (p->shield || p->counter)) {
        if (enemy_at(m, &x, &y))
            way_wanted = way_to(m, x, y);
    } else if (m->show.stage == WATCH && current(m)->then == CONFUSED
               && p->reverse && (m->show.t & 32)) {
        uint8_t d = RAM(m, OBJ_PLAYER + OBJ_DIR) & 0x0f;    /* turn back */

        way_wanted = d == 1 ? 8 : d == 8 ? 1 : d == 2 ? 4 : d == 4 ? 2 : 0;
    }
    if (way_wanted)
        RAM(m, R_DIR_BIT) = way_wanted;
}

void cr_showcase_frame(cr_machine *m)
{
    const step *s;

    if (!cr_showcase_on(m) || m->show.stage == OVER)
        return;
    s = current(m);
    m->show.t++;
    switch (m->show.stage) {
    case WAIT:
        if (s->kind == CR_POWER_LETTER)     /* all but the last are held */
            m->power.letters[0] = (1 << (CR_POWER_LETTERS - 1)) - 1;
        if (m->show.t >= s->delay && put_item(m, s)) {
            m->show.stage = FETCH;
            m->show.t = 0;
        }
        break;
    case FETCH:
        if (m->power.item == s->kind && m->show.t < FETCH_LIMIT)
            break;
        m->power.item = CR_POWER_NONE;
        m->show.stage = WATCH;
        m->show.t = 0;
        break;
    default:
        if (m->show.t < s->watch)
            break;
        m->show.t = 0;
        if (cr_showcase_kind(m->show.script, m->show.step + 1)) {
            m->show.step++;
            m->show.stage = WAIT;
        } else {
            m->show.stage = OVER;
        }
        break;
    }
    steer(m);
}
