/* wsg.c -- Namco 3-voice wavetable generator.
 *
 * Registers (offsets from 5040, one nibble each):
 *   waveform  05, 0A, 0F
 *   frequency 10-14 (20 bit), 16-19 and 1B-1E (upper 16 bits)
 *   volume    15, 1A, 1F
 * Each voice adds its frequency to a 20-bit accumulator at 96 kHz; the top five
 * bits index a 32-sample waveform.
 */
#include "cr_platform.h"

#include <string.h>

void cr_wsg_init(cr_wsg *w, int rate)
{
    memset(w, 0, sizeof *w);
    w->rate = rate;
}

void cr_wsg_render(cr_wsg *w, const cr_machine *m, const cr_assets *a,
                   int16_t *out, int n)
{
    const uint8_t *r = m->wsg;
    uint32_t freq[3];
    int vol[3], wave[3];

    freq[0] = r[0x10] | (r[0x11] << 4) | (r[0x12] << 8) | (r[0x13] << 12)
              | ((uint32_t)r[0x14] << 16);
    for (int v = 1; v < 3; v++) {
        const uint8_t *f = &r[0x11 + v * 5];
        freq[v] = (f[0] << 4) | (f[1] << 8) | (f[2] << 12) | ((uint32_t)f[3] << 16);
    }
    for (int v = 0; v < 3; v++) {
        vol[v] = r[0x15 + v * 5];
        wave[v] = r[0x05 + v * 5] & 7;
    }

    for (int i = 0; i < n; i++) {
        w->remainder += CR_WSG_HZ;
        int ticks = w->remainder / w->rate;
        w->remainder %= w->rate;

        /* average the hardware-rate samples that fall in this output sample */
        int sum = 0;
        for (int t = 0; t < ticks; t++)
            for (int v = 0; v < 3; v++) {
                w->phase[v] = (w->phase[v] + freq[v]) & 0xfffff;
                if (freq[v])
                    sum += (a->waves[wave[v]][w->phase[v] >> 15] - 8) * vol[v];
            }
        int s = (ticks && m->latch[CR_LATCH_SOUND]) ? sum * 80 / ticks : 0;
        out[i] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
    }
}
