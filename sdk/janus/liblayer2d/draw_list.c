/**
 *    Name:         draw_list.c
 *    Description:  The frame's VDP1 draw list (#120): the implementation of draw_list.h.
 *                  Each sprite and shape the program adds becomes one command table, the list is sorted
 *                  by depth, opened with the preamble (system clip, user clip, local coordinates) and
 *                  closed with the end, and goes to VDP1 VRAM through Janus's vdp1_sync_cmdt_put. Windows
 *                  and the refusing mode (#572).
 *    Version:      0.2.0
 *    Created:      21-11-2026
 *    Modified:     08-12-2026 (0.2.0: windows, each sorted alone with a far limit, and the refusing mode, #572)
 *    Author:       Sebastian Toyos
 *
 *    The list, table by table: the system clip, then each window's user clip and local coordinates followed by
 *    its tables, then the end. The preamble's user clip and local coordinates are the first window's. _depths
 *    is indexed as _tables, and _window_first is the first table of the window open now: what draw_list_submit
 *    or the next draw_list_window_open sorts.
 */

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <vdp.h>
#include <vdp1/env.h>
#include <vdp2/map.h>

#include "draw_list.h"

// The command table's vertex fields hold 11 bits, the upper 5 extending the sign (VDP1 User's Manual
// ST-013-R3, §6.7, p. 105).
#define DRAW_LIST_COORD_MIN (-1024)
#define DRAW_LIST_COORD_MAX 1023

// The user clipping coordinate set command's fields (ST-013-R3 §7.2, p. 112, and §8.4, p. 150): CMDXA and CMDXC
// have their upper 6 bits 0, so X is 0..1023; CMDYA and CMDYC their upper 7, so Y is 0..511.
#define DRAW_LIST_CLIP_X_MAX 1023
#define DRAW_LIST_CLIP_Y_MAX 511

// The table of the window's user clip and of its local coordinates, counted back from its first table.
#define _WINDOW_CLIP_BACK	2
#define _WINDOW_LOCAL_BACK	1

// In modes 0, 2, 3 and 4 the colour bank's low 4, 6, 7 or 8 bits are 0, where the dot goes (§6.4,
// Colour Bank, p. 99; mode 2 dot 6 bits, mode 3 7 bits, mode 4 8 bits, p. 90). Modes 1 and 5 have no
// such bits.
static const uint16_t _color_bank_mask[6] = {
	0x000F, 0x0000, 0x003F, 0x007F, 0x00FF, 0x0000
};

static vdp1_cmdt_t *_tables;
static uint16_t _capacity;
static uint16_t _count;
static uint16_t *_depths;
static uint16_t *_order;
static uint16_t *_scratch;

// The mode the program chose (draw_list_mode_set); draw_list_init doesn't change it.
static draw_list_mode_t _mode = DRAW_LIST_MODE_STOP;
// The window open now: its first table and its far limit.
static uint16_t _window_first;
static uint16_t _window_far = DRAW_LIST_FAR_NONE;
// The calls refused since draw_list_begin.
static uint16_t _refused;
// The frame's system clip, which a window's user clip stays inside (§7.2, p. 113).
static int16_vec2_t _system_clip;

// TVMD HRESO (ST-058-R2 p. 16): bits 2-0; bit 1 the high resolution (640, 704), 4 and up the exclusive monitor.
#define _TVMD_HRESO_MASK	0x0007U
#define _HRESO_HIGH		0x0002U
#define _HRESO_EXCLUSIVE	4U

// A rule that a full list or a coordinate out of range breaks (#572). In DRAW_LIST_MODE_STOP the assert names it
// and stops the program, as draw_list always did; in DRAW_LIST_MODE_REFUSE the function returns false having
// written nothing. The assert's text holds the message, which the tests look for (layer2d_overflow, game2d's
// limits.py).
#define _REFUSE_UNLESS(condition, message) do {					\
	if (!(condition)) {							\
		if (_mode == DRAW_LIST_MODE_STOP) {				\
			assert((condition) && message);				\
		}								\
										\
		_refused++;							\
										\
		return false;							\
	}									\
} while (false)

