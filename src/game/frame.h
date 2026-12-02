/* frame.h -- internal to the main loop. */
#ifndef CR_FRAME_H
#define CR_FRAME_H

#include "cr_machine.h"

void cr_game_frame(cr_machine *m);              /* 030B-0383 */
void cr_frame_tail(cr_machine *m);              /* 037D-0383 */

#endif
