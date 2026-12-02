/* interrupt.c -- everything the original does once per video frame. */
#include "cr_game.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_sound.h"
#include "cr_system.h"

/* Several handlers share this: on one pair of frames out of each cycle they
 * pulse the coin latch and, on the odd one, step the protection counter. */
static void protection_slot(cr_machine *m, uint8_t mask, uint8_t value)
{
    uint8_t f = m->ram.v.frame_lo;

    if ((f & mask) != value)
        return;
    cr_write(m, 0x5007, (uint8_t)~f);
    if (f & 1)
        cr_protection_tick(m);
}

/* ------------------------------------------------------------------- coins */

/* 0BF7: debounce one coin input and award credits on a new press. */
static void coin_input(cr_machine *m, uint16_t state_addr, int pressed)
{
    uint8_t state = RAM(m, state_addr);
    uint8_t held = state & 0x0f;
    uint8_t coinage;
    int carry;

    if (!pressed) {
        if (held)
            RAM(m, state_addr) = (uint8_t)(state - 1);
        return;
    }
    RAM(m, state_addr) = (uint8_t)((state | 0x04) & ~0x02);
    if (held)
        return;

    coinage = RAM(m, R_DSW_COPY) & 3;
    if (coinage != 1 && coinage != 2) {         /* two coins, one credit */
        unsigned sum = RAM(m, state_addr) + 0x80u;
        RAM(m, state_addr) = (uint8_t)sum;
        if (sum <= 0xff)
            return;
    }
    {
        uint8_t n = coinage == 2 ? 2 : 1;
        uint8_t credits = cr_bcd_add(RAM(m, R_CREDITS), n, &carry);
        RAM(m, R_CREDITS) = carry ? 0x99 : credits;
    }
}

/* 0BD2 */
static void coins(cr_machine *m)
{
    if (m->ram.v.frame_lo < 2) {                /* 0C44 */
        cr_write(m, 0x5007, (uint8_t)~m->ram.v.frame_lo);
        if (m->ram.v.frame_lo & 1)
            cr_protection_tick(m);
    }
    if ((RAM(m, R_DSW_COPY) & 3) == 0) {        /* free play */
        RAM(m, R_CREDITS) = 0x99;
        return;
    }
    coin_input(m, R_COIN1, !(cr_read(m, IO_IN0) & 0x40));
    coin_input(m, R_COIN2, !(cr_read(m, IO_IN0) & 0x20));
    coin_input(m, R_COIN2, !(cr_read(m, IO_IN0) & 0x80));   /* service */
}

/* ------------------------------------------------------------ start button */

static void start_game(cr_machine *m, uint8_t mode, int players)
{
    uint8_t lives = RAM(m, R_LIVES_SETTING);

    RAM(m, R_MODE) = mode;
    for (int i = 0; i < players; i++) {         /* one BCD credit each */
        uint8_t c = (uint8_t)(RAM(m, R_CREDITS) - 1);
        RAM(m, R_CREDITS) = c;
    }
    RAM(m, R_P1_LIVES) = lives;
    if (players == 2)
        RAM(m, R_P2_LIVES) = lives;
    RAM(m, R_MODE_TIMER) = 0;
    RAM(m, R_PAUSE) = 0;
    m->ram.v.music_req = 0;
}

/* 2BDD */
static void start_buttons(cr_machine *m)
{
    uint8_t credits, buttons;
    int players, carry = 0;
    uint8_t before;

    protection_slot(m, 0xfe, 0x08);             /* 2C23 */
    if (RAM(m, R_MODE) & 3)
        return;
    credits = RAM(m, R_CREDITS);
    if (credits == 0)
        return;

    buttons = cr_read(m, IO_IN1);
    if (credits != 1 && !(buttons & 0x40))
        players = 2;
    else if (!(buttons & 0x20))
        players = 1;
    else
        return;

    start_game(m, players == 2 ? 0x83 : 0x81, players);
    /* decimal adjust after the last decrement */
    before = (uint8_t)(RAM(m, R_CREDITS) + 1);
    RAM(m, R_CREDITS) = cr_daa(RAM(m, R_CREDITS), &carry,
                               (before & 0x0f) == 0, 1);
}

/* ----------------------------------------------------------------- sprites */

/* 142E: the flags at 4FB4, 4FB8 and 4FBA decide the drawing order: a positive
 * value puts the object in front, zero or negative puts it behind. */
static int group_is_front(const cr_machine *m, uint16_t flag)
{
    uint8_t v = RAM(m, flag);
    return v != 0 && !(v & 0x80);
}

static int group_is_behind(const cr_machine *m, uint16_t flag)
{
    return !group_is_front(m, flag);
}

/* 144C */
static int enemy_frame_is_special(const cr_machine *m)
{
    uint8_t v = RAM(m, 0x4fcc) & 0xfc;
    return v == 0xac || v == 0xb0 || v == 0xb4;
}

typedef struct {
    uint16_t shape;     /* next shape/colour pair, 4FF2 upwards */
    uint16_t coord;     /* next coordinate pair, 5062 upwards   */
    uint8_t  slot;      /* counts down; the first one is shifted */
} sprite_out;

