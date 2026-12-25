/**
 *    Name:         transfer.c
 *    Description:  SGL's transfer list (#788): slTransferEntry over Janus's frame list (vdp.h's vdp_dma_*), from
 *                  spec/sgl/system.md, "slTransferEntry"
 *    Version:      0.1.3
 *    Created:      14-12-2026
 *    Modified:     24-12-2026 (0.1.3: the list's table is libsgl's own data, not Janus's heap, #1025);
 *                  14-12-2026 (0.1.2: the room is sgl_layout.h's SGL_TRANS_LIST_ENTRIES, one definition with #746)
 *    Author:       Sebastian Toyos
 *
 *    SGL's list is a frame's copies that the SCU makes at the next V-blank-in, right after the VDP2 registers. Janus's
 *    frame list is the same thing: what a program queues the SCU copies at the next V-blank-in, after the registers'
 *    commit (vdp_sync.c's V-blank-in handler, after vdp_frame's steps, which put the registers first). libsgl gives it
 *    SGL's room, 20 copies (SGL's choice, an option of Janus's list), and slTransferEntry queues one copy a call, as
 *    given: true while the frame has room, false from the 21st call on and for a count of 0, which writes nothing
 *    (Janus's list refuses a count of 0, which an SCU table takes as its largest).
 *
 *    What differs from SGL's: Janus's list runs on SCU DMA level 1, SGL's on level 2;
 *    its table is libsgl's own data, not at TransList, whose 240 bytes stay the program's; and Janus waits in the
 *    V-blank-in for the copy's end, where SGL's slSynch doesn't wait for it (system.md, "slSynch doesn't wait for the
 *    copy"). //? A program can't see the level or the table's place; the wait it can, by the time its V-blank-in
 *    work takes: not measured against SGL's.
 */

#include <stdbool.h>
#include <stdint.h>

#include <scu/dma.h>
#include <vdp.h>

#include "include/sl_def.h"
#include "sgl_internal.h"
#include "sgl_layout.h"

/* The copies a frame's list takes are SGL_TRANS_LIST_ENTRIES, the 240 bytes at TransList, 12 a copy (system.md, "The
 * transfer list takes at most 240 bytes at TransList"), whatever the program sets: MaxPolygons, the TV mode, the
 * copies' size and TransList's place didn't move it. */


/* The boundary dma_queue_table_align() gives the 240 bytes: a power of two that holds them */
#define TRANSFER_TABLE_ALIGN		256

static scu_dma_xfer_t _transfer_table[SGL_TRANS_LIST_ENTRIES] __aligned(TRANSFER_TABLE_ALIGN);

_Static_assert(sizeof(_transfer_table) <= TRANSFER_TABLE_ALIGN, "the table fits its boundary");

void
_sgl_transfer_init(void)
{
	/* Janus's list starts with room for 16 (DMA_QUEUE_REQUESTS_MAX_COUNT). The 20 are in no heap, so a program with
	 * no heap left has them too, as SGL's has its room at TransList (#1025) */
	(void)vdp_dma_table_set(_transfer_table, SGL_TRANS_LIST_ENTRIES);

	/* SGL exception: the write address goes on 2 bytes for every copy, as SGL's table does (D2AD 0101, system.md,
	 * slTransferEntry), where Janus's list gives each copy its destination's value (scu_dma_write_stride_get: 2
	 * bytes on the B-bus, 4 elsewhere, SCU User's Manual Table 3.3 and p. 43). They differ only off the B-bus: on
	 * the console a copy of more than 4 bytes into work RAM-H doesn't arrive whole, the bytes past the fourth landing
	 * over the first four (system.md, "Counts and addresses are not checked": 1 to 4 bytes arrive right, 5 to 8
	 * measured, the rest predicted by the same step: each longword written at its address rounded down to 4, the
	 * address going on by 2). Copies into the B-bus (VDP1 VRAM, VDP2 VRAM, color RAM, sound RAM) get the same register
	 * value either way. Kept so a program made for SGL gets what SGL gave it (Sebas, 14-12-2026, #788). //? The A-bus
	 * as the destination is not measured (system.md). */
	vdp_dma_stride_set(SCU_DMA_STRIDE_2_BYTES);
}

bool
slTransferEntry(void *src, void *dst, uint16_t size)
{
	return vdp_dma_xfer_enqueue(dst, src, size);
}
