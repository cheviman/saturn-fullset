/**
 *    Name:         dual.c
 *    Description:  libmic3d on both SH-2's test disc (#115, #14): draws dual.h's scene one step at a time, the
 *                  step twice, by the master alone and split in the order dual.h's parity gives, and writes each
 *                  step's times and VDP1 VRAM hashes to VDP2 VRAM, which dual.py reads; the pages show the same
 *                  for a console. Built as mic3d_dual_costs (#328), it also times the split's hand-off (cpu/job.h's
 *                  costs) and shows them on page 1. Its scene can be one of special faces (MIC3D_DUAL_SCENE,
 *                  #884), and then it counts the ones the slave leaves to the master.
 *    Version:      0.4.1
 *    Created:      27-11-2026
 *    Modified:     24-12-2026 (0.4.1: the slave shares the cut faces and the pieces, #1014);
 *                  24-12-2026 (0.4.0: the control whose slave works its points twice, and the pad's flag, #1003);
 *                  24-12-2026 (0.3.2: the record has the slave's jobs, #600);
 *                  24-12-2026 (0.3.1: the deferred faces' scenes, #884);
 *                  24-12-2026 (0.2.3: the control's pad starts when the master waits, #600);
 *                  24-12-2026 (0.2.2: one drawing a list, vdp1_sync_interval_set(-1), #890);
 *                  22-12-2026 (0.2.1: the workarea has no z_values, #955);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "dual.h"

#ifndef MIC3D_DUAL_SCENE
#define MIC3D_DUAL_SCENE DUAL_SCENE_LIT
#endif /* !MIC3D_DUAL_SCENE */

#if MIC3D_DUAL_SCENE != DUAL_SCENE_LIT
// libmic3d's own, for the slave's records of a mesh's faces (__slave_faces_get)
#include <slave.h>
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM): the scene keeps all its data in
// VDP1 VRAM, so nothing else uses the VDP2's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + DUAL_RECORD_OFFSET))

// The sprite priority: libmic3d draws a polygon as a sprite pixel with its MSB set (RGB), and such a pixel takes
// its priority from sprite register 0 (PRISA S0PRIN). 6 is above the back screen, the only other layer this
// program draws (main.c's SPRITE_PRIORITY).
#define SPRITE_PRIORITY 6

// The pages, as frt_perf's: 8 s at 60 Hz, so a photo can be taken at any time.
#define PAGE_FIELDS 480
// The speedup's two decimals, in integers: the master alone's mean over the split master's, times this.
#define SPEEDUP_SCALE		100
#define DUAL_PAGES 4
// The title: the control (CMakeLists.txt's mic3d_dual_stale, the slave's job not purged) says so on every page.
#ifdef MIC3D_DUAL_STALE
#define DUAL_TITLE "mic3d_dual 0.1.0 (#115) CONTROL: stale job"
#elif defined(MIC3D_DUAL_COSTS_PAD)
#define DUAL_TITLE "mic3d_dual 0.2.0 (#328) COSTS, CONTROL: pad"
#elif defined(MIC3D_DUAL_COSTS_POINTS)
#define DUAL_TITLE "mic3d_dual 0.4.0 (#1003) COSTS, CONTROL: points"
#elif defined(MIC3D_DUAL_COSTS)
#define DUAL_TITLE "mic3d_dual 0.2.0 (#328) COSTS"
#elif MIC3D_DUAL_SCENE == DUAL_SCENE_CUT
#define DUAL_TITLE "mic3d_dual 0.3.0 (#884) CUT faces"
#elif MIC3D_DUAL_SCENE == DUAL_SCENE_PIECES
#define DUAL_TITLE "mic3d_dual 0.3.0 (#884) PIECES"
#elif MIC3D_DUAL_SCENE == DUAL_SCENE_TURNED
#define DUAL_TITLE "mic3d_dual 0.3.0 (#884) TURNED faces"
#else
#define DUAL_TITLE "mic3d_dual 0.1.0 (#115)"
#endif
// A sprite layer at priority 0 isn't displayed: the text pages show over the back screen only, and the last page
// shows the scene as the last step left it, for a photo against the emulator's frame.
#define SPRITE_HIDDEN 0

// The work area: one pool per field of workarea_mic3d_t, each of the type mic3d/workarea.h sizes for it. Static,
// because libmic3d holds them for the whole run.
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

// The sort lists render_sort_depth_set is handed: a face's depth goes into 0..COUNT-1, COUNT a power of two, and
// a face past the far level is culled before it gets one (#135).
static sort_list_t _sort_lists[DUAL_SORT_LIST_COUNT];

