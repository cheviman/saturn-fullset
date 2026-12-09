/**
 *    Name:         draw_list_work_bus.h
 *    Description:  What draw_list_work.c reaches of the Saturn (#579): VDP1 VRAM's words and the SCU's indirect DMA.
 *                  draw_list_work_bus.c is the Saturn's; a test on the PC links its own (sdk/tests/draw_list_work).
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LAYER2D_DRAW_LIST_WORK_BUS_H_
#define _LAYER2D_DRAW_LIST_WORK_BUS_H_

#include <stdint.h>

#include "draw_list_work.h"

// VDP1 VRAM, through the cache (SCU User's Manual, Figure 1.5, the cache-through area: 25C00000H), where the
// command tables are from its start (ST-013-R3, Command Table, p. 24). draw_list_work_bus.c asserts it is Janus's
// VDP1_VRAM(0).
#define DRAW_LIST_WORK_VDP1_VRAM	0x25C00000UL

// A table's address as the SCU reads it.
uint32_t _draw_list_work_bus_address(const uint16_t *table);

// A word written at a bus address.
void _draw_list_work_bus_write16(uint32_t address, uint16_t value);

// The SCU's indirect DMA at level, of count transfers from transfers: the last one marked as the table's end. It
// runs on its own; _draw_list_work_bus_wait waits for it.
void _draw_list_work_bus_send(draw_list_transfer_t *transfers, uint32_t count, uint8_t level);

// Until the level's DMA has ended.
void _draw_list_work_bus_wait(uint8_t level);

#endif /* !_LAYER2D_DRAW_LIST_WORK_BUS_H_ */
