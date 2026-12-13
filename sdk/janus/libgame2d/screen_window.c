/**
 *    Name:         screen_window.c
 *    Description:  libgame2d's windows (#718): the VDP2's two normal windows as a rectangle or one span a line,
 *                  over liblayer2d's window.h, the line tables kept in VRAM libgame2d keeps and written in the blank
 *                  where the frame's registers are committed, so a window changes with the sprites.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2), chapter 8 (pp. 179-197).
 */

#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include <vdp.h>

#include "../liblayer2d/window.h"

#include "game2d-internal.h"

// libgame2d's windows are liblayer2d's W0 and W1, in the same order.
static_assert((SCREEN_WINDOW_0 == (int)WINDOW_W0) && (SCREEN_WINDOW_1 == (int)WINDOW_W1), "the windows' order");

// A line window's table: two words a line, its start and end dot (Figure 8.4, p. 185), room for every display line.
#define WINDOW_TABLE_WORDS	(2 * GAME_HEIGHT)

// Each window's line table in the VDP2's form as setWindowLines left it this frame, and FRAME_SYNC_FIELD's of the
// frame before (setFrameSync), with where it goes in VRAM and its lines; 0 lines is a rectangle, no table.
static uint16_t _table[GAME_WINDOWS][WINDOW_TABLE_WORDS];
static uint16_t _table_shown[GAME_WINDOWS][WINDOW_TABLE_WORDS];
static vdp2_vram_t _vram[GAME_WINDOWS];
static vdp2_vram_t _vram_shown[GAME_WINDOWS];
static uint16_t _rows[GAME_WINDOWS];
static uint16_t _rows_shown[GAME_WINDOWS];

// The VBLANK-IN's (frame.c): the line tables of the frame whose registers were just committed, written by the CPU
// in the vertical blank.
static void
_windows_write(bool shown)
{
	for (uint32_t w = 0; w < GAME_WINDOWS; w++) {
		const uint16_t rows = shown ? _rows_shown[w] : _rows[w];
		const uint16_t *table = shown ? _table_shown[w] : _table[w];
		volatile uint16_t * const vram = (volatile uint16_t *)(shown ? _vram_shown[w] : _vram[w]);

		for (uint32_t i = 0; i < (2U * rows); i++) {
			vram[i] = table[i];
		}
	}
}

// FRAME_SYNC_FIELD's, after the commit: this frame's tables are the next commit's.
static void
_windows_keep(void)
{
	memcpy(_table_shown, _table, sizeof(_table));
	memcpy(_vram_shown, _vram, sizeof(_vram));
	memcpy(_rows_shown, _rows, sizeof(_rows));
}

static void
_window_check(ScreenWindow window)
{
	assert(((window == SCREEN_WINDOW_0) || (window == SCREEN_WINDOW_1)) && "window: SCREEN_WINDOW_0 or SCREEN_WINDOW_1");
	(void)window;
}

void
setWindow(ScreenWindow window, int x, int y, int width, int height)
{
	GAME2D_READY("setWindow");
	_window_check(window);
	assert((width >= 1) && (height >= 1) && (x >= 0) && (y >= 0) && (x + width <= GAME_WIDTH) &&
	    (y + height <= GAME_HEIGHT) && "setWindow: a rectangle on the screen, a dot or more each way");

	window_rect_set((window_t)window, (int16_t)x, (int16_t)y, (int16_t)(x + width - 1), (int16_t)(y + height - 1));
	_rows[window] = 0;
}

void
setWindowLines(ScreenWindow window, int y, int count, const WindowSpan *spans)
{
	GAME2D_READY("setWindowLines");
	_window_check(window);
	assert((spans != NULL) && (count >= 1) && (y >= 0) && (y + count <= GAME_HEIGHT) &&
	    "setWindowLines: lines y to y + count - 1 on the screen, one or more");

	window_span_t lines[GAME_HEIGHT];

	for (int i = 0; i < count; i++) {
		assert((spans[i].width >= 1) && (spans[i].x >= 0) && (spans[i].x + spans[i].width <= GAME_WIDTH) &&
		    "setWindowLines: a span on the screen, a dot or more");
		lines[i].x0 = (int16_t)spans[i].x;
		lines[i].x1 = (int16_t)(spans[i].x + spans[i].width - 1);
	}

	// The VDP2 reads a line table from the display's line 0 (window_lines_set): line y's entry is 4 * y bytes in.
	const vdp2_vram_t vram = GAME_WINDOW_TABLE_VRAM(window) + ((vdp2_vram_t)y * GAME_WINDOW_LINE_BYTES);

	__game2d_tables_reserve();
	window_lines_set((window_t)window, vram, _table[window], lines, (int16_t)y, (uint16_t)count);
	_vram[window] = vram;
	_rows[window] = (uint16_t)count;
	__game2d.windows_write = _windows_write;
	__game2d.windows_keep = _windows_keep;
}
