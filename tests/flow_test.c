/* flow_test.c -- interrupt, power-on, main loop and front-end screens. */
#include <stdio.h>
#include <string.h>

#include "cr_demo.h"
#include "cr_frontend.h"
#include "cr_game.h"
#include "cr_play.h"
#include "cr_ramdefs.h"
#include "harness.h"
#include "flow_test.h"

#define MAIN_STEP 0x027b
#define MAIN_WAIT 0x0393

/* ------------------------------------------------------------ whole program */

/* Coins, start and joystick presses lasting a few frames each. */
static void random_inputs(cr_machine *c, cr_machine *z, int *hold)
{
    if (--*hold > 0)
        return;
    *hold = 1 + (int)(rnd() % 20);

    uint8_t in0 = (uint8_t)(c->in0 | 0xef);
    uint8_t in1 = (uint8_t)(c->in1 | 0x6f);
    in0 = (uint8_t)((in0 & 0xef) | (c->in0 & 0x10));
    switch (rnd() % 8) {
    case 0: in0 &= (uint8_t)~0x20; break;               /* coin 2   */
    case 1: in0 &= (uint8_t)~0x40; break;               /* coin 1   */
    case 2: in0 &= (uint8_t)~0x80; break;               /* service  */
    case 3: if (rnd() % 4 == 0) in1 &= (uint8_t)~0x20; break;
    case 4: if (rnd() % 4 == 0) in1 &= (uint8_t)~0x40; break;
    case 5: in0 &= (uint8_t)~(1 << (rnd() % 4)); break;
    case 6: in1 &= (uint8_t)~(1 << (rnd() % 4)); break;
    default: break;
    }
    c->in0 = z->in0 = in0;
    c->in1 = z->in1 = in1;
}

/* Power both versions on and compare them frame by frame. */
static int lockstep_run(const uint8_t *rom, int run, int with_inputs,
                        long frames)
{
    static cr_machine c, z;
    z80_t cpu;
    int hold = 0;

    cr_machine_init(&c, rom);
    cr_machine_init(&z, rom);
    if (with_inputs) {
        c.dsw1 = z.dsw1 = (uint8_t)(rnd() & 0x3f);
        if (rnd() & 1)                                  /* cocktail */
            c.in0 = z.in0 = 0xff;
    }
    cpu_init(&cpu, &z);

    cr_boot_screen(&c);
    cpu_run(&cpu, 0x0233, 0x0233);
    if (memcmp(c.vram, z.vram, sizeof c.vram) || memcmp(c.cram, z.cram, sizeof c.cram)) {
        printf("FAIL run %d: power-on screen differs\n", run);
        return 1;
    }

    cr_boot(&c);
    cpu_run(&cpu, MAIN_WAIT, MAIN_WAIT);
    if (compare(&c, &z, "boot", run))
        return 1;

    for (long f = 0; f < frames; f++) {
        if (with_inputs)
            random_inputs(&c, &z, &hold);

        cr_interrupt(&c);
        cr_main_step(&c);

        cpu_push(&cpu, cpu.pc);
        cpu.pc = 0x0038;
        /* the interrupt returns into the wait loop, which now lets one more
         * main loop step through */
        cpu_run(&cpu, MAIN_STEP, MAIN_STEP);
        cpu_run(&cpu, MAIN_WAIT, MAIN_WAIT);
        if (c.fault || compare(&c, &z, "lockstep", f)) {
            printf("     (run %d, mode %02X, credits %02X, scene %02X)\n", run,
                   RAM(&c, R_MODE), RAM(&c, R_CREDITS), RAM(&c, 0x4fc0));
            return 1;
        }
    }
    return 0;
}

static int test_lockstep(const uint8_t *rom)
{
    if (lockstep_run(rom, 0, 0, 100000))
        return 1;
    printf("ok   power-on, never touched: 100000 frames identical "
           "(title, demonstration, repeat)\n");

    for (int run = 1; run <= 150; run++)
        if (lockstep_run(rom, run, 1, 3000))
            return 1;
    printf("ok   150 power-ons with random inputs: 450000 frames identical\n");
    return 0;
}

/* ----------------------------------------------------- routine by routine */

