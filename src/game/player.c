/* player.c -- moving the objects, the bridge rollers and their sprites.
 * Several routines work on the player and the enemies alike. */
#include "cr_play.h"
#include "cr_ramdefs.h"
#include "cr_screen.h"
#include "cr_sound.h"
#include "objects.h"

/* ------------------------------------------------------- open directions   */

static int color_walkable(uint8_t color)
{
    uint8_t c = color & 0x1f;
    return c == 2 || c == 3 || c == 4 || c == 6;
}

static int tile_walkable(uint8_t t)
{
    return t >= 0xfc || t == 0xd2 || (t >= 0xcc && t <= 0xcf)
        || (t >= 0xa7 && t <= 0xc1);
}

/* 0A94-0AF3: each direction looks at two cells next to the object. */
typedef struct {
    int8_t  first, second;      /* cell offsets from the object's cell   */
    uint8_t edge_a, edge_b;     /* tiles that open it when both match    */
} probe;

static const probe probes[4] = {
    {-0x02, 0x1e, 0xd1, 0xea},
    { 0x40, 0x3f, 0xe1, 0xe5},
    {-0x20, -0x21, 0xe5, 0xe1},
    { 0x01, 0x21, 0xea, 0xd1},
};

static int direction_open(const cr_machine *m, uint16_t at, const probe *p)
{
    uint16_t a = (uint16_t)(at + p->first), b = (uint16_t)(at + p->second);
    uint8_t d, e;

    if (!color_walkable(cr_read(m, (uint16_t)(b + 0x400)))
        || !color_walkable(cr_read(m, (uint16_t)(a + 0x400))))
        return 0;
    d = cr_read(m, a);
    e = cr_read(m, b);
    if (tile_walkable(d)) {                     /* 22B5 */
        d = e;
        if (tile_walkable(d))
            return 1;
    }
    if ((d == p->edge_a && e == p->edge_a) || (d == p->edge_b && e == p->edge_b))
        return 1;
    return d >= 0xd8 && d < 0xe0 && e >= 0xd8 && e < 0xe0;     /* 0B14 */
}

/* 0B40: places where the board itself forces or adds directions. */
static uint8_t position_directions(const cr_machine *m, uint16_t o)
{
    uint8_t x = RAM(m, o), y = RAM(m, o + 1), extra = 0;

    if (x == 0x88) {
        if (y == 0x10) extra |= 0x08;
        if (y == 0x00) extra |= 0x01;
    }
    if (x < 0x21 || x >= 0xf0)                  /* in the side tunnels */
        extra = 0x06;
    return extra;
}

void cr_find_open_directions(cr_machine *m)
{
    for (uint16_t o = OBJ_PLAYER; o < OBJ_END; o = obj_next(o)) {
        uint16_t at;
        uint8_t open = 0;

        if (!obj_aligned(m, o))
            continue;
        at = (uint16_t)(0x4000 + obj_cell(m, o));
        for (int i = 0; i < 4; i++)
            if (direction_open(m, at, &probes[i]))
                open |= (uint8_t)(1 << i);
        open |= position_directions(m, o);
        RAM(m, o - 0x10) = (uint8_t)((open << 4) | (RAM(m, o - 0x10) & 0x0f));
    }
}

/* 243F: at grid points, keep moving only in open directions and take the
 * wanted one (the byte after the direction byte) if it is open. */
void cr_choose_directions(cr_machine *m)
{
    for (uint16_t o = OBJ_PLAYER; o < OBJ_END; o = obj_next(o)) {
        uint16_t state = o - 0x10;
        uint8_t open, limit, wanted;

        if (!obj_aligned(m, o))
            continue;
        open = cr_swap_nibbles(RAM(m, state));
        limit = RAM(m, o - 0x30);               /* 13CB */
        if (limit)
            open &= limit;
        open &= 0x0f;
        if ((open & RAM(m, state)) == 0)
            RAM(m, state) = 0;
        wanted = RAM(m, state + 1) & open;
        if (wanted)
            RAM(m, state) = wanted;
    }
}

/* 1327: a table of places where some directions are forbidden. */
void cr_apply_corridor_limits(cr_machine *m)
{
    for (uint16_t o = OBJ_PLAYER; o < OBJ_END; o = obj_next(o)) {
        uint8_t x = RAM(m, o) & 0xfe, y = RAM(m, o + 1) & 0xfe;

        for (int i = 0; i < 20; i++) {          /* 1349 */
            const uint8_t *e = &m->rom[0x135f + i * 3];
            if (e[0] == x && e[1] == y) {
                RAM(m, o - 0x30) = e[2];
                break;
            }
        }
    }
}

/* ---------------------------------------------------------------- movement */

