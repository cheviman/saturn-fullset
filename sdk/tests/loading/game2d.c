/**
 *    Name:         game2d.c
 *    Description:  libgame2d's loading screen (#914): a frame with a tile map and a text, startLoading, a blocking
 *                  fs_load() and stopLoading, for the pieces that move every field: the map's scroll and its colours,
 *                  and the text's blink. The same lines as main.c for loading.py. FIELD 1: FRAME_SYNC_FIELD. STILL 1:
 *                  the control, without startLoading.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <fs_load.h>
#include <game2d.h>
#include <loading.h>

#include "loading_test.h"
#include "mosaic_map.h"

#ifndef FIELD
#define FIELD		0
#endif
#ifndef STILL
#define STILL		0
#endif

#define PASSES		3
static const char * const _pass_text[PASSES] = { "map scrolls", "map's colours", "text blinks" };

static const TileMapAsset _map_asset = TILE_MAP_ASSET(mosaic_map, MOSAIC_MAP);

static void
_frames(TileMap map, uint32_t count)
{
	for (; count > 0; count--) {
		clearBackground(COLOR_BLACK);
		drawTileMap(map, 0, 0);
		drawText("NOW LOADING", 112, 100, COLOR_WHITE);
		endFrame();
	}
}

int
main(void)
{
	static loading_piece_t pieces[1];

	initGame();
	setFrameSync(FIELD ? FRAME_SYNC_FIELD : FRAME_SYNC_LIST);

	const TileMap map = loadTileMap(&_map_asset);

	for (uint32_t pass = 0; pass < PASSES; pass++) {
		size_t size = 0;

		if (pass == 0) {
			loadingMapScroll(&pieces[0], map, 1, 0, 1);
		} else if (pass == 1) {
			loadingMapColors(&pieces[0], map, 0, 1, 64, 1);
		} else {
			loadingSpritesBlink(&pieces[0], 1);
		}
		printf("PASS %lu %s\n", (unsigned long)pass, _pass_text[pass]);
		// The same frame over and over: still, whatever frames the lines above took.
		_frames(map, LT_STILL_FIELDS);
		printf("STILL %lu\n", (unsigned long)pass);
		_frames(map, LT_STILL_FIELDS);

		if (!STILL) {
			startLoading(pieces, 1);
		}
		printf("LOAD %lu\n", (unsigned long)pass);

		const uint32_t moved = loading_fields_get();
		const fs_load_status_t status = fs_load("LOAD.BIN", (void *)LWRAM(0), LT_FILE_BYTES, &size);
		const uint32_t fields = loading_fields_get() - moved;

		printf("LOADED %lu\n", (unsigned long)pass);
		stopLoading();
		vdp2_tvmd_vblank_in_next_wait(LT_STILL_FIELDS);
		printf("BACK %lu fields %lu moved %lu memory 1 size %lu %s\n", (unsigned long)pass, (unsigned long)fields,
		    (unsigned long)fields, (unsigned long)size, fs_load_status_name(status));
		_frames(map, LT_STILL_FIELDS);
	}
	printf("DONE\n");

	while (true) {
		_frames(map, 1);
	}
}