// A vertex out of range among count: the assert or the refusal for the first one, point by point, X before Y, out
// of line, so what every add pays stays _points_check's one branch.
static bool __noinline
_points_refuse(const int16_vec2_t *points, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		_REFUSE_UNLESS((points[i].x >= DRAW_LIST_COORD_MIN) && (points[i].x <= DRAW_LIST_COORD_MAX),
		    "draw_list: vertex X outside -1024..1023");
		_REFUSE_UNLESS((points[i].y >= DRAW_LIST_COORD_MIN) && (points[i].y <= DRAW_LIST_COORD_MAX),
		    "draw_list: vertex Y outside -1024..1023");
	}

	return true;
}

// Every vertex the command reads is in [-1024, 1023] (§6.7, p. 105). A coordinate minus -1024, as 16 bits, is
// below 2048 only when it is in range (one below wraps to 33792 or more, one above is 2048 or more), so the OR of
// all of them is below 2048 only when every one is: one branch for all the points. game2d's cost test (#572)
// measured drawRectangle 86 cycles slower with a call per point, and 36 with a branch per coordinate inlined.
static inline bool __always_inline
_points_check(const int16_vec2_t *points, uint32_t count)
{
	uint32_t bits = 0;

	for (uint32_t i = 0; i < count; i++) {
		bits |= (uint16_t)(points[i].x - DRAW_LIST_COORD_MIN) | (uint16_t)(points[i].y - DRAW_LIST_COORD_MIN);
	}

	if (__builtin_expect(bits <= (uint32_t)(DRAW_LIST_COORD_MAX - DRAW_LIST_COORD_MIN), 1)) {
		return true;
	}

	return _points_refuse(points, count);
}

// The checks a sprite's and a shape's draw mode share.
static void
_draw_mode_check(vdp1_cmdt_draw_mode_t draw_mode)
{
	// 5 is prohibited (§6.3, Colour Calculation, p. 93).
	assert((draw_mode.cc_mode != 5) && "draw_list: colour calculation 5 is prohibited");

	// High-speed shrink is not offered until an emulator can judge it (#133).
	assert((draw_mode.hss_enable == 0) && "draw_list: high-speed shrink is not offered");

	// Clip 0 with Cmod 1 is prohibited (§6.3, User Clipping Mode, p. 84):
	// user_clipping_mode is the 2-bit field of bits 10-9, value 1 means bit 9 (Cmod) set and bit 10
	// (Clip) clear.
	assert((draw_mode.user_clipping_mode != 1) &&
	    "draw_list: user clipping Clip 0 with Cmod 1 is prohibited");

	// When the MSB is set, avoid color calculation; use replace mode instead (§6.3, MSB ON,
	// p. 97).
	assert(((draw_mode.msb_enable == 0) || (draw_mode.cc_mode == VDP1_CMDT_CC_REPLACE)) &&
	    "draw_list: MSB ON needs colour calculation replace");

	// #128: Color calculation is unavailable at 8 bits per pixel (hi-res or rotation 8)
	// (§6.3, Colour Calculation).
	assert(((vdp1_env_get()->bpp != VDP1_ENV_BPP_8) || (draw_mode.cc_mode == VDP1_CMDT_CC_REPLACE)) &&
	    "draw_list: colour calculation in an 8-bit frame buffer");
}

// A Gouraud colour calculation (4, 6 or 7) needs its table: 8 bytes on 8-byte boundaries (§3.3, p. 31)
// and not beyond 80000H (§5.4, p. 66).
static void
_gouraud_check(vdp1_cmdt_draw_mode_t draw_mode, vdp1_vram_t gouraud_base)
{
	if ((draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD) ||
	    (draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD_HALF_LUMINANCE) ||
	    (draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD_HALF_TRANSPARENT)) {
		const uint32_t offset = gouraud_base - VDP1_VRAM(0);

		assert(((offset % 8) == 0) && "draw_list: Gouraud table address is not a multiple of 8");
		assert((offset < 0x80000) && "draw_list: Gouraud table address is beyond 80000H");
	}
}

