/* cr_gallery.h -- the viewer for graphics and sounds (crush --gallery). */
#ifndef CR_GALLERY_H
#define CR_GALLERY_H

#include <stdint.h>
#include "cr_assets.h"
#include "cr_machine.h"

enum cr_view { CR_VIEW_BOARD, CR_VIEW_TILES, CR_VIEW_SPRITES, CR_VIEW_COUNT };

void cr_gallery_build(cr_machine *m, enum cr_view view);
void cr_gallery_render(const cr_machine *m, const cr_assets *a,
                       enum cr_view view, uint32_t *fb);
/* `key` is a lower case character: 1-3 tunes, q-y effects, space silence,
 * v next view. */
void cr_gallery_key(cr_machine *m, enum cr_view *view, int key);

#endif
