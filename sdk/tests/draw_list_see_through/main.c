/**
 *    Name:         main.c
 *    Description:  The draw_list see-through test's program (#1164). Every frame draws two windows: in the first, sprites
 *                  normal, scaled and distorted, a polygon, a line, a polyline, some out of the boxes, some in front,
 *                  and three see-through ones (a shield, a beam and one over nothing); in the second, with its own clip
 *                  and local coordinates, a water's surface. By the disc's definition the see-through ones are added with
 *                  draw_list_see_through_sprite_add() and draw_list_see_through_shape_add(), with the plain add
 *                  (PLAIN, the control), or with the plain add and then what they cover drawn again by hand, each in a
 *                  window of its own with the box as its user clip (HAND). draw_list_see_through.py compares the
 *                  pictures. REFUSE fills two lists with no room for the copies and leaves what the calls answered, and
 *                  COST times the call, in VDP1 VRAM. COVER draws a see-through sprite over the rows the V blank's erase
 *                  doesn't reach, with draw_list_erase_cover_add(), without a cover, or with the same polygon added
 *                  plainly (the cover's control).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>
#include <draw_list.h>

#include "scene.h"

#ifndef SEE_THROUGH_PLAIN
#define SEE_THROUGH_PLAIN	0
#endif
#ifndef SEE_THROUGH_HAND
#define SEE_THROUGH_HAND	0
#endif
#ifndef SEE_THROUGH_REFUSE
#define SEE_THROUGH_REFUSE	0
#endif
#ifndef SEE_THROUGH_COST
#define SEE_THROUGH_COST	0
#endif
// The cover's discs: 0 is none of them.
#define COVER_CALL		1
#define COVER_NONE		2
#define COVER_PLAIN		3
#ifndef SEE_THROUGH_COVER
#define SEE_THROUGH_COVER	0
#endif

// The sprite screen over the back screen (PRISA, ST-058-R2 p. 209): any priority above 0 shows it.
#define SPRITE_PRIORITY		6
// Blue 16 with the MSB set.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

// A character of 16x16 dots whose colour changes dot by dot, and a solid one of 8x8 for the see-through sprite, both in
// RGB (colour mode 5), end codes and transparent dots off (CMDPMOD, ST-013-R3 §6.3).
#define CHAR_SIZE		16
#define SOLID_SIZE		8
#define SOLID_COLOR		0xFFE0
#define CHAR_PMOD		0x00E8
// CMDPMOD's user clipping bits: Clip, and Cmod with it for outside (§6.3, p. 84).
#define PMOD_CLIP_INSIDE	0x0400
#define PMOD_CLIP_OUTSIDE	0x0600

#define SCREEN_WIDTH		320
#define SCREEN_HEIGHT		224

#if !SEE_THROUGH_REFUSE && !SEE_THROUGH_COST && !SEE_THROUGH_COVER
// How an object of the scene is added.
typedef enum {
	FORM_NORMAL,
	FORM_ZOOM,
	FORM_CORNERS,
	FORM_DISTORTED,
	FORM_SOLID,
	FORM_POLYGON,
	FORM_LINE,
	FORM_POLYLINE
} form_t;

typedef struct {
	form_t form;
	uint16_t depth;
	// The user clipping bits of its draw mode: 0, PMOD_CLIP_INSIDE or PMOD_CLIP_OUTSIDE.
	uint16_t clip;
	uint16_t color;
	int16_vec2_t points[4];
} object_t;

#define P(px, py)	{ .x = (px), .y = (py) }

// The first window's, in the order they are added. Each depth is its own, so the order by depth is the only one.
enum {
	OBJECT_NORMAL,
	OBJECT_OUT,
	OBJECT_DISTORTED,
	OBJECT_ZOOM,
	OBJECT_CORNERS,
	OBJECT_TOUCH_NORMAL,
	OBJECT_TOUCH_ZOOM,
	OBJECT_FRONT,
	OBJECT_POLYGON,
	OBJECT_LINE,
	OBJECT_POLYLINE,
	OBJECT_SHIELD,
	OBJECT_LATE,
	OBJECT_BEAM,
	OBJECT_NOTHING,
	OBJECT_FRONT_LAST,
	// The second window's.
	OBJECT_W_UNDER,
	OBJECT_W_CLIPPED,
	OBJECT_W_OUTSIDE,
	OBJECT_W_OUT,
	OBJECT_WATER,
	OBJECT_W_FRONT
};

static const object_t _objects[] = {
	[OBJECT_NORMAL] = { FORM_NORMAL, 30, 0, 0, { P(40, 40) } },
	[OBJECT_OUT] = { FORM_POLYGON, 26, 0, 0x801F, { P(250, 30), P(290, 30), P(290, 60), P(250, 60) } },
	[OBJECT_DISTORTED] = { FORM_DISTORTED, 25, 0, 0, { P(90, 50), P(150, 45), P(140, 95), P(80, 90) } },
	// Centred, 47 x 39: from (77, 41) to (124, 80) (ST-013-R3 Figure 6.2, p. 75).
	[OBJECT_ZOOM] = { FORM_ZOOM, 28, 0, 0, { P(100, 60), P(47, 39) } },
	[OBJECT_CORNERS] = { FORM_CORNERS, 27, 0, 0, { P(60, 80), P(120, 110) } },
	// Its last column and its first row are the shield's box's: one dot inside.
	[OBJECT_TOUCH_NORMAL] = { FORM_NORMAL, 24, 0, 0, { P(35, 100) } },
	// Centred, 24 x 20: its left column, 142 - 12 = 130, is the box's right one.
	[OBJECT_TOUCH_ZOOM] = { FORM_ZOOM, 23, 0, 0, { P(142, 70), P(24, 20) } },
	[OBJECT_FRONT] = { FORM_NORMAL, 10, PMOD_CLIP_INSIDE, 0, { P(70, 35) } },
	[OBJECT_POLYGON] = { FORM_POLYGON, 22, 0, 0x83E0, { P(120, 20), P(140, 35), P(125, 50), P(110, 35) } },
	[OBJECT_LINE] = { FORM_LINE, 21, 0, 0xFFFF, { P(20, 50), P(170, 90) } },
	[OBJECT_POLYLINE] = { FORM_POLYLINE, 20, 0, 0xFC1F, { P(45, 70), P(70, 70), P(70, 105), P(45, 105) } },
	// The box: (50, 30) to (130, 100).
	[OBJECT_SHIELD] = { FORM_SOLID, 15, 0, 0, { P(50, 30), P(130, 100) } },
	[OBJECT_LATE] = { FORM_NORMAL, 29, 0, 0, { P(100, 90) } },
	// A diagonal band, its box (20, 20) to (200, 130).
	[OBJECT_BEAM] = { FORM_POLYGON, 12, 0, 0x93BF, { P(20, 20), P(60, 20), P(200, 130), P(160, 130) } },
	[OBJECT_NOTHING] = { FORM_POLYGON, 14, 0, 0x9CE7, { P(300, 120), P(315, 120), P(315, 135), P(300, 135) } },
	// Past the beam's box on the right: clipped there if the window's clip isn't back.
	[OBJECT_FRONT_LAST] = { FORM_NORMAL, 5, PMOD_CLIP_INSIDE, 0, { P(192, 100) } },
	// The second window: clip (170, 140) to (299, 210), local (8, 8), so (162, 132) to (291, 202) in its own
	// coordinates.
	[OBJECT_W_UNDER] = { FORM_NORMAL, 30, 0, 0, { P(150, 140) } },
	[OBJECT_W_CLIPPED] = { FORM_POLYGON, 28, PMOD_CLIP_INSIDE, 0xA94A, { P(200, 125), P(240, 125), P(240, 170), P(200, 170) } },
	[OBJECT_W_OUTSIDE] = { FORM_POLYGON, 27, PMOD_CLIP_OUTSIDE, 0x981F, { P(270, 190), P(300, 190), P(300, 212), P(270, 212) } },
	[OBJECT_W_OUT] = { FORM_POLYGON, 26, 0, 0xBDEF, { P(100, 190), P(130, 190), P(130, 200), P(100, 200) } },
	// Past the window's clip on the right and below: its copies go to the clip's edge.
	[OBJECT_WATER] = { FORM_POLYGON, 15, 0, 0xC210, { P(155, 150), P(305, 150), P(305, 210), P(155, 210) } },
	// Above the water's box: clipped at its top if the window's clip isn't back.
	[OBJECT_W_FRONT] = { FORM_NORMAL, 10, PMOD_CLIP_INSIDE, 0, { P(280, 140) } }
};

static const draw_list_window_t _window_second = {
	.clip_ul = P(170, 140),
	.clip_lr = P(299, 210),
	.local = P(8, 8),
	.far = DRAW_LIST_FAR_NONE
};

static uint16_t _added;

static draw_list_sprite_t
_sprite_make(const object_t *object, uint16_t clip)
{
	draw_list_sprite_t sprite = {
		.char_base = VDP1_VRAM(SCENE_CHAR_VRAM),
		.width = CHAR_SIZE,
		.height = CHAR_SIZE,
		.draw_mode = { .raw = (uint16_t)(CHAR_PMOD | clip) }
	};

	for (uint32_t i = 0; i < 4; i++) {
		sprite.points[i] = object->points[i];
	}

	switch (object->form) {
	case FORM_ZOOM:
		sprite.form = DRAW_LIST_FORM_SCALED_ZOOM;
		sprite.zoom_point = VDP1_CMDT_ZOOM_POINT_CENTER;
		break;
	case FORM_CORNERS:
		sprite.form = DRAW_LIST_FORM_SCALED_CORNERS;
		break;
	case FORM_DISTORTED:
		sprite.form = DRAW_LIST_FORM_DISTORTED;
		break;
	case FORM_SOLID:
		sprite.form = DRAW_LIST_FORM_SCALED_CORNERS;
		sprite.char_base = VDP1_VRAM(SCENE_SOLID_VRAM);
		sprite.width = SOLID_SIZE;
		sprite.height = SOLID_SIZE;
		break;
	default:
		sprite.form = DRAW_LIST_FORM_NORMAL;
		break;
	}

	return sprite;
}

// Adds the object, with the user clipping of its draw mode replaced by clip, plainly or as a see-through one.
static void
_object_add_clip(uint32_t id, uint16_t clip, bool see_through)
{
	const object_t * const object = &_objects[id];
	bool added;

	(void)see_through;

	if ((object->form == FORM_POLYGON) || (object->form == FORM_LINE) || (object->form == FORM_POLYLINE)) {
		draw_list_shape_t shape = {
			.kind = (object->form == FORM_POLYGON) ? DRAW_LIST_SHAPE_POLYGON :
			    ((object->form == FORM_LINE) ? DRAW_LIST_SHAPE_LINE : DRAW_LIST_SHAPE_POLYLINE),
			.color = object->color,
			.draw_mode = { .raw = clip }
		};

		for (uint32_t i = 0; i < 4; i++) {
			shape.points[i] = object->points[i];
		}

#if !SEE_THROUGH_PLAIN && !SEE_THROUGH_HAND
		added = see_through ? draw_list_see_through_shape_add(&shape, object->depth) :
		    draw_list_shape_add(&shape, object->depth);
#else
		added = draw_list_shape_add(&shape, object->depth);
#endif
	} else {
		const draw_list_sprite_t sprite = _sprite_make(object, clip);

#if !SEE_THROUGH_PLAIN && !SEE_THROUGH_HAND
		added = see_through ? draw_list_see_through_sprite_add(&sprite, object->depth) :
		    draw_list_sprite_add(&sprite, object->depth);
#else
		added = draw_list_sprite_add(&sprite, object->depth);
#endif
	}

	_added += added ? 1 : 0;
}

static void
_object_add(uint32_t id)
{
	_object_add_clip(id, _objects[id].clip, (id == OBJECT_SHIELD) || (id == OBJECT_BEAM) || (id == OBJECT_NOTHING) ||
	    (id == OBJECT_WATER));
}

static void
_fillers_add(void)
{
	for (uint32_t i = 0; i < SCENE_FILLERS; i++) {
		const int16_t x = (int16_t)(8 + (i * 6));

		const draw_list_shape_t filler = {
			.kind = DRAW_LIST_SHAPE_POLYGON,
			.color = (uint16_t)(0x8000U | (i * 1103U)),
			.points = { P(x, 214), P((int16_t)(x + 4), 214), P((int16_t)(x + 4), 220), P(x, 220) }
		};

		// Depths out of order, in the two bytes, farther than every object.
		_added += draw_list_shape_add(&filler, (uint16_t)(1000 + ((i * 1237) % 4096))) ? 1 : 0;
	}
}

#if SEE_THROUGH_HAND
// A window whose user clip is the box, in frame buffer coordinates, and the listed objects with user clipping inside it.
static void
_hand_again(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_vec2_t local, const uint8_t *ids, uint32_t count)
{
	const draw_list_window_t window = {
		.clip_ul = P(x0, y0),
		.clip_lr = P(x1, y1),
		.local = local,
		.far = DRAW_LIST_FAR_NONE
	};

	(void)draw_list_window_open(&window);

	for (uint32_t i = 0; i < count; i++) {
		_object_add_clip(ids[i], PMOD_CLIP_INSIDE, false);
	}
}

static void
_hand_window(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_vec2_t local)
{
	_hand_again(x0, y0, x1, y1, local, NULL, 0);
}

// The frame drawn by hand: each window's tables up to a see-through one, then what it covers in a window of its box,
// then the window again.
static void
_scene_draw(void)
{
	static const uint8_t shield[SCENE_COPIES_SHIELD] = {
		OBJECT_NORMAL, OBJECT_ZOOM, OBJECT_CORNERS, OBJECT_DISTORTED, OBJECT_TOUCH_NORMAL, OBJECT_TOUCH_ZOOM,
		OBJECT_POLYGON, OBJECT_LINE, OBJECT_POLYLINE
	};
	static const uint8_t beam[SCENE_COPIES_BEAM] = {
		OBJECT_NORMAL, OBJECT_LATE, OBJECT_ZOOM, OBJECT_CORNERS, OBJECT_DISTORTED, OBJECT_TOUCH_NORMAL,
		OBJECT_TOUCH_ZOOM, OBJECT_POLYGON, OBJECT_LINE, OBJECT_POLYLINE
	};
	static const uint8_t water[SCENE_COPIES_WATER] = { OBJECT_W_UNDER, OBJECT_W_CLIPPED };
	static const int16_vec2_t origin = P(0, 0);

	for (uint32_t id = OBJECT_NORMAL; id <= OBJECT_POLYLINE; id++) {
		if (id != OBJECT_FRONT) {
			_object_add(id);
		}
	}

	_fillers_add();
	_object_add(OBJECT_SHIELD);
	_object_add(OBJECT_LATE);

	_hand_again(50, 30, 130, 100, origin, shield, SCENE_COPIES_SHIELD);

	_hand_window(0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1, origin);
	_object_add(OBJECT_BEAM);
	_object_add(OBJECT_NOTHING);

	_hand_again(20, 20, 200, 130, origin, beam, SCENE_COPIES_BEAM);

	_hand_window(0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1, origin);
	_object_add(OBJECT_FRONT);
	_object_add(OBJECT_FRONT_LAST);

	(void)draw_list_window_open(&_window_second);

	for (uint32_t id = OBJECT_W_UNDER; id <= OBJECT_WATER; id++) {
		_object_add(id);
	}

	// The water's box (155, 150) to (305, 210) within the window's clip, with its local coordinates added.
	_hand_again(170, 158, 299, 210, _window_second.local, water, SCENE_COPIES_WATER);

	(void)draw_list_window_open(&_window_second);
	_object_add(OBJECT_W_FRONT);
}
#else
static void
_scene_draw(void)
{
	for (uint32_t id = OBJECT_NORMAL; id <= OBJECT_POLYLINE; id++) {
		_object_add(id);
	}

	_fillers_add();

	for (uint32_t id = OBJECT_SHIELD; id <= OBJECT_FRONT_LAST; id++) {
		_object_add(id);
	}

	(void)draw_list_window_open(&_window_second);

	for (uint32_t id = OBJECT_W_UNDER; id <= OBJECT_W_FRONT; id++) {
		_object_add(id);
	}
}
#endif /* SEE_THROUGH_HAND */

