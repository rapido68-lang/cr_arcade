#include "cr_system.h"
#include "cr_game.h"

/* 1050: 16-bit frame counter. */
void cr_frame_counter_tick(cr_machine *m)
{
    if (++m->ram.v.frame_lo == 0)
        m->ram.v.frame_hi++;
}

/* 1800: the original Make Trax protection stepped a counter inside a custom
 * chip and mirrored it in RAM. Nothing needs the chip, but other routines still
 * read the RAM copy, so the counter is kept. */
void cr_protection_tick(cr_machine *m)
{
    m->latch[CR_LATCH_PROT] = 1;
    if (++m->ram.v.prot_ticks < 0x3c)
        return;
    m->ram.v.prot_ticks = 0;
    if (++m->ram.v.prot_index < 0x1e)
        return;
    m->ram.v.prot_index = 0;
    m->latch[CR_LATCH_PROT] = 0;
}

/* 31FA: on two particular frames of every 256 it pulses the coin latch and, on
 * the second one, steps the protection counter. */
void cr_sound_protection_hook(cr_machine *m)
{
    uint8_t f = m->ram.v.frame_lo;

    if ((f & 0xfe) != 0xa8)
        return;
    cr_write(m, 0x5007, (uint8_t)~f);
    if (f & 1)
        cr_protection_tick(m);
}

/* The original sometimes runs on, or loops, until video interrupts have come
 * and gone. The front-end gets a chance to show those frames. */
void cr_wait_frame(cr_machine *m)
{
    if (m->wait_frame)
        m->wait_frame(m);
    else
        cr_interrupt(m);
}

/* 2F83 and 11D2: hold until the frame counter has advanced by `n`. */
void cr_wait_ticks(cr_machine *m, uint8_t n)
{
    uint8_t until = (uint8_t)(m->ram.v.frame_lo + n);

    while (m->ram.v.frame_lo != until)
        cr_wait_frame(m);
}
