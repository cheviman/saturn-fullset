/**
 *    Name:         main.c
 *    Description:  The test program of Janus's V-blank handlers (vdp_sync.c). TEST_KIND chooses what a disc does: the
 *                  V-blank-in callback asks for vdp2_sync() at every field (#617), or the program does (the known
 *                  answer, and the commit whose time #667 measures), or the program syncs lists started late in a
 *                  field, which end in a later one, in an interval mode (#553). sdk/tests/vdp_sync.py reads the
 *                  native emulator's events and what the disc writes to its debug port.
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

//!wip, 13-12-2026
/* What a disc does (CMakeLists.txt builds one of each) */
#define TEST_KIND_CALLBACK  (1) /* #617: the V-blank-in callback asks for vdp2_sync() at every field */
#define TEST_KIND_PROGRAM   (2) /* the program asks for it at every field: #617's known answer, #667's measure */
#define TEST_KIND_LATE      (3) /* #553: lists started late in a field */

#ifndef TEST_KIND
#define TEST_KIND TEST_KIND_PROGRAM
#endif
/* The late discs' interval mode, vdp1_sync_interval_set()'s */
#ifndef TEST_INTERVAL
#define TEST_INTERVAL (1)
#endif

/* The register every request writes, a new value each field so that each commit's block is its own: SCXIN0, NBG0's
 * horizontal screen scroll's integer part (VDP2 User's Manual ST-058-R2, the register map), which shows nothing with
 * NBG0 off */
#define ASK_REGISTER (SCXIN0)
/* A mark in the native emulator's events: a read of the SCU's VER (sgl_handover's TEST_MARK) */
#define TEST_MARK()  ((void)MEMORY_READ(32, SCU(VER)))

/* The VBLANK-INs the mode is given to settle before the first list */
#define SETTLE_FIELDS (4)
/* The lists the late discs sync */
#define PASSES        (12)
/* A list that has not finished in this many fields is stuck: the slowest here takes 4 */
#define STUCK_FIELDS  (16)
/* The line each late list starts at: 40 lines before VBLANK-IN, which comes at the display's last line, 240 here
 * (vdp2/tvmd.h's diagram, #37), so that the list runs past it */
#define START_LINE    (200)
/* The lines the render callback takes: more than the line after VBLANK-IN where the native changes the frame
 * buffers (emu/src/vdp1, #387), fewer than the V blank's 23 at 240 lines (NTSC's 263 a field less the display's), so
 * that a change written after it lands past the native's change and still inside the V blank (#553) */
#define CALLBACK_LINES (8)
/* The polygons of a late list: each a 320 by 240 one in one colour. The fixed mode writes the change at the second
 * VBLANK-IN after the start in mode 1 (the frame count reaches 1) and at the third in mode 2; the variable mode
 * with no cap at the first after the list ends. A list that ends in the field before that VBLANK-IN has its render
 * callback called there, in the same handler as the change: what #553 orders. On the native one polygon takes about
 * 56 lines (#428's VDP1 times; 10 of them from line 200 ended at line 233 two fields later, 13-12-2026), so 3 end
 * near line 105 of the next field in 1 and -1, and 8 near line 121 of the second field after in 2; vdp_sync.py
 * checks the field each list ends in.
 * //? The console's VDP1 times aren't measured (#428): on the console the lists end elsewhere. */
#ifndef LATE_POLYGONS
#if TEST_INTERVAL == 2
#define LATE_POLYGONS (8)
#else
#define LATE_POLYGONS (3)
#endif
#endif
/* The screen's visible area */
#define SCREEN_WIDTH  (320)
#define SCREEN_HEIGHT (240)
/* A polygon's colour, RGB1555's white */
#define POLYGON_COLOR RGB1555(1, 31, 31, 31)
/* The byte port the native emulator's --mednafen-debug writes to a file, the one Janus's mednafen-debug dbgio device
 * writes */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)
/* TVSTAT's HBLANK, bit 2: 1 in the H blank (VDP2 User's Manual ST-058-R2, TVSTAT, p.21) */
#define TVSTAT_HBLANK (0x0004)

/* The preamble's commands: system clip, user clip, local coords, which vdp1_env_preamble_populate() writes
 * (vdp1_env.c), then the polygons and an end */
#define PREAMBLE_COUNT (3)
#define LIST_COUNT     (PREAMBLE_COUNT + LATE_POLYGONS + 1)

static volatile uint16_t _asked;

static volatile uint32_t _callbacks;

#if TEST_KIND == TEST_KIND_LATE
/* The sprite draw end interrupts: the native raises it when a list's drawing ends, never for one cut by a frame
 * buffer change or stopped (#387, perf_meter.py) */
static volatile uint32_t _ends;
/* The V-blank-ins since the start */
static volatile uint32_t _fields;
/* Each list's start, in V-blank-ins, and its end: the V-blank-ins after its start and the line */
static uint32_t _start_field;
static uint32_t _end_fields[PASSES];
static uint16_t _end_lines[PASSES];
#endif

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

/* A new value in the register, and the sync asked for */
static void
_ask(void)
{
	_asked++;

	vdp2_regs_word_set(ASK_REGISTER, _asked);

	vdp2_sync();
}

