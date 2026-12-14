/**
 *    Name:         transfer.c
 *    Description:  SGL's transfer list (#788): slTransferEntry over Janus's frame list (vdp.h's vdp_dma_*), from
 *                  spec/sgl/system.md, "slTransferEntry"
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    SGL's list is a frame's copies that the SCU makes at the next V-blank-in, right after the VDP2 registers. Janus's
 *    frame list is the same thing: what a program queues the SCU copies at the next V-blank-in, after the registers'
 *    commit (vdp_sync.c's V-blank-in handler, after vdp_frame's steps, which put the registers first). libsgl gives it
 *    SGL's room, 20 copies (SGL's choice, an option of Janus's list), and slTransferEntry queues one copy a call, as
 *    given: true while the frame has room, false from the 21st call on and for a count of 0, which writes nothing
 *    (Janus's list refuses a count of 0, which an SCU table takes as its largest).
 *
 *    What differs from SGL's, besides the open call below: Janus's list runs on SCU DMA level 1, SGL's on level 2;
 *    its table is on Janus's heap, not at TransList, whose 240 bytes stay the program's; and Janus waits in the
 *    V-blank-in for the copy's end, where SGL's slSynch doesn't wait for it (system.md, "slSynch doesn't wait for the
 *    copy"). //? A program can't see the level or the table's place; the wait it can, by the time its V-blank-in
 *    work takes: not measured against SGL's.
 */

#include <stdbool.h>
#include <stdint.h>

#include <vdp.h>

#include "include/sl_def.h"
#include "sgl_internal.h"

/* The copies a frame's list takes: 20, the 240 bytes at TransList, 12 a copy (system.md, "The transfer list takes at
 * most 240 bytes at TransList"), whatever the program sets: MaxPolygons, the TV mode, the copies' size and TransList's
 * place didn't move it. */
#define SGL_TRANSFER_ENTRIES	20

void
_sgl_transfer_init(void)
{
	/* Janus's list starts with room for 16 (DMA_QUEUE_REQUESTS_MAX_COUNT) on its heap. //? A heap with no room for
	 * the 20 keeps Janus's 16: SGL's has its room at TransList, so a program can't run out of it there. */
	(void)vdp_dma_capacity_set(SGL_TRANSFER_ENTRIES);

	/* Each copy's write address add value from its destination, the one that arrives whole: 2 bytes on the B-bus, 4
	 * elsewhere (scu_dma_write_stride_get). SGL's table goes on 2 bytes for every entry (D2AD 0101), and on the
	 * console a copy of more than 4 bytes into work RAM-H doesn't arrive whole: the bytes past the fourth land over
	 * the first four (system.md, slTransferEntry, "Counts and addresses are not checked"). Ours is right and libsgl
	 * passes it for now.
	 * //? Sebas's call, still open (#788): whether libsgl keeps SGL's 2 bytes as an SGL exception. If it does, this
	 * //? one line becomes vdp_dma_stride_set(SCU_DMA_STRIDE_2_BYTES), marked "SGL exception:" with what differs. */
	vdp_dma_stride_set(DMA_QUEUE_STRIDE_DESTINATION);
}

bool
slTransferEntry(void *src, void *dst, uint16_t size)
{
	return vdp_dma_xfer_enqueue(dst, src, size);
}