/* 2C3F: one pixel in the current direction. */
static void step_object(cr_machine *m, uint16_t o)
{
    uint8_t dir = RAM(m, o - 0x10);

    if (dir & 0x01) RAM(m, o + 1)++;
    if (dir & 0x02) RAM(m, o)++;
    if (dir & 0x04) RAM(m, o)--;
    if (dir & 0x08) RAM(m, o + 1)--;
}

/* 2692: 16 frame bit patterns that give fractional speeds. */
static int extra_step_due(cr_machine *m, uint16_t speed, uint16_t counter)
{
    uint16_t pattern = cr_rom_word(m, (uint16_t)(0x26b4 + (RAM(m, speed) & 0x0f) * 2));
    uint8_t phase = (uint8_t)(RAM(m, counter) + 1);

    if (phase >= 0x10)
        phase = 0;
    RAM(m, counter) = phase;
    return (pattern >> phase) & 1;
}

/* 2679: speed bit 7 gives one step every frame; the pattern adds another. */
static void move_object(cr_machine *m, uint16_t speed, uint16_t o, uint16_t counter)
{
    if (RAM(m, speed) & 0x80) {
        step_object(m, o);
        if (obj_aligned(m, o))
            return;
    }
    if (extra_step_due(m, speed, counter))
        step_object(m, o);
}

void cr_move_objects(cr_machine *m)
{
    if (RAM(m, 0x4e11) == 0)                    /* not riding a bridge */
        move_object(m, 0x4fce, OBJ_PLAYER, 0x4ca8);
    move_object(m, 0x4c92, 0x4fe8, 0x4ca9);
    move_object(m, 0x4c94, 0x4fea, 0x4caa);
    if (ends_match(RAM(m, 0x4e07)))
        return;
    move_object(m, 0x4c96, 0x4fec, 0x4cab);
}

/* ------------------------------------------------------------ player input */

/* 2AE4: face the way the player moves; while the stick points across the
 * movement, wobble the roller. */
void cr_steer_player(cr_machine *m)
{
    uint8_t moving = RAM(m, 0x4fd4);
    uint8_t face = RAM(m, 0x4fc4);
    uint8_t phase, axis;

    if (!(moving & 0x0f))
        return;
    if (moving & 0x01)      face = (uint8_t)((face | 0x08) & ~0x01);
    else if (moving & 0x02) face = (uint8_t)((face & ~0x08) | 0x02);
    else if (moving & 0x04) face &= (uint8_t)~0x0a;
    else if (moving & 0x08) face |= 0x09;
    RAM(m, 0x4fc4) = face;

    phase = ++RAM(m, 0x4c8f);

    /* axis: 0x01 when going vertically, 0x02 horizontally */
    if (moving & 0x09)                      axis = 0x02;
    else if (moving & 0x06)                 axis = 0x01;
    else if (RAM(m, R_DIR_BIT) & 0x09)      axis = 0x02;
    else                                    axis = 0x01;

    if (axis == 0x01) {
        switch (phase) {
        case 0x04: case 0x14: face = (uint8_t)((face | 0x04) & ~0x01); break;
        case 0x08: case 0x10: face |= 0x05; break;
        case 0x0c:            face = (uint8_t)((face & ~0x04) | 0x01); break;
        case 0x18:            face &= (uint8_t)~0x05;
                              RAM(m, 0x4c8f) = 0; break;
        default: return;
        }
    } else {
        switch (phase) {
        case 0x04: case 0x14: face = (uint8_t)((face | 0x04) & ~0x02); break;
        case 0x08: case 0x10: face |= 0x06; break;
        case 0x0c:            face = (uint8_t)((face & ~0x04) | 0x02); break;
        case 0x18:            face &= (uint8_t)~0x06;
                              RAM(m, 0x4c8f) = 0; break;
        default: return;
        }
    }
    RAM(m, 0x4fc4) = face;
}

/* ---------------------------------------------------------- bridge rollers */

typedef struct {
    uint8_t  x, y;              /* where the object has to be            */
    uint8_t  mask;              /* low nibble: direction that boards it  */
    uint8_t  shape;
    uint8_t  roller_x, roller_y;
    uint16_t cell;
} bay;

/* 0923-0964: the four places where a bridge roller parks. */
static const bay *bay_at(const cr_machine *m, uint16_t o)
{
    static const bay bays[4] = {
        {0x88, 0x80, 0x11, 0xbd, 0x88, 0x80, 0x41f0},
        {0x88, 0xd0, 0x18, 0xbc, 0x88, 0xd0, 0x41e7},
        {0x60, 0x60, 0x12, 0xba, 0x60, 0x60, 0x4174},
        {0xb0, 0x60, 0x14, 0xb8, 0xb0, 0x60, 0x4294},
    };

    for (int i = 0; i < 4; i++)
        if (RAM(m, o) == bays[i].x && RAM(m, o + 1) == bays[i].y)
            return &bays[i];
    return 0;
}

