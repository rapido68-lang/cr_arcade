/* cr_frontend.h -- screens outside the game proper, and level set-up. */
#ifndef CR_FRONTEND_H
#define CR_FRONTEND_H

#include "cr_machine.h"

/* level.c */
void cr_clear_screen(cr_machine *m);            /* 0D50 */
void cr_draw_level_icons(cr_machine *m);        /* 2238 */
void cr_draw_roller_bays(cr_machine *m);        /* 1000 */
void cr_draw_lives(cr_machine *m);              /* 21AC */
void cr_reset_objects(cr_machine *m);           /* 2C5A */
void cr_level_setup(cr_machine *m);             /* 039F */

/* mainloop.c */
void cr_blink_player_label(cr_machine *m);      /* 23BC */
void cr_pause_message(cr_machine *m);           /* 23FC */

/* frontend.c */
void cr_color_line(cr_machine *m, uint16_t at,  /* 069F */
                   int n, uint8_t value);
void cr_draw_game_over_banner(cr_machine *m);   /* 0CDF */
void cr_clear_message_lines(cr_machine *m);     /* 0D02 */
void cr_credit_screen(cr_machine *m);           /* 0C54 */
void cr_highscore_screen(cr_machine *m);        /* 3C80 */
void cr_highscore_reset(cr_machine *m);         /* 1DA8 */
void cr_highscore_draw_table(cr_machine *m);    /* 3CC7 */
void cr_highscore_insert(cr_machine *m,         /* 1DF1 */
                         uint8_t *rank_p1, uint8_t *rank_p2);
void cr_initials_entry(cr_machine *m);          /* 1DC4 */

#endif
