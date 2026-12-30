/**
 *    Name:         old_scu_dma_race.c
 *    Description:  The control of dma_race (#838): Janus's scu_dma.c with scu_dma_transfer as it was at e5ddb5f8, the
 *                  level's registers written and started with interrupts as the caller has them, and race_hold.h's
 *                  hold between the two. The file is linked instead of the archive's, whose every function it defines.
 *    Version:      0.1.1
 *    Created:      16-12-2026
 *    Modified:     30-12-2026 (0.1.1: built with the asserts, as the library is, #1149)
 *    Author:       Sebastian Toyos
 */

/* The library's build keeps its asserts, and its other files call what scu_dma.c defines only with them
 * (__scu_dma_refused, #1149): without it here the archive's scu_dma.c would be linked too */
#undef NDEBUG

/* The declaration under the old name comes first, so the rename below leaves it */
#include <scu/dma.h>

#include "race_hold.h"

#define scu_dma_transfer _scu_dma_transfer_fixed
#include "libjanus/scu/scu_dma.c"
#undef scu_dma_transfer

/* e5ddb5f8's: no wait before and no mask, so a V-blank-in between the registers and the start sets the level up for
 * its own transfer, which the start below then starts again */
void
scu_dma_transfer(scu_dma_level_t level, void *dst, const void *src, size_t len)
{
	const scu_dma_handle_t dma_handle = {
		.dnr = CPU_CACHE_THROUGH | (uintptr_t)src,
		.dnw = (uintptr_t)dst,
		.dnc = len,
		.dnad = SCU_DMA_DNAD_RA | scu_dma_write_stride_get((uintptr_t)dst),
		.dnmd = SCU_DMA_DNMD_RUP | SCU_DMA_DNMD_WUP
	};

	assert(level <= 2);

	scu_dma_config_set(level, SCU_DMA_START_FACTOR_ENABLE, &dma_handle, NULL);
	scu_dma_level_end_set(level, NULL, NULL);
	scu_dma_level_fast_start(level);
}