static void
_frame(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);

	draw_list_begin(NULL);
	_added = 0;
	_scene_draw();

	results[0] = SCENE_RESULT_MAGIC;
	results[1] = _added;
	results[2] = draw_list_count_get();
	results[3] = draw_list_refused_get();

	draw_list_submit();
}
#endif /* !SEE_THROUGH_REFUSE && !SEE_THROUGH_COST && !SEE_THROUGH_COVER */

#if SEE_THROUGH_COVER
// The first row the V blank's erase doesn't reach at 320 x 224 on NTSC (vdp1_sync_erase_rows_get(), #924).
#define COVER_TOP		179

// A sprite in the rows the erase doesn't reach and a see-through one from above them to the screen's last row.
static void
_cover_frame(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);
	uint16_t added = 0;

	draw_list_begin(NULL);

#if SEE_THROUGH_COVER == COVER_CALL
	added += draw_list_erase_cover_add() ? 1 : 0;
#elif SEE_THROUGH_COVER == COVER_PLAIN
	const draw_list_shape_t cover = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		.color = 0x0000,
		.points = { { 0, COVER_TOP }, { SCREEN_WIDTH - 1, COVER_TOP }, { SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1 },
		    { 0, SCREEN_HEIGHT - 1 } }
	};

	added += draw_list_shape_add(&cover, UINT16_MAX) ? 1 : 0;
