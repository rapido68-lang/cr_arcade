/* z80.h -- interface of the test-only Z80 interpreter. */
#ifndef Z80_TEST_H
#define Z80_TEST_H

#include <stdbool.h>
#include <stdint.h>

typedef struct z80_t {
    uint8_t  a, f, b, c, d, e, h, l;          /* main register set      */
    uint8_t  a2, f2, b2, c2, d2, e2, h2, l2;  /* alternate register set */
    uint16_t ix, iy, sp, pc, wz;
    uint8_t  i, r, im;
    uint8_t  iff1, iff2, halted;
    bool     nmi_pending;
    void    *ctx;                             /* bus context            */
    int64_t  cycles;
    uint8_t (*mem_rd)(void *, uint16_t);
    void    (*mem_wr)(void *, uint16_t, uint8_t);
    uint8_t (*io_rd)(void *, uint16_t);
    void    (*io_wr)(void *, uint16_t, uint8_t);
} z80_t;

void z80_reset(z80_t *cpu);
void z80_step(z80_t *cpu);
int  z80_exec(z80_t *cpu, int cycles);
void z80_nmi(z80_t *cpu);

#endif