// The Gouraud tables libmic3d works out when it lights the scene, one a drawn polygon, before it puts them at
// DUAL_LIGHT_GST_VRAM.
static vdp1_gouraud_table_t _light_gouraud[DUAL_LIGHT_GST_COUNT];

// The grid's points, normals, polygons and attributes: one grid's worth, every mesh points at them (exp.c's
// scene, dual.h's macros).
static fix16_vec3_t _points[DUAL_POINTS];
static fix16_vec3_t _normals[DUAL_POINTS];
static polygon_t _polygons[DUAL_FACES];
static attribute_t _attributes[DUAL_FACES];
static mesh_t _meshes[DUAL_GRIDS];
static fix16_mat43_t _worlds[DUAL_GRIDS];

static cpu_perf_t _master_time;

// FNV-1a on from h over bytes of VDP1 VRAM from base, in memory order.
static uint32_t
_fnv_hash(uint32_t h, vdp1_vram_t base, uint32_t bytes)
{
	const volatile uint32_t * const src = (const volatile uint32_t *)base;
	const uint32_t words = bytes / 4;

	for (uint32_t w = 0; w < words; w++) {
		const uint32_t word = src[w];
		const uint8_t b[4] = {
			(uint8_t)(word >> 24),
			(uint8_t)(word >> 16),
			(uint8_t)(word >> 8),
			(uint8_t)(word)
		};
		for (uint32_t i = 0; i < 4; i++) {
			h ^= b[i];
			h *= DUAL_FNV_PRIME;
		}
	}
	return h;
}

#ifdef MIC3D_DUAL_COSTS
// The last split frame's hand-off costs, in the record's order (dual.h's DUAL_C_*).
static uint32_t _frame_costs[DUAL_COSTS_WORDS];

// The slave's half of a mesh (render.c's _points_xform): DUAL_POINTS less the master's (count + 1) / 2.
#define DUAL_SLAVE_POINTS	(DUAL_POINTS - (DUAL_POINTS + 1) / 2)
// What render.c purges from the master's cache after the slave's half of a mesh, timed apart (#328): the same
// three area purges, the same sizes and places in the work area's pools (a screen point 4 bytes, a Z value 2, a
// lit colour 2), this many times, after the steps. render.c's purges aren't the job system's, which counts none
// for libmic3d's jobs (slave.c posts them with no out).
#define DUAL_PURGE_REPS		64
#define DUAL_SCREEN_POINT_BYTES	4
#define DUAL_DEPTH_VALUE_BYTES	4
#define DUAL_COLOR_BYTES	2

static uint32_t
_purge_time(void)
{
	cpu_perf_t perf;
	uint8_t * const screen = _screen_points.pool + (DUAL_POINTS - DUAL_SLAVE_POINTS) * DUAL_SCREEN_POINT_BYTES;
	uint8_t * const depth = _depth_values.pool + (DUAL_POINTS - DUAL_SLAVE_POINTS) * DUAL_DEPTH_VALUE_BYTES;
	uint8_t * const colors = _colors.pool + (DUAL_POINTS - DUAL_SLAVE_POINTS) * DUAL_COLOR_BYTES;

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t r = 0; r < DUAL_PURGE_REPS; r++) {
		cpu_cache_area_purge(screen, DUAL_SLAVE_POINTS * DUAL_SCREEN_POINT_BYTES);
		cpu_cache_area_purge(depth, DUAL_SLAVE_POINTS * DUAL_DEPTH_VALUE_BYTES);
		cpu_cache_area_purge(colors, DUAL_SLAVE_POINTS * DUAL_COLOR_BYTES);
	}
	cpu_perf_stop(&perf);

	return cpu_perf_ticks_get(&perf);
}
#endif

#ifdef MIC3D_DUAL_COSTS_PAD
static void
_slave_spin(uint32_t ticks)
{
	const uint16_t start = cpu_frt_count_get();

	// FRC counts on by 16 bits' wrap.
	while ((uint16_t)(cpu_frt_count_get() - start) < ticks) {
	}
}

// The control's pad (CMakeLists.txt's mic3d_dual_costs_pad calls it on the slave after each job): DUAL_PAD_TICKS
// of the slave's FRC from when the master waits for the job, so the wait grows by the whole pad. Since the slave
// works out faces too (#871) its job ends before the master's part, and a pad from the job's end would lose what the
// master still had to do, which no figure in the record says (#600). The master says it waits for the job from the
// copy's _idle (dual_master_waits): the wait's counter doesn't tell, as libmic3d's wait for the slave's points counts in
// it too (#1003). It is read through the cache, which has no snoop function, and only every DUAL_PAD_POLL_TICKS, to
// leave the master the bus.
static volatile uint32_t _master_waits;

