/**
 *    Name:         main.c
 *    Description:  The benchmark's disc (#698): runs its five scenes BENCH_PASSES times, times every frame on both SH-2s
 *                  and the VDP1, leaves the rows in VDP2 VRAM for sdk/tests/bench.py, and shows the table on the screen, a
 *                  page after another, for a console's photo. bench.h has the scenes, their values and the record.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A frame here is the 3D tech demo's (#891): the meshes worked out while the VDP1 draws the last list, then the wait
 *    for its change of frame buffers, then render_end, whose DMA finds the VDP1 at rest. The master's draw time is the
 *    meshes and render_end without the wait between them.
 *
 *    bench.py builds other discs of this one by its words below, each a constant the program reads as it runs: the code
 *    and its place are the same, only the word changes.
 */

#include <stdio.h>
#include <stdlib.h>

#include <cpu/perf.h>
#include <janus.h>
#include <mic3d.h>
#include <perf_meter.h>

#include "bench.h"
#include "scene.h"

// The scenes to run, a bit each.
#ifndef BENCH_RUN
#define BENCH_RUN	BENCH_SCENES_ALL
#endif
// The control of bench.py (--control): turns of an empty loop the master does in every frame's draw and file's load, a
// build made slower on purpose.
#ifndef BENCH_SLOW
#define BENCH_SLOW	0
#endif

// The line it prints when it is done, where bench.py has the emulator stop.
#define DONE_LINE	"bench: done"

// bench_still's program instead of the benchmark (CMakeLists.txt).
#ifndef BENCH_STILL
#define BENCH_STILL	0
#endif

static const volatile uint32_t _run = BENCH_RUN;
static const volatile uint32_t _slow = BENCH_SLOW;

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, BENCH_RECORD_OFFSET))
// The program in memory, from its load address (janus.x's ram) to the end of its constants.
#define PROGRAM_START	0x06004000UL
extern const uint8_t __janus_initfini_start[];

_Static_assert(PERF_METER_EXACT == BENCH_VDP1_MARK_EXACT, "bench.h's mark is libmeter's");

// The screen: 44 columns in the 352-dot mode.
#define ROW_AT		"\x1b[%lu;1H"
#define CLEAR		"\x1b[2J"
#define PAGES		4
#define PAGE_FIELDS	480
#define PAGE_ROWS	3
#define TITLE_ROW	2
#define US_PER_MS	1000
#define TENTHS		10
#define HUNDREDTHS	100

static const char * const _scene_names[BENCH_SCENES] = {
	"cpu", "fill", "mixed", "texture", "load"
};

static volatile uint32_t _fields;

static void
_field_count(void *work __unused)
{
	_fields++;
	RECORD[BENCH_W_FIELD] = _fields;
}

uint32_t
bench_hash(const void *data, uint32_t bytes)
{
	const uint32_t *word = data;
	uint32_t hash = BENCH_HASH_START;

	for (uint32_t i = 0; i < (bytes / sizeof(uint32_t)); i++) {
		hash = ((hash << BENCH_HASH_TURN) | (hash >> (32 - BENCH_HASH_TURN))) ^ word[i];
		hash *= BENCH_HASH_PRIME;
	}

	return hash;
}

static volatile uint32_t *
_sum(uint32_t pass, uint32_t scene)
{
	return &RECORD[BENCH_W_SUMS + (((pass * BENCH_SCENES) + scene) * BENCH_SUM_WORDS)];
}

static volatile uint32_t *
_row(uint32_t pass, uint32_t scene, uint32_t row)
{
	return &RECORD[BENCH_W_ROWS + ((((((pass * BENCH_SCENES) + scene) * BENCH_FRAMES)) + row) * BENCH_ROW_WORDS)];
}

static void
_text_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	// The text's DMA is that V blank's: nothing of it is left when the next field starts
	vdp2_tvmd_vblank_in_next_wait(1);
}

void
bench_slow(void)
{
	for (uint32_t i = _slow; i != 0; i--) {
		__asm__ volatile ("nop");
	}
}

