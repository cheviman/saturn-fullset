/**
 *    Name:         textures.c
 *    Description:  The test disc of libmic3d's texture sets (#700): textures.h's wall of pictures, more than VDP1 VRAM
 *                  holds, along a path that ends with all of it on the screen. After each frame the dots of every
 *                  picture drawn are read from where its list says and compared with its own, and again once the next
 *                  frame has loaded its pictures, while that list may still be drawn. textures.py checks the record.
 *                  Then a sweep (textures.h): wherever in the field a frame that loads ends, what the VDP1 drew must
 *                  be its pictures' dots (#1264).
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     31-12-2026 (0.2.0: the sweep of where in the field a frame that loads ends, #1264)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>

#include <janus.h>
#include <mic3d.h>
#include <mic3d/texture_set.h>
#include <mm/lwram.h>
#include "textures.h"

#ifdef MIC3D_TEXTURES_CONTROL
#define TEXTURES_TITLE "mic3d_textures 0.1.0 (#700) CONTROL"
// The last list's pictures aren't kept: a load goes over them.
#define KEPT_FRAMES 1
#else
#define TEXTURES_TITLE "mic3d_textures 0.1.0 (#700)"
#define KEPT_FRAMES TEXTURE_CACHE_KEPT_FRAMES_DEFAULT
#endif

#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
// The frame buffer the VDP1 draws in, at 16 bits a dot: 512 dots a row (ST-013-R3 2.2, p. 16).
#define FRAME_BUFFER ((const volatile uint16_t *)0x25C80000UL)
#define FRAME_ROW 512
#define SWEEP_ROWS (TEXTURES_W_ROWS + (TEXTURES_FRAMES * TEXTURES_ROW_WORDS))
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + TEXTURES_RECORD_OFFSET))

#define SPRITE_PRIORITY 6
#define SPRITE_HIDDEN 0

// The benchmark's textured quad: a distorted sprite, end codes off, colour mode 5 (ST-013-R3 §6.2 and §6.3).
#define FACE_CTRL 0x1002
#define FACE_PMOD 0x00A8

#define WORDS (TEXTURES_BYTES / sizeof(uint16_t))
// An odd number of words between the ones read back, so that they fall on every column.
#define PROBE_STEP ((WORDS / TEXTURES_PROBES) - 1)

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

static sort_list_t _sort_lists[TEXTURES_SORT_LISTS];

static const polygon_t _polygon = {
	.flags = { .sort_type = SORT_TYPE_CENTER, .plane_type = PLANE_TYPE_DOUBLE, .use_texture = true },
	.indices = { .p = { 0, 1, 2, 3 } }
};
static fix16_vec3_t _points[4];
static attribute_t _attributes[TEXTURES_COUNT];
static mesh_t _meshes[TEXTURES_COUNT];
static fix16_mat43_t _worlds[TEXTURES_COUNT];
static bool _seen[TEXTURES_COUNT];

static uint32_t _high[TEXTURES_HIGH_COUNT][TEXTURES_BYTES / sizeof(uint32_t)];
static texture_source_t _sources[TEXTURES_COUNT];
static texture_t _textures[TEXTURES_COUNT];
static texture_t _last[TEXTURES_COUNT];
static bool _last_seen[TEXTURES_COUNT];
static texture_need_t _needs[TEXTURES_COUNT];

static texture_set_t _set;
static texture_set_entry_t _entries[TEXTURES_COUNT];
static texture_cache_entry_t _records[TEXTURES_COUNT];

// A picture told from every other at any one of its words: its number in seven of the word's bits, over a grid.
static void
_picture_make(uint32_t picture, uint16_t *words)
{
	for (uint32_t w = 0; w < WORDS; w++) {
		const uint32_t x = w % TEXTURES_SIDE;
		const uint32_t y = w / TEXTURES_SIDE;
		const uint32_t mark = ((((x / 8) ^ (y / 8)) & 1) != 0) ? 0x18 : 0x08;

		words[w] = (uint16_t)(0x8000 | ((picture & 0x60) << 6) | (mark << 5) | (picture & 0x1F));
	}
}

static void
_scene_make(void)
{
	const fix16_t half = fix16_int32_from(TEXTURES_HALF);

	_points[0] = (fix16_vec3_t){ .x = -half, .y = -half };
	_points[1] = (fix16_vec3_t){ .x = half, .y = -half };
	_points[2] = (fix16_vec3_t){ .x = half, .y = half };
	_points[3] = (fix16_vec3_t){ .x = -half, .y = half };

	for (uint32_t p = 0; p < TEXTURES_COUNT; p++) {
		uint32_t *data;

		if ((p % TEXTURES_HIGH_EACH) == 0) {
			data = _high[p / TEXTURES_HIGH_EACH];
		} else {
			data = lwram_malloc(TEXTURES_BYTES);
			assert(data != NULL);
		}

		_picture_make(p, (uint16_t *)data);
		_sources[p] = (texture_source_t){ .data = data, .size = TEXTURES_BYTES };
		_textures[p].size = TEXTURE_SIZE(TEXTURES_SIDE, TEXTURES_SIDE);

		_attributes[p].control.raw = FACE_CTRL;
		_attributes[p].draw_mode.raw = FACE_PMOD;
		_attributes[p].texture_slot = (texture_slot_t)p;
		_meshes[p].points = _points;
		_meshes[p].points_count = 4;
		_meshes[p].polygons = &_polygon;
		_meshes[p].attributes = &_attributes[p];
		_meshes[p].polygons_count = 1;
		mesh_bound_make(&_meshes[p]);
		(void)texture_needs_make(&_meshes[p], &_needs[p], 1);
		fix16_mat43_identity(&_worlds[p]);
	}
}

static void
_frame_place(uint32_t frame)
{
	const uint32_t at = min(frame, (uint32_t)TEXTURES_PATH);
	const int32_t left = -((TEXTURES_COLUMNS - 1) * TEXTURES_STEP) / 2;
	const int32_t top = -((TEXTURES_ROWS - 1) * TEXTURES_STEP) / 2;
	const fix16_t eye = (fix16_int32_from(left) / TEXTURES_PATH) * (int32_t)(TEXTURES_PATH - at);
	const fix16_t distance = fix16_int32_from(TEXTURES_NEAR) +
	    ((fix16_int32_from(TEXTURES_FAR - TEXTURES_NEAR) / TEXTURES_PATH) * (int32_t)at);

	for (uint32_t p = 0; p < TEXTURES_COUNT; p++) {
		const uint32_t row = p / TEXTURES_COLUMNS;
		const bool front = (row == 0) && (frame >= (TEXTURES_PATH + TEXTURES_HOLD));

		_worlds[p].translation.x = fix16_int32_from(left + ((int32_t)(p % TEXTURES_COLUMNS) * TEXTURES_STEP)) - eye;
		_worlds[p].translation.y = fix16_int32_from(top + ((int32_t)row * TEXTURES_STEP));
		_worlds[p].translation.z = -distance;

		if (front) {
			// Half as far, and where it was on the screen but for its size
			_worlds[p].translation.x /= 2;
			_worlds[p].translation.y /= 2;
			_worlds[p].translation.z /= 2;
		}
	}
}

// Whether what a list draws for a picture is that picture's dots, whole or small, at the words read.
static bool
_dots_own(uint32_t p, const texture_t *drawn)
{
	const volatile uint16_t * const vram = (const volatile uint16_t *)VDP1_VRAM((uint32_t)drawn->vram_index * 8);
	const uint16_t * const own = _sources[p].data;

	if (drawn->size == TEXTURE_SIZE(TEXTURES_SIDE, TEXTURES_SIDE)) {
		for (uint32_t w = 0; w < WORDS; w += PROBE_STEP) {
			if (vram[w] != own[w]) {
				return false;
			}
		}

		return (vram[WORDS - 1] == own[WORDS - 1]);
	}

	// The small version's dots all have the picture's number
	for (uint32_t w = 0; w < (TEXTURE_SET_SMALL_BYTES / sizeof(uint16_t)); w++) {
		if (((vram[w] ^ own[0]) & 0x981F) != 0) {
			return false;
		}
	}

	return (drawn->size == TEXTURE_SIZE(8, 2));
}

static uint32_t
_word_hash(uint32_t h, uint32_t word)
{
	for (int32_t shift = 24; shift >= 0; shift -= 8) {
		h ^= (word >> shift) & 0xFF;
		h *= TEXTURES_FNV_PRIME;
	}

	return h;
}

static uint32_t
_list_hash(uint32_t commands)
{
	const volatile uint32_t * const src = (const volatile uint32_t *)VDP1_VRAM(0);
	const uint32_t first = TEXTURES_FIXED_TABLES * TEXTURES_CMDT_WORDS;

	uint32_t h;
	h = _word_hash(TEXTURES_FNV_OFFSET, src[TEXTURES_SUBR_TABLE * TEXTURES_CMDT_WORDS]);

	for (uint32_t w = 0; w < (commands * TEXTURES_CMDT_WORDS); w++) {
		h = _word_hash(h, src[first + w]);
	}

	return h;
}

static void
_frame_draw(uint32_t frame)
{
	volatile uint32_t * const row = &RECORD[TEXTURES_W_ROWS + (frame * TEXTURES_ROW_WORDS)];

	_frame_place(frame);

	(void)memcpy(_last, _textures, sizeof(_last));
	(void)memcpy(_last_seen, _seen, sizeof(_last_seen));

	cpu_perf_t perf;

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	texture_set_frame_begin(&_set);
	for (uint32_t p = 0; p < TEXTURES_COUNT; p++) {
		_seen[p] = texture_set_mesh_need(&_set, &_meshes[p], &_needs[p], 1, &_worlds[p]);
	}
	texture_set_frame_load(&_set);
	cpu_perf_stop(&perf);

	uint32_t wrong_last;
	wrong_last = 0;
	for (uint32_t p = 0; p < TEXTURES_COUNT; p++) {
		wrong_last += (_last_seen[p] && !_dots_own(p, &_last[p]));
	}

	for (uint32_t p = 0; p < TEXTURES_COUNT; p++) {
		if (_seen[p]) {
			render_mesh_xform(&_meshes[p], &_worlds[p]);
		}
	}

	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	uint32_t wrong;
	uint32_t front_small;
	wrong = 0;
	front_small = 0;
	for (uint32_t p = 0; p < TEXTURES_COUNT; p++) {
		wrong += (_seen[p] && !_dots_own(p, &_textures[p]));
		front_small += (p < TEXTURES_COLUMNS) && _seen[p] &&
		    (_textures[p].size != TEXTURE_SIZE(TEXTURES_SIDE, TEXTURES_SIDE));
	}

	const texture_set_stats_t * const stats = texture_set_stats_get(&_set);

	row[TEXTURES_R_NEEDED] = stats->needed;
	row[TEXTURES_R_RESIDENT] = stats->resident;
	row[TEXTURES_R_LOADED] = stats->loaded;
	row[TEXTURES_R_BYTES] = stats->loaded_bytes;
	row[TEXTURES_R_EVICTED] = stats->evicted;
	row[TEXTURES_R_SMALL] = stats->small;
	row[TEXTURES_R_DELAYED] = stats->delayed;
	row[TEXTURES_R_NO_ROOM] = stats->no_room;
	row[TEXTURES_R_USED] = stats->bytes_used;
	row[TEXTURES_R_FRONT_SMALL] = front_small;
	row[TEXTURES_R_WRONG] = wrong;
	row[TEXTURES_R_WRONG_LAST] = wrong_last;
	row[TEXTURES_R_HASH] = _list_hash(render_cmdt_count_get());
	row[TEXTURES_R_CHOICE_US] = cpu_perf_us_get(&perf);
	RECORD[TEXTURES_W_FRAMES] = frame + 1;
}

static const uint8_t _sweep_pictures[TEXTURES_SWEEP_PICTURES] = { 0, 8, 16, 24, TEXTURES_SWEEP_LOW };

// VCNT is latched by reading EXTEN (ST-058-R2)
static uint16_t
_line_get(void)
{
	vdp2_tvmd_extern_latch();

	return vdp2_tvmd_vcount_get();
}

// Draws the still wall's five pictures, waits for the VDP1 to end and reads the frame buffer before it is shown: every
// other dot of every other row, which each picture covers several times. Gives VCNT when the drawing was asked for.
static uint32_t
_sweep_frame(volatile uint32_t *alien, volatile uint32_t *missing, volatile uint32_t *whole)
{
	texture_set_frame_begin(&_set);
	for (uint32_t i = 0; i < TEXTURES_SWEEP_PICTURES; i++) {
		const uint32_t p = _sweep_pictures[i];

		(void)texture_set_mesh_need(&_set, &_meshes[p], &_needs[p], 1, &_worlds[p]);
	}
	texture_set_frame_load(&_set);

	uint32_t whole_count = 0;
	for (uint32_t i = 0; i < TEXTURES_SWEEP_PICTURES; i++) {
		const uint32_t p = _sweep_pictures[i];

		whole_count += (_textures[p].size == TEXTURE_SIZE(TEXTURES_SIDE, TEXTURES_SIDE));
		render_mesh_xform(&_meshes[p], &_worlds[p]);
	}
	*whole = whole_count;

	render_end();

	const uint32_t line = _line_get();

	vdp1_sync_render();
	while (vdp1_transfer_status_get().cef == 0) {
	}

	uint32_t alien_count = 0;
	uint32_t found = 0;

	for (uint32_t y = 0; y < 224; y += 2) {
		for (uint32_t x = 0; x < 320; x += 2) {
			const uint32_t dot = FRAME_BUFFER[(y * FRAME_ROW) + x];

			if (dot == 0) {
				continue;
			}

			const uint32_t picture = (dot & 0x1F) | ((dot >> 6) & 0x60);
			uint32_t i = 0;

			while ((i < TEXTURES_SWEEP_PICTURES) && (_sweep_pictures[i] != picture)) {
				i++;
			}

			if (i < TEXTURES_SWEEP_PICTURES) {
				found |= 1UL << i;
			} else {
				alien_count++;
			}
		}
	}

	*alien = alien_count;
	*missing = TEXTURES_SWEEP_PICTURES - (uint32_t)__builtin_popcount(found);

	vdp1_sync();
	vdp1_sync_wait();

	return line;
}

static void
_sweep(const texture_set_config_t *config)
{
	// All five in one frame: the path's cap is under them
	texture_set_config_t whole_config = *config;
	whole_config.upload_max = 0;

	_frame_place(TEXTURES_PATH + TEXTURES_HOLD - 1);

	for (uint32_t step = 0; step < TEXTURES_SWEEP_STEPS; step++) {
		volatile uint32_t * const row = &RECORD[SWEEP_ROWS + (step * TEXTURES_SWEEP_WORDS)];

		for (uint32_t p = 0; p < TEXTURES_COUNT; p++) {
			_textures[p].size = TEXTURE_SIZE(TEXTURES_SIDE, TEXTURES_SIDE);
		}

		const int made = texture_set_init(&_set, &whole_config);

		assert(made == 0);
		(void)made;

		volatile uint16_t * const places = (volatile uint16_t *)_set.cache.base;

		for (uint32_t w = 0; w < (_set.cache.size / sizeof(uint16_t)); w++) {
			places[w] = TEXTURES_POISON;
		}

		vdp2_tvmd_vblank_in_next_wait(1);

		for (uint32_t l = 0; l < ((step * TEXTURES_FIELD_LINES) / TEXTURES_SWEEP_STEPS); l++) {
			const uint16_t at = _line_get();

			while (_line_get() == at) {
			}
		}

		row[TEXTURES_S_LINE] = _sweep_frame(&row[TEXTURES_S_ALIEN], &row[TEXTURES_S_MISSING],
		    &row[TEXTURES_S_WHOLE]);
		row[TEXTURES_S_LOADED] = texture_set_stats_get(&_set)->loaded;
		(void)_sweep_frame(&row[TEXTURES_S_ALIEN_NEXT], &row[TEXTURES_S_MISSING_NEXT], &row[TEXTURES_S_WHOLE_NEXT]);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

static uint32_t
_total(uint32_t column)
{
	uint32_t total;
	total = 0;

	for (uint32_t frame = 0; frame < TEXTURES_FRAMES; frame++) {
		total += RECORD[TEXTURES_W_ROWS + (frame * TEXTURES_ROW_WORDS) + column];
	}

	return total;
}

void
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	vdp1_env_set(&env);
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t w = 0; w < (SWEEP_ROWS + (TEXTURES_SWEEP_STEPS * TEXTURES_SWEEP_WORDS)); w++) {
		RECORD[w] = 0;
	}

	cpu_perf_init();
	mic3d_init(&_workarea);
	render_perspective_set(DEG2ANGLE((float)TEXTURES_FOV_DEGREES));
	render_far_level_set(TEXTURES_SORT_FAR);
	render_sort_depth_set(_sort_lists, TEXTURES_SORT_LISTS);

	_scene_make();

	vdp1_vram_partitions_t partitions;
	vdp1_vram_partitions_get(&partitions);

	const texture_set_config_t config = {
		.vram = partitions.texture_base,
		.vram_size = partitions.texture_size,
		.textures = _textures,
		.sources = _sources,
		.entries = _entries,
		.records = _records,
		.count = TEXTURES_COUNT,
		.kept_frames = KEPT_FRAMES,
		.upload_max = TEXTURES_UPLOAD_MAX
	};
	const int made = texture_set_init(&_set, &config);

	assert(made == 0);
	(void)made;
	tlist_set(_textures, TEXTURES_COUNT);

	for (uint32_t frame = 0; frame < TEXTURES_FRAMES; frame++) {
		_frame_draw(frame);
	}

	// After the path's figures, which the screen below shows
	_sweep(&config);

	RECORD[TEXTURES_W_DONE] = TEXTURES_DONE;

	// The wall as the last frame left it, a while, and then the figures
	for (uint32_t field = 0; field < 120; field++) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	const volatile uint32_t * const row =
	    &RECORD[TEXTURES_W_ROWS + ((TEXTURES_FRAMES - 1) * TEXTURES_ROW_WORDS)];

	vdp2_sprite_priority_set(0, SPRITE_HIDDEN);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" TEXTURES_TITLE);
	dbgio_printf("\x1b[3;1Hframes: %lu", (unsigned long)RECORD[TEXTURES_W_FRAMES]);
	dbgio_printf("\x1b[4;1Hlast frame: %lu needed, %lu whole", (unsigned long)row[TEXTURES_R_NEEDED],
	    (unsigned long)(row[TEXTURES_R_RESIDENT] + row[TEXTURES_R_LOADED]));
	dbgio_printf("\x1b[5;1Hloaded: %lu, %lu KB", (unsigned long)_total(TEXTURES_R_LOADED),
	    (unsigned long)(_total(TEXTURES_R_BYTES) / 1024));
	dbgio_printf("\x1b[6;1Hevicted: %lu", (unsigned long)_total(TEXTURES_R_EVICTED));
	dbgio_printf("\x1b[7;1Hdrawn small: %lu", (unsigned long)_total(TEXTURES_R_SMALL));
	dbgio_printf("\x1b[8;1Hwrong: %lu, a list later %lu", (unsigned long)_total(TEXTURES_R_WRONG),
	    (unsigned long)_total(TEXTURES_R_WRONG_LAST));
	dbgio_printf("\x1b[9;1Hlast list: %08lX", (unsigned long)row[TEXTURES_R_HASH]);
	dbgio_printf("\x1b[10;1Hchoice: %lu us with the wall still", (unsigned long)
	    RECORD[TEXTURES_W_ROWS + ((TEXTURES_PATH + TEXTURES_HOLD - 1) * TEXTURES_ROW_WORDS) + TEXTURES_R_CHOICE_US]);
	dbgio_printf("\x1b[27;1Hcomplete!");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}
