/* demo.c -- the demonstration shown between games: the title cards fade, a
 * scripted roller paints and rides across a bridge, the characters appear one
 * by one, and then the game plays itself for a while. */
#include "cr_demo.h"

#include "cr_frontend.h"
#include "cr_game.h"
#include "cr_play.h"
#include "cr_power.h"
#include "cr_screen.h"
#include "cr_showcase.h"
#include "cr_system.h"
#include "objects.h"

#include <string.h>

#define R_SCENE      0x4fc0     /* which part of the demonstration        */
#define R_SCENE_FLAG 0x4fc1     /* progress inside the third scene        */
#define R_CARDS      0x4ca2

/* 05C5: first the banners disappear one after the other. */
static void drop_banners(cr_machine *m)
{
    if (RAM(m, R_CARDS) >= 0x0a || (m->ram.v.frame_lo & 0x1f) != 0x10)
        return;
    switch (RAM(m, R_CARDS)++) {
    case 4:  cr_draw_game_over_banner(m); break;
    case 6:  cr_clear_message_lines(m);   break;
    default: break;
    }
}

/* 05E1 */
static void setup_scene1(cr_machine *m)
{
    RAM(m, 0x4fc4) = 0xfa;
    RAM(m, 0x4fc5) = 0x01;
    RAM(m, OBJ_PLAYER) = 0xff;
    RAM(m, OBJ_PLAYER + 1) = 0xcc;
    RAM(m, 0x4fce) = 0x81;
    RAM(m, R_SCENE) = 0x01;
    RAM(m, R_PAINT_COLOR) = 0x06;
    RAM(m, R_LEVEL) = 0;
}

/* 0605: the roller crosses the screen writing, one tile per column, from a
 * table of x positions. Returns the sign flag the original leaves. */
static int scene1(cr_machine *m)
{
    uint8_t x;

    RAM(m, 0x4fd4) = 0x44;
    cr_move_objects(m);
    cr_steer_player(m);
    x = RAM(m, OBJ_PLAYER);
    if (x < 0x02) {
        RAM(m, R_SCENE) = 0x03;
        return 1;
    }
    if (x & 0x06)
        return 0;
    for (int i = 0; i < 11; i++) {
        const uint8_t *e = &m->rom[0x0647 + i * 2];
        if (e[0] == (x & 0xfe)) {
            uint16_t at = (uint16_t)(0x4000 + obj_cell(m, OBJ_PLAYER) - 1);
            cr_write(m, at, e[1]);
            cr_write(m, (uint16_t)(at + 0x400), 0x01);
            return 0;
        }
    }
    return (((x & 0xfe) - m->rom[0x0647 + 20]) & 0x80) != 0;
}

/* 065D: build the stretch of corridor with a bridge. */
static int scene3(cr_machine *m)
{
    uint8_t under;
    int negative;

    cr_color_line(m, 0x4053, 0x1c, 0xf8);
    cr_color_line(m, 0x4054, 0x1c, 0xff);
    cr_color_line(m, 0x4055, 0x1c, 0xff);
    cr_color_line(m, 0x4056, 0x1c, 0xf7);
    cr_color_line(m, 0x4173, 0x0a, 0x5b);
    cr_color_line(m, 0x4176, 0x0a, 0xee);
    cr_write(m, 0x4054, 0xd2);
    cr_write(m, 0x4055, 0xfc);
    cr_write(m, 0x43b4, 0xfe);
    cr_write(m, 0x43b5, 0xfd);
    RAM(m, R_SCENE) = 0x07;

    /* the flags come from placing the second half of the parked roller */
    under = cr_read(m, 0x4295);
    if (under >= 0xcc && under <= 0xcf)
        negative = (uint8_t)(cr_read(m, 0x4e05) + 1) < 4;
    else
        negative = ((under - 0xcf) & 0x80) != 0;
    cr_place_bay_a(m);
    return negative;
}

/* 390A */
static void setup_scene7(cr_machine *m)
{
    RAM(m, OBJ_PLAYER) = 0x10;
    RAM(m, OBJ_PLAYER + 1) = 0x60;
    for (int i = 0; i < 8; i++)
        RAM(m, 0x4fc4 + i) = m->rom[0x3933 + i];
    RAM(m, 0x4fd4) = 0x22;
    RAM(m, R_SCENE_FLAG) = 0x01;
    RAM(m, 0x4fce) = 0x0f;
    RAM(m, 0x4e0e) = 0x05;
    RAM(m, 0x4e0f) = 0x00;
}

/* 3A94: sabotage the game if a line of text has been altered. */
static void check_signature(cr_machine *m)
{
    uint8_t sum = 0;

    if (RAM(m, R_PROGRESS) < 0x20)
        return;
    for (int i = 0; i < 5; i++)
        sum = (uint8_t)(sum + cr_read(m, (uint16_t)(0x42bc + i * 0x20)));
    if (sum != 0x61) {
        RAM(m, R_LIVES_SETTING) = 1;
        RAM(m, R_MODE) = 1;
    }
}

