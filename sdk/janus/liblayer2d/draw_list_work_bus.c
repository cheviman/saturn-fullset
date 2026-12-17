/**
 *    Name:         draw_list_work_bus.c
 *    Description:  draw_list_work's VDP1 VRAM words and SCU DMA on the Saturn (#579), through Janus's scu/dma.h
 *    Version:      0.1.2
 *    Created:      08-12-2026
 *    Modified:     10-12-2026 (0.1.1: the SCU's level a constant in each case, #624)
 *                  16-12-2026 (0.1.2: started through scu_dma_config_start, masked, #838)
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

// The SCU's DMA levels (SCU User's Manual 2.1, p. 16).
#define _LEVEL_0	0
#define _LEVEL_1	1
#define _LEVEL_2	2

// The transfer started at level.
static inline void __attribute__((always_inline))
_send_at(draw_list_transfer_t *transfers, scu_dma_level_t level)
{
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
	// Started with interrupts masked from the registers to the start (#838): libsgl sends on level 1, where Janus's
	// V-blank-in sets the frame's list up and, coming between the two, replaces the registers, so the list was lost.
	scu_dma_config_start(level, &handle, NULL, NULL);
}

void
_draw_list_work_bus_send(draw_list_transfer_t *transfers, uint32_t count, uint8_t level)
{
	// The table's end is the last transfer's source with SCU_DMA_INDIRECT_TABLE_END (Janus's scu/dma.h).
	transfers[count - 1].source |= SCU_DMA_INDIRECT_TABLE_END;

	// Each of the SCU's three levels as a constant: Janus picks a level's registers and its state by the level, and
	// with a constant that choice is made when compiling; with the level the program gives, scu_dma_config_set and
	// scu_dma_level_wait were calls that chose at each frame's send, 72 cycles of it on the native (#624,
	// sgl_list_cost.py: 1230 to 1158). A level past the three goes to Janus as it is, which asserts.
	switch (level) {
	case _LEVEL_0:
		_send_at(transfers, _LEVEL_0);
		break;
	case _LEVEL_1:
		_send_at(transfers, _LEVEL_1);
		break;
	case _LEVEL_2:
		_send_at(transfers, _LEVEL_2);
		break;
	default:
		_send_at(transfers, level);
		break;
	}
}

void
_draw_list_work_bus_wait(uint8_t level)
{
	scu_dma_level_wait(level);
}