#endif

	const draw_list_sprite_t under = {
		.form = DRAW_LIST_FORM_NORMAL,
		.points = { { 40, 190 } },
		.char_base = VDP1_VRAM(SCENE_CHAR_VRAM),
		.width = CHAR_SIZE,
		.height = CHAR_SIZE,
		.draw_mode = { .raw = CHAR_PMOD }
	};
	const draw_list_sprite_t see_through = {
		.form = DRAW_LIST_FORM_SCALED_CORNERS,
		.points = { { 20, 170 }, { 100, SCREEN_HEIGHT - 1 } },
		.char_base = VDP1_VRAM(SCENE_SOLID_VRAM),
		.width = SOLID_SIZE,
		.height = SOLID_SIZE,
		.draw_mode = { .raw = CHAR_PMOD }
	};

	added += draw_list_sprite_add(&under, 20) ? 1 : 0;
	added += draw_list_see_through_sprite_add(&see_through, 10) ? 1 : 0;

	results[0] = SCENE_RESULT_MAGIC;
	results[1] = added;
	results[2] = draw_list_count_get();
	results[3] = draw_list_refused_get();

	draw_list_submit();
}
#endif /* SEE_THROUGH_COVER */

#if SEE_THROUGH_REFUSE
static uint8_t _memory[DRAW_LIST_MEMORY_SIZE(SCENE_REFUSE_TABLES)] __aligned(DRAW_LIST_MEMORY_ALIGN);

