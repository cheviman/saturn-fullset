/**
 *    Name:         hold.c
 *    Description:  The hold probe (#46): whether the console erases the displayed frame buffer when no change comes.
 *                  The disc draws a screen for HOLD_FRAMES frames, a counter running, and then stops calling endFrame;
 *                  the control never stops. game2d_hold_erase puts the erase area back over lines 0 to 175 with
 *                  libgame2d's sync as it is now (no VBE). Photos of the screens after the counter stops are the answer.
 *    Version:      0.2.1
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: the console's Pong (libgame2d, 30 frames a second there, game2d.h) blinks, everything on the screen, and
 *    primitives doesn't (Sebas, 08-12-2026).
 *
 *    The first console run (08-12-2026, SD folders L-46 hold and N-46 holdcontrol, 26a6714: libgame2d then erased
 *    lines 0 to 175 with VBE at each change, one frame per endFrame with no extra wait): during the count everything
 *    blinked but UNDER THE ERASE AREA, and once stopped only that line was left (photo L-46-hold.jpg). The control
 *    counted about 3.7 frames a second (FRAME 1124 to 1199 in 20 s of N-46-holdcontrol.mp4) and its lines stayed on
 *    the screen most of the time. libgame2d since runs with no VBE and its erase area off the screen (frame.c).
 *    What made the console erase the displayed frame buffer was open: VBE still 1 at a blank with no change (Janus
 *    keeps it a field more when it takes a change for late), or FCM 1 with FCT used up at the change, the manual
 *    erase (ST-013-R3 4.2, p. 38-39). The native erases on FBCR's write alone and shows every disc here whole. The
 *    second run (08-12-2026, W-46 hold, Y-46 holderase and Z-46 holdcontrol, be16aab) answered VBE: all three discs
 *    kept their three lines, game2d_hold_erase too, and the control didn't flicker (docs/decisions.md). The discs:
 *    - game2d_hold keeps its three lines under both: no VBE and no erase area on the screen.
 *    - game2d_hold_erase, no VBE and the erase area over lines 0 to 175: three lines if VBE was the cause; only the
 *      bottom line, and the blink while counting, if FCM 1 with FCT used up erases.
 *    Each frame waits a field before endFrame, so it takes two at least: a field with no change comes every frame.
 */

#include <stdbool.h>
#include <stdint.h>

#include <game2d.h>
#include <vdp.h>

// The control calls endFrame for ever.
#ifndef HOLD_CONTROL
#define HOLD_CONTROL 0
#endif

// Writes back the erase area libgame2d had when the console was photographed: lines 0 to 175, the whole width.
#ifndef HOLD_ERASE_SCREEN
#define HOLD_ERASE_SCREEN 0
#endif

// EWLR and EWRR (ST-013-R3 4.4, p. 47): X1 and X3 in units of 8 dots at bits 15 to 9, Y1 and Y3 at bits 8 to 0; the
// area ends before dot X3 x 8. They are taken at the next frame buffer change (p. 35).
#define EW_X_SHIFT		9
#define EW_X_UNIT		8
#define OLD_ERASE_LAST_Y	175

// The frames drawn before the probe stops: two seconds on NTSC, past initGame's three fields (game2d.h).
#define HOLD_FRAMES		120

// The lines the V blank erased when the console was photographed, frame.c's ERASE_LINES then: the erase area was lines
// 0 to 175 (EWLR/EWRR, vdp1_env_set); the polygon libgame2d draws first covers the rest of each list. Since #924 the
// area is Janus's vdp1_sync_erase_rows_get(), 179 lines on NTSC: BOTTOM_Y's line, 192 to 199, is under it too, and
// stays where the photos have it.
#define HOLD_ERASE_LINES	176

// The three lines: in the erase area's top and middle, and under it.
#define TEXT_X			8
#define TOP_Y			16
#define MIDDLE_Y		96
#define BOTTOM_Y		(HOLD_ERASE_LINES + 16)

// Digits of a 32-bit number, and its terminator.
#define NUMBER_SIZE		11
#define DECIMAL_BASE		10
// The counter's line: its label and number.
#define LINE_SIZE		32

// A number in decimal, at the end of a buffer of NUMBER_SIZE; returns its first digit (fields.c's).
static char *
_decimal(char *buffer, uint32_t value)
{
	char *digit = &buffer[NUMBER_SIZE - 1];

	*digit = '\0';
	do {
		*--digit = (char)('0' + (value % DECIMAL_BASE));
		value /= DECIMAL_BASE;
	} while (value != 0);

	return digit;
}

static void
_screen_draw(uint32_t frame)
{
	char text[LINE_SIZE];
	char number[NUMBER_SIZE];
	uint32_t at = 0;

	for (const char *c = "FRAME "; *c != '\0'; c++) {
		text[at++] = *c;
	}
	for (const char *c = _decimal(number, frame); *c != '\0'; c++) {
		text[at++] = *c;
	}
	text[at] = '\0';

	clearBackground(COLOR_BLACK);
	drawText(HOLD_CONTROL ? "HOLD PROBE: CONTROL" : (HOLD_ERASE_SCREEN ? "HOLD PROBE: ERASE" : "HOLD PROBE"), TEXT_X,
	    TOP_Y, COLOR_YELLOW);
	drawText(text, TEXT_X, MIDDLE_Y, COLOR_WHITE);
	drawText("UNDER THE ERASE AREA", TEXT_X, BOTTOM_Y, COLOR_WHITE);
}

void
main(void)
{
	initGame();

	if (HOLD_ERASE_SCREEN) {
		volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

		vdp1_ioregs->ewlr = 0;
		vdp1_ioregs->ewrr = (uint16_t)(((GAME_WIDTH / EW_X_UNIT) << EW_X_SHIFT) | OLD_ERASE_LAST_Y);
	}

	uint32_t frame = 0;

	while (HOLD_CONTROL || (frame < HOLD_FRAMES)) {
		frame++;
		_screen_draw(frame);
		// Two fields a frame, as the console ran this disc and the Pong (#46): the field after each change is one no
		// change comes in.
		vdp2_tvmd_vblank_in_next_wait(1);
		endFrame();
	}

	// Nothing writes FBCR from here on: Janus's VBLANK-IN finds no list to commit (vdp_sync.c).
	while (true) {
	}
}
