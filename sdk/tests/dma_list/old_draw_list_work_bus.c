/**
 *    Name:         old_draw_list_work_bus.c
 *    Description:  The control of dma_race's draw_list runs (#838): liblayer2d's draw_list_work_bus.c as it was at
 *                  c5f69093, its level set up and started with interrupts as the caller has them. Linked instead of
 *                  the archive's.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

/* The declaration comes first, so the macro below replaces only the file's call */
#include <scu/dma.h>

/* c5f69093's send: the registers, the end callback and the start, unmasked */
#define scu_dma_config_start(level, handle, callback, work)                                                          \
	(scu_dma_config_set((level), SCU_DMA_START_FACTOR_ENABLE, (handle), NULL),                                     \
	 scu_dma_level_end_set((level), (callback), (work)), scu_dma_level_fast_start(level))

#include "liblayer2d/draw_list_work_bus.c"
