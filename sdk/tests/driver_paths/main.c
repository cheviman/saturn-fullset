/**
 *    Name:         main.c
 *    Description:  Each driver path cut for speed (#931) beside the code it replaced, kept here: that both leave the
 *                  same result over every case, and the cycles of a call of each. The figures are on the screen, for
 *                  the console, and in VDP2 VRAM, for sdk/tests/driver_paths.py.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The result a path must leave is worked out here from the manual, not taken from the old code: the old one is
 *    judged too, so a mistake both share shows. driver_paths_control runs a broken copy in the new one's place, which
 *    every path must catch.
 */

#include <janus.h>

#include <string.h>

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
// FTCSR's OVF: FRC went from H'FFFF to H'0000 (11.2.5)
#define FTCSR_OVF		0x02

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

// ---------- vdp1_env_preamble_populate ----------

// Janus's until 21-12-2026: the tables cleared, then each one's command and vertices set by the helpers.
static void
_preamble_old(vdp1_cmdt_t *cmdts, const vdp1_env_coords_t *coords)
{
	(void)memset(cmdts, 0x00, VDP1_ENV_CMDT_PREAMBLE_COUNT * sizeof(vdp1_cmdt_t));

	vdp1_cmdt_system_clip_coord_set(&cmdts[0]);
	vdp1_cmdt_vtx_system_clip_coord_set(&cmdts[0], coords->system_clip);
	vdp1_cmdt_user_clip_coord_set(&cmdts[1]);
	vdp1_cmdt_vtx_user_clip_coord_set(&cmdts[1], coords->user_clip_ul, coords->user_clip_lr);
	vdp1_cmdt_local_coord_set(&cmdts[2]);
	vdp1_cmdt_vtx_local_coord_set(&cmdts[2], coords->local);
	vdp1_cmdt_end_set(&cmdts[3]);
}

#ifdef DRIVER_PATHS_CONTROL
// Broken: the tables not cleared, so CMDCTRL keeps the jump bits the memory had, and the rest its words (#356)
static void
_preamble_new(vdp1_cmdt_t *cmdts, const vdp1_env_coords_t *coords)
{
	vdp1_cmdt_system_clip_coord_set(&cmdts[0]);
	vdp1_cmdt_vtx_system_clip_coord_set(&cmdts[0], coords->system_clip);
	vdp1_cmdt_user_clip_coord_set(&cmdts[1]);
	vdp1_cmdt_vtx_user_clip_coord_set(&cmdts[1], coords->user_clip_ul, coords->user_clip_lr);
	vdp1_cmdt_local_coord_set(&cmdts[2]);
	vdp1_cmdt_vtx_local_coord_set(&cmdts[2], coords->local);
	vdp1_cmdt_end_set(&cmdts[3]);
}
#else
#define _preamble_new vdp1_env_preamble_populate
#endif

// The words the VDP1 must find, by ST-013-R3: CMDCTRL's code of each command (p. 72) and the words of its vertices,
// XA and YA at 0CH, XC and YC at 14H; every other word 0.
#define CMDT_WORDS		(sizeof(vdp1_cmdt_t) / sizeof(uint16_t))
#define WORD_XA			6
#define WORD_XC			10
#define CTRL_USER_CLIP		0x0008
#define CTRL_SYSTEM_CLIP	0x0009
#define CTRL_LOCAL		0x000A
#define CTRL_END		0x8000

#define PREAMBLE_CASES		256

static vdp1_cmdt_t _cmdts[VDP1_ENV_CMDT_PREAMBLE_COUNT + 1];
static vdp1_env_coords_t _coords;

// xorshift32: the same numbers at every run
static uint32_t
_random_get(void)
{
	static uint32_t state = 0x931;

	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;

	return state;
}

static bool
_preamble_case(void (*populate)(vdp1_cmdt_t *cmdts, const vdp1_env_coords_t *coords))
{
	uint16_t want[VDP1_ENV_CMDT_PREAMBLE_COUNT + 1][CMDT_WORDS] = { { 0 } };
	uint16_t * const words = (uint16_t *)(uintptr_t)_cmdts;
	bool ok = true;

	// What the memory held before: a block of the heap's
	for (uint32_t w = 0; w < sizeof(_cmdts) / sizeof(uint16_t); w++) {
		words[w] = (uint16_t)_random_get();
	}
	_coords.system_clip = (int16_vec2_t){ (int16_t)_random_get(), (int16_t)_random_get() };
	_coords.user_clip_ul = (int16_vec2_t){ (int16_t)_random_get(), (int16_t)_random_get() };
	_coords.user_clip_lr = (int16_vec2_t){ (int16_t)_random_get(), (int16_t)_random_get() };
	_coords.local = (int16_vec2_t){ (int16_t)_random_get(), (int16_t)_random_get() };

	want[0][0] = CTRL_SYSTEM_CLIP;
	want[0][WORD_XC] = (uint16_t)_coords.system_clip.x;
	want[0][WORD_XC + 1] = (uint16_t)_coords.system_clip.y;
	want[1][0] = CTRL_USER_CLIP;
	want[1][WORD_XA] = (uint16_t)_coords.user_clip_ul.x;
	want[1][WORD_XA + 1] = (uint16_t)_coords.user_clip_ul.y;
	want[1][WORD_XC] = (uint16_t)_coords.user_clip_lr.x;
	want[1][WORD_XC + 1] = (uint16_t)_coords.user_clip_lr.y;
	want[2][0] = CTRL_LOCAL;
	want[2][WORD_XA] = (uint16_t)_coords.local.x;
	want[2][WORD_XA + 1] = (uint16_t)_coords.local.y;
	want[3][0] = CTRL_END;
	// The table after the preamble is the program's: untouched
	(void)memcpy(want[VDP1_ENV_CMDT_PREAMBLE_COUNT], &_cmdts[VDP1_ENV_CMDT_PREAMBLE_COUNT], sizeof(vdp1_cmdt_t));

	populate(_cmdts, &_coords);

	for (uint32_t w = 0; w < sizeof(_cmdts) / sizeof(uint16_t); w++) {
		ok = ok && (((volatile uint16_t *)words)[w] == want[w / CMDT_WORDS][w % CMDT_WORDS]);
	}

	return ok;
}

