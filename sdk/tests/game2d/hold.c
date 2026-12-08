/**
 *    Name:         hold.c
 *    Description:  The hold probe (#46): whether the console erases the displayed frame buffer in the fields after a
 *                  manual change when nothing writes FBCR again. The disc draws a screen for HOLD_FRAMES frames, a
 *                  counter running, and then stops calling endFrame; the control never stops. A photo of the probe's
 *                  screen after the counter stops is the answer.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: the console's Pong (libgame2d, 30 frames a second there, game2d.h) blinks, everything on the screen, and
 *    primitives, one field a frame, doesn't (Sebas, 08-12-2026). Janus's variable mode writes FCM and FCT at the
 *    VBLANK-IN that ends a frame's list and nothing in the fields between (vdp_sync.c, _vdp1_mode_variable_vblank_in).
 *    ST-013-R3 4.2 (p.38-39) says the FCT bit setting takes effect only on the frame that follows, and that FCT's
 *    contents are updated inside the chip when the frame changes; FCM 1 with FCT 0 is the manual erase, which clears
 *    the display frame buffer in the next field it names.
 *    //? Whether FCT, cleared by the change, makes the next field without a write a manual erase is not in the
 *    //? manual in so many words. The native takes erase and change from FBCR's write alone (emu/src/vdp1/vdp1.cpp,
 *    //? _erase and _swapBanks) and shows this disc's screen whole forever. If the console erases, every second field
 *    //? of a frame of two fields shows the erase area blank: the Pong's blink.
 *
 *    What the photo shows, the counter stopped at HOLD_FRAMES:
 *    - the three lines: the console keeps the displayed frame buffer, as the native does.
 *    - only the line under the erase area (HOLD_ERASE_LINES on): the console erased the displayed frame buffer in a
 *      field no FBCR write asked for.
 *    The control's counter runs on, a frame of one field each, as primitives runs: its three lines stay.
 */

#include <stdbool.h>
#include <stdint.h>

#include <game2d.h>

// The control calls endFrame for ever.
#ifndef HOLD_CONTROL
#define HOLD_CONTROL 0
#endif

// The frames drawn before the probe stops: two seconds on NTSC, past initGame's three fields (game2d.h).
#define HOLD_FRAMES		120

// The lines the V blank erases, frame.c's ERASE_LINES: the erase area is lines 0 to 175 (EWLR/EWRR, vdp1_env_set);
// the polygon libgame2d draws first covers the rest of each list.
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
	drawText(HOLD_CONTROL ? "HOLD PROBE: CONTROL" : "HOLD PROBE", TEXT_X, TOP_Y, COLOR_YELLOW);
	drawText(text, TEXT_X, MIDDLE_Y, COLOR_WHITE);
	drawText("UNDER THE ERASE AREA", TEXT_X, BOTTOM_Y, COLOR_WHITE);
}

void
main(void)
{
	initGame();

	uint32_t frame = 0;

	while (HOLD_CONTROL || (frame < HOLD_FRAMES)) {
		frame++;
		_screen_draw(frame);
		endFrame();
	}

	// Nothing writes FBCR from here on: Janus's VBLANK-IN finds no list to commit (vdp_sync.c).
	while (true) {
	}
}
