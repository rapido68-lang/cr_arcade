/* pickup_sounds.c -- candidate sounds for picking up letters, powerups and
 * traps in the extra mode. They are new (nothing like them is in the ROM) but
 * made the way the game's own sounds are: the three voices of the Namco WSG,
 * its eight waveforms, registers changed once per video frame.
 *
 * usage: pickup_sounds <assets/gfx.dat> <out_dir>
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cr_assets.h"
#include "cr_platform.h"

#define RATE 48000
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* One note on one voice: it lasts `dur` frames and glides from `hz0` to `hz1`,
 * with the volume going from `vol0` to `vol1` and an optional vibrato. */
typedef struct {
    int voice, start, dur;
    double hz0, hz1;
    int wave;
    int vol0, vol1;
    double vib;                 /* depth, in semitones                      */
} note;

typedef struct {
    const char *name;
    int frames;
    const note *notes;
    int count;
} sound;

#define N(...) {__VA_ARGS__}
#define SOUND(id, frames, ...)                                              \
    static const note id##_notes[] = {__VA_ARGS__};                         \
    static const sound id = {#id, frames, id##_notes,                       \
                             sizeof id##_notes / sizeof id##_notes[0]}

/* note names: C5 = 523 Hz */
#define C5 523.25
#define D5 587.33
#define E5 659.25
#define F5 698.46
#define G5 783.99
#define A5 880.00
#define B5 987.77
#define C6 1046.50
#define D6 1174.66
#define E6 1318.51
#define G6 1567.98
#define A6 1760.00
#define C7 2093.00

/* ----------------------------------------------------------------- letters */
/* a coin: short, bright, high */

/* two notes, the classic coin */
SOUND(letter_1_coin, 16,
      N(0, 0, 3, B5, B5, 2, 12, 12, 0),
      N(0, 3, 13, E6, E6, 2, 13, 0, 0),
      N(1, 3, 13, E6 * 2, E6 * 2, 0, 5, 0, 0));

/* a little bell: a rising arpeggio and a note that rings out */
SOUND(letter_2_chime, 26,
      N(0, 0, 3, C6, C6, 6, 11, 11, 0),
      N(0, 3, 3, E6, E6, 6, 11, 11, 0),
      N(0, 6, 20, G6, G6, 6, 13, 0, 0.12),
      N(1, 6, 20, G6 * 2, G6 * 2, 0, 5, 0, 0));

/* a spark: a quick upward slide ending in a ping */
SOUND(letter_3_spark, 20,
      N(0, 0, 7, 600, 2000, 2, 10, 12, 0),
      N(0, 7, 13, C7, C7, 2, 13, 0, 0),
      N(2, 7, 13, C7 * 1.5, C7 * 1.5, 0, 4, 0, 0));

/* two letters of the word PAINT: a note and its octave, shaken a little */
SOUND(letter_4_echo, 24,
      N(0, 0, 24, A5, A5, 0, 13, 0, 0.18),
      N(1, 2, 22, A5 * 2, A5 * 2, 2, 8, 0, 0.18),
      N(2, 8, 16, A5 * 3, A5 * 3, 0, 4, 0, 0));

/* --------------------------------------------------------------- powerups */
/* bigger and happier: three voices, going up */

/* a fanfare: climbing arpeggio and a chord that holds */
SOUND(power_1_fanfare, 44,
      N(0, 0, 4, C5, C5, 1, 12, 12, 0),
      N(0, 4, 4, E5, E5, 1, 12, 12, 0),
      N(0, 8, 4, G5, G5, 1, 12, 12, 0),
      N(0, 12, 32, C6, C6, 1, 13, 0, 0),
      N(1, 12, 32, E6, E6, 2, 9, 0, 0),
      N(2, 12, 32, G6, G6, 2, 9, 0, 0));

/* a rising whoosh with a chord stab at the top */
SOUND(power_2_rise, 40,
      N(0, 0, 18, 200, 1200, 7, 9, 13, 0),
      N(1, 4, 14, 300, 1800, 6, 6, 9, 0),
      N(0, 18, 22, C6, C6, 4, 13, 0, 0),
      N(1, 18, 22, E6, E6, 4, 9, 0, 0),
      N(2, 18, 22, G6, G6, 4, 9, 0, 0));

/* a six note staircase, the last one held */
SOUND(power_3_staircase, 42,
      N(0, 0, 3, C5, C5, 4, 12, 12, 0),
      N(0, 3, 3, G5, G5, 4, 12, 12, 0),
      N(0, 6, 3, C6, C6, 4, 12, 12, 0),
      N(0, 9, 3, E6, E6, 4, 12, 12, 0),
      N(0, 12, 3, G6, G6, 4, 12, 12, 0),
      N(0, 15, 27, C7, C7, 4, 13, 0, 0.1),
      N(1, 15, 27, G6, G6, 2, 7, 0, 0));

/* a rocket: a low rising growl with sparkles on top */
SOUND(power_4_rocket, 46,
      N(0, 0, 30, 110, 700, 7, 12, 13, 0),
      N(1, 4, 28, 220, 1400, 6, 6, 9, 0),
      N(2, 26, 3, C7, C7, 2, 11, 11, 0),
      N(2, 29, 3, E6 * 2, E6 * 2, 2, 11, 11, 0),
      N(2, 32, 14, G6 * 2, G6 * 2, 2, 11, 0, 0),
      N(0, 30, 16, 700, 700, 7, 13, 0, 0));

/* ------------------------------------------------------------------ traps */
/* going down, harsh, out of tune */

/* a fall: a long slide down and a second voice a hair off, so they beat */
SOUND(trap_1_fall, 40,
      N(0, 0, 36, 700, 90, 7, 13, 6, 0),
      N(1, 0, 36, 716, 96, 7, 12, 5, 0),
      N(2, 30, 10, 90, 70, 3, 10, 0, 0));

/* an alarm: two tones, back and forth */
SOUND(trap_2_alarm, 40,
      N(0, 0, 5, A5, A5, 3, 13, 13, 0),
      N(0, 5, 5, E5, E5, 3, 13, 13, 0),
      N(0, 10, 5, A5, A5, 3, 13, 13, 0),
      N(0, 15, 5, E5, E5, 3, 13, 13, 0),
      N(0, 20, 5, A5, A5, 3, 12, 8, 0),
      N(0, 25, 15, E5, E5, 3, 8, 0, 0));

/* a step down in semitones with a note that clashes with each one */
SOUND(trap_3_slump, 40,
      N(0, 0, 5, E5, E5, 5, 12, 12, 0),
      N(1, 0, 5, F5, F5, 6, 9, 9, 0),
      N(0, 5, 5, D5, D5, 5, 12, 12, 0),
      N(1, 5, 5, D5 * 1.059, D5 * 1.059, 6, 9, 9, 0),
      N(0, 10, 5, 466.16, 466.16, 5, 12, 12, 0),
      N(1, 10, 5, 493.88, 493.88, 6, 9, 9, 0),
      N(0, 15, 25, 233.08, 233.08, 5, 13, 0, 0.2),
      N(1, 15, 25, 246.94, 246.94, 6, 10, 0, 0.2));

/* a sour horn: a low note that sags, with a clashing one beside it */
SOUND(trap_4_horn, 44,
      N(0, 0, 8, 110, 110, 7, 13, 13, 0),
      N(1, 0, 8, 116.5, 116.5, 7, 11, 11, 0),
      N(0, 8, 36, 110, 62, 7, 13, 0, 0.35),
      N(1, 8, 36, 116.5, 66, 7, 11, 0, 0.35),
      N(2, 8, 20, 55, 41, 3, 8, 0, 0));

static const sound *const all[] = {
    &letter_1_coin, &letter_2_chime, &letter_3_spark, &letter_4_echo,
    &power_1_fanfare, &power_2_rise, &power_3_staircase, &power_4_rocket,
    &trap_1_fall, &trap_2_alarm, &trap_3_slump, &trap_4_horn,
};

static void put_le(FILE *f, uint32_t v, int bytes)
{
    while (bytes--) { fputc(v & 0xff, f); v >>= 8; }
}

static void wav_header(FILE *f, uint32_t samples)
{
    fwrite("RIFF", 1, 4, f); put_le(f, 36 + samples * 2, 4);
    fwrite("WAVEfmt ", 1, 8, f); put_le(f, 16, 4);
    put_le(f, 1, 2); put_le(f, 1, 2); put_le(f, RATE, 4); put_le(f, RATE * 2, 4);
    put_le(f, 2, 2); put_le(f, 16, 2);
    fwrite("data", 1, 4, f); put_le(f, samples * 2, 4);
}

/* What one voice says at a frame: the register values of the real chip. */
static void set_voice(cr_machine *m, int v, double hz, int wave, int vol)
{
    /* waves 2, 4, 5 and 7 repeat inside their 32 samples: slow the voice down
     * so that the note is the one written in the score */
    static const int cycles[8] = {1, 1, 2, 1, 8, 16, 1, 2};
    uint32_t f = (uint32_t)(hz / cycles[wave] * 1048576.0 / CR_WSG_HZ + 0.5)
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

static void play(const sound *s, cr_machine *m, const cr_assets *a, FILE *f,
                 int *peak, uint32_t *total)
{
    cr_wsg wsg;
    double due = 0;

    cr_wsg_init(&wsg, RATE);
    for (int frame = 0; frame < s->frames; frame++) {
        int16_t pcm[1024];
        int n;

        memset(m->wsg, 0, sizeof m->wsg);
        for (int i = 0; i < s->count; i++) {
            const note *k = &s->notes[i];
            double u;
            double hz;

            if (frame < k->start || frame >= k->start + k->dur)
                continue;
            u = (double)(frame - k->start) / (k->dur > 1 ? k->dur - 1 : 1);
            hz = k->hz0 * pow(k->hz1 / k->hz0, u);
            if (k->vib)
                hz *= pow(2.0, k->vib * sin(frame * 2 * M_PI / 4.5) / 12.0);
            set_voice(m, k->voice, hz, k->wave,
                      (int)(k->vol0 + (k->vol1 - k->vol0) * u + 0.5));
        }
        due += RATE / CR_FRAME_HZ;
        n = (int)due;
        due -= n;
        cr_wsg_render(&wsg, m, a, pcm, n);
        for (int k = 0; k < n; k++) {
            put_le(f, (uint16_t)pcm[k], 2);
            if (abs(pcm[k]) > *peak)
                *peak = abs(pcm[k]);
        }
        *total += (uint32_t)n;
    }
}

int main(int argc, char **argv)
{
    static cr_assets assets;
    static cr_machine m;
    const char *out = argc > 2 ? argv[2] : "assets/sounds";

    if (cr_assets_load(&assets, argc > 1 ? argv[1] : "assets/gfx.dat"))
        return 1;
    cr_machine_init(&m, assets.program);
    m.latch[CR_LATCH_SOUND] = 1;

    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        char path[1024];
        FILE *f;
        int peak = 0;
        uint32_t total = 0;

        snprintf(path, sizeof path, "%s/%s.wav", out, all[i]->name);
        f = fopen(path, "wb");
        if (!f) {
            fprintf(stderr, "cannot write %s\n", path);
            return 1;
        }
        wav_header(f, 0);
        play(all[i], &m, &assets, f, &peak, &total);
        fseek(f, 0, SEEK_SET);
        wav_header(f, total);
        fclose(f);
        printf("  %-34s %4.2f s  peak %5d\n", path, (double)total / RATE, peak);
    }
    return 0;
}
