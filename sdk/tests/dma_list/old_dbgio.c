/**
 *    Name:         old_dbgio.c
 *    Description:  A control of dma_callers (#823): Janus's dbgio VDP2 device with vdp_dma_enqueue's answer taken as
 *                  yes, as its asynchronous flush took it before: the callback added after a refused copy cleared the
 *                  text's dirty state, so it wasn't sent again. Linked instead of the archive's.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

/* The declaration comes first, so the macro below leaves it */
#include <vdp.h>

#define vdp_dma_enqueue(dst, src, len) ((void)vdp_dma_enqueue((dst), (src), (len)), true)
#include "libjanus/kernel/dbgio/devices/vdp2.c"
