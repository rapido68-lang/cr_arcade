/* cr_game.h -- program flow: power-on, video interrupt and main loop.
 *
 * The original is a main loop that does one step of work and then waits for the
 * video interrupt. A front-end reproduces it like this:
 *
 *     cr_boot_screen(m);   show it for CR_BOOT_FRAMES frames
 *     cr_boot(m);          includes the first main loop step
 *     for each frame:      cr_interrupt(m); cr_main_step(m);
 */
#ifndef CR_GAME_H
#define CR_GAME_H

#include "cr_machine.h"

/* The delay at 0233 keeps the power-on screen up for about this long. */
#define CR_BOOT_FRAMES 160

void cr_boot_screen(cr_machine *m);             /* 0227-0232 */

void cr_boot(cr_machine *m);                    /* 0246-027A + one step */
void cr_main_step(cr_machine *m);               /* 027B-038F */

void cr_interrupt(cr_machine *m);               /* 0038 */

#endif