static uint32_t
_memory_used(perf_meter_zone_t zone)
{
	perf_meter_memory_t memory;

	perf_meter_memory_get(zone, &memory);

	return memory.known ? memory.used : 0;
}

static void
_sum_memory(volatile uint32_t *sum)
{
	sum[BENCH_SUM_HEAP] = _memory_used(PERF_METER_ZONE_HWRAM);
	sum[BENCH_SUM_LWRAM] = _memory_used(PERF_METER_ZONE_LWRAM);
}

// ---------- A drawn scene ----------

static void
_scene_run(uint32_t pass, uint32_t number)
{
	const bench_scene_t * const scene = &bench_scenes[number];
	volatile uint32_t * const sum = _sum(pass, number);
	uint32_t vram = 0;

	vdp1_sync_wait();
	scene->start();
	vdp2_tvmd_vblank_in_next_wait(1);
	perf_meter_update();
	sum[BENCH_SUM_FIRST_FIELD] = _fields;

	for (uint32_t i = 0; i < (BENCH_LEAD + BENCH_FRAMES + BENCH_TAIL); i++) {
		// The frame of the path: the lead repeats the first and the tail the last
		const int32_t frame = (int32_t)i - BENCH_LEAD;
		const uint32_t at = (frame < 0) ? 0 : ((frame < BENCH_FRAMES) ? (uint32_t)frame : (BENCH_FRAMES - 1));
		bench_drawn_t drawn = { 0, 0 };
		cpu_perf_t master;

		scene->place(at);

		cpu_perf_clear(&master);
		cpu_perf_start(&master);
		scene->draw(&drawn);
		bench_slow();
		cpu_perf_stop(&master);

		vdp1_sync_wait();
		perf_meter_update();

		// The meter's frame that ended here: the drawing of the list before, and the time from its sending on
		if ((frame > 0) && (frame <= BENCH_FRAMES)) {
			volatile uint32_t * const last = _row(pass, number, frame - 1);
			perf_meter_frame_t meter;

			perf_meter_frame_get(&meter);
			last[BENCH_ROW_WORK] = meter.work.ticks;
			last[BENCH_ROW_VDP1] = ((uint32_t)meter.vdp1.mark << BENCH_VDP1_MARK_SHIFT) |
			    (meter.vdp1.ticks & BENCH_VDP1_TICKS_MASK);
			last[BENCH_ROW_FIELDS] = meter.fields;
		}

		cpu_perf_start(&master);
		render_end();
		cpu_perf_stop(&master);

		vdp1_sync_render();
		vdp1_sync();

		const uint32_t commands = render_cmdt_count_get();
		const uint32_t bytes = (commands * sizeof(vdp1_cmdt_t)) + scene->vram();

		vram = (bytes > vram) ? bytes : vram;

		if ((frame >= 0) && (frame < BENCH_FRAMES)) {
			volatile uint32_t * const row = _row(pass, number, frame);

			row[BENCH_ROW_MASTER] = cpu_perf_ticks_get(&master);
			row[BENCH_ROW_SLAVE] = cpu_perf_ticks_get(render_slave_perf_get());
			row[BENCH_ROW_COMMANDS] = commands;
			row[BENCH_ROW_FACES] = drawn.faces;
			row[BENCH_ROW_UPLOADED] = drawn.uploaded;
		}
	}

	vdp1_sync_wait();
	sum[BENCH_SUM_LAST_FIELD] = _fields;
	sum[BENCH_SUM_VRAM] = vram;
	_sum_memory(sum);
}

static void
_load_run(uint32_t pass)
{
	volatile uint32_t * const sum = _sum(pass, BENCH_SCENE_LOAD);

	sum[BENCH_SUM_FIRST_FIELD] = _fields;
	for (uint32_t file = 0; file < BENCH_LOAD_FILES; file++) {
		volatile uint32_t * const row = _row(pass, BENCH_SCENE_LOAD, file);
		const uint32_t start = _fields;

		bench_load_file(file, row);
		row[BENCH_LOAD_FIELDS] = _fields - start;
		if ((row[BENCH_LOAD_STATUS] != 0) ||
		    (row[BENCH_LOAD_HASH] != _row(0, BENCH_SCENE_LOAD, file)[BENCH_LOAD_HASH])) {
			RECORD[BENCH_W_ERRORS]++;
		}
	}
	sum[BENCH_SUM_LAST_FIELD] = _fields;
	_sum_memory(sum);
}

