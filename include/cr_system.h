/* cr_system.h -- frame counter and what is left of the protection logic. */
#ifndef CR_SYSTEM_H
#define CR_SYSTEM_H

#include "cr_machine.h"

void cr_frame_counter_tick(cr_machine *m);      /* 1050 */
void cr_protection_tick(cr_machine *m);         /* 1800 */
void cr_sound_protection_hook(cr_machine *m);   /* 31FA */

/* Let one video interrupt happen in the middle of a main loop step. */
void cr_wait_frame(cr_machine *m);
void cr_wait_ticks(cr_machine *m, uint8_t frames);

#endif