// Three sprites, one over another, and a see-through shape over them all. Returns whether the shape was added.
static bool
_refuse_scene(void)
{
	for (uint32_t i = 0; i < SCENE_REFUSE_UNDER; i++) {
		const draw_list_sprite_t sprite = {
			.form = DRAW_LIST_FORM_NORMAL,
			.points = { { .x = (int16_t)(40 + (i * 4)), .y = 40 } },
			.char_base = VDP1_VRAM(SCENE_CHAR_VRAM),
			.width = CHAR_SIZE,
			.height = CHAR_SIZE,
			.draw_mode = { .raw = CHAR_PMOD }
		};

		(void)draw_list_sprite_add(&sprite, (uint16_t)(30 - i));
	}

	const draw_list_shape_t shape = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		.color = SOLID_COLOR,
		.points = { { 30, 30 }, { 100, 30 }, { 100, 80 }, { 30, 80 } }
	};

	return draw_list_see_through_shape_add(&shape, 10);
}

// Fills a list of tables tables and leaves what the calls answered at at.
static void
_refuse_frame(uint16_t tables, volatile uint16_t *results)
{
	(void)draw_list_memory_init(_memory, tables);
	draw_list_begin(NULL);

	const bool added = _refuse_scene();

	results[0] = SCENE_RESULT_MAGIC;
	results[1] = added ? 1 : 0;
	results[2] = draw_list_count_get();
	results[3] = draw_list_refused_get();

	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();
}
#endif /* SEE_THROUGH_REFUSE */

