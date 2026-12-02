/* harness.h -- shared by the differential tests. */
#ifndef CR_TEST_HARNESS_H
#define CR_TEST_HARNESS_H

#include <stdint.h>
#include "cr_machine.h"
#include "z80.h"

#define STACK_TOP 0x4fb0
#define SENTINEL  0xfffe

extern uint8_t visited[CR_ROM_SIZE];    /* original code executed by tests */

typedef struct { uint8_t a, c, f; uint16_t bc, de, hl; } regs;

/* Prepare a CPU that works directly on the machine `m`. */
void cpu_init(z80_t *z, cr_machine *m);
void cpu_push(z80_t *z, uint16_t value);

/* Called before every instruction while set. */
extern void (*cpu_trace)(z80_t *z);

/* Video interrupts delivered to the original during dissolves. */
extern long dissolve_frames;

/* Step until PC is `stop1` or `stop2` (after at least one instruction); returns
 * the address reached. Aborts the test run if the code runs away. */
uint16_t cpu_run(z80_t *z, uint16_t stop1, uint16_t stop2);

/* Call the ROM routine at `addr` until it reaches `stop`. */
void z80_call_until(cr_machine *m, uint16_t addr, uint16_t ret_slot,
                    uint16_t stop, regs r);
/* Call a routine that ends in RET. Returns the registers at exit. */
regs z80_call(cr_machine *m, uint16_t addr, regs r);
void call0(cr_machine *m, uint16_t addr);

/* 0 if both machines hold the same data, ignoring the part of RAM the
 * original has used as stack. */
int compare(const cr_machine *c, const cr_machine *z, const char *what, long step);

uint32_t rnd(void);

#endif
