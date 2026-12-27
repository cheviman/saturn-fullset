/**
 *    Name:         model_cost.c
 *    Description:  A disc that measures what a model costs (#1048, #1050): saturn_add_model_cost() makes it from the model's
 *                  file and the view it is seen from, with the viewer sample's own drawing.
 *                  Each frame of the model is drawn from the place of the view where satasset says it takes the VDP1 longest:
 *                  by libmic3d on the master alone, by it split between the two SH-2s, and from its list when the model has
 *                  one (FIXED). It times both SH-2s and the VDP1, counts the commands, and compares the pictures dot by dot.
 *                  The figures go on the screen, a page after another with the worst of each marked, for a console's photo,
 *                  and to VDP2 VRAM for sdk/tests/model_cost.py (model_cost.h).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The model is drawn with the VDP1 at rest, so nothing but the frame's own drawing is on the buses. With the view's lights
 *    it is lit a colour a face (RENDER_FLAGS_FLAT_LIGHTING), as its list is.
 */

#include <stdio.h>
#include <stdlib.h>

#include <cpu/job.h>
#include <cpu/perf.h>
#include <janus.h>
#include <mic3d.h>
#include <perf_meter.h>

// The view's tables (satasset's --view)
#define SATASSET_VIEW
#include "model.h"
#include "model_cost.h"

#define DONE_LINE	"model_cost: done"
#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, COST_RECORD_OFFSET))

#ifdef MODEL_FRAMES
#define FRAMES		MODEL_FRAMES
#else
#define FRAMES		1
#endif
_Static_assert(FRAMES <= COST_FRAMES_MAX, "more frames than the record holds: measure the animation in parts");
_Static_assert(FRAMES == MODEL_VIEW_FRAMES, "the view's tables have every frame");

#define WAYS		(MODEL_VIEW_FIXED ? 0x7 : 0x3)
#define SORT_LISTS	256
// The near plane as close as it goes: the model is all in front of it (satasset refuses a place where it isn't).
#define NEAR_LEVEL	7
#define SPRITE_PRIORITY	6

// VDP1 VRAM, after the command tables: the characters, then the Gouraud tables on their 8 bytes.
#define CHARACTERS	0x10000UL
#ifndef MODEL_CHARACTERS_SIZE
#define MODEL_CHARACTERS_SIZE	0
#endif
#define GOURAUDS	(CHARACTERS + ((MODEL_CHARACTERS_SIZE + 7) & ~7UL))

// A row of the frame buffer (VDP1 User's Manual ST-013-R3, 4.1: 512 dots of 16 bits), and the first picture's copy.
#define FB_ROW		512
#define PICTURE		((uint16_t *)LWRAM(0))

// The screen's text: 44 columns by 28 rows.
#define ROW_AT		"\x1b[%lu;1H"
#define CLEAR		"\x1b[2J"
#define PAGE_ROWS	20
#define PAGE_FIELDS	300
#define US_PER_MS	1000

static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;

static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values,
	.screen_points = &_screen_points,
	.sort_singles = &_sort_singles,
	.cmdts = &_cmdts,
	.render_matrices = &_render_matrices,
	.light_matrices = &_light_matrices,
	.colors = &_colors,
	.work = &_work
};

static sort_list_t _sort_lists[SORT_LISTS];
static fix16_mat43_t _world;
#ifdef MODEL_FRAMES
static fix16_vec3_t _vectors[MODEL_VECTORS];
#endif

static volatile uint32_t *
_row(uint32_t frame, uint32_t way)
{
	return &RECORD[COST_W_ROWS + (((frame * COST_WAYS) + way) * COST_ROW_WORDS)];
}

