/**
 *    Name:         main.c
 *    Description:  The automatic interval's test's program (#1182): a list that takes the VDP1 and a CPU work that takes
 *                  the SH-2 about 80 % of a field each, and a VDP2 setting that goes with each list (the back screen's
 *                  colour). With AUTO_SHOW the list is draw_list's, shown with draw_list_show() and committed with
 *                  vdp2_sync(), both with interrupts masked. With AUTO_HAND, the control, the program writes its lists
 *                  itself in two places and writes table 0's CMDLINK in the V blank that applies the vdp2_sync() made
 *                  for it. With AUTO_FADE the program is AUTO_SHOW's, but the back screen is a fade by mix's (#1186): a
 *                  step a list, white to black, over the back screen and the sprites, which are white but for a red
 *                  square. AUTO_FADE_TWO, its control, has the fade use two of its three places.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <janus.h>
#include <draw_list.h>
#include <fade.h>

#include "scene.h"

#define SPRITE_PRIORITY		6

#define RESULT_MAGIC		0
#define RESULT_LISTS		1
#define RESULT_FIELDS		2
// FRT ticks from the change to the VDP1's draw end, of one list.
#define RESULT_DRAW		3
// FRT ticks of draw_list_show() with no change to wait for.
#define RESULT_SHOW		4

#define LIST_TABLES		(DRAW_LIST_PREAMBLE_COUNT + (SCENE_STRIPS * SCENE_OVER) + DRAW_LIST_END_COUNT)

#if defined(AUTO_FADE) || defined(AUTO_FADE_TWO)
#define FADE
#define WHITE		0xFFFF
#define RED		0x801F

static fade_mix_t _mix = {
	// The last entry of colour RAM's 1,024 in the mode main() finds.
	.line_cram = 1023,
	.line_vram = VDP2_VRAM_ADDR(3, 0x1FFFE),
	.back_vram = { VDP2_VRAM_ADDR(3, 0x1FFF8), VDP2_VRAM_ADDR(3, 0x1FFFA), VDP2_VRAM_ADDR(3, 0x1FFFC) },
	.back_color = RGB1555_INITIALIZER(1, 31, 31, 31),
	.back_offset = VDP2_SCRN_COFF_A,
	.groups = { { .screens = VDP2_SCRN_SPRITE | VDP2_SCRN_BACK, .sprite_ratios = FADE_MIX_SPRITE_ALL } }
};
#endif

// The back screen's colours, a word each, at the end of VDP2 VRAM.
#define BACK_VRAM(color)	VDP2_VRAM_ADDR(3, 0x01FF00 + (2 * (color)))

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

// Half of each component (RGB 555).
static uint16_t
_dark(uint16_t color)
{
	return (uint16_t)(0x8000 | ((color >> 1) & 0x3DEF));
}

static void
_back_set(uint32_t list)
{
	const uint32_t color = list % SCENE_COLORS;

	vdp2_scrn_back_color_set(BACK_VRAM(color), (rgb1555_t){ .raw = _colors[color] });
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

#if defined(AUTO_HAND)
// The two places of the hand-written list, after table 0.
#define PLACE_TABLE(list)	(1 + (((list) & 1) * LIST_TABLES))

static vdp1_cmdt_t _tables[LIST_TABLES] __aligned(32);
// The CMDLINK for the next V blank, 0 once written.
static volatile uint16_t _link;

// The V-blank-in callback: the CMDLINK written by hand in the V blank that sends the registers asked for with it.
static void
_link_write(void *work __unused)
{
	volatile uint16_t * const table = (volatile uint16_t *)VDP1_VRAM(0);

	if (_link != 0) {
		table[1] = _link;
		table[0] = VDP1_CMDT_LINK_TYPE_SKIP_ASSIGN;
		_link = 0;
	}
}

static void
_init(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	*(volatile uint16_t *)VDP1_VRAM(0) = 0x8000;
	vdp_sync_vblank_in_set(_link_write, NULL);
	// PTMR 10B: the VDP1 draws from table 0 at every change (ST-013-R3 §4.2, p. 38).
	vdp1_ioregs->ptmr = 0x0002;
}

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

	vdp1_sync_put_wait();
	vdp1_env_preamble_populate(_tables, &coords);

	for (uint32_t i = 0; i < (SCENE_STRIPS * SCENE_OVER); i++) {
		_tables[n] = (vdp1_cmdt_t){ .cmd_ctrl = VDP1_CMDT_POLYGON, .cmd_pmod = 0x00C0,
		    .cmd_colr = _dark(_colors[list % SCENE_COLORS]) };
		_points(_tables[n].cmd_vertices, i % SCENE_STRIPS);
		n++;
	}

	_tables[n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_end_set(&_tables[n]);
	n++;

	vdp1_sync_cmdt_unread_put(_tables, (uint16_t)n, PLACE_TABLE(list));
	_cpu_work();
	vdp1_sync_put_wait();

	// The registers of the list before are sent: the back screen's can be written over.
	vdp2_sync_wait();

	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	_link = (uint16_t)(PLACE_TABLE(list) << 2);
	_back_set(list);
	vdp2_sync();
	cpu_intc_mask_set(sr_mask);
}
#else
static void
_init(void)
{
	draw_list_init();
	// Three lists: the one being drawn, the one pending and the one being made.
	draw_list_frames_set(VDP1_VRAM(sizeof(vdp1_cmdt_t)), 3 * LIST_TABLES);
}

static void
_frame(uint32_t list)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);

	draw_list_begin(NULL);

	for (uint32_t i = 0; i < (SCENE_STRIPS * SCENE_OVER); i++) {
#if defined(FADE)
		draw_list_shape_t shape = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = WHITE };
#else
		draw_list_shape_t shape = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = _dark(_colors[list % SCENE_COLORS]) };
#endif

		_points(shape.points, i % SCENE_STRIPS);
		(void)draw_list_shape_add(&shape, 1);
	}

#if defined(FADE)
	// The red square that shows the sprites are there, and of which step.
	const draw_list_shape_t square = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		.points = {
			INT16_VEC2_INITIALIZER(0, 0),
			INT16_VEC2_INITIALIZER(SCENE_MARK - 1, 0),
			INT16_VEC2_INITIALIZER(SCENE_MARK - 1, SCENE_MARK - 1),
			INT16_VEC2_INITIALIZER(0, SCENE_MARK - 1)
		},
		.color = RED
	};

	(void)draw_list_shape_add(&square, 0);
#endif

	_cpu_work();
	draw_list_submit();

	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	const uint16_t from = cpu_frt_count_get();

	draw_list_show();

	const uint16_t ticks = (uint16_t)(cpu_frt_count_get() - from);

	// The settings of this list, written when they are about to be committed.
#if defined(FADE)
#if defined(AUTO_FADE_TWO)
	// The control: the fade's first two places in turn, as before #1186.
	_mix.back_place = (uint8_t)(list & 1);
#endif
	fade_mix_put(&_mix, (uint8_t)(list % (FADE_MIX_WHOLE + 1)), 0);
#else
	_back_set(list);
#endif
	vdp2_sync();
	cpu_intc_mask_set(sr_mask);

	// The list after the timed one comes a field late: the change before it is long done, and show has nothing to
	// wait for.
	if (list == (SCENE_TIMED + 1)) {
		results[RESULT_SHOW] = ticks;
	}
}
#endif /* AUTO_HAND */

// The ticks the VDP1 takes to draw a list: from the change, at a V-blank-out, to CEF of EDSR (ST-013-R3 §4.6).
static void
_draw_time(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint16_t fields = _fields;

	while (_fields == fields) {
	}

	vdp2_tvmd_vcount_wait(2);
	cpu_frt_count_set(0);

	while (((vdp1_ioregs->edsr & 0x0002) == 0) && (cpu_frt_count_get() < 56000)) {
	}

	((volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM))[RESULT_DRAW] = cpu_frt_count_get();
}

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	vdp_sync_vblank_out_set(_vblank_out, NULL);

	_init();

#if defined(FADE)
	fade_mix_begin(&_mix);
	vdp2_sync();
	vdp2_sync_wait();
#endif

	for (uint32_t list = 0; ; list++) {
		_frame(list);
		_count(list);

		if (list == SCENE_TIMED) {
			_draw_time();
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	_back_set(0);
	vdp2_tvmd_display_set();
}
