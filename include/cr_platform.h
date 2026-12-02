/* cr_platform.h -- turns the machine data model into pixels and PCM.
 * No dependency on SDL: any front-end can use these. */
#ifndef CR_PLATFORM_H
#define CR_PLATFORM_H

#include <stdint.h>
#include "cr_assets.h"
#include "cr_machine.h"

#define CR_SCREEN_W 224                 /* upright (portrait) screen     */
#define CR_SCREEN_H 288
#define CR_FRAME_HZ (6144000.0 / (384 * 264))   /* 60.606 Hz            */
#define CR_WSG_HZ   96000

/* Render tiles and hardware sprites to 0xAARRGGBB pixels. */
void cr_video_render(const cr_machine *m, const cr_assets *a,
                     uint32_t fb[CR_SCREEN_W * CR_SCREEN_H]);

/* Powerups of the extra mode, called by cr_video_render: what lies on the
 * board goes between tiles and sprites, effects and indicators on top. */
void cr_power_draw_item(const cr_machine *m, const cr_assets *a,
                        uint32_t *fb);
/* Nonzero if sprite `n` at (sx, sy) was drawn here with another look. */
int  cr_power_draw_sprite(const cr_machine *m, const cr_assets *a,
                          uint32_t *fb, int n, int sx, int sy);
void cr_power_draw_effects(const cr_machine *m, const cr_assets *a,
                           uint32_t *fb);

typedef struct {
    uint32_t phase[3];      /* 20-bit accumulators                       */
    int      rate;          /* output sample rate                        */
    int      remainder;     /* resampling accumulator                    */
} cr_wsg;

void cr_wsg_init(cr_wsg *w, int rate);

/* Synthesize `n` mono samples from the current sound registers. */
void cr_wsg_render(cr_wsg *w, const cr_machine *m, const cr_assets *a,
                   int16_t *out, int n);

#endif
