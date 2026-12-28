/**
 *    Name:         main.c
 *    Description:  The player_disc sample's program (#1099): it shows a level with the pictures of the player's ROM, which
 *                  the disc maker put on the disc. The colours are the original's when the player had them, and the
 *                  game's own when not.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: the level packed, and a tune of the ROM's on an audio track, #1101)
 *    Author:       Sebastian Toyos
 */

#include <fs_load.h>
#include <janus.h>
#include <notice.h>
#include <scroll_plane.h>

#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x01FFFE)
#define PALETTE_COLOURS	16
#define TILE_BYTES	32
#define TILES_MAX	16
#define LEVEL_WIDTH	40
#define LEVEL_HEIGHT	28
#define THEME_TRACK	CD_BLOCK_CDDA_TRACK_FIRST
#define CDDA_LEVEL	7	// EFSDL's 0 dB (scsp.h)

static uint32_t _tiles[CDFS_SECTOR_SIZE / sizeof(uint32_t)];
static plane_cell_t _map[(3 * CDFS_SECTOR_SIZE) / sizeof(plane_cell_t)];
static uint16_t _palette[CDFS_SECTOR_SIZE / sizeof(uint16_t)];

// The game's own colours, for a disc made without tower.pal.
static const rgb1555_t _own_palette[] = {
	RGB1555_INITIALIZER(1, 0, 0, 0),
	RGB1555_INITIALIZER(1, 6, 10, 8),
	RGB1555_INITIALIZER(1, 12, 20, 14),
	RGB1555_INITIALIZER(1, 24, 31, 24)
};

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 2, 2, 5));
	vdp2_tvmd_display_set();
}

// The tune, over and over, once every file is read: a read would stop it, since the drive has one pickup. A drive that
// can't play it leaves the level on screen.
static void
_theme_play(void)
{
	scsp_sound_init();
	(void)scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_LEFT, CDDA_LEVEL, SCSP_SOUND_CDDA_PAN_LEFT);
	(void)scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_RIGHT, CDDA_LEVEL, SCSP_SOUND_CDDA_PAN_RIGHT);
	(void)cd_block_cdda_play(THEME_TRACK, THEME_TRACK, CD_BLOCK_CDDA_REPEAT_FOREVER);
}

// The bytes of one of the disc's files, 0 when it isn't there. What it goes in holds whole sectors.
static uint32_t
_file_read(const char *name, void *buffer, uint32_t capacity)
{
	cdfs_path_entry_t entry;

	if ((cdfs_path_find(name, &entry) != 0) || (entry.size > capacity)) {
		return 0;
	}

	return (cd_block_sectors_read(entry.starting_fad, buffer, entry.size) == 0) ? entry.size : 0;
}

int
main(void)
{
	static plane_layer_t _layer;

	const bool drive = (cd_block_init() == 0);
	const uint32_t tiles_bytes = drive ? _file_read("TILES.BIN", _tiles, sizeof(_tiles)) : 0;
	// The level is packed (COMPRESSED): fs_load() reads it and unpacks it.
	size_t map_bytes = 0;

	if (drive && (fs_load("MAP.BIN", _map, sizeof(_map), &map_bytes) != FS_LOAD_OK)) {
		map_bytes = 0;
	}

	if ((tiles_bytes == 0) || (tiles_bytes > (TILES_MAX * TILE_BYTES)) ||
	    (map_bytes != (LEVEL_WIDTH * LEVEL_HEIGHT * sizeof(plane_cell_t)))) {
		notice_stop(notice_text_get(NOTICE_DISC));
	}
	// An optional one: the disc maker leaves it out when the player doesn't have it.
	if (_file_read("COLOURS.BIN", _palette, sizeof(_palette)) == 0) {
		for (uint32_t i = 0; i < (sizeof(_own_palette) / sizeof(_own_palette[0])); i++) {
			_palette[i] = _own_palette[i].raw;
		}
	}

	const plane_t plane = {
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_16,
		.tiles = _tiles,
		.tile_count = tiles_bytes / TILE_BYTES,
		.map = _map,
		.map_width = LEVEL_WIDTH,
		.map_height = LEVEL_HEIGHT,
		.palettes = _palette,
		.palette_count = 1,
		.priority = 1,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};

	plane_layer_set(&_layer, &plane, 1, &PLANE_LAYER_CONFIG_DEFAULT);
	_theme_play();

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
