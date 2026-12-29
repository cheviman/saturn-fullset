/**
 *    Name:         main.c
 *    Description:  The frames' test's program (#1182): a list that takes the VDP1 most of a field, made by a CPU that
 *                  takes half of one. With FRAMES_HAND the program writes its list itself and sends it to table 0,
 *                  waiting for the VDP1 before the next: a list every two fields. The others are draw_list's with a
 *                  frames' region and draw_list_show(), a list a field, in the variable interval (FRAMES_TWO), the
 *                  automatic one (FRAMES_AUTO) and with the change by the VDP2 commit (FRAMES_COMMIT). Each list paints
 *                  the screen in strips of its own colour.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <janus.h>
#include <draw_list.h>

#include "scene.h"

#define SPRITE_PRIORITY		6

#define RESULT_MAGIC		0
#define RESULT_LISTS		1
#define RESULT_FIELDS		2
// The longest FRT ticks of a submit.
#define RESULT_SUBMIT		3

#define LIST_TABLES		(DRAW_LIST_PREAMBLE_COUNT + (SCENE_STRIPS * SCENE_OVER) + DRAW_LIST_END_COUNT)
// Room for two lists.
#define REGION_TABLES		(2 * LIST_TABLES)

static volatile uint16_t _fields;

static const uint16_t _colors[SCENE_COLORS] = { 0x801F, 0x83E0, 0xFC00, 0x83FF, 0xFC1F, 0xFFE0 };

static void
_vblank_out(void *work __unused)
{
	_fields++;
}

static void
_cpu_work(void)
{
	cpu_frt_count_set(0);

	while (cpu_frt_count_get() < SCENE_CPU_TICKS) {
	}
}

static uint16_t
_color(uint32_t list)
{
	return _colors[((list < SCENE_LAST) ? list : SCENE_LAST) % SCENE_COLORS];
}

static void
_points(int16_vec2_t *points, uint32_t strip)
{
	const int16_t top = (int16_t)(strip * SCENE_STRIP_HEIGHT);
	const int16_t bottom = (int16_t)(top + SCENE_STRIP_HEIGHT - 1);

	points[0] = (int16_vec2_t){ .x = 0, .y = top };
	points[1] = (int16_vec2_t){ .x = SCENE_WIDTH - 1, .y = top };
	points[2] = (int16_vec2_t){ .x = SCENE_WIDTH - 1, .y = bottom };
	points[3] = (int16_vec2_t){ .x = 0, .y = bottom };
}

static void
_count(uint32_t list)
{
	static uint16_t from;
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);

	if (list == SCENE_COUNT_FROM) {
		from = _fields;
	} else if (list == SCENE_COUNT_TO) {
		results[RESULT_FIELDS] = (uint16_t)(_fields - from);
		results[RESULT_LISTS] = SCENE_COUNT_TO - SCENE_COUNT_FROM;
		results[RESULT_MAGIC] = SCENE_RESULT_MAGIC;
	}
}

#if defined(FRAMES_HAND)
static vdp1_cmdt_t _tables[LIST_TABLES] __aligned(32);

static void
_frame(uint32_t list)
{
	const vdp1_env_coords_t coords = {
		.system_clip = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.user_clip_ul = { .x = 0, .y = 0 },
		.user_clip_lr = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.local = { .x = 0, .y = 0 }
	};
	uint32_t n = DRAW_LIST_PREAMBLE_COUNT;

	_cpu_work();
	vdp1_sync_put_wait();
	vdp1_env_preamble_populate(_tables, &coords);

	for (uint32_t strip = 0; strip < SCENE_STRIPS; strip++) {
		for (uint32_t i = 0; i < SCENE_OVER; i++) {
			_tables[n] = (vdp1_cmdt_t){ .cmd_ctrl = VDP1_CMDT_POLYGON, .cmd_pmod = 0x00C0, .cmd_colr = _color(list) };
			_points(_tables[n].cmd_vertices, strip);
			n++;
		}
	}

	_tables[n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_end_set(&_tables[n]);
	n++;

	vdp1_sync_cmdt_put(_tables, (uint16_t)n, 0);
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}
#else
static void
_frame(uint32_t list)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);
	static uint16_t longest;

	draw_list_begin(NULL);

	for (uint32_t strip = 0; strip < SCENE_STRIPS; strip++) {
		for (uint32_t i = 0; i < SCENE_OVER; i++) {
			draw_list_shape_t shape = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = _color(list) };

			_points(shape.points, strip);
			(void)draw_list_shape_add(&shape, 1);
		}
	}

	_cpu_work();

	const uint16_t from = cpu_frt_count_get();

	draw_list_submit();

	const uint16_t ticks = (uint16_t)(cpu_frt_count_get() - from);

	longest = (ticks > longest) ? ticks : longest;
	results[RESULT_SUBMIT] = longest;

#if defined(FRAMES_COMMIT)
	// The commit that the list shown changes with.
	vdp2_sync();
#endif
	draw_list_show();
}
#endif /* FRAMES_HAND */

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	vdp_sync_vblank_out_set(_vblank_out, NULL);

#if !defined(FRAMES_AUTO)
	vdp1_sync_interval_set(-1);
#endif
#if defined(FRAMES_COMMIT)
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT);
#endif

#if !defined(FRAMES_HAND)
	draw_list_init();
	draw_list_frames_set(VDP1_VRAM(sizeof(vdp1_cmdt_t)), REGION_TABLES);
#endif

	for (uint32_t list = 0; ; list++) {
		_frame(list);
		_count(list);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), (rgb1555_t){ .raw = SCENE_BACK_COLOR });
	vdp2_tvmd_display_set();
}