#if SEE_THROUGH_COST
// What is timed: the window holds looked tables, copied of them inside the see-through sprite's box. Their depths grow
// farther to nearer as they are added, which is the cheapest order for the call, or, reversed, the dearest.
static const struct {
	uint16_t looked;
	uint16_t copied;
	bool reversed;
	// The tables looked at are distorted sprites instead of normal ones.
	bool distorted;
} _cases[SCENE_COST_CASES] = {
	{ 10, 0, false, false }, { 100, 0, false, false }, { 300, 0, false, false }, { 100, 10, false, false },
	{ 100, 50, false, false }, { 300, 50, false, false }, { 100, 50, true, false }, { 100, 0, false, true }
};

static draw_list_sprite_t
_cost_sprite(int16_t x, int16_t y)
{
	const draw_list_sprite_t sprite = {
		.form = DRAW_LIST_FORM_NORMAL,
		.points = { { .x = x, .y = y } },
		.char_base = VDP1_VRAM(SCENE_CHAR_VRAM),
		.width = CHAR_SIZE,
		.height = CHAR_SIZE,
		.draw_mode = { .raw = CHAR_PMOD }
	};

	return sprite;
}

// Each case's ticks of the plain add and of the see-through add of the same sprite over the same window, then the ticks
// of SCENE_COST_ADDS plain adds.
static void
_cost_run(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);

	for (uint32_t i = 0; i < SCENE_COST_CASES; i++) {
		for (uint32_t see_through = 0; see_through < 2; see_through++) {
			draw_list_begin(NULL);

			for (uint32_t t = 0; t < _cases[i].looked; t++) {
				// Those to copy are spread over the window, inside the box; the others right of it.
				const bool inside = ((t * _cases[i].copied) / _cases[i].looked) !=
				    (((t + 1) * _cases[i].copied) / _cases[i].looked);
				draw_list_sprite_t under = _cost_sprite(inside ? 20 : 200, (int16_t)(t % 100));

				if (_cases[i].distorted) {
					const int16_t x = under.points[0].x;
					const int16_t y = under.points[0].y;

					under.form = DRAW_LIST_FORM_DISTORTED;
					under.points[1] = (int16_vec2_t){ .x = (int16_t)(x + 15), .y = y };
					under.points[2] = (int16_vec2_t){ .x = (int16_t)(x + 15), .y = (int16_t)(y + 15) };
					under.points[3] = (int16_vec2_t){ .x = x, .y = (int16_t)(y + 15) };
				}


				(void)draw_list_sprite_add(&under,
				    (uint16_t)(_cases[i].reversed ? (100 + t) : (1000 - t)));
			}

			const draw_list_sprite_t cover = _cost_sprite(20, 50);
			draw_list_sprite_t wide = cover;

			wide.form = DRAW_LIST_FORM_SCALED_CORNERS;
			wide.points[0] = (int16_vec2_t){ .x = 0, .y = 0 };
			wide.points[1] = (int16_vec2_t){ .x = 100, .y = 120 };

			cpu_frt_count_set(0);

			if (see_through != 0) {
				(void)draw_list_see_through_sprite_add(&wide, 1);
			} else {
				(void)draw_list_sprite_add(&wide, 1);
			}

			const uint16_t ticks = cpu_frt_count_get();

			results[1 + (i * 3) + see_through] = ticks;

			if (see_through != 0) {
				// The copies it made.
				const uint32_t after = draw_list_count_get() - 3 - _cases[i].looked - 1;

				results[1 + (i * 3) + 2] = (uint16_t)((after == 0) ? 0 : (after - 2));
			}
		}
	}

	draw_list_begin(NULL);

	const draw_list_sprite_t sprite = _cost_sprite(20, 20);

	cpu_frt_count_set(0);

	for (uint32_t t = 0; t < SCENE_COST_ADDS; t++) {
		(void)draw_list_sprite_add(&sprite, 1);
	}

	results[1 + (SCENE_COST_CASES * 3)] = cpu_frt_count_get();
	results[0] = SCENE_RESULT_MAGIC;
}
#endif /* SEE_THROUGH_COST */

