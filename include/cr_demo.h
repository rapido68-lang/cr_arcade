/* cr_demo.h -- the demonstration (ROM 0575). */
#ifndef CR_DEMO_H
#define CR_DEMO_H

#include "cr_machine.h"

/* One step. Returns non-zero when the main loop has to go on to the game frame
 * part (the original returns with the sign flag set). */
int cr_demo_step(cr_machine *m);

/* Port only, to look at the attract without waiting: restart the machine in the
 * demonstration, from its beginning or, with `play`, at the game it plays by
 * itself. In the extra mode `script` chooses what that shows (0: at random).
 * The high score table is cleared, as on power on. */
void cr_attract_start(cr_machine *m, int play, int script);

#endif
