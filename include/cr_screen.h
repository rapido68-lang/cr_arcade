/* cr_screen.h -- tile map and text routines, translated from the ROM.
 *
 * "block" arguments are the ROM address of an inline data block
 * [length, destination lo, destination hi, bytes...], which in the original
 * follows the CALL instruction.
 */
#ifndef CR_SCREEN_ROUTINES_H
#define CR_SCREEN_ROUTINES_H

#include "cr_machine.h"

void cr_draw_column(cr_machine *m, uint16_t block);     /* 2880 */
void cr_copy_block(cr_machine *m, uint16_t block);      /* 2DE9 */
/* Fill `runs` rows of tiles: each run writes 32-skip bytes, then skips `skip`. */
uint16_t cr_fill_sequence(cr_machine *m, uint16_t dst, uint16_t skip,
                          uint8_t first, uint8_t runs); /* 2895 */
uint16_t cr_fill_constant(cr_machine *m, uint16_t dst, uint16_t skip,
                          uint8_t value, uint8_t runs); /* 28A7 */
void cr_fill_video(cr_machine *m, uint8_t tile);        /* 2E65 */
void cr_fill_color(cr_machine *m, uint8_t color);       /* 2E5B */
void cr_flip_screen(cr_machine *m, int on);             /* 2DD7 / 2DDA */

void cr_draw_credit_labels(cr_machine *m);              /* 2E2A */
void cr_draw_hiscore_label(cr_machine *m);              /* 2E4C */
void cr_draw_game_over(cr_machine *m);                  /* 241B */
void cr_recolor_playfield(cr_machine *m);               /* 2F42 */

void cr_draw_board_base(cr_machine *m);                 /* 2E6F */
void cr_place_bay_a(cr_machine *m);                     /* 2EDA */
void cr_place_bay_b(cr_machine *m);                     /* 2EE2 */
void cr_place_bay_c(cr_machine *m);                     /* 2EF2 */
void cr_place_bay_d(cr_machine *m);                     /* 2EFA */
void cr_count_painted_cell(cr_machine *m);              /* 2AC3 with HL=4E05 */
void cr_add_paint(cr_machine *m, uint8_t cells);        /* the same, C=cells */

#endif