// Only the points the form reads (Table 6.6, p. 105).
static bool
_sprite_points_check(const draw_list_sprite_t *sprite)
{
	switch (sprite->form) {
	case DRAW_LIST_FORM_NORMAL:
		return _points_check(sprite->points, 1);
	case DRAW_LIST_FORM_SCALED_ZOOM:
		if (!_points_check(sprite->points, 1)) {
			return false;
		}

		// points[1] is the width and height drawn (CMDXB, CMDYB): "negative display width cannot be
		// specified" (§6.1, p. 74).
		_REFUSE_UNLESS((sprite->points[1].x >= 0) && (sprite->points[1].x <= 1023),
		    "draw_list: scaled zoom display width outside 0..1023");
		_REFUSE_UNLESS((sprite->points[1].y >= 0) && (sprite->points[1].y <= 1023),
		    "draw_list: scaled zoom display height outside 0..1023");

		return true;
	case DRAW_LIST_FORM_SCALED_CORNERS:
		return _points_check(sprite->points, 2);
	case DRAW_LIST_FORM_DISTORTED:
		return _points_check(sprite->points, 4);
	default:
		return true;
	}
}

// Only the points the kind reads (§7.7, p. 126; §7.8, p. 128; §7.9, p. 130).
static bool
_shape_points_check(const draw_list_shape_t *shape)
{
	switch (shape->kind) {
	case DRAW_LIST_SHAPE_POLYGON:
	case DRAW_LIST_SHAPE_POLYLINE:
		return _points_check(shape->points, 4);
	case DRAW_LIST_SHAPE_LINE:
		return _points_check(shape->points, 2);
	default:
		return true;
	}
}

// A full list: the assert or the refusal, out of line.
static bool __noinline
_room_refuse(uint16_t count)
{
	_REFUSE_UNLESS(((uint32_t)_count + count + DRAW_LIST_END_COUNT <= _capacity),
	    "draw_list: more tables than the command table region holds");

	return true;
}

// Whether count more tables and the end still fit in the command table region; inlined, as _points_check.
static inline bool __always_inline
_room_check(uint16_t count)
{
	if (__builtin_expect((uint32_t)_count + count + DRAW_LIST_END_COUNT <= _capacity, 1)) {
		return true;
	}

	return _room_refuse(count);
}

// The next table, zeroed, at the depth given; _room_check said it fits.
static vdp1_cmdt_t *
_table_next(uint16_t depth)
{
	vdp1_cmdt_t *cmdt = &_tables[_count];

	memset(cmdt, 0, sizeof(*cmdt));

	_depths[_count] = depth;
	_count++;

	return cmdt;
}

// A window's two tables, whole: every word set, as vdp1_env_preamble_populate writes the preamble's (#356).
static void
_window_clip_write(vdp1_cmdt_t *cmdt, const draw_list_window_t *window)
{
	memset(cmdt, 0, sizeof(*cmdt));
	vdp1_cmdt_user_clip_coord_set(cmdt);
	vdp1_cmdt_vtx_user_clip_coord_set(cmdt, window->clip_ul, window->clip_lr);
}

static void
_window_local_write(vdp1_cmdt_t *cmdt, const draw_list_window_t *window)
{
	memset(cmdt, 0, sizeof(*cmdt));
	vdp1_cmdt_local_coord_set(cmdt);
	vdp1_cmdt_vtx_local_coord_set(cmdt, window->local);
}

