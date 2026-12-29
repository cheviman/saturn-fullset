/**
 *    Name:         draw_list.c
 *    Description:  The frame's VDP1 draw list (#120): the implementation of draw_list.h.
 *                  Each sprite and shape the program adds becomes one command table, the list is sorted
 *                  by depth, opened with the preamble (system clip, user clip, local coordinates) and
 *                  closed with the end, and goes to VDP1 VRAM through Janus's vdp1_sync_cmdt_put. Windows
 *                  and the refusing mode (#572). Kept runs of tables in VDP1 VRAM (#1144). The program's own command
 *                  tables, copied or called (#1180), a called run of several arrays and in parts (#1181).
 *                  What a see-through sprite or shape covers, drawn again inside it (#1164).
 *    Version:      0.13.0
 *    Created:      21-11-2026
 *    Modified:     29-12-2026 (0.13.0: draw_list_see_through_sprite_add(), draw_list_see_through_shape_add() and
 *                  draw_list_erase_cover_add(), #1164),
 *                  29-12-2026 (0.12.0: in the automatic interval draw_list_show() returns at once, #1182),
 *                  29-12-2026 (0.11.0: called runs in the frames' region, each frame with what it takes, #1183),
 *                  29-12-2026 (0.10.0: the frame's list beside the one the VDP1 has, and draw_list_show(), #1182),
 *                  29-12-2026 (0.9.0: a called run of several arrays and in parts, #1181),
 *                  29-12-2026 (0.8.0: the program's own command tables at a depth, #1180),
 *                  29-12-2026 (0.7.0: draw_list_deinit(), #1153),
 *                  29-12-2026 (0.6.0: the list in the program's memory, and a list of no tables when there is none; the
 *                  heap's draw_list_init() in draw_list_alloc.c, #1152),
 *                  28-12-2026 (0.5.0: kept runs, #1144),
 *                  24-12-2026 (0.4.0: high-speed shrink, #706),
 *                  21-12-2026 (0.3.1: built without asserts, an add refuses, counts and writes as it did, #929),
 *                  21-12-2026 (0.3.0: an add writes its table once, a longword at a time, and the sort goes by the
 *                  depths' digits, #929),
 *                  08-12-2026 (0.2.0: windows, each sorted alone with a far limit, and the refusing mode, #572)
 *    Author:       Sebastian Toyos
 *
 *    The list, table by table: the system clip, then each window's user clip and local coordinates followed by
 *    its tables, then the end. The preamble's user clip and local coordinates are the first window's. The depths
 *    are indexed as the tables, and window_first is the first table of the window open now: what draw_list_submit or
 *    the next draw_list_window_open sorts.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <cpu/cache.h>
#include <cpu/map.h>
#include <vdp.h>
#include <scu/map.h>
#include <vdp1/env.h>
#include <vdp2/map.h>

#include "draw_list.h"
#include "draw_list-internal.h"

// The command table's vertex fields hold 11 bits, the upper 5 extending the sign (VDP1 User's Manual
// ST-013-R3, §6.7, p. 105).
#define DRAW_LIST_COORD_MIN (-1024)
#define DRAW_LIST_COORD_MAX 1023

// The user clipping coordinate set command's fields (ST-013-R3 §7.2, p. 112, and §8.4, p. 150): CMDXA and CMDXC
// have their upper 6 bits 0, so X is 0..1023; CMDYA and CMDYC their upper 7, so Y is 0..511.
#define DRAW_LIST_CLIP_X_MAX 1023
#define DRAW_LIST_CLIP_Y_MAX 511

// CMDCTRL's end bit (ST-013-R3 §6.1, p. 70).
#define _CTRL_END		0x8000U

// The bits of an address that name its megabyte of the 29-bit space, the SH-2's partition bits (31 to 29) off.
#define _PHYSICAL_MB_MASK	0x1FF00000UL

// The table of the window's user clip and of its local coordinates, counted back from its first table.
#define _WINDOW_CLIP_BACK	2
#define _WINDOW_LOCAL_BACK	1

// In modes 0, 2, 3 and 4 the colour bank's low 4, 6, 7 or 8 bits are 0, where the dot goes (§6.4,
// Colour Bank, p. 99; mode 2 dot 6 bits, mode 3 7 bits, mode 4 8 bits, p. 90). Modes 1 and 5 have no
// such bits.
static const uint16_t _color_bank_mask[6] = {
	0x000F, 0x0000, 0x003F, 0x007F, 0x00FF, 0x0000
};

// What every add reads, in one structure of longwords: one address in a register reaches them all, and a longword needs
// no extension (#929).
static struct {
	vdp1_cmdt_t *tables;
	uint16_t *depths;
	uint32_t count;
	// The tables the program can add to a list: the capacity less the preamble and the end (0 when they don't fit).
	uint32_t room;
	// The window open now: its far limit, its first table, and whether a table of it is deeper than the one added
	// before it, so it has to be sorted.
	uint32_t window_far;
	uint32_t window_first;
	uint32_t window_unsorted;
} _list = { .window_far = DRAW_LIST_FAR_NONE };

static uint16_t _capacity;
static uint16_t *_order;
static uint16_t *_scratch;

// The list has no tables: draw_list_init() or draw_list_memory_init() found no memory (#1152), or draw_list_deinit()
// gave it back (#1153). Every call that would write a table returns first: _list.tables is NULL, and without asserts
// nothing else would stop the write.
static bool _no_tables;
// Gives back what the arrays in use were taken from (draw_list_alloc.c's heap blocks); NULL for the program's memory.
// A pointer, so that nothing here names free() and a program that gives the memory links no allocator.
static void (*_arrays_release)(void);

// The mode the program chose (draw_list_mode_set); draw_list_init doesn't change it.
static draw_list_mode_t _mode = DRAW_LIST_MODE_STOP;
// The calls refused since draw_list_begin.
static uint16_t _refused;
// How many lists draw_list_submit has sent: a kept run's place named in the list being built isn't free until that
// list is sent (#1144).
static uint32_t _serial = 1;
// The list being made, counted by draw_list_begin and draw_list_submit, and the called runs added to it whose
// tables weren't sent: submit stops on one (#1180).
static uint32_t _opened;
static uint16_t _runs_owed;
// The frames' region (#1182, draw_list_frames_set): VDP1 VRAM where each frame's tables go beside the ones of the frame
// shown, which the VDP1 reads. In tables; size 0 is the list at table 0. The region is filled from both ends by turns:
// a frame from the bottom, the next one from the top, so what is free beside a frame is in one piece and a frame fits
// whenever the two are no longer than the region.
// The tables of the region that one frame has: the pieces it took, in table numbers, hi not in it. A frame takes from
// one end and its pieces are one, but for a frame made while three lists are about.
typedef struct {
	uint16_t lo[DRAW_LIST_RUN_REGION_MAX + 1];
	uint16_t hi[DRAW_LIST_RUN_REGION_MAX + 1];
	uint16_t pieces;
	uint16_t tables;
} _room_t;

static struct {
	// The table number of VDP1 VRAM where the region starts, and its length.
	uint32_t first;
	uint32_t size;
	// What the frame being made has, what the last one shown has, and, in the automatic interval, what the one before
	// that has: the VDP1 draws it until the change.
	_room_t made;
	_room_t shown;
	_room_t old;
	// The CMDLINK that the next V-blank-in writes to table 0, and whether it is to be written.
	uint16_t link;
	volatile bool armed;
	// Where the submitted list is, to be shown.
	uint32_t list;
	// The serial of the last list sent: a refused one isn't.
	uint32_t sent;
	// The called runs of the region added to the list being made (#1183): their calls are written at the submit, when
	// each run's place is known. A call's CMDXA says which run of these it is.
	const draw_list_run_t *runs[DRAW_LIST_RUN_REGION_MAX];
	uint32_t runs_count;
	// The end the frame being made grows from.
	bool top;
	// A list was submitted and not shown yet.
	bool pending;
} _frames;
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

// A vertex out of range among count: the assert or the refusal for the first one, point by point, X before Y.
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
// all of them is below 2048 only when every one is: one branch for all the points. An add's short path has its own
// (_VERTEX_BITS), two coordinates at a time.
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

// High-speed shrink is a scaled or a distorted sprite's; for every other command the bit must be 0 (§6.3, High Speed
// Shrink, p. 81) (#706).
static void
_hss_check(vdp1_cmdt_draw_mode_t draw_mode, bool shrinks)
{
	assert(((draw_mode.hss_enable == 0) || shrinks) &&
	    "draw_list: high-speed shrink is for scaled and distorted sprites");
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

// A full list: the assert or the refusal.
static bool __noinline
_room_refuse(uint16_t count)
{
	_REFUSE_UNLESS((_list.count + count + DRAW_LIST_END_COUNT <= _capacity),
	    "draw_list: more tables than the command table region holds");

	return true;
}

// Whether count more tables and the end still fit in the command table region.
static inline bool __always_inline
_room_check(uint16_t count)
{
	if (__builtin_expect(_list.count + count + DRAW_LIST_END_COUNT <= _capacity, 1)) {
		return true;
	}

	return _room_refuse(count);
}

// The add reads and writes two words at a time (#929): the structures and the command table hold them in pairs on 4
// bytes, and a longword is one instruction, as a word is.
typedef uint32_t __attribute__((__may_alias__)) _pair_t;

// The command table's longwords (Table 6.1, p. 71, and its fields after it).
enum {
	_PAIR_CTRL_LINK,
	_PAIR_PMOD_COLR,
	_PAIR_SRCA_SIZE,
	_PAIR_A,
	_PAIR_B,
	_PAIR_C,
	_PAIR_D,
	_PAIR_GRDA
};

static_assert(offsetof(vdp1_cmdt_t, cmd_ctrl) == (_PAIR_CTRL_LINK * sizeof(_pair_t)));
static_assert(offsetof(vdp1_cmdt_t, cmd_pmod) == (_PAIR_PMOD_COLR * sizeof(_pair_t)));
static_assert(offsetof(vdp1_cmdt_t, cmd_srca) == (_PAIR_SRCA_SIZE * sizeof(_pair_t)));
static_assert(offsetof(vdp1_cmdt_t, cmd_vertices) == (_PAIR_A * sizeof(_pair_t)));
static_assert(offsetof(vdp1_cmdt_t, cmd_grda) == (_PAIR_GRDA * sizeof(_pair_t)));
// A shape's command follows its kind.
static_assert((VDP1_CMDT_POLYLINE == (VDP1_CMDT_POLYGON + DRAW_LIST_SHAPE_POLYLINE)) &&
    (VDP1_CMDT_LINE == (VDP1_CMDT_POLYGON + DRAW_LIST_SHAPE_LINE)));
// The words the add reads as a pair.
static_assert(offsetof(draw_list_sprite_t, height) == (offsetof(draw_list_sprite_t, width) + 2));
static_assert((offsetof(draw_list_sprite_t, width) % sizeof(_pair_t)) == 0);
static_assert(offsetof(draw_list_sprite_t, color_bank) == (offsetof(draw_list_sprite_t, draw_mode) + 2));
static_assert((offsetof(draw_list_sprite_t, draw_mode) % sizeof(_pair_t)) == 0);
static_assert(offsetof(draw_list_shape_t, draw_mode) == (offsetof(draw_list_shape_t, color) + 2));
static_assert((offsetof(draw_list_shape_t, color) % sizeof(_pair_t)) == 0);
static_assert(sizeof(int16_vec2_t) == sizeof(_pair_t));

#define _HIGH(word)		((uint32_t)(word) << 16)

// CMDPMOD's bits (§6.3, p. 82).
#define _PMOD_MSB_ON		0x8000U
#define _PMOD_HSS		0x1000U
#define _PMOD_CLIP		0x0400U
#define _PMOD_CMOD		0x0200U
#define _PMOD_ECD_SPD		0x00C0U
#define _PMOD_COLOR_MODE	0x0038U
#define _PMOD_COLOR_MODE_SHIFT	3
#define _PMOD_CC		0x0007U
// Every bit a rule of _draw_mode_check, _hss_check or _gouraud_check reads. With all of them 0, a table that replaces with no user
// clipping, which most are, each of those rules holds.
#define _PMOD_RULED		(_PMOD_MSB_ON | _PMOD_HSS | _PMOD_CLIP | _PMOD_CMOD | _PMOD_CC)

// The bits a character's or a lookup table's offset in VDP1 VRAM has 0: under 20H, and from 80000H up (§5.4, p. 66).
#define _OFFSET_WRONG		(~0x7FFE0U)
// The same of a Gouraud table's, on 8 bytes (§3.3, p. 31).
#define _GOURAUD_WRONG		(~0x7FFF8U)
// The bits a width and height pair has 0: a width a multiple of 8 up to 504, a height up to 255.
#define _SIZE_WRONG		(~0x01F800FFU)
// The bits a scaled zoom's width and height pair has 0: each 0..1023.
#define _ZOOM_WRONG		0xFC00FC00U
// A vertex is in -1024..1023 when its bits 15 to 10 are equal, and then each of its bits 15 to 11 equals the one under
// it: the XOR of the pair with itself a bit up is 0 there for both coordinates at once.
#define _VERTEX_WRONG		0xF800F800U
#define _VERTEX_BITS(pair)	((pair) ^ ((pair) << 1))

// Whether a draw mode with a bit of _PMOD_RULED meets _draw_mode_check, _gouraud_check and the add's own rule on what
// a colour calculation other than replace and shadow needs (calculable). It only answers: the functions with the
// asserts say which rule was broken.
static inline bool __always_inline
_mode_passes(uint32_t mode, uint32_t gouraud_offset, bool calculable)
{
	const uint32_t cc = mode & _PMOD_CC;

	if ((mode & (_PMOD_CLIP | _PMOD_CMOD)) == _PMOD_CMOD) {
		return false;
	}

	if (cc == VDP1_CMDT_CC_REPLACE) {
		return true;
	}

	if (((mode & _PMOD_MSB_ON) != 0) || (vdp1_env_get()->bpp == VDP1_ENV_BPP_8)) {
		return false;
	}

	if (cc == VDP1_CMDT_CC_SHADOW) {
		return true;
	}

	if (!calculable || (cc == 5)) {
		return false;
	}

	return (cc < VDP1_CMDT_CC_GOURAUD) || ((gouraud_offset & _GOURAUD_WRONG) == 0);
}

// Whether the calculation reads a Gouraud table: 4, 6 and 7 (5 is prohibited).
static inline bool __always_inline
_mode_gouraud(uint32_t mode)
{
	return (mode & VDP1_CMDT_CC_GOURAUD) != 0;
}

// The add's last step: the table at count is written, and takes its depth. The depth before a window's first table is the
// largest (_window_start), so that one is never deeper.
static inline void __always_inline
_table_commit(uint32_t count, uint16_t depth)
{
	uint16_t * const at = &_list.depths[count];

	if (__builtin_expect(at[-1] < depth, 0)) {
		_list.window_unsorted = 1;
	}

	at[0] = depth;
	_list.count = count + 1;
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

// What draw_list keeps in a table's last word, at 1EH, which the VDP1 skips when it fetches a table (ST-013-R3
// §5.4, p. 66): every add leaves it 0 (#1164). The word goes to VDP1 VRAM with the table and nothing reads it there.
#define _MARK_SEE_THROUGH	0x0001U
// A table draw_list added to draw another one again, and the two user clips around those.
#define _MARK_COPY		0x0002U
// The polygon over the rows the erase doesn't reach (draw_list_erase_cover_add).
#define _MARK_ERASE_COVER	0x0004U
// A table of the program's (draw_list_cmdts_add) from the first of its group that sets local coordinates on: its
// vertices aren't in the window's, so it can't be drawn again among the window's.
#define _MARK_OTHER_LOCAL	0x0008U

// CMDCTRL's jump mode, bits 14 to 12, and its command, bits 3 to 0; a scaled sprite's zoom point, bits 11 to 8
// (ST-013-R3 §6.1, p. 72).
#define _CTRL_JUMP		0x7000U
#define _CTRL_COMMAND		0x000FU
#define _CTRL_ZOOM_SHIFT	8
#define _CTRL_ZOOM_MASK		0x000FU
// A zoom point's low 2 bits name the horizontal side that stays (1 left, 2 centre, 3 right) and the next 2 the vertical
// one (1 top, 2 centre, 3 bottom) (Figure 6.1, p. 73).
#define _ZOOM_SIDE_MASK		0x0003U
#define _ZOOM_SIDE_SHIFT	2
#define _ZOOM_SIDE_LOW		1U
#define _ZOOM_SIDE_CENTER	2U

// CMDSIZE: the width / 8 in bits 13 to 8, the height in bits 7 to 0 (Table 8.5, p. 149).
#define _SIZE_WIDTH_SHIFT	8
#define _SIZE_WIDTH_MASK	0x003FU
#define _SIZE_WIDTH_UNIT	8
#define _SIZE_HEIGHT_MASK	0x00FFU

// The tables the copies need besides themselves: the user clip before them and the window's own after them.
#define _SEE_THROUGH_CLIPS	2

// The dots from (x0, y0) to (x1, y1), both included.
typedef struct {
	int32_t x0;
	int32_t y0;
	int32_t x1;
	int32_t y1;
} _box_t;

// Up to this many tables the insertion costs less than the digits' counts do (#929).
#define _SORT_INSERT_MAX	24
// The digits of a depth: two of 4 bits in each of its two bytes.
#define _SORT_BYTES		2
#define _SORT_DIGIT_BITS	4
#define _SORT_DIGIT_VALUES	(1U << _SORT_DIGIT_BITS)
#define _SORT_DIGIT_MASK	(_SORT_DIGIT_VALUES - 1U)

// The order of a few tables: each index goes before the shallower ones, and an equal one it doesn't pass.
static void
_sort_insert(const uint16_t *depths, uint32_t count)
{
	_order[0] = 0;

	for (uint32_t i = 1; i < count; i++) {
		const uint16_t depth = depths[i];
		uint16_t *at = &_order[i];

		while ((at != _order) && (depths[at[-1]] < depth)) {
			at[0] = at[-1];
			at--;
		}

		*at = (uint16_t)i;
	}
}

// A pass by one digit: the indices of from to to, the greatest digit first and those of a digit in the order they
// come. bytes is the depths' byte that has the digit; high tells which half of it.
static inline void __always_inline
_sort_pass(const uint8_t *bytes, bool high, const uint16_t *from, uint16_t *to, uint32_t count)
{
	uint32_t counts[_SORT_DIGIT_VALUES] = { 0 };
	uint16_t *places[_SORT_DIGIT_VALUES];

	for (uint32_t i = 0; i < count; i++) {
		const uint32_t byte = bytes[from[i] * sizeof(uint16_t)];

		counts[high ? (byte >> _SORT_DIGIT_BITS) : (byte & _SORT_DIGIT_MASK)]++;
	}

	for (uint32_t value = _SORT_DIGIT_VALUES; value-- > 0;) {
		places[value] = to;
		to += counts[value];
	}

	for (uint32_t i = 0; i < count; i++) {
		const uint32_t byte = bytes[from[i] * sizeof(uint16_t)];

		*places[high ? (byte >> _SORT_DIGIT_BITS) : (byte & _SORT_DIGIT_MASK)]++ = from[i];
	}
}

// The order of the tables from base by their depths, descending, equal ones as they were added: element i is the index
// of the table that goes to position i. By digits from the lowest up, without the ones every depth has equal, as
// a program's few layers have most of them (#929: 200 tables of random depths took about 100,000 cycles by merging).
static uint16_t *
_sort(uint32_t base, uint32_t count)
{
	const uint16_t * const depths = &_list.depths[base];

	if (count <= _SORT_INSERT_MAX) {
		_sort_insert(depths, count);

		return _order;
	}

	uint16_t *from = _order;
	uint16_t *to = _scratch;
	uint32_t varies = 0;

	for (uint32_t i = 0; i < count; i++) {
		varies |= (uint32_t)depths[i] ^ depths[0];
		from[i] = (uint16_t)i;
	}

	// Big-endian: the depth's low byte is the second.
	for (uint32_t byte = _SORT_BYTES; byte-- > 0; varies >>= 2 * _SORT_DIGIT_BITS) {
		const uint8_t * const bytes = (const uint8_t *)depths + byte;

		if ((varies & _SORT_DIGIT_MASK) != 0) {
			_sort_pass(bytes, false, from, to, count);

			uint16_t * const sorted = to;

			to = from;
			from = sorted;
		}

		if ((varies & (_SORT_DIGIT_MASK << _SORT_DIGIT_BITS)) != 0) {
			_sort_pass(bytes, true, from, to, count);

			uint16_t * const sorted = to;

			to = from;
			from = sorted;
		}
	}

	return from;
}

static inline void __always_inline
_table_copy(vdp1_cmdt_t *to, const vdp1_cmdt_t *from)
{
	_pair_t * const out = (_pair_t *)to;
	const _pair_t * const in = (const _pair_t *)from;

	// Eight copies in a row: the loop's count and branch were as much again as the longwords (#929).
#pragma GCC unroll 8
	for (uint32_t k = 0; k <= _PAIR_GRDA; k++) {
		out[k] = in[k];
	}
}

// Applies the order to the tables from base in place, cycle by cycle, with one table as the temporary; each position
// ends up holding the table that was at order[i].
static void
_apply_order(uint32_t base, uint16_t *order, uint32_t count)
{
	vdp1_cmdt_t * const tables = &_list.tables[base];

	for (uint32_t i = 0; i < count; i++) {
		if (order[i] == i) {
			continue;
		}

		uint32_t j = i;
		uint32_t next = order[j];
		vdp1_cmdt_t tmp;

		_table_copy(&tmp, &tables[j]);

		while (next != i) {
			_table_copy(&tables[j], &tables[next]);
			order[j] = (uint16_t)j;
			j = next;
			next = order[j];
		}

		_table_copy(&tables[j], &tmp);
		order[j] = (uint16_t)j;
	}
}

// Sorts the window open now by depth: the VDP1 draws the tables in list order, each over what was drawn before
// (§3.2, p. 29), so a larger depth is drawn earlier, and only inside the window, whose clip and local
// coordinates hold for its own tables alone. Fast path: the depths are already non-increasing in added order, as
// _table_commit saw them, so nothing moves.
static void
_window_sort(void)
{
	if (_list.window_unsorted != 0) {
		const uint32_t added = _list.count - _list.window_first;

		_apply_order(_list.window_first, _sort(_list.window_first, added), added);
	}
}

// The window whose first table is the next one added: nothing in it, so nothing to sort. The depth before that one is
// the largest, for _table_commit; it is a set command's or the preamble's, which have none.
static void
_window_start(void)
{
	_list.window_first = _list.count;
	_list.window_unsorted = 0;
	_list.depths[_list.count - 1] = UINT16_MAX;
}

uint32_t
__draw_list_region_count_get(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	// The VDP1 fetches the list from the top address (00000H) every frame (§5.4, p. 66), and Janus keeps
	// table 0 out of the partitions (vdp1_vram.c: "One command table is allocated to us"), so the
	// command table region starts at table 1.
	const uint32_t count = 1 + (partitions.cmdt_size / sizeof(vdp1_cmdt_t));

	assert((count <= 0xFFFF) &&
	    "draw_list: the command table region holds more tables than uint16_t counts");

	return count;
}

void
__draw_list_arrays_release(void)
{
	if (_arrays_release != NULL) {
		_arrays_release();
		_arrays_release = NULL;
	}
}

bool
__draw_list_arrays_set(vdp1_cmdt_t *tables, uint16_t *depths, uint16_t *order, uint16_t *scratch, uint32_t count,
    void (*release)(void))
{
	_no_tables = (tables == NULL);
	_arrays_release = release;

	_list.tables = tables;
	_list.depths = depths;
	_order = order;
	_scratch = scratch;
	_capacity = (uint16_t)count;
	_list.count = 0;
	_list.room = (count > (DRAW_LIST_PREAMBLE_COUNT + DRAW_LIST_END_COUNT)) ?
	    (count - (DRAW_LIST_PREAMBLE_COUNT + DRAW_LIST_END_COUNT)) : 0;
	_refused = 0;

	return !_no_tables;
}

// No memory for the list: no tables, nothing held.
static bool
_arrays_none(void)
{
	return __draw_list_arrays_set(NULL, NULL, NULL, NULL, 0, NULL);
}

void
draw_list_deinit(void)
{
	// The last list sent may still be on its way to VDP1 VRAM: the SCU's DMA reads it from this memory.
	vdp1_sync_put_wait();

	__draw_list_arrays_release();
	(void)_arrays_none();
}

bool
draw_list_memory_split_init(void *tables_memory, void *sort_memory, uint16_t tables)
{
	__draw_list_arrays_release();

	// No memory is not a program error: the caller is told and decides.
	if ((tables_memory == NULL) || (sort_memory == NULL)) {
		return _arrays_none();
	}

	// The rest are: the assert names them, and without asserts they leave a list that writes nothing.
	const bool aligned = (((uintptr_t)tables_memory % DRAW_LIST_MEMORY_ALIGN) == 0) &&
	    (((uintptr_t)sort_memory % DRAW_LIST_SORT_ALIGN) == 0);
	// The SCU's DMA, which takes the list to VDP1 VRAM, doesn't reach low work RAM (#110). The mask takes the
	// partition's bits (cached, uncached, purge) off the address.
	const bool low = ((uintptr_t)tables_memory & _PHYSICAL_MB_MASK) == LWRAM(0);
	const uint32_t region = __draw_list_region_count_get();
	const uint32_t count = (tables < region) ? tables : region;
	const bool enough = count >= (DRAW_LIST_PREAMBLE_COUNT + DRAW_LIST_END_COUNT);

	assert(aligned && "draw_list: the list's memory is not aligned");
	assert(!low && "draw_list: the tables can't be in low work RAM, which the SCU's DMA doesn't reach");
	assert(enough && "draw_list: fewer tables than the preamble and the end");

	if (!aligned || low || !enough) {
		return _arrays_none();
	}

	uint16_t * const sort = sort_memory;

	return __draw_list_arrays_set(tables_memory, sort, sort + count, sort + (2 * count), count, NULL);
}

bool
draw_list_memory_init(void *memory, uint16_t tables)
{
	void * const sort = (memory == NULL) ? NULL : ((uint8_t *)memory + DRAW_LIST_TABLES_SIZE(tables));

	return draw_list_memory_split_init(memory, sort, tables);
}

uint16_t
draw_list_capacity_get(void)
{
	return _capacity;
}

uint16_t
draw_list_count_get(void)
{
	return (uint16_t)_list.count;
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
	// A list with no tables: nothing to open, and nothing is written.
	if (_no_tables) {
		_refused = 0;

		return;
	}

	assert(_list.tables != NULL);

	// The previous list's transfer to VDP1 VRAM reads _list.tables; it must have ended before they are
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

	assert(!_frames.pending && "draw_list: the list submitted was not shown");
	// What a list begun and not sent took of the region.
	_frames.made.pieces = 0;
	_frames.made.tables = 0;
	_frames.runs_count = 0;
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

	vdp1_env_preamble_populate(_list.tables, coords);

	_list.count = DRAW_LIST_PREAMBLE_COUNT;

	// The preamble's user clip and local coordinates are the first window's, with no far limit.
	_window_start();
	_list.window_far = DRAW_LIST_FAR_NONE;
	_refused = 0;
	_system_clip = coords->system_clip;

	_opened++;
	_runs_owed = 0;
}

bool
draw_list_window_open(const draw_list_window_t *window)
{
	assert(window != NULL);

	if (_no_tables) {
		_refused++;

		return false;
	}

	assert((_list.count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	if (!_window_check(window)) {
		return false;
	}

	if (_list.count == _list.window_first) {
		// The window open now has no table: the new one's two tables are written over its two, which draws
		// the same, as nothing is drawn between them (§7.2, p. 113; §7.3, p. 117).
		_window_clip_write(&_list.tables[_list.window_first - _WINDOW_CLIP_BACK], window);
		_window_local_write(&_list.tables[_list.window_first - _WINDOW_LOCAL_BACK], window);
	} else {
		if (!_room_check(DRAW_LIST_WINDOW_COUNT)) {
			return false;
		}

		_window_sort();

		_window_clip_write(&_list.tables[_list.count], window);
		_window_local_write(&_list.tables[_list.count + 1], window);

		_list.count += DRAW_LIST_WINDOW_COUNT;
		_window_start();
	}

	_list.window_far = window->far;

	return true;
}

static bool _sprite_rules(const draw_list_sprite_t *sprite);

// Every rule of an added sprite, in order: the assert that names the first one broken, or the refusal. The add comes
// here only with a sprite its short path didn't take, so no other add pays what a rule costs here (#929).
static bool
_sprite_check(const draw_list_sprite_t *sprite, uint16_t depth)
{
	assert(sprite != NULL);
	assert((sprite->form < DRAW_LIST_FORM_COUNT) && "draw_list: unknown sprite form");

	// A list with no tables refuses in both modes: it isn't a full list, and init's false already said it.
	if (_no_tables) {
		_refused++;

		return false;
	}

	assert((_list.count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	// Past the window's far limit: not added, before any other work, as a program culls with it.
	if (depth > _list.window_far) {
		return false;
	}

	return _sprite_rules(sprite) && _room_check(1);
}

// What a sprite has to meet in any list, the frame's or a kept run's.
static bool
_sprite_rules(const draw_list_sprite_t *sprite)
{
	if (!_sprite_points_check(sprite)) {
		return false;
	}

	_draw_mode_check(sprite->draw_mode);
	_hss_check(sprite->draw_mode, sprite->form != DRAW_LIST_FORM_NORMAL);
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

	return true;
}

// A sprite's table a field at a time, whatever the fields hold: for one that breaks a rule only an assert names, in a
// program built without them (LIBJANUS_DEBUG_RELEASE 0), where an add has always written it as it is.
static void
_sprite_table(vdp1_cmdt_t *cmdt, const draw_list_sprite_t *sprite)
{
	memset(cmdt, 0, sizeof(*cmdt));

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
}

static void
_sprite_write(const draw_list_sprite_t *sprite, uint16_t depth)
{
	const uint32_t count = _list.count;

	_sprite_table(&_list.tables[count], sprite);
	_table_commit(count, depth);
}

// The end of the short path for a sprite it didn't take; a tail call, so the path saves no register for it. The check
// is worked out outside the assert: without asserts it still refuses, and counts what it refuses. With them a rule
// broken has stopped the program or refused the sprite by the time it returns, so one that passes is one the short path
// left out by mistake.
static bool __noinline
_sprite_refuse(const draw_list_sprite_t *sprite, uint16_t depth)
{
	const bool passed = _sprite_check(sprite, depth);

	assert(!passed && "draw_list: an add's short path refused what its rules allow");

	if (passed) {
		_sprite_write(sprite, depth);
	}

	return passed;
}

bool
draw_list_sprite_add(const draw_list_sprite_t *sprite, uint16_t depth)
{
	const uint32_t count = _list.count;
	_pair_t * const table = (_pair_t *)&_list.tables[count];
	const _pair_t * const points = (const _pair_t *)sprite->points;

	// The short path (#929): each rule of _sprite_check is a test here, and a sprite that fails any goes there. The
	// table is written once, a longword at a time and as its words are known: until _table_commit it isn't in the
	// list, so what a refused sprite left in it is never read.
	if ((sprite == NULL) || ((count - DRAW_LIST_PREAMBLE_COUNT) >= _list.room) || (depth > _list.window_far)) {
		goto check;
	}

	const uint32_t character = sprite->char_base - VDP1_VRAM(0);
	const uint32_t size = *(const _pair_t *)&sprite->width;

	if (((character & _OFFSET_WRONG) != 0) || ((size & _SIZE_WRONG) != 0) || ((size >> 16) == 0) ||
	    ((size & 0xFFFF) == 0)) {
		goto check;
	}

	// CMDSRCA is the address / 8 (§6.5, p. 103) and CMDSIZE the width / 8 in bits 13 to 8 and the height (Table 8.5,
	// p. 149).
	table[_PAIR_SRCA_SIZE] = _HIGH(character >> 3) | ((size >> 16) << 5) | (size & 0xFF);

	uint32_t mode_color = *(const _pair_t *)&sprite->draw_mode;
	const uint32_t mode = mode_color >> 16;
	const uint32_t color_mode = (mode & _PMOD_COLOR_MODE) >> _PMOD_COLOR_MODE_SHIFT;
	uint32_t gouraud = 0;

	if (color_mode == VDP1_CMDT_CM_CLUT_16) {
		const uint32_t lut = sprite->lut_base - VDP1_VRAM(0);

		if ((lut & _OFFSET_WRONG) != 0) {
			goto check;
		}

		// CMDCOLR is the lookup table's address / 8 (§6.4, p. 101).
		mode_color = _HIGH(mode) | (lut >> 3);
	} else if (color_mode == VDP1_CMDT_CM_RGB_32768) {
		if (vdp1_env_get()->bpp == VDP1_ENV_BPP_8) {
			goto check;
		}

		mode_color = _HIGH(mode);
	} else if ((color_mode > VDP1_CMDT_CM_RGB_32768) || ((mode_color & _color_bank_mask[color_mode]) != 0)) {
		goto check;
	}

	if ((mode & _PMOD_RULED) != 0) {
		const uint32_t offset = sprite->gouraud_base - VDP1_VRAM(0);

		if ((((mode & _PMOD_HSS) != 0) && (sprite->form == DRAW_LIST_FORM_NORMAL)) ||
		    !_mode_passes(mode, offset, (color_mode == VDP1_CMDT_CM_CLUT_16) ||
		    (color_mode == VDP1_CMDT_CM_RGB_32768))) {
			goto check;
		}

		if (_mode_gouraud(mode)) {
			gouraud = _HIGH(offset >> 3);
		}
	}

	table[_PAIR_PMOD_COLR] = mode_color;
	table[_PAIR_GRDA] = gouraud;

	const uint32_t a = points[0];
	uint32_t ctrl = sprite->flip;

	if ((_VERTEX_BITS(a) & _VERTEX_WRONG) != 0) {
		goto check;
	}

	table[_PAIR_A] = a;

	// The vertices each form reads (Table 6.6, p. 105); the others are 0.
	if (sprite->form == DRAW_LIST_FORM_NORMAL) {
		table[_PAIR_B] = 0;
		table[_PAIR_C] = 0;
		table[_PAIR_D] = 0;
		ctrl |= VDP1_CMDT_NORMAL_SPRITE;
	} else {
		const uint32_t b = points[1];

		switch (sprite->form) {
		case DRAW_LIST_FORM_SCALED_ZOOM:
			// The nine zoom points' codes are 5 to FH less 8 and CH (Figure 6.1, p. 73).
			if (((b & _ZOOM_WRONG) != 0) || (sprite->zoom_point < VDP1_CMDT_ZOOM_POINT_UPPER_LEFT) ||
			    (sprite->zoom_point > VDP1_CMDT_ZOOM_POINT_LOWER_RIGHT) || ((sprite->zoom_point & 3) == 0)) {
				goto check;
			}

			table[_PAIR_B] = b;
			table[_PAIR_C] = 0;
			table[_PAIR_D] = 0;
			ctrl |= VDP1_CMDT_SCALED_SPRITE | ((uint32_t)sprite->zoom_point << 8);
			break;
		case DRAW_LIST_FORM_SCALED_CORNERS:
			if ((_VERTEX_BITS(b) & _VERTEX_WRONG) != 0) {
				goto check;
			}

			table[_PAIR_B] = 0;
			table[_PAIR_C] = b;
			table[_PAIR_D] = 0;
			ctrl |= VDP1_CMDT_SCALED_SPRITE;
			break;
		case DRAW_LIST_FORM_DISTORTED: {
			const uint32_t c = points[2];
			const uint32_t d = points[3];

			if (((_VERTEX_BITS(b) | _VERTEX_BITS(c) | _VERTEX_BITS(d)) & _VERTEX_WRONG) != 0) {
				goto check;
			}

			table[_PAIR_B] = b;
			table[_PAIR_C] = c;
			table[_PAIR_D] = d;
			ctrl |= VDP1_CMDT_DISTORTED_SPRITE;
			break;
		}
		default:
			goto check;
		}
	}

	table[_PAIR_CTRL_LINK] = _HIGH(ctrl);
	_table_commit(count, depth);

	return true;

check:
	return _sprite_refuse(sprite, depth);
}

void
__draw_list_again_get(draw_list_again_t *again)
{
	const _pair_t * const table = (const _pair_t *)&_list.tables[_list.count - 1];

	again->mode_color = table[_PAIR_PMOD_COLR];
	again->size = table[_PAIR_SRCA_SIZE] & 0xFFFF;
}

bool
__draw_list_sprite_again(const draw_list_again_t *again, vdp1_vram_t char_base, uint32_t corner, uint16_t depth)
{
	const uint32_t count = _list.count;
	const uint32_t character = char_base - VDP1_VRAM(0);

	if (((count - DRAW_LIST_PREAMBLE_COUNT) >= _list.room) || ((character & _OFFSET_WRONG) != 0) ||
	    ((_VERTEX_BITS(corner) & _VERTEX_WRONG) != 0)) {
		return false;
	}

	_pair_t * const table = (_pair_t *)&_list.tables[count];

	table[_PAIR_CTRL_LINK] = _HIGH(VDP1_CMDT_NORMAL_SPRITE);
	table[_PAIR_PMOD_COLR] = again->mode_color;
	table[_PAIR_SRCA_SIZE] = _HIGH(character >> 3) | again->size;
	table[_PAIR_A] = corner;
	table[_PAIR_B] = 0;
	table[_PAIR_C] = 0;
	table[_PAIR_D] = 0;
	table[_PAIR_GRDA] = 0;

	// As deep as the one before it, so the window's order doesn't change.
	_list.depths[count] = depth;
	_list.count = count + 1;

	return true;
}

static bool _shape_rules(const draw_list_shape_t *shape);

// Every rule of an added shape, as _sprite_check.
static bool
_shape_check(const draw_list_shape_t *shape, uint16_t depth)
{
	assert(shape != NULL);
	assert((shape->kind < DRAW_LIST_SHAPE_KIND_COUNT) && "draw_list: unknown shape kind");

	// A list with no tables refuses in both modes: it isn't a full list, and init's false already said it.
	if (_no_tables) {
		_refused++;

		return false;
	}

	assert((_list.count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	// Past the window's far limit: not added, before any other work, as a program culls with it.
	if (depth > _list.window_far) {
		return false;
	}

	return _shape_rules(shape) && _room_check(1);
}

// As _sprite_rules.
static bool
_shape_rules(const draw_list_shape_t *shape)
{
	if (!_shape_points_check(shape)) {
		return false;
	}

	_draw_mode_check(shape->draw_mode);
	_hss_check(shape->draw_mode, false);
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

	return true;
}

// As _sprite_write.
static void
_shape_table(vdp1_cmdt_t *cmdt, const draw_list_shape_t *shape)
{
	memset(cmdt, 0, sizeof(*cmdt));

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
}

static void
_shape_write(const draw_list_shape_t *shape, uint16_t depth)
{
	const uint32_t count = _list.count;

	_shape_table(&_list.tables[count], shape);
	_table_commit(count, depth);
}

// As _sprite_refuse.
static bool __noinline
_shape_refuse(const draw_list_shape_t *shape, uint16_t depth)
{
	const bool passed = _shape_check(shape, depth);

	assert(!passed && "draw_list: an add's short path refused what its rules allow");

	if (passed) {
		_shape_write(shape, depth);
	}

	return passed;
}

bool
draw_list_shape_add(const draw_list_shape_t *shape, uint16_t depth)
{
	const uint32_t count = _list.count;
	_pair_t * const table = (_pair_t *)&_list.tables[count];
	const _pair_t * const points = (const _pair_t *)shape->points;

	// The short path, as draw_list_sprite_add's.
	if ((shape == NULL) || ((count - DRAW_LIST_PREAMBLE_COUNT) >= _list.room) || (depth > _list.window_far) ||
	    (shape->kind >= DRAW_LIST_SHAPE_KIND_COUNT)) {
		goto check;
	}

	const uint32_t color_mode_pair = *(const _pair_t *)&shape->color;
	uint32_t gouraud = 0;

	// The colour mode is 0 (§7.7, p. 126).
	if ((color_mode_pair & (_PMOD_RULED | _PMOD_COLOR_MODE)) != 0) {
		const uint32_t offset = shape->gouraud_base - VDP1_VRAM(0);

		// A calculation needs an RGB code, whose MSB is set (§7.7, p. 126).
		if (((color_mode_pair & (_PMOD_COLOR_MODE | _PMOD_HSS)) != 0) ||
		    !_mode_passes(color_mode_pair & 0xFFFF, offset, (color_mode_pair >> 31) != 0)) {
			goto check;
		}

		if (_mode_gouraud(color_mode_pair)) {
			gouraud = _HIGH(offset >> 3);
		}
	}

	// ECD and SPD are 1 for these commands (§7.7's table), as vdp1_cmdt_draw_mode_set sets them.
	table[_PAIR_PMOD_COLR] = ((color_mode_pair << 16) | (color_mode_pair >> 16)) | _HIGH(_PMOD_ECD_SPD);
	table[_PAIR_SRCA_SIZE] = 0;
	table[_PAIR_GRDA] = gouraud;

	const uint32_t a = points[0];
	const uint32_t b = points[1];
	uint32_t c = 0;
	uint32_t d = 0;
	uint32_t bits = _VERTEX_BITS(a) | _VERTEX_BITS(b);

	if (shape->kind != DRAW_LIST_SHAPE_LINE) {
		c = points[2];
		d = points[3];
		bits |= _VERTEX_BITS(c) | _VERTEX_BITS(d);
	}

	if ((bits & _VERTEX_WRONG) != 0) {
		goto check;
	}

	table[_PAIR_A] = a;
	table[_PAIR_B] = b;
	table[_PAIR_C] = c;
	table[_PAIR_D] = d;
	table[_PAIR_CTRL_LINK] = _HIGH(VDP1_CMDT_POLYGON + shape->kind);
	_table_commit(count, depth);

	return true;

check:
	return _shape_refuse(shape, depth);
}

bool
__draw_list_box_add(uint32_t upper_left, uint32_t lower_right, uint16_t color, uint16_t depth)
{
	const uint32_t count = _list.count;
	const uint32_t upper_right = (lower_right & 0xFFFF0000) | (upper_left & 0xFFFF);
	const uint32_t lower_left = (upper_left & 0xFFFF0000) | (lower_right & 0xFFFF);

	// The rules a polygon of these vertices and this draw mode can break.
	if (((count - DRAW_LIST_PREAMBLE_COUNT) >= _list.room) || (depth > _list.window_far)) {
		draw_list_shape_t shape = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = color };
		_pair_t * const points = (_pair_t *)shape.points;

		points[0] = upper_left;
		points[1] = upper_right;
		points[2] = lower_right;
		points[3] = lower_left;

		return _shape_refuse(&shape, depth);
	}

	_pair_t * const table = (_pair_t *)&_list.tables[count];

	table[_PAIR_CTRL_LINK] = _HIGH(VDP1_CMDT_POLYGON);
	table[_PAIR_PMOD_COLR] = _HIGH(_PMOD_ECD_SPD) | color;
	table[_PAIR_SRCA_SIZE] = 0;
	table[_PAIR_A] = upper_left;
	table[_PAIR_B] = upper_right;
	table[_PAIR_C] = lower_right;
	table[_PAIR_D] = lower_left;
	table[_PAIR_GRDA] = 0;
	_table_commit(count, depth);

	return true;
}

// Whether the frame of room has any of the tables from lo to hi.
static bool
_room_overlaps(const _room_t *room, uint32_t lo, uint32_t hi)
{
	for (uint32_t i = 0; i < room->pieces; i++) {
		if ((lo < room->hi[i]) && (hi > room->lo[i])) {
			return true;
		}
	}

	return false;
}

// Whether count tables at at are in the region and no frame's.
static bool
_frames_free(uint32_t at, uint32_t count)
{
	// Unsigned: an at before the region is past its length.
	if ((at - _frames.first) > (_frames.size - count)) {
		return false;
	}

	return !_room_overlaps(&_frames.made, at, at + count) && !_room_overlaps(&_frames.shown, at, at + count) &&
	    !_room_overlaps(&_frames.old, at, at + count);
}

// The place of count tables of the frame being made, or 0. Each frame grows from its end of the region. With three
// frames about, that place may be another's: then the free one nearest to an end is taken, so that what the frames
// after this one find free is in as few pieces as it can.
static uint32_t
_frames_place(uint32_t count)
{
	if (count > _frames.size) {
		return 0;
	}

	const uint32_t end = _frames.first + _frames.size;
	const uint32_t used = _frames.made.tables;
	const uint32_t at = _frames.top ? (_frames.first + _frames.size - used - count) :
	    (_frames.first + used);

	if (_frames_free(at, count)) {
		return at;
	}

	const _room_t * const rooms[] = { &_frames.made, &_frames.shown, &_frames.old };
	uint32_t best = 0;
	uint32_t best_from = UINT32_MAX;

	// A free place nearest to an end starts at one or ends at one, or lies against a frame's piece.
	for (uint32_t room = 0; room < 3; room++) {
		for (uint32_t i = 0; i <= rooms[room]->pieces; i++) {
			const bool ends = (i == rooms[room]->pieces);
			const uint32_t candidates[2] = {
				ends ? _frames.first : rooms[room]->hi[i],
				ends ? (end - count) : (rooms[room]->lo[i] - count)
			};

			for (uint32_t c = 0; c < 2; c++) {
				if (!_frames_free(candidates[c], count)) {
					continue;
				}

				const uint32_t low = candidates[c] - _frames.first;
				const uint32_t high = end - candidates[c] - count;
				const uint32_t from = (low < high) ? low : high;

				if (from < best_from) {
					best = candidates[c];
					best_from = from;
				}
			}
		}
	}

	return best;
}

// The frame being made has the tables from lo to hi too.
static void
_room_add(uint32_t lo, uint32_t hi)
{
	_room_t * const room = &_frames.made;

	room->tables += (uint16_t)(hi - lo);

	for (uint32_t i = 0; i < room->pieces; i++) {
		if (room->hi[i] == lo) {
			room->hi[i] = (uint16_t)hi;

			return;
		}

		if (room->lo[i] == hi) {
			room->lo[i] = (uint16_t)lo;

			return;
		}
	}

	assert((room->pieces <= DRAW_LIST_RUN_REGION_MAX) && "draw_list: a frame in too many pieces of the region");

	room->lo[room->pieces] = (uint16_t)lo;
	room->hi[room->pieces] = (uint16_t)hi;
	room->pieces++;
}

// The change that draw_list_show() left the automatic interval to make: after it nothing reads the list before.
static void
_frames_change_wait(void)
{
	if (_frames.old.pieces != 0) {
		vdp1_sync_wait();
		_frames.old.pieces = 0;
	}
}

// count tables of the region for the frame being made: the table number they start at, or 0 when there is no room.
// What no frame has is taken at once; else the change still to come is waited for, and then, but in the automatic
// interval, which draws the list shown again every field (ST-013-R3 §4.2, p. 38), the frame shown: until the VDP1 has
// drawn it and the buffers have changed (vdp1_sync_wait).
static uint32_t
_frames_take(uint32_t count)
{
	// The sync that draw_list_show() started ends at the change. The look leaves the interrupt mask as it is (#1209):
	// with it raised, a change that is pending is found by the wait below, which unmasks.
	if ((_frames.old.pieces != 0) && !__vdp1_sync_pending()) {
		_frames.old.pieces = 0;
	}

	uint32_t at = _frames_place(count);

	if ((at == 0) && (_frames.old.pieces != 0)) {
		_frames_change_wait();
		at = _frames_place(count);
	}

	if ((at == 0) && (_frames.shown.pieces != 0) && (vdp1_sync_interval_get() != 0)) {
		vdp1_sync_wait();
		_frames.shown.pieces = 0;
		at = _frames_place(count);
	}

	if (at == 0) {
		assert((_mode == DRAW_LIST_MODE_REFUSE) && "draw_list: the frame doesn't fit in the frames' region");
		_refused++;

		return 0;
	}

	_room_add(at, at + count);

	return at;
}

static uint32_t _run_number(const draw_list_run_t *run, uint32_t place, uint32_t index);

// The calls of the region's runs, once their places are known: each has in CMDXA its run, counted from 1, and in
// CMDLINK its part. CMDXA is 0 in every other call of draw_list's, and a skipped table's other words aren't read
// (ST-013-R3 §6.1, p. 70). A run that had no room, or none taken, isn't called.
static void
_runs_patch(uint32_t tables)
{
	for (uint32_t i = DRAW_LIST_PREAMBLE_COUNT; i < tables; i++) {
		vdp1_cmdt_t * const cmdt = &_list.tables[i];

		if ((cmdt->cmd_ctrl != VDP1_CMDT_LINK_TYPE_SKIP_CALL) || (cmdt->cmd_xa == 0)) {
			continue;
		}

		const draw_list_run_t * const run = _frames.runs[cmdt->cmd_xa - 1];

		if (run->room && (run->taken == _opened)) {
			cmdt->cmd_link = (uint16_t)(_run_number(run, 0, cmdt->cmd_link) << 2);
		} else {
			cmdt->cmd_ctrl = VDP1_CMDT_LINK_TYPE_SKIP_NEXT;
			cmdt->cmd_link = 0;
		}

		cmdt->cmd_xa = 0;
	}
}

// Table 0 goes to the list: CMDLINK is the address / 8, a table's number times 4 (ST-013-R3 §6.2, p. 78). Written
// before CMDCTRL: a table that ends the list or goes on to the next one doesn't read it, so no moment has a jump to a
// wrong place. From the first list on the one word that changes is CMDLINK.
static void
_frames_link_write(uint16_t link)
{
	volatile uint16_t * const table = (volatile uint16_t *)VDP1_VRAM(0);

	table[1] = link;
	table[0] = VDP1_CMDT_LINK_TYPE_SKIP_ASSIGN;
}

// libjanus's V-blank-in handler calls this before it applies the VDP2 commit (vdp_sync.c): true when the link was
// written, and the commit asked for with it waits for the next V blank.
bool __draw_list_vblank_in(void);

bool
__draw_list_vblank_in(void)
{
	if (!_frames.armed) {
		return false;
	}

	_frames_link_write(_frames.link);
	_frames.armed = false;

	return true;
}

void
draw_list_frames_set(vdp1_vram_t vram, uint16_t tables)
{
	// The last list sent is read where it is until it is drawn and shown.
	vdp1_sync_put_wait();
	vdp1_sync_wait();

	_frames.first = 0;
	_frames.size = 0;
	_frames.sent = _serial - 1;
	_frames.made = (_room_t){ .pieces = 0 };
	_frames.shown = (_room_t){ .pieces = 0 };
	_frames.old = (_room_t){ .pieces = 0 };
	_frames.armed = false;
	_frames.top = false;
	_frames.pending = false;

	if (tables == 0) {
		return;
	}

	const uint32_t offset = vram - VDP1_VRAM(0);

	// Table 0 is the one that says which list is drawn, and CMDLINK holds addresses on 20H-byte boundaries below
	// 80000H (ST-013-R3 §6.2, p. 78; §5.4, p. 66).
	assert((offset >= sizeof(vdp1_cmdt_t)) && ((offset % sizeof(vdp1_cmdt_t)) == 0) &&
	    "draw_list: the frames' region is table 0 or not on a 20H-byte boundary");
	assert(((offset < 0x80000) && (((uint32_t)tables * sizeof(vdp1_cmdt_t)) <= (0x80000 - offset))) &&
	    "draw_list: the frames' region goes beyond 80000H");

	_frames.first = offset / sizeof(vdp1_cmdt_t);
	_frames.size = tables;

	// Nothing is drawn until the first list is shown: table 0 ends the list.
	*(volatile uint16_t *)VDP1_VRAM(0) = _CTRL_END;
}

void
draw_list_show(void)
{
	assert((_frames.size != 0) && "draw_list: draw_list_frames_set first");

	if (!_frames.pending) {
		return;
	}

	// The list shown before is drawn and on the screen: one change at a time.
	vdp1_sync_wait();

	const uint16_t link = (uint16_t)(_frames.list << 2);

	if (vdp1_sync_interval_get() != 0) {
		_frames_link_write(link);

		// The list is in VDP1 VRAM already: the sync is told of a put, and draws it.
		vdp1_sync_force_put();
		vdp1_sync_render();
		vdp1_sync();

		// Nothing reads the list before any more.
		_frames.old.pieces = 0;
	} else {
		// The VDP1 starts from table 0 at every change (ST-013-R3 §4.2, p. 38): the link written in a V blank is read by
		// the drawing that starts at its end. The V-blank-in handler writes it, and the sync ends at that V blank's end.
		vdp1_sync_force_put();
		vdp1_sync_render();

		const uint32_t sr_mask = cpu_intc_mask_get();
		cpu_intc_mask_set(15);

		vdp1_sync();
		_frames.link = link;
		_frames.armed = true;

		cpu_intc_mask_set(sr_mask);

		// Until the change the VDP1 draws the list before.
		_frames.old = _frames.shown;
	}

	_frames.shown = _frames.made;
	_frames.made.pieces = 0;
	_frames.made.tables = 0;
	_frames.top = !_frames.top;
	_frames.pending = false;
}

void
draw_list_submit(void)
{
	// A list with no tables sends nothing: VDP1 VRAM keeps what it had.
	if (_no_tables) {
		return;
	}

	assert(_list.tables != NULL);
	assert((_list.count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	assert((_runs_owed == 0) && "draw_list: a called run added to the list was not sent");

	// The windows before it were sorted when the next one opened.
	_window_sort();

	// The end: a zeroed table with the end bit set.
	vdp1_cmdt_t *end = &_list.tables[_list.count];

	memset(end, 0, sizeof(*end));
	vdp1_cmdt_end_set(end);

	const uint16_t tables = (uint16_t)(_list.count + DRAW_LIST_END_COUNT);

	assert((tables <= _capacity) &&
	    "draw_list: the list with the end is longer than the command table region");

	if (_frames.size == 0) {
		vdp1_sync_cmdt_put(_list.tables, tables, 0);
		vdp1_sync_render();
	} else {
		if (_frames.runs_count != 0) {
			_runs_patch(tables);
		}

		const uint32_t at = _frames_take(tables);

		if (at != 0) {
			// Nothing of the sync is touched, so the list the VDP1 is drawing is neither waited for nor written
			// over (#1106).
			vdp1_sync_cmdt_unread_put(_list.tables, tables, (uint16_t)at);
			_frames.list = at;
			_frames.sent = _serial;
			_frames.pending = true;
		} else {
			_frames.made.pieces = 0;
			_frames.made.tables = 0;
		}
	}

	_serial++;
	_opened++;
}

// See-through sprites and shapes (#1164): the VDP2 blends the sprite layer with the screens, and the VDP1 has written
// over what was under them in the frame buffer, so what they cover is added again after them, inside their box.

// The smallest and the largest of the count vertices' coordinates.
static inline void __always_inline
_vertices_box(const int16_vec2_t *vertices, uint32_t count, _box_t *box)
{
	// In registers until the end: writing the box at each vertex cost the call a third more a distorted sprite.
	int32_t x0 = vertices[0].x;
	int32_t y0 = vertices[0].y;
	int32_t x1 = x0;
	int32_t y1 = y0;

#pragma GCC unroll 3
	for (uint32_t i = 1; i < count; i++) {
		const int32_t x = vertices[i].x;
		const int32_t y = vertices[i].y;

		x0 = (x < x0) ? x : x0;
		x1 = (x > x1) ? x : x1;
		y0 = (y < y0) ? y : y0;
		y1 = (y > y1) ? y : y1;
	}

	*box = (_box_t){ .x0 = x0, .y0 = y0, .x1 = x1, .y1 = y1 };
}

// One side of a scaled sprite by its zoom point, of the coordinate and display width at (Figure 6.2, p. 75): from it,
// around it or up to it, the fraction dropped.
static inline void __always_inline
_zoom_span(int32_t at, int32_t width, uint32_t side, int32_t *low, int32_t *high)
{
	if (side == _ZOOM_SIDE_LOW) {
		*low = at;
		*high = at + width;
	} else if (side == _ZOOM_SIDE_CENTER) {
		*low = at - (width / 2);
		*high = at + ((width + 1) / 2);
	} else {
		*low = at - width;
		*high = at;
	}
}

// The dots a table can draw, in its window's local coordinates, from its own words. False for one that draws nothing
// by itself: a command that isn't a sprite's or a shape's, or one that calls a kept run, whose tables are in VRAM.
static bool
_table_box(const vdp1_cmdt_t *cmdt, _box_t *box)
{
	const uint32_t ctrl = cmdt->cmd_ctrl;
	const int16_vec2_t * const vertices = cmdt->cmd_vertices;

	if ((ctrl & _CTRL_JUMP) != 0) {
		return false;
	}

	switch (ctrl & _CTRL_COMMAND) {
	case VDP1_CMDT_NORMAL_SPRITE:
		box->x0 = vertices[0].x;
		box->y0 = vertices[0].y;
		box->x1 = box->x0 + (int32_t)(((cmdt->cmd_size >> _SIZE_WIDTH_SHIFT) & _SIZE_WIDTH_MASK) *
		    _SIZE_WIDTH_UNIT) - 1;
		box->y1 = box->y0 + (int32_t)(cmdt->cmd_size & _SIZE_HEIGHT_MASK) - 1;
		return true;
	case VDP1_CMDT_SCALED_SPRITE: {
		const uint32_t zoom = (ctrl >> _CTRL_ZOOM_SHIFT) & _CTRL_ZOOM_MASK;

		if (zoom == 0) {
			// Vertices A and C (§7.5, p. 120).
			const int16_vec2_t corners[2] = { vertices[0], vertices[2] };

			_vertices_box(corners, 2, box);
		} else {
			_zoom_span(vertices[0].x, vertices[1].x, zoom & _ZOOM_SIDE_MASK, &box->x0, &box->x1);
			_zoom_span(vertices[0].y, vertices[1].y, zoom >> _ZOOM_SIDE_SHIFT, &box->y0, &box->y1);
		}
		return true;
	}
	case VDP1_CMDT_DISTORTED_SPRITE:
	case VDP1_CMDT_POLYGON:
	case VDP1_CMDT_POLYLINE:
		_vertices_box(vertices, 4, box);
		return true;
	case VDP1_CMDT_LINE:
		_vertices_box(vertices, 2, box);
		return true;
	default:
		return false;
	}
}

// Whether a table's box meets clip. A normal sprite, most of a 2D program's tables, is asked without _table_box's work,
// and one right of the clip or under it without reading its size.
static inline bool __always_inline
_table_meets(const vdp1_cmdt_t *cmdt, const _box_t *clip)
{
	if (__builtin_expect((cmdt->cmd_ctrl & (_CTRL_JUMP | _CTRL_COMMAND)) == VDP1_CMDT_NORMAL_SPRITE, 1)) {
		const int32_t x = cmdt->cmd_xa;
		const int32_t y = cmdt->cmd_ya;

		if ((x > clip->x1) || (y > clip->y1)) {
			return false;
		}

		const uint32_t size = cmdt->cmd_size;
		const int32_t width = (int32_t)(((size >> _SIZE_WIDTH_SHIFT) & _SIZE_WIDTH_MASK) * _SIZE_WIDTH_UNIT);

		return ((x + width) > clip->x0) && ((y + (int32_t)(size & _SIZE_HEIGHT_MASK)) > clip->y0);
	}

	_box_t box;

	return _table_box(cmdt, &box) && (box.x0 <= clip->x1) && (box.x1 >= clip->x0) && (box.y0 <= clip->y1) &&
	    (box.y1 >= clip->y0);
}

// The indices, into _order, of the tables of the window open now that the one at see covers inside clip, in the order
// the VDP1 draws them: a larger depth first, equal ones as they were added.
static uint32_t
_under_find(uint32_t see, uint16_t depth, const _box_t *clip)
{
	const vdp1_cmdt_t * const tables = _list.tables;
	const uint16_t * const depths = _list.depths;
	// A copy, so that the writes to _order don't make the loop read the clip again.
	const _box_t inside = *clip;
	uint32_t found = 0;

	for (uint32_t i = _list.window_first; i < see; i++) {
		const vdp1_cmdt_t * const cmdt = &tables[i];

		// Nearer than the see-through one, it is drawn over it.
		if ((depths[i] < depth) || !_table_meets(cmdt, &inside)) {
			continue;
		}

		// A marked one is see-through, a copy or the erase's cover, which drawn again would erase the see-through one; one
		// drawn outside the user clip (Cmod) would need that clip and the box at once, and the VDP1 keeps one. Asked after
		// the box: the mark is in the table's second cache line, which a table that doesn't meet then doesn't read.
		if ((cmdt->reserved != 0) || ((cmdt->cmd_pmod & _PMOD_CMOD) != 0)) {
			continue;
		}

		uint32_t at = found++;

		while ((at > 0) && (depths[_order[at - 1]] < depths[i])) {
			_order[at] = _order[at - 1];
			at--;
		}

		_order[at] = (uint16_t)i;
	}

	return found;
}

// Adds, after the see-through table just added, a user clip to the smaller of its box and the window's clip, the
// tables under it that meet it, drawn inside that clip, and the window's clip again. All at its depth: the sort keeps
// equal depths as added, so they stay after it.
static void
_under_redraw(uint16_t depth)
{
	vdp1_cmdt_t * const tables = _list.tables;
	const uint32_t see = _list.count - 1;
	const vdp1_cmdt_t * const window_clip = &tables[_list.window_first - _WINDOW_CLIP_BACK];
	const int16_vec2_t local = tables[_list.window_first - _WINDOW_LOCAL_BACK].cmd_vertices[0];

	tables[see].reserved = _MARK_SEE_THROUGH;

	_box_t box;

	if (!_table_box(&tables[see], &box)) {
		return;
	}

	// The window's clip is in frame buffer coordinates (§7.3, p. 117): into the local ones the tables are in.
	const int32_t left = window_clip->cmd_vertices[0].x - local.x;
	const int32_t top = window_clip->cmd_vertices[0].y - local.y;
	const int32_t right = window_clip->cmd_vertices[2].x - local.x;
	const int32_t bottom = window_clip->cmd_vertices[2].y - local.y;

	box.x0 = (box.x0 > left) ? box.x0 : left;
	box.y0 = (box.y0 > top) ? box.y0 : top;
	box.x1 = (box.x1 < right) ? box.x1 : right;
	box.y1 = (box.y1 < bottom) ? box.y1 : bottom;

	if ((box.x0 > box.x1) || (box.y0 > box.y1)) {
		return;
	}

	const uint32_t found = _under_find(see, depth, &box);

	if (found == 0) {
		return;
	}

	// The list's free tables, the end apart. With no room for them all, as many of the farthest as fit between the two
	// clips, and each one left out is counted.
	const uint32_t room = _capacity - DRAW_LIST_END_COUNT - _list.count;
	uint32_t fit = found;

	if ((found + _SEE_THROUGH_CLIPS) > room) {
		fit = (room > _SEE_THROUGH_CLIPS) ? (room - _SEE_THROUGH_CLIPS) : 0;

		if (_mode == DRAW_LIST_MODE_STOP) {
			assert(0 && "draw_list: more tables than the command table region holds");
		}

		_refused += (uint16_t)(found - fit);

		if (fit == 0) {
			return;
		}
	}

	const draw_list_window_t under = {
		.clip_ul = { .x = (int16_t)(box.x0 + local.x), .y = (int16_t)(box.y0 + local.y) },
		.clip_lr = { .x = (int16_t)(box.x1 + local.x), .y = (int16_t)(box.y1 + local.y) }
	};
	uint32_t count = _list.count;

	_window_clip_write(&tables[count], &under);
	tables[count].reserved = _MARK_COPY;
	_list.depths[count] = depth;
	count++;

	for (uint32_t i = 0; i < fit; i++) {
		_table_copy(&tables[count], &tables[_order[i]]);
		tables[count].cmd_pmod |= _PMOD_CLIP;
		tables[count].reserved = _MARK_COPY;
		_list.depths[count] = depth;
		count++;
	}

	_table_copy(&tables[count], window_clip);
	tables[count].reserved = _MARK_COPY;
	_list.depths[count] = depth;
	_list.count = count + 1;
}

bool
draw_list_see_through_sprite_add(const draw_list_sprite_t *sprite, uint16_t depth)
{
	if (!draw_list_sprite_add(sprite, depth)) {
		return false;
	}

	_under_redraw(depth);

	return true;
}

bool
draw_list_see_through_shape_add(const draw_list_shape_t *shape, uint16_t depth)
{
	if (!draw_list_shape_add(shape, depth)) {
		return false;
	}

	_under_redraw(depth);

	return true;
}

bool
draw_list_erase_cover_add(void)
{
	if (_no_tables) {
		_refused++;

		return false;
	}

	assert((_list.count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");
	// Drawn after anything, it would paint over it; in a later window, over the windows before.
	assert((_list.count == DRAW_LIST_PREAMBLE_COUNT) && "draw_list: the erase cover goes before every table");

	vdp1_cmdt_t cmdt;

	memset(&cmdt, 0, sizeof(cmdt));

	// Where the erase reaches every row there is nothing to cover, and no table is needed.
	if (!vdp1_sync_erase_cover_set(&cmdt, _list.tables[_list.window_first - _WINDOW_LOCAL_BACK].cmd_vertices[0]) ||
	    !_room_check(1)) {
		return false;
	}

	cmdt.reserved = _MARK_ERASE_COVER;

	const uint32_t count = _list.count;

	_table_copy(&_list.tables[count], &cmdt);
	// The farthest depth, and the first table of the list at it: the sort leaves it first. The window's far limit is for
	// what the program draws.
	_table_commit(count, UINT16_MAX);

	return true;
}

// Kept runs (#1144): tables in the program's VDP1 VRAM that one table of the list calls (CMDCTRL's skip call) and that
// end in a skip return (ST-013-R3 §6.1 and §6.2). Written by the CPU, a table at a time.

static_assert((VDP1_CMDT_LINK_TYPE_SKIP_CALL == 0x6000) && (VDP1_CMDT_LINK_TYPE_SKIP_RETURN == 0x7000));

// The VDP1 VRAM address of a run's place.
static inline vdp1_vram_t
_kept_place(const draw_list_kept_t *kept, uint32_t place)
{
	return kept->vram + (place * DRAW_LIST_KEPT_SIZE(kept->capacity, 1));
}

// The place being written: with two, the one the last list didn't name.
static inline uint32_t
_kept_write_place(const draw_list_kept_t *kept)
{
	return (kept->places == 2) ? (kept->named ^ 1U) : 0;
}

// The table at index of a place, whole.
static inline void
_kept_table_write(const draw_list_kept_t *kept, uint32_t place, uint32_t index, const vdp1_cmdt_t *cmdt)
{
	_table_copy((vdp1_cmdt_t *)(_kept_place(kept, place) + (index * sizeof(vdp1_cmdt_t))), cmdt);
}

static void
_kept_return_write(const draw_list_kept_t *kept, uint32_t place, uint32_t index)
{
	vdp1_cmdt_t cmdt;

	memset(&cmdt, 0, sizeof(cmdt));
	cmdt.cmd_ctrl = VDP1_CMDT_LINK_TYPE_SKIP_RETURN;

	_kept_table_write(kept, place, index, &cmdt);
}

void
draw_list_kept_init(draw_list_kept_t *kept, vdp1_vram_t vram, uint16_t capacity, uint8_t places)
{
	assert(kept != NULL);
	assert(((places == 1) || (places == 2)) && "draw_list: a kept run has 1 or 2 places");

	// CMDLINK is the address / 8 with its low 2 bits 0 (ST-013-R3 §9): 20H-byte boundaries, and below 80000H (§5.4,
	// p. 66).
	const uint32_t offset = vram - VDP1_VRAM(0);

	assert(((offset % sizeof(vdp1_cmdt_t)) == 0) && "draw_list: a kept run is not on a 20H-byte boundary");
	assert(((offset < 0x80000) && (DRAW_LIST_KEPT_SIZE(capacity, places) <= (0x80000 - offset))) &&
	    "draw_list: a kept run goes beyond 80000H");

	kept->vram = vram;
	kept->capacity = capacity;
	kept->count = 0;
	kept->named_serial = 0;
	kept->places = places;
	kept->written = 0;
	kept->named = 0;
	kept->writing = false;

	for (uint32_t place = 0; place < places; place++) {
		_kept_return_write(kept, place, 0);
	}
}

void
draw_list_kept_begin(draw_list_kept_t *kept)
{
	assert(kept != NULL);
	assert(!kept->writing && "draw_list: a kept run already being written");
	assert(((kept->places == 1) || !_frames.pending) &&
	    "draw_list: a kept run written between draw_list_submit and draw_list_show");

	if (kept->places == 2) {
		_frames_change_wait();
	}
	// The place to write is the one the list before the newest names: free only once the newest is sent.
	assert(((kept->places == 1) || (kept->named_serial != _serial)) &&
	    "draw_list: a kept run written again before the list that names it was sent");

	kept->writing = true;
	kept->count = 0;
}

// The room for one more table of a run.
static bool
_kept_room_check(const draw_list_kept_t *kept)
{
	_REFUSE_UNLESS(kept->count < kept->capacity, "draw_list: more tables than the kept run holds");

	return true;
}

bool
draw_list_kept_sprite_add(draw_list_kept_t *kept, const draw_list_sprite_t *sprite)
{
	assert((kept != NULL) && kept->writing && "draw_list: draw_list_kept_begin first");
	assert(sprite != NULL);
	assert((sprite->form < DRAW_LIST_FORM_COUNT) && "draw_list: unknown sprite form");

	if (!_sprite_rules(sprite) || !_kept_room_check(kept)) {
		return false;
	}

	vdp1_cmdt_t cmdt;

	_sprite_table(&cmdt, sprite);
	_kept_table_write(kept, _kept_write_place(kept), kept->count++, &cmdt);

	return true;
}

bool
draw_list_kept_shape_add(draw_list_kept_t *kept, const draw_list_shape_t *shape)
{
	assert((kept != NULL) && kept->writing && "draw_list: draw_list_kept_begin first");
	assert(shape != NULL);
	assert((shape->kind < DRAW_LIST_SHAPE_KIND_COUNT) && "draw_list: unknown shape kind");

	if (!_shape_rules(shape) || !_kept_room_check(kept)) {
		return false;
	}

	vdp1_cmdt_t cmdt;

	_shape_table(&cmdt, shape);
	_kept_table_write(kept, _kept_write_place(kept), kept->count++, &cmdt);

	return true;
}

void
draw_list_kept_end(draw_list_kept_t *kept)
{
	assert((kept != NULL) && kept->writing && "draw_list: draw_list_kept_begin first");

	const uint32_t place = _kept_write_place(kept);

	_kept_return_write(kept, place, kept->count);

	kept->written = (uint8_t)place;
	kept->writing = false;
}

bool
draw_list_kept_add(draw_list_kept_t *kept, uint16_t depth)
{
	assert(kept != NULL);

	if (_no_tables) {
		_refused++;

		return false;
	}

	assert((_list.count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");
	// With one place, the tables being written are the ones it would call.
	assert(((kept->places == 2) || !kept->writing) && "draw_list: a kept run of one place added while written");

	if ((depth > _list.window_far) || !_room_check(1)) {
		return false;
	}

	const uint32_t count = _list.count;
	_pair_t * const table = (_pair_t *)&_list.tables[count];
	const uint32_t link = (_kept_place(kept, kept->written) - VDP1_VRAM(0)) >> 3;

	table[_PAIR_CTRL_LINK] = _HIGH(VDP1_CMDT_LINK_TYPE_SKIP_CALL) | link;

	for (uint32_t pair = _PAIR_CTRL_LINK + 1; pair <= _PAIR_GRDA; pair++) {
		table[pair] = 0;
	}

	if (kept->named != kept->written) {
		kept->named = kept->written;
		kept->named_serial = _serial;
	}

	_table_commit(count, depth); // the call

	return true;
}

// The program's own command tables (#1180): what another library or the other SH-2 made, copied into the list or
// sent to VDP1 VRAM and called.

// CMDCTRL's bits (ST-013-R3 §6.1, p. 70): END, the jump mode (bits 14-12: bit 14 the skip, bits 13-12 next, assign,
// call, return, p. 72) and the command (bits 3-0, p. 72).
#define _CTRL_JUMP		0x3000U
#define _CTRL_COMMAND		0x000FU

static_assert((VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN == 0x1000) && (VDP1_CMDT_LINK_TYPE_SKIP_ASSIGN == 0x5000) &&
    (VDP1_CMDT_LINK_TYPE_SKIP_NEXT == 0x4000) && (VDP1_CMDT_LINK_TYPE_JUMP_CALL == 0x2000));
static_assert((VDP1_CMDT_LOCAL_COORD == 10) && (VDP1_CMDT_USER_CLIP_COORD == 8));

// Another CPU's tables are read past this one's cache (SH7604 manual, the cache-through area), so nothing is purged.
static inline const vdp1_cmdt_t *
_cmdt_uncached(const vdp1_cmdt_t *cmdt)
{
	return (const vdp1_cmdt_t *)((uintptr_t)cmdt | CPU_CACHE_THROUGH);
}

// What a table of the program's may hold: draw_list.h, "What a table may have". jump is the jump mode its form has,
// next (0000H) in order and assign (1000H) linked.
static inline void
_cmdt_rules(uint32_t ctrl, uint32_t jump)
{
	const uint32_t command = ctrl & _CTRL_COMMAND;

	assert(((ctrl & _CTRL_END) == 0) && "draw_list: a table of the program's has the end bit");
	assert(((ctrl & _CTRL_JUMP) == jump) && "draw_list: a table of the program's jumps or calls");
	assert(((command < VDP1_CMDT_USER_CLIP_COORD) || (command == VDP1_CMDT_LOCAL_COORD)) &&
	    "draw_list: a table of the program's sets a clip");

	(void)ctrl;
	(void)jump;
	(void)command;
}

// The window's local coordinate set, again after tables that set their own: the list keeps it before the window's
// first table.
static inline const vdp1_cmdt_t *
_window_local_table(void)
{
	return &_list.tables[_list.window_first - _WINDOW_LOCAL_BACK];
}

// The table after from's chain at, and its rules: at the last one the link isn't followed.
static inline uint32_t
_link_element(const vdp1_cmdt_t *cmdt, uint32_t place, uint32_t count)
{
	// CMDLINK is the address / 8: a table's number times 4 (§6.2, p. 78).
	const uint32_t element = (_cmdt_uncached(cmdt)->cmd_link >> 2) - place;

	assert((element < count) && "draw_list: a table's link leaves the array");
	(void)count;

	return element;
}

// Copies count tables to the list, in order or following links, at depth. The last word of each is draw_list's own mark
// (#1164) and not what the program's has there.
static void
_cmdts_copy(const vdp1_cmdt_t *cmdts, bool linked, uint32_t place, uint32_t first, uint32_t count, uint16_t depth)
{
	uint32_t element = first;
	uint16_t mark = 0;

	for (uint32_t i = 0; i < count; i++) {
		const vdp1_cmdt_t * const from = _cmdt_uncached(&cmdts[element]);
		const uint32_t ctrl = from->cmd_ctrl;
		const uint32_t at = _list.count;
		vdp1_cmdt_t * const to = &_list.tables[at];

		_cmdt_rules(ctrl, linked ? VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN : 0);
		_table_copy(to, from);

		if ((ctrl & _CTRL_COMMAND) == VDP1_CMDT_LOCAL_COORD) {
			mark = _MARK_OTHER_LOCAL;
		}

		to->reserved = mark;
		_table_commit(at, depth);

		if (linked) {
			to->cmd_ctrl = (uint16_t)(ctrl & ~_CTRL_JUMP);

			if ((i + 1) < count) {
				element = _link_element(&cmdts[element], place, count);
			}
		} else {
			element++;
		}
	}
}

static bool
_cmdts_add(const vdp1_cmdt_t *cmdts, bool linked, uint32_t place, uint32_t first, uint32_t count, uint16_t depth)
{
	if (_no_tables) {
		_refused++;

		return false;
	}

	assert((_list.count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	if (count == 0) {
		return true;
	}

	assert((cmdts != NULL) && (((uintptr_t)cmdts % DRAW_LIST_MEMORY_ALIGN) == 0));
	assert((first < count) && "draw_list: a table's link leaves the array");

	if (depth > _list.window_far) {
		return false;
	}

	// Whether one of them sets local coordinates is told before the room is asked for: all of them go or none.
	bool local = false;
	uint32_t element = first;

	for (uint32_t i = 0; i < count; i++) {
		const vdp1_cmdt_t * const from = _cmdt_uncached(&cmdts[element]);

		local = local || ((from->cmd_ctrl & _CTRL_COMMAND) == VDP1_CMDT_LOCAL_COORD);

		if (linked && ((i + 1) < count)) {
			element = _link_element(&cmdts[element], place, count);
		} else {
			element++;
		}
	}

	if (!_room_check((uint16_t)(count + (local ? 1 : 0)))) {
		return false;
	}

	_cmdts_copy(cmdts, linked, place, first, count, depth);

	if (local) {
		const uint32_t at = _list.count;

		_table_copy(&_list.tables[at], _window_local_table());
		_table_commit(at, depth);
	}

	return true;
}

bool
draw_list_cmdts_add(const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t depth)
{
	return _cmdts_add(cmdts, false, 0, 0, count, depth);
}

bool
draw_list_cmdts_linked_add(const vdp1_cmdt_t *cmdts, uint32_t place, uint16_t first, uint16_t count, uint16_t depth)
{
	return _cmdts_add(cmdts, true, place, first, count, depth);
}

// A called run's place, table by table (draw_list.h): one table a part that its call goes to, then for each part its
// tables, the window's local coordinates and the return. The parts follow each other, so where each starts is known
// only once the ones before it were sent; the tables the calls go to are fixed from the init.
//
// The number of a table of a run at index of a place.
static inline uint32_t
_run_number(const draw_list_run_t *run, uint32_t place, uint32_t index)
{
	const uint32_t address = run->vram + (place * DRAW_LIST_RUN_PARTS_SIZE(run->capacity, 1, run->parts)) +
	    (index * sizeof(vdp1_cmdt_t));

	return (address - VDP1_VRAM(0)) / sizeof(vdp1_cmdt_t);
}

// A table written by the CPU at index of the place being filled: CMDCTRL and CMDLINK, and for a local coordinate set
// its corner.
static void
_run_table_write(const draw_list_run_t *run, uint32_t index, uint16_t ctrl, uint16_t link, int16_vec2_t corner)
{
	vdp1_cmdt_t cmdt;

	memset(&cmdt, 0, sizeof(cmdt));
	cmdt.cmd_ctrl = ctrl;
	cmdt.cmd_link = link;
	cmdt.cmd_xa = corner.x;
	cmdt.cmd_ya = corner.y;

	// A run of the frames' region that has no place in this frame: what it had last is being drawn.
	if ((run->places == 0) && (!run->room || (run->taken != _opened))) {
		return;
	}

	_table_copy((vdp1_cmdt_t *)(VDP1_VRAM(0) + (_run_number(run, run->place, index) * sizeof(vdp1_cmdt_t))), &cmdt);
}

// The run of this list with no tables: part 0 is being filled. A run of several parts has every part's call go straight
// back, as a part that nothing is sent to draws nothing; with one part the send writes that table.
static void
_run_empty(draw_list_run_t *run)
{
	run->count = 0;
	run->part = 0;

	for (uint32_t part = 0; part < run->parts; part++) {
		run->part_first[part] = 0;
		run->part_count[part] = 0;
	}

	run->part_first[0] = run->parts;

	if (run->parts > 1) {
		for (uint32_t part = 0; part < run->parts; part++) {
			_run_table_write(run, part, VDP1_CMDT_LINK_TYPE_SKIP_RETURN, 0, run->local[part]);
		}
	}
}

// The place of this list: chosen at its first use, the one the last sent list didn't name.
static void
_run_turn(draw_list_run_t *run)
{
	assert(run != NULL);
	// Its other place is the one the list shown names, until draw_list_show().
	assert(!_frames.pending && "draw_list: a called run written between draw_list_submit and draw_list_show");

	// A run of the region starts with draw_list_run_room_take.
	if (run->places == 0) {
		return;
	}

	if (run->serial == _serial) {
		return;
	}

	// The list shown is drawn while this one is made: a run written again every frame needs its two places.
	assert(((_frames.size == 0) || (run->places == 2)) &&
	    "draw_list: with a frames' region a called run has two places");

	// What was written for a list that was refused was never shown: written over, so that the list shown keeps the
	// other place.
	if (run->places == 2) {
		// Both its places are read until the change that the automatic interval is left to make.
		_frames_change_wait();

		if ((_frames.size == 0) || (run->serial <= _frames.sent)) {
			run->place ^= 1;
		}
	}

	run->serial = _serial;
	_run_empty(run);
}

// The window's local coordinates, after a part's tables.
static void
_run_local_write(const draw_list_run_t *run, uint32_t part)
{
	_run_table_write(run, (uint32_t)run->part_first[part] + run->part_count[part], VDP1_CMDT_LOCAL_COORD, 0,
	    run->local[part]);
}

void
draw_list_run_parts_init(draw_list_run_t *run, vdp1_vram_t vram, uint16_t capacity, uint8_t places, uint8_t parts)
{
	assert(run != NULL);
	assert(((places == 1) || (places == 2)) && "draw_list: a called run has 1 or 2 places");
	assert((parts >= 1) && (parts <= DRAW_LIST_RUN_PARTS_MAX) && "draw_list: a called run has 1 to 4 parts");

	// CMDLINK is the address / 8 with its low 2 bits 0 (ST-013-R3 §9): 20H-byte boundaries, and below 80000H (§5.4,
	// p. 66).
	const uint32_t offset = vram - VDP1_VRAM(0);

	assert(((offset % sizeof(vdp1_cmdt_t)) == 0) && "draw_list: a called run is not on a 20H-byte boundary");
	assert(((offset < 0x80000) && (DRAW_LIST_RUN_PARTS_SIZE(capacity, places, parts) <= (0x80000 - offset))) &&
	    "draw_list: a called run goes beyond 80000H");
	// The indices of a place's tables are kept in 16 bits.
	assert((((uint32_t)capacity + (3U * parts)) <= UINT16_MAX) && "draw_list: a called run of too many tables");

	memset(run, 0, sizeof(*run));
	run->vram = vram;
	run->capacity = capacity;
	run->places = places;
	run->parts = parts;
	run->part_first[0] = parts;

	for (uint32_t place = 0; place < places; place++) {
		run->place = (uint8_t)place;

		for (uint32_t part = 0; part < parts; part++) {
			_run_table_write(run, part, VDP1_CMDT_LINK_TYPE_SKIP_RETURN, 0, run->local[part]);
		}
	}

	run->place = 0;
}

void
draw_list_run_init(draw_list_run_t *run, vdp1_vram_t vram, uint16_t capacity, uint8_t places)
{
	draw_list_run_parts_init(run, vram, capacity, places, 1);
}

void
draw_list_run_region_init(draw_list_run_t *run, uint8_t parts)
{
	assert(run != NULL);
	assert((parts >= 1) && (parts <= DRAW_LIST_RUN_PARTS_MAX) && "draw_list: a called run has 1 to 4 parts");

	memset(run, 0, sizeof(*run));
	run->parts = parts;
	run->part_first[0] = parts;
}

bool
draw_list_run_room_take(draw_list_run_t *run, uint16_t count)
{
	assert(run != NULL);
	assert((run->places == 0) && "draw_list: draw_list_run_region_init first");
	assert((_frames.size != 0) && "draw_list: draw_list_frames_set first");
	assert(!_frames.pending && "draw_list: a called run written between draw_list_submit and draw_list_show");
	assert((_opened != 0) && "draw_list: draw_list_begin first");
	assert((run->taken != _opened) && "draw_list: a called run's room taken twice in a list");

	// Each part has its call's table and the two after its tables.
	const uint32_t tables = (uint32_t)count + (3U * run->parts);

	assert((tables <= UINT16_MAX) && "draw_list: a called run of too many tables");

	const uint32_t at = _frames_take(tables);

	run->taken = _opened;
	run->room = (at != 0);
	run->capacity = run->room ? count : 0;
	run->vram = VDP1_VRAM(at * sizeof(vdp1_cmdt_t));

	_run_empty(run);

	// With one part the send writes the head; until then, or with nothing sent, the call goes straight back.
	if (run->parts == 1) {
		_run_table_write(run, 0, VDP1_CMDT_LINK_TYPE_SKIP_RETURN, 0, run->local[0]);
	}

	return run->room;
}

uint32_t
draw_list_run_place_get(draw_list_run_t *run)
{
	_run_turn(run);

	assert(((run->places != 0) || (run->room && (run->taken == _opened))) &&
	    "draw_list: draw_list_run_room_take first");

	return _run_number(run, run->place, run->parts);
}

bool
draw_list_run_part_add(draw_list_run_t *run, uint8_t part, uint16_t depth)
{
	_run_turn(run);

	assert((part < run->parts) && "draw_list: a part the called run doesn't have");

	if (_no_tables) {
		_refused++;

		return false;
	}

	assert((_list.count >= DRAW_LIST_PREAMBLE_COUNT) && "draw_list: draw_list_begin first");

	if ((depth > _list.window_far) || !_room_check(1)) {
		return false;
	}

	const vdp1_cmdt_t * const window = _window_local_table();
	const int16_vec2_t local = { .x = window->cmd_xa, .y = window->cmd_ya };

	if (run->add_opened != _opened) {
		if (run->places == 0) {
			assert((_frames.runs_count < DRAW_LIST_RUN_REGION_MAX) && "draw_list: too many runs of the frames' region");

			run->slot = (uint8_t)_frames.runs_count;
			_frames.runs[_frames.runs_count++] = run;
		}

		run->add_opened = _opened;

		if (run->put_serial != _serial) {
			_runs_owed++;
		}
	}

	if (run->part_opened[part] != _opened) {
		run->part_opened[part] = _opened;
		run->local[part] = local;

		// A part not reached yet gets its local coordinates when it is sent: where it starts isn't known.
		if ((run->put_serial == _serial) && (part <= run->part)) {
			_run_local_write(run, part);
		}
	} else {
		assert(((run->local[part].x == local.x) && (run->local[part].y == local.y)) &&
		    "draw_list: a called run added to two windows of different local coordinates");
	}

	const uint32_t count = _list.count;
	_pair_t * const table = (_pair_t *)&_list.tables[count];

	table[_PAIR_CTRL_LINK] = _HIGH(VDP1_CMDT_LINK_TYPE_SKIP_CALL) |
	    ((run->places == 0) ? part : (_run_number(run, run->place, part) << 2));

	for (uint32_t pair = _PAIR_CTRL_LINK + 1; pair <= _PAIR_GRDA; pair++) {
		table[pair] = 0;
	}

	// A run of the region has its place at the submit, at the latest (_runs_patch).
	if (run->places == 0) {
		_list.tables[count].cmd_xa = (int16_t)(run->slot + 1);
	}

	_table_commit(count, depth); // the part's call

	return true;
}

bool
draw_list_run_add(draw_list_run_t *run, uint16_t depth)
{
	return draw_list_run_part_add(run, 0, depth);
}

// count tables more at the end of part, which is the one being filled or a later one, and what goes around them. first:
// the element drawn first of an array linked alone, which is the part's first tables.
static bool
_run_send(draw_list_run_t *run, uint32_t part, const vdp1_cmdt_t *cmdts, uint32_t count, bool linked, uint32_t first)
{
	assert((part < run->parts) && "draw_list: a part the called run doesn't have");
	assert((part >= run->part) && "draw_list: a called run's parts are sent in their order");

	if ((part >= run->parts) || (part < run->part)) {
		return false;
	}

	if ((run->add_opened == _opened) && (run->put_serial != _serial)) {
		_runs_owed--;
	}

	run->put_serial = _serial;

	if (run->places == 0) {
		assert((run->taken == _opened) && "draw_list: draw_list_run_room_take first");

		// No room in the region: counted by the take, and nothing is written.
		if ((run->taken != _opened) || !run->room) {
			return false;
		}
	}

	// The parts passed over have no tables; each takes the two after them all the same.
	while (run->part < part) {
		run->part_first[run->part + 1] = run->part_first[run->part] + run->part_count[run->part] + 2;
		run->part++;
	}

	bool fits = true;

	if (count > (uint32_t)(run->capacity - run->count)) {
		assert((_mode == DRAW_LIST_MODE_REFUSE) && "draw_list: more tables than the called run holds");
		_refused++;
		fits = false;
		count = 0;
	}

	const uint32_t at = (uint32_t)run->part_first[part] + run->part_count[part];
	const bool starts = (run->part_count[part] == 0);

	run->part_count[part] += (uint16_t)count;
	run->count += (uint16_t)count;

	if (count != 0) {
		assert((cmdts != NULL) && (((uintptr_t)cmdts % DRAW_LIST_MEMORY_ALIGN) == 0));
		assert((((uintptr_t)cmdts & _PHYSICAL_MB_MASK) != (LWRAM(0) & _PHYSICAL_MB_MASK)) &&
		    "draw_list: a called run's tables are in low work RAM");

		vdp1_sync_cmdt_unread_put(cmdts, (uint16_t)count, (uint16_t)_run_number(run, run->place, at));
	}

	if (run->part_opened[part] == _opened) {
		_run_local_write(run, part);
	}

	// The part's call goes to its tables once it has some: the next table with one part and the array in order, or the
	// one CMDLINK names.
	if (run->part_count[part] == 0) {
		_run_table_write(run, part, VDP1_CMDT_LINK_TYPE_SKIP_RETURN, 0, run->local[part]);
	} else if (starts) {
		const bool next = !linked && (run->parts == 1);

		_run_table_write(run, part, next ? VDP1_CMDT_LINK_TYPE_SKIP_NEXT : VDP1_CMDT_LINK_TYPE_SKIP_ASSIGN,
		    next ? 0 : (uint16_t)(_run_number(run, run->place, at + first) << 2), run->local[part]);
	}

	_run_table_write(run, (uint32_t)run->part_first[part] + run->part_count[part] + 1,
	    VDP1_CMDT_LINK_TYPE_SKIP_RETURN, 0, run->local[part]);

	return fits;
}

// The rules of an array in order.
static inline void
_run_order_check(const draw_list_run_t *run, const vdp1_cmdt_t *cmdts, uint32_t count)
{
#ifndef NDEBUG
	for (uint32_t i = 0; (i < count) && (count <= run->capacity); i++) {
		_cmdt_rules(_cmdt_uncached(&cmdts[i])->cmd_ctrl, 0);
	}
#endif /* !NDEBUG */

	(void)run;
	(void)cmdts;
	(void)count;
}