#define MASTER_WAITS	((volatile uint32_t *)((uintptr_t)&_master_waits | CPU_CACHE_THROUGH))

void
dual_master_waits(uint32_t waits)
{
	*MASTER_WAITS = waits;
}

void
dual_slave_pad(void)
{
	while (*MASTER_WAITS == 0) {
		_slave_spin(DUAL_PAD_POLL_TICKS);
	}

	_slave_spin(DUAL_PAD_TICKS);
}
#endif

#if MIC3D_DUAL_SCENE != DUAL_SCENE_LIT
// The mesh drawn last, split: the faces the slave left to the master and the commands it worked out, from libmic3d's
// own records, which stay until the next mesh.
static uint32_t _deferred;
static uint32_t _joined;
static bool _counting;

static void
_faces_count(void)
{
	uint32_t count;
	const split_face_t * const records = __slave_faces_get(&count);

	for (uint32_t r = 0; r < count; r++) {
		if ((records[r].flags & SPLIT_FACE_DEFER) != 0) {
			_deferred++;
		} else {
			_joined++;
		}
	}
}
#endif

#if MIC3D_DUAL_SCENE == DUAL_SCENE_PIECES
static texture_t _texture;
static texture_pieces_t _pieces;

static void
_texture_set(void)
{
	volatile uint16_t * const dots = (volatile uint16_t *)VDP1_VRAM(DUAL_TEXTURE_VRAM);

	for (uint32_t i = 0; i < (DUAL_TEXTURE_SIZE * DUAL_TEXTURE_SIZE); i++) {
		dots[i] = RGB1555(1, i % DUAL_TEXTURE_SIZE, i / DUAL_TEXTURE_SIZE, DUAL_FACE_GREY).raw;
	}

	_texture.vram_index = TEXTURE_VRAM_INDEX(VDP1_VRAM(DUAL_TEXTURE_VRAM));
	_texture.size = TEXTURE_SIZE(DUAL_TEXTURE_SIZE, DUAL_TEXTURE_SIZE);
	tlist_set(&_texture, 1);
	(void)tlist_pieces_make(&_pieces, &_texture, VDP1_CMDT_CM_RGB_32768, DUAL_PIECES, DUAL_PIECES,
	    VDP1_VRAM(DUAL_PIECES_VRAM));
	tlist_pieces_set(&_pieces, 1);
	render_subdivide_set(fix16_int32_from(DUAL_PIECES_DISTANCE));
}
#endif

// Grid g's place, turned by angle.
static void
_world_place(uint32_t g, angle_t angle)
{
	fix16_mat43_t * const world = &_worlds[g];

	fix16_mat43_identity(world);
#if MIC3D_DUAL_SCENE == DUAL_SCENE_CUT
	// Lying flat, its rows across, and then its length
	fix16_mat33_t flat;

	fix16_mat33_x_rotate(&world->rotation, DEG2ANGLE(90.0f), &flat);
	fix16_mat33_y_rotate(&flat, DEG2ANGLE(90.0f) + angle, &world->rotation);
	world->rotation.row[2].x *= DUAL_CUT_LONG;
	world->rotation.row[2].y *= DUAL_CUT_LONG;
	world->rotation.row[2].z *= DUAL_CUT_LONG;
	world->translation.y = fix16_int32_from(DUAL_CAMERA_Y +
	    (((g & 1) ? DUAL_CUT_OFF : -DUAL_CUT_OFF) * ((g & 2) ? 2 : 1)));
	world->translation.z = fix16_int32_from(DUAL_CUT_Z);
#else
	fix16_mat33_y_rotate(&world->rotation, angle, &world->rotation);
	world->translation.x = fix16_int32_from(((g & 1) ? DUAL_CENTRE_X : -DUAL_CENTRE_X));
	world->translation.y = fix16_int32_from(((g & 2) ? DUAL_CENTRE_Y : -DUAL_CENTRE_Y));
	world->translation.z = FIX16(0);
#if MIC3D_DUAL_SCENE == DUAL_SCENE_TURNED
	world->translation.z = fix16_int32_from(DUAL_TURNED_Z);
#endif
#endif
}

