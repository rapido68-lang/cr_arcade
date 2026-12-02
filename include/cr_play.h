/* cr_play.h -- level and life start, the player, painting and the game frame.
 *
 * Moving objects are described by four parallel records. With `o` the address
 * of an object's coordinates (4FE2-4FEC, x then y):
 *     o - $30   corridor limits at special places (4FB2...)
 *     o - $20   sprite shape and colour           (4FC2...)
 *     o - $10   direction bits: low nibble moving, high nibble open
 *     o         coordinates
 * Direction bits: 0 = y+, 1 = x+, 2 = x-, 3 = y-.
 */
#ifndef CR_PLAY_H
#define CR_PLAY_H

#include "cr_machine.h"

/* life.c */
void cr_life_start(cr_machine *m);          /* 047F: mode bit 6          */
void cr_level_next(cr_machine *m);          /* 0424: mode bit 5          */
void cr_dissolve(cr_machine *m);            /* 12C6: takes several frames */

/* player.c */
void cr_find_open_directions(cr_machine *m);    /* 0A4F */
void cr_choose_directions(cr_machine *m);       /* 243F */
void cr_apply_corridor_limits(cr_machine *m);   /* 1327 */
void cr_move_objects(cr_machine *m);            /* 2640 */
void cr_steer_player(cr_machine *m);            /* 2AE4 */
void cr_board_bridge_roller(cr_machine *m);     /* 0A1D */
void cr_ride_bridge_roller(cr_machine *m);      /* 0981 */
void cr_bridge_timer(cr_machine *m);            /* 3AF1 */
void cr_draw_under_bridges(cr_machine *m);      /* 14AA */
void cr_animate_rollers(cr_machine *m);         /* 2C97 */
void cr_face_objects(cr_machine *m);            /* 2CED */

/* enemy.c */
void cr_enemy_wander(cr_machine *m);            /* 088F */
void cr_demo_steering(cr_machine *m);           /* 08B7 */
void cr_pursuer_limits(cr_machine *m);          /* 08E1 */
void cr_enemy_chase(cr_machine *m);             /* 181B */
void cr_enemy_charge(cr_machine *m);            /* 0800 */
void cr_enemy_tunnels(cr_machine *m);           /* 1AE0 */
void cr_enemy_dodge(cr_machine *m);             /* 0DAA */
void cr_enemy_side_step(cr_machine *m);         /* 1C5B */
void cr_set_speeds(cr_machine *m);              /* 1CB6 */
void cr_enemy_revive(cr_machine *m);            /* 3986 */
void cr_enemy_release(cr_machine *m);           /* 1BB0 */

/* collision.c */
void cr_squash_enemies(cr_machine *m);          /* 2D55: waits when hit  */
void cr_check_caught(cr_machine *m);            /* 3806 */
void cr_update_hiscore(cr_machine *m);          /* 2A93 */

/* pursuer.c */
void cr_pursuer_appear(cr_machine *m);          /* 10CC */
void cr_pursuer_timeout(cr_machine *m);         /* 1075 */
void cr_pursuer_catch(cr_machine *m);           /* 116A: waits when hit  */
void cr_pursuer_footprints(cr_machine *m);      /* 200A */
void cr_pursuer_leave(cr_machine *m);           /* 19C0 */

/* decor.c */
void cr_animate_scenery(cr_machine *m);         /* 11F6 */

/* paint.c */
void cr_select_paint_color(cr_machine *m);      /* 1D52 */
void cr_paint(cr_machine *m);                   /* 15C6 */
void cr_check_level_done(cr_machine *m);        /* 127D */
void cr_award_extra_life(cr_machine *m);        /* 236C */
void cr_add_score(cr_machine *m, uint16_t amount, uint16_t last_byte);  /* 3A29 */
uint16_t cr_double_bonus(cr_machine *m, uint16_t value);        /* 3A39 */

/* bonus.c: the four holes that open now and then */
void cr_bonus_open(cr_machine *m);              /* 3B4A */
void cr_bonus_enter(cr_machine *m);             /* 3C17 */
void cr_bonus_erase(cr_machine *m);             /* 3BE5 */
void cr_bonus_redraw(cr_machine *m);            /* 3C61 */
void cr_bonus_close(cr_machine *m);             /* 3BD7 */

#endif
