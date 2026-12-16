/**
 *    Name:         old_window.c
 *    Description:  A control of dma_callers (#823): liblayer2d's window.c with vdp_dma_enqueue's answer taken as yes,
 *                  as window_lines_sync took it before: a refused table was forgotten. Linked instead of the
 *                  archive's.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

/* The declaration comes first, so the macro below leaves it */
#include <vdp.h>

#define vdp_dma_enqueue(dst, src, len) ((void)vdp_dma_enqueue((dst), (src), (len)), true)
#include "liblayer2d/window.c"
