/**
 *    Name:         cxx_main.cpp
 *    Description:  The C++ overlay test's resident program (#1058): it and its overlays CXXA and CXXB use the same inline
 *                  function, template, inline variable, template member and virtual table (cxx_test.h), and each must
 *                  have its own copy: by their addresses, the overlays' in the region and the resident code's out of it,
 *                  and by their static variables, which count each side's calls alone. Each load's result and each
 *                  check's go out through printf over the master's SCI and on the screen, as main.c's: the back screen
 *                  blue while it runs, then green when everything passed, red otherwise.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cstdint>
#include <cstdio>

//? The headers it uses, and not <janus.h>, which hasn't compiled as C++ since #947: fix16_screen_plane.h takes a fix16_t,
//? a class there, for a number.
#include <dbgio.h>
#include <mm/overlay.h>
#include <mm/overlay_file.h>
#include <vdp.h>

#include "cxx_test.h"

// The region's, the link's (janus.x's copy saturn.cmake writes).
extern "C" uint8_t __janus_overlay_region_start[];
extern "C" uint8_t __janus_overlay_region_end[];

// The resident code's calls to each of its copies before the first load, so that no count of its can be an overlay's.
#define RESIDENT_CALLS			3
// CXXA's object: what its which() adds, and what its twice() is given.
#define OBJECT_A			0xA0
#define OBJECT_X			5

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

static bool
_load(const char *name)
{
	const int ret = overlay_load(name);
	char line[64];

	snprintf(line, sizeof(line), "overlay: load %s %d", name, ret);
	_line(line);
	_failed = _failed || (ret != 0);

	return ret == 0;
}

static uint32_t
_address(const void *p)
{
	return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
}

static bool
_in_region(const void *p)
{
	return (_address(p) >= _address(__janus_overlay_region_start) + OVERLAY_FILE_HEADER_SIZE) &&
	    (_address(p) < _address(__janus_overlay_region_end));
}

// A side's copies, each one's address on a line of its own: all in the region, or none.
static void
_where_check(const char *side, const cxx_test_where_t &where, bool in_region)
{
	const struct {
		const char *name;
		const void *address;
	} copies[] = {
		{ "function", where.function },
		{ "template", where.instance },
		{ "variable", where.variable },
		{ "member", where.member },
		{ "vtable", where.vtable },
		{ "where", where.where }
	};

	for (const auto &copy : copies) {
		char name[32];

		snprintf(name, sizeof(name), "%s_%s", side, copy.name);
		_check(name, _in_region(copy.address) == in_region, _address(copy.address));
	}
}

static bool
_same(const cxx_test_where_t &a, const cxx_test_where_t &b)
{
	return (a.function == b.function) && (a.instance == b.instance) && (a.variable == b.variable) &&
	    (a.member == b.member) && (a.vtable == b.vtable) && (a.where == b.where);
}

// Each static variable of a side after its n-th call.
static bool
_counts(const cxx_test_counts_t &counts, uint32_t n)
{
	return (counts.function == CXX_TEST_INLINE_FIRST + n) && (counts.instance == CXX_TEST_TEMPLATE_FIRST + n) &&
	    (counts.variable == CXX_TEST_VARIABLE_FIRST + n) && (counts.member == CXX_TEST_MEMBER_FIRST + n);
}

// Not inlined, so CXXA's object is called through its virtual table by the resident code.
uint32_t __attribute__((noinline))
cxx_resident_twice(cxx_test_base &object, uint32_t x)
{
	return object.twice(x);
}

int
main(void)
{
	cxx_test_where_t where;
	cxx_test_where_t second;
	cxx_test_counts_t counts;

	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set (ST-058-R2, TVSTAT).
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	// The resident code's copies, used with nothing in the region.
	cxx_test_where(where);
	_where_check("main", where, false);
	for (uint32_t i = 0; i < RESIDENT_CALLS; i++) {
		cxx_test_run(counts);
	}
	_check("main_counts", _counts(counts, RESIDENT_CALLS), counts.function);

	if (_load("CXXA")) {
		cxx_a_where(where);
		cxx_a_where_second(second);
		_where_check("a", where, true);
		_check("a_one_copy", _same(where, second), _address(second.function));
		cxx_a_run(counts);
		_check("a_counts", _counts(counts, 1), counts.function);

		const uint32_t twice = cxx_a_new(OBJECT_X);

		_check("a_object", twice == (OBJECT_A + OBJECT_X) * 2, twice);
	}

	if (_load("CXXB")) {
		cxx_b_where(where);
		_check("b_copies", _in_region(where.function) && _in_region(where.instance) && _in_region(where.variable) &&
		    _in_region(where.member) && _in_region(where.vtable) && _in_region(where.where), _address(where.function));
		cxx_b_run(counts);
		_check("b_counts", _counts(counts, 1), counts.function);
	}

	// Neither overlay's calls came to the resident code's copies.
	cxx_test_run(counts);
	_check("main_kept", _counts(counts, RESIDENT_CALLS + 1), counts.function);

	_line("overlay: end");
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, _failed ? COLOR_FAILED : COLOR_PASSED);

	while (true) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

extern "C" void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
