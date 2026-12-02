/* oracle_test.c -- differential test: original Z80 routine vs. translated C.
 *
 * Both sides start from the same machine state; the original runs on the test
 * interpreter, the translation runs natively; memory must end up identical.
 * The only area excluded is the original's stack (4F80-4FAF).
 *
 * usage: oracle_test <assets/gfx.dat>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cr_assets.h"
#include "cr_screen.h"
#include "cr_sound.h"
#include "cr_system.h"
#include "board_test.h"
#include "flow_test.h"
#include "harness.h"
#include "play_test.h"
#include "ui_test.h"

/* ------------------------------------------------------------------- sound */

static const struct { const char *name; void (*c)(cr_machine *); uint16_t rom; } triggers[] = {
    {"sfx_a_81", cr_sfx_a_start_81, 0x31ee}, {"sfx_a_82", cr_sfx_a_start_82, 0x31d7},
    {"sfx_a_85", cr_sfx_a_start_85, 0x31f4}, {"sfx_b_81", cr_sfx_b_start_81, 0x31c9},
    {"sfx_b_82", cr_sfx_b_start_82, 0x31c0}, {"sfx_b_stop", cr_sfx_b_stop, 0x31d1},
    {"sfx_c", cr_sfx_c_start, 0x31e0},
};
enum { NTRIG = sizeof triggers / sizeof triggers[0] };

static int test_sound(const uint8_t *rom)
{
    static cr_machine c, z;
    long frames = 0;

    cr_machine_init(&c, rom);
    cr_machine_init(&z, rom);
    c.ram.v.game_mode = z.ram.v.game_mode = 1;

    for (long f = 0; f < 400000; f++, frames++) {
        /* scripted start: each tune alone and long enough to loop */
        if (f < 24000) {
            if (f % 8000 == 0) {
                int tune = 1 + (int)(f / 8000);
                c.ram.v.music_req = z.ram.v.music_req = (uint8_t)(0x80 | tune);
            }
        } else {
            uint32_t r = rnd() % 1000;
            if (r < 40) {
                int t = (int)(rnd() % NTRIG);
                triggers[t].c(&c);
                call0(&z, triggers[t].rom);
            } else if (r == 40) {
                int tune = 1 + (int)(rnd() % 3);
                cr_music_start(&c, tune);
                z.ram.v.music_req = (uint8_t)(0x80 | tune);
            } else if (r < 44) {
                c.ram.v.music_req = z.ram.v.music_req = 0;
            } else if (r == 44) {
                uint8_t mode = (uint8_t)(rnd() % 4);
                c.ram.v.game_mode = z.ram.v.game_mode = mode;
            }
        }

        cr_sound_frame(&c);
        cr_frame_counter_tick(&c);
        call0(&z, 0x320d);
        call0(&z, 0x1050);

        if (c.fault) {
            printf("FAIL sound frame %ld: unknown stream command\n", f);
            return 1;
        }
        if (compare(&c, &z, "sound", f))
            return 1;
    }
    printf("ok   sound driver: %ld frames identical\n", frames);
    return 0;
}

/* ------------------------------------------------------------------ screen */

static void randomize(cr_machine *c, cr_machine *z)
{
    for (int a = 0x4000; a < 0x5000; a++) {
        /* bias the tiles towards CC-CF so the counting path is exercised */
        uint8_t v = (rnd() & 3) ? (uint8_t)rnd() : (uint8_t)(0xcc + (rnd() & 3));
        cr_write(c, (uint16_t)a, v);
        cr_write(z, (uint16_t)a, v);
    }
}

