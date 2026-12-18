/**
 *    Name:         main.c
 *    Description:  The 3D tech demo (#666), made with our libraries alone (libmic3d, gamemath, libjanus): a night
 *                  valley of hills, obelisks, pyramids, rings and floating crystals, every face lit flat by its
 *                  normal under a moon and a fill light and faded with its depth toward the sky (#574), and a
 *                  camera that flies round the valley through the rings. A model wholly outside the view is left
 *                  out by its bounding sphere; the big meshes are worked out by both SH-2s, their points and their
 *                  faces (render_cpus_set's RENDER_CPUS_SPLIT, mesh by mesh, #871); A turns the split off and on, to
 *                  see what the slave gives. The top of the screen reads the frame rate, the polygons the last frame drew
 *                  and which CPUs, and under them the render's mean time a frame on each SH-2 over the camera's last
 *                  whole turn of the path (#871); Y shows libmeter's rows. The models are make_models.py's, converted by satasset's mesh format. The demo
 *                  holds still under its title for its first seconds (or until Start), so janus check's frame is the
 *                  same whatever the frame rate; demo3d.py reads the run's counts from VDP2 VRAM.
 *    Version:      0.2.6
 *    Created:      17-12-2026
 *    Modified:     18-12-2026 (0.2.6: the rings at DEMO_RING_HEIGHT, #893; 0.2.5: the obelisks and rings sorted by DEMO_STANDING_SORT, #893; 0.2.4: the meshes worked out while the VDP1 draws the last list, render_end after its change,
 *                  #891; 0.2.3: #871's means' rows merged with the VDP1's variable interval, #889; 0.2.2: the
 *                  means' row averages a whole turn of the path, #871; 0.2.1: the means' row, a second's mean of each
 *                  SH-2's render time, #871; 0.2.1 on #889's branch: the VDP1's variable interval, a list drawn once
 *                  and the next sent after the change, #889);
 *                  17-12-2026 (0.2.0: the faces split too, the command lists' check discs, #871)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include <janus.h>
#include <mic3d.h>
#include <perf_meter.h>

#include "demo3d.h"
#include "ground00.h"
#include "ground01.h"
#include "ground02.h"
#include "ground03.h"
#include "ground10.h"
#include "ground11.h"
#include "ground12.h"
#include "ground13.h"
#include "ground20.h"
#include "ground21.h"
#include "ground22.h"
#include "ground23.h"
#include "ground30.h"
#include "ground31.h"
#include "ground32.h"
#include "ground33.h"
#include "obelisk.h"
#include "pyramid.h"
#include "ring.h"
#include "crystal.h"

// The back screen's colour word, the last word of bank B1, where the samples keep it: set once, before the
// per-line table below takes its place.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SKY_VRAM VDP2_VRAM_ADDR(DEMO_SKY_BANK, DEMO_SKY_OFFSET)
#define RECORD ((volatile uint32_t *)VDP2_VRAM_ADDR(DEMO_RECORD_BANK, DEMO_RECORD_OFFSET))

// The pad read each frame: the one on port 1, its direct connector (the input sample's input_find(1, 0)).
#define PAD_PORT 1
#define PAD_CONNECTOR 0

// The console's cursor escape, ESC [ row ; col H, as in the timing sample.
#define STRINGIFY_(x) #x
#define STRINGIFY(x) STRINGIFY_(x)
#define AT(row, col) "\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

// A Gouraud table entry: 5 bits a channel, red in bits 4-0, green 9-5, blue 14-10, and bit 15 set (ST-013-R3 §5.4,
// p. 66, as face_shade's test writes them).
#define ENTRY_MSB 0x8000
#define ENTRY_GREEN_SHIFT 5
#define ENTRY_BLUE_SHIFT 10
#define GOURAUD_CORNERS 4

// The frame rate's tenths.
#define TENTHS 10

// A longword's bytes, most significant first, as the SH-2 holds it in memory (big endian), for the lists' hash.
#define BYTE_BITS 8
#define BYTE_MASK 0xFF
#define LONG_TOP_BYTE_SHIFT 24

// The work area: one pool per field of workarea_mic3d_t, each of the type mic3d/workarea.h sizes for it. Static,
// because libmic3d holds them for the whole run.
static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_z_values_t _z_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;

static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values,
	.z_values = &_z_values,
	.screen_points = &_screen_points,
	.sort_singles = &_sort_singles,
	.cmdts = &_cmdts,
	.render_matrices = &_render_matrices,
	.light_matrices = &_light_matrices,
	.colors = &_colors,
	.work = &_work
};

static sort_list_t _sort_lists[DEMO_SORT_LIST_COUNT];

// One model as the demo draws it: satasset's mesh, copied so it can be given its faces' normals, and the sphere
// round its points (in its own axes) the cull tests.
typedef struct {
	mesh_t mesh;
	fix16_vec3_t centre;
	fix16_t radius;
} demo_model_t;

// The models' face normals, one a polygon: satasset's mesh format writes none (polygon_normals is NULL), and flat
// lighting reads them, so they are worked out here from each face's corners (_normals_make).
//? satasset's mesh format gives no face normals (#666's notes propose it): a model lit flat needs them in the mesh
//? (mesh_t polygon_normals), so every program that lights a converted model flat works them out itself, as here.
// The tiles are all of the same cells (make_models.py), so every one has ground00's count; _model_make asserts it.
static fix16_vec3_t _ground_normals[DEMO_GROUND_TILES][GROUND00_POLYGONS];
static const mesh_t * const _ground_sources[DEMO_GROUND_TILES] = {
	&ground00, &ground01, &ground02, &ground03, &ground10, &ground11, &ground12, &ground13,
	&ground20, &ground21, &ground22, &ground23, &ground30, &ground31, &ground32, &ground33
};
static fix16_vec3_t _obelisk_normals[OBELISK_POLYGONS];
static fix16_vec3_t _pyramid_normals[PYRAMID_POLYGONS];
static fix16_vec3_t _ring_normals[RING_POLYGONS];
static fix16_vec3_t _crystal_normals[CRYSTAL_POLYGONS];
// The obelisk's and the ring's faces with DEMO_STANDING_SORT (_model_sort_set): satasset's are const and all of one sort.
//? satasset writes every face SORT_TYPE_CENTER (tools/asset/model.c MESH_SORT_TYPE), with no way to ask for another:
//? a model that needs one copies its faces as here, #894.
static polygon_t _obelisk_polygons_sorted[OBELISK_POLYGONS];
static polygon_t _ring_polygons_sorted[RING_POLYGONS];

static demo_model_t _ground[DEMO_GROUND_TILES];
static demo_model_t _obelisk;
static demo_model_t _pyramid;
static demo_model_t _ring;
static demo_model_t _crystal;

// What may be drawn each frame, in this order: a model and its world matrix. render_mesh_xform keeps the matrix's
// pointer until render_end, so they are static.
static const demo_model_t *_draw_models[DEMO_MESHES];
static fix16_mat43_t _worlds[DEMO_MESHES];

static rgb1555_t _sky[DEMO_SCREEN_LINES];

// The fields since power on, counted at each V-blank-in.
static volatile uint32_t _fields;

static void _field_count(void *work);
#ifdef DEMO_LIST_HASHES
static uint32_t _list_hash(uint32_t commands);
#endif
static void _title_print(void);
#ifndef DEMO_CLOCK_FRAMES
static void _mean_print(render_cpus_t cpus, uint32_t loop, uint32_t frames, uint32_t master_us, uint32_t slave_us);
#endif
static void _model_make(demo_model_t *model, const mesh_t *source, fix16_vec3_t *normals, uint32_t capacity);
static void _model_sort_set(demo_model_t *model, polygon_t *faces, sort_type_t sort_type);
static bool _model_seen(const demo_model_t *model, const fix16_mat43_t *world);
static void _cue_tables_put(void);
static void _lights_set(void);
static void _sky_set(void);
static void _scene_place(uint32_t clock);
static void _camera_place(uint32_t clock);
static fix16_t _fix16_whole(int32_t units);

#ifdef DEMO_TEXT_PAD
// The A/B's placement reps (#871, demo3d.py --ab): DEMO_TEXT_PAD instructions that never run, which move the code
// linked after them, libmic3d's among it, in the SH-2's cache: its 64 entries are picked by address bits 9 to 4
// (SH7604 hardware manual 8.1, p.213), and the native charges the cache's misses.
__attribute__((noinline)) void
demo_text_pad(void)
{
	__asm__ volatile (".rept " STRINGIFY(DEMO_TEXT_PAD) "\n\tnop\n\t.endr");
}

// Never true, and the compiler can't know it: the call keeps the pad in the program (the linker drops what nothing
// reaches).
static volatile bool _pad_run = false;
#endif

void
user_init(void)
{
	// libmic3d draws in the mode set here (#111), 352x224, the VDP2's normal B horizontal mode.
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, DEMO_SKY_TOP_R, DEMO_SKY_TOP_G, DEMO_SKY_TOP_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	// The sprite layer: libmic3d's polygons are RGB sprite dots, so the frame buffer is the mixed one (the viewer
	// sample's), whose dots with the MSB set show as RGB.
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp1_sync_interval_set(DEMO_VDP1_INTERVAL);
	vdp2_sprite_priority_set(0, DEMO_SPRITE_PRIORITY);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_vdp2_background_set(RGB1555(1, DEMO_TEXT_BACK_R, DEMO_TEXT_BACK_G, DEMO_TEXT_BACK_B));
	dbgio_dev_font_load();

	_sky_set();

	vdp2_sync();
	vdp2_sync_wait();

	vdp_sync_vblank_in_set(_field_count, NULL);

	mic3d_init(&_workarea);

	// The near and far levels are worked out from the view distance the perspective sets, so it goes first, and
	// the sort lists last, as render_sort_depth_set reads both levels (the viewer sample says the same).
	render_perspective_set(DEMO_FOV_ANGLE);
	render_near_level_set(DEMO_NEAR_LEVEL);
	render_far_level_set(DEMO_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, DEMO_SORT_LIST_COUNT);
	gst_set(VDP1_VRAM(DEMO_GST_VRAM));

	_cue_tables_put();
	render_depth_cue_set(VDP1_VRAM(DEMO_CUE_VRAM), DEMO_CUE_COUNT, _fix16_whole(DEMO_CUE_NEAR),
	    _fix16_whole(DEMO_CUE_FAR));
	_lights_set();
	render_flags_set(RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE);

	for (uint32_t t = 0; t < DEMO_GROUND_TILES; t++) {
		_model_make(&_ground[t], _ground_sources[t], _ground_normals[t], GROUND00_POLYGONS);
	}
	_model_make(&_obelisk, &obelisk, _obelisk_normals, OBELISK_POLYGONS);
	_model_make(&_pyramid, &pyramid, _pyramid_normals, PYRAMID_POLYGONS);
	_model_make(&_ring, &ring, _ring_normals, RING_POLYGONS);
	_model_make(&_crystal, &crystal, _crystal_normals, CRYSTAL_POLYGONS);
	_model_sort_set(&_obelisk, _obelisk_polygons_sorted, DEMO_STANDING_SORT);
	_model_sort_set(&_ring, _ring_polygons_sorted, DEMO_STANDING_SORT);

	// Both SH-2s from the first frame: libmic3d starts the job system on the slave (render_cpus_set). The command
	// lists' check starts one of its discs on the master alone (CMakeLists.txt's demo3d_lists_master).
#ifdef DEMO_START_MASTER
	render_cpus_t cpus = RENDER_CPUS_MASTER;
#else
	render_cpus_t cpus = RENDER_CPUS_SPLIT;
#endif
	render_cpus_set(cpus);

	input_init();
	// libmeter's rows, Y showing and hiding them: where each frame's time goes on both SH-2s and the VDP1, and
	// the memory. The demo prints them with its own dbgio (PERF_METER_OUTPUT_PROGRAM), under its readout. It starts
	// the master's FRT counter (cpu_perf_init), which the record's times read too; nothing calls cpu_perf_init after
	// it, which would cut its frame short (meter_limits' control, #415).
	const perf_meter_config_t meter_config = {
		.buttons = DEMO_METER_BUTTON,
		.shown = false,
		.output = PERF_METER_OUTPUT_PROGRAM
	};
	perf_meter_init(&meter_config);
	bool meter_shown = false;
	uint32_t meter_frames = 0;

	for (uint32_t i = 0; i < DEMO_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
#ifdef DEMO_LIST_HASHES
	for (uint32_t i = 0; i < DEMO_CONTROL_FRAMES; i++) {
		RECORD[DEMO_LIST_HASHES_WORD + i] = 0;
	}
#endif
	RECORD[DEMO_W_POLYS_MIN] = UINT32_MAX;

	const uint8_t rate = vdp2_tvmd_refresh_rate_get();
	const uint32_t start_fields = _fields;

	// The clock starts at the hold's end; 0 while it holds.
	bool holding = true;
	uint32_t clock_start = 0;
	input_buttons_t last_held = 0;

	// The readout's window: its frames, its first field, and the last frame's times.
	uint32_t window_frames = 0;
	uint32_t window_start = _fields;
	cpu_perf_t master_time;
	bool readout_due = true;
	// The turn's mean (demo3d.h's DEMO_MEAN_ROW). mean_on while a turn is summed, mean_loop the camera's turn it is
	// (or, after A, the turn to see out first), and its frames and the render's microseconds on each SH-2; shown_*
	// what the row shows, the last whole turn's sums, no frames for dashes.
	bool mean_on = false;
	uint32_t mean_loop = 0;
	uint32_t mean_frames = 0;
	uint32_t mean_master_us = 0;
	uint32_t mean_slave_us = 0;
	uint32_t shown_loop = 0;
	uint32_t shown_frames = 0;
	uint32_t shown_master_us = 0;
	uint32_t shown_slave_us = 0;

	_title_print();

#ifdef DEMO_TEXT_PAD
	if (_pad_run) {
		demo_text_pad();
	}
#endif

	while (true) {
		input_update();
		const input_device_t * const pad = input_find(PAD_PORT, PAD_CONNECTOR);
		const input_buttons_t held = (pad != NULL) ? pad->held : 0;
		const input_buttons_t pressed = held & ~last_held;
		last_held = held;

		const uint32_t now = _fields;

		if (holding && (((now - start_fields) >= DEMO_HOLD_FIELDS) || ((pressed & INPUT_START) != 0))) {
			holding = false;
			clock_start = now;
			window_frames = 0;
			window_start = now;
			readout_due = true;
			// The first turn starts with the flight, at the path's start.
			mean_on = true;
			mean_loop = 0;
			mean_frames = 0;
			mean_master_us = 0;
			mean_slave_us = 0;
			shown_frames = 0;
			// The title's rows go: the screen is the scene and the readout from here on.
			dbgio_printf("\x1b[2J");
		}

		if ((pressed & INPUT_A) != 0) {
			cpus = (cpus == RENDER_CPUS_SPLIT) ? RENDER_CPUS_MASTER : RENDER_CPUS_SPLIT;
			render_cpus_set(cpus);
			readout_due = true;
			// A turn mixing both ways would average neither: the turn under way is dropped, and the next one starts
			// at the path's start, so both ways average the same path.
			mean_on = false;
			mean_loop = ((now - clock_start) * DEMO_PATH_STEP) / DEMO_PATH_TURN;
			shown_frames = 0;
		}

#ifdef DEMO_CLOCK_FRAMES
		// The control's clock (CMakeLists.txt's demo3d_frames discs): DEMO_CLOCK_FRAMES fields a frame drawn, whatever
		// the fields that passed, so a frame count is the same picture on every build and the cull's A/B compares
		// frames (demo3d.py --cull). After DEMO_CONTROL_FRAMES frames the last is drawn again and not counted, so the
		// record and the picture at the run's end are the same on both discs when the cull leaves out nothing seen.
		const bool counting = holding || (RECORD[DEMO_W_FRAMES] < DEMO_CONTROL_FRAMES);
		const uint32_t drawn = counting ? RECORD[DEMO_W_FRAMES] : (DEMO_CONTROL_FRAMES - 1);
		const uint32_t clock = holding ? 0 : (drawn * DEMO_CLOCK_FRAMES);
#else
		const bool counting = true;
		const uint32_t clock = holding ? 0 : (now - clock_start);
#endif

		_camera_place(clock);
		_scene_place(clock);

		cpu_perf_clear(&master_time);
		cpu_perf_start(&master_time);
		for (uint32_t i = 0; i < DEMO_MESHES; i++) {
			const mesh_t * const mesh = &_draw_models[i]->mesh;

			if (!_model_seen(_draw_models[i], &_worlds[i])) {
				continue;
			}
			// Split, only meshes of DEMO_SPLIT_POINTS or more (decisions.md, #115): the hand-off costs more than a small
			// mesh's work.
			if (cpus == RENDER_CPUS_SPLIT) {
				render_cpus_set((mesh->points_count >= DEMO_SPLIT_POINTS) ? RENDER_CPUS_SPLIT : RENDER_CPUS_MASTER);
			}
			render_mesh_xform(mesh, &_worlds[i]);
		}
		cpu_perf_stop(&master_time);

		// The meshes above went while the VDP1 drew the last frame's list (#891): they write only work RAM, the
		// command tables and the light's Gouraud tables in libmic3d's pools, and every VDP1 VRAM write waits for
		// render_end. Here the last list's change (DEMO_VDP1_INTERVAL: at the first VBLANK-IN after its drawing ended,
		// vdp1_sync_wait returning after it), so render_end's DMA and its subroutine link reach a VDP1 that draws nothing
		// (#889). The master's time is the meshes and render_end, without this wait.
		vdp1_sync_wait();
		perf_meter_update();

		cpu_perf_start(&master_time);
		render_end();
		cpu_perf_stop(&master_time);

		vdp1_sync_render();
		vdp1_sync();

		const uint32_t polygons = render_cmdt_count_get();
		const uint32_t master_ticks = cpu_perf_ticks_get(&master_time);
		const uint32_t slave_ticks = (cpus == RENDER_CPUS_SPLIT) ? cpu_perf_ticks_get(render_slave_perf_get()) : 0;
		const uint32_t master_us = cpu_perf_ticks_us(master_ticks, master_time.clock_div, cpu_perf_clock_get());
		const uint32_t slave_us = cpu_perf_ticks_us(slave_ticks, master_time.clock_div, cpu_perf_clock_get());

#ifndef DEMO_CLOCK_FRAMES
		// The turn's mean. A frame belongs to the turn its clock is in, in path steps from the path's start
		// (_camera_place). The first frame of the next turn ends it: the row shows it from then on, and the record
		// keeps its sums and the run's sums so far, which don't have this frame yet, so demo3d.py checks one against
		// the other on the same frames.
		if (!holding) {
			const uint32_t loop = (clock * DEMO_PATH_STEP) / DEMO_PATH_TURN;

			if (loop != mean_loop) {
				if (mean_on) {
					shown_loop = loop;
					shown_frames = mean_frames;
					shown_master_us = mean_master_us;
					shown_slave_us = mean_slave_us;
					RECORD[DEMO_W_MEAN_LOOP] = shown_loop;
					RECORD[DEMO_W_MEAN_FRAMES] = mean_frames;
					RECORD[DEMO_W_MEAN_MASTER_US] = mean_master_us;
					RECORD[DEMO_W_MEAN_SLAVE_US] = mean_slave_us;
					RECORD[DEMO_W_SHOWN_FRAMES] += mean_frames;
					RECORD[DEMO_W_SHOWN_MASTER_US] += mean_master_us;
					RECORD[DEMO_W_SHOWN_SLAVE_US] += mean_slave_us;
					RECORD[DEMO_W_RUN_FRAMES] = RECORD[DEMO_W_FRAMES];
					RECORD[DEMO_W_RUN_MASTER_US] = RECORD[DEMO_W_SPLIT_MASTER_US] + RECORD[DEMO_W_ALONE_MASTER_US];
					RECORD[DEMO_W_RUN_SLAVE_US] = RECORD[DEMO_W_SPLIT_SLAVE_US];
				}
				mean_on = true;
				mean_loop = loop;
				mean_frames = 0;
				mean_master_us = 0;
				mean_slave_us = 0;
			}
			if (mean_on) {
				mean_frames++;
				mean_master_us += master_us;
				mean_slave_us += slave_us;
			}
		}
#endif

		RECORD[DEMO_W_MAGIC] = DEMO_RECORD_MAGIC;
		RECORD[DEMO_W_RATE] = rate;
		if (holding) {
			RECORD[DEMO_W_HOLD_POLYS] = polygons;
		} else if (counting) {
#ifdef DEMO_LIST_HASHES
			// The list the VDP1 was given this frame, in its VRAM once vdp1_sync_render saw its DMA end (#871, #891)
			RECORD[DEMO_LIST_HASHES_WORD + RECORD[DEMO_W_FRAMES]] = _list_hash(polygons);
#endif
			RECORD[DEMO_W_FRAMES]++;
			RECORD[DEMO_W_FIELDS] = _fields - clock_start;
			RECORD[DEMO_W_POLYS_SUM] += polygons;
			if (polygons < RECORD[DEMO_W_POLYS_MIN]) {
				RECORD[DEMO_W_POLYS_MIN] = polygons;
			}
			if (polygons > RECORD[DEMO_W_POLYS_MAX]) {
				RECORD[DEMO_W_POLYS_MAX] = polygons;
			}
			if (cpus == RENDER_CPUS_SPLIT) {
				RECORD[DEMO_W_SPLIT_FRAMES]++;
				RECORD[DEMO_W_SPLIT_MASTER_US] += master_us;
				RECORD[DEMO_W_SPLIT_SLAVE_US] += slave_us;
			} else {
				RECORD[DEMO_W_ALONE_FRAMES]++;
				RECORD[DEMO_W_ALONE_MASTER_US] += master_us;
			}
		}

#ifndef DEMO_CLOCK_FRAMES
		// The control's discs print nothing in flight: their frame rates differ, and their pictures are compared.
		window_frames++;
		const uint32_t window_fields = _fields - window_start;

		if (!holding && (window_fields >= DEMO_WINDOW_FIELDS)) {
			// Frames a second, in tenths: the window's frames over its fields, times the fields a second.
			const uint32_t fps_tenths = (window_frames * rate * TENTHS) / window_fields;

			dbgio_printf(AT(DEMO_TEXT_ROW, DEMO_TEXT_COL) "FPS %2lu.%lu  POLYS %4lu  %s",
			    (unsigned long)(fps_tenths / TENTHS), (unsigned long)(fps_tenths % TENTHS),
			    (unsigned long)polygons, (cpus == RENDER_CPUS_SPLIT) ? "SPLIT " : "MASTER");
			_mean_print(cpus, shown_loop, shown_frames, shown_master_us, shown_slave_us);
			dbgio_flush();
			// The text's DMA goes at the next V-blank-in (the hires sample's readout).
			vdp2_sync();

			window_frames = 0;
			window_start += window_fields;
			readout_due = false;
		} else if (readout_due) {
			// Before a whole window (the hold, and the first second of the flight) the readout shows only what
			// doesn't depend on the frame rate: the polygons, the same each frame of the hold's still picture, and
			// which CPUs work.
			dbgio_printf(AT(DEMO_TEXT_ROW, DEMO_TEXT_COL) "FPS --.-  POLYS %4lu  %s",
			    (unsigned long)polygons, (cpus == RENDER_CPUS_SPLIT) ? "SPLIT " : "MASTER");
			if (!holding) {
				// Dashes after A, over the other way's mean; the last turn's again after the meter's rows go.
				_mean_print(cpus, shown_loop, shown_frames, shown_master_us, shown_slave_us);
			}
			dbgio_flush();
			vdp2_sync();
			readout_due = false;
		}

		// The meter's rows, while it is shown: each made again every PERF_METER_PERIOD updates, so printed then.
		// Hidden, its rows go and the readout is printed again on the cleared screen.
		const bool shown = perf_meter_shown();

		if (shown && (!meter_shown || (++meter_frames >= PERF_METER_PERIOD))) {
			for (uint32_t r = 0; r < PERF_METER_ROWS; r++) {
				dbgio_printf("\x1b[%lu;%luH%s", (unsigned long)(DEMO_METER_ROW + r), (unsigned long)DEMO_TEXT_COL,
				    perf_meter_row_get(r));
			}
			dbgio_flush();
			vdp2_sync();
			meter_frames = 0;
		} else if (!shown && meter_shown) {
			dbgio_printf("\x1b[2J");
			if (holding) {
				_title_print();
			}
			readout_due = true;
		}
		meter_shown = shown;
#else
		(void)window_start;
		(void)window_frames;
		(void)readout_due;
		(void)meter_shown;
		(void)meter_frames;
		(void)mean_on;
		(void)mean_loop;
		(void)mean_frames;
		(void)mean_master_us;
		(void)mean_slave_us;
		(void)shown_loop;
		(void)shown_frames;
		(void)shown_master_us;
		(void)shown_slave_us;
#endif
	}
}

static void
_field_count(void *work __unused)
{
	_fields++;
}

// The title the hold shows, centred.
#ifdef DEMO_LIST_HASHES
// FNV-1a over the frame's command tables in VDP1 VRAM, libmic3d's fixed ones and its commands, a longword at a time
// in memory order (demo3d.h, as mic3d's dual.c hashes them).
static uint32_t
_list_hash(uint32_t commands)
{
	const volatile uint32_t * const src = (const volatile uint32_t *)VDP1_VRAM(0);
	const uint32_t words = ((DEMO_LIST_FIXED_TABLES + commands) * DEMO_CMDT_BYTES) / sizeof(uint32_t);

	uint32_t h = DEMO_FNV_OFFSET;

	for (uint32_t w = 0; w < words; w++) {
		const uint32_t word = src[w];

		for (int32_t shift = LONG_TOP_BYTE_SHIFT; shift >= 0; shift -= BYTE_BITS) {
			h ^= (word >> shift) & BYTE_MASK;
			h *= DEMO_FNV_PRIME;
		}
	}

	return h;
}
#endif

static void
_title_print(void)
{
	dbgio_printf(AT(DEMO_TITLE_ROW, DEMO_TITLE_COL) " JANUS 3D TECH DEMO ");
	dbgio_printf(AT(DEMO_TITLE_LINE2_ROW, DEMO_TITLE_LINE2_COL) " libmic3d  gamemath  two SH-2s ");
	dbgio_printf(AT(DEMO_TITLE_LINE3_ROW, DEMO_TITLE_LINE3_COL) " START flies  A splits  Y meter ");
}

#ifndef DEMO_CLOCK_FRAMES
// The means' row (demo3d.h's DEMO_MEAN_ROW): the turn of the path averaged (LOOP, from 1), and the render's mean
// microseconds a frame on the master (M) and on the slave (S) over the frames (FR) the turn took, each rounded down;
// dashes until a turn is whole. With the master alone the slave does none of the render (its time isn't read), so it
// shows a dash and not a 0 it didn't measure. Every way is the same width, so each covers what was there.
static void
_mean_print(render_cpus_t cpus, uint32_t loop, uint32_t frames, uint32_t master_us, uint32_t slave_us)
{
	if (frames == 0) {
		dbgio_printf(AT(DEMO_MEAN_ROW, DEMO_TEXT_COL) "LOOP -- US  M -----  S -----  FR ----");
	} else if (cpus == RENDER_CPUS_SPLIT) {
		dbgio_printf(AT(DEMO_MEAN_ROW, DEMO_TEXT_COL) "LOOP %2lu US  M %5lu  S %5lu  FR %4lu", (unsigned long)loop,
		    (unsigned long)(master_us / frames), (unsigned long)(slave_us / frames), (unsigned long)frames);
	} else {
		dbgio_printf(AT(DEMO_MEAN_ROW, DEMO_TEXT_COL) "LOOP %2lu US  M %5lu  S     -  FR %4lu", (unsigned long)loop,
		    (unsigned long)(master_us / frames), (unsigned long)frames);
	}
}
#endif

// A whole number of units in fix16.
static fix16_t
_fix16_whole(int32_t units)
{
	return fix16_int32_from(units);
}

// The model as satasset wrote it, with one normal a face: the cross product of its diagonals, (C - A) x (D - B), made a
// unit vector. For a quad that is the face's normal whether or not its four corners are in one plane, and for a
// triangle (D = C, satasset's rule) it is (C - A) x (C - B), the triangle's. make_models.py writes every face
// counter-clockwise seen from outside, so it points out of the solid: the side flat lighting lights.
// The model's faces with another sort type, in faces (as many as the model has): a copy of its mesh's, which satasset
// makes const. Made once before the first frame, so the slave, which reads a split mesh's faces too, never holds an
// older copy in its cache.
static void
_model_sort_set(demo_model_t *model, polygon_t *faces, sort_type_t sort_type)
{
	for (uint32_t i = 0; i < model->mesh.polygons_count; i++) {
		faces[i] = model->mesh.polygons[i];
		faces[i].flags.sort_type = sort_type;
	}
	model->mesh.polygons = faces;
}

static void
_model_make(demo_model_t *model, const mesh_t *source, fix16_vec3_t *normals, uint32_t capacity)
{
	assert(source->polygons_count <= capacity);
	(void)capacity;

	for (uint32_t i = 0; i < source->polygons_count; i++) {
		const uint16_t * const p = source->polygons[i].indices.p;
		fix16_vec3_t ac;
		fix16_vec3_t bd;

		fix16_vec3_sub(&source->points[p[2]], &source->points[p[0]], &ac);
		fix16_vec3_sub(&source->points[p[3]], &source->points[p[1]], &bd);
		fix16_vec3_cross(&ac, &bd, &normals[i]);
		fix16_vec3_normalize(&normals[i]);
	}

	model->mesh = *source;
	model->mesh.polygon_normals = normals;

	// The sphere: the centre of the box round the points, and the farthest point from it.
	fix16_vec3_t least = source->points[0];
	fix16_vec3_t most = source->points[0];

	for (uint32_t i = 1; i < source->points_count; i++) {
		const fix16_vec3_t * const p = &source->points[i];

		least.x = (p->x < least.x) ? p->x : least.x;
		least.y = (p->y < least.y) ? p->y : least.y;
		least.z = (p->z < least.z) ? p->z : least.z;
		most.x = (p->x > most.x) ? p->x : most.x;
		most.y = (p->y > most.y) ? p->y : most.y;
		most.z = (p->z > most.z) ? p->z : most.z;
	}
	model->centre.x = least.x + ((most.x - least.x) / 2);
	model->centre.y = least.y + ((most.y - least.y) / 2);
	model->centre.z = least.z + ((most.z - least.z) / 2);
	model->radius = 0;
	for (uint32_t i = 0; i < source->points_count; i++) {
		fix16_vec3_t d;

		fix16_vec3_sub(&source->points[i], &model->centre, &d);
		const fix16_t length = fix16_vec3_length(&d);

		model->radius = (length > model->radius) ? length : model->radius;
	}
	// fix16_vec3_length rounds: a unit more, so the sphere holds every point.
	model->radius += _fix16_whole(DEMO_CULL_SLACK);
}

// Whether any of a model can be on the screen: its sphere, turned and moved by its world matrix and then by the
// camera's (camera_matrix_get, the view space where z is negative in front), against the view's pyramid, the near
// and far planes and the four sides, each side widened by the sphere's radius over its cosine. A sphere wholly
// outside one of them has nothing to draw, and libmic3d would still transform its points and test each face.
//? libmic3d has no cull of a whole mesh (#666's notes propose render_mesh_xform's own bound test): render_mesh_xform
//? transforms every point and tests every face of a mesh out of view, so the program tests the sphere itself.
static bool
_model_seen(const demo_model_t *model, const fix16_mat43_t *world)
{
#ifdef DEMO_NO_CULL
	(void)model;
	(void)world;
	return true;
#else
	fix16_vec3_t at;
	fix16_vec3_t view;

	fix16_mat43_pos3_mul(world, &model->centre, &at);
	fix16_mat43_pos3_mul(camera_matrix_get(), &at, &view);

	const fix16_t depth = -view.z;
	const fix16_t r = model->radius;

	if (((depth + r) < _fix16_whole(DEMO_CULL_NEAR)) || ((depth - r) > _fix16_whole(DEMO_CULL_FAR))) {
		return false;
	}
	const fix16_t reach = fix16_mul(depth, DEMO_CULL_TAN) + fix16_mul(r, DEMO_CULL_SEC);
	const fix16_t x = (view.x < 0) ? -view.x : view.x;
	const fix16_t y = (view.y < 0) ? -view.y : view.y;

	return (x <= reach) && (y <= reach);
#endif
}

// The depth cue's tables, word by word (VDP1 VRAM is written a word at a time): table k's four entries are the
// neutral entry less k's share of each channel's fade (demo3d.h).
static void
_cue_tables_put(void)
{
	volatile uint16_t * const tables = (volatile uint16_t *)VDP1_VRAM(DEMO_CUE_VRAM);

	for (uint32_t k = 0; k < DEMO_CUE_COUNT; k++) {
		const uint16_t r = DEMO_CUE_ENTRY_NEUTRAL - ((k * DEMO_CUE_FADE_R) / (DEMO_CUE_COUNT - 1));
		const uint16_t g = DEMO_CUE_ENTRY_NEUTRAL - ((k * DEMO_CUE_FADE_G) / (DEMO_CUE_COUNT - 1));
		const uint16_t b = DEMO_CUE_ENTRY_NEUTRAL - ((k * DEMO_CUE_FADE_B) / (DEMO_CUE_COUNT - 1));
		const uint16_t entry = ENTRY_MSB | r | (g << ENTRY_GREEN_SHIFT) | (b << ENTRY_BLUE_SHIFT);

		for (uint32_t c = 0; c < GOURAUD_CORNERS; c++) {
			tables[(k * GOURAUD_CORNERS) + c] = entry;
		}
	}
}

// A light's direction from demo3d.h's thousandths, as a unit vector.
static void
_light_dir(light_id_t id, int32_t x, int32_t y, int32_t z)
{
	fix16_vec3_t dir = {
		.x = fix16_int32_from(x) / DEMO_DIR_UNIT,
		.y = fix16_int32_from(y) / DEMO_DIR_UNIT,
		.z = fix16_int32_from(z) / DEMO_DIR_UNIT
	};

	fix16_vec3_normalize(&dir);
	light_dir_set(id, &dir);
}

// The moon and the fill (demo3d.h), on; the rest of libmic3d's lights stay off.
static void
_lights_set(void)
{
	_light_dir(0, DEMO_MOON_DIR_X, DEMO_MOON_DIR_Y, DEMO_MOON_DIR_Z);
	light_color_set(0, RGB1555(1, DEMO_MOON_R, DEMO_MOON_G, DEMO_MOON_B));
	light_toggle(0, true);

	_light_dir(1, DEMO_FILL_DIR_X, DEMO_FILL_DIR_Y, DEMO_FILL_DIR_Z);
	light_color_set(1, RGB1555(1, DEMO_FILL_R, DEMO_FILL_G, DEMO_FILL_B));
	light_toggle(1, true);

	light_flat_rule_set(LIGHT_FLAT_RULE_SUM, 0);
}

// The sky, one colour a line: from the top colour to the horizon's, straight in each channel, then the horizon's.
static void
_sky_set(void)
{
	for (uint32_t y = 0; y < DEMO_SCREEN_LINES; y++) {
		const uint32_t t = (y < DEMO_SKY_HORIZON_LINE) ? y : DEMO_SKY_HORIZON_LINE;
		const uint32_t r = DEMO_SKY_TOP_R + ((DEMO_SKY_HORIZON_R - DEMO_SKY_TOP_R) * t) / DEMO_SKY_HORIZON_LINE;
		const uint32_t g = DEMO_SKY_TOP_G + ((DEMO_SKY_HORIZON_G - DEMO_SKY_TOP_G) * t) / DEMO_SKY_HORIZON_LINE;
		const uint32_t b = DEMO_SKY_TOP_B + ((DEMO_SKY_HORIZON_B - DEMO_SKY_TOP_B) * t) / DEMO_SKY_HORIZON_LINE;

		_sky[y] = RGB1555(1, r, g, b);
	}
	vdp2_scrn_back_buffer_set(SKY_VRAM, _sky, DEMO_SCREEN_LINES);
	vdp2_scrn_back_sync();
}

// A point on the path's circle at angle a, its height h.
static void
_path_point(angle_t a, int32_t h, fix16_vec3_t *out)
{
	out->x = fix16_mul(_fix16_whole(DEMO_PATH_RADIUS), fix16_cos(a));
	out->y = _fix16_whole(h);
	out->z = fix16_mul(_fix16_whole(DEMO_PATH_RADIUS), fix16_sin(a));
}

// The camera on the path at the clock's angle, looking at the point DEMO_PATH_LOOK ahead and a little lower.
static void
_camera_place(uint32_t clock)
{
	const angle_t a = (angle_t)(clock * DEMO_PATH_STEP + DEMO_PATH_START);
	const fix16_t bob = fix16_mul(_fix16_whole(DEMO_PATH_BOB), fix16_sin((angle_t)(a * DEMO_PATH_WAVES)));
	camera_t camera;

	_path_point(a, DEMO_PATH_HEIGHT, &camera.position);
	camera.position.y += bob;
	_path_point((angle_t)(a + DEMO_PATH_LOOK), DEMO_PATH_HEIGHT - DEMO_PATH_LOOK_DROP, &camera.target);
	camera.target.y += bob;
	camera.up.x = 0;
	camera.up.y = _fix16_whole(DEMO_UP_Y);
	camera.up.z = 0;

	// camera_lookat builds the rotation from the three vectors, camera_moveto then sets the translation that takes
	// the position to the origin: together, the look-at matrix (the viewer sample's).
	camera_lookat(&camera);
	camera_moveto(&camera);
}

// A world matrix turned about Y by yaw and standing at (x, y, z).
static void
_world_yaw(fix16_mat43_t *world, angle_t yaw, fix16_t x, fix16_t y, fix16_t z)
{
	fix16_mat43_identity(world);
	fix16_mat33_y_rotate(&world->rotation, yaw, &world->rotation);
	world->translation.x = x;
	world->translation.y = y;
	world->translation.z = z;
}

// Every model's mesh and world matrix for the clock. The world matrices only turn and move: flat lighting turns the
// lights into a mesh's axes by its matrix's rotation, which is right only for a rotation (mic3d.h).
static void
_scene_place(uint32_t clock)
{
	uint32_t m = 0;

	for (uint32_t t = 0; t < DEMO_GROUND_TILES; t++) {
		_draw_models[m] = &_ground[t];
		fix16_mat43_identity(&_worlds[m]);
		m++;
	}

	const angle_t slot = (angle_t)(0x10000 / DEMO_SLOTS);

	// The rings, on the even slots: each stands across the path, its axis (the ring's Z) along the circle's
	// direction there, and turns about that axis. The direction at angle a is (-sin a, 0, cos a), the ring's Z
	// turned about Y by -a: Y's turn first, then the spin about Z, so the product is Ry Rz.
	for (uint32_t r = 0; r < DEMO_RINGS; r++) {
		const angle_t a = (angle_t)(2 * r * slot);
		fix16_vec3_t at;

		_path_point(a, DEMO_RING_HEIGHT, &at);
		_draw_models[m] = &_ring;
		_world_yaw(&_worlds[m], (angle_t)-a, at.x, at.y, at.z);
		fix16_mat33_z_rotate(&_worlds[m].rotation, (angle_t)(clock * DEMO_RING_SPIN + r * DEMO_RING_PHASE),
		    &_worlds[m].rotation);
		m++;
	}

	// The obelisks, on the odd slots, a pair a slot: one inside the path and one outside, square to it.
	for (uint32_t o = 0; o < DEMO_OBELISKS; o++) {
		const angle_t a = (angle_t)((2 * (o / 2) + 1) * slot);
		const int32_t radius = DEMO_PATH_RADIUS + (((o & 1) != 0) ? DEMO_OBELISK_SPREAD : -DEMO_OBELISK_SPREAD);
		const fix16_t x = fix16_mul(_fix16_whole(radius), fix16_cos(a));
		const fix16_t z = fix16_mul(_fix16_whole(radius), fix16_sin(a));

		_draw_models[m] = &_obelisk;
		_world_yaw(&_worlds[m], (angle_t)-a, x, 0, z);
		m++;
	}

	// The pyramids: outside the path, then inside it.
	for (uint32_t p = 0; p < DEMO_PYRAMIDS; p++) {
		const bool out = (p < DEMO_PYRAMIDS_OUT);
		const angle_t a = out ? (angle_t)(p * (0x10000 / DEMO_PYRAMIDS_OUT)) :
		    (angle_t)((p - DEMO_PYRAMIDS_OUT) * (0x10000 / DEMO_PYRAMIDS_IN) + DEMO_PYRAMID_IN_PHASE);
		const int32_t radius = out ? DEMO_PYRAMID_OUT_RADIUS : DEMO_PYRAMID_IN_RADIUS;
		const fix16_t x = fix16_mul(_fix16_whole(radius), fix16_cos(a));
		const fix16_t z = fix16_mul(_fix16_whole(radius), fix16_sin(a));

		_draw_models[m] = &_pyramid;
		_world_yaw(&_worlds[m], a, x, 0, z);
		m++;
	}

	// The crystals: over the hills inside the path, turning and rising and falling, each a sixth of a turn on.
	for (uint32_t c = 0; c < DEMO_CRYSTALS; c++) {
		const angle_t a = (angle_t)(c * (0x10000 / DEMO_CRYSTALS));
		const angle_t phase = (angle_t)(clock * DEMO_CRYSTAL_BOB_STEP + c * (0x10000 / DEMO_CRYSTALS));
		const fix16_t x = fix16_mul(_fix16_whole(DEMO_CRYSTAL_RADIUS), fix16_cos(a));
		const fix16_t z = fix16_mul(_fix16_whole(DEMO_CRYSTAL_RADIUS), fix16_sin(a));
		const fix16_t y = _fix16_whole(DEMO_CRYSTAL_HEIGHT) +
		    fix16_mul(_fix16_whole(DEMO_CRYSTAL_BOB), fix16_sin(phase));

		_draw_models[m] = &_crystal;
		_world_yaw(&_worlds[m], (angle_t)(clock * DEMO_CRYSTAL_SPIN), x, y, z);
		m++;
	}
}
