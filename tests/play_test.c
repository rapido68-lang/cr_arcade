/* play_test.c -- the translated game routines checked during real games.
 *
 * Mode 1, routine by routine: only the original program runs. Each time it
 * calls a translated routine, the C version runs on a copy of the machine and
 * both results are compared when the original returns.
 *
 * Mode 2, whole program: the C program plays next to the original, compared
 * every frame.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cr_demo.h"
#include "cr_game.h"
#include "cr_play.h"
#include "cr_ramdefs.h"
#include "harness.h"
#include "play_test.h"

#define MAIN_STEP 0x027b
#define MAIN_WAIT 0x0393
#define FRAMES    6000
#define RUNS      120

static void demo_step(cr_machine *m) { cr_demo_step(m); }

static const struct { uint16_t rom; void (*c)(cr_machine *); const char *name; }
checked[] = {
    {0x0575, demo_step, "demo_step"},
    {0x088f, cr_enemy_wander, "enemy_wander"},
    {0x08b7, cr_demo_steering, "demo_steering"},
    {0x08e1, cr_pursuer_limits, "pursuer_limits"},
    {0x181b, cr_enemy_chase, "enemy_chase"},
    {0x0800, cr_enemy_charge, "enemy_charge"},
    {0x1ae0, cr_enemy_tunnels, "enemy_tunnels"},
    {0x0daa, cr_enemy_dodge, "enemy_dodge"},
    {0x1c5b, cr_enemy_side_step, "enemy_side_step"},
    {0x1cb6, cr_set_speeds, "set_speeds"},
    {0x3986, cr_enemy_revive, "enemy_revive"},
    {0x1bb0, cr_enemy_release, "enemy_release"},
    {0x2d55, cr_squash_enemies, "squash_enemies"},
    {0x3806, cr_check_caught, "check_caught"},
    {0x2a93, cr_update_hiscore, "update_hiscore"},
    {0x10cc, cr_pursuer_appear, "pursuer_appear"},
    {0x1075, cr_pursuer_timeout, "pursuer_timeout"},
    {0x116a, cr_pursuer_catch, "pursuer_catch"},
    {0x200a, cr_pursuer_footprints, "pursuer_footprints"},
    {0x19c0, cr_pursuer_leave, "pursuer_leave"},
    {0x11f6, cr_animate_scenery, "animate_scenery"},
    {0x047f, cr_life_start, "life_start"},
    {0x0424, cr_level_next, "level_next"},
    {0x1d52, cr_select_paint_color, "select_paint_color"},
    {0x3b4a, cr_bonus_open, "bonus_open"},
    {0x3c17, cr_bonus_enter, "bonus_enter"},
    {0x0a4f, cr_find_open_directions, "find_open_directions"},
    {0x243f, cr_choose_directions, "choose_directions"},
    {0x15c6, cr_paint, "paint"},
    {0x2640, cr_move_objects, "move_objects"},
    {0x1327, cr_apply_corridor_limits, "apply_corridor_limits"},
    {0x14aa, cr_draw_under_bridges, "draw_under_bridges"},
    {0x0a1d, cr_board_bridge_roller, "board_bridge_roller"},
    {0x0981, cr_ride_bridge_roller, "ride_bridge_roller"},
    {0x3af1, cr_bridge_timer, "bridge_timer"},
    {0x127d, cr_check_level_done, "check_level_done"},
    {0x236c, cr_award_extra_life, "award_extra_life"},
    {0x2ae4, cr_steer_player, "steer_player"},
    {0x2c97, cr_animate_rollers, "animate_rollers"},
    {0x2ced, cr_face_objects, "face_objects"},
};
enum { NCHECKED = sizeof checked / sizeof checked[0] };

static long samples[NCHECKED];

/* -------------------------------------------------------- playing at random */

typedef struct {
    int stick_hold, idle;
    long coins_from;
    long levels_forced;
} player;

static player new_player(int run)
{
    player p = {0, 0, 0, 0};

    /* every sixth session starts with a long stretch without coins */
    if (run % 6 == 5)
        p.coins_from = FRAMES * 3 / 4;
    return p;
}