static int test_screen(const uint8_t *rom)
{
    static const struct { const char *name; void (*c)(cr_machine *); uint16_t rom; } simple[] = {
        {"draw_credit_labels", cr_draw_credit_labels, 0x2e2a},
        {"draw_hiscore_label", cr_draw_hiscore_label, 0x2e4c},
        {"draw_game_over", cr_draw_game_over, 0x241b},
        {"recolor_playfield", cr_recolor_playfield, 0x2f42},
        {"draw_board_base", cr_draw_board_base, 0x2e6f},
        {"place_bay_a", cr_place_bay_a, 0x2eda}, {"place_bay_b", cr_place_bay_b, 0x2ee2},
        {"place_bay_c", cr_place_bay_c, 0x2ef2}, {"place_bay_d", cr_place_bay_d, 0x2efa},
    };
    static cr_machine c, z;
    const int rounds = 300;
    int blocks = 0;

    cr_machine_init(&c, rom);
    cr_machine_init(&z, rom);

    for (size_t t = 0; t < sizeof simple / sizeof simple[0]; t++) {
        for (int i = 0; i < rounds; i++) {
            randomize(&c, &z);
            simple[t].c(&c);
            call0(&z, simple[t].rom);
            if (compare(&c, &z, simple[t].name, i))
                return 1;
        }
        printf("ok   %-20s %d random states\n", simple[t].name, rounds);
    }

    for (int i = 0; i < rounds * 4; i++) {
        randomize(&c, &z);
        cr_count_painted_cell(&c);
        z80_call(&z, 0x2ac3, (regs){.c = 1, .hl = 0x4e05});
        if (compare(&c, &z, "count_painted_cell", i))
            return 1;
    }
    printf("ok   %-20s %d random states\n", "count_painted_cell", rounds * 4);

    for (int i = 0; i < rounds; i++) {
        uint16_t dst = (uint16_t)(0x4000 + rnd() % 0x200);
        uint16_t skip = (uint16_t)(1 + rnd() % 31);
        uint8_t value = (uint8_t)rnd(), runs = (uint8_t)(1 + rnd() % 8);
        int seq = i & 1;

        randomize(&c, &z);
        if (seq) cr_fill_sequence(&c, dst, skip, value, runs);
        else     cr_fill_constant(&c, dst, skip, value, runs);
        z80_call(&z, seq ? 0x2895 : 0x28a7,
                 (regs){.a = value, .c = runs, .de = skip, .hl = dst});
        if (compare(&c, &z, seq ? "fill_sequence" : "fill_constant", i))
            return 1;

        randomize(&c, &z);
        cr_fill_video(&c, value);
        z80_call(&z, 0x2e65, (regs){.a = value});
        cr_fill_color(&c, runs);
        z80_call(&z, 0x2e5b, (regs){.a = runs});
        cr_flip_screen(&c, i & 1);
        call0(&z, (i & 1) ? 0x2dda : 0x2dd7);
        if (compare(&c, &z, "screen_fills", i))
            return 1;
    }
    printf("ok   %-20s %d random states\n", "fills and flip", rounds);

    /* every inline string block used by the program */
    for (int at = 0; at < CR_ROM_SIZE - 6; at++) {
        int column = rom[at] == 0xcd && rom[at + 1] == 0x80 && rom[at + 2] == 0x28;
        int copy = rom[at] == 0xcd && rom[at + 1] == 0xe9 && rom[at + 2] == 0x2d;
        if (!column && !copy)
            continue;
        uint16_t block = (uint16_t)(at + 3);
        uint16_t dst = cr_rom_word(&c, (uint16_t)(block + 1));
        if (dst < 0x4000 || dst >= 0x4800)
            continue;
        randomize(&c, &z);
        if (column) cr_draw_column(&c, block);
        else        cr_copy_block(&c, block);
        z80_call_until(&z, column ? 0x2880 : 0x2de9, block,
                       (uint16_t)(block + 3 + rom[block]), (regs){0});
        if (compare(&c, &z, column ? "draw_column" : "copy_block", at))
            return 1;
        blocks++;
    }
    printf("ok   %-20s %d blocks from the ROM\n", "inline strings", blocks);
    return 0;
}

/* How much of a ROM range the original executed while being compared. */
static void coverage(const char *name, int from, int to, const char *listing_hint)
{
    int n = 0;
    for (int a = from; a < to; a++)
        n += visited[a];
    printf("     %-20s %d instruction addresses exercised in %04X-%04X%s\n",
           name, n, from, to, listing_hint);
}

int main(int argc, char **argv)
{
    static cr_assets assets;

    if (cr_assets_load(&assets, argc > 1 ? argv[1] : "assets/gfx.dat"))
        return 2;
    int fail = test_ui(assets.program) || test_boards(assets.program)
            || test_sound(assets.program) || test_screen(assets.program)
            || test_flow(assets.program) || test_play(assets.program);
    if (!fail) {
        coverage("sound code", 0x31c0, 0x3447, "");
        coverage("stream commands", 0x3518, 0x3757, "");
        static const uint16_t blocks[] = {
            0x3518, 0x357f, 0x3596, 0x35c2, 0x35ca, 0x35e9, 0x360d, 0x3618,
            0x3638, 0x3640, 0x3663, 0x366b, 0x368d, 0x3694, 0x36aa, 0x36cc,
            0x36d4, 0x36f1, 0x3714, 0x371c, 0x373a, 0x374b,
        };
        for (size_t i = 0; i < sizeof blocks / sizeof blocks[0]; i++)
            if (!visited[blocks[i]])
                printf("     note: block %04X never reached by these tests\n", blocks[i]);
        if (argc > 2) {             /* list of executed ROM addresses */
            FILE *f = fopen(argv[2], "w");
            if (f) {
                for (int a = 0; a < CR_ROM_SIZE; a++)
                    if (visited[a])
                        fprintf(f, "%04x\n", a);
                fclose(f);
            }
        }
        printf("ALL TESTS PASSED\n");
    }
    return fail;
}
