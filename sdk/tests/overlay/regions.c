/**
 *    Name:         regions.c
 *    Description:  sdk/tests/overlay's program with several overlay regions (#1119): ALPHA and BETA take turns in ZONES,
 *                  in high work RAM, GAMMA and DELTA in STAGE, in low work RAM, and NEAR, in a third region right after
 *                  ZONES, calls ALPHA. It changes the overlay of one region and finds the other's code and data as they
 *                  were, both ways, with loads that stop the program and with loads in the background, and uses what an
 *                  overlay leaves of its region as memory. Each check's line goes out over the master's SCI and the
 *                  screen, as main.c's. With OVERLAY_TEST_ONE_REGION the same program has the four overlays in one
 *                  region: the control, whose checks that need two overlays in must fail.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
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
#include <mm/lwram.h>
#include <mm/overlay.h>
#include <mm/overlay_file.h>

#include "overlay_test.h"

#define ZONES				"ZONES"
#ifdef OVERLAY_TEST_ONE_REGION
#define STAGE				ZONES
#else
#define STAGE				"STAGE"
#define NEXT				"NEXT"

// NEXT's overlay: alpha_run(x) + 1, a call from an overlay of one region into one of another.
extern uint32_t near_run(uint32_t x);

// The link's own symbols of the regions, against which the loader's answers are checked.
extern uint8_t __janus_overlay_region_start[];
extern uint8_t __janus_overlay_region_ZONES_start[];
extern uint8_t __janus_overlay_region_ZONES_end[];
extern uint8_t __janus_overlay_region_STAGE_start[];
extern uint8_t __janus_overlay_region_STAGE_end[];
extern uint8_t __janus_overlay_region_NEXT_start[];
extern uint8_t __janus_overlay_region_NEXT_end[];
#endif

// The screen's back colour, as main.c's: blue while the program runs, then green or red.
#define COLOR_RUNNING			RGB1555(1, 0, 0, 16)
#define COLOR_PASSED			RGB1555(1, 0, 20, 0)
#define COLOR_FAILED			RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR			VDP2_VRAM_ADDR(3, 0x01FFFE)

// The most frames a load in the background is waited for, and the fewest DELTA's takes: 33 sectors, three at most
// between two updates.
#define LOAD_FRAMES_MAX			600
#define DELTA_FRAMES_MIN		11
// What the program writes in the room an overlay leaves.
#define ROOM_BYTE			0x5A
#define HEAP_BLOCK			64

static const uint32_t _alpha[4] = OVERLAY_TEST_ALPHA_TABLE;
static const uint32_t _beta[4] = OVERLAY_TEST_BETA_TABLE;
static const uint32_t _gamma[4] = OVERLAY_TEST_GAMMA_TABLE;
static uint32_t _delta_total;

static uint32_t _row = 1;
static bool _failed = false;
static volatile uint32_t _fields = 0;

uint32_t __noinline
overlay_test_mix(uint32_t a, uint32_t b)
{
	return (a ^ b) + (b >> 3) + 0x9E3779B9UL;
}

static void
_line(const char *line)
{
	printf("%s\n", line);
	dbgio_printf("\x1b[%lu;1H%s", (unsigned long)_row, line);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	_row++;
}

static void
_check(const char *name, bool ok, uint32_t value)
{
	char line[64];

	snprintf(line, sizeof(line), "overlay: %s %s %08lX", name, ok ? "PASS" : "FAIL", (unsigned long)value);
	_line(line);
	_failed = _failed || !ok;
}

static int
_load(const char *name)
{
	const int ret = overlay_load(name);
	char line[64];

	snprintf(line, sizeof(line), "overlay: load %s %d", name, ret);
	_line(line);
	_failed = _failed || (ret != 0);

	return ret;
}

static bool
_in(const char *region, const char *name)
{
	const char *const in = overlay_region_loaded(region);

	return (name == NULL) ? (in == NULL) : ((in != NULL) && (strcmp(in, name) == 0));
}

// An overlay's entry, called only if the overlay is in: in the control it may not be, and the call would run another's
// code. Whether it gives what its n-th call since its load must, the calls' x summing to sum.
static bool
_call(const char *region, const char *name, uint32_t (*run)(uint32_t), uint32_t word, uint32_t count, uint32_t n,
    uint32_t x, uint32_t sum, uint32_t *got)
{
	*got = 0;
	if (!_in(region, name)) {
		return false;
	}
	*got = run(x);

	return *got == overlay_test_mix(word, ((count + n) << 16) | sum);
}

#define ALPHA(n, x, sum, got)	\
	_call(ZONES, "ALPHA", alpha_run, _alpha[(x) & 3], OVERLAY_TEST_ALPHA_COUNT, n, x, sum, got)
#define BETA(n, x, sum, got)	\
	_call(ZONES, "BETA", beta_run, _beta[(x) & 3], OVERLAY_TEST_BETA_COUNT, n, x, sum, got)
#define GAMMA(n, x, sum, got)	\
	_call(STAGE, "GAMMA", gamma_run, _gamma[(x) & 3], OVERLAY_TEST_GAMMA_COUNT, n, x, sum, got)
#define DELTA(n, x, sum, got)	\
	_call(STAGE, "DELTA", delta_run, _delta_total, OVERLAY_TEST_DELTA_COUNT, n, x, sum, got)

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

// A frame's end: the reads' idle and the wait for the V blank.
static void
_frame_end(void)
{
	const uint32_t field = _fields;

	cd_read_idle();
	while (_fields == field) {
	}
}

// The overlay of one region changed with the program stopped, both ways: the other's goes on from where it was.
static void
_blocking(void)
{
	uint32_t got;

	(void)_load("ALPHA");
	(void)_load("GAMMA");
	_check("both_in", _in(ZONES, "ALPHA") && _in(STAGE, "GAMMA"), 0);
	bool ok = ALPHA(1, 1, 1, &got);

	_check("alpha_1", ok, got);
	ok = GAMMA(1, 2, 2, &got);
	_check("gamma_1", ok, got);

	(void)_load("BETA");
	ok = BETA(1, 3, 3, &got);
	_check("beta_1", ok, got);
	ok = GAMMA(2, 1, 3, &got);
	_check("low_kept", ok, got);

	(void)_load("DELTA");
	ok = DELTA(1, 5, 5, &got);
	_check("delta_1", ok, got);
	ok = BETA(2, 1, 4, &got);
	_check("high_kept", ok, got);
}

// The same in the background: the other region's overlay runs in every frame of the load. Then a load in each region at
// once, and one in the background that a blocking one in the other region doesn't drop.
static void
_background(void)
{
	uint32_t got = 0;
	uint32_t frames = 0;

	// BETA is in ZONES with two calls, and DELTA is taken out of STAGE to be read again.
	bool ok = overlay_region_unload(STAGE) == 0 && _in(STAGE, NULL) && _in(ZONES, "BETA") &&
	    overlay_region_load_poll(STAGE) == OVERLAY_ERROR_UNLOADED && overlay_region_load_poll(ZONES) == 0;

	_check("unload_one", ok, 0);

	uint32_t sum = 4;
	int low = overlay_load_start("DELTA", CD_READ_PRIORITY_NORMAL);

	ok = low == OVERLAY_BUSY;
	while (low == OVERLAY_BUSY && frames < LOAD_FRAMES_MAX) {
		cd_read_update();
		frames++;
		sum += 1;
		ok = _in(STAGE, NULL) && BETA(2 + frames, 1, sum, &got) && ok;
		low = overlay_region_load_poll(STAGE);
		_frame_end();
	}
	_check("low_behind_high", ok && low == 0 && frames >= DELTA_FRAMES_MIN, frames);
	ok = DELTA(1, 2, 2, &got);
	_check("delta_again", ok, got);

	int high = overlay_load_start("ALPHA", CD_READ_PRIORITY_NORMAL);

	ok = high == OVERLAY_BUSY;
	for (frames = 0; high == OVERLAY_BUSY && frames < LOAD_FRAMES_MAX; frames++) {
		cd_read_update();
		ok = _in(ZONES, NULL) && DELTA(2 + frames, 0, 2, &got) && ok;
		high = overlay_region_load_poll(ZONES);
		_frame_end();
	}
	ok = ok && high == 0 && frames != 0 && ALPHA(1, 1, 1, &got);
	_check("high_behind_low", ok, frames);

	(void)overlay_region_unload(STAGE);
	low = overlay_load_start("DELTA", CD_READ_PRIORITY_NORMAL);
	high = overlay_load_start("BETA", CD_READ_PRIORITY_NORMAL);
	ok = low == OVERLAY_BUSY && high == OVERLAY_BUSY;
	for (frames = 0; (low == OVERLAY_BUSY || high == OVERLAY_BUSY) && frames < LOAD_FRAMES_MAX; frames++) {
		cd_read_update();
		low = overlay_region_load_poll(STAGE);
		high = overlay_region_load_poll(ZONES);
		_frame_end();
	}
	ok = ok && low == 0 && high == 0 && DELTA(1, 1, 1, &got) && BETA(1, 1, 1, &got);
	_check("both_background", ok, frames);

	(void)overlay_region_unload(STAGE);
	ok = overlay_load_start("DELTA", CD_READ_PRIORITY_NORMAL) == OVERLAY_BUSY;
	for (frames = 0; frames < 3; frames++) {
		cd_read_update();
		ok = overlay_region_load_poll(STAGE) == OVERLAY_BUSY && ok;
		_frame_end();
	}
	ok = overlay_load("ALPHA") == 0 && ALPHA(1, 3, 3, &got) && overlay_region_load_poll(STAGE) == OVERLAY_BUSY && ok;
	for (low = OVERLAY_BUSY; low == OVERLAY_BUSY && frames < LOAD_FRAMES_MAX; frames++) {
		cd_read_update();
		low = overlay_region_load_poll(STAGE);
		_frame_end();
	}
	ok = ok && low == 0 && DELTA(1, 1, 1, &got) && ALPHA(2, 1, 4, &got);
	_check("not_dropped", ok, frames);
}

#ifndef OVERLAY_TEST_ONE_REGION

static bool
_between(const void *p, const uint8_t *start, const uint8_t *end)
{
	const uintptr_t address = (uintptr_t)p;

	return (address >= (uintptr_t)start + OVERLAY_FILE_HEADER_SIZE) && (address < (uintptr_t)end);
}

static bool
_filled(const uint8_t *from, const uint8_t *to)
{
	while (from < to) {
		if (*from++ != ROOM_BYTE) {
			return false;
		}
	}

	return true;
}

// Where each region is, and what the calls say of one that isn't.
static void
_places(void)
{
	uint32_t size = 1;

	_check("addresses", _between((const void *)alpha_run, __janus_overlay_region_ZONES_start,
	    __janus_overlay_region_ZONES_end) &&
	    _between((const void *)beta_run, __janus_overlay_region_ZONES_start, __janus_overlay_region_ZONES_end) &&
	    _between((const void *)gamma_run, __janus_overlay_region_STAGE_start, __janus_overlay_region_STAGE_end) &&
	    _between((const void *)delta_run, __janus_overlay_region_STAGE_start, __janus_overlay_region_STAGE_end) &&
	    _between((const void *)near_run, __janus_overlay_region_NEXT_start, __janus_overlay_region_NEXT_end),
	    (uint32_t)(uintptr_t)near_run);
	_check("regions", (uintptr_t)__janus_overlay_region_ZONES_start >= HWRAM(0) &&
	    (uintptr_t)__janus_overlay_region_NEXT_start >= (uintptr_t)__janus_overlay_region_ZONES_end &&
	    (uintptr_t)__janus_overlay_region_STAGE_end < HWRAM(0) &&
	    (uintptr_t)__janus_overlay_region_start == (uintptr_t)__janus_overlay_region_ZONES_start, 0);
	_check("no_region", overlay_region_load_poll("NOPE") == OVERLAY_ERROR_REGION &&
	    overlay_region_unload("NOPE") == OVERLAY_ERROR_REGION && _in("NOPE", NULL) &&
	    overlay_region_rest_get("NOPE", &size) == NULL && size == 0 && overlay_size_get("NOPE") == 0, 0);
}

// NEXT's overlay calls ZONES', which is ALPHA with two calls; and the calls with no name are the first region's.
static void
_between_regions(void)
{
	const uint32_t want = overlay_test_mix(_alpha[2], ((OVERLAY_TEST_ALPHA_COUNT + 3) << 16) | 6) + 1;
	uint32_t got = 0;

	if (_load("NEAR") == 0 && _in(ZONES, "ALPHA")) {
		got = near_run(2);
	}
	_check("near_calls", got == want, got);

	const char *const first = overlay_loaded();

	overlay_unload();
	_check("first_region", first != NULL && strcmp(first, "ALPHA") == 0 && _in(ZONES, NULL) && _in(STAGE, "DELTA") &&
	    _in(NEXT, "NEAR") && overlay_load_poll() == OVERLAY_ERROR_UNLOADED, 0);
}

// The room after an overlay, filled by the program: a load writes its own overlay's bytes and no more.
static void
_room(void)
{
	uint32_t size = 0;
	uint8_t *const end = __janus_overlay_region_STAGE_end;

	(void)overlay_region_unload(STAGE);
	const uint8_t *room = overlay_region_rest_get(STAGE, &size);

	_check("room_whole", room == __janus_overlay_region_STAGE_start && room + size == end, size);

	(void)_load("GAMMA");
	uint8_t *const rest = overlay_region_rest_get(STAGE, &size);
	const uint32_t used = (uint32_t)(rest - __janus_overlay_region_STAGE_start);
	const uint32_t gamma = overlay_size_get("GAMMA");

	_check("room_after", used >= gamma && used < gamma + CPU_CACHE_LINE_SIZE &&
	    ((uintptr_t)rest % CPU_CACHE_LINE_SIZE) == 0 && rest + size == end, used);

	uint32_t got;

	memset(rest, ROOM_BYTE, size);
	bool ok = GAMMA(1, 1, 1, &got);

	_check("room_filled", ok && _filled(rest, end), got);

	// DELTA takes the room's start and leaves the rest of it, said from the load's start on.
	int low = overlay_load_start("DELTA", CD_READ_PRIORITY_NORMAL);
	const uint8_t *const coming = overlay_region_rest_get(STAGE, &size);

	ok = low == OVERLAY_BUSY && coming > rest && coming + size == end;
	for (uint32_t i = 0; low == OVERLAY_BUSY && i < LOAD_FRAMES_MAX; i++) {
		cd_read_update();
		low = overlay_region_load_poll(STAGE);
		_frame_end();
	}
	const uint8_t *const past = __janus_overlay_region_STAGE_start + overlay_size_get("DELTA");

	ok = ok && low == 0 && _filled(past, end) && DELTA(1, 1, 1, &got) &&
	    overlay_region_rest_get(STAGE, &size) == (const void *)coming;
	_check("room_kept", ok, size);
}

// The heaps start past each work RAM's last region.
static void
_heaps(void)
{
	const uint8_t *const high = malloc(HEAP_BLOCK);
	const uint8_t *const low = lwram_malloc(HEAP_BLOCK);

	_check("heaps", high != NULL && low != NULL && high >= __janus_overlay_region_NEXT_end &&
	    low >= __janus_overlay_region_STAGE_end && (uintptr_t)low < HWRAM(0), (uint32_t)(uintptr_t)high);
}

#endif

int
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	for (uint32_t i = 0; i < OVERLAY_TEST_DELTA_WORDS; i++) {
		_delta_total += OVERLAY_TEST_DELTA_WORD(i);
	}

	const int files = overlay_files_find();

	_check("files_found", files == 0, (uint32_t)files);
	_check("none_first", _in(ZONES, NULL) && _in(STAGE, NULL), 0);
#ifndef OVERLAY_TEST_ONE_REGION
	_places();
#endif
	_blocking();
	_background();
#ifndef OVERLAY_TEST_ONE_REGION
	_between_regions();
	_room();
	_heaps();
#endif

	_line("overlay: end");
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
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp2_tvmd_display_set();
}