/* Coins and start whenever no game is running; a random stick otherwise. */
static void play_inputs(player *p, cr_machine *c, cr_machine *z, long frame)
{
    uint8_t cabinet = z->in0 & 0x10;
    uint8_t in0 = z->in0, in1 = 0x6f;

    if (RAM(z, R_MODE) & 3) {
        p->idle = 0;
        if (--p->stick_hold <= 0) {
            p->stick_hold = 4 + (int)(rnd() % 50);
            uint8_t stick = 0x0f;
            if (rnd() % 8)
                stick &= (uint8_t)~(1 << (rnd() % 4));
            if (rnd() % 10 == 0)
                stick &= (uint8_t)~(1 << (rnd() % 4));
            in0 = (uint8_t)(0xe0 | cabinet | stick);
        }
        if (cabinet)
            in1 = (uint8_t)(0x60 | (in0 & 0x0f));
    } else {
        p->idle++;
        in0 = (uint8_t)(0xef & ~0x10) | cabinet;
        if (frame < p->coins_from) {
            /* leave the machine alone */
        } else if (p->idle % 60 >= 20 && p->idle % 60 < 24)
            in0 &= (uint8_t)~(rnd() & 1 ? 0x20 : 0x40);
        if (frame >= p->coins_from && p->idle % 60 >= 50 && p->idle % 60 < 54)
            in1 &= (uint8_t)~(rnd() & 1 ? 0x20 : 0x40);
    }
    z->in0 = in0;
    z->in1 = in1;
    if (c) {
        c->in0 = in0;
        c->in1 = in1;
    }
}

static void poke(cr_machine *c, cr_machine *z, uint16_t a, uint8_t v)
{
    cr_write(z, a, v);
    if (c)
        cr_write(c, a, v);
}

/* Random play rarely finishes a board, so now and then force the conditions
 * for rare events: level done, high levels, extra life, bridge states. */
static void nudge(player *p, cr_machine *c, cr_machine *z)
{
    if (!(RAM(z, R_MODE) & 3) || RAM(z, R_MODE_TIMER) != 0 || rnd() % 300)
        return;
    switch (rnd() % 6) {
    case 0:                                     /* board finished */
        poke(c, z, 0x4e03, 1);
        poke(c, z, 0x4e04, 0x40);
        poke(c, z, 0x4e05, 2);
        poke(c, z, 0x4e12, 0);
        p->levels_forced++;
        break;
    case 1:                                     /* a later level */
        poke(c, z, R_LEVEL, (uint8_t)(rnd() % 20));
        break;
    case 2:                                     /* extra life due */
        poke(c, z, 0x4e01, 0x10);
        break;
    case 3:                                     /* the pursuer's flags */
        poke(c, z, 0x4e07, (uint8_t)(rnd() & 1 ? 0x01 : 0xff));
        poke(c, z, 0x4e12, (uint8_t)(rnd() % 0x40));
        break;
    case 4:                                     /* lose the life */
        poke(c, z, R_MODE, (uint8_t)(RAM(z, R_MODE) | 0x40));
        break;
    default:                                    /* holes have been used */
        poke(c, z, (uint16_t)(0x4e1e + rnd() % 4), (uint8_t)(rnd() % 0x12));
        break;
    }
}

static void power_on(cr_machine *c, cr_machine *z, const uint8_t *rom, int run)
{
    cr_machine_init(z, rom);
    /* coinage 1-3, any lives, difficulty and teleport holes */
    z->dsw1 = (uint8_t)((rnd() & 0x3c) | (1 + rnd() % 3));
    if (run & 1)
        z->in0 = 0xff;                          /* cocktail cabinet */
    if (c) {
        cr_machine_init(c, rom);
        c->dsw1 = z->dsw1;
        c->in0 = z->in0;
    }
}

/* ------------------------------------------------- mode 1: each routine */

static struct {
    cr_machine *machine;        /* the original being watched */
    cr_machine  copy;
    int         active, which;
    uint16_t    ret, sp;
    long        failures, step;
} watch;