// ---------- The pages ----------

static int
_word_compare(const void *a, const void *b)
{
	const uint32_t left = *(const uint32_t *)a;
	const uint32_t right = *(const uint32_t *)b;

	return (left > right) - (left < right);
}

// A pass's sum of a word of a scene's rows, and over the passes the least, the median and the most.
static uint64_t
_pass_sum(uint32_t pass, uint32_t scene, uint32_t word, uint32_t rows)
{
	const uint32_t mask = ((scene != BENCH_SCENE_LOAD) && (word == BENCH_ROW_VDP1)) ? BENCH_VDP1_TICKS_MASK : UINT32_MAX;
	uint64_t sum = 0;

	for (uint32_t r = 0; r < rows; r++) {
		sum += _row(pass, scene, r)[word] & mask;
	}

	return sum;
}

static void
_passes_sort(uint32_t scene, uint32_t word, uint32_t rows, uint32_t sorted[BENCH_PASSES])
{
	for (uint32_t pass = 0; pass < BENCH_PASSES; pass++) {
		sorted[pass] = (uint32_t)_pass_sum(pass, scene, word, rows);
	}
	qsort(sorted, BENCH_PASSES, sizeof(sorted[0]), _word_compare);
}

// A scene's ticks as microseconds a frame.
static uint32_t
_frame_us(uint32_t ticks)
{
	return cpu_perf_ticks_us(ticks, RECORD[BENCH_W_CLOCK_DIV], cpu_perf_clock_get()) / BENCH_FRAMES;
}

static void
_ms_print(uint32_t us)
{
	dbgio_printf(" %3lu.%02lu", (unsigned long)(us / US_PER_MS), (unsigned long)((us % US_PER_MS) / TENTHS));
}

static void
_page_title(uint32_t page, const char *what)
{
	dbgio_printf(CLEAR ROW_AT " BENCH %d #698  PROGRAM %08lX  %lu/%d", (unsigned long)TITLE_ROW, BENCH_VERSION,
	    (unsigned long)RECORD[BENCH_W_PROGRAM_HASH], (unsigned long)(page + 1), PAGES);
	dbgio_printf(ROW_AT " %s", (unsigned long)(TITLE_ROW + 1), what);
}

static bool
_scene_on(uint32_t scene)
{
	return (_run & (1UL << scene)) != 0;
}

// The times: the passes' median in milliseconds, or their most less their least, in microseconds: it is that small.
static void
_page_times(uint32_t page, bool spread)
{
	static const uint8_t words[] = { BENCH_ROW_MASTER, BENCH_ROW_WORK, BENCH_ROW_SLAVE, BENCH_ROW_VDP1 };
	uint32_t row = TITLE_ROW + PAGE_ROWS;

	_page_title(page, spread ? "us a frame, the passes' most less least" : "ms a frame, the passes' median");
	dbgio_printf(ROW_AT "           DRAW   WORK  SLAVE   VDP1 FIELDS", (unsigned long)row);
	for (uint32_t scene = 0; scene < BENCH_SCENE_LOAD; scene++) {
		if (!_scene_on(scene)) {
			continue;
		}
		row += 2;
		dbgio_printf(ROW_AT " %-7s", (unsigned long)row, _scene_names[scene]);

		uint32_t sorted[BENCH_PASSES];

		for (uint32_t w = 0; w < sizeof(words); w++) {
			_passes_sort(scene, words[w], BENCH_FRAMES, sorted);
			if (spread) {
				dbgio_printf(" %6lu", (unsigned long)_frame_us(sorted[BENCH_PASSES - 1] - sorted[0]));
			} else {
				_ms_print(_frame_us(sorted[BENCH_PASSES / 2]));
			}
		}
		_passes_sort(scene, BENCH_ROW_FIELDS, BENCH_FRAMES, sorted);

		const uint32_t fields = ((spread ? (sorted[BENCH_PASSES - 1] - sorted[0]) : sorted[BENCH_PASSES / 2]) *
		    HUNDREDTHS) / BENCH_FRAMES;

		dbgio_printf(" %3lu.%02lu", (unsigned long)(fields / HUNDREDTHS), (unsigned long)(fields % HUNDREDTHS));
	}
}

