/* cr_power.h -- powerups and bonuses. Not part of the original game: they exist
 * only when cr_machine.extra_boards is set, and only during a real game. */
#ifndef CR_POWER_H
#define CR_POWER_H

#include "cr_machine.h"

/* What can turn up on the board, one at a time. */
enum cr_power_kind {
    CR_POWER_NONE,
    CR_POWER_TURBO,         /* the player moves faster, painted or not    */
    CR_POWER_FREEZE,        /* both enemies stand still (still deadly)    */
    CR_POWER_SHIELD,        /* the next touch of an enemy costs nothing   */
    CR_POWER_BOMB,          /* paints the corridors leading from the spot */
    CR_POWER_COUNTER,       /* enemies flee; touching one squashes it     */
    CR_POWER_DECOY,         /* a false roller draws the enemies           */
    CR_POWER_GLUE,          /* a sticky trail that halves their speed     */
    CR_POWER_LETTER,        /* P A I N T: all five give a life            */
    CR_POWER_PRIZE,         /* a sweet that runs away; catching it scores */
    CR_POWER_OIL,           /* a trap: the player is slowed               */
    CR_POWER_DOUBLES,       /* trap: the enemies double and chase faster  */
    CR_POWER_REVERSE,       /* trap: the joystick works backwards         */
    CR_POWER_DRY,           /* trap: the roller does not paint            */
    CR_POWER_BLACKOUT,      /* trap: only the player's surroundings show  */
    CR_POWER_KINDS
};

#define CR_POWER_WORD       "PAINT"
#define CR_POWER_LETTERS    5
/* The extra mode shows one level icon and, beside it, the number of levels
 * finished (the counter is a byte: up to 255, three digits), to leave room for
 * the word. */
#define CR_EXTRA_LEVEL_ICONS 1

static inline int cr_level_digits(int finished)
{
    return finished > 99 ? 3 : finished > 9 ? 2 : 1;
}

/* Durations, in frames of play (about 60 a second). */
#define CR_POWER_TURBO_FRAMES   485     /* 8 s                            */
#define CR_POWER_FREEZE_FRAMES  303     /* 5 s                            */
#define CR_POWER_GRACE_FRAMES   121     /* 2 s to get away after a shield */
#define CR_POWER_COUNTER_FRAMES 364     /* 6 s                            */
#define CR_POWER_DECOY_FRAMES   303     /* 5 s                            */
#define CR_POWER_TRAIL_FRAMES   364     /* 6 s, and so lasts each mark    */
#define CR_POWER_SLOW_FRAMES    242     /* 4 s after the oil              */
#define CR_POWER_DOUBLES_FRAMES 485     /* 8 s                            */
#define CR_POWER_DOUBLES_WAIT   60      /* a copy blinks, harmless        */
#define CR_POWER_REVERSE_FRAMES 303     /* 5 s                            */
#define CR_POWER_DRY_FRAMES     242     /* 4 s                            */
#define CR_POWER_BLACKOUT_FRAMES 364    /* 6 s                            */
#define CR_POWER_ITEM_FRAMES    545     /* 9 s on the board               */
#define CR_POWER_LONG_FRAMES    727     /* 12 s: the prize and the traps  */
#define CR_POWER_FIRST_FRAMES   485     /* before the first one           */
#define CR_POWER_NEXT_FRAMES    485     /* between one and the next       */
#define CR_POWER_BANNER_FRAMES  91
#define CR_POWER_POPUP_FRAMES   80
#define CR_POWER_BOMB_REACH     10      /* grid steps in each direction   */
#define CR_FLIGHT_FRAMES        44      /* an icon flying to its place    */
#define CR_FLIGHT_BURST_FRAMES  14      /* ...and one that only bursts    */

/* The paint combo: new cells without a pause longer than this multiply the
 * paint score by two, and later by three. */
#define CR_COMBO_PAUSE          45      /* frames                         */
#define CR_COMBO_X2             24      /* cells                          */
#define CR_COMBO_X3             64

/* Texts of the banner besides the names of the kinds. */
enum { CR_BANNER_EXTRA_LIFE = CR_POWER_KINDS };

void cr_power_new_game(cr_machine *m);  /* forgets the letters too        */
void cr_power_reset(cr_machine *m);     /* new life, player or level      */
/* Once per frame of play: before the directions are chosen... */
void cr_power_steer(cr_machine *m);
/* ...and before anything moves. */
void cr_power_frame(cr_machine *m);
/* A copy of an enemy may be touching the player: nonzero if a life is lost. */
int  cr_power_double_touch(cr_machine *m);
/* The player has painted `cells` new cells. */
void cr_power_painted(cr_machine *m, int cells);
/* The enemy at object `enemy` is touching the player: nonzero if that does not
 * cost a life. */
int  cr_power_touch(cr_machine *m, uint16_t enemy);
/* The sounds of picking something up (not in the ROM). */
enum { CR_SFX_NONE, CR_SFX_LETTER, CR_SFX_POWER, CR_SFX_TRAP };
void cr_power_sfx_start(cr_machine *m, int which);
/* Once per video frame, after the game's own sound: lets the pick-up sound take
 * the voices it uses. */
void cr_power_sfx_frame(cr_machine *m);
/* Give the player what picking something up gives. */
void cr_power_grant(cr_machine *m, enum cr_power_kind kind);
/* The flight of `kind` (and letter, for a letter) is still on its way, so its
 * place in the status area is not shown yet. */
int  cr_power_in_flight(const cr_machine *m, int kind, int letter);
int  cr_power_combo(const cr_machine *m);       /* multiplier, 1 to 3     */
void cr_power_banner_text(const cr_machine *m, char *out, int size);

#endif