/* 145D: copy one game object (record at 4FE0+) to the next hardware sprite. */
static void put_sprite(cr_machine *m, sprite_out *o, uint16_t obj)
{
    uint8_t mode = RAM(m, R_MODE);
    uint8_t x, y, shape;
    int flipped;

    if (!(cr_read(m, IO_IN0) & 0x10))           /* upright: never flipped */
        mode &= (uint8_t)~0x04;
    flipped = (mode & 0x04) != 0;
    o->slot--;

    x = RAM(m, obj);
    y = RAM(m, obj + 1);
    if (!flipped) {                             /* 1490 */
        if (!(o->slot & 0x80))
            x--;
        x--;
    } else {
        x = (uint8_t)(~x + 0x10);
        if (!(o->slot & 0x80))
            x--;
        y = (uint8_t)(~y + 0x11);               /* 14A3 */
    }
    cr_write(m, o->coord++, x);
    cr_write(m, o->coord++, y);

    shape = RAM(m, obj - 0x20);
    if (flipped)
        shape ^= 3;
    cr_write(m, o->shape++, shape);
    cr_write(m, o->shape++, RAM(m, obj - 0x1f));
}

/* 13D6 */
static void sprites(cr_machine *m)
{
    sprite_out o = {0x4ff2, 0x5062, 2};

    if (group_is_front(m, 0x4fb4)) put_sprite(m, &o, 0x4fe4);
    if (group_is_front(m, 0x4fb8)) put_sprite(m, &o, 0x4fe8);
    if (group_is_front(m, 0x4fba)) put_sprite(m, &o, 0x4fea);
    put_sprite(m, &o, 0x4fe6);
    if (enemy_frame_is_special(m)) put_sprite(m, &o, 0x4fec);
    put_sprite(m, &o, 0x4fe2);
    if (group_is_behind(m, 0x4fb4)) put_sprite(m, &o, 0x4fe4);
    if (group_is_behind(m, 0x4fb8)) put_sprite(m, &o, 0x4fe8);
    if (group_is_behind(m, 0x4fba)) put_sprite(m, &o, 0x4fea);
    if (!enemy_frame_is_special(m)) put_sprite(m, &o, 0x4fec);

    protection_slot(m, 0xfc, 0x04);
}

/* ---------------------------------------------------------------- controls */

/* 2DF7 */
static void controls(cr_machine *m)
{
    uint8_t mode = RAM(m, R_MODE);

    if (mode & 3) {
        uint8_t in = cr_read(m, IO_IN0);
        uint8_t bit = 1;

        if ((mode & 0x04) && (in & 0x10))       /* player 2, cocktail */
            in = cr_read(m, IO_IN1);
        RAM(m, R_CONTROLS) = in;
        for (int i = 0; i < 4 && (in & 1); i++) {   /* 2F37 */
            in >>= 1;
            bit <<= 1;
        }
        RAM(m, R_DIR_BIT) = bit;
    }
    protection_slot(m, 0x0e, 0x02);
}

/* ------------------------------------------------------------ status lines */

/* 2861/286E: print `bytes` of BCD, most significant digit at `*dst`, moving
 * towards lower addresses. With `blank` set, leading zeros are spaces. */
static void print_bcd(cr_machine *m, uint16_t src, uint16_t *dst, int bytes,
                      int blank)
{
    while (bytes--) {
        uint8_t v = cr_read(m, src++);

        for (int n = 0; n < 2; n++) {
            uint8_t d = (uint8_t)(n ? v & 0x0f : v >> 4);
            if (blank) {
                if (d == 0)
                    d = 0x40;
                else
                    blank = 0;
            }
            cr_write(m, (*dst)--, d);
        }
    }
}

/* 2858: a six digit score followed by the fixed final zero. */
static void print_score(cr_machine *m, uint16_t src, uint16_t dst)
{
    print_bcd(m, src, &dst, 3, 1);
    cr_write(m, dst, 0);
}

/* 2800: credits, high score and both players' scores. */
static void status_lines(cr_machine *m)
{
    uint16_t dst = 0x4036;
    uint16_t current;
    uint8_t mode;

    protection_slot(m, 0xfe, 0x4e);
    print_bcd(m, R_CREDITS, &dst, 1, 0);
    print_score(m, R_HISCORE, 0x43f3);

    mode = RAM(m, R_MODE);
    current = (mode & 3) ? R_STATE : R_PLAYER_STATE;
    if (!(mode & 0x04)) {
        print_score(m, current, 0x43fd);
        print_score(m, R_P2_STATE, 0x43e8);
    } else {
        print_score(m, current, 0x43e8);
        print_score(m, R_PLAYER_STATE, 0x43fd);
    }
}

/* 0038 */
void cr_interrupt(cr_machine *m)
{
    m->latch[CR_LATCH_IRQ] = 0;
    m->latch[CR_LATCH_COIN] = 1;
    coins(m);                   /* 0BD2 */
    start_buttons(m);           /* 2BDD */
    sprites(m);                 /* 13D6 */
    controls(m);                /* 2DF7 */
    status_lines(m);            /* 2800 */
    cr_sound_frame(m);          /* 320D */
    if (m->extra_boards)
        cr_power_sfx_frame(m);  /* port only: pick-up sounds */
    cr_frame_counter_tick(m);   /* 1050 */
    RAM(m, R_VBLANK) = 0xff;
    m->latch[CR_LATCH_IRQ] = 1;
}
