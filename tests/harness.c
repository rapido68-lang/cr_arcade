#include "harness.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t visited[CR_ROM_SIZE];

/* address bit 15 is not decoded on the board */
static uint8_t bus_read(void *ctx, uint16_t a)  { return cr_read(ctx, a & 0x7fff); }
static void bus_write(void *ctx, uint16_t a, uint8_t v) { cr_write(ctx, a & 0x7fff, v); }

void cpu_init(z80_t *z, cr_machine *m)
{
    memset(z, 0, sizeof *z);
    z->ctx = m;
    z->mem_rd = bus_read;
    z->mem_wr = bus_write;
    z80_reset(z);
    z->sp = STACK_TOP;
}

void cpu_push(z80_t *z, uint16_t value)
{
    z->sp -= 2;
    z->mem_wr(z->ctx, z->sp, value & 0xff);
    z->mem_wr(z->ctx, z->sp + 1, value >> 8);
}

void (*cpu_trace)(z80_t *z);

/* Lowest address the original's stack has reached: normally just under 4F80,
 * a little lower when an interrupt arrives deep inside a level change. */
static uint16_t stack_floor = 0x4f80;

/* "ld a,r" instructions: fed from the same sequence the C code uses */
static int reads_refresh(uint16_t pc)
{
    return pc == 0x08a7 || pc == 0x08d4 || pc == 0x12e0 || pc == 0x3b52;
}

/* Clock cycles the original has spent inside the dissolve, interrupts apart:
 * one interrupt is delivered each time they fill a video frame. */
#define T_PER_FRAME (50688 - 8314)

static int in_dissolve(uint16_t pc)
{
    return (pc >= 0x12cd && pc <= 0x1326) || (pc >= 0x1d40 && pc <= 0x1d46);
}

long dissolve_frames;

uint16_t cpu_run(z80_t *z, uint16_t stop1, uint16_t stop2)
{
    uint16_t from = z->pc;
    int dissolving = 0;
    long spent = 0;

    for (long n = 0;; n++) {
        if (n > 40000000 || z->pc >= CR_ROM_SIZE) {
            fprintf(stderr, "oracle: code from %04X ran away (pc=%04X, "
                    "waiting for %04X)\n", from, z->pc, stop1);
            exit(2);
        }
        cr_machine *m = z->ctx;

        /* Places where the original keeps running while video interrupts
         * arrive: deliver them at the points where the C code asks for one. */
        if ((z->pc == 0x2f89 || z->pc == 0x11d8)          /* waiting */
            && m->ram.v.frame_lo != z->b) {
            cpu_push(z, z->pc);
            z->pc = 0x0038;
        } else if (dissolving && spent >= T_PER_FRAME) {
            spent -= T_PER_FRAME;
            dissolve_frames++;
            cpu_push(z, z->pc);
            z->pc = 0x0038;
        }
        if (z->pc == 0x12c6) {
            dissolving = 1;
            spent = 0;
        } else if (z->pc == 0x12d7) {
            dissolving = 0;
        }
        if (reads_refresh(z->pc))
            z->r = cr_random(m);
        if (cpu_trace)
            cpu_trace(z);
        visited[z->pc] = 1;
        int counted = dissolving && in_dissolve(z->pc);
        int64_t before = z->cycles;
        z80_step(z);
        if (counted)
            spent += (long)(z->cycles - before);
        if (z->sp < stack_floor && z->sp >= 0x4f60)
            stack_floor = z->sp;
        if (z->pc == stop1 || z->pc == stop2)
            return z->pc;
    }
}

static regs run_call(cr_machine *m, uint16_t addr, uint16_t ret_slot,
                     uint16_t stop, regs r)
{
    z80_t z;

    cpu_init(&z, m);
    z.a = r.a;
    z.b = r.bc >> 8;
    z.c = r.c ? r.c : r.bc & 0xff;
    z.d = r.de >> 8; z.e = r.de & 0xff;
    z.h = r.hl >> 8; z.l = r.hl & 0xff;
    cpu_push(&z, ret_slot);
    z.pc = addr;
    cpu_run(&z, stop, stop);
    return (regs){.a = z.a, .f = z.f, .bc = (uint16_t)(z.b << 8 | z.c),
                  .de = (uint16_t)(z.d << 8 | z.e),
                  .hl = (uint16_t)(z.h << 8 | z.l)};
}

void z80_call_until(cr_machine *m, uint16_t addr, uint16_t ret_slot,
                    uint16_t stop, regs r)
{
    run_call(m, addr, ret_slot, stop, r);
}

regs z80_call(cr_machine *m, uint16_t addr, regs r)
{
    return run_call(m, addr, SENTINEL, SENTINEL, r);
}

void call0(cr_machine *m, uint16_t addr)
{
    z80_call(m, addr, (regs){0});
}

int compare(const cr_machine *c, const cr_machine *z, const char *what, long step)
{
    int bad = 0;

    for (int a = 0x4000; a < 0x5000 && bad < 8; a++) {
        if (a >= stack_floor && a < STACK_TOP)
            continue;
        uint8_t x = cr_read(c, (uint16_t)a), y = cr_read(z, (uint16_t)a);
        if (x != y) {
            printf("FAIL %s step %ld: [%04X] C=%02X original=%02X\n",
                   what, step, a, x, y);
            bad++;
        }
    }
    for (int i = 0; i < 0x20; i++)
        if (c->wsg[i] != z->wsg[i] && bad++ < 8)
            printf("FAIL %s step %ld: [%04X] C=%X original=%X\n",
                   what, step, 0x5040 + i, c->wsg[i], z->wsg[i]);
    for (int i = 0; i < 8; i++)
        if (c->latch[i] != z->latch[i] && bad++ < 8)
            printf("FAIL %s step %ld: latch %d C=%X original=%X\n",
                   what, step, i, c->latch[i], z->latch[i]);
    for (int i = 0; i < 0x10; i++)
        if (c->spr_xy[i] != z->spr_xy[i] && bad++ < 8)
            printf("FAIL %s step %ld: [%04X] C=%02X original=%02X\n",
                   what, step, 0x5060 + i, c->spr_xy[i], z->spr_xy[i]);
    if (c->rng != z->rng && bad++ < 8)
        printf("FAIL %s step %ld: random numbers consumed differ\n", what, step);
    return bad != 0;
}

uint32_t rnd(void)
{
    static uint32_t seed = 0x1234567;

    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return seed;
}
