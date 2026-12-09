/**
 *    Name:         draw_list_work_host.c
 *    Description:  liblayer2d's draw_list_work_bus.h on the PC (#579): sgl_list.py builds draw_list_work.c with this
 *                  bus in draw_list_work_bus.c's place. A word goes to the test's VDP1 VRAM (_sgl_host_write16,
 *                  replay.c), and the SCU's indirect DMA is its table done at once, each transfer word by word.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Nothing runs on its own on the PC: the transfer has ended when _draw_list_work_bus_send returns, so the wait
 *    has nothing to wait for. The table isn't marked at its end: the count is given, and the PC's source is a
 *    pointer, whose bit 31 is not the SCU's.
 */

#include <stdint.h>

#include "draw_list_work_bus.h"

void _sgl_host_write16(uint32_t address, uint16_t value);

// The PC's addresses are wider than a transfer's source: a table's source is its place in a ring of the tables last
// sent, as many as a test's frames send at most.
#define _HOST_SOURCES	65536U

static const uint16_t *_host_sources[_HOST_SOURCES];
static uint32_t _host_source_next;

uint32_t
_draw_list_work_bus_address(const uint16_t *table)
{
	const uint32_t source = _host_source_next;

	_host_sources[source] = table;
	_host_source_next = (source + 1) % _HOST_SOURCES;

	return source;
}

void
_draw_list_work_bus_write16(uint32_t address, uint16_t value)
{
	_sgl_host_write16(address, value);
}

void
_draw_list_work_bus_send(draw_list_transfer_t *transfers, uint32_t count, uint8_t level)
{
	(void)level;

	for (uint32_t k = 0; k < count; k++) {
		const uint16_t * const words = _host_sources[transfers[k].source];

		for (uint32_t w = 0; w < (transfers[k].bytes / sizeof(uint16_t)); w++) {
			_sgl_host_write16(transfers[k].destination + w * (uint32_t)sizeof(uint16_t), words[w]);
		}
	}
}

void
_draw_list_work_bus_wait(uint8_t level)
{
	(void)level;
}
