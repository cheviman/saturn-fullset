/**
 *    Name:         old_scu_dma.c
 *    Description:  The control of dma_level (#828): Janus's scu_dma.c with scu_dma_level_unused_get as it was before,
 *                  over the library's own flags. The file is linked instead of the archive's, whose every function it
 *                  defines.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

/* The declaration under the old name comes first, so the rename below leaves it */
#include <scu/dma.h>

#define scu_dma_level_unused_get _scu_dma_level_unused_get_fixed
#include "libjanus/scu/scu_dma.c"
#undef scu_dma_level_unused_get

/* cbd0d756's: a level whose flag is idle and whose DSTA bits are set */
scu_dma_level_t
scu_dma_level_unused_get(void)
{
	for (scu_dma_level_t level = 0; level < SCU_DMA_LEVEL_COUNT; level++) {
		if ((_level_state.flags[level] == LEVEL_STATE_IDLING) && (scu_dma_level_busy(level) != 0x00)) {
			return level;
		}
	}

	return -1;
}
