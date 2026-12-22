/**
 *    Name:         rotmap.c
 *    Description:  The rotation map (#720): a 512 x 512 checker on RBG0, turned and scaled (drawRotationMap) or laid as a
 *                  floor (drawRotationFloor), under a tile map whose top band covers it, which libgame2d places in
 *                  VRAM-B beside it. rotmap.py works each dot out from rotation_plane.h's formula and reads the
 *                  frame, and the native's --vdp2-reads for a screen left without its reads.
 *    Version:      0.2.0
 *    Created:      12-12-2026
 *    Modified:     21-12-2026 (0.2.0: FAR, #862);
 *                  16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
 *                  12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    FIELD 1 runs it with setFrameSync(FRAME_SYNC_FIELD); FLOOR 1 draws the floor. The controls: CONTROL 1 marks
 *    VRAM-B1 as RBG0's pattern names behind the library's back (RAMCTL RDBS1B, p. 149), the bank of the band's pattern
 *    names, which --vdp2-reads must report; CONTROL 2 turns the map 2 degrees more, which the frame check must see.
 *    FAR 1 starts the map's point past the 8192 dots the table's shift holds (Figure 6.2, p. 154) and lets it drift one
 *    whole map a frame, across and up (#862): the picture is the same in every frame.
 *    HIDE 1 draws the map only in the first HIDE_AFTER frames: RBG0 must then leave the screen, as a tile map does.
 */

#include <game2d.h>

#include <vdp2/map.h>
#include <vdp2/vram.h>

#include "band.h"
#include "checker.h"

#ifndef FIELD
#define FIELD		0
#endif

#ifndef FLOOR
#define FLOOR		0
#endif

#ifndef HIDE
#define HIDE		0
#endif

#ifndef CONTROL
#define CONTROL		0
#endif

#ifndef FAR
#define FAR		0
#endif

// rotmap.py names the same numbers.
#define BACK		COLOR_RGB(2, 4, 6)
#define VIEW_X		256
#define VIEW_Y		256
// 30 degrees, and 2 more for the control, in GAME_TURN's steps.
#define ANGLE		(GAME_TURN / 12)
#define ANGLE_MORE	((GAME_TURN * 2) / 360)
#define SCALE		(GAME_SCALE_ONE * 3 / 2)
// HIDE's frames with the map: the disc's program starts near frame 855 of the emulator's 1580 (an SDK disc's boot),
// so 120 game frames, two fields each at most, end well before the frame rotmap.py reads.
#define HIDE_AFTER	120U
// FAR's point: these many whole maps past the one the others show, and one more a frame.
#define FAR_MAPS	17
#define FLOOR_X		256
#define FLOOR_Y		256
#define FLOOR_HEADING	(GAME_TURN / 8)
#define FLOOR_HEIGHT	24
#define FLOOR_HORIZON	80
// RAMCTL's RDBS field of VRAM-B1 (bits 6 and 7, p. 149): 10B, pattern name data of RBG0.
#define RDBS_B1_SHIFT	6
#define RDBS_PN		0x2U

static const TileMapAsset _checker_asset = TILE_MAP_ASSET(checker, CHECKER);
static const TileMapAsset _band_asset = TILE_MAP_ASSET(band, BAND);

void
main(void)
{
	initGame();
	if (FIELD) {
		setFrameSync(FRAME_SYNC_FIELD);
	}
	clearBackground(BACK);

	const RotationMap checker_screen = loadRotationMap(&_checker_asset);
	const TileMap band_layer = loadTileMap(&_band_asset);

	if (CONTROL == 1) {
		vdp2_ioregs_t * const regs = vdp2_regs_get();

		regs->ramctl = (uint16_t)(regs->ramctl | (RDBS_PN << RDBS_B1_SHIFT));
	}

	for (;;) {
		const int maps = FAR ? (FAR_MAPS + (int)getFrameCount()) : 0;
		const int far_x = maps * checker_screen.width;
		const int far_y = -maps * checker_screen.height;

		if (HIDE && (getFrameCount() >= HIDE_AFTER)) {
			// The map is not drawn: RBG0 must be off in this frame.
		} else if (FLOOR) {
			drawRotationFloor(checker_screen, FLOOR_X + far_x, FLOOR_Y + far_y, FLOOR_HEADING, FLOOR_HEIGHT,
			    FLOOR_HORIZON);
		} else {
			drawRotationMap(checker_screen, VIEW_X + far_x, VIEW_Y + far_y,
			    ANGLE + ((CONTROL == 2) ? ANGLE_MORE : 0), SCALE);
		}
		drawTileMap(band_layer, 0, 0);
		endFrame();
	}
}
