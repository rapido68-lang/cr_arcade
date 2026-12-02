#include "cr_machine.h"

#include <string.h>

void cr_machine_init(cr_machine *m, const uint8_t *rom)
{
    memset(m, 0, sizeof *m);
    m->rom = rom;
    m->in0 = 0xef;              /* idle, upright cabinet                  */
    m->in1 = 0x6f;              /* bits 4 and 7 are wired low             */
    m->dsw1 = 0x31;             /* 1 coin 1 credit, 3 lives, easy         */
    m->rng = 0x2545f491;
}

uint8_t cr_random(cr_machine *m)
{
    m->rng ^= m->rng << 13;
    m->rng ^= m->rng >> 17;
    m->rng ^= m->rng << 5;
    return (uint8_t)(m->rng & 0x7f);        /* bit 7 of R stays clear */
}

void cr_write(cr_machine *m, uint16_t a, uint8_t v)
{
    if (a >= 0x4000 && a < 0x4400)      m->vram[a - 0x4000] = v;
    else if (a >= 0x4400 && a < 0x4800) m->cram[a - 0x4400] = v;
    else if (a >= 0x4c00 && a < 0x5000) m->ram.b[a - 0x4c00] = v;
    else if (a >= 0x5000 && a < 0x5008) m->latch[a - 0x5000] = v & 1;
    else if (a >= 0x5040 && a < 0x5060) m->wsg[a - 0x5040] = v & 0x0f;
    else if (a >= 0x5060 && a < 0x5070) m->spr_xy[a - 0x5060] = v;
    /* everything else (ROM, watchdog) ignores writes */
}

uint8_t cr_read(const cr_machine *m, uint16_t a)
{
    if (a < CR_ROM_SIZE)                return m->rom[a];
    if (a >= 0x4000 && a < 0x4400)      return m->vram[a - 0x4000];
    if (a >= 0x4400 && a < 0x4800)      return m->cram[a - 0x4400];
    if (a >= 0x4c00 && a < 0x5000)      return m->ram.b[a - 0x4c00];
    if (a >= 0x5000 && a < 0x5040)      return m->in0;
    if (a >= 0x5040 && a < 0x5080)      return m->in1;
    if (a >= 0x5080 && a < 0x50c0)      return m->dsw1;
    if (a >= 0x50c0 && a < 0x5100)      return 0;       /* nothing there  */
    return 0xff;
}
