/**
 *    Name:         main.c
 *    Description:  Each driver path cut for speed (#931) beside the code it replaced, kept here: that both leave the
 *                  same result over every case, and the cycles of a call of each. The figures are on the screen, for
 *                  the console, and in VDP2 VRAM, for sdk/tests/driver_paths.py.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The result a path must leave is worked out here from the manual, not taken from the old code: the old one is
 *    judged too, so a mistake both share shows. driver_paths_control runs a broken copy in the new one's place, which
 *    every path must catch.
 */

#include <janus.h>

#include "driver_paths_test.h"

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + DRIVER_PATHS_RECORD_OFFSET))
#define THROUGH(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

typedef struct {
	const char *name;
	uint32_t cases;
	uint32_t failed;
	uint32_t old_cycles;
	uint32_t new_cycles;
} path_t;

// ---------- Timing ----------

// Calls timed together: FRC counts a tick each 8 cycles and wraps at 65,536 ticks (SH7604 manual 11.2), so 32 calls of
// up to 16,000 cycles fit.
#define TIMED_CALLS		32
#define CYCLES_PER_TICK		8

static uint32_t
_cycles_get(void (*call)(void))
{
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	// The first call loads the code and the data in the cache, as a game's second call of the frame finds them.
	call();

	const uint16_t start = cpu_frt_count_get();

	for (uint32_t i = 0; i < TIMED_CALLS; i++) {
		call();
	}

	const uint16_t ticks = (uint16_t)(cpu_frt_count_get() - start);

	cpu_intc_mask_set(level);

	return ((uint32_t)ticks * CYCLES_PER_TICK) / TIMED_CALLS;
}

// ---------- cpu_cache_area_purge ----------

// Janus's until 21-12-2026: the same lines, from the cache-through area.
static void __uncached_function
_area_purge_old(void *address, uint32_t len)
{
	if (len == 0) {
		return;
	}

	const uintptr_t first_line = (uintptr_t)address & ~(CPU_CACHE_LINE_SIZE - 1);
	const uintptr_t last_line = ((uintptr_t)address + len - 1) & ~(CPU_CACHE_LINE_SIZE - 1);
	const uint32_t cache_line_count = ((last_line - first_line) / CPU_CACHE_LINE_SIZE) + 1;

	volatile uint32_t *purge_address = (volatile uint32_t *)(CPU_CACHE_PURGE | first_line);

	for (uint32_t line = 0; line < cache_line_count; line++) {
		*purge_address = 0x00000000;

		purge_address += CPU_CACHE_LINE_SIZE / sizeof(uint32_t);
	}
}

#ifdef DRIVER_PATHS_CONTROL
// Broken: libyaul's count, the length rounded up to lines, which misses the last line of an area that doesn't start on
// one (#237)
static void
_area_purge_new(void *address, uint32_t len)
{
	_area_purge_old((void *)((uintptr_t)address & ~(CPU_CACHE_LINE_SIZE - 1)), len);
}
#else
#define _area_purge_new cpu_cache_area_purge
#endif

#define AREA_LINES		14	/* one before the area, and past the longest case's last one */
#define AREA_LEN_MAX		(11 * CPU_CACHE_LINE_SIZE)	/* two turns of four lines, the lines left over, and both */
#define AREA_OLD		0x0D0D0D0D
#define AREA_NEW		0x4E4E4E4E
#define AREA_TIMED_LEN		1024

static uint8_t _area[AREA_TIMED_LEN] __aligned(16);

// Whether a purge of len bytes from offset leaves exactly the lines the area touches out of the cache: each line is
// loaded, changed behind the cache, and read again after the purge.
static bool
_area_case(void (*purge)(void *address, uint32_t len), uint32_t offset, uint32_t len)
{
	uint32_t first[AREA_LINES];
	bool ok = true;

	for (uint32_t line = 0; line < AREA_LINES; line++) {
		*THROUGH(&_area[line * CPU_CACHE_LINE_SIZE]) = AREA_OLD;
	}
	cpu_cache_purge();
	for (uint32_t line = 0; line < AREA_LINES; line++) {
		first[line] = *(volatile uint32_t *)&_area[line * CPU_CACHE_LINE_SIZE];
		*THROUGH(&_area[line * CPU_CACHE_LINE_SIZE]) = AREA_NEW;
	}

	purge(&_area[CPU_CACHE_LINE_SIZE + offset], len);

	for (uint32_t line = 0; line < AREA_LINES; line++) {
		const uint32_t second = *(volatile uint32_t *)&_area[line * CPU_CACHE_LINE_SIZE];
		// The line's bytes against the area's
		const uint32_t start = CPU_CACHE_LINE_SIZE + offset;
		const bool touched = (len != 0) && ((line * CPU_CACHE_LINE_SIZE) < (start + len)) &&
		    (((line + 1) * CPU_CACHE_LINE_SIZE) > start);

		ok = ok && (first[line] == AREA_OLD) && (second == (touched ? AREA_NEW : AREA_OLD));
	}

	return ok;
}

static void
_area_old_timed(void)
{
	_area_purge_old(_area, AREA_TIMED_LEN);
}

static void
_area_new_timed(void)
{
	_area_purge_new(_area, AREA_TIMED_LEN);
}

static void
_area_run(path_t *path)
{
	path->name = "area purge";

	// Nothing else may use the cache between a line's load and its second read
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	for (uint32_t offset = 0; offset < CPU_CACHE_LINE_SIZE; offset++) {
		for (uint32_t len = 0; len <= AREA_LEN_MAX; len++) {
			path->cases++;
			if (!_area_case(_area_purge_old, offset, len) || !_area_case(_area_purge_new, offset, len)) {
				path->failed++;
			}
		}
	}
	cpu_intc_mask_set(level);

	path->old_cycles = _cycles_get(_area_old_timed);
	path->new_cycles = _cycles_get(_area_new_timed);
}

// ---------- The paths ----------

static void (* const _runs[])(path_t *path) = {
	_area_run
};

#define PATHS			(sizeof(_runs) / sizeof(_runs[0]))

void
main(void)
{
	static path_t paths[PATHS];

	cpu_perf_init();
	for (uint32_t i = 0; i < PATHS; i++) {
		_runs[i](&paths[i]);
	}

	// The screen comes after every path: dbgio's flush is a CPU-DMAC transfer, which would share the bus with them
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts("driver_paths 0.1.0 (#931)\n\n");

	RECORD[1] = PATHS;
	for (uint32_t i = 0; i < PATHS; i++) {
		volatile uint32_t * const words = &RECORD[2 + (i * DRIVER_PATHS_WORDS)];

		words[0] = paths[i].cases;
		words[1] = paths[i].failed;
		words[2] = paths[i].old_cycles;
		words[3] = paths[i].new_cycles;
		dbgio_printf("%s: %lu of %lu failed\n  a call: %lu cycles, was %lu\n", paths[i].name,
		    (unsigned long)paths[i].failed, (unsigned long)paths[i].cases, (unsigned long)paths[i].new_cycles,
		    (unsigned long)paths[i].old_cycles);
	}
	RECORD[0] = DRIVER_PATHS_DONE;
	dbgio_puts("\ncomplete! page 1 of 1\n");

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