static void watcher(z80_t *z)
{
    cr_machine *m = z->ctx;

    if (m != watch.machine)
        return;
    if (watch.active) {
        if (z->pc == watch.ret && z->sp == watch.sp) {
            watch.active = 0;
            if (watch.copy.fault
                || compare(&watch.copy, m, checked[watch.which].name, watch.step))
                watch.failures++;
            samples[watch.which]++;
        }
        return;
    }
    for (int i = 0; i < NCHECKED; i++)
        if (z->pc == checked[i].rom) {
            watch.active = 1;
            watch.which = i;
            watch.ret = (uint16_t)(m->ram.b[z->sp - 0x4c00]
                                   | (m->ram.b[z->sp - 0x4bff] << 8));
            watch.sp = (uint16_t)(z->sp + 2);
            watch.copy = *m;
            checked[i].c(&watch.copy);
            return;
        }
}

static int test_each_routine(const uint8_t *rom)
{
    static cr_machine z;
    long forced = 0;

    for (int run = 0; run < RUNS; run++) {
        player p = new_player(run);
        z80_t cpu;

        power_on(0, &z, rom, run);
        cpu_init(&cpu, &z);
        cpu_run(&cpu, MAIN_WAIT, MAIN_WAIT);

        watch.machine = &z;
        watch.active = 0;
        cpu_trace = watcher;
        for (long f = 0; f < FRAMES && !watch.failures; f++) {
            watch.step = run * 100000L + f;
            play_inputs(&p, 0, &z, f);
            nudge(&p, 0, &z);
            cpu_push(&cpu, cpu.pc);
            cpu.pc = 0x0038;
            cpu_run(&cpu, MAIN_STEP, MAIN_STEP);
            cpu_run(&cpu, MAIN_WAIT, MAIN_WAIT);
        }
        cpu_trace = 0;
        forced += p.levels_forced;
        if (watch.failures)
            return 1;
    }
    for (int i = 0; i < NCHECKED; i++)
        printf("ok   %-22s %8ld calls during play\n", checked[i].name, samples[i]);
    printf("     (%d games sessions, %ld boards force-finished)\n", RUNS, forced);
    return 0;
}

/* ------------------------------------------------ mode 2: whole program */

static int test_whole_program(const uint8_t *rom)
{
    static cr_machine c, z;
    long total = 0, games = 0, best_level = 0;

    for (int run = 0; run < RUNS; run++) {
        player p = new_player(run);
        z80_t cpu;
        int was_playing = 0;

        power_on(&c, &z, rom, run);
        cpu_init(&cpu, &z);
        cr_boot(&c);
        cpu_run(&cpu, MAIN_WAIT, MAIN_WAIT);

        for (long f = 0; f < FRAMES; f++, total++) {
            int playing;

            play_inputs(&p, &c, &z, f);
            nudge(&p, &c, &z);

            cr_interrupt(&c);
            cr_main_step(&c);

            cpu_push(&cpu, cpu.pc);
            cpu.pc = 0x0038;
            cpu_run(&cpu, MAIN_STEP, MAIN_STEP);
            cpu_run(&cpu, MAIN_WAIT, MAIN_WAIT);

            if (c.fault || compare(&c, &z, "whole program", run * 100000L + f)) {
                printf("     (run %d frame %ld mode %02X level %d)\n", run, f,
                       RAM(&c, R_MODE), RAM(&c, R_LEVEL));
                return 1;
            }
            playing = (RAM(&c, R_MODE) & 3) != 0;
            games += playing && !was_playing;
            was_playing = playing;
            if (playing && RAM(&c, R_LEVEL) > best_level)
                best_level = RAM(&c, R_LEVEL);
        }
    }
    printf("ok   whole program: %ld frames identical, %ld games started, "
           "levels up to %ld\n", total, games, best_level);
    return 0;
}

int test_play(const uint8_t *rom)
{
    return test_each_routine(rom) || test_whole_program(rom);
}