static void
_frame_draw(uint32_t step, render_cpus_t cpus, uint32_t *master_ticks, uint32_t *slave_ticks, uint32_t *hash)
{
	render_cpus_set(cpus);
#ifdef MIC3D_DUAL_COSTS
	cpu_jobs_perf_clear();
#endif

	for (uint32_t g = 0; g < DUAL_GRIDS; g++) {
		_world_place(g, (angle_t)(step * DUAL_TURN + g * DUAL_PHASE));
	}

	cpu_perf_clear(&_master_time);
	cpu_perf_start(&_master_time);
	for (uint32_t g = 0; g < DUAL_GRIDS; g++) {
		render_mesh_xform(&_meshes[g], &_worlds[g]);
#if MIC3D_DUAL_SCENE != DUAL_SCENE_LIT
		if (_counting) {
			_faces_count();
		}
#endif
	}
	render_end();
	cpu_perf_stop(&_master_time);

	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	*master_ticks = cpu_perf_ticks_get(&_master_time);
	*slave_ticks = (cpus == RENDER_CPUS_SPLIT) ? cpu_perf_ticks_get(render_slave_perf_get()) : 0;
#ifdef MIC3D_DUAL_COSTS
	if (cpus == RENDER_CPUS_SPLIT) {
		uint32_t starts;
		_frame_costs[DUAL_C_WAIT] = cpu_perf_ticks_get(cpu_jobs_cost_get(CPU_JOBS_COST_MASTER_WAIT));
		_frame_costs[DUAL_C_MASTER_PURGE] = cpu_perf_ticks_get(cpu_jobs_cost_get(CPU_JOBS_COST_MASTER_PURGE));
		_frame_costs[DUAL_C_SLAVE_PURGE] = cpu_perf_ticks_get(cpu_jobs_cost_get(CPU_JOBS_COST_SLAVE_PURGE));
		_frame_costs[DUAL_C_START] = cpu_jobs_slave_start_get(&starts);
		_frame_costs[DUAL_C_STARTS] = starts;
		_frame_costs[DUAL_C_JOBS] = cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE);
	}
#endif
	// The command tables, then on over the Gouraud tables: one hash of both (dual.h).
	const uint32_t h = _fnv_hash(DUAL_FNV_OFFSET, VDP1_VRAM(0), DUAL_CMDT_BYTES);
	*hash = _fnv_hash(h, VDP1_VRAM(DUAL_LIGHT_GST_VRAM), DUAL_GST_BYTES);
}

// The page dbgio holds, on the screen for PAGE_FIELDS.
static void
_page_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
}

