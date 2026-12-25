/**
 *    Name:         draw_list_work_host.c
 *    Description:  liblayer2d's draw_list_work_bus.h on the PC (#579): sgl_list.py builds draw_list_work.c with this
 *                  bus in draw_list_work_bus.c's place. A word goes to the test's VDP1 VRAM (_sgl_host_write16,
 *                  replay.c), and the SCU's indirect DMA is its table done at once, each transfer word by word.
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     25-12-2026 (0.2.0: the slave SH-2, whose jobs run in the call that posts them, #1043, #1044)
 *    Author:       Sebastian Toyos
 *
 *    Nothing runs on its own on the PC: the transfer has ended when _draw_list_work_bus_send returns, so the wait
 *    has nothing to wait for. The table isn't marked at its end: the count is given, and the PC's source is a
 *    pointer, whose bit 31 is not the SCU's.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "draw_list_work_bus.h"
#include "draw_list_work_slave.h"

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

// draw_list_work_slave.h: the slave's job runs in the call that asks for it, so the records are drawn as soon as they
// may be; with SGL_LIST_NO_SLAVE none is taken, and the close draws them. The lists have to be the same.
volatile _draw_list_work_shared_t _draw_list_work_shared;
static bool _host_locked;

bool
_draw_list_work_slave_run(void (*run)(void *))
{
#ifdef SGL_LIST_NO_SLAVE
	(void)run;
	return false;
#else
	run(NULL);
	return true;
#endif
}

// One CPU: the lock is free and nothing is waited for, or the code before it is wrong.
void
_draw_list_work_slave_lock(void)
{
	if (_host_locked) {
		abort();
	}
	_host_locked = true;
}

void
_draw_list_work_slave_wait(void)
{
	abort();
}

void
_draw_list_work_slave_unlock(void)
{
	_host_locked = false;
}

void
_draw_list_work_slave_cache_purge(void)
{
}
