/**
 *    Name:         main.c
 *    Description:  sdk/tests/overlay's resident program (#905): loads its three overlays in turn with overlay_load(),
 *                  calls each one's entry, which calls back into this code, and checks what it gives against the
 *                  constants of overlay_test.h; then ALPHA again, read again, ALPHA while it is in, not read, and
 *                  ALPHA after overlay_unload(), read, with one such load made to fail before it (#1059). Each
 *                  load's result and each check's go out through printf over the master's SCI, and on the screen for
 *                  the console's run sheet (sdk/README.md): the back screen blue while it runs, then green when every
 *                  load gave 0 and every check passed, red otherwise. With OVERLAY_TEST_BACKGROUND (#908) every load is
 *                  overlay_load_start()'s, the program counting its frames until overlay_load_poll() ends it, and
 *                  then it loads DELTA, a big one, and what a load does to another and to the program's own reads.
 *    Version:      0.3.0
 *    Created:      21-12-2026
 *    Modified:     26-12-2026 (0.3.0: overlay_unload(), #1059); 21-12-2026 (0.2.0: OVERLAY_TEST_BACKGROUND, #908); 21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <janus.h>

#include <cd-block/read.h>
#include <fs/cd/cdfs.h>
#include <mm/lwram.h>
#include <mm/overlay.h>
#include <mm/overlay_file.h>

#include "overlay_test.h"

// The region and the heaps' starts, the link's (janus.x's copy saturn.cmake writes).
extern uint8_t __janus_overlay_region_start[];
extern uint8_t __janus_overlay_region_end[];
extern uint8_t __lwram_end[];
// Where overlay.c keeps each overlay's file's first sector (saturn.cmake writes it): ALPHA's is changed for one load.
extern fad_t __janus_overlay_fads[];
#define OVERLAY_TEST_ALPHA_INDEX	0
#define OVERLAY_TEST_BETA_INDEX		1
// janus.x's ___end, by its assembler name: libjanus's own headers declare __end their way (kernel/mm/internal.h).
extern uint8_t _program_end[] __asm__ ("___end");

// The bytes the checks ask of the heaps.
#define OVERLAY_TEST_BLOCK		64

// The screen's back colour: blue while the program runs, then green or red, so a photo says which (as saroo_cd's).
#define COLOR_RUNNING			RGB1555(1, 0, 0, 16)
#define COLOR_PASSED			RGB1555(1, 0, 20, 0)
#define COLOR_FAILED			RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR			VDP2_VRAM_ADDR(3, 0x01FFFE)

// The background disc's (#908). DELTA's file is 33 sectors, three at most between two updates, so its load takes 11
// frames at least; and the most frames a load is waited for.
#define DELTA_FRAMES_MIN		11
#define LOAD_FRAMES_MAX			600
// The fields a blocking load of DELTA must take, the control of the count of fields: a program that stops loses some.
#define BLOCK_FIELDS_MIN		2
// The frames of a load in the background before another load drops it, and those the program goes on for after it,
// longer than what was left of the one dropped.
#define DROP_AFTER_FRAMES		6
#define DROPPED_FRAMES			40
// The bytes of the program's own read that are in when an overlay is loaded in its middle.
#define OWN_READ_BYTES			8192

// The screen's rows: one a line, from the first.
static uint32_t _row = 1;
// A load that didn't give 0, or a check that failed: the back screen turns red at the end.
static bool _failed = false;

// A line over the SCI and, if shown, on the screen.
static void
_line(const char *line, bool shown)
{
	printf("%s\n", line);
	if (!shown) {
		return;
	}
	dbgio_printf("\x1b[%lu;1H%s", (unsigned long)_row, line);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	_row++;
}

// The background disc has more lines than the screen: there the first checks, overlay's own, show only if they fail.
#ifdef OVERLAY_TEST_BACKGROUND
static bool _shown = false;
#else
static const bool _shown = true;
#endif

static const uint32_t _alpha[4] = OVERLAY_TEST_ALPHA_TABLE;
static const uint32_t _beta[4] = OVERLAY_TEST_BETA_TABLE;
static const uint32_t _gamma[4] = OVERLAY_TEST_GAMMA_TABLE;

// Not inlined into the overlays' callers: the overlays call this one, in the resident code.
uint32_t __noinline
overlay_test_mix(uint32_t a, uint32_t b)
{
	return (a ^ b) + (b >> 3) + 0x9E3779B9UL;
}

static void
_check(const char *name, bool ok, uint32_t value)
{
	char line[64];

	snprintf(line, sizeof(line), "overlay: %s %s %08lX", name, ok ? "PASS" : "FAIL", (unsigned long)value);
	_line(line, _shown || !ok);
	_failed = _failed || !ok;
}

#ifdef OVERLAY_TEST_BACKGROUND

// The V blanks since the start: the fields that went by.
static volatile uint32_t _fields = 0;

// The last load in the background: the program's frames until it ended and the fields they took, the longest a frame's
// work was, in the FRT's counts, and whether overlay_loaded() gave NULL in all of them. And the fields lost in all the
// loads.
static struct {
	uint32_t frames;
	uint32_t fields;
	uint32_t longest;
	bool none;
} _during;
static uint32_t _lost = 0;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_field_wait(uint32_t field)
{
	while (_fields == field) {
	}
}

// A frame of the program's: its reads', and the overlay's poll, whose value it gives; then the wait for the V blank.
static int
_frame(void)
{
	const uint32_t field = _fields;
	const uint16_t from = cpu_frt_count_get();

	cd_read_update();

	// Before the poll that may end the load.
	const bool none = overlay_loaded() == NULL;
	const int ret = overlay_load_poll();

	const uint32_t took = (uint16_t)(cpu_frt_count_get() - from);

	_during.none = _during.none && none;
	_during.longest = (took > _during.longest) ? took : _during.longest;
	_during.frames++;

	cd_read_idle();
	_field_wait(field);

	return ret;
}

// overlay_load()'s place: the load begun, and the program's frames until it has ended.
static int
_load_background(const char *name)
{
	_field_wait(_fields);

	const uint32_t from = _fields;

	_during.frames = 0;
	_during.longest = 0;
	_during.none = true;

	int ret = overlay_load_start(name, CD_READ_PRIORITY_NORMAL);

	while (ret == OVERLAY_BUSY && _during.frames < LOAD_FRAMES_MAX) {
		ret = _frame();
	}
	_during.fields = _fields - from;
	_lost += _during.fields - _during.frames;

	return ret;
}

#define LOAD(name)			_load_background(name)
#define LOAD_UNKNOWN(name)		overlay_load_start(name, CD_READ_PRIORITY_NORMAL)

#else

#define LOAD(name)			overlay_load(name)
#define LOAD_UNKNOWN(name)		overlay_load(name)

#endif

static int
_load(const char *name)
{
	const int ret = LOAD(name);
	char line[64];

	snprintf(line, sizeof(line), "overlay: load %s %d", name, ret);
	_line(line, true);
	_failed = _failed || (ret != 0);

	return ret;
}

// What an overlay's entry gives at its n-th call since its load, the calls' x summing to sum.
static uint32_t
_expected(const uint32_t table[4], uint32_t count, uint32_t n, uint32_t x, uint32_t sum)
{
	return overlay_test_mix(table[x & 3], ((count + n) << 16) | sum);
}

static bool
_in_region(const void *p)
{
	const uintptr_t address = (uintptr_t)p;

	return (address >= (uintptr_t)__janus_overlay_region_start + OVERLAY_FILE_HEADER_SIZE) &&
	    (address < (uintptr_t)__janus_overlay_region_end);
}

static bool
_loaded(const char *name)
{
	const char *const in = overlay_loaded();

	if (name == NULL) {
		return (in == NULL);
	}

	return (in != NULL) && (strcmp(in, name) == 0);
}

// ALPHA is in and its data is changed: overlay_unload() must have it read again, as the disc has it (#1059).
static void
_reread(void)
{
	overlay_unload();

	const int polled = overlay_load_poll();

	_check("unloaded", _loaded(NULL) && (polled == OVERLAY_ERROR_UNLOADED), (uint32_t)polled);

	// A reread that fails, BETA's file read in ALPHA's place, leaves no overlay in, though ALPHA was.
	const fad_t fad = __janus_overlay_fads[OVERLAY_TEST_ALPHA_INDEX];

	__janus_overlay_fads[OVERLAY_TEST_ALPHA_INDEX] = __janus_overlay_fads[OVERLAY_TEST_BETA_INDEX];
	const int wrong = LOAD("ALPHA");

	__janus_overlay_fads[OVERLAY_TEST_ALPHA_INDEX] = fad;
	_check("reread_failed", _loaded(NULL) && (wrong == OVERLAY_ERROR_HEADER), (uint32_t)wrong);

	if (_load("ALPHA") == 0) {
		const uint32_t got = alpha_run(1);

		_check("reread", _loaded("ALPHA") && (got == _expected(_alpha, OVERLAY_TEST_ALPHA_COUNT, 1, 1, 1)), got);
	}
}

#ifdef OVERLAY_TEST_BACKGROUND

// What the background disc does after overlay's checks, all of them passed.
static void
_background(void)
{
	uint32_t total = 0;
	uint32_t got;
	char line[64];

	for (uint32_t i = 0; i < OVERLAY_TEST_DELTA_WORDS; i++) {
		total += OVERLAY_TEST_DELTA_WORD(i);
	}

	// DELTA in the background: every frame of the program's in its field, in all the loads so far too.
	if (_load("DELTA") == 0) {
		_check("loaded_delta", _loaded("DELTA"), 0);
		got = delta_run(5);
		_check("delta_1", got == overlay_test_mix(total, ((OVERLAY_TEST_DELTA_COUNT + 1) << 16) | 5), got);
	}
	snprintf(line, sizeof(line), "overlay: time DELTA %lu %lu %lu", (unsigned long)_during.frames,
	    (unsigned long)_during.fields,
	    (unsigned long)((uint64_t)_during.longest * 1000 / cpu_frt_count_1ms_get()));
	_line(line, true);
	_check("delta_frames", _during.frames >= DELTA_FRAMES_MIN && _lost == 0, (_during.frames << 16) | _lost);
	_check("delta_none", _during.none, 0);

	// The control: the same load with the program stopped, whose fields the count must see go by.
	int ret = overlay_load("BETA");

	_field_wait(_fields);
	uint32_t from = _fields;

	ret = (ret == 0) ? overlay_load("DELTA") : ret;
	from = _fields - from;
	_check("block_fields", ret == 0 && from >= BLOCK_FIELDS_MIN, from);

	// A load in the background dropped by a blocking one: nothing of DELTA's may come over ALPHA afterwards.
	ret = overlay_load("BETA");
	bool ok = ret == 0 && overlay_load_start("DELTA", CD_READ_PRIORITY_NORMAL) == OVERLAY_BUSY;

	for (uint32_t i = 0; i < DROP_AFTER_FRAMES; i++) {
		ok = _frame() == OVERLAY_BUSY && ok;
	}
	ok = overlay_load("ALPHA") == 0 && ok;
	for (uint32_t i = 0; i < DROPPED_FRAMES; i++) {
		ok = _frame() == 0 && _loaded("ALPHA") && ok;
	}
	got = _loaded("ALPHA") ? alpha_run(1) : 0;
	_check("dropped", ok && got == _expected(_alpha, OVERLAY_TEST_ALPHA_COUNT, 1, 1, 1), got);

	// One dropped by overlay_unload(): the poll never says 0 again, and nothing is in the region (#1059).
	overlay_unload();
	ok = overlay_load_start("DELTA", CD_READ_PRIORITY_NORMAL) == OVERLAY_BUSY;
	for (uint32_t i = 0; i < DROP_AFTER_FRAMES; i++) {
		ok = _frame() == OVERLAY_BUSY && ok;
	}
	overlay_unload();
	for (uint32_t i = 0; i < DROPPED_FRAMES; i++) {
		ok = _frame() == OVERLAY_ERROR_UNLOADED && _loaded(NULL) && !cd_read_busy() && ok;
	}
	_check("unload_drops", ok, (uint32_t)overlay_load_poll());

	// A blocking load in the middle of a read of the program's own, DELTA's file into the heap: the read stops for it
	// and goes on, and holds what the region does once DELTA is loaded and nothing of it has run.
	static cd_read_t own;
	cd_read_stats_t stats;
	cdfs_path_entry_t file = { 0 };

	ok = cdfs_path_find("DELTA.OVL", &file) == 0;

	uint8_t *const buffer = malloc(ok ? file.size : OVERLAY_TEST_BLOCK);

	own = (cd_read_t){ .fad = file.starting_fad, .length = file.size, .buffer = buffer };
	ok = ok && buffer != NULL && cd_read_start(&own) == CD_READ_OK;
	for (uint32_t i = 0; ok && i < LOAD_FRAMES_MAX && own.bytes < OWN_READ_BYTES; i++) {
		(void)_frame();
	}
	ok = ok && own.state == CD_READ_STATE_READING && overlay_load("BETA") == 0 && own.state == CD_READ_STATE_READING;
	got = _loaded("BETA") ? beta_run(3) : 0;
	ok = ok && got == _expected(_beta, OVERLAY_TEST_BETA_COUNT, 1, 3, 3);
	for (uint32_t i = 0; ok && i < LOAD_FRAMES_MAX && cd_read_busy(); i++) {
		(void)_frame();
	}
	cd_read_stats_get(&stats);
	ok = ok && own.state == CD_READ_STATE_DONE && stats.yielded != 0 && overlay_load("DELTA") == 0 &&
	    memcmp(buffer, __janus_overlay_region_start, file.size) == 0;
	_check("own_read", ok, stats.yielded);
	free(buffer);
}

#endif

int
main(void)
{
	uint32_t got;

	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set (ST-058-R2, TVSTAT).
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

#ifdef OVERLAY_TEST_BACKGROUND
	// The files found first, so no load of those below waits for the disc's folders.
	const int files = overlay_files_find();

	_check("files_found", files == 0, (uint32_t)files);
#endif

	_check("none_first", _loaded(NULL), 0);
	const int unknown = LOAD_UNKNOWN("NOPE");

	_check("unknown", unknown == OVERLAY_ERROR_UNKNOWN, (uint32_t)unknown);

	_check("addr_alpha", _in_region((const void *)alpha_run), (uint32_t)(uintptr_t)alpha_run);
	_check("addr_beta", _in_region((const void *)beta_run), (uint32_t)(uintptr_t)beta_run);
	_check("addr_gamma", _in_region((const void *)gamma_run), (uint32_t)(uintptr_t)gamma_run);

	// ALPHA: two calls, the second finding what the first left in its .data and .bss.
	if (_load("ALPHA") == 0) {
		_check("loaded_alpha", _loaded("ALPHA"), 0);
		got = alpha_run(1);
		_check("alpha_1", got == _expected(_alpha, OVERLAY_TEST_ALPHA_COUNT, 1, 1, 1), got);
		got = alpha_run(2);
		_check("alpha_2", got == _expected(_alpha, OVERLAY_TEST_ALPHA_COUNT, 2, 2, 3), got);
	} else {
		_check("failed_alpha_none", _loaded(NULL), 0);
	}

	if (_load("BETA") == 0) {
		_check("loaded_beta", _loaded("BETA"), 0);
		got = beta_run(3);
		_check("beta_1", got == _expected(_beta, OVERLAY_TEST_BETA_COUNT, 1, 3, 3), got);
	} else {
		_check("failed_beta_none", _loaded(NULL), 0);
	}

	if (_load("GAMMA") == 0) {
		_check("loaded_gamma", _loaded("GAMMA"), 0);
		got = gamma_run(2);
		_check("gamma_1", got == _expected(_gamma, OVERLAY_TEST_GAMMA_COUNT, 1, 2, 2), got);
	} else {
		_check("failed_gamma_none", _loaded(NULL), 0);
	}

	// ALPHA again: read again from its file, so its .data and .bss are the file's, as at the first load.
	if (_load("ALPHA") == 0) {
		got = alpha_run(1);
		_check("alpha_again", got == _expected(_alpha, OVERLAY_TEST_ALPHA_COUNT, 1, 1, 1), got);

		// ALPHA while it is in: not read, so the call finds what the one before left.
		if (_load("ALPHA") == 0) {
			got = alpha_run(1);
			_check("alpha_kept", got == _expected(_alpha, OVERLAY_TEST_ALPHA_COUNT, 2, 1, 2), got);
			_reread();
		}
	}

	// The heaps start past the region: the one of the work RAM it is in.
	const uint8_t *const high = malloc(OVERLAY_TEST_BLOCK);
	const uint8_t *const low = lwram_malloc(OVERLAY_TEST_BLOCK);

	if ((uintptr_t)__janus_overlay_region_start < HWRAM(0)) {
		_check("heap_after_region", (low != NULL) && ((uintptr_t)low >= (uintptr_t)__janus_overlay_region_end) &&
		    ((uintptr_t)__lwram_end == (uintptr_t)__janus_overlay_region_end), (uint32_t)(uintptr_t)low);
	} else {
		_check("heap_after_region", (high != NULL) && ((uintptr_t)high >= (uintptr_t)__janus_overlay_region_end) &&
		    ((uintptr_t)_program_end == (uintptr_t)__janus_overlay_region_end), (uint32_t)(uintptr_t)high);
	}

#ifdef OVERLAY_TEST_BACKGROUND
	_shown = true;
	if (!_failed) {
		_background();
	}
#endif

	_line("overlay: end", true);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, _failed ? COLOR_FAILED : COLOR_PASSED);

	while (true) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
#ifdef OVERLAY_TEST_BACKGROUND
	vdp_sync_vblank_in_set(_vblank_in, NULL);
#endif
	vdp2_tvmd_display_set();
}