#if TEST_KIND == TEST_KIND_CALLBACK
static void
_vblank_in_handler(void *work)
{
	(void)work;

	TEST_MARK();

	_ask();
}
#endif

#if TEST_KIND == TEST_KIND_LATE
static vdp1_cmdt_list_t *_cmdt_list = NULL;

/* Waits for count H blanks to begin */
static void
_lines_wait(uint32_t count)
{
	for (uint32_t line = 0; line < count; line++) {
		while ((vdp2_tvmd_tvstat_get() & TVSTAT_HBLANK) != 0) {
		}

		while ((vdp2_tvmd_tvstat_get() & TVSTAT_HBLANK) == 0) {
		}
	}
}

static void
_sync_render_handler(void *work)
{
	(void)work;

	_callbacks++;

	_lines_wait(CALLBACK_LINES);
}

static void
_vblank_in_count(void *work)
{
	(void)work;

	_fields++;
}

static void
_sprite_end_handler(void)
{
	if (_ends < PASSES) {
		vdp2_tvmd_extern_latch();

		_end_fields[_ends] = _fields - _start_field;
		_end_lines[_ends] = vdp2_tvmd_vcount_get();
	}

	_ends++;
}

static void
_cmdt_list_init(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, 0),
		INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		INT16_VEC2_INITIALIZER(0, SCREEN_HEIGHT - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };

	_cmdt_list = vdp1_cmdt_list_alloc(LIST_COUNT);

	vdp1_env_preamble_populate(_cmdt_list->cmdts, &env_coords);

	for (uint32_t k = PREAMBLE_COUNT; k < (PREAMBLE_COUNT + LATE_POLYGONS); k++) {
		vdp1_cmdt_t * const cmdt = &_cmdt_list->cmdts[k];

		vdp1_cmdt_polygon_set(cmdt);
		vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
		vdp1_cmdt_color_set(cmdt, POLYGON_COLOR);
		vdp1_cmdt_vtx_set(cmdt, points);
	}

	vdp1_cmdt_end_set(&_cmdt_list->cmdts[LIST_COUNT - 1]);

	_cmdt_list->count = LIST_COUNT;
}

/* Starts the list at START_LINE and waits for its sync to end. Returns false if it stays unfinished */
static bool
_list_sync(void)
{
	vdp2_tvmd_vcount_wait(START_LINE);

	TEST_MARK();

	_start_field = _fields;

	vdp1_sync_cmdt_list_put(_cmdt_list, 0);
	vdp1_sync_render();
	vdp1_sync();

	/* Polled, not a field at a time: the next list starts in the field where the sync ends, at its VBLANK-OUT, as a
	 * game's loop would, so that it is drawing when a change asked for late comes (#553) */
	while (vdp1_sync_busy() && ((_fields - _start_field) < STUCK_FIELDS)) {
	}

	return !vdp1_sync_busy();
}
#endif

int
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	char line[96];

#if TEST_KIND == TEST_KIND_CALLBACK
	vdp_sync_vblank_in_set(_vblank_in_handler, NULL);

	_print("asking from the V-blank-in callback\n");
	_print("done\n");

	//? With LTO an empty loop here let GCC drop vdp_sync_vblank_in_set's store: the callback isn't volatile, and
	//? nothing the loop does reads it (13-12-2026, the disc had no callback). The barrier keeps it until Janus keeps
	//? its interrupts' callbacks itself, a gap proposed as an issue in round sdk01-r3.
	while (true) {
		__asm__ volatile ("" : : : "memory");
	}
#elif TEST_KIND == TEST_KIND_PROGRAM
	_print("asking from the program\n");
	_print("done\n");

	while (true) {
		TEST_MARK();

		_ask();
		vdp2_sync_wait();
	}
#else
	_cmdt_list_init();

	vdp1_sync_render_set(_sync_render_handler, NULL);
	vdp_sync_vblank_in_set(_vblank_in_count, NULL);

	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _sprite_end_handler);
	scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);
	cpu_intc_mask_set(sr_mask);

	vdp1_sync_interval_set(TEST_INTERVAL);
	vdp2_tvmd_vblank_in_next_wait(SETTLE_FIELDS);

	_callbacks = 0;
	_ends = 0;

	uint32_t passes = 0;

	while ((passes < PASSES) && _list_sync()) {
		passes++;
	}

	snprintf(line, sizeof(line), "interval %d passes %lu callbacks %lu ends %lu\n", (int)TEST_INTERVAL,
	    (unsigned long)passes, (unsigned long)_callbacks, (unsigned long)_ends);
	_print(line);

	for (uint32_t k = 0; (k < _ends) && (k < PASSES); k++) {
		snprintf(line, sizeof(line), "end %lu fields %lu line %u\n", (unsigned long)k,
		    (unsigned long)_end_fields[k], (unsigned)_end_lines[k]);
		_print(line);
	}
	_print("done\n");

	while (true) {
	}
#endif

	(void)line;

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));

	vdp1_env_default_set();

	vdp2_tvmd_display_set();
}
