/**
 *    Name:         draw_list_work_bus.c
 *    Description:  draw_list_work's VDP1 VRAM words and SCU DMA on the Saturn (#579), through Janus's scu/dma.h
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdint.h>

#include <scu/dma.h>
#include <scu/map.h>

#include "draw_list_work_bus.h"

_Static_assert(DRAW_LIST_WORK_VDP1_VRAM == VDP1_VRAM(0), "draw_list_work's VDP1 VRAM is not Janus's");
_Static_assert(sizeof(draw_list_transfer_t) == sizeof(scu_dma_xfer_t), "a transfer is not an entry of the SCU's table");
_Static_assert(offsetof(draw_list_transfer_t, bytes) == offsetof(scu_dma_xfer_t, len), "the bytes are not len");
_Static_assert(offsetof(draw_list_transfer_t, destination) == offsetof(scu_dma_xfer_t, dst), "nor the destination dst");
_Static_assert(offsetof(draw_list_transfer_t, source) == offsetof(scu_dma_xfer_t, src), "nor the source src");

uint32_t
_draw_list_work_bus_address(const uint16_t *table)
{
	return (uint32_t)(uintptr_t)table;
}

void
_draw_list_work_bus_write16(uint32_t address, uint16_t value)
{
	*(volatile uint16_t *)address = value;
}

void
_draw_list_work_bus_send(draw_list_transfer_t *transfers, uint32_t count, uint8_t level)
{
	// The table's end is the last transfer's source with SCU_DMA_INDIRECT_TABLE_END (Janus's scu/dma.h).
	transfers[count - 1].source |= SCU_DMA_INDIRECT_TABLE_END;

	// VDP1 VRAM is on the B-bus, written a word at a time: the write address adds 2 a word (SCU_DMA_STRIDE_2_BYTES),
	// and the table's address is kept (SCU_DMA_UPDATE_NONE), as measured on the native (#509).
	const scu_dma_level_cfg_t cfg = {
		.mode = SCU_DMA_MODE_INDIRECT,
		.xfer.indirect = (scu_dma_xfer_t *)(uintptr_t)transfers,
		.space = SCU_DMA_SPACE_BUS_B,
		.stride = SCU_DMA_STRIDE_2_BYTES,
		.update = SCU_DMA_UPDATE_NONE
	};
	scu_dma_handle_t handle = { 0 };

	scu_dma_config_buffer(&handle, &cfg);
	scu_dma_config_set(level, SCU_DMA_START_FACTOR_ENABLE, &handle, NULL);
	scu_dma_level_end_set(level, NULL, NULL);
	scu_dma_level_fast_start(level);
}

void
_draw_list_work_bus_wait(uint8_t level)
{
	scu_dma_level_wait(level);
}
