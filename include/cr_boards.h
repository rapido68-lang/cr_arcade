/* cr_boards.h -- extra boards. Not part of the original game: they are used
 * only when cr_machine.extra_boards is set, one board per level in turn:
 * the original one first, then the three new ones. */
#ifndef CR_BOARDS_H
#define CR_BOARDS_H

#include <stdint.h>
#include "cr_machine.h"

#define CR_BOARD_COUNT 4            /* including the original, number 0   */
#define CR_BOARD_W     28
#define CR_BOARD_H     32

/* A board as a map of the playfield, top row first, as seen on screen:
 * '#' wall, '.' corridor, 'x' part of the central structure. */
typedef struct {
    const char *name;
    uint16_t    paint;              /* painted units that complete it     */
    const char *map[CR_BOARD_H];
} cr_board;

/* Board `n`, 1 to CR_BOARD_COUNT - 1. */
const cr_board *cr_board_get(int n);

/* The board of the current level: 0 for the original. */
int cr_board_number(const cr_machine *m);

/* Turn what is on the screen into the board of the current level. Paint,
 * footprints marks and scenery are left alone. */
void cr_board_apply(cr_machine *m);

/* Video RAM address of a cell, column 0-27 from the left, row 0-31 down. */
static inline uint16_t cr_board_cell(int column, int row)
{
    return (uint16_t)(0x4040 + (CR_BOARD_W - 1 - column) * CR_BOARD_H + row);
}

#endif