static void
_page_summary(uint32_t page)
{
	// The record's words, read from VDP2 VRAM.
	const uint32_t clock = RECORD[DUAL_W_CLOCK];
	const uint32_t steps = RECORD[DUAL_W_STEPS];
	const uint32_t clock_div = RECORD[DUAL_W_STEP + DUAL_S_CLOCK_DIV];

	uint32_t master_alone_sum = 0;
	uint32_t master_split_sum = 0;
	uint32_t slave_split_sum = 0;
	uint32_t hashes_equal = 0;
	uint32_t split_faster = 0;
	uint32_t fold = DUAL_FNV_OFFSET;

	for (uint32_t k = 0; k < steps; k++) {
		const uint32_t base = DUAL_W_STEP + k * DUAL_STEP_WORDS;
		const uint32_t ma = RECORD[base + DUAL_S_MASTER_ALONE];
		const uint32_t ms = RECORD[base + DUAL_S_MASTER_SPLIT];
		const uint32_t ss = RECORD[base + DUAL_S_SLAVE_SPLIT];
		const uint32_t ha = RECORD[base + DUAL_S_HASH_ALONE];
		const uint32_t hs = RECORD[base + DUAL_S_HASH_SPLIT];

		master_alone_sum += ma;
		master_split_sum += ms;
		slave_split_sum += ss;
		if (ha == hs) {
			hashes_equal++;
		}
		if (ms < ma) {
			split_faster++;
		}
		const uint8_t hb[4] = {
			(uint8_t)(ha >> 24),
			(uint8_t)(ha >> 16),
			(uint8_t)(ha >> 8),
			(uint8_t)(ha)
		};
		for (uint32_t i = 0; i < 4; i++) {
			fold ^= hb[i];
			fold *= DUAL_FNV_PRIME;
		}
	}

	const uint32_t ma_mean = master_alone_sum / steps;
	const uint32_t ms_mean = master_split_sum / steps;
	const uint32_t ss_mean = slave_split_sum / steps;
	const uint32_t ma_us = cpu_perf_ticks_us(ma_mean, clock_div, (cpu_perf_clock_t)clock);
	const uint32_t ms_us = cpu_perf_ticks_us(ms_mean, clock_div, (cpu_perf_clock_t)clock);
	const uint32_t ss_us = cpu_perf_ticks_us(ss_mean, clock_div, (cpu_perf_clock_t)clock);
	const uint32_t speedup_x100 = (ms_mean != 0) ? (ma_mean * SPEEDUP_SCALE) / ms_mean : 0;

	const uint32_t first_hash = RECORD[DUAL_W_STEP + DUAL_S_HASH_ALONE];

	dbgio_printf("\x1b[2J\x1b[1;1H" DUAL_TITLE);
	dbgio_printf("\x1b[2;1H%lu grids, %lu points, %lu lit faces",
	    (unsigned long)DUAL_GRIDS,
	    (unsigned long)(DUAL_GRIDS * DUAL_POINTS),
	    (unsigned long)(DUAL_GRIDS * DUAL_FACES));
	dbgio_printf("\x1b[3;1Hsteps: %lu, warmup: %lu",
	    (unsigned long)steps,
	    (unsigned long)DUAL_WARMUP_STEPS);
	dbgio_printf("\x1b[4;1Hlists equal: %lu of %lu",
	    (unsigned long)hashes_equal,
	    (unsigned long)steps);
	dbgio_printf("\x1b[5;1Hmaster alone: %lu us", (unsigned long)ma_us);
	dbgio_printf("\x1b[6;1Hsplit master: %lu us", (unsigned long)ms_us);
	dbgio_printf("\x1b[7;1Hsplit slave:  %lu us", (unsigned long)ss_us);
	dbgio_printf("\x1b[8;1Hsplit faster: %lu of %lu",
	    (unsigned long)split_faster,
	    (unsigned long)steps);
	dbgio_printf("\x1b[9;1Hspeedup: %lu.%02lu",
	    (unsigned long)(speedup_x100 / SPEEDUP_SCALE),
	    (unsigned long)(speedup_x100 % SPEEDUP_SCALE));
	dbgio_printf("\x1b[10;1Hfirst hash: %08lX",
	    (unsigned long)first_hash);
	dbgio_printf("\x1b[11;1Hfold hash:  %08lX",
	    (unsigned long)fold);
#ifdef MIC3D_DUAL_COSTS
	// The split frame's hand-off, a step's mean (dual.h's DUAL_C_*), and the purge render.c does, timed apart.
	uint32_t sums[DUAL_COSTS_WORDS] = { 0 };
	for (uint32_t k = 0; k < steps; k++) {
		for (uint32_t c = 0; c < DUAL_COSTS_WORDS; c++) {
			sums[c] += RECORD[DUAL_W_COSTS + k * DUAL_COSTS_WORDS + c];
		}
	}
	const uint32_t purge_ticks = RECORD[DUAL_W_PURGE];
	// The ticks of one start, in hundredths: a start is a few ticks.
	const uint32_t start_x100 = (sums[DUAL_C_STARTS] != 0) ? (sums[DUAL_C_START] * SPEEDUP_SCALE) / sums[DUAL_C_STARTS] : 0;
	dbgio_printf("\x1b[13;1Hthe split's hand-off, a step:");
	dbgio_printf("\x1b[14;1Hmaster wait:  %lu us",
	    (unsigned long)cpu_perf_ticks_us(sums[DUAL_C_WAIT] / steps, clock_div, (cpu_perf_clock_t)clock));
	dbgio_printf("\x1b[15;1Hmaster own:   %lu us",
	    (unsigned long)cpu_perf_ticks_us((master_split_sum - sums[DUAL_C_WAIT]) / steps, clock_div,
	    (cpu_perf_clock_t)clock));
	dbgio_printf("\x1b[16;1Hjob purges m/s: %lu %lu us",
	    (unsigned long)cpu_perf_ticks_us(sums[DUAL_C_MASTER_PURGE] / steps, clock_div, (cpu_perf_clock_t)clock),
	    (unsigned long)cpu_perf_ticks_us(sums[DUAL_C_SLAVE_PURGE] / steps, clock_div, (cpu_perf_clock_t)clock));
	dbgio_printf("\x1b[17;1Hslave starts: %lu a step",
	    (unsigned long)(sums[DUAL_C_STARTS] / steps));
	dbgio_printf("\x1b[18;1Ha start:      %lu.%02lu ticks",
	    (unsigned long)(start_x100 / SPEEDUP_SCALE),
	    (unsigned long)(start_x100 % SPEEDUP_SCALE));
	dbgio_printf("\x1b[19;1Hmesh purge x%lu: %lu ticks",
	    (unsigned long)DUAL_PURGE_REPS,
	    (unsigned long)purge_ticks);
#endif
	dbgio_printf("\x1b[27;1Hcomplete! page %lu of %lu",
	    (unsigned long)page,
	    (unsigned long)DUAL_PAGES);
}

