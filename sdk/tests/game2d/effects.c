/**
 *    Name:         effects.c
 *    Description:  #718's calls in one scene: a back gradient (clearBackgroundGradient), a fog map blended over it
 *                  (setTileMapBlend), a panel map shown only inside a rectangle window (setWindow,
 *                  setTileMapWindow) and a beam map shown only inside a line window (setWindowLines). effects.py
 *                  works each dot out from the calls' rules and the maps' colours and reads the frame.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    FIELD 1 runs it with setFrameSync(FRAME_SYNC_FIELD). The controls, CONTROL 1 to 4, change one call each, which
 *    effects.py must see: 1 the fog's share by 8 32nds (one 32nd moves a 5-bit channel by less than a level), 2 the
 *    rectangle a dot right, 3 the beam's lines a dot right, 4 the gradient's bottom colour.
 */

#include <game2d.h>

#include "beam.h"
#include "fog.h"
#include "panel.h"

#ifndef FIELD
#define FIELD		0
#endif

#ifndef CONTROL
#define CONTROL		0
#endif

// effects.py names the same numbers.
#define SKY_TOP		COLOR_RGB(0, 0, 8)
#define SKY_BOTTOM	((CONTROL == 4) ? COLOR_RGB(31, 0, 0) : COLOR_RGB(24, 16, 0))
#define FOG_SHARE	((CONTROL == 1) ? 20 : 12)
#define RECT_X		((CONTROL == 2) ? 201 : 200)
#define RECT_Y		20
#define RECT_WIDTH	80
#define RECT_HEIGHT	80
// The beam: lines BEAM_Y to BEAM_Y + BEAM_LINES - 1, line i from BEAM_X + i / 2 and i / 2 + 1 dots wide, a wedge.
#define BEAM_Y		120
#define BEAM_LINES	80
#define BEAM_X		((CONTROL == 3) ? 41 : 40)

static const TileMapAsset _fog_asset = TILE_MAP_ASSET(fog, FOG);
static const TileMapAsset _panel_asset = TILE_MAP_ASSET(panel, PANEL);
static const TileMapAsset _beam_asset = TILE_MAP_ASSET(beam, BEAM);

static WindowSpan _spans[BEAM_LINES];

void
main(void)
{
	initGame();
	if (FIELD) {
		setFrameSync(FRAME_SYNC_FIELD);
	}

	const TileMap fog_layer = loadTileMap(&_fog_asset);
	const TileMap panel_layer = loadTileMap(&_panel_asset);
	const TileMap beam_layer = loadTileMap(&_beam_asset);

	for (int i = 0; i < BEAM_LINES; i++) {
		_spans[i].x = BEAM_X + (i / 2);
		_spans[i].width = (i / 2) + 1;
	}
	clearBackgroundGradient(SKY_TOP, SKY_BOTTOM);
	setTileMapBlend(fog_layer, FOG_SHARE);
	setWindow(SCREEN_WINDOW_0, RECT_X, RECT_Y, RECT_WIDTH, RECT_HEIGHT);
	setTileMapWindow(panel_layer, SCREEN_WINDOW_0, WINDOW_SHOWS_INSIDE);
	setWindowLines(SCREEN_WINDOW_1, BEAM_Y, BEAM_LINES, _spans);
	setTileMapWindow(beam_layer, SCREEN_WINDOW_1, WINDOW_SHOWS_INSIDE);

	for (;;) {
		drawTileMap(fog_layer, 0, 0);
		drawTileMap(panel_layer, 0, 0);
		drawTileMap(beam_layer, 0, 0);
		endFrame();
	}
}