static void
_page_work(uint32_t page)
{
	uint32_t row = TITLE_ROW + PAGE_ROWS;

	_page_title(page, "a frame of the first pass, and memory");
	dbgio_printf(ROW_AT "          FACES DRAWN UP KB VRAM KB HEAP KB", (unsigned long)row);
	for (uint32_t scene = 0; scene < BENCH_SCENE_LOAD; scene++) {
		if (!_scene_on(scene)) {
			continue;
		}
		row += 2;
		dbgio_printf(ROW_AT " %-7s   %5lu %5lu %5lu %7lu %7lu", (unsigned long)row, _scene_names[scene],
		    (unsigned long)(_pass_sum(0, scene, BENCH_ROW_FACES, BENCH_FRAMES) / BENCH_FRAMES),
		    (unsigned long)(_pass_sum(0, scene, BENCH_ROW_COMMANDS, BENCH_FRAMES) / BENCH_FRAMES),
		    (unsigned long)(_pass_sum(0, scene, BENCH_ROW_UPLOADED, BENCH_FRAMES) / BENCH_FRAMES / 1024),
		    (unsigned long)(_sum(0, scene)[BENCH_SUM_VRAM] / 1024),
		    (unsigned long)(_sum(0, scene)[BENCH_SUM_HEAP] / 1024));
	}
}

static void
_page_load(uint32_t page)
{
	uint32_t row = TITLE_ROW + PAGE_ROWS;

	_page_title(page, "load: ms a file, every pass");
	dbgio_printf(ROW_AT " FILE         BYTES     1ST     2ND     3RD", (unsigned long)row);
	if (!_scene_on(BENCH_SCENE_LOAD)) {
		return;
	}
	for (uint32_t file = 0; file < BENCH_LOAD_FILES; file++) {
		row++;
		dbgio_printf(ROW_AT " %-10s %7lu", (unsigned long)row, bench_load_name(file),
		    (unsigned long)_row(0, BENCH_SCENE_LOAD, file)[BENCH_LOAD_BYTES]);
		for (uint32_t pass = 0; pass < BENCH_PASSES; pass++) {
			const uint32_t us = cpu_perf_ticks_us(_row(pass, BENCH_SCENE_LOAD, file)[BENCH_LOAD_TICKS],
			    RECORD[BENCH_W_CLOCK_DIV], cpu_perf_clock_get());

			dbgio_printf(" %5lu.%lu", (unsigned long)(us / US_PER_MS), (unsigned long)((us % US_PER_MS) / HUNDREDTHS));
		}
	}
	dbgio_printf(ROW_AT " files that failed or changed: %lu", (unsigned long)(row + 2),
	    (unsigned long)RECORD[BENCH_W_ERRORS]);
}

// ---------- bench_still ----------

// An empty list sent and drawn: the text alone on the screen.
static void
_vdp1_clear(void)
{
	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}

static void
_still_load(void)
{
	uint32_t row = TITLE_ROW + 2;

	_vdp1_clear();
	if (bench_load_init() != 0) {
		dbgio_printf(ROW_AT " the disc can't be read", (unsigned long)row);
		return;
	}
	for (uint32_t file = 0; file < BENCH_LOAD_FILES; file++) {
		volatile uint32_t * const record = _row(0, BENCH_SCENE_LOAD, file);

		bench_load_file(file, record);
		dbgio_printf(ROW_AT " %-10s %7lu bytes  %s", (unsigned long)(row + file), bench_load_name(file),
		    (unsigned long)record[BENCH_LOAD_BYTES], (record[BENCH_LOAD_STATUS] == 0) ? "loaded" : "FAILED");
	}
}

