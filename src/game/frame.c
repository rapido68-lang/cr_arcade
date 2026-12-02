/* frame.c -- one frame of play: the call list at 030B-037A and its tail. */
#include "frame.h"

#include "cr_play.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_showcase.h"

/* 037D-0383: also runs while the game is paused. */
void cr_frame_tail(cr_machine *m)
{
    cr_animate_rollers(m);
    cr_face_objects(m);
    cr_animate_scenery(m);
}

/* 030B-0383. The order matters: later steering overrides earlier steering. */
void cr_game_frame(cr_machine *m)
{
    cr_select_paint_color(m);
    if (!(cr_read(m, IO_DSW1) & 0x20)) {        /* "teleport holes" on */
        cr_bonus_open(m);
        cr_bonus_enter(m);
    }
    cr_squash_enemies(m);
    cr_find_open_directions(m);
    cr_pursuer_limits(m);
    cr_enemy_wander(m);
    cr_demo_steering(m);
    cr_enemy_chase(m);
    cr_enemy_charge(m);
    if (RAM(m, R_LEVEL) >= 1)
        cr_enemy_tunnels(m);
    cr_enemy_dodge(m);
    cr_enemy_side_step(m);
    cr_power_steer(m);                          /* port: extra mode  */
    cr_showcase_frame(m);                       /* port: its demo    */
    cr_choose_directions(m);
    cr_paint(m);
    cr_enemy_revive(m);
    cr_power_frame(m);                          /* port: extra mode  */
    cr_move_objects(m);
    cr_enemy_release(m);
    cr_apply_corridor_limits(m);
    cr_draw_under_bridges(m);
    cr_board_bridge_roller(m);
    cr_ride_bridge_roller(m);
    cr_bridge_timer(m);
    cr_update_hiscore(m);
    cr_check_caught(m);
    cr_check_level_done(m);
    cr_pursuer_appear(m);
    cr_pursuer_timeout(m);
    cr_pursuer_catch(m);
    cr_pursuer_footprints(m);
    cr_award_extra_life(m);
    cr_set_speeds(m);
    cr_pursuer_leave(m);
    cr_steer_player(m);
    cr_frame_tail(m);
}
