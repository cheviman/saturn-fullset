/**
 *    Name:         mix_main.c
 *    Description:  sdk/tests/overlay's program whose overlays are C or C++ and assembly (#1167): loads MIXA, MIXB, MIXL and
 *                  MIXA again, and checks what each gives against mix_test.h's values: the assembly's table and count, and
 *                  the C or C++ count. Each load's and check's line goes out over the master's SCI and the screen, as main.c's.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <mm/overlay.h>

#include "mix_test.h"

#define COLOR_RUNNING			RGB1555(1, 0, 0, 16)
#define COLOR_PASSED			RGB1555(1, 0, 20, 0)
#define COLOR_FAILED			RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR			VDP2_VRAM_ADDR(3, 0x01FFFE)

static uint32_t _row = 1;
static bool _failed = false;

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

uint32_t
overlay_test_mix(uint32_t a, uint32_t b)
{
	return (a ^ b) + (b >> 3) + 0x9E3779B9UL;
}

// What an overlay's entry gives on its call'th call since its load, the n'th of x.
static uint32_t
_expected(const uint32_t table[4], uint32_t first_count, uint32_t x, uint32_t calls)
{
	return overlay_test_mix(table[x & 3] + x + (calls << 16), first_count + calls);
}

static const uint32_t _table_a[4] = { MIX_TEST_A_TABLE };
static const uint32_t _table_b[4] = { MIX_TEST_B_TABLE };
static const uint32_t _table_l[4] = { MIX_TEST_L_TABLE };

static void
_run(const char *name, uint32_t (*run)(uint32_t), const uint32_t table[4], uint32_t first_count, uint32_t calls,
    uint32_t x)
{
	const uint32_t got = run(x);

	_check(name, got == _expected(table, first_count, x, calls), got);
}

int
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	if (_load("MIXA") == 0) {
		_run("a_1", mixa_run, _table_a, MIX_TEST_A_COUNT, 1, 1);
		_run("a_2", mixa_run, _table_a, MIX_TEST_A_COUNT, 2, 6);
	}
	if (_load("MIXB") == 0) {
		_run("b_1", mixb_run, _table_b, MIX_TEST_B_COUNT, 1, 2);
	}
	if (_load("MIXL") == 0) {
		_run("l_1", mixl_run, _table_l, MIX_TEST_L_COUNT, 1, 3);
		const uint32_t turned = mixl_turn();
		_check("l_layer2d", turned == 1, turned);
	}
	// MIXA over MIXL: its assembly's count and its C one are the file's again.
	if (_load("MIXA") == 0) {
		_run("a_again", mixa_run, _table_a, MIX_TEST_A_COUNT, 1, 1);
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
