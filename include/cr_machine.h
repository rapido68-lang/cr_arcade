/* cr_machine.h -- the data model the translated game code works on.
 *
 * This is NOT a hardware emulator: there is no CPU. It is the set of memories
 * the original program reads and writes (tile map, colour map, work RAM, sound
 * and sprite registers), kept at their original addresses so that every
 * translated routine can be compared byte by byte with the original one.
 * The platform layer turns this data into pixels and PCM.
 */
#ifndef CR_MACHINE_H
#define CR_MACHINE_H

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#define CR_ROM_SIZE 0x4000

/* Sound registers as the driver builds them, 4C40-4C4F (one nibble each). */
typedef struct {
    uint8_t v1_freq[5];     /* voice 1 has a 20-bit frequency            */
    uint8_t v1_vol;
    uint8_t v2_freq[4];     /* voices 2 and 3 lack the lowest nibble     */
    uint8_t v2_vol;
    uint8_t v3_freq[4];
    uint8_t v3_vol;
} cr_snd_shadow;

/* One sequencer ("player"), 12 bytes. The active one lives at 4C50; sound
 * effects are swapped in and out of it. */
typedef struct {
    uint8_t extra_notes;    /* notes per step minus one (0..2)           */
    uint8_t tempo;          /* frames per duration unit                  */
    uint8_t route[3];       /* [2],[1],[0] route the 1st, 2nd, 3rd note  */
    uint8_t envelope[3];    /* voices 1..3: bits 0-3 shape, bit 7 ended  */
    uint8_t env_step;       /* frames since the current note began       */
    uint8_t frames_left;
    uint8_t stream_lo;      /* ROM address of the next stream byte       */
    uint8_t stream_hi;
} cr_snd_player;

/* Named view of work RAM 4C00-4FFF. Fields are added as routines are
 * translated; everything else stays reachable through ram.b[]. */
typedef union {
    uint8_t b[0x400];
    struct {
        uint8_t       unk_4c00[0x20];
        uint8_t       game_mode;        /* 4C20: bits 0-1 gate the sound  */
        uint8_t       unk_4c21[0x1f];
        cr_snd_shadow shadow;           /* 4C40 */
        cr_snd_player player;           /* 4C50 */
        uint8_t       music_req;        /* 4C5C: 8x starts a tune         */
        uint8_t       sfx_a_req;        /* 4C5D */
        uint8_t       sfx_b_req;        /* 4C5E */
        uint8_t       sfx_c_req;        /* 4C5F */
        cr_snd_player sfx_a;            /* 4C60 */
        cr_snd_player sfx_b;            /* 4C6C */
        uint8_t       sfx_loop_count;   /* 4C78 */
        uint8_t       unk_4c79[0x0a];
        uint8_t       frame_lo;         /* 4C83: incremented every frame  */
        uint8_t       frame_hi;         /* 4C84 */
        uint8_t       unk_4c85[0x4b];
        uint8_t       prot_ticks;       /* 4CD0 */
        uint8_t       prot_index;       /* 4CD1 */
        uint8_t       unk_4cd2[0x1e];
        cr_snd_player sfx_c;            /* 4CF0 */
    } v;
} cr_ram;