// A window's coordinates against what its two commands hold (draw_list_window_t).
static bool
_window_check(const draw_list_window_t *window)
{
	_REFUSE_UNLESS((window->clip_ul.x >= 0) && (window->clip_lr.x <= DRAW_LIST_CLIP_X_MAX) &&
	    (window->clip_ul.y >= 0) && (window->clip_lr.y <= DRAW_LIST_CLIP_Y_MAX),
	    "draw_list: user clip outside X 0..1023, Y 0..511");
	_REFUSE_UNLESS((window->clip_ul.x <= window->clip_lr.x) && (window->clip_ul.y <= window->clip_lr.y),
	    "draw_list: user clip's upper-left past its lower-right");
	_REFUSE_UNLESS((window->clip_lr.x <= _system_clip.x) && (window->clip_lr.y <= _system_clip.y),
	    "draw_list: user clip outside the system clip");

	return _points_check(&window->local, 1);
}

// A stable bottom-up merge sort of _order by _depths[base + ...] descending: equal depths keep the order they
// were added in. _order is the source map: _order[i] is the index of the element that goes to position i.
static void
_sort(uint16_t base, uint16_t count)
{
	const uint16_t * const depths = &_depths[base];

	for (uint16_t i = 0; i < count; i++) {
		_order[i] = i;
	}

	// 32 bits: width doubles past the count, which a uint16_t could not hold for a count over 32768.
	for (uint32_t width = 1; width < count; width *= 2) {
		for (uint32_t left = 0; left < count; left += 2 * width) {
			uint32_t mid = left + width;
			uint32_t right = left + 2 * width;

			if (mid > count) {
				mid = count;
			}

			if (right > count) {
				right = count;
			}

			uint32_t i = left;
			uint32_t j = mid;
			uint32_t k = left;

			while ((i < mid) && (j < right)) {
				// Larger depth first; equal keeps the left (earlier) one.
				if (depths[_order[i]] >= depths[_order[j]]) {
					_scratch[k++] = _order[i++];
				} else {
					_scratch[k++] = _order[j++];
				}
			}

			while (i < mid) {
				_scratch[k++] = _order[i++];
			}

			while (j < right) {
				_scratch[k++] = _order[j++];
			}

			for (uint32_t m = left; m < right; m++) {
				_order[m] = _scratch[m];
			}
		}
	}
}

// Applies the source map in _order to the tables from base in place, cycle by cycle, with one table as the
// temporary; each position ends up holding the table that was at _order[i].
static void
_apply_order(uint16_t base, uint16_t count)
{
	vdp1_cmdt_t * const tables = &_tables[base];

	for (uint16_t i = 0; i < count; i++) {
		if (_order[i] == i) {
			continue;
		}

		uint16_t j = i;
		uint16_t next = _order[j];
		vdp1_cmdt_t tmp = tables[j];

		while (next != i) {
			tables[j] = tables[next];
			_order[j] = j;
			j = next;
			next = _order[j];
		}

		tables[j] = tmp;
		_order[j] = j;
	}
}

// Sorts the window open now by depth: the VDP1 draws the tables in list order, each over what was drawn before
// (§3.2, p. 29), so a larger depth is drawn earlier, and only inside the window, whose clip and local
// coordinates hold for its own tables alone. Fast path: the depths are already non-increasing in added order,
// so nothing moves.
static void
_window_sort(void)
{
	const uint16_t added = _count - _window_first;
	const uint16_t * const depths = &_depths[_window_first];

	for (uint16_t i = 1; i < added; i++) {
		if (depths[i - 1] < depths[i]) {
			_sort(_window_first, added);
			_apply_order(_window_first, added);

			return;
		}
	}
}

void
draw_list_init(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	// The VDP1 fetches the list from the top address (00000H) every frame (§5.4, p. 66), and Janus keeps
	// table 0 out of the partitions (vdp1_vram.c: "One command table is allocated to us"), so the
	// command table region starts at table 1.
	const uint32_t count = 1 + (partitions.cmdt_size / sizeof(vdp1_cmdt_t));

	assert((count <= 0xFFFF) &&
	    "draw_list: the command table region holds more tables than uint16_t counts");

	free(_tables);
	free(_depths);
	free(_order);
	free(_scratch);

	_tables = malloc(count * sizeof(vdp1_cmdt_t));
	_depths = malloc(count * sizeof(uint16_t));
	_order = malloc(count * sizeof(uint16_t));
	_scratch = malloc(count * sizeof(uint16_t));

	assert(_tables != NULL);
	assert(_depths != NULL);
	assert(_order != NULL);
	assert(_scratch != NULL);

	_capacity = (uint16_t)count;
	_count = 0;
}

