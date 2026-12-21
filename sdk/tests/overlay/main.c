/**
 *    Name:         main.c
 *    Description:  sdk/tests/overlay's resident program (#905): loads its three overlays in turn with overlay_load(),
 *                  calls each one's entry, which calls back into this code, and checks what it gives against the
 *                  constants of overlay_test.h; then ALPHA again, read again, and ALPHA while it is in, not read. Each
 *                  load's result and each check's go out through printf over the master's SCI, and on the screen for
 *                  the console's run sheet (sdk/README.md): the back screen blue while it runs, then green when every
 *                  load gave 0 and every check passed, red otherwise.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <janus.h>

#include <mm/lwram.h>
#include <mm/overlay.h>
#include <mm/overlay_file.h>

#include "overlay_test.h"

// The region and the heaps' starts, the link's (janus.x's copy saturn.cmake writes).
extern uint8_t __janus_overlay_region_start[];
extern uint8_t __janus_overlay_region_end[];
extern uint8_t __lwram_end[];
// janus.x's ___end, by its assembler name: libjanus's own headers declare __end their way (kernel/mm/internal.h).
extern uint8_t _program_end[] __asm__ ("___end");

// The bytes the checks ask of the heaps.
#define OVERLAY_TEST_BLOCK		64

// The screen's back colour: blue while the program runs, then green or red, so a photo says which (as saroo_cd's).
#define COLOR_RUNNING			RGB1555(1, 0, 0, 16)
#define COLOR_PASSED			RGB1555(1, 0, 20, 0)
#define COLOR_FAILED			RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR			VDP2_VRAM_ADDR(3, 0x01FFFE)

// The screen's rows: one a line, from the first.
static uint32_t _row = 1;
// A load that didn't give 0, or a check that failed: the back screen turns red at the end.
static bool _failed = false;

// A line over the SCI and on the screen.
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

	_check("none_first", _loaded(NULL), 0);
	const int unknown = overlay_load("NOPE");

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
	vdp2_tvmd_display_set();
}