bool
draw_list_run_put(draw_list_run_t *run, const vdp1_cmdt_t *cmdts, uint16_t count)
{
	_run_order_check(run, cmdts, count);
	_run_turn(run);
	_run_empty(run);

	return _run_send(run, 0, cmdts, count, false, 0);
}

bool
draw_list_run_part_append(draw_list_run_t *run, uint8_t part, const vdp1_cmdt_t *cmdts, uint16_t count)
{
	_run_order_check(run, cmdts, count);
	_run_turn(run);

	return _run_send(run, part, cmdts, count, false, 0);
}

bool
draw_list_run_append(draw_list_run_t *run, const vdp1_cmdt_t *cmdts, uint16_t count)
{
	_run_turn(run);

	return draw_list_run_part_append(run, run->part, cmdts, count);
}

bool
draw_list_run_cut_put(draw_list_run_t *run, const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t cut)
{
	assert((run->parts >= 2) && "draw_list: a run of one part can't be cut");
	assert((cut <= count) && "draw_list: a called run cut past its tables");

	_run_order_check(run, cmdts, count);
	_run_turn(run);
	_run_empty(run);

	// Both parts or neither.
	if (count > run->capacity) {
		(void)_run_send(run, 0, cmdts, count, false, 0);

		return false;
	}

	(void)_run_send(run, 0, cmdts, cut, false, 0);

	return _run_send(run, 1, (cut < count) ? &cmdts[cut] : NULL, (uint32_t)count - cut, false, 0);
}