uint16_t
draw_list_capacity_get(void)
{
	return _capacity;
}

uint16_t
draw_list_count_get(void)
{
	return _count;
}

void
draw_list_mode_set(draw_list_mode_t mode)
{
	assert(((mode == DRAW_LIST_MODE_STOP) || (mode == DRAW_LIST_MODE_REFUSE)) && "draw_list: unknown mode");

	_mode = mode;
}

draw_list_mode_t
draw_list_mode_get(void)
{
	return _mode;
}

uint16_t
draw_list_refused_get(void)
{
	return _refused;
}

void
draw_list_begin(const vdp1_env_coords_t *coords)
{
	assert(_tables != NULL);

	// The previous list's transfer to VDP1 VRAM reads _tables; it must have ended before they are
	// written again.
	vdp1_sync_put_wait();

	vdp1_env_coords_t env_coords;

	if (coords == NULL) {
		uint16_t width;
		uint16_t height;

		vdp2_tvmd_display_res_get(&width, &height);

		env_coords.system_clip.x = (int16_t)(width - 1);
		env_coords.system_clip.y = (int16_t)(height - 1);
		env_coords.user_clip_ul.x = 0;
		env_coords.user_clip_ul.y = 0;
		env_coords.user_clip_lr.x = (int16_t)(width - 1);
		env_coords.user_clip_lr.y = (int16_t)(height - 1);
		env_coords.local.x = 0;
		env_coords.local.y = 0;

		coords = &env_coords;
	}

	assert((_capacity >= DRAW_LIST_PREAMBLE_COUNT + DRAW_LIST_END_COUNT) &&
	    "draw_list: the command table region cannot hold the preamble and the end");

	// #128: the VDP1's TV modes (VDP1 User's Manual, Table 4.2): 320 and 352 dots with the 16-bit frame buffer
	// (normal), 640 and 704 with the 8-bit one (high resolution), and none for the exclusive monitor's 480 lines
	// (HDTV gives 240 lines at 31 kHz; how those meet a 480-line VDP2 screen is in neither manual), so the layer
	// draws no list there. A rotated frame buffer is the program's to judge.
	{
		const uint16_t hreso = vdp2_regs_get()->tvmd & _TVMD_HRESO_MASK;
		const vdp1_env_t * const env = vdp1_env_get();

		assert((hreso < _HRESO_EXCLUSIVE) &&
		    "draw_list: no VDP1 TV mode for the exclusive monitor's 480 lines (VDP1 Table 4.2)");
		assert(((env->rotation != VDP1_ENV_ROTATION_0) ||
		    (((hreso & _HRESO_HIGH) != 0) == (env->bpp == VDP1_ENV_BPP_8))) &&
		    "draw_list: 640 and 704 dots take the 8-bit frame buffer, 320 and 352 the 16-bit one (VDP1 Table 4.2)");
	}

	vdp1_env_preamble_populate(_tables, coords);

	_count = DRAW_LIST_PREAMBLE_COUNT;

	// The preamble's user clip and local coordinates are the first window's, with no far limit.
	_window_first = DRAW_LIST_PREAMBLE_COUNT;
	_window_far = DRAW_LIST_FAR_NONE;
	_refused = 0;
	_system_clip = coords->system_clip;
}