static void two_enemies_enter(cr_machine *m)    /* 3859 */
{
    RAM(m, OBJ_ENEMY1) = 0x10;
    RAM(m, OBJ_ENEMY1 + 1) = 0x60;
    RAM(m, OBJ_ENEMY2) = 0x01;
    RAM(m, OBJ_ENEMY2 + 1) = 0x60;
    RAM(m, 0x4c92) = 0x80;
    RAM(m, 0x4c94) = 0x80;
}

/* 3809: the cast acts out a ride over the bridge, cued by the positions. */
static void scene7(cr_machine *m)
{
    uint8_t flags, x;

    if (RAM(m, 0x4fc8) & 0x08)                  /* 393B: flattened ones  */
        RAM(m, 0x4c92) = 0;                     /* stop moving           */
    if (RAM(m, 0x4fca) & 0x08)
        RAM(m, 0x4c94) = 0;

    flags = RAM(m, R_SCENE_FLAG);
    if (flags == 0) {
        setup_scene7(m);
        return;
    }
    x = RAM(m, OBJ_PLAYER);
    if (flags & 0x10) {
        if (flags & 0x20) {
            if (x < 0x02)
                RAM(m, R_SCENE) = 0x0f;
        } else if (x == 0xc0) {                 /* 3885: back, with two  */
            RAM(m, 0x4fd8) = 0x44;
            RAM(m, 0x4fda) = 0x44;
            RAM(m, 0x4fc8) = 0xe0;
            RAM(m, 0x4fc9) = 0x07;
            RAM(m, 0x4fca) = 0xe0;
            RAM(m, 0x4fcb) = 0x05;
            cr_write(m, 0x4232, 0x40);
            cr_write(m, 0x4252, 0x40);
            cr_color_line(m, 0x41f7, 7, 0x40);
            two_enemies_enter(m);
        } else if (x == 0x58) {                 /* 38DC */
            RAM(m, 0x4fd4) = 0x22;
            RAM(m, R_SCENE_FLAG) |= 0x20;
            check_signature(m);
        }
    } else if (flags & 0x40) {
        if (x == 0)
            RAM(m, R_SCENE_FLAG) |= 0x10;
    } else if (x == 0x50) {                     /* 3851 */
        RAM(m, 0x4fd8) = 0x22;
        RAM(m, 0x4fda) = 0x22;
        two_enemies_enter(m);
    } else if (x == 0x18) {                     /* 38B2: the pursuer     */
        RAM(m, 0x4fcc) = 0xc0;
        RAM(m, 0x4fcd) = 0x07;
        RAM(m, OBJ_PURSUER) = 0x00;
        RAM(m, OBJ_PURSUER + 1) = 0x60;
        RAM(m, 0x4fdc) = 0x44;
        RAM(m, 0x4c96) = 0x0d;
        RAM(m, R_LEVEL) = 0;
        RAM(m, R_PURSUER) = 0x01;
        RAM(m, R_PURSUER_WAIT) = 0xff;
        RAM(m, R_PURSUER_LEAVE) = 0xff;
    } else if (x == 0xc0) {                     /* 3871 */
        RAM(m, 0x4fd4) = 0x44;
        RAM(m, R_SCENE_FLAG) |= 0x40;
    }

    /* 38E8: the parts of a game frame the scene needs */
    cr_squash_enemies(m);
    cr_paint(m);
    cr_move_objects(m);
    cr_board_bridge_roller(m);
    cr_ride_bridge_roller(m);
    cr_pursuer_catch(m);
    cr_pursuer_footprints(m);
    cr_apply_corridor_limits(m);
    cr_steer_player(m);
    cr_animate_rollers(m);
    cr_face_objects(m);
}

/* port only */
void cr_attract_start(cr_machine *m, int play, int script)
{
    cr_power_new_game(m);
    cr_showcase_stop(m);
    cr_boot(m);
    if (play) {
        RAM(m, R_SCENE) = 0x1f;
        m->show.forced = (uint8_t)script;
    }
}

/* 0575. The caller branches on the sign flag left by the routine. */
int cr_demo_step(cr_machine *m)
{
    uint8_t scene;

    drop_banners(m);
    RAM(m, R_MODE_TIMER) = 0xc0;
    scene = RAM(m, R_SCENE);

    switch (scene) {
    case 0x00:
        cr_clear_screen(m);
        setup_scene1(m);
        return 0;
    case 0x01:
        return scene1(m);
    case 0x03:
        return scene3(m);
    case 0x07:
        scene7(m);
        return 0;
    case 0x0f: {                                /* 3951: a short pause   */
        uint8_t t = RAM(m, R_SCENE_FLAG)++;
        if (t < 0x80)
            return 1;
        RAM(m, R_SCENE) = 0x1f;
        return 0;
    }
    case 0x1f:                                  /* start playing itself  */
        RAM(m, R_MODE) = 0x80;
        RAM(m, R_SCENE) = 0;
        RAM(m, R_CARDS) = 0;
        RAM(m, R_SCENE_FLAG) = 0;
        return 1;                               /* (protection poll)     */
    default:
        return ((scene - 0x1f) & 0x80) != 0;
    }
}
