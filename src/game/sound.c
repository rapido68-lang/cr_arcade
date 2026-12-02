/* sound.c -- translation of the Crush Roller sound driver.
 *
 * Every function names the ROM routine it replaces. Data formats:
 *   stream byte   bits 0-2 duration index, bits 3-7 pitch index; in steps with
 *                 several notes only the first byte supplies the duration
 *   zero byte     a command block (inline Z80 code in the ROM, see command())
 *   envelope      two 4-bit volumes per byte, high nibble first, 0 = end
 */
#include "cr_sound.h"
#include "cr_system.h"

#include <string.h>

enum {
    ROM_MUSIC_INIT = 0x329d,    /* 3 player blocks */
    ROM_ENVELOPES  = 0x3447,    /* pointer table   */
    ROM_DURATIONS  = 0x3488,
    ROM_PITCHES    = 0x3490,
    ROM_SFX_INIT   = 0x34d0,    /* 6 player blocks */
};

static uint16_t stream_get(const cr_machine *m)
{
    return (uint16_t)(m->ram.v.player.stream_lo | (m->ram.v.player.stream_hi << 8));
}

static void stream_set(cr_machine *m, uint16_t a)
{
    m->ram.v.player.stream_lo = (uint8_t)a;
    m->ram.v.player.stream_hi = (uint8_t)(a >> 8);
}

/* ---------------------------------------------------------------- requests */

void cr_music_start(cr_machine *m, int tune)
{
    m->ram.v.music_req = (uint8_t)(0x80 | (tune & 3));
}

void cr_sfx_a_start_81(cr_machine *m) { m->ram.v.sfx_a_req = 0x81; }
void cr_sfx_a_start_85(cr_machine *m) { m->ram.v.sfx_a_req = 0x85; }

void cr_sfx_a_start_82(cr_machine *m)
{
    if (m->ram.v.sfx_a_req == 0)
        m->ram.v.sfx_a_req = 0x82;
}

void cr_sfx_b_start_81(cr_machine *m) { m->ram.v.sfx_b_req = 0x81; }
void cr_sfx_b_stop(cr_machine *m)     { m->ram.v.sfx_b_req = 0; }

void cr_sfx_b_start_82(cr_machine *m)
{
    if (!(m->ram.v.sfx_b_req & 1))
        m->ram.v.sfx_b_req = 0x82;
}

void cr_sfx_c_start(cr_machine *m)
{
    m->ram.v.sfx_a_req = 0;
    m->ram.v.sfx_c_req = 0x81;
}

/* --------------------------------------------------------- stream commands */

static void waves(cr_machine *m, uint16_t reg, uint8_t wave)
{
    cr_write(m, reg, wave);
}
#define WAVE1 0x5045
#define WAVE2 0x504a
#define WAVE3 0x504f

/* A zero byte at `at`: the original jumps into the stream and executes it.
 * Each block ends by pointing the stream somewhere else. */
static void command(cr_machine *m, uint16_t at)
{
    uint16_t next;

    switch (at) {
    case 0x3518:
        waves(m, WAVE3, 0); waves(m, WAVE2, 1); waves(m, WAVE1, 2);
        next = 0x3529; break;
    case 0x357f:                        /* end of tune 1: queue sfx C */
        m->ram.v.music_req = 0;
        m->ram.v.sfx_a_req = 0;
        m->ram.v.sfx_b_req = 0;
        m->ram.v.sfx_c_req = 0x81;
        m->latch[CR_LATCH_SOUND] = 0;
        next = 0x3594; break;
    case 0x3596:
        waves(m, WAVE3, 4); waves(m, WAVE2, 6);
        next = 0x35a2; break;
    case 0x35c2: next = 0x3596; break;
    case 0x35ca:
        waves(m, WAVE1, 6); waves(m, WAVE2, 0);
        next = 0x35d6; break;
    case 0x35e9:
        m->ram.v.player.tempo = 1;
        next = 0x35f0; break;
    case 0x360d:                        /* restart as tune 1, muted */
        m->ram.v.music_req = 0x81;
        m->latch[CR_LATCH_SOUND] = 0;
        next = 0x3617; break;
    case 0x3618:
        waves(m, WAVE2, 1); waves(m, WAVE3, 2);
        next = 0x3624; break;
    case 0x3638:
        m->ram.v.sfx_b_req = 0;
        next = 0x363f; break;
    case 0x3640:
        waves(m, WAVE1, 4); waves(m, WAVE2, 7);
        next = 0x364c; break;
    case 0x3663: next = 0x3640; break;
    case 0x366b:
        waves(m, WAVE2, 1); waves(m, WAVE3, 3);
        next = 0x3677; break;
    case 0x368d: next = 0x366b; break;
    case 0x3694:
        waves(m, WAVE1, 1); waves(m, WAVE2, 3);
        next = 0x36a0; break;
    case 0x36aa:
        waves(m, WAVE1, 7); waves(m, WAVE2, 4);
        next = 0x36b6; break;
    case 0x36cc:
        m->ram.v.sfx_a_req = 0;
        next = 0x36d3; break;
    case 0x36d4:
        waves(m, WAVE1, 7);
        next = 0x36db; break;
    case 0x36f1:
        waves(m, WAVE1, 7);
        next = 0x36f8; break;
    case 0x3714: next = 0x36d4; break;
    case 0x371c:
        waves(m, WAVE1, 1); waves(m, WAVE2, 1);
        next = 0x3728; break;
    case 0x373a:                        /* repeat ten times, then stop */
        if (++m->ram.v.sfx_loop_count != 10) {
            next = 0x371c;
        } else {
            m->ram.v.sfx_loop_count = 0;
            m->ram.v.sfx_a_req = 0;
            next = 0x3753;
        }
        break;
    default:
        m->fault = 1;
        next = at;
        break;
    }
    stream_set(m, next);
}

