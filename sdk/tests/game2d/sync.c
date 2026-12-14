/**
 *    Name:         sync.c
 *    Description:  setFrameSync's one field a frame (#716): a tile map with one bar, scrolled SPEED dots a frame, and
 *                  a rectangle the program draws over the bar's column every frame. sync.py reads two frames: the
 *                  rectangle and the bar must be in the same column in each (the VDP2's registers change with the
 *                  sprites), and the bar must move SPEED dots a field (one frame a field).
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The controls: AHEAD 1 draws the rectangle where the next frame's bar will be, a frame out of step, which sync.py
 *    must see in the column; EXTRA_FIELD 1 waits a field before each endFrame, two fields a frame, which it must see
 *    in the bar's pace.
 */

#include <stdbool.h>

#include <game2d.h>
#include <vdp.h>

#include "sync_map.h"

// make_sync_map.py's map: 512 dots across, the bar at map dots 96 to 103.
#define MAP_WIDTH	512
#define BAR_X		96
#define BAR_WIDTH	8

// The map's pace, in dots a frame.
#define SPEED		1

// The rectangle: under the screen's middle, over the bar's column; sync.py reads the bar above it.
#define MARK_Y		192
#define MARK_HEIGHT	16

#ifndef AHEAD
#define AHEAD		0
#endif

#ifndef EXTRA_FIELD
#define EXTRA_FIELD	0
#endif

static const TileMapAsset map_asset = TILE_MAP_ASSET(sync_map, SYNC_MAP);

void
main(void)
{
	initGame();
	setFrameSync(FRAME_SYNC_FIELD);

	const TileMap map = loadTileMap(&map_asset);

	for (unsigned int frame = 0; ; frame++) {
		const int scroll = (int)((frame * SPEED) % MAP_WIDTH);
		const int mark_scroll = (int)(((frame + AHEAD) * SPEED) % MAP_WIDTH);
		// The bar's left edge on the screen, the map repeating every MAP_WIDTH dots.
		const int mark_x = (((BAR_X - mark_scroll) % MAP_WIDTH) + MAP_WIDTH) % MAP_WIDTH;

		drawTileMap(map, -scroll, 0);
		drawRectangle(mark_x, MARK_Y, BAR_WIDTH, MARK_HEIGHT, COLOR_RED);

		if (EXTRA_FIELD) {
			vdp2_tvmd_vblank_in_next_wait(1);
		}
		endFrame();
	}
}