static void randomize_state(cr_machine *c, cr_machine *z)
{
    static const uint8_t frames[] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x08, 0x09, 0x0f, 0x10, 0x17, 0x35,
        0x4e, 0x4f, 0x57, 0x75, 0xa8, 0xa9, 0x20, 0x30, 0x31, 0x71,
    };

    for (int a = 0x4000; a < 0x5000; a++)
        cr_write(c, (uint16_t)a, (uint8_t)rnd());

    /* the sound driver needs a coherent state: idle, or a fresh request */
    memset(&c->ram.b[0x40], 0, 0x39);
    memset(&c->ram.v.sfx_c, 0, sizeof c->ram.v.sfx_c);
    if (rnd() % 4 == 0)
        c->ram.v.music_req = (uint8_t)(0x81 + rnd() % 3);
    else if (rnd() % 8 == 0) {
        c->ram.v.music_req = 3;         /* tune 3 playing, mid-note, so that */
        c->ram.v.player.frames_left = 0xff;     /* long waits stay in range  */
    }

    if (rnd() & 1)
        c->ram.v.frame_lo = frames[rnd() % sizeof frames];
    c->ram.v.prot_ticks = (uint8_t)(rnd() & 1 ? 0x3b : rnd() % 0x3c);
    c->ram.v.prot_index = (uint8_t)(rnd() & 1 ? 0x1d : rnd() % 0x1e);
    if (rnd() & 1) RAM(c, R_PAUSE) = (uint8_t)(rnd() % 3);
    if (rnd() & 1) RAM(c, R_MODE_TIMER) = (uint8_t)(rnd() % 2);
    if (rnd() & 1) RAM(c, R_CREDITS) = (uint8_t)(rnd() % 3);
    if (rnd() & 1) RAM(c, R_MODE) &= (uint8_t)(rnd() & 1 ? 0x0f : 0x0c);
    if (rnd() & 1) RAM(c, R_ATTRACT) = (uint8_t)(rnd() & 1 ? 0 : 0x81);
    if (rnd() & 1) RAM(c, R_CREDIT_SCREEN) = 0;
    if (rnd() & 1) RAM(c, R_COIN1) &= 0xf0;
    if (rnd() & 1) RAM(c, R_COIN2) &= 0xf0;
    if (rnd() & 1) RAM(c, R_ENTRY_TIMER) = (uint8_t)(rnd() % 3);
    if (rnd() & 1) RAM(c, R_TAMPER) = c->ram.v.prot_ticks;
    if (rnd() & 1) RAM(c, R_TAMPER + 1) = 0xff;
    if (rnd() & 1) RAM(c, R_LEVEL_ICONS) = (uint8_t)(rnd() % 24);

    /* values the program keeps in range */
    RAM(c, R_ENTRY) = rnd() & 1 ? 0 : (uint8_t)rnd();
    RAM(c, R_ENTRY_RANKS) = (uint8_t)(rnd() % 6);
    RAM(c, R_ENTRY_RANKS + 1) = (uint8_t)(rnd() % 6);
    RAM(c, R_ENTRY_RANK) = (uint8_t)(1 + rnd() % 5);
    RAM(c, R_ENTRY_CURSOR) = (uint8_t)(rnd() % 3);
    for (int i = 0; i < 3; i++)
        RAM(c, R_ENTRY_REPEAT + i) = (uint8_t)(rnd() % 3 ? 0 : rnd() % 3);
    for (int i = 0; i < 5; i++) {       /* letters, and scores that collide */
        static const uint8_t edge[] = {0x40, 0x41, 0x5a, 0x4d};
        for (int k = 0; k < 3; k++) {
            RAM(c, R_HS_TABLE + i * 6 + k) = edge[rnd() % 4];
            RAM(c, R_HS_TABLE + i * 6 + 3 + k) = (uint8_t)(rnd() % 3);
        }
    }
    for (int k = 0; k < 3; k++) {
        RAM(c, R_PLAYER_STATE + k) = (uint8_t)(rnd() % 3);
        RAM(c, R_P2_STATE + k) = (uint8_t)(rnd() % 3);
    }

    /* the list of a waiting player's footprints: up to two per column, each
     * of the 28 columns closed by a zero */
    for (int i = 0, col = 0; col < 32; col++) {
        for (int n = (int)(rnd() % 3); n > 0; n--)
            RAM(c, 0x4e80 + i++) = (uint8_t)(1 + rnd() % 255);
        RAM(c, 0x4e80 + i++) = 0;
    }

    /* objects: often on the 8 pixel grid or at special places */
    for (uint16_t o = 0x4fe4; o < 0x4fee; o += 2) {
        static const uint8_t spots[][2] = {
            {0x88, 0x80}, {0x88, 0xd0}, {0x60, 0x60}, {0xb0, 0x60},
            {0xb8, 0xc0}, {0x58, 0xc0}, {0xb8, 0x78}, {0x58, 0x78},
            {0x88, 0x10}, {0x88, 0x00}, {0x18, 0x60}, {0xf0, 0x60},
            {0x88, 0x98}, {0x88, 0xc0}, {0x88, 0x60}, {0x88, 0x5f},
        };
        switch (rnd() % 4) {
        case 0:
            RAM(c, o) &= 0xf8;
            RAM(c, o + 1) &= 0xf8;
            break;
        case 1: {
            int s = (int)(rnd() % 16);
            RAM(c, o) = spots[s][0];
            RAM(c, o + 1) = spots[s][1];
            break;
        }
        case 2:                                 /* around the bridges */
            RAM(c, o) = (uint8_t)(rnd() & 1 ? 0x88 : 0x74 + rnd() % 0x28);
            RAM(c, o + 1) = (uint8_t)(rnd() & 1 ? 0x98 + 0x28 * (rnd() & 1)
                                      : 0x48 + rnd() % 0x32);
            break;
        default:
            break;
        }
    }
    if (rnd() & 1) RAM(c, 0x4e11) = 0;
    if (rnd() & 1) RAM(c, 0x4e10) = 0;
    if (rnd() & 1) RAM(c, 0x4e1b) = 0;
    if (rnd() & 1) RAM(c, 0x4e16) = 0;
    if (rnd() & 1) { RAM(c, 0x4e03) = 1; RAM(c, 0x4e12) = (uint8_t)(rnd() % 2); }
    if (rnd() & 1) RAM(c, 0x4cde) = c->ram.v.prot_ticks;
    if (rnd() & 1) RAM(c, 0x4cdf) = 0xff;
    if (rnd() & 1) RAM(c, 0x4cda) = c->ram.v.prot_ticks;
    if (rnd() & 1) RAM(c, 0x4cdb) = 0xff;
    if (rnd() & 1) RAM(c, 0x4c8f) = (uint8_t)(rnd() % 0x1a);
    if (rnd() & 1) RAM(c, 0x4c8c) = 7;
    if (rnd() & 1) RAM(c, 0x4c9d) = (uint8_t)(rnd() % 2);
    for (int i = 0; i < 2; i++)
        if (rnd() & 1) RAM(c, R_P1_LIVES + i) = 1;

    /* enemies waiting at one side with the player at the other */
    if (rnd() % 4 == 0) {
        int left = rnd() & 1;
        static const uint8_t ys[] = {0x78, 0x98, 0xc0, 0x60};

        RAM(c, 0x4fe4) = left ? 0x58 : 0xc8;
        RAM(c, 0x4fe5) = (uint8_t)(0x50 + rnd() % 0x20);
        for (int i = 0; i < 2; i++) {
            RAM(c, 0x4fe8 + i * 2) = left ? 0x48 : 0xb8;
            RAM(c, 0x4fe9 + i * 2) = ys[rnd() % 4];
        }
    }
    /* the special spots of 0DAA, with the tile each one asks for */
    if (rnd() % 4 == 0) {
        uint16_t rec;

        RAM(c, 0x4e1b) = (uint8_t)(5 + rnd() % 6);
        rec = (uint16_t)((RAM(c, 0x4e1b) < 7 ? 0x0e45 : RAM(c, 0x4e1b) < 9
                          ? 0x0e6d : 0x0e95) + 10 * (rnd() % 4));
        const uint8_t *r = &c->rom[rec];
        cr_write(c, (uint16_t)(r[0] | r[1] << 8), r[2]);
        for (int i = 0; i < 2; i++) {
            uint16_t o = (uint16_t)(0x4fe8 + i * 2);
            if (r[3]) RAM(c, o) = r[3];
            else      RAM(c, o + 1) = r[4];
        }
        RAM(c, 0x4fe4) = (uint8_t)(r[6] + rnd() % (uint8_t)(r[5] - r[6] + 2));
        RAM(c, 0x4fe5) = (uint8_t)(r[8] + rnd() % (uint8_t)(r[7] - r[8] + 2));
    }

    /* a moving bridge roller on top of the enemies, large bonus values */
    if (rnd() % 4 == 0) {
        RAM(c, 0x4fc6) = (uint8_t)(0xb8 + rnd() % 8);
        RAM(c, 0x4fd6) = (uint8_t)(1 << (rnd() % 4));
        for (int i = 0; i < 2; i++) {
            RAM(c, 0x4fe8 + i * 2) = (uint8_t)(RAM(c, 0x4fe6) + rnd() % 5 - 2);
            RAM(c, 0x4fe9 + i * 2) = (uint8_t)(RAM(c, 0x4fe7) + rnd() % 5 - 2);
            RAM(c, 0x4fd8 + i * 2) &= (uint8_t)(0xf0 | RAM(c, 0x4fd6));
            if (rnd() & 1)
                RAM(c, 0x4fc8 + i * 2) &= (uint8_t)~0x08;
        }
        if (rnd() & 1) {                /* every value of the points table */
            static const uint8_t low[] = {0x05, 0x10, 0x20, 0x40, 0x80, 0x60, 0};
            static const uint8_t high[] = {0x00, 0x01, 0x06, 0x09, 0x16, 0x64};

            RAM(c, 0x4e0e) = low[rnd() % 7];
            RAM(c, 0x4e0f) = high[rnd() % 6];
        }
    }
    /* an enemy on the player's row beside a parked bridge roller */
    if (rnd() % 4 == 0) {
        int left = rnd() & 1;

        RAM(c, 0x4fe4) = left ? 0x58 : 0xb8;
        RAM(c, 0x4fe5) = 0x60;
        RAM(c, 0x4fe8) = RAM(c, 0x4fea) = (uint8_t)(0x20 + (rnd() % 24) * 8);
        RAM(c, 0x4fe9) = RAM(c, 0x4feb) = 0x60;
        cr_write(c, left ? 0x4174 : 0x4294, left ? 0xdc : 0xde);
        RAM(c, 0x4e1b) = (uint8_t)(4 + rnd() % 4);
        RAM(c, 0x4e06) = (uint8_t)(rnd() % 4);
        RAM(c, 0x4e11) = 0;
    }
    /* the pursuer's countdowns about to expire */
    if (rnd() % 4 == 0) {
        RAM(c, 0x4e10) = (uint8_t)(rnd() % 3);
        RAM(c, 0x4e08) = (uint8_t)(rnd() % 3);
        RAM(c, 0x4e06) = (uint8_t)(rnd() % 8);
        c->ram.v.frame_lo &= 0xf0;
    }

    /* bonus holes: painted floor, counts around the limit */
    for (int i = 0; i < 4; i++) {
        static const uint16_t cell[4] = {0x42a8, 0x4128, 0x42b1, 0x4131};
        static const uint16_t part[4] = {0x00, 0x01, 0x20, 0x21};
        uint8_t color = (uint8_t)(2 + 2 * (rnd() % 3));

        if (rnd() & 1)
            RAM(c, 0x4e1e + i) = (uint8_t)((rnd() & 0x80) | (0x0e + rnd() % 4));
        if (rnd() & 1)
            continue;
        for (int k = 0; k < 4; k++) {
            cr_write(c, (uint16_t)(cell[i] + part[k]), 0xff);
            cr_write(c, (uint16_t)(cell[i] + part[k] + 0x400),
                     rnd() % 12 ? color : (uint8_t)rnd());
        }
    }

    c->in0 = z->in0 = (uint8_t)rnd();
    c->in1 = z->in1 = (uint8_t)(rnd() & 0x6f);
    c->dsw1 = z->dsw1 = (uint8_t)(rnd() & 0x3f);

    memcpy(z->vram, c->vram, sizeof c->vram);
    memcpy(z->cram, c->cram, sizeof c->cram);
    z->ram = c->ram;
    memcpy(z->latch, c->latch, sizeof c->latch);
    memcpy(z->wsg, c->wsg, sizeof c->wsg);
    memcpy(z->spr_xy, c->spr_xy, sizeof c->spr_xy);
}