#define CR_CHECK(field, addr) \
    static_assert(offsetof(cr_ram, v.field) == (addr) - 0x4c00, #field)
CR_CHECK(game_mode, 0x4c20);
CR_CHECK(shadow, 0x4c40);
CR_CHECK(player, 0x4c50);
CR_CHECK(music_req, 0x4c5c);
CR_CHECK(sfx_a, 0x4c60);
CR_CHECK(sfx_loop_count, 0x4c78);
CR_CHECK(frame_lo, 0x4c83);
CR_CHECK(prot_ticks, 0x4cd0);
CR_CHECK(sfx_c, 0x4cf0);
#undef CR_CHECK

/* Output latches at 5000-5007 (only bit 0 is stored by the board). */
enum {
    CR_LATCH_IRQ = 0, CR_LATCH_SOUND = 1, CR_LATCH_FLIP = 3,
    CR_LATCH_PROT = 4, CR_LATCH_COIN = 7
};

/* Port only: the powerups and bonuses of the extra mode (see cr_power.h). */
typedef struct {
    uint8_t  item, x, y;        /* the thing on the board, 0 none         */
    uint8_t  letter;            /* which letter, if it is one             */
    uint8_t  dir, limit, step;  /* the runaway prize: heading, bridge     */
    uint16_t item_frames, next_frames;
    uint16_t turbo, freeze, grace;              /* frames left            */
    uint16_t counter, decoy, trail, slow;       /* frames left            */
    uint8_t  shield;
    uint8_t  squashed;          /* enemies squashed in this counterattack */
    uint8_t  decoy_x, decoy_y;
    uint8_t  shown;             /* the last one picked up, for its name   */
    uint16_t banner;
    uint8_t  banner_text;       /* what the name says (cr_power_banner)   */
    uint16_t combo_cells;       /* new cells painted without stopping     */
    uint8_t  combo_idle, combo_bonus;
    uint8_t  painting_bomb;
    uint8_t  letters[2];        /* collected, one bit each, per player    */
    uint16_t doubles, reverse, dry, blackout;   /* frames left            */
    struct {                    /* the copies of the enemies              */
        uint8_t alive, x, y, dir, limit;
        uint8_t wait;           /* frames before it can move or touch     */
        uint8_t pace;           /* sixteenths of a pixel owed             */
    } clone[2];
    struct { uint16_t value; uint8_t x, y, frames; } popup[2];
    uint8_t  sfx, sfx_frame;    /* pick-up sound playing, frames played   */
    struct {                    /* icons flying to the status area        */
        uint8_t kind, letter, x, y; /* where it was picked up, object coords */
        uint8_t age, len;       /* frames flown, frames the flight lasts  */
    } flight[6];
    uint8_t  sticky[32][32];    /* the trail: half frames left per point  */
} cr_powers;

/* Port only: the scripts of the extra mode's demonstration (cr_showcase.h). */
typedef struct {
    uint8_t  script;            /* the one running, from 1; 0 none        */
    uint8_t  forced;            /* the one to run next, 0 at random       */
    uint8_t  last, step, stage;
    uint16_t t;                 /* frames of play in this stage           */
    uint32_t used;              /* shown in this round, one bit each      */
    uint32_t seed;              /* set by the front end for variety       */
} cr_show;

typedef struct cr_machine {
    uint8_t vram[0x400];        /* 4000 tile codes                        */
    uint8_t cram[0x400];        /* 4400 colour codes                      */
    cr_ram  ram;                /* 4C00; sprite shape/colour at 4FF0      */
    uint8_t latch[8];           /* 5000 */
    uint8_t wsg[0x20];          /* 5040 sound registers                   */
    uint8_t spr_xy[0x10];       /* 5060 sprite coordinates                */
    uint8_t in0, in1;           /* controls, active low (read at 5000/40) */
    uint8_t dsw1;               /* switches (read at 5080)                */
    const uint8_t *rom;         /* program ROM, read for data tables only */
    int     fault;              /* set if translated code meets bad data  */
    uint32_t rng;               /* stands in for the Z80 refresh register */
    int     extra_boards;       /* port only: the extra mode              */
    cr_powers power;            /* port only                              */
    cr_show   show;             /* port only                              */

    /* Optional hook. Called where the original runs on until another video
     * interrupt has happened. Must call cr_interrupt(); NULL does just that. */
    void  (*wait_frame)(struct cr_machine *m);
} cr_machine;

void    cr_machine_init(cr_machine *m, const uint8_t *rom);

/* Access by original address, for code that walks memory with pointers. */
void    cr_write(cr_machine *m, uint16_t addr, uint8_t value);
uint8_t cr_read(const cr_machine *m, uint16_t addr);

/* "ld a,r": the original reads the refresh register as a random number. */
uint8_t cr_random(cr_machine *m);

static inline uint16_t cr_rom_word(const cr_machine *m, uint16_t addr)
{
    return (uint16_t)(m->rom[addr] | (m->rom[addr + 1] << 8));
}

/* The Z80 DAA instruction: adjust a binary add or subtract result to packed
 * BCD. `*carry` is updated. */
static inline uint8_t cr_daa(uint8_t a, int *carry, int half, int subtract)
{
    unsigned adjust = 0;

    if (half || (a & 0x0f) > 9)
        adjust |= 0x06;
    if (*carry || a > 0x99) {
        adjust |= 0x60;
        *carry = 1;
    }
    return (uint8_t)(subtract ? a - adjust : a + adjust);
}

/* "add a,n / daa" */
static inline uint8_t cr_bcd_add(uint8_t a, uint8_t n, int *carry)
{
    int half = (a & 0x0f) + (n & 0x0f) > 0x0f;
    unsigned sum = (unsigned)a + n;

    *carry = sum > 0xff;
    return cr_daa((uint8_t)sum, carry, half, 0);
}

/* rst $10 */
static inline uint8_t cr_swap_nibbles(uint8_t v)
{
    return (uint8_t)((v << 4) | (v >> 4));
}

#endif
