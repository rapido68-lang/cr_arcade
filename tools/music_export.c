/* music_export.c -- render every tune and effect to WAV with the translated
 * sound driver.
 *
 * usage: music_export <assets/gfx.dat> <out_dir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cr_assets.h"
#include "cr_platform.h"
#include "cr_sound.h"
#include "cr_system.h"

#define RATE        48000
#define MAX_SECONDS 20          /* tunes and some effects loop for ever */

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

static void tune1(cr_machine *m) { cr_music_start(m, 1); }
static void tune2(cr_machine *m) { cr_music_start(m, 2); }
static void tune3(cr_machine *m) { cr_music_start(m, 3); }

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*start)(cr_machine *); } items[] = {
        {"tune1", tune1}, {"tune2", tune2}, {"tune3", tune3},
        {"sfx_a_81", cr_sfx_a_start_81}, {"sfx_a_82", cr_sfx_a_start_82},
        {"sfx_a_85", cr_sfx_a_start_85}, {"sfx_b_81", cr_sfx_b_start_81},
        {"sfx_b_82", cr_sfx_b_start_82}, {"sfx_c", cr_sfx_c_start},
    };
    static cr_assets assets;
    static cr_machine m;
    const char *out = argc > 2 ? argv[2] : "assets";

    if (cr_assets_load(&assets, argc > 1 ? argv[1] : "assets/gfx.dat"))
        return 1;

    for (size_t i = 0; i < sizeof items / sizeof items[0]; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s.wav", out, items[i].name);
        FILE *f = fopen(path, "wb");
        if (!f) { fprintf(stderr, "cannot write %s\n", path); return 1; }

        cr_wsg wsg;
        cr_wsg_init(&wsg, RATE);
        cr_machine_init(&m, assets.program);
        m.ram.v.game_mode = 1;
        items[i].start(&m);
        wav_header(f, 0);

        uint32_t total = 0;
        double due = 0;
        int quiet = 0, heard = 0, peak = 0;
        while (total < MAX_SECONDS * RATE && quiet < 30) {
            int16_t pcm[1024];
            cr_sound_frame(&m);
            cr_frame_counter_tick(&m);
            due += RATE / CR_FRAME_HZ;
            int n = (int)due;
            due -= n;
            cr_wsg_render(&wsg, &m, &assets, pcm, n);
            for (int k = 0; k < n; k++) {
                put_le(f, (uint16_t)pcm[k], 2);
                if (abs(pcm[k]) > peak) peak = abs(pcm[k]);
            }
            total += (uint32_t)n;

            /* stop half a second after the last request has cleared */
            int busy = m.ram.v.music_req | m.ram.v.sfx_a_req
                     | m.ram.v.sfx_b_req | m.ram.v.sfx_c_req;
            heard |= peak > 0;
            quiet = busy ? 0 : quiet + 1;
        }
        fseek(f, 0, SEEK_SET);
        wav_header(f, total);
        if (fclose(f) != 0 || m.fault) {
            fprintf(stderr, "error while rendering %s\n", path);
            return 1;
        }
        printf("  %-28s %5.2f s  peak %5d%s\n", path, (double)total / RATE, peak,
               heard ? "" : "  (silent)");
    }
    return 0;
}