/* 0A1D: pushing into a parked roller starts riding it. */
void cr_board_bridge_roller(cr_machine *m)
{
    const bay *b = bay_at(m, OBJ_PLAYER);
    uint8_t t;

    if (!b)
        return;
    t = cr_read(m, b->cell);
    if (t < 0xd8 || t >= 0xe0)
        return;
    if (!(RAM(m, 0x4fd4) & 0x0f & b->mask))
        return;

    RAM(m, 0x4fd6) = b->mask;
    RAM(m, 0x4e11) = b->shape;
    RAM(m, 0x4fc6) = b->shape;
    RAM(m, 0x4fc7) = 0x03;
    cr_sfx_b_start_81(m);
    RAM(m, OBJ_BRIDGE) = b->roller_x;
    RAM(m, OBJ_BRIDGE + 1) = b->roller_y;
    /* the parked roller disappears from the tile map */
    cr_write(m, b->cell, 0xff);
    cr_write(m, (uint16_t)(b->cell + ((b->mask & 0x06) ? 0x01 : 0x20)), 0xff);
}

/* 09FF: alternate two sprite frames. */
static void animate_bridge_roller(cr_machine *m)
{
    uint8_t bit = (RAM(m, 0x4fc6) & 0x04) ? 0x02 : 0x01;

    if (m->ram.v.frame_lo & 0x04)
        RAM(m, 0x4fc6) &= (uint8_t)~bit;
    else
        RAM(m, 0x4fc6) |= bit;
}

/* 0981 */
void cr_ride_bridge_roller(cr_machine *m)
{
    const bay *b;

    if (RAM(m, 0x4e11) == 0)
        return;
    step_object(m, OBJ_BRIDGE);
    if (!obj_aligned(m, OBJ_BRIDGE) && (m->ram.v.frame_lo & 1))
        step_object(m, OBJ_BRIDGE);
    animate_bridge_roller(m);
    RAM(m, OBJ_PLAYER) = RAM(m, OBJ_BRIDGE);
    RAM(m, OBJ_PLAYER + 1) = RAM(m, OBJ_BRIDGE + 1);
    RAM(m, 0x4fd4) = RAM(m, 0x4fd6);

    b = bay_at(m, OBJ_BRIDGE);
    if (!b)
        return;
    /* arrived: park it again in the tile map */
    if (b->mask & 0x01) cr_place_bay_c(m);
    if (b->mask & 0x02) cr_place_bay_b(m);
    if (b->mask & 0x04) cr_place_bay_a(m);
    if (b->mask & 0x08) cr_place_bay_d(m);
    RAM(m, OBJ_BRIDGE) = RAM(m, OBJ_BRIDGE + 1) = 0;
    RAM(m, 0x4fc6) = 0;
    RAM(m, 0x4fd6) = 0;
    RAM(m, 0x4e11) = 0;
    cr_sfx_b_stop(m);
    RAM(m, 0x4c9d) = 0xff;
    RAM(m, 0x4c9e)++;
}

/* 3AF1: the count of recent rides expires after a while. */
void cr_bridge_timer(cr_machine *m)
{
    if (RAM(m, 0x4c9d) == 0)
        return;
    if (--RAM(m, 0x4c9d) == 0)
        RAM(m, 0x4c9e) = 0;
}

/* ----------------------------------------------------- passing under them  */

/* An overlay sprite that redraws the bridge on top of an object. */
typedef struct { uint8_t shape, color, x, y; } overlay;

/* 1545-15C5 */
static overlay overlay_for(const cr_machine *m, uint16_t o)
{
    overlay v = {0, 0, 0, 0};
    uint8_t x = RAM(m, o), y = RAM(m, o + 1);

    if (x == 0x88 && y >= 0x4a && y < 0x78) {           /* 157E */
        if (y >= 0x72 || y < 0x4e)
            return v;
        if (y >= 0x62)      { v.shape = 0xb4; v.y = 0x62; }
        else if (y == 0x61) { v.shape = 0x94; v.y = 0x61; }
        else if (y == 0x60) { v.shape = 0xac; v.y = 0x60; }
        else if (y == 0x5f) { v.shape = 0x95; v.y = 0x5f; }
        else                { v.shape = 0xb5; v.y = 0x5e; }
        v.x = 0x88;
        v.color = cr_read(m, 0x45f5);
        return v;
    }
    if (y != 0x98 && y != 0xc0)
        return v;
    if (x >= 0x9a || x < 0x76)                          /* 159F */
        return v;
    if (x >= 0x8a)      { v.shape = 0xb2; v.x = 0x8a; }
    else if (x == 0x89) { v.shape = 0x92; v.x = 0x89; }
    else if (x == 0x88) { v.shape = 0xac; v.x = 0x88; }
    else if (x == 0x87) { v.shape = 0x90; v.x = 0x87; }
    else                { v.shape = 0xb0; v.x = 0x86; }
    v.y = y;
    v.color = cr_read(m, y == 0x98 ? 0x45ee : 0x45e9);
    return v;
}

