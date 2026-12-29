/**
 *    Name:         main.c
 *    Description:  notice_halt (#1204) on a machine as a game leaves it: a plane and sprites on the screen, a sound
 *                  looping, the pads read every field, and, as it is called, a VDP1 list and 32 KB on their way through
 *                  the SCU's DMA and the slave SH-2 in a job that writes over VRAM for good. sdk/tests/notices_halt.py
 *                  runs the discs.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    One disc each, by its definitions:
 *
 *        HALT_QUIET     nothing on its way: what the others have to look like
 *        HALT_STOP      notice_stop in notice_halt's place
 *        HALT_PICTURE   over the program's picture
 *        HALT_HANDLER   called from the V-blank-in's handler, and not from main
 *        HALT_FIXED     the VDP1 changing its buffers every two fields, not by itself
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>
#include <input.h>
#include <notice.h>
#include <plane_banks.h>
#include <scroll_plane.h>

#define HALT_TEXT		"The game stopped because of an error\n\n\nTurn the console off and on again\n\n0123456789 ABCDEFGHIJKLM"
// The field of the program's at which it stops.
#define HALT_FIELD		90

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define SOUND_RAM		0x25A00000UL
#define SOUND_WAVE		0x1000
#define SOUND_WAVE_SAMPLES	100

#define MAP_WIDTH		40
#define MAP_HEIGHT		28
#define SPRITES		3
// The preamble's commands but its last, the list's end, where the polygons begin.
#define PREAMBLE		(VDP1_ENV_CMDT_PREAMBLE_COUNT - 1)
#define BAD_CMDTS		128

// Where the notice writes, over the picture and not: what the DMA and the slave overwrite.
#define SCRIBBLE_VRAM		VDP2_VRAM_ADDR(3, 0x18000)
#define SCRIBBLE_BYTES		0x8000
#define SCRIBBLE		0x5A5A5A5AUL

static volatile uint32_t _fields;
static uint32_t _scribble[SCRIBBLE_BYTES / sizeof(uint32_t)];
static vdp1_cmdt_t _bad[BAD_CMDTS] __aligned(32);

// A background that doesn't move, so that two runs' frames are the same one.
static const uint8_t _still_tiles[32] __aligned(4) = { [0 ... 31] = 0x10 };
static const uint32_t _still_map[1] = { 0 };
static const uint16_t _still_palette[16] = { 0, 0x94A5 };
static const notice_background_t _still = {
	.tiles = _still_tiles,
	.tile_bytes = sizeof(_still_tiles),
	.map = _still_map,
	.map_width = 1,
	.map_height = 1,
	.palette = _still_palette,
	.palettes = 1,
	.tile_side = 8,
	.back_top = RGB1555_INITIALIZER(1, 1, 3, 11),
	.back_bottom = RGB1555_INITIALIZER(1, 2, 7, 19)
};
static const notice_style_t _style = { .background = &_still };

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 6, 0));
	vdp2_sprite_priority_set(0, 5);
	vdp2_tvmd_display_set();
}

// A plane of squares of two colours on NBG0, all of it in VRAM-A0.
static void
_plane_show(void)
{
	static uint32_t _tiles[2][8];
	static plane_cell_t _map[MAP_WIDTH * MAP_HEIGHT];
	static const uint16_t _palette[16] = { 0, 0xFD08, 0x82BF };
	static plane_layer_t _layer;

	for (uint32_t i = 0; i < 8; i++) {
		_tiles[0][i] = 0x11111111;
		_tiles[1][i] = 0x22222222;
	}
	for (uint32_t i = 0; i < (MAP_WIDTH * MAP_HEIGHT); i++) {
		_map[i] = PLANE_CELL((((i % MAP_WIDTH) / 4) + ((i / MAP_WIDTH) / 4)) & 1, 0, 0);
	}

	const plane_t plane = {
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_16,
		.tiles = _tiles[0],
		.tile_count = 2,
		.map = _map,
		.map_width = MAP_WIDTH,
		.map_height = MAP_HEIGHT,
		.palettes = _palette,
		.palette_count = 1,
		.priority = 2,
		.pn_bank = 0,
		.cg_bank = 0
	};

	plane_layer_set(&_layer, &plane, 1, &PLANE_LAYER_CONFIG_DEFAULT);
}

static void
_polygon_set(vdp1_cmdt_t *cmdt, int16_t x, int16_t y, int16_t side, rgb1555_t colour)
{
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(x, y),
		INT16_VEC2_INITIALIZER(x + side - 1, y),
		INT16_VEC2_INITIALIZER(x + side - 1, y + side - 1),
		INT16_VEC2_INITIALIZER(x, y + side - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_color_set(cmdt, colour);
	vdp1_cmdt_vtx_set(cmdt, points);
}

// Three squares, drawn and shown, in colours that keep some green when darkened, as the plane's don't; and in work RAM a list that fills the screen with magenta, which is never to be seen.
static void
_sprites_show(void)
{
	static const vdp1_env_coords_t coords = {
		.system_clip = INT16_VEC2_INITIALIZER(319, 223),
		.user_clip_lr = INT16_VEC2_INITIALIZER(319, 223)
	};
	vdp1_cmdt_list_t * const list = vdp1_cmdt_list_alloc(PREAMBLE + SPRITES + 1);

	vdp1_env_default_set();
	vdp1_env_preamble_populate(list->cmdts, &coords);
	for (uint32_t i = 0; i < SPRITES; i++) {
		_polygon_set(&list->cmdts[PREAMBLE + i], (int16_t)(40 + (i * 90)), 150, 48, RGB1555(1, 4 + (i * 8), 31, 31));
	}
	vdp1_cmdt_end_set(&list->cmdts[PREAMBLE + SPRITES]);
	list->count = PREAMBLE + SPRITES + 1;

	vdp1_env_preamble_populate(_bad, &coords);
	for (uint32_t i = PREAMBLE; i < (BAD_CMDTS - 1); i++) {
		_polygon_set(&_bad[i], 0, 0, 320, RGB1555(1, 31, 0, 31));
	}
	vdp1_cmdt_end_set(&_bad[BAD_CMDTS - 1]);

#ifdef HALT_FIXED
	vdp1_sync_interval_set(2);
#endif
	for (uint32_t i = 0; i < 3; i++) {
		vdp1_sync_cmdt_list_put(list, 0);
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
		vdp1_sync_wait();
		vdp2_sync_wait();
	}
}

// A square wave looping in slot 0, with the sound CPU off (scsp_init).
static void
_sound_play(void)
{
	volatile uint16_t * const wave = (volatile uint16_t *)(SOUND_RAM + SOUND_WAVE);

	scsp_init();
	for (uint32_t i = 0; i <= SOUND_WAVE_SAMPLES; i++) {
		wave[i] = (i < (SOUND_WAVE_SAMPLES / 2)) ? 0x3000 : 0xD000;
	}
	scsp_mvol_set(scsp_mvol_pack(true, false, 15));

	volatile uint16_t * const slot = (volatile uint16_t *)0x25B00000UL;

	slot[1] = SOUND_WAVE;
	slot[2] = 0;				// LSA
	slot[3] = SOUND_WAVE_SAMPLES;		// LEA
	slot[4] = 0x001F;			// AR 31
	slot[5] = 0x001F;			// RR 31
	slot[6] = 0;				// TL
	slot[8] = 0;				// OCT and FNS 0: 44.1 kHz
	slot[11] = 0xE000;			// DISDL 7
	slot[0] = 0x1820;			// KYONEX, KYONB, normal loop
}

#ifndef HALT_QUIET
static void
_slave_job(void)
{
	volatile uint32_t * const vram = (volatile uint32_t *)SCRIBBLE_VRAM;

	while (true) {
		for (uint32_t i = 0; i < (SCRIBBLE_BYTES / sizeof(uint32_t)); i++) {
			vram[i] = SCRIBBLE;
		}
	}
}
#endif

static __noreturn void
_stop(void)
{
#ifndef HALT_QUIET
	// On their way as it is called: 32 KB over the notice's VRAM, and a VDP1 list.
	scu_dma_transfer(0, (void *)SCRIBBLE_VRAM, _scribble, sizeof(_scribble));
	scu_dma_transfer(1, (void *)VDP1_VRAM(0), _bad, sizeof(_bad));
#endif

#ifdef HALT_STOP
	notice_stop(HALT_TEXT);
#elif defined(HALT_PICTURE)
	notice_halt(HALT_TEXT, true);
#else
	notice_halt(HALT_TEXT, false);
#endif
}

static void
_vblank_in(void *work __unused)
{
	_fields++;
#ifdef HALT_HANDLER
	if (_fields == HALT_FIELD) {
		_stop();
	}
#endif
}

void
main(void)
{
	input_init();
	notice_style_set(&_style);
	for (uint32_t i = 0; i < (SCRIBBLE_BYTES / sizeof(uint32_t)); i++) {
		_scribble[i] = SCRIBBLE;
	}

	_plane_show();
	_sprites_show();
	_sound_play();
	vdp2_sync();
	vdp2_sync_wait();
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	while (_fields < (HALT_FIELD - 30)) {
	}
#ifndef HALT_QUIET
	cpu_dual_slave_set(_slave_job);
	cpu_dual_slave_notify();
#endif

#ifdef HALT_HANDLER
	while (true) {
	}
#else
	while (_fields < HALT_FIELD) {
	}
	// In the middle of a frame.
	while (vdp2_tvmd_vblank_get()) {
	}
	_stop();
#endif
}
