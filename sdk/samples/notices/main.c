/**
 *    Name:         main.c
 *    Description:  The screens every game needs (#1095), where a game calls them: its cartridge, its disc, its data and its
 *                  saved game are looked at one after another, and what is wrong is told to the player. With nothing wrong
 *                  there is only the game's picture.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include <janus.h>
#include <dram-cart.h>
#include <draw_list.h>
#include <input.h>
#include <notice.h>
#include <save.h>
#include <scroll_plane.h>

#ifdef NOTICES_STYLED
#include "font.h"
#include "sky.h"
#endif

// What this game needs to run, and what it saves.
#define CARTRIDGE_BYTES		0x400000
#define SAVE_NAME		"NOTICES"
#define SAVE_MAGIC		0x4E4F5431

// The level, LEVEL.BIN: a mark, then the colour of each 8x8 cell of the display (make_art.py).
#define LEVEL_MARK		0x4C564C31
#define LEVEL_COLOURS		8
#define LEVEL_WIDTH		40
#define LEVEL_HEIGHT		28
#define LEVEL_BYTES		CDFS_SECTOR_SIZE

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define PALETTE_WORDS		16
#define TILE_WORDS		8
// The fields the SMPC's clock is waited for: a save has a date, and the first INTBACK brings it.
#define CLOCK_FIELDS		60

typedef struct {
	uint32_t mark;
	uint8_t cells[LEVEL_WIDTH * LEVEL_HEIGHT];
} level_t;

typedef struct {
	uint32_t magic;
	uint32_t level;
} progress_t;

static uint32_t _sector[LEVEL_BYTES / sizeof(uint32_t)];
static save_work_t _save_work;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

#ifdef NOTICES_STYLED
// The game's look: its letters and a background of its own, which moves; and its language.
static const text_font_t _font = TEXT_FONT(font, FONT, NULL);
static const uint16_t _title[PALETTE_WORDS] = { 0, 0x83FF, 0x81DF };
static const notice_background_t _sky = NOTICE_BACKGROUND(sky, SKY, RGB1555_INITIALIZER(1, 6, 2, 10), FIX16(0.5f), FIX16(0.25f));
static const notice_style_t _style = {
	.font = &_font,
	.palette = font_palette,
	.title_palette = _title,
	.background = &_sky
};

static void
_style_set(void)
{
	notice_style_set(&_style);
	notice_text_set(NOTICE_CARTRIDGE_4MB, "Falta el cartucho de RAM de 4 MB\n\nApagá la consola, poné el cartucho\nen su ranura y volvé a encenderla");
	notice_text_set(NOTICE_DISC, "No se puede leer el disco\n\nLimpialo y volvé a probar");
	notice_text_set(NOTICE_SAVE_FULL, "No se puede guardar\n\nLa memoria está llena: borrá algo\nen el administrador de la consola");
	notice_text_set(NOTICE_SAVE_UNFORMATTED, "No se puede guardar\n\nLa memoria no tiene formato");
	notice_text_set(NOTICE_SAVE_ERROR, "No se puede guardar\n\nLa memoria dio un error");
	notice_text_set(NOTICE_ERROR, "El juego se detuvo por un error\n\nApagá la consola y volvé a encenderla");
	notice_text_set(NOTICE_PRESS_A, "Apretá A para seguir");
}
#endif

static bool
_level_read(void)
{
	cdfs_path_entry_t entry;

	return (cdfs_path_find("LEVEL.BIN", &entry) == 0) && (entry.size == LEVEL_BYTES) &&
	    (cd_block_sectors_read(entry.starting_fad, _sector, LEVEL_BYTES) == 0);
}

// What the game can't go on with: a level that isn't one.
static bool
_level_right(const level_t *level)
{
	for (uint32_t i = 0; i < sizeof(level->cells); i++) {
		if (level->cells[i] >= LEVEL_COLOURS) {
			return false;
		}
	}

	return (level->mark == LEVEL_MARK);
}

// The game's picture: the level on NBG0, a colour a palette, and two lines of dbgio's on NBG3. The palettes and the text's
// cells are where a notice puts its own, so what it gives back is seen here.
static void
_picture_show(const level_t *level)
{
	static uint32_t _tile[TILE_WORDS];
	static plane_cell_t _map[LEVEL_WIDTH * LEVEL_HEIGHT];
	static uint16_t _palettes[LEVEL_COLOURS * PALETTE_WORDS];
	static plane_layer_t _layer;

	for (uint32_t i = 0; i < TILE_WORDS; i++) {
		_tile[i] = 0x11111111;
	}
	for (uint32_t i = 0; i < LEVEL_COLOURS; i++) {
		_palettes[(i * PALETTE_WORDS) + 1] = RGB1555(1, 4 + (i * 3), 8 + (i * 2), 20 - i).raw;
	}
	for (uint32_t i = 0; i < (LEVEL_WIDTH * LEVEL_HEIGHT); i++) {
		_map[i] = PLANE_CELL(0, level->cells[i], 0);
	}

	const plane_t plane = {
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_16,
		.tiles = _tile,
		.tile_count = 1,
		.map = _map,
		.map_width = LEVEL_WIDTH,
		.map_height = LEVEL_HEIGHT,
		.palettes = _palettes,
		.palette_count = LEVEL_COLOURS,
		.priority = 2,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};

	plane_layer_set(&_layer, &plane, 1, &PLANE_LAYER_CONFIG_DEFAULT);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts("\x1b[3;4H" "LEVEL 1" "\x1b[5;4H" "The game goes on here");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The saved game, or a new one kept. Another program's file, or one of another size, isn't this game's.
static save_status_t
_progress_open(progress_t *progress)
{
	size_t bytes = 0;
	save_status_t status = save_read(SAVE_DEVICE_INTERNAL, SAVE_NAME, progress, sizeof(*progress), &bytes);

	if (status == SAVE_OK) {
		return ((bytes == sizeof(*progress)) && (progress->magic == SAVE_MAGIC)) ? SAVE_OK : SAVE_NO_MATCH;
	}
	if (status != SAVE_NOT_FOUND) {
		return status;
	}

	*progress = (progress_t){ .magic = SAVE_MAGIC, .level = 1 };
	for (uint32_t field = 0; field < CLOCK_FIELDS; field++) {
		status = save_write(SAVE_DEVICE_INTERNAL, SAVE_NAME, "PROGRESS", BUP_LANG_ENGLISH, progress, sizeof(*progress), false);
		if (status != SAVE_NO_CLOCK) {
			break;
		}
		vdp2_tvmd_vblank_in_next_wait(1);
		(void)input_update();
	}

	return status;
}

void
main(void)
{
	progress_t progress;

	input_init();
#ifdef NOTICES_STYLED
	_style_set();
#endif

	dram_cart_init();
	notice_cartridge_need(CARTRIDGE_BYTES);

	if (!_level_read()) {
		notice_stop(notice_text_get(NOTICE_DISC));
	}

	const level_t * const level = (const level_t *)_sector;

	if (!_level_right(level)) {
		notice_stop(notice_text_get(NOTICE_ERROR));
	}
	_picture_show(level);

	save_init(&_save_work);
	(void)notice_save_ask(_progress_open(&progress));

	// The game, whatever became of the save.
	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
		(void)input_update();
	}
}