bool
draw_list_run_linked_put(draw_list_run_t *run, vdp1_cmdt_t *cmdts, uint16_t count, uint16_t first, uint16_t last)
{
	_run_turn(run);
	assert((run->parts == 1) && "draw_list: a linked array takes a run of one part");
	_run_empty(run);

	if ((count != 0) && (count <= run->capacity)) {
		assert((first < count) && (last < count) && "draw_list: a table's link leaves the array");

#ifndef NDEBUG
		for (uint32_t i = 0; i < count; i++) {
			_cmdt_rules(_cmdt_uncached(&cmdts[i])->cmd_ctrl, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);

			if (i != last) {
				(void)_link_element(&cmdts[i], _run_number(run, run->place, run->parts), count);
			}
		}
#endif /* !NDEBUG */

		// The last table goes to what follows the run's tables: the window's local coordinates, or the next array
		// appended. Written through the cache, which writes work RAM, where the DMA reads it.
		cmdts[last].cmd_link = (uint16_t)(_run_number(run, run->place, (uint32_t)run->parts + count) << 2);
	}

	return _run_send(run, 0, cmdts, count, true, first);
}

#ifndef NDEBUG
// A chain of several arrays: each table jumps to one of the chain or to the table after the last array, and one of them
// does that last, which is how the VDP1 gets back.
static void
_run_chain_check(uint32_t place, const vdp1_cmdt_t * const *cmdts, const uint32_t *counts, uint32_t arrays,
    uint32_t total)
{
	uint32_t ends = 0;

	for (uint32_t array = 0; array < arrays; array++) {
		for (uint32_t i = 0; i < counts[array]; i++) {
			const vdp1_cmdt_t * const cmdt = _cmdt_uncached(&cmdts[array][i]);
			const uint32_t to = (uint32_t)(cmdt->cmd_link >> 2) - place;

			_cmdt_rules(cmdt->cmd_ctrl, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);
			assert((to <= total) && "draw_list: a table's link leaves the array");

			ends += (to == total) ? 1 : 0;
		}
	}

	assert((ends == 1) && "draw_list: a chain ends at the table after its last array");
	(void)ends;
}
#endif /* !NDEBUG */

bool
draw_list_run_chain_put(draw_list_run_t *run, vdp1_cmdt_t * const *cmdts, const uint32_t *counts, uint32_t arrays)
{
	assert((cmdts != NULL) && (counts != NULL));

	_run_turn(run);
	assert((run->parts == 1) && "draw_list: a linked array takes a run of one part");
	_run_empty(run);

	uint32_t total = 0;

	for (uint32_t array = 0; array < arrays; array++) {
		total += counts[array];
	}

	// The chain goes whole or not at all.
	if ((total == 0) || (total > run->capacity)) {
		return _run_send(run, 0, NULL, total, false, 0);
	}

#ifndef NDEBUG
	_run_chain_check(_run_number(run, run->place, run->parts), (const vdp1_cmdt_t * const *)cmdts, counts, arrays,
	    total);
#endif /* !NDEBUG */

	// The chain starts at the first array's element 0, the run's next table, so its arrays are sent as ones in order.
	for (uint32_t array = 0; array < arrays; array++) {
		if (counts[array] != 0) {
			(void)_run_send(run, 0, cmdts[array], counts[array], false, 0);
		}
	}

	return true;
}
