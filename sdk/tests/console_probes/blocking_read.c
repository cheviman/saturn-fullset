/**
 *    Name:         blocking_read.c
 *    Description:  A blocking read of 512 KB on the console's own drive (#915): its time and how many V-blank-in
 *                  callbacks ran while it waited, with cd_block_sectors_read() and with one fread(). The control reads
 *                  it with the interrupts masked, where no callback may run. The slave keeps the time, with its own
 *                  FRT and from its cache, since the master's clocks need the interrupts one of the reads masks.
 *                  blocking_read_ask reads as Janus did before #963, asking the CD block before every sector.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "probe.h"

#include <stdlib.h>

#ifndef CONTROL
#define CONTROL			0
#endif

#define READ_BYTES		(512 * 1024)
#define READ_PATH		"/READ.BIN"
#define ALL_MASKED		15
// The slave's FRT at 1/128 of its clock: a wrap is 0.31 s, and the slave looks far more often.
#define SLAVE_DIV		CPU_FRT_CLOCK_DIV_128
#define SLAVE_DIV_CYCLES	128
#define CLOCK_HZ		26846587ULL
// What the file holds (CMakeLists.txt): letters, so a word of it is never this.
#define GUARD			0xFFFFFFFFUL
// A field of NTSC, in units of 1/100 of a millisecond.
#define FIELD_HUNDREDTHS	1668

static uint32_t _buffer[READ_BYTES / 4] __aligned(32);
static volatile uint32_t _slave_ticks __uncached;
static volatile uint32_t _callbacks;

static void
_slave_entry(void)
{
	uint16_t before = 0;
	uint32_t ticks = 0;

	cpu_intc_mask_set(ALL_MASKED);
	cpu_frt_init(SLAVE_DIV);
	cpu_frt_count_set(0);
	for (;;) {
		const uint16_t now = cpu_frt_count_get();

		if (now != before) {
			ticks += (uint16_t)(now - before);
			before = now;
			_slave_ticks = ticks;
		}
	}
}

static void
_vblank_in(void *work __unused)
{
	_callbacks++;
}

// One read: its time, the callbacks during it and the fields its time holds. Whether every word came; callbacks gets
// how many ran.
static bool
_read(const char *name, fad_t fad, bool masked, uint32_t *callbacks)
{
	const uint8_t mask = cpu_intc_mask_get();

	for (uint32_t i = 0; i < (READ_BYTES / 4); i++) {
		_buffer[i] = GUARD;
	}
	if (masked) {
		cpu_intc_mask_set(ALL_MASKED);
	}
	_callbacks = 0;

	const uint32_t start = _slave_ticks;
	bool read;

	if (fad != 0) {
		read = cd_block_sectors_read(fad, _buffer, READ_BYTES) == 0;
	} else {
		FILE * const file = fopen(READ_PATH, "rb");

		read = (file != NULL) && (fread(_buffer, 1, READ_BYTES, file) == READ_BYTES);
		if (file != NULL) {
			(void)fclose(file);
		}
	}

	const uint32_t ticks = _slave_ticks - start;

	*callbacks = _callbacks;
	cpu_intc_mask_set(mask);
	for (uint32_t i = 0; i < (READ_BYTES / 4); i++) {
		read = read && (_buffer[i] != GUARD);
	}

	const uint32_t hundredths = ((uint64_t)ticks * SLAVE_DIV_CYCLES * 100000ULL) / CLOCK_HZ;

	probe_line("%s %s %lu ms, blanks %lu of %lu", name, read ? "ok" : "BAD", hundredths / 100, *callbacks,
	    hundredths / FIELD_HUNDREDTHS);
	probe_show();

	return read;
}

int
main(void)
{
	cdfs_path_entry_t entry;
	uint32_t open, closed, callbacks;

#ifdef ASK_EACH
	probe_begin("blocking_read_ask 0.1.0 (#963)");
#else
	probe_begin("blocking_read 0.1.0 (#915)");
#endif
	probe_line("512 KB: its time, V-blank-in callbacks");
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	bool ok = cdfs_path_find(READ_PATH, &entry) == 0;

	if (!ok) {
		probe_line("the file isn't on the disc");
		probe_end(false);
	}
	// The first read of all pays the drive's start and seek: it is said apart
	ok = _read("first ", entry.starting_fad, false, &callbacks) && ok;
	ok = _read("second", entry.starting_fad, false, &open) && ok;
	ok = _read("masked", entry.starting_fad, !CONTROL, &closed) && ok;
	// The control: no callback with the interrupts masked, and some without
	ok = ok && (open != 0) && (closed == 0);
	probe_line("one fread of the same 512 KB:");
	probe_show();
	ok = _read("fread ", 0, false, &callbacks) && ok;
	probe_end(ok);
}

void
user_init(void)
{
	probe_video_init();
}
