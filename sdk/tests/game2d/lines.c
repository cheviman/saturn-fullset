/**
 *    Name:         lines.c
 *    Description:  setTileMapLineScroll (#717): a tile map with one bar, each display line moved right by (line +
 *                  frame) % PERIOD dots, and a rectangle the program draws where the bar is on line MARK_LINE. lines.py
 *                  reads a frame: every line must agree on the frame (no line of another frame's table), and the
 *                  rectangle must sit where that frame puts the bar (the table changes with the sprites).
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    FIELD 1 runs it with setFrameSync(FRAME_SYNC_FIELD), 0 with initGame's sync. The control: PHASE 1 moves the
 *    lines a line further than the rectangle, which lines.py must see.
 */

#include <game2d.h>

#include "lines_map.h"

// make_lines_maps.py's map: the bar at map dots 96 to 103.
#define BAR_X		96
#define BAR_WIDTH	8

// The offsets repeat every PERIOD lines and frames.
#define PERIOD		64

// The rectangle: over the bar's column on lines MARK_LINE to MARK_LINE + MARK_HEIGHT - 1.
#define MARK_LINE	216
#define MARK_HEIGHT	8

#ifndef FIELD
#define FIELD		1
#endif

#ifndef PHASE
#define PHASE		0
#endif

static const TileMapAsset _map_asset = TILE_MAP_ASSET(lines_map, LINES_MAP);

static int _offsets[GAME_LINE_SCROLL_LINES];

void
main(void)
{
	initGame();
	if (FIELD) {
		setFrameSync(FRAME_SYNC_FIELD);
	}

	const TileMap map = loadTileMap(&_map_asset);

	for (unsigned int frame = 0; ; frame++) {
		for (int line = 0; line < GAME_LINE_SCROLL_LINES; line++) {
			_offsets[line] = (int)((line + PHASE + frame) % PERIOD);
		}
		setTileMapLineScroll(map, _offsets);
		drawTileMap(map, 0, 0);
		drawRectangle(BAR_X + (int)((MARK_LINE + frame) % PERIOD), MARK_LINE, BAR_WIDTH, MARK_HEIGHT, COLOR_RED);
		endFrame();
	}
}