bool
draw_list_window_open(const draw_list_window_t *window)
{
	assert(window != NULL);
	assert((_count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	if (!_window_check(window)) {
		return false;
	}

	if (_count == _window_first) {
		// The window open now has no table: the new one's two tables are written over its two, which draws
		// the same, as nothing is drawn between them (§7.2, p. 113; §7.3, p. 117).
		_window_clip_write(&_tables[_window_first - _WINDOW_CLIP_BACK], window);
		_window_local_write(&_tables[_window_first - _WINDOW_LOCAL_BACK], window);
	} else {
		if (!_room_check(DRAW_LIST_WINDOW_COUNT)) {
			return false;
		}

		_window_sort();

		_window_clip_write(&_tables[_count], window);
		_window_local_write(&_tables[_count + 1], window);

		_count += DRAW_LIST_WINDOW_COUNT;
		_window_first = _count;
	}

	_window_far = window->far;

	return true;
}

bool
draw_list_sprite_add(const draw_list_sprite_t *sprite, uint16_t depth)
{
	assert(sprite != NULL);
	assert((sprite->form < DRAW_LIST_FORM_COUNT) && "draw_list: unknown sprite form");
	assert((_count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	// Past the window's far limit: not added, before any other work, as a program culls with it.
	if (depth > _window_far) {
		return false;
	}

	if (!_sprite_points_check(sprite)) {
		return false;
	}

	_draw_mode_check(sprite->draw_mode);
	_gouraud_check(sprite->draw_mode, sprite->gouraud_base);

	// CMDSIZE (Table 8.5, p. 149): width a multiple of 8 and 8..504, height 1..255.
	assert(((sprite->width % 8) == 0) && (sprite->width >= 8) && (sprite->width <= 504) &&
	    "draw_list: sprite width outside 8..504 or not a multiple of 8");
	assert((sprite->height >= 1) && (sprite->height <= 255) &&
	    "draw_list: sprite height outside 1..255");

	// CMDSRCA (§6.5, p. 103: address / 8 with the low 2 bits 0, so character patterns start on 20H
	// bytes) and not beyond 80000H (§5.4, p. 66).
	const uint32_t char_offset = sprite->char_base - VDP1_VRAM(0);

	assert(((char_offset % 0x20) == 0) &&
	    "draw_list: character base is not on a 20H-byte boundary");
	assert((char_offset < 0x80000) && "draw_list: character base is beyond 80000H");

	// Colour mode: others than 0..5 are prohibited (§6.3, Colour Mode, p. 89).
	assert((sprite->draw_mode.color_mode <= 5) && "draw_list: colour mode beyond 5");
	// #128: RGB "cannot be used" with 8 bits/pixel (§6.4, RGB Code).
	assert(((vdp1_env_get()->bpp != VDP1_ENV_BPP_8) || (sprite->draw_mode.color_mode != VDP1_CMDT_CM_RGB_32768)) &&
	    "draw_list: RGB colour mode in an 8-bit frame buffer");

	assert(((sprite->color_bank & _color_bank_mask[sprite->draw_mode.color_mode]) == 0) &&
	    "draw_list: colour bank bits where the dot goes are not 0");

	// In mode 1 the lookup table is on 20H-byte boundaries and CMDCOLR is the address / 8 with the low
	// 2 bits 0 (§6.4, Colour Lookup Table, p. 101).
	if (sprite->draw_mode.color_mode == VDP1_CMDT_CM_CLUT_16) {
		const uint32_t lut_offset = sprite->lut_base - VDP1_VRAM(0);

		assert(((lut_offset % 0x20) == 0) &&
		    "draw_list: lookup table is not on a 20H-byte boundary");
		assert((lut_offset < 0x80000) && "draw_list: lookup table is beyond 80000H");
	}

	// A colour calculation other than replace and shadow only in mode 1 or 5: on a colour bank code
	// "the results are not guaranteed" (§6.3, Colour Calculation, p. 93).
	//? In mode 1 it also needs the lookup table's entries to be RGB, which are in VRAM and not checked
	//? here.
	if ((sprite->draw_mode.cc_mode != VDP1_CMDT_CC_REPLACE) &&
	    (sprite->draw_mode.cc_mode != VDP1_CMDT_CC_SHADOW)) {
		assert(((sprite->draw_mode.color_mode == VDP1_CMDT_CM_CLUT_16) ||
		    (sprite->draw_mode.color_mode == VDP1_CMDT_CM_RGB_32768)) &&
		    "draw_list: colour calculation needs colour mode 1 or 5");
	}

	// A zoom point is one of the nine codes (Figure 6.1, p. 73); the other forms ignore it.
	if (sprite->form == DRAW_LIST_FORM_SCALED_ZOOM) {
		switch (sprite->zoom_point) {
		case VDP1_CMDT_ZOOM_POINT_UPPER_LEFT:
		case VDP1_CMDT_ZOOM_POINT_UPPER_CENTER:
		case VDP1_CMDT_ZOOM_POINT_UPPER_RIGHT:
		case VDP1_CMDT_ZOOM_POINT_CENTER_LEFT:
		case VDP1_CMDT_ZOOM_POINT_CENTER:
		case VDP1_CMDT_ZOOM_POINT_CENTER_RIGHT:
		case VDP1_CMDT_ZOOM_POINT_LOWER_LEFT:
		case VDP1_CMDT_ZOOM_POINT_LOWER_CENTER:
		case VDP1_CMDT_ZOOM_POINT_LOWER_RIGHT:
			break;
		default:
			assert(0 && "draw_list: zoom point is not one of the nine codes");
			break;
		}
	}

	if (!_room_check(1)) {
		return false;
	}

	vdp1_cmdt_t *cmdt = _table_next(depth);

	switch (sprite->form) {
	case DRAW_LIST_FORM_NORMAL:
		vdp1_cmdt_normal_sprite_set(cmdt);
		break;
	case DRAW_LIST_FORM_SCALED_ZOOM:
	case DRAW_LIST_FORM_SCALED_CORNERS:
		vdp1_cmdt_scaled_sprite_set(cmdt);
		break;
	case DRAW_LIST_FORM_DISTORTED:
		vdp1_cmdt_distorted_sprite_set(cmdt);
		break;
	default:
		break;
	}

	if (sprite->form == DRAW_LIST_FORM_SCALED_ZOOM) {
		vdp1_cmdt_zoom_set(cmdt, sprite->zoom_point);
	}

	vdp1_cmdt_char_flip_set(cmdt, sprite->flip);
	vdp1_cmdt_draw_mode_set(cmdt, sprite->draw_mode);

	switch (sprite->draw_mode.color_mode) {
	case VDP1_CMDT_CM_CLUT_16:
		cmdt->cmd_colr = (uint16_t)((sprite->lut_base - VDP1_VRAM(0)) >> 3);
		break;
	case VDP1_CMDT_CM_RGB_32768:
		cmdt->cmd_colr = 0;
		break;
	default:
		cmdt->cmd_colr = sprite->color_bank;
		break;
	}

	vdp1_cmdt_char_base_set(cmdt, sprite->char_base - VDP1_VRAM(0));

	if ((sprite->draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD) ||
	    (sprite->draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD_HALF_LUMINANCE) ||
	    (sprite->draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD_HALF_TRANSPARENT)) {
		vdp1_cmdt_gouraud_base_set(cmdt, sprite->gouraud_base - VDP1_VRAM(0));
	}

	vdp1_cmdt_char_size_set(cmdt, sprite->width, sprite->height);

	switch (sprite->form) {
	case DRAW_LIST_FORM_NORMAL:
		cmdt->cmd_xa = sprite->points[0].x;
		cmdt->cmd_ya = sprite->points[0].y;
		break;
	case DRAW_LIST_FORM_SCALED_ZOOM:
		vdp1_cmdt_vtx_zoom_point_set(cmdt, sprite->points[0]);
		vdp1_cmdt_vtx_zoom_display_set(cmdt, sprite->points[1]);
		break;
	case DRAW_LIST_FORM_SCALED_CORNERS:
		vdp1_cmdt_vtx_scale_set(cmdt, sprite->points[0], sprite->points[1]);
		break;
	case DRAW_LIST_FORM_DISTORTED:
		vdp1_cmdt_vtx_set(cmdt, sprite->points);
		break;
	default:
		break;
	}

	return true;
}

bool
draw_list_shape_add(const draw_list_shape_t *shape, uint16_t depth)
{
	assert(shape != NULL);
	assert((shape->kind < DRAW_LIST_SHAPE_KIND_COUNT) && "draw_list: unknown shape kind");
	assert((_count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	// Past the window's far limit: not added, before any other work, as a program culls with it.
	if (depth > _window_far) {
		return false;
	}

	if (!_shape_points_check(shape)) {
		return false;
	}

	_draw_mode_check(shape->draw_mode);
	_gouraud_check(shape->draw_mode, shape->gouraud_base);

	// The colour mode is 0 (000B) for a shape (§7.7, p. 126).
	assert((shape->draw_mode.color_mode == VDP1_CMDT_CM_CB_16) &&
	    "draw_list: a shape's colour mode must be 0");

	// A colour calculation other than replace and shadow only with an RGB code (§7.7, p. 126: colour
	// calculation activates when the untextured colour uses RGB mode).
	if ((shape->draw_mode.cc_mode != VDP1_CMDT_CC_REPLACE) &&
	    (shape->draw_mode.cc_mode != VDP1_CMDT_CC_SHADOW)) {
		assert(((shape->color & 0x8000) != 0) &&
		    "draw_list: a shape's colour calculation needs an RGB code");
	}

	if (!_room_check(1)) {
		return false;
	}

	vdp1_cmdt_t *cmdt = _table_next(depth);

	switch (shape->kind) {
	case DRAW_LIST_SHAPE_POLYGON:
		vdp1_cmdt_polygon_set(cmdt);
		break;
	case DRAW_LIST_SHAPE_POLYLINE:
		vdp1_cmdt_polyline_set(cmdt);
		break;
	case DRAW_LIST_SHAPE_LINE:
		vdp1_cmdt_line_set(cmdt);
		break;
	default:
		break;
	}

	// vdp1_cmdt_draw_mode_set sets ECD and SPD itself for these commands, as §7.7's table shows them 1.
	vdp1_cmdt_draw_mode_set(cmdt, shape->draw_mode);
	cmdt->cmd_colr = shape->color;

	if ((shape->draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD) ||
	    (shape->draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD_HALF_LUMINANCE) ||
	    (shape->draw_mode.cc_mode == VDP1_CMDT_CC_GOURAUD_HALF_TRANSPARENT)) {
		vdp1_cmdt_gouraud_base_set(cmdt, shape->gouraud_base - VDP1_VRAM(0));
	}

	switch (shape->kind) {
	case DRAW_LIST_SHAPE_POLYGON:
	case DRAW_LIST_SHAPE_POLYLINE:
		vdp1_cmdt_vtx_set(cmdt, shape->points);
		break;
	case DRAW_LIST_SHAPE_LINE:
		cmdt->cmd_vertices[0] = shape->points[0];
		cmdt->cmd_vertices[1] = shape->points[1];
		break;
	default:
		break;
	}

	return true;
}

void
draw_list_submit(void)
{
	assert(_tables != NULL);
	assert((_count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	// The windows before it were sorted when the next one opened.
	_window_sort();

	// The end: a zeroed table with the end bit set.
	vdp1_cmdt_t *end = &_tables[_count];

	memset(end, 0, sizeof(*end));
	vdp1_cmdt_end_set(end);

	const uint16_t tables = _count + DRAW_LIST_END_COUNT;

	assert((tables <= _capacity) &&
	    "draw_list: the list with the end is longer than the command table region");

	vdp1_sync_cmdt_put(_tables, tables, 0);
	vdp1_sync_render();
}