static void put_overlay(cr_machine *m, uint16_t o, overlay v)
{
    RAM(m, o - 0x20) = v.shape;
    RAM(m, o - 0x1f) = v.color;
    RAM(m, o) = v.x;
    RAM(m, o + 1) = v.y;
}

/* 1514/1521/1537: write the overlay to one of three sprites and clear the
 * ones after it. */
static void place_overlay(cr_machine *m, int first, overlay v)
{
    static const overlay none = {0, 0, 0, 0};

    if (first <= 0) {
        put_overlay(m, 0x4fe2, v);
        v = none;
    }
    if (first <= 1) {
        if ((RAM(m, 0x4fc6) & 0xf8) != 0xb8)    /* in use by a roller */
            put_overlay(m, OBJ_BRIDGE, v);
        v = none;
    }
    if (RAM(m, 0x4e10) == 0)                    /* third enemy absent */
        put_overlay(m, 0x4fec, v);
}

/* 14AA: objects with bit 7 set in their limit flags are under a bridge. */
void cr_draw_under_bridges(cr_machine *m)
{
    int player = RAM(m, 0x4fb4) & 0x80;
    int enemy1 = RAM(m, 0x4fb8) & 0x80;

    if (player)
        place_overlay(m, 0, overlay_for(m, OBJ_PLAYER));
    if (enemy1)
        place_overlay(m, player ? 1 : 0, overlay_for(m, 0x4fe8));
    if (!(RAM(m, 0x4fba) & 0x80))
        return;
    enemy1 = RAM(m, 0x4fb8) & 0x80;
    if (player)
        place_overlay(m, enemy1 ? 2 : 1, overlay_for(m, 0x4fea));
    else if (RAM(m, 0x4e11) != 0)
        place_overlay(m, enemy1 ? 2 : 0, overlay_for(m, 0x4fea));
    else
        place_overlay(m, enemy1 ? 1 : 0, overlay_for(m, 0x4fea));
}

/* ---------------------------------------------------------------- facing   */

/* 2CC0: the next animation frame of the object whose direction is at `dir`. */
static void flip_frame(cr_machine *m, uint16_t dir)
{
    RAM(m, dir - 0x10) ^= (RAM(m, dir) & 0x06) ? 0x01 : 0x02;
}

/* 2C97: every eighth call. */
void cr_animate_rollers(cr_machine *m)
{
    if (++RAM(m, 0x4c8c) < 8)
        return;
    RAM(m, 0x4c8c) = 0;
    flip_frame(m, 0x4fd8);
    flip_frame(m, 0x4fda);
    if (RAM(m, 0x4e10) == 0)
        return;
    switch (RAM(m, R_LEVEL) % 6) {
    case 1:
        RAM(m, 0x4fcc) &= 0xfc;
        break;
    case 2: case 3:
        if (!ends_match(RAM(m, 0x4e07)))
            RAM(m, 0x4fcc) ^= 0x04;
        break;
    default:
        flip_frame(m, 0x4fdc);
        break;
    }
}

/* 2CF0: turn the sprite to the direction of travel. */
static void face_object(cr_machine *m, uint16_t dir)
{
    uint8_t d = RAM(m, dir), s = RAM(m, dir - 0x10);

    if (d & 0x01)      s = (uint8_t)((s | 0x04) & ~0x01);
    else if (d & 0x02) s = (uint8_t)((s & ~0x04) | 0x02);
    else if (d & 0x04) s &= 0xf9;
    else if (d & 0x08) s |= 0x05;
    RAM(m, dir - 0x10) = s;
}

/* 2CED */
void cr_face_objects(cr_machine *m)
{
    face_object(m, 0x4fd8);
    face_object(m, 0x4fda);
    if (RAM(m, 0x4e10) == 0)
        return;
    switch (RAM(m, R_LEVEL) % 6) {
    case 2: {                                   /* 2D37 */
        uint8_t d = RAM(m, 0x4fdc);
        if (d & 0x02)      RAM(m, 0x4fcc) |= 0x02;
        else if (d & 0x04) RAM(m, 0x4fcc) &= (uint8_t)~0x02;
        break;
    }
    case 3:
        break;
    default:
        face_object(m, 0x4fdc);
        break;
    }
}
