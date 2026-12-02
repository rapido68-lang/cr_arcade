/* cr_sound.h -- the original sound driver (ROM 31C0-3446), in C. */
#ifndef CR_SOUND_H
#define CR_SOUND_H

#include "cr_machine.h"

/* 320D: advance the driver by one video frame and update the sound registers. */
void cr_sound_frame(cr_machine *m);

/* Requests, exactly as the game code issues them. Their in-game meaning will be
 * named once the callers have been translated. */
void cr_music_start(cr_machine *m, int tune);   /* tune 1..3             */
void cr_sfx_a_start_81(cr_machine *m);          /* 31EE */
void cr_sfx_a_start_82(cr_machine *m);          /* 31D7: only if idle    */
void cr_sfx_a_start_85(cr_machine *m);          /* 31F4 */
void cr_sfx_b_start_81(cr_machine *m);          /* 31C9 */
void cr_sfx_b_start_82(cr_machine *m);          /* 31C0 */
void cr_sfx_b_stop(cr_machine *m);              /* 31D1 */
void cr_sfx_c_start(cr_machine *m);             /* 31E0: also stops A    */

#endif