static void interrupt_c(cr_machine *m) { cr_interrupt(m); }

static int test_routines(const uint8_t *rom)
{
    /* stop = SENTINEL for routines that return; 0386 for 3C80, which jumps.
     * hl/de: registers the original still has on entry and relies on. */
    static const struct {
        const char *name; void (*c)(cr_machine *); uint16_t rom, stop, hl, de;
    } list[] = {
        {"video interrupt", interrupt_c, 0x0038, SENTINEL, 0, 0},
        {"boot_screen", cr_boot_screen, 0x0b66, SENTINEL, 0, 0},
        {"clear_screen", cr_clear_screen, 0x0d50, SENTINEL, 0, 0},
        {"draw_level_icons", cr_draw_level_icons, 0x2238, SENTINEL, 0, 0},
        {"draw_roller_bays", cr_draw_roller_bays, 0x1000, SENTINEL, 0, 0},
        {"draw_lives", cr_draw_lives, 0x21ac, SENTINEL, 0, 0},
        {"reset_objects", cr_reset_objects, 0x2c5a, SENTINEL, 0, 0},
        {"level_setup", cr_level_setup, 0x039f, SENTINEL, 0, 0},
        {"credit_screen", cr_credit_screen, 0x0c54, SENTINEL, 0, 0},
        {"highscore_screen", cr_highscore_screen, 0x3c80, 0x0386, 0, 0},
        {"highscore_reset", cr_highscore_reset, 0x1da8, SENTINEL, 0, 0},
        {"highscore_table", cr_highscore_draw_table, 0x3cc7, SENTINEL, 0, 0},
        {"initials_entry", cr_initials_entry, 0x1dc4, SENTINEL, 0, 0},
        {"blink_player_label", cr_blink_player_label, 0x23bc, SENTINEL, 0, 0},
        {"pause_message", cr_pause_message, 0x23fc, SENTINEL, 0, 0},
        {"life_start", cr_life_start, 0x047f, SENTINEL, R_MODE, 0},
        {"level_next", cr_level_next, 0x0424, SENTINEL, R_MODE, 0},
        {"dissolve", cr_dissolve, 0x12c6, SENTINEL, 0, 0},
        {"select_paint_color", cr_select_paint_color, 0x1d52, SENTINEL, 0, 0},
        {"bonus_open", cr_bonus_open, 0x3b4a, SENTINEL, 0x4c87, 0x43d4},
        {"bonus_enter", cr_bonus_enter, 0x3c17, SENTINEL, 0, 0},
        {"find_directions", cr_find_open_directions, 0x0a4f, SENTINEL, 0, 0},
        {"choose_directions", cr_choose_directions, 0x243f, SENTINEL, 0, 0},
        {"corridor_limits", cr_apply_corridor_limits, 0x1327, SENTINEL, 0, 0},
        {"paint", cr_paint, 0x15c6, SENTINEL, 0, 0},
        {"move_objects", cr_move_objects, 0x2640, SENTINEL, 0, 0},
        {"steer_player", cr_steer_player, 0x2ae4, SENTINEL, 0, 0},
        {"board_roller", cr_board_bridge_roller, 0x0a1d, SENTINEL, 0, 0},
        {"ride_roller", cr_ride_bridge_roller, 0x0981, SENTINEL, 0, 0},
        {"bridge_timer", cr_bridge_timer, 0x3af1, SENTINEL, 0, 0},
        {"under_bridges", cr_draw_under_bridges, 0x14aa, SENTINEL, 0, 0},
        {"animate_rollers", cr_animate_rollers, 0x2c97, SENTINEL, 0, 0},
        {"face_objects", cr_face_objects, 0x2ced, SENTINEL, 0, 0},
        {"check_level_done", cr_check_level_done, 0x127d, SENTINEL, 0, 0},
        {"extra_life", cr_award_extra_life, 0x236c, SENTINEL, 0, 0},
        {"enemy_wander", cr_enemy_wander, 0x088f, SENTINEL, 0, 0},
        {"demo_steering", cr_demo_steering, 0x08b7, SENTINEL, 0, 0},
        {"pursuer_limits", cr_pursuer_limits, 0x08e1, SENTINEL, 0, 0},
        {"enemy_chase", cr_enemy_chase, 0x181b, SENTINEL, 0, 0},
        {"enemy_charge", cr_enemy_charge, 0x0800, SENTINEL, 0, 0},
        {"enemy_tunnels", cr_enemy_tunnels, 0x1ae0, SENTINEL, 0, 0},
        {"enemy_dodge", cr_enemy_dodge, 0x0daa, SENTINEL, 0, 0},
        {"enemy_side_step", cr_enemy_side_step, 0x1c5b, SENTINEL, 0, 0},
        {"set_speeds", cr_set_speeds, 0x1cb6, SENTINEL, 0, 0},
        {"enemy_revive", cr_enemy_revive, 0x3986, SENTINEL, 0, 0},
        {"enemy_release", cr_enemy_release, 0x1bb0, SENTINEL, 0, 0},
        {"squash_enemies", cr_squash_enemies, 0x2d55, SENTINEL, 0, 0},
        {"check_caught", cr_check_caught, 0x3806, SENTINEL, 0, 0},
        {"update_hiscore", cr_update_hiscore, 0x2a93, SENTINEL, 0, 0},
        {"pursuer_appear", cr_pursuer_appear, 0x10cc, SENTINEL, 0, 0},
        {"pursuer_timeout", cr_pursuer_timeout, 0x1075, SENTINEL, 0, 0},
        {"pursuer_catch", cr_pursuer_catch, 0x116a, SENTINEL, 0, 0},
        {"pursuer_footprints", cr_pursuer_footprints, 0x200a, SENTINEL, 0, 0},
        {"pursuer_leave", cr_pursuer_leave, 0x19c0, SENTINEL, 0, 0},
        {"animate_scenery", cr_animate_scenery, 0x11f6, SENTINEL, 0, 0},
    };
    static cr_machine c, z;
    const int rounds = 4000;

    cr_machine_init(&c, rom);
    cr_machine_init(&z, rom);

    for (size_t t = 0; t < sizeof list / sizeof list[0]; t++) {
        /* the dissolve is two orders of magnitude slower than the rest */
        int n = list[t].rom == 0x12c6 || list[t].rom == 0x0424 ? 100 : rounds;

        for (int i = 0; i < n; i++) {
            randomize_state(&c, &z);
            list[t].c(&c);
            z80_call_until(&z, list[t].rom, SENTINEL, list[t].stop,
                           (regs){.hl = list[t].hl, .de = list[t].de});
            if (c.fault || compare(&c, &z, list[t].name, i))
                return 1;
        }
        printf("ok   %-20s %d random states\n", list[t].name, n);
    }

    for (int i = 0; i < rounds; i++) {
        uint8_t p1, p2;

        randomize_state(&c, &z);
        cr_highscore_insert(&c, &p1, &p2);
        regs r = z80_call(&z, 0x1df1, (regs){0});
        if (compare(&c, &z, "highscore_insert", i))
            return 1;
        if (r.bc != (uint16_t)(p1 << 8 | p2)) {
            printf("FAIL highscore_insert %d: ranks %d,%d vs %04X\n", i, p1, p2, r.bc);
            return 1;
        }
    }
    printf("ok   %-20s %d random states\n", "highscore_insert", rounds);

    for (int i = 0; i < rounds * 4; i++) {
        static const uint8_t scenes[] = {0, 1, 3, 7, 0x0f, 0x1f};

        randomize_state(&c, &z);
        uint8_t scene = rnd() % 10 ? scenes[rnd() % 6] : (uint8_t)rnd();
        uint8_t progress = (uint8_t)(rnd() & 1 ? rnd() : rnd() & 0x70);
        uint8_t x = (uint8_t)rnd();
        if (rnd() & 1) {                /* places the script waits for */
            static const uint8_t cue[] = {0, 1, 0x18, 0x50, 0x58, 0xc0, 0x60, 0xb8};
            x = cue[rnd() % 8];
        }
        RAM(&c, 0x4fc0) = RAM(&z, 0x4fc0) = scene;
        RAM(&c, 0x4fc1) = RAM(&z, 0x4fc1) = progress;
        RAM(&c, 0x4fe4) = RAM(&z, 0x4fe4) = x;
        if (rnd() & 1)
            RAM(&c, 0x4ca2) = RAM(&z, 0x4ca2) = (uint8_t)(rnd() % 11);
        int flag = cr_demo_step(&c);
        regs r = z80_call(&z, 0x0575, (regs){0});
        if (compare(&c, &z, "demo_step", i))
            return 1;
        if (flag != (r.f >> 7)) {
            printf("FAIL demo_step %d (scene %02X): sign %d, original %d\n",
                   i, scene, flag, r.f >> 7);
            return 1;
        }
    }
    printf("ok   %-20s %d random states\n", "demo_step", rounds * 4);

    for (int i = 0; i < rounds * 4; i++) {
        z80_t cpu;

        randomize_state(&c, &z);
        cr_main_step(&c);
        cpu_init(&cpu, &z);
        cpu.pc = MAIN_STEP;
        cpu_run(&cpu, MAIN_WAIT, MAIN_WAIT);
        if (compare(&c, &z, "main_step", i))
            return 1;
    }
    printf("ok   %-20s %d random states\n", "main_step", rounds * 4);
    return 0;
}

int test_flow(const uint8_t *rom)
{
    return test_routines(rom) || test_lockstep(rom);
}
