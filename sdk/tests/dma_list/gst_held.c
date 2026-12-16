/**
 *    Name:         gst_held.c
 *    Description:  libmic3d's gst.c with its transfer's start held over a V-blank-in (#828), so the V-blank-in falls
 *                  between the level's registers and its start every time, as it can by chance. dma_level_held has it
 *                  as gst.c is, the interrupt masked; dma_level_unmasked, its control, without the mask. Linked instead
 *                  of the archive's gst.o.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

/* Every declaration comes first, so the macros below replace only gst.c's calls */
#include <janus.h>

/* scu_dma_transfer (scu_dma.c), its start held from the next V-blank-in to the V-blank's end: TVSTAT's VBLANK, read
 * whether or not the interrupt is taken meanwhile */
static void
_transfer_held(scu_dma_level_t level, void *dst, const void *src, size_t len)
{
	const scu_dma_handle_t handle = {
		.dnr = CPU_CACHE_THROUGH | (uintptr_t)src,
		.dnw = (uintptr_t)dst,
		.dnc = len,
		.dnad = SCU_DMA_DNAD_RA | scu_dma_write_stride_get((uintptr_t)dst),
		.dnmd = SCU_DMA_DNMD_RUP | SCU_DMA_DNMD_WUP
	};

	scu_dma_config_set(level, SCU_DMA_START_FACTOR_ENABLE, &handle, NULL);
	scu_dma_level_end_set(level, NULL, NULL);

	vdp2_tvmd_vblank_out_wait();
	vdp2_tvmd_vblank_in_wait();
	vdp2_tvmd_vblank_out_wait();

	scu_dma_level_fast_start(level);
}

#define scu_dma_transfer _transfer_held

#if defined(DMA_LEVEL_UNMASKED)
#define cpu_intc_mask_set(mask) ((void)(mask))
#endif

#include "libmic3d/gst.c"
