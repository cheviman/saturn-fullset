/**
 *    Name:         text_edges.c
 *    Description:  libgame2d's text at the edges (#373): strings that run off the screen and past the VDP1's
 *                  -1024..1023 every way, with and without a camera, in the built-in font and in one with widths, and
 *                  places near the ends of int and of int16_t. features.py works out from drawScene's calls the frame
 *                  and how many commands each part of it adds, which the bars at the bottom show.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (0.2.0: with FONT_CHARACTERS, the font with widths from a cache, #1009)
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <string.h>

#include <game2d.h>
#include <draw_list.h>
#include <text.h>

#include "letters.h"

// What features.py's control disc changes: the camera a dot further, so the string it sees moves a dot.
#ifndef TOP_CAMERA_X
#define TOP_CAMERA_X 2147483547
#endif

// The ends of int, as features.py reads them from here.
#define INT_TOP 2147483647
#define INT_BOTTOM (-2147483647 - 1)
// A place that int16_t holds as another: 65,536 more than one on the screen.
#define INT16_TURN 65536

// The long strings main builds, and features.py the same: so many of a character, or of a line.
// From x 200 past 1023, and then a second line back at 200.
#define RIGHT_CHARS 140
// From x -1100, before -1024, to 252.
#define LEFT_CHARS 170
// From x 200 past 32,767: as int16_t the pen would come round to the screen again at 65,536 dots, 8,167 characters on.
#define TURN_CHARS 8200
// Lines from y 130 past 1023.
#define DOWN_LINES 140
// Lines from y -1100, before -1024, to 172.
#define UP_LINES 160
// Pairs of a wide and a narrow letter of the font with widths, from x -1100.
#define WIDE_PAIRS 100

// The dots between two letters of the font with widths (the primitives sample's).
#define LETTERS_SPACING 1

// The bars: the commands each part added, one dot high, one under the other.
#define COUNT_X 0
#define COUNT_Y 176
#define COUNT_STEP 2
#define COUNTS_MAX 24

static const text_font_t _letters_font = TEXT_FONT(letters, LETTERS, letters_widths);
static Font _letters;

static char _right[RIGHT_CHARS + sizeof("\nBACK")];
static char _left[LEFT_CHARS + 1];
static char _turn[TURN_CHARS + 1];
static char _down[(2 * DOWN_LINES) + 1];
static char _up[(2 * UP_LINES) + 1];
static char _wide[(2 * WIDE_PAIRS) + 1];

static uint16_t _counts[COUNTS_MAX];
static uint32_t _parts;
static uint16_t _last;

// The commands the list gained since the last part.
static void
countCommands(void)
{
	const uint16_t now = draw_list_count_get();

	if (_parts < COUNTS_MAX) {
		_counts[_parts] = (uint16_t)(now - _last);
	}
	_parts++;
	_last = now;
}

// One statement a line, as features.py reads it. A is down for the parts past -1024..1023, which stopped the program
// before #373.
static void
drawScene(void)
{
	clearBackground(COLOR_RGB(2, 4, 8));

	// Inside -1024..1023: a glyph that touches an edge with one dot, and one just past it.
	drawText("AB", -7, 48, COLOR_WHITE);
	countCommands();
	drawText("CD", -8, 58, COLOR_WHITE);
	countCommands();
	drawText("EF", 312, 48, COLOR_WHITE);
	countCommands();
	drawText("GH", 319, 58, COLOR_WHITE);
	countCommands();
	drawText("I", 100, -7, COLOR_WHITE);
	drawText("J", 110, -8, COLOR_WHITE);
	drawText("K", 200, 216, COLOR_WHITE);
	drawText("N", 210, 224, COLOR_WHITE);
	countCommands();
	drawTextFont(_letters, "Mia", 300, 68);
	countCommands();
	drawText("ABC\nDEF", 316, -4, COLOR_ORANGE);
	countCommands();

	// The ends of int: places whose difference with the camera's no int holds, and ones near the ends that are seen.
	beginCamera((Camera){ INT_BOTTOM, 0 });
	drawText("XYZ", INT_TOP - 20, 90, COLOR_RED);
	countCommands();
	drawText("MIN", INT_BOTTOM + 30, 90, COLOR_GREEN);
	countCommands();
	endCamera();
	beginCamera((Camera){ TOP_CAMERA_X, -5 });
	drawText("TOPMOST", INT_TOP - 60, 95, COLOR_GREEN);
	countCommands();
	endCamera();
	beginCamera((Camera){ 1, 0 });
	drawText("LOW", INT_BOTTOM, 110, COLOR_RED);
	countCommands();
	endCamera();
	// What int16_t would hold as a place on the screen.
	drawText("Q", INT16_TURN + 16, 120, COLOR_RED);
	drawText("Q", 30, INT16_TURN + 120, COLOR_RED);
	drawText("Q", 40 - INT16_TURN, 120, COLOR_RED);
	countCommands();

	if (isButtonDown(BUTTON_A)) {
		drawText(_right, 200, 8, COLOR_YELLOW);
		countCommands();
		drawText(_left, -1100, 18, COLOR_CYAN);
		countCommands();
		beginCamera((Camera){ 3000, -2000 });
		drawText(_right, 3100, -1972, COLOR_MAGENTA);
		countCommands();
		drawText(_left, 1900, -1962, COLOR_GRAY);
		countCommands();
		endCamera();
		drawText(_turn, 200, 128, COLOR_BLUE);
		countCommands();
		drawText(_down, 272, 130, COLOR_YELLOW);
		countCommands();
		drawText(_up, 288, -1100, COLOR_CYAN);
		countCommands();
		drawTextFont(_letters, _wide, -1100, 150);
		countCommands();
	}
}

// The bars of the parts' commands.
static void
drawCounts(void)
{
	for (uint32_t i = 0; (i < _parts) && (i < COUNTS_MAX); i++) {
		drawRectangle(COUNT_X, COUNT_Y + ((int)i * COUNT_STEP), _counts[i], 1, COLOR_WHITE);
	}
}

static void
_repeat(char *string, const char *part, uint32_t times)
{
	const size_t length = strlen(part);

	for (uint32_t i = 0; i < times; i++) {
		memcpy(&string[i * length], part, length);
	}
	string[times * length] = '\0';
}

void
main(void)
{
	initGame();
#ifdef FONT_CHARACTERS
	// game2d_text_cache: drawn from a cache of so many characters, the frame and the commands are the same.
	_letters = loadFontCache(&_letters_font, letters_palette, LETTERS_SPACING, FONT_CHARACTERS);
#else
	_letters = loadFont(&_letters_font, letters_palette, LETTERS_SPACING);
#endif

	_repeat(_right, "R", RIGHT_CHARS);
	strcat(_right, "\nBACK");
	_repeat(_left, "L", LEFT_CHARS);
	_repeat(_turn, "W", TURN_CHARS);
	_repeat(_down, "T\n", DOWN_LINES);
	_repeat(_up, "H\n", UP_LINES);
	_repeat(_wide, "Mi", WIDE_PAIRS);

	while (true) {
		_parts = 0;
		_last = draw_list_count_get();
		drawScene();
		drawCounts();
		endFrame();
	}
}
