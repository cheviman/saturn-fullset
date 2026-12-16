/**
 *    Name:         old_text.c
 *    Description:  The control of dma_callers' text checks (#824): liblayer2d's text.c with the room of the frame's
 *                  list given as endless, so text_vdp1_load asks for none before its two loads, as it didn't before:
 *                  the glyphs' copy stayed queued when the palette's was refused. Linked instead of the archive's.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

/* The declarations come first, so the macro below leaves them */
#include <vdp.h>

#define vdp_dma_capacity_get() (0xFFFFFFFFUL)
#include "liblayer2d/text.c"
