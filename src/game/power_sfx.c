/* power_sfx.c -- the three sounds of the extra mode: picking up a letter, a
 * powerup or a trap. Not in the original ROM: they are written as notes and
 * played on the WSG voices once per frame, over whatever the game is playing on
 * the voices they use. */
#include "cr_power.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define WSG_HZ 96000.0

/* One note: `dur` frames from `start`, gliding from hz0 to hz1, volume from vol0
 * to vol1, with a vibrato `vib` semitones deep. */
typedef struct {
    uint8_t voice, start, dur;
    double hz0, hz1;
    uint8_t wave, vol0, vol1;
    double vib;
} note;

typedef struct {
    uint8_t frames, count;
    const note *notes;
} sound;

/* letter: a little bell, a rising arpeggio and a note that rings out */
static const note letter_notes[] = {
    {0, 0, 3, 1046.5, 1046.5, 6, 11, 11, 0},
    {0, 3, 3, 1318.5, 1318.5, 6, 11, 11, 0},
    {0, 6, 20, 1568.0, 1568.0, 6, 13, 0, 0.12},
    {1, 6, 20, 3136.0, 3136.0, 0, 5, 0, 0},
};

/* powerup: a rocket, a low rising growl with sparkles on top */
static const note power_notes[] = {
    {0, 0, 30, 110, 700, 7, 12, 13, 0},
    {1, 4, 28, 220, 1400, 6, 6, 9, 0},
    {2, 26, 3, 2093.0, 2093.0, 2, 11, 11, 0},
    {2, 29, 3, 2637.0, 2637.0, 2, 11, 11, 0},
    {2, 32, 14, 3136.0, 3136.0, 2, 11, 0, 0},
    {0, 30, 16, 700, 700, 7, 13, 0, 0},
};

/* trap: a fall, with a second voice a hair off so that they beat */
static const note trap_notes[] = {
    {0, 0, 36, 700, 90, 7, 13, 6, 0},
    {1, 0, 36, 716, 96, 7, 12, 5, 0},
    {2, 30, 10, 90, 70, 3, 10, 0, 0},
};

static sound sounds[] = {
    [CR_SFX_LETTER] = {40, 4, letter_notes},
    [CR_SFX_POWER]  = {46, 6, power_notes},
    [CR_SFX_TRAP]   = {40, 3, trap_notes},
};

void cr_power_sfx_start(cr_machine *m, int which)
{
    m->power.sfx = (uint8_t)which;
    m->power.sfx_frame = 0;
}

/* Waves 2, 4, 5 and 7 repeat inside their 32 samples: slow the voice down so
 * that the note is the one in the score. */
static void set_voice(cr_machine *m, int v, double hz, int wave, int vol)
{
    static const int cycles[8] = {1, 1, 2, 1, 8, 16, 1, 2};
    uint32_t f = (uint32_t)(hz / cycles[wave] * 1048576.0 / WSG_HZ + 0.5)
                 & 0xfffff;

    m->wsg[0x05 + v * 5] = (uint8_t)wave;
    m->wsg[0x15 + v * 5] = (uint8_t)vol;
    if (v == 0) {
        for (int i = 0; i < 5; i++)
            m->wsg[0x10 + i] = (uint8_t)((f >> (4 * i)) & 15);
    } else {
        for (int i = 0; i < 4; i++)
            m->wsg[0x11 + v * 5 + i] = (uint8_t)((f >> (4 * i + 4)) & 15);
    }
}

void cr_power_sfx_frame(cr_machine *m)
{
    cr_powers *p = &m->power;
    const sound *s;
    int frame;

    if (!p->sfx)
        return;
    s = &sounds[p->sfx];
    frame = p->sfx_frame++;
    if (frame >= s->frames) {
        p->sfx = 0;
        return;
    }
    for (int i = 0; i < s->count; i++) {
        const note *k = &s->notes[i];
        double u, hz;

        if (frame < k->start || frame >= k->start + k->dur)
            continue;
        u = (double)(frame - k->start) / (k->dur > 1 ? k->dur - 1 : 1);
        hz = k->hz0 * pow(k->hz1 / k->hz0, u);
        if (k->vib)
            hz *= pow(2.0, k->vib * sin(frame * 2 * M_PI / 4.5) / 12.0);
        set_voice(m, k->voice, hz, k->wave,
                  (int)(k->vol0 + (k->vol1 - k->vol0) * u + 0.5));
    }
    m->latch[CR_LATCH_SOUND] = 1;
}