/* ----------------------------------------------------------------- notes   */

/* 336A: write a 16-bit pitch, times `mult`, as four register nibbles. */
static void store_frequency(uint8_t *dest, int mult, uint16_t pitch)
{
    uint16_t f = (uint16_t)(pitch * mult);
    uint8_t lo = (uint8_t)f, hi = (uint8_t)(f >> 8);

    dest[0] = cr_swap_nibbles(lo);
    dest[1] = hi;
    dest[2] = cr_swap_nibbles(hi);
    dest[3] = 0;
}

/* 3331/333D/334D: each 2-bit field of `route` sends the note to one voice,
 * with the field value as frequency multiplier (0 = voice not used). */
static void play_note(cr_machine *m, uint16_t at, uint8_t route)
{
    uint16_t pitch = cr_rom_word(m, (uint16_t)(ROM_PITCHES + (m->rom[at] >> 3) * 2));
    cr_snd_shadow *s = &m->ram.v.shadow;

    if (route & 3)
        store_frequency(s->v3_freq, route & 3, pitch);
    if ((route >> 2) & 3)
        store_frequency(s->v2_freq, (route >> 2) & 3, pitch);
    if ((route >> 4) & 3)
        store_frequency(&s->v1_freq[1], (route >> 4) & 3, pitch);
}

/* 32D4: read the next step of the stream. */
static void stream_next(cr_machine *m)
{
    cr_snd_player *p = &m->ram.v.player;
    uint16_t at;

    for (;;) {
        p->env_step = 0;
        at = stream_get(m);
        if (at >= CR_ROM_SIZE) { m->fault = 1; return; }
        if (m->rom[at] != 0)
            break;
        command(m, at);
        if (m->fault)
            return;
    }

    /* 3319: duration = table entry times tempo (8-bit wrap-around) */
    p->frames_left = (uint8_t)(m->rom[ROM_DURATIONS + (m->rom[at] & 7)]
                               * (p->tempo ? p->tempo : 256));

    play_note(m, at, p->route[2]);
    if (p->extra_notes != 0) {
        play_note(m, ++at, p->route[1]);
        if (p->extra_notes != 1)
            play_note(m, ++at, p->route[0]);
    }
    stream_set(m, (uint16_t)(at + 1));
}

/* 33BB: volume of one voice for this frame of the note. */
static void envelope_volume(cr_machine *m, uint8_t *envelope, uint8_t step,
                            uint8_t *volume)
{
    uint8_t twice = (uint8_t)(*envelope << 1);
    uint16_t table;
    uint8_t v;

    if (twice == 0 || (*envelope & 0x80))
        return;
    table = cr_rom_word(m, (uint16_t)(ROM_ENVELOPES + (twice & 0x1e)));
    v = cr_read(m, (uint16_t)(table + ((step >> 1) & 0x7f)));
    if (v == 0) {
        *envelope |= 0x80;
        return;
    }
    *volume = (step & 1) ? v : cr_swap_nibbles(v);
}