static void
_stills_show(void)
{
	for (uint32_t number = 0; number < BENCH_SCENES; number++) {
		dbgio_printf(CLEAR ROW_AT " BENCH %d  %s", (unsigned long)TITLE_ROW, BENCH_VERSION, _scene_names[number]);
		if (number == BENCH_SCENE_LOAD) {
			_still_load();
		} else {
			const bench_scene_t * const scene = &bench_scenes[number];
			bench_drawn_t drawn = { 0, 0 };

			vdp1_sync_wait();
			scene->start();
			scene->place(BENCH_STILL_FRAME);
			scene->draw(&drawn);
			vdp1_sync_wait();
			render_end();
			vdp1_sync_render();
			vdp1_sync();
			vdp1_sync_wait();
		}
		_text_show();
		vdp2_tvmd_vblank_in_next_wait(BENCH_STILL_FIELDS);
	}
	while (true) {
	}
}

// ---------- Entry ----------

void
user_init(void)
{
	bench_scenes_mode_set();
}

void
main(void)
{
	for (uint32_t i = 0; i < (BENCH_W_ROWS + (BENCH_PASSES * BENCH_SCENES * BENCH_FRAMES * BENCH_ROW_WORDS)); i++) {
		RECORD[i] = 0;
	}

	bench_text_init();
	dbgio_printf(CLEAR ROW_AT " BENCH %d: starting", (unsigned long)TITLE_ROW, BENCH_VERSION);
	_text_show();
	vdp_sync_vblank_in_set(_field_count, NULL);
	bench_scenes_init();
	if (BENCH_STILL) {
		_stills_show();
	}

	const uint32_t program_size = (uint32_t)__janus_initfini_start - PROGRAM_START;

	RECORD[BENCH_W_PROGRAM_SIZE] = program_size;
	RECORD[BENCH_W_PROGRAM_HASH] = bench_hash((const void *)PROGRAM_START, program_size);

	const perf_meter_config_t meter = { .output = PERF_METER_OUTPUT_PROGRAM };

	perf_meter_init(&meter);

	cpu_perf_t clock;

	cpu_perf_clear(&clock);
	cpu_perf_start(&clock);
	RECORD[BENCH_W_VERSION] = BENCH_VERSION;
	RECORD[BENCH_W_CLOCK] = cpu_perf_clock_get();
	RECORD[BENCH_W_CLOCK_DIV] = clock.clock_div;
	RECORD[BENCH_W_RATE] = vdp2_tvmd_refresh_rate_get();
	RECORD[BENCH_W_SCENES] = _run;

	if (_scene_on(BENCH_SCENE_LOAD)) {
		RECORD[BENCH_W_ERRORS] = bench_load_init();
	}

	for (uint32_t pass = 0; pass < BENCH_PASSES; pass++) {
		for (uint32_t scene = 0; scene < BENCH_SCENES; scene++) {
			if (!_scene_on(scene)) {
				continue;
			}
			// Without the pass: a scene's pictures are the same ones every pass, which bench.py checks
			dbgio_printf(CLEAR ROW_AT " BENCH %d  %s", (unsigned long)TITLE_ROW, BENCH_VERSION, _scene_names[scene]);
			_text_show();
			if (scene == BENCH_SCENE_LOAD) {
				_load_run(pass);
			} else {
				_scene_run(pass, scene);
			}
		}
	}

	_vdp1_clear();

	RECORD[BENCH_W_MAGIC] = BENCH_MAGIC;
	RECORD[BENCH_W_DONE] = BENCH_DONE;
	printf(DONE_LINE "\n");

	for (uint32_t page = 0; ; page = (page + 1) % PAGES) {
		switch (page) {
		case 0:
			_page_times(page, false);
			break;
		case 1:
			_page_times(page, true);
			break;
		case 2:
			_page_work(page);
			break;
		default:
			_page_load(page);
			break;
		}
		_text_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}
