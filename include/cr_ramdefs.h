/* cr_ramdefs.h -- names for the work RAM and I/O addresses the game uses. */
#ifndef CR_RAMDEFS_H
#define CR_RAMDEFS_H

enum {
    /* inputs (active low) */
    IO_IN0 = 0x5000,        /* joystick, cabinet, coins                  */
    IO_IN1 = 0x5040,        /* cocktail joystick, start buttons          */
    IO_DSW1 = 0x5080,       /* coinage, lives, difficulty                */
    IO_DSW2 = 0x50c0,

    R_DSW_COPY      = 0x4c00,   /* DSW1 read at boot; bits 0-1 coinage   */
    R_LIVES_SETTING = 0x4c01,
    R_COIN1         = 0x4c19,   /* debounce state of each coin input     */
    R_COIN2         = 0x4c1a,
    R_P1_LIVES      = 0x4c1c,
    R_P2_LIVES      = 0x4c1d,
    R_CREDITS       = 0x4c1e,   /* packed BCD                            */
    R_MODE          = 0x4c20,   /* bits 0-1 playing, 2 player 2, 3 demo  */
    R_VBLANK        = 0x4c22,   /* set by the interrupt, main loop waits */
    R_HISCORE       = 0x4c80,   /* 3 bytes BCD                           */
    R_PROGRESS      = 0x4c81,
    R_MODE_TIMER    = 0x4c87,
    R_CONTROLS      = 0x4c8d,
    R_PAUSE         = 0x4c90,   /* frames the game is frozen             */
    R_LEVEL_ICONS   = 0x4c9f,
    R_ATTRACT       = 0x4cac,   /* high score screen of the demo         */
    R_CREDIT_SCREEN = 0x4cad,
    R_ENTRY         = 0x4cae,   /* initials entry flags                  */
    R_ENTRY_TIMER   = 0x4caf,
    R_TAMPER        = 0x4cd8,

    R_PLAYER_STATE  = 0x4d00,   /* 64 bytes saved per player             */
    R_P2_STATE      = 0x4d80,
    R_STATE         = 0x4e00,   /* score at +0, level at +6              */
    R_LEVEL         = 0x4e06,
    R_HS_TABLE      = 0x4e40,   /* 5 entries: 3 initials, 3 score        */
    R_HS_NEW        = 0x4e5e,
    R_ENTRY_RANKS   = 0x4e66,   /* player 2 rank, player 1 rank          */
    R_ENTRY_RANK    = 0x4e68,
    R_ENTRY_CURSOR  = 0x4e69,
    R_ENTRY_REPEAT  = 0x4e6a,   /* 3 key repeat timers                   */

    R_DIR_BIT       = 0x4fd5,
};

#define RAM(m, addr) ((m)->ram.b[(addr) - 0x4c00])

#endif
