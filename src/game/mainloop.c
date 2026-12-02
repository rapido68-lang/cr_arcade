/* mainloop.c -- power-on and the main loop. */
#include "cr_demo.h"
#include "cr_frontend.h"
#include "cr_game.h"
#include "cr_ramdefs.h"
#include "cr_play.h"
#include "cr_showcase.h"
#include "cr_screen.h"
#include "frame.h"

#include <string.h>

/* ---------------------------------------------------------------- power on */

/* 0BC5: alternate two tiles up to the next multiple of 32. */
static uint16_t pattern(cr_machine *m, uint16_t at, uint8_t a, uint8_t b)
{
    do {
        cr_write(m, at++, a);
        cr_write(m, at++, b);
    } while (at & 0x1f);
    return at;
}

/* 0B66: the decorative screen shown while the machine starts. */
void cr_boot_screen(cr_machine *m)
{
    uint16_t at = 0x4000;

    cr_flip_screen(m, 0);
    memset(&RAM(m, 0x4ff0), 0, 0x10);
    at = pattern(m, at, 0xf9, 0x40);
    at = pattern(m, at, 0xf2, 0xf8);
    do {
        at = pattern(m, at, 0xf9, 0xf2);
        at = pattern(m, at, 0x40, 0xf8);
    } while (at != 0x4380);
    at = pattern(m, at, 0xf9, 0xf2);
    at = pattern(m, at, 0xfa, 0xf4);
    at = pattern(m, at, 0xf1, 0xf7);
    pattern(m, at, 0xf2, 0xf8);
    cr_write(m, 0x403d, 0xf4);
    cr_write(m, 0x43fd, 0xf4);
    cr_write(m, 0x401d, 0xfa);
    cr_write(m, 0x43dd, 0xf3);
    cr_fill_color(m, 0x0b);
}

/* 1BE7: number of lives from the switches. */
static void read_switches(cr_machine *m)
{
    uint8_t dsw = cr_read(m, IO_DSW1);

    RAM(m, R_LIVES_SETTING) = (uint8_t)(3 + ((dsw >> 2) & 3));
    /* the original goes on to a protection check that needs DSW1 bits 6-7,
     * which this board does not have */
}

void cr_boot(cr_machine *m)
{
    /* 0246: clear video RAM, work RAM and every output register */
    memset(m->vram, 0, sizeof m->vram);
    memset(m->cram, 0, sizeof m->cram);
    memset(&m->ram, 0, sizeof m->ram);
    memset(m->latch, 0, sizeof m->latch);
    memset(m->wsg, 0, sizeof m->wsg);
    memset(m->spr_xy, 0, sizeof m->spr_xy);

    cr_fill_color(m, 0x03);
    cr_fill_video(m, 0x40);
    m->latch[CR_LATCH_IRQ] = 1;
    RAM(m, R_DSW_COPY) = cr_read(m, IO_DSW1);
    read_switches(m);
    cr_draw_credit_labels(m);
    RAM(m, R_MODE) = 0x08;                      /* demonstration */
    cr_highscore_reset(m);
    cr_flip_screen(m, 0);
    cr_main_step(m);
}

/* --------------------------------------------------------------- main loop */

/* 395F: hold the pause while tune 3 is playing. */
static void hold_pause_for_music(cr_machine *m)
{
    if (RAM(m, R_PAUSE) < 4 && m->ram.v.music_req == 3)
        RAM(m, R_PAUSE) = 5;
}

/* 02E2: sprite animation that goes on while the game is frozen. */
static void pause_animation(cr_machine *m, uint8_t left)
{
    if (left == 0xff)
        RAM(m, 0x4fc4) = 0xcc;
    if ((left & 0x9f) == 0x9f)
        RAM(m, 0x4fc4) = (uint8_t)(RAM(m, 0x4fc4) + 4);
    else if ((left & 0x1f) == 0x1f)
        RAM(m, 0x4fc4) = (left & 0x20) ? 0x78 : 0xdc;
}

/* 23BC: blink "1UP" or "2UP" for the player whose turn it is. */
void cr_blink_player_label(cr_machine *m)
{
    uint8_t f = m->ram.v.frame_lo;
    uint8_t mode = RAM(m, R_MODE);

    if (f & 0x0f)
        return;
    if ((mode & 0x07) && !(f & 0x10)) {
        uint16_t at = (mode & 0x04) ? 0x43c5 : 0x43d8;
        for (int i = 0; i < 3; i++)
            cr_write(m, (uint16_t)(at + i), 0x40);
        return;
    }
    cr_write(m, 0x43c5, 0x50);
    cr_write(m, 0x43c6, 0x55);
    cr_write(m, 0x43c7, 0x02);
    cr_write(m, 0x43d8, 0x50);
    cr_write(m, 0x43d9, 0x55);
    cr_write(m, 0x43da, 0x01);
}

/* 23FC: "GAME OVER" under the board while paused on the last life. */
void cr_pause_message(cr_machine *m)
{
    uint8_t left = RAM(m, R_PAUSE);

    if (left == 0)
        return;
    if (left == 1) {
        for (int i = 0; i < 16; i++)
            cr_write(m, (uint16_t)(0x4010 + i), 0x40);
        return;
    }
    if (RAM(m, (RAM(m, R_MODE) & 0x04) ? R_P2_LIVES : R_P1_LIVES) < 2)
        cr_draw_game_over(m);
}

/* 0386-0392: common end of every step. */
static void end_of_step(cr_machine *m, int blink)
{
    if (blink)
        cr_blink_player_label(m);
    cr_pause_message(m);
    cr_draw_hiscore_label(m);
    RAM(m, R_VBLANK) = 0;                       /* now wait for the frame */
}

void cr_main_step(cr_machine *m)
{
    uint8_t left;

    hold_pause_for_music(m);
    left = RAM(m, R_PAUSE)--;
    if (left != 0) {                            /* frozen */
        pause_animation(m, left);
        cr_frame_tail(m);
        end_of_step(m, 1);
        return;
    }
    RAM(m, R_PAUSE)++;

    if (RAM(m, R_CREDITS) != 0 && !(RAM(m, R_MODE) & 3)) {
        cr_showcase_stop(m);            /* port: a coin ends its demo    */
        cr_credit_screen(m);
        end_of_step(m, 1);
        return;
    }

    RAM(m, R_CREDIT_SCREEN) = 0;
    if (RAM(m, R_MODE) & 0x80)
        cr_level_setup(m);
    if (RAM(m, R_MODE) & 0x40)
        cr_life_start(m);
    if (RAM(m, R_MODE) & 0x20)
        cr_level_next(m);

    if (!(RAM(m, R_MODE) & 3) && (RAM(m, R_MODE) & 0x08)) {
        if (RAM(m, R_ATTRACT) != 0) {
            cr_highscore_screen(m);
            end_of_step(m, 1);
            return;
        }
        if (!cr_demo_step(m)) {
            end_of_step(m, 0);
            return;
        }
    }

    if (RAM(m, R_MODE_TIMER)-- != 0) {          /* start delay */
        end_of_step(m, 0);
        return;
    }
    if (m->ram.v.music_req == 1) {              /* jingle still playing */
        RAM(m, R_MODE_TIMER) = 1;
        end_of_step(m, 0);
        return;
    }
    RAM(m, R_MODE_TIMER)++;
    cr_game_frame(m);
    end_of_step(m, 1);
}