// The characters' dots, written by the CPU before the first list is drawn.
static void
_vram_write(void)
{
	volatile uint16_t * const dots = (volatile uint16_t *)VDP1_VRAM(SCENE_CHAR_VRAM);
	volatile uint16_t * const solid = (volatile uint16_t *)VDP1_VRAM(SCENE_SOLID_VRAM);

	for (uint32_t y = 0; y < CHAR_SIZE; y++) {
		for (uint32_t x = 0; x < CHAR_SIZE; x++) {
			dots[(y * CHAR_SIZE) + x] = (uint16_t)(0x8000U | ((x * 2) << 10) | ((y * 2) << 5) | 31U);
		}
	}

	for (uint32_t i = 0; i < (SOLID_SIZE * SOLID_SIZE); i++) {
		solid[i] = SOLID_COLOR;
	}
}

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	vdp1_vram_partitions_set(SCENE_CMDT_COUNT, VDP1_VRAM_DEFAULT_TEXTURE_SIZE,
	    VDP1_VRAM_DEFAULT_GOURAUD_COUNT, VDP1_VRAM_DEFAULT_CLUT_COUNT);
	_vram_write();

#if SEE_THROUGH_REFUSE
	draw_list_mode_set(DRAW_LIST_MODE_REFUSE);
	// The list with room for no copy first: VDP1 VRAM keeps the other's tables.
	_refuse_frame(SCENE_REFUSE_TABLES_NONE, (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM + 8));

	while (true) {
		_refuse_frame(SCENE_REFUSE_TABLES, (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM));
	}
#elif SEE_THROUGH_COST
	(void)draw_list_init();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	_cost_run();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
#elif SEE_THROUGH_COVER
	(void)draw_list_init();

	while (true) {
		_cover_frame();
		vdp1_sync();
		vdp1_sync_wait();
	}
#else
	(void)draw_list_init();

	while (true) {
		_frame();
		vdp1_sync();
		vdp1_sync_wait();
	}
#endif
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