/* 3387: one frame of the active player. */
static void player_frame(cr_machine *m)
{
    cr_snd_player *p = &m->ram.v.player;
    cr_snd_shadow *s = &m->ram.v.shadow;
    uint8_t step;

    if (p->frames_left-- == 0)
        stream_next(m);

    step = p->env_step++;
    if (step == 0)
        for (int i = 0; i < 3; i++)
            p->envelope[i] &= 0x7f;

    envelope_volume(m, &p->envelope[2], step, &s->v3_vol);
    envelope_volume(m, &p->envelope[1], step, &s->v2_vol);
    envelope_volume(m, &p->envelope[0], step, &s->v1_vol);
}

/* ----------------------------------------------------------------- players */

static void load_player(cr_machine *m, cr_snd_player *dst, uint16_t rom_block)
{
    memcpy(dst, m->rom + rom_block, sizeof *dst);
}

/* 341F/3438: run a sound effect by swapping its state with the active player. */
static void sfx_run(cr_machine *m, uint8_t request, uint16_t init,
                    cr_snd_player *saved)
{
    cr_snd_player tmp;

    if (request & 0x80)
        load_player(m, saved, init);

    tmp = m->ram.v.player; m->ram.v.player = *saved; *saved = tmp;
    player_frame(m);
    tmp = m->ram.v.player; m->ram.v.player = *saved; *saved = tmp;

    m->latch[CR_LATCH_SOUND] = 1;
}

/* 3282: the music has the three voices to itself. */
static void music_frame(cr_machine *m)
{
    uint8_t req = m->ram.v.music_req;
    int block;

    if (!(req & 0x80)) {
        player_frame(m);
        return;
    }
    m->ram.v.music_req = req & 0x7f;
    block = (req & 3) == 1 ? 0 : (req & 3) == 2 ? 1 : 2;
    load_player(m, &m->ram.v.player, (uint16_t)(ROM_MUSIC_INIT + block * 12));
    m->latch[CR_LATCH_SOUND] = 1;
    memset(&m->ram.v.shadow, 0, sizeof m->ram.v.shadow);
}

/* 320D */
void cr_sound_frame(cr_machine *m)
{
    cr_snd_shadow *s = &m->ram.v.shadow;
    uint8_t *a_req = &m->ram.v.sfx_a_req;
    uint8_t *b_req = &m->ram.v.sfx_b_req;
    uint8_t *c_req = &m->ram.v.sfx_c_req;
    uint8_t v;

    cr_sound_protection_hook(m);            /* 31FA */
    if ((m->ram.v.game_mode & 3) == 0)
        return;

    if (m->ram.v.music_req != 0) {
        music_frame(m);
    } else {
        /* silence the voices no active effect can be using */
        if ((*a_req | *c_req) == 0) {
            memset(&s->v1_freq[1], 0, 4);
            s->v1_vol = 0;
        }
        if ((*a_req | *b_req) == 0) {
            memset(s->v2_freq, 0, sizeof s->v2_freq);
            s->v2_vol = 0;
        }
        if (*b_req == 0) {
            memset(s->v3_freq, 0, sizeof s->v3_freq);
            s->v3_vol = 0;
        }

        if ((v = *c_req) != 0) {            /* 3414 */
            *c_req &= 0x7f;
            sfx_run(m, v, ROM_SFX_INIT + 4 * 12, &m->ram.v.sfx_c);
        }
        v = *b_req;
        if (!(v & 1) && v != 0) {           /* 33E1 */
            *b_req &= 0x7f;
            sfx_run(m, v, ROM_SFX_INIT, &m->ram.v.sfx_b);
        }
        v = *a_req;
        if (!(v & 1) && (v & 2)) {          /* 33EC */
            *a_req &= 0x7f;
            sfx_run(m, v, ROM_SFX_INIT + 1 * 12, &m->ram.v.sfx_a);
        }
        v = *b_req;
        if (v & 1) {                        /* 33F7 */
            *b_req &= 0x7f;
            sfx_run(m, v, ROM_SFX_INIT + 2 * 12, &m->ram.v.sfx_b);
        }
        v = *a_req;
        if (v & 1) {                        /* 3402 */
            *a_req &= 0x7f;
            sfx_run(m, v, (v & 4) ? ROM_SFX_INIT + 5 * 12 : ROM_SFX_INIT + 3 * 12,
                    &m->ram.v.sfx_a);
        }
    }

    /* 3308: shadow -> sound chip */
    for (int i = 0; i < 16; i++)
        cr_write(m, (uint16_t)(0x5050 + i), m->ram.b[0x40 + i]);
}
