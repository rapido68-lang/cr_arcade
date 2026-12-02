/* power_walk.h -- looking around the board, shared by the powerups (powers.c)
 * and the demonstration scripts (showcase.c). */
#ifndef CR_POWER_WALK_H
#define CR_POWER_WALK_H

#include "cr_machine.h"

/* The corridor limit after standing on (x, y) with limit `held` (ROM 1327). */
uint8_t cr_power_limit_at(const cr_machine *m, int x, int y, uint8_t held);
/* The ways out of grid point (x, y), as the game finds them for the player. */
uint8_t cr_power_open_at(const cr_machine *m, int x, int y, uint8_t held);
/* May something appear at (x, y)? On floor (painted if `paint` is set), not on
 * a bridge and at least `apart` from the player. */
int cr_power_good_spot(const cr_machine *m, int x, int y, int paint, int apart);

#endif