static void
_camera_place(uint32_t frame)
{
	const int32_t * const place = model_view_places[frame];
	const camera_t camera = {
		.position = { .x = place[0], .y = place[1], .z = place[2] },
		.target = { .x = place[3], .y = place[4], .z = place[5] },
		// With this up the model's +Y is up the screen (samples/viewer/view.h)
		.up = { .x = FIX16(0), .y = FIX16(-1), .z = FIX16(0) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
}

static void
_model_draw(uint32_t frame, uint32_t way)
{
#if MODEL_VIEW_FIXED
	if (way == COST_WAY_FIXED) {
#ifdef MODEL_FRAMES
		render_frame_fixed_xform(&model, &model_fixed, frame, _vectors, &_world);
#else
		render_fixed_xform(&model, &model_fixed, frame, &_world);
#endif
		return;
	}
#endif
	(void)way;
#ifdef MODEL_FRAMES
	render_frame_xform(&model, frame, _vectors, &_world);
#else
	(void)frame;
	render_mesh_xform(&model, &_world);
#endif
}

static void
_list_send(void)
{
	vdp1_sync_render();
	vdp1_sync();
}

// ---------- The pictures ----------

// Waits for the drawing's end, before the change of frame buffers, which this program's next vdp2_sync asks for
// (VDP1_SYNC_CHANGE_COMMIT): meanwhile the CPU reads the buffer that was drawn.
static void
_drawing_wait(void)
{
	while (!vdp1_transfer_status_get().cef) {
	}
}

static void
_pictures_compare(uint32_t frame)
{
	for (uint32_t way = 0; way < COST_WAYS; way++) {
		if ((WAYS & (1U << way)) == 0) {
			continue;
		}

		render_cpus_set((way == COST_WAY_SPLIT) ? RENDER_CPUS_SPLIT : RENDER_CPUS_MASTER);
		_model_draw(frame, way);
		render_end();
		_list_send();
		_drawing_wait();

		uint32_t dots = 0;
		uint32_t other = 0;
		uint16_t *copy = PICTURE;

		for (uint32_t y = 0; y < COST_HEIGHT; y++) {
			const volatile uint16_t *dot = (const volatile uint16_t *)VDP1_FB(y * FB_ROW * sizeof(uint16_t));

			for (uint32_t x = 0; x < COST_WIDTH; x++) {
				const uint16_t color = *dot++;

				if (way == COST_WAY_MASTER) {
					*copy = color;
				} else if (*copy != color) {
					other++;
				}
				copy++;
				dots += (color != 0) ? 1 : 0;
			}
		}

		volatile uint32_t * const row = _row(frame, way);

		row[COST_ROW_DOTS] = dots;
		row[COST_ROW_OTHER] = other;

		vdp2_sync();
		vdp2_sync_wait();
		vdp1_sync_wait();
	}
}

// ---------- The times ----------

typedef struct times {
	uint32_t master[COST_PASSES];
	uint32_t slave[COST_PASSES];
	uint32_t vdp1[COST_PASSES];
	uint32_t unsure;
	uint32_t commands;
} times_t;

static int
_word_compare(const void *a, const void *b)
{
	const uint32_t left = *(const uint32_t *)a;
	const uint32_t right = *(const uint32_t *)b;

	return (left > right) - (left < right);
}

static uint32_t
_median(uint32_t *values)
{
	qsort(values, COST_PASSES, sizeof(values[0]), _word_compare);

	return values[COST_PASSES / 2];
}

static uint32_t
_less(uint32_t value, uint32_t off)
{
	return (value > off) ? (value - off) : 0;
}

// way is COST_WAYS for a list with nothing in it.
static void
_frame_time(uint32_t frame, uint32_t way, times_t *times)
{
	render_cpus_set((way == COST_WAY_SPLIT) ? RENDER_CPUS_SPLIT : RENDER_CPUS_MASTER);
	times->unsure = 0;

	// Once before the ones that count: the code and the slave's part come into the caches
	for (uint32_t pass = 0; pass <= COST_PASSES; pass++) {
		cpu_perf_t master;

		vdp1_sync_wait();
		perf_meter_update();
		cpu_perf_clear(&master);
		cpu_perf_start(&master);
		if (way < COST_WAYS) {
			_model_draw(frame, way);
		}
		render_end();
		cpu_perf_stop(&master);
		_list_send();
		vdp1_sync_wait();
		perf_meter_update();

		if (pass == 0) {
			continue;
		}

		perf_meter_frame_t meter;

		perf_meter_frame_get(&meter);
		times->master[pass - 1] = cpu_perf_ticks_get(&master);
		times->slave[pass - 1] = (way == COST_WAY_SPLIT) ? cpu_perf_ticks_get(render_slave_perf_get()) : 0;
		times->vdp1[pass - 1] = meter.vdp1.ticks;
		times->unsure += (meter.vdp1.mark != PERF_METER_EXACT) ? 1 : 0;
		times->commands = render_cmdt_count_get();
	}
}

static void
_frame_measure(uint32_t frame)
{
	const uint32_t empty_commands = RECORD[COST_W_ROWS - 1];

	for (uint32_t way = 0; way < COST_WAYS; way++) {
		if ((WAYS & (1U << way)) == 0) {
			continue;
		}

		volatile uint32_t * const row = _row(frame, way);
		times_t times;

		_frame_time(frame, way, &times);
		row[COST_ROW_MASTER] = _less(_median(times.master), RECORD[COST_W_EMPTY_MASTER]);
		row[COST_ROW_SLAVE] = _median(times.slave);
		row[COST_ROW_VDP1] = _less(_median(times.vdp1), RECORD[COST_W_EMPTY_VDP1]);
		row[COST_ROW_UNSURE] = times.unsure;
		row[COST_ROW_COMMANDS] = _less(times.commands, empty_commands);
	}
}

// ---------- The screen ----------

static uint32_t
_us(uint32_t ticks)
{
	return cpu_perf_ticks_us(ticks, RECORD[COST_W_CLOCK_DIV], cpu_perf_clock_get());
}

static uint32_t
_most(uint32_t way, uint32_t word)
{
	uint32_t most = 0;

	for (uint32_t frame = 0; frame < FRAMES; frame++) {
		most = max(most, _row(frame, way)[word]);
	}

	return most;
}

static void
_us_print(uint32_t ticks, uint32_t most)
{
	const uint32_t us = _us(ticks);

	dbgio_printf(" %3lu.%03lu%c", (unsigned long)(us / US_PER_MS), (unsigned long)(us % US_PER_MS),
	    ((ticks == most) && (ticks != 0)) ? '*' : ' ');
}

static void
_page_show(uint32_t way, uint32_t first)
{
	static const char * const names[COST_WAYS] = {
		"libmic3d, the master alone", "libmic3d, both SH-2s", "its list, the master alone"
	};

	dbgio_printf(CLEAR ROW_AT " MODEL COST  %lu points %lu faces\n %s: ms a frame", 2UL,
	    (unsigned long)RECORD[COST_W_POINTS], (unsigned long)RECORD[COST_W_FACES], names[way]);
	dbgio_printf(ROW_AT " FRAME CMDS  MASTER   SLAVE    VDP1  OTHER", 5UL);

	const uint32_t master = _most(way, COST_ROW_MASTER);
	const uint32_t slave = _most(way, COST_ROW_SLAVE);
	const uint32_t vdp1 = _most(way, COST_ROW_VDP1);

	for (uint32_t frame = first; (frame < FRAMES) && (frame < (first + PAGE_ROWS)); frame++) {
		const volatile uint32_t * const row = _row(frame, way);

		dbgio_printf(ROW_AT " %5lu %4lu", (unsigned long)(6 + frame - first), (unsigned long)frame,
		    (unsigned long)row[COST_ROW_COMMANDS]);
		_us_print(row[COST_ROW_MASTER], master);
		_us_print(row[COST_ROW_SLAVE], slave);
		_us_print(row[COST_ROW_VDP1], vdp1);
		dbgio_printf(" %5lu", (unsigned long)row[COST_ROW_OTHER]);
	}
	dbgio_printf(ROW_AT " * the most.  OTHER: dots not as the first's", 27UL);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
}

// ---------- Entry ----------

static void
_model_place(void)
{
#ifdef MODEL_TEXTURES
	const vdp1_vram_t characters = VDP1_VRAM(CHARACTERS);

	for (uint32_t w = 0; w < (MODEL_CHARACTERS_SIZE / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)characters)[w] = model_characters[w];
	}
#if defined(MODEL_PALETTE_COLORS) || defined(MODEL_LOOKUP_TABLES)
	tlist_mesh_place(model_textures, MODEL_TEXTURES, model_attributes, MODEL_POLYGONS, characters, 0);
#else
	tlist_mesh_place(model_textures, MODEL_TEXTURES, NULL, 0, characters, 0);
#endif
	tlist_set(model_textures, MODEL_TEXTURES);
#ifdef MODEL_PALETTE_COLORS
	for (uint32_t c = 0; c < MODEL_PALETTE_COLORS; c++) {
		((volatile uint16_t *)VDP2_CRAM(0))[c] = model_palette[c];
	}
#endif
#endif
#ifdef MODEL_GOURAUDS
	for (uint32_t w = 0; w < (sizeof(model_gourauds) / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)VDP1_VRAM(GOURAUDS))[w] = ((const uint16_t *)model_gourauds)[w];
	}
#endif
	gst_set(VDP1_VRAM(GOURAUDS));
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	for (uint32_t i = 0; i < (COST_W_ROWS + (FRAMES * COST_WAYS * COST_ROW_WORDS)); i++) {
		RECORD[i] = 0;
	}

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf(CLEAR ROW_AT " MODEL COST: measuring", 2UL);
	dbgio_flush();

	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp1_sync_interval_set(-1);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	_model_place();
	render_perspective_set(MODEL_VIEW_ANGLE);
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(MODEL_VIEW_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LISTS);

	for (uint32_t l = 0; l < MODEL_VIEW_LIGHTS; l++) {
		const int32_t * const light = model_view_lights[l];
		const fix16_vec3_t direction = { .x = light[0], .y = light[1], .z = light[2] };

		light_dir_set(l, &direction);
		light_color_set(l, RGB1555(1, light[3], light[4], light[5]));
		light_toggle(l, true);
	}
	render_flags_set((MODEL_VIEW_LIGHTS > 0) ? RENDER_FLAGS_FLAT_LIGHTING : RENDER_FLAGS_NONE);

	fix16_mat43_identity(&_world);

	// Before libmeter, which takes the sprite draw end interrupt too
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT);
	for (uint32_t frame = 0; frame < FRAMES; frame++) {
		_camera_place(frame);
		_pictures_compare(frame);
	}
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_DRAWN);

	const perf_meter_config_t meter = { .output = PERF_METER_OUTPUT_PROGRAM };

	perf_meter_init(&meter);

	cpu_perf_t clock;

	cpu_perf_clear(&clock);
	cpu_perf_start(&clock);
	cpu_perf_stop(&clock);
	RECORD[COST_W_CLOCK] = cpu_perf_clock_get();
	RECORD[COST_W_CLOCK_DIV] = clock.clock_div;
	RECORD[COST_W_FRAMES] = FRAMES;
	RECORD[COST_W_WAYS] = WAYS;
	RECORD[COST_W_POINTS] = MODEL_POINTS;
	RECORD[COST_W_FACES] = MODEL_POLYGONS;

	times_t empty;

	_frame_time(0, COST_WAYS, &empty);
	RECORD[COST_W_EMPTY_MASTER] = _median(empty.master);
	RECORD[COST_W_EMPTY_VDP1] = _median(empty.vdp1);
	RECORD[COST_W_ROWS - 1] = empty.commands;

	for (uint32_t frame = 0; frame < FRAMES; frame++) {
		_camera_place(frame);
		_frame_measure(frame);
	}

	// The screen without the model, and the text over it
	render_cpus_set(RENDER_CPUS_MASTER);
	render_end();
	_list_send();
	vdp1_sync_wait();

	RECORD[COST_W_MAGIC] = COST_MAGIC;
	RECORD[COST_W_DONE] = COST_DONE;
	printf(DONE_LINE "\n");

	while (true) {
		for (uint32_t way = 0; way < COST_WAYS; way++) {
			for (uint32_t first = 0; ((WAYS & (1U << way)) != 0) && (first < FRAMES); first += PAGE_ROWS) {
				_page_show(way, first);
			}
		}
	}
}