static void
_page_steps(uint32_t page, uint32_t first_step)
{
	const uint32_t steps = RECORD[DUAL_W_STEPS];
	const uint32_t clock = RECORD[DUAL_W_CLOCK];
	const uint32_t clock_div = RECORD[DUAL_W_STEP + DUAL_S_CLOCK_DIV];
	const uint32_t count = (steps - first_step < 16) ? (steps - first_step) : 16;

	dbgio_printf("\x1b[2J\x1b[1;1H" DUAL_TITLE);
	dbgio_printf("\x1b[3;1H # ord  alone  split  slave  hash");

	for (uint32_t i = 0; i < count; i++) {
		const uint32_t k = first_step + i;
		const uint32_t base = DUAL_W_STEP + k * DUAL_STEP_WORDS;
		const uint32_t order = RECORD[base + DUAL_S_ORDER];
		const uint32_t ma = RECORD[base + DUAL_S_MASTER_ALONE];
		const uint32_t ms = RECORD[base + DUAL_S_MASTER_SPLIT];
		const uint32_t ss = RECORD[base + DUAL_S_SLAVE_SPLIT];
		const uint32_t ha = RECORD[base + DUAL_S_HASH_ALONE];
		const uint32_t hs = RECORD[base + DUAL_S_HASH_SPLIT];
		const uint32_t ma_us = cpu_perf_ticks_us(ma, clock_div, (cpu_perf_clock_t)clock);
		const uint32_t ms_us = cpu_perf_ticks_us(ms, clock_div, (cpu_perf_clock_t)clock);
		const uint32_t ss_us = cpu_perf_ticks_us(ss, clock_div, (cpu_perf_clock_t)clock);

		dbgio_printf("\x1b[%lu;1H%2lu %s %6lu %6lu %6lu  %c",
		    (unsigned long)(4 + i),
		    (unsigned long)k,
		    (order == DUAL_ORDER_MASTER_FIRST) ? "M>S" : "S>M",
		    (unsigned long)ma_us,
		    (unsigned long)ms_us,
		    (unsigned long)ss_us,
		    (ha == hs) ? '=' : '!');
	}

	dbgio_printf("\x1b[27;1Hcomplete! page %lu of %lu",
	    (unsigned long)page,
	    (unsigned long)DUAL_PAGES);
}