static void
_preamble_old_timed(void)
{
	_preamble_old(_cmdts, &_coords);
}

static void
_preamble_new_timed(void)
{
	_preamble_new(_cmdts, &_coords);
}

static void
_preamble_run(path_t *path)
{
	path->name = "VDP1 preamble";

	for (uint32_t i = 0; i < PREAMBLE_CASES; i++) {
		path->cases++;
		if (!_preamble_case(_preamble_old) || !_preamble_case(_preamble_new)) {
			path->failed++;
		}
	}

	path->old_cycles = _cycles_get(_preamble_old_timed);
	path->new_cycles = _cycles_get(_preamble_new_timed);
}

// ---------- cpu_perf_count_get ----------

// Janus's until 21-12-2026: cpu_frt_count_get's own interrupt mask inside the count's. Its wraps are cpu_perf.c's and
// can't be read from here, so what it gives is judged by FRC alone, and what it costs is the figure.
static volatile uint32_t _wraps_old[2] __uncached;

static uint32_t __noinline
_count_old(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	const uint8_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	uint32_t wraps = _wraps_old[cpu_dual_executor_get()];
	uint16_t count = cpu_frt_count_get();

	if ((cpu_ioregs->ftcsr & FTCSR_OVF) != 0) {
		count = cpu_frt_count_get();
		wraps++;
	}

	cpu_intc_mask_set(sr_mask);

	return (wraps << 16) | count;
}

#ifdef DRIVER_PATHS_CONTROL
// Broken: a wrap whose interrupt hasn't come yet isn't counted
static uint32_t __noinline
_count_new(void)
{
	return cpu_perf_count_get() - (((((volatile cpu_ioregs_t *)CPU_IOREG_BASE)->ftcsr & FTCSR_OVF) != 0) ? 0x10000 : 0);
}
#else
#define _count_new cpu_perf_count_get
#endif

#define COUNT_CASES		64
#define COUNT_BEFORE_WRAP	0xFFE0	/* FRC as a case starts: 32 ticks, 256 cycles, before its wrap */
#define COUNT_READS		64	/* reads in a case, more than what is left to the wrap */
#define COUNT_STEP_MAX		64	/* ticks two reads in a row are apart at most, compares and all */

// Reads one after another across a wrap of FRC, with the interrupts masked, so that the wrap stays pending, or not:
// each read is past the one before it by a few ticks, and the last ones have the wrap in.
static bool
_count_case(bool masked)
{
	const uint8_t level = cpu_intc_mask_get();
	bool ok = true;

	cpu_intc_mask_set(15);
	cpu_frt_count_set(COUNT_BEFORE_WRAP);

	const uint32_t first = _count_new();
	uint32_t last = first;

	if (!masked) {
		cpu_intc_mask_set(0);
	}
	for (uint32_t i = 0; i < COUNT_READS; i++) {
		const uint32_t now = _count_new();

		ok = ok && ((now - last) <= COUNT_STEP_MAX);
		last = now;
	}
	ok = ok && ((last >> 16) == ((first >> 16) + 1));
	// Its interrupt comes here if it hasn't
	cpu_intc_mask_set(0);
	ok = ok && ((_count_new() >> 16) == ((first >> 16) + 1));
	cpu_intc_mask_set(level);

	return ok;
}

static void
_count_old_timed(void)
{
	(void)_count_old();
}

static void
_count_new_timed(void)
{
	(void)_count_new();
}

static void
_count_run(path_t *path)
{
	path->name = "perf count";

	for (uint32_t i = 0; i < COUNT_CASES; i++) {
		path->cases++;
		if (!_count_case((i & 1) != 0)) {
			path->failed++;
		}
	}

	path->old_cycles = _cycles_get(_count_old_timed);
	path->new_cycles = _cycles_get(_count_new_timed);
}

// ---------- The paths ----------

static void (* const _runs[])(path_t *path) = {
	_area_run,
	_preamble_run,
	_count_run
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
	dbgio_puts("driver_paths 0.2.0 (#931)\n\n");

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
