/* objects.h -- helpers shared by the routines that handle moving objects.
 * See include/cr_play.h for how an object is laid out in memory. */
#ifndef CR_OBJECTS_H
#define CR_OBJECTS_H

#include <stdint.h>
#include "cr_machine.h"
#include "cr_ramdefs.h"

#define OBJ_PLAYER   0x4fe4
#define OBJ_BRIDGE   0x4fe6     /* the bridge roller being ridden         */
#define OBJ_ENEMY1   0x4fe8
#define OBJ_ENEMY2   0x4fea
#define OBJ_PURSUER  0x4fec     /* appears late in a board                */
#define OBJ_END      0x4fee

/* offsets from an object's coordinates to its other records */
#define OBJ_LIMIT    (-0x30)
#define OBJ_SHAPE    (-0x20)
#define OBJ_DIR      (-0x10)

#define R_PURSUER       0x4e07  /* bits 0 and 7 differ while it hunts     */
#define R_PURSUER_WAIT  0x4e08
#define R_PURSUER_LEAVE 0x4e10
#define R_RIDING        0x4e11
#define R_PRINTS_LEFT   0x4e12  /* footprints still to be painted over    */
#define R_PAINT_COLOR   0x4e19
#define R_SQUASHES      0x4e1b

/* 2D48: the order in which loops visit the player and the enemies. */
static inline uint16_t obj_next(uint16_t o)
{
    o += 2;
    return o == OBJ_BRIDGE ? (uint16_t)(o + 2) : o;
}

/* 1ABE: on the 8 pixel grid? */
static inline int obj_aligned(const cr_machine *m, uint16_t o)
{
    return ((RAM(m, o) | RAM(m, o + 1)) & 0x07) == 0;
}

/* 2C7F: video RAM offset of the cell under an aligned object. */
static inline uint16_t obj_cell(const cr_machine *m, uint16_t o)
{
    uint8_t high = (uint8_t)(RAM(m, o) - 0x10);
    uint8_t low = (uint8_t)~(RAM(m, o + 1) - 0x10);

    high = (uint8_t)(((high >> 3) | (high << 5)) & 0x1f);
    return (uint16_t)(((high << 8) | low) >> 3);
}

/* 18FE: the open directions (high nibble) form a plain straight corridor, so
 * there is nothing to decide. */
static inline int obj_straight(uint8_t dir)
{
    uint8_t open = dir >> 4;
    return open == 0x06 || open == 0x09;
}

/* The original tests the parity of (v & $81): both end bits equal. While this
 * holds for R_PURSUER the pursuer is not on the board. */
static inline int ends_match(uint8_t v)
{
    return ((v >> 7) & 1) == (v & 1);
}

static inline int is_footprint(uint8_t tile)    /* 2175 */
{
    return tile >= 0xa7 && tile < 0xbe;
}

/* distance as the original computes it: |a - b| of the signed difference */
static inline uint8_t signed_distance(uint8_t a, uint8_t b)
{
    uint8_t d = (uint8_t)(a - b);
    return (d & 0x80) ? (uint8_t)-d : d;
}

/* |a - b| of the unsigned values */
static inline uint8_t distance(uint8_t a, uint8_t b)
{
    return (uint8_t)(a >= b ? a - b : b - a);
}

#endif