void
user_init(void)
{
	// libmic3d draws in the mode set here (#111), 352x224, which is the VDP2's normal B
	// horizontal mode.
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	// The sprite layer: libmic3d's polygons are RGB sprite pixels, so the environment is mixed
	// (RGB_PALETTE): a pixel with its MSB set shows as RGB, which is what the command tables ask for.
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	// libmic3d keeps its transformed points, depths, sort entries and command tables in the pools above.
	mic3d_init(&_workarea);

	// One drawing a list: Janus's automatic interval draws it again every field, and the frame's list would come while
	// it does (#890).
	vdp1_sync_interval_set(-1);

	// The projection: the near and far levels are worked out from the view distance the perspective
	// sets, so the perspective goes first; the sort lists come last of all, because
	// render_sort_depth_set reads both levels.
	render_perspective_set(DUAL_FOV_ANGLE);
	render_near_level_set(DUAL_NEAR_LEVEL);
	render_far_level_set(DUAL_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, DUAL_SORT_LIST_COUNT);

	// The camera: camera_lookat builds the rotation from the three vectors, camera_moveto then sets the
	// translation that takes the position to the origin; together, the textbook look-at matrix.
	const camera_t camera = {
		.position = {
			.x = fix16_int32_from(0),
			.y = fix16_int32_from(DUAL_CAMERA_Y),
			.z = fix16_int32_from(DUAL_CAMERA_Z)
		},
		.target = {
			.x = fix16_int32_from(0),
			.y = fix16_int32_from(0),
			.z = fix16_int32_from(0)
		},
		.up = {
			.x = fix16_int32_from(0),
			.y = fix16_int32_from(-1),
			.z = fix16_int32_from(0)
		}
	};
	camera_lookat(&camera);
	camera_moveto(&camera);

	// The Gouraud tables, at the start of Janus's default Gouraud partition (vdp1/vram.h), as dual.h's
	// DUAL_LIGHT_GST_VRAM.
	light_gst_set(_light_gouraud, DUAL_LIGHT_GST_COUNT, VDP1_VRAM(DUAL_LIGHT_GST_VRAM));

	// The light, straight into the screen, white (exp.c's light, dual.h's direction).
	const fix16_vec3_t dir = { .x = FIX16(0), .y = FIX16(0), .z = FIX16(-1) };
	light_dir_set(0, &dir);
	light_color_set(0, RGB1555(1, 31, 31, 31));
	light_toggle(0, true);
#if (MIC3D_DUAL_SCENE == DUAL_SCENE_LIT) || (MIC3D_DUAL_SCENE == DUAL_SCENE_CUT)
	render_enable(RENDER_FLAGS_LIGHTING);
#elif MIC3D_DUAL_SCENE == DUAL_SCENE_PIECES
	_texture_set();
#else
	// The unlit faces' own table, a colour a corner: a face turned must keep each on its corner (#143)
	gst_set(VDP1_VRAM(DUAL_UNLIT_GST_VRAM));

	volatile uint16_t * const table = (volatile uint16_t *)VDP1_VRAM(DUAL_UNLIT_GST_VRAM);

	table[0] = RGB1555(1, 31, 16, 16).raw;
	table[1] = RGB1555(1, 16, 31, 16).raw;
	table[2] = RGB1555(1, 16, 16, 31).raw;
	table[3] = RGB1555(1, 0, 16, 16).raw;
#endif

	// The grid's points: DUAL_GRID x DUAL_GRID, DUAL_SPACING apart, corners DUAL_DEPTH deep on alternate
	// points (exp.c's grid, dual.h's macros).
	for (uint32_t j = 0; j < DUAL_GRID; j++) {
		for (uint32_t i = 0; i < DUAL_GRID; i++) {
			const uint32_t k = j * DUAL_GRID + i;
			_points[k].x = fix16_int32_from((int32_t)((int32_t)i - (int32_t)(DUAL_GRID / 2)) * DUAL_SPACING);
			_points[k].y = fix16_int32_from((int32_t)((int32_t)j - (int32_t)(DUAL_GRID / 2)) * DUAL_SPACING);
			_points[k].z = fix16_int32_from(((i + j) & 1) * DUAL_DEPTH);
			_normals[k].x = FIX16(0.0f);
			_normals[k].y = FIX16(DUAL_NORMAL_Y);
			_normals[k].z = FIX16(DUAL_NORMAL_Z);
		}
	}

	// The grid's polygons and attributes: one face a quad, double-sided, Gouraud, grey (exp.c's polygons,
	// dual.h's macros).
	for (uint32_t j = 0; j < DUAL_GRID - 1; j++) {
		for (uint32_t i = 0; i < DUAL_GRID - 1; i++) {
			const uint32_t f = j * (DUAL_GRID - 1) + i;
			_polygons[f].flags.sort_type = SORT_TYPE_CENTER;
			_polygons[f].flags.plane_type = PLANE_TYPE_DOUBLE;
			_polygons[f].flags.use_texture = false;
			_polygons[f].indices.p[0] = j * DUAL_GRID + i;
			_polygons[f].indices.p[1] = j * DUAL_GRID + i + 1;
			_polygons[f].indices.p[2] = (j + 1) * DUAL_GRID + i + 1;
			_polygons[f].indices.p[3] = (j + 1) * DUAL_GRID + i;
			_attributes[f].control.raw = DUAL_FACE_CTRL;
			_attributes[f].draw_mode.raw = DUAL_FACE_PMOD;
			_attributes[f].palette_data.base_color = RGB1555(1, DUAL_FACE_GREY, DUAL_FACE_GREY, DUAL_FACE_GREY);
			_attributes[f].texture_slot = 0;
			_attributes[f].shading_slot = 0;
#if MIC3D_DUAL_SCENE == DUAL_SCENE_PIECES
			_polygons[f].flags.use_texture = true;
			_attributes[f].control.raw = DUAL_TEXTURED_CTRL;
			_attributes[f].draw_mode.raw = DUAL_TEXTURED_PMOD;
#endif
		}
	}

	// The meshes: every one points at the same grid's tables (dual.h's DUAL_GRIDS meshes).
	for (uint32_t g = 0; g < DUAL_GRIDS; g++) {
		_meshes[g].points = _points;
		_meshes[g].points_count = DUAL_POINTS;
		_meshes[g].normals = _normals;
		_meshes[g].polygons = _polygons;
		_meshes[g].attributes = _attributes;
		_meshes[g].polygons_count = DUAL_FACES;
	}

	cpu_perf_init();

#ifdef MIC3D_DUAL_COSTS
	// Started here, with its counters on, before render_cpus_set would start it with them off (slave.c).
	cpu_jobs_init();
	cpu_jobs_perf_set(true);
#endif

	// The warm-up steps: the first frames pay the caches' first misses, so they aren't recorded (dual.h).
	for (uint32_t w = 0; w < DUAL_WARMUP_STEPS; w++) {
		uint32_t ticks;
		_frame_draw(w, RENDER_CPUS_MASTER, &ticks, &ticks, &ticks);
		_frame_draw(w, RENDER_CPUS_SPLIT, &ticks, &ticks, &ticks);
	}

	// The steps: each drawn twice, the order counterbalanced by parity (dual.h).
	for (uint32_t k = 0; k < DUAL_STEPS; k++) {
		const uint32_t step = k + DUAL_WARMUP_STEPS;
		const uint32_t order = (k & 1) ? DUAL_ORDER_SPLIT_FIRST : DUAL_ORDER_MASTER_FIRST;
		const uint32_t base = DUAL_W_STEP + k * DUAL_STEP_WORDS;

		uint32_t ma_ticks, ms_ticks, ss_ticks, ha_hash, hs_hash;
		// The master-alone frame's slave ticks, 0, kept apart from the split frame's.
		uint32_t alone_slave_ticks;
		if (order == DUAL_ORDER_MASTER_FIRST) {
			_frame_draw(step, RENDER_CPUS_MASTER, &ma_ticks, &alone_slave_ticks, &ha_hash);
			_frame_draw(step, RENDER_CPUS_SPLIT, &ms_ticks, &ss_ticks, &hs_hash);
		} else {
			_frame_draw(step, RENDER_CPUS_SPLIT, &ms_ticks, &ss_ticks, &hs_hash);
			_frame_draw(step, RENDER_CPUS_MASTER, &ma_ticks, &alone_slave_ticks, &ha_hash);
		}

		RECORD[base + DUAL_S_ORDER] = order;
		RECORD[base + DUAL_S_MASTER_ALONE] = ma_ticks;
		RECORD[base + DUAL_S_MASTER_SPLIT] = ms_ticks;
		RECORD[base + DUAL_S_SLAVE_SPLIT] = ss_ticks;
		RECORD[base + DUAL_S_CLOCK_DIV] = _master_time.clock_div;
		RECORD[base + DUAL_S_HASH_ALONE] = ha_hash;
		RECORD[base + DUAL_S_HASH_SPLIT] = hs_hash;
#ifdef MIC3D_DUAL_COSTS
		for (uint32_t c = 0; c < DUAL_COSTS_WORDS; c++) {
			RECORD[DUAL_W_COSTS + k * DUAL_COSTS_WORDS + c] = _frame_costs[c];
		}
#endif
	}

#ifdef MIC3D_DUAL_COSTS
	RECORD[DUAL_W_PURGE] = _purge_time();
#endif

#if MIC3D_DUAL_SCENE != DUAL_SCENE_LIT
	_counting = true;
	for (uint32_t k = 0; k < DUAL_STEPS; k++) {
		uint32_t unused;

		_frame_draw(k + DUAL_WARMUP_STEPS, RENDER_CPUS_SPLIT, &unused, &unused, &unused);
	}
	RECORD[DUAL_W_DEFERRED] = _deferred;
	RECORD[DUAL_W_JOINED] = _joined;
#endif

	RECORD[DUAL_W_CLOCK] = cpu_perf_clock_get();
	RECORD[DUAL_W_STEPS] = DUAL_STEPS;
	RECORD[DUAL_W_DONE] = DUAL_DONE;

	render_cpus_set(RENDER_CPUS_MASTER);

	// The screen comes after every step and the record: dbgio's flush is a CPU-DMAC transfer, which would share
	// the bus with a step, and its text is in bank B1, away from the record in B0 (frt_perf's main).
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	while (true) {
		vdp2_sprite_priority_set(0, SPRITE_HIDDEN);

		_page_summary(1);
		_page_show();

		_page_steps(2, 0);
		_page_show();

		_page_steps(3, DUAL_STEPS / 2);
		_page_show();

		vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
		dbgio_printf("[2J[27;1Hthe scene: complete! page %lu of %lu", (unsigned long)DUAL_PAGES,
		    (unsigned long)DUAL_PAGES);
		_page_show();
	}
}
