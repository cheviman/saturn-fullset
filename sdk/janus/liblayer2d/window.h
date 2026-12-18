/**
 *    Name:         window.h
 *    Description:  Windows (#127): the VDP2's two normal windows, W0 and W1, each a rectangle or one span a line
 *                  (the line window), the sprite window (the sprites whose MSB is set, drawn as a mask), and
 *                  which of them each scroll screen and the sprite layer is hidden by: inside or outside each
 *                  one, the areas joined by OR or AND. Janus had only the registers (vdp2/map.h).
 *    Version:      0.1.3
 *    Created:      23-11-2026
 *    Modified:     18-12-2026 (0.1.3: an example for every function, #44);
 *                  16-12-2026 (0.1.2: a refused line table stays pending, #823);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  24-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2), chapter 8 (pp. 179-197); each names its page.
 *    Coordinates are the display's dots and lines in the display mode set (vdp2_tvmd_display_res_set), start
 *    and end both inside. NBG0 hidden inside a rectangle:
 *
 *        window_rect_set(WINDOW_W0, 40, 30, 119, 89);
 *        const window_use_t use = { .w0 = true, .w0_area = WINDOW_AREA_INSIDE };
 *        window_screen_set(WINDOW_SCREEN_NBG0, &use);
 *        vdp2_sync();
 */

/**
 * @file
 * @brief Windows (#127): the VDP2's two normal windows, W0 and W1, each a rectangle or one span a line (the line
 * window), the sprite window (the sprites whose MSB is set, drawn as a mask), and which of them each scroll screen and
 * the sprite layer is hidden by: inside or outside each one, the areas joined by OR or AND. Janus had only the
 * registers (vdp2/map.h).
 */

#ifndef _LAYER2D_WINDOW_H_
#define _LAYER2D_WINDOW_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp2/vram.h>

__BEGIN_DECLS

/** A VDP2 normal window: W0 or W1, each a rectangle or a line window. */
typedef enum window {
	/** Normal window 0. */
	WINDOW_W0,
	/** Normal window 1. */
	WINDOW_W1,
	/** The number of normal windows. */
	WINDOW_COUNT
} window_t;

/// The screens with a transparent process window (WCTLA to WCTLC, p. 193): each has a byte of its own; and the
/// rotation parameter window (WCTLD, #124).
typedef enum window_screen {
	/** NBG0's window control byte, one of the transparent process window's bytes WCTLA to WCTLC (p. 193). */
	WINDOW_SCREEN_NBG0,
	/** NBG1's window control byte, one of the transparent process window's bytes WCTLA to WCTLC (p. 193). */
	WINDOW_SCREEN_NBG1,
	/** NBG2's window control byte, one of the transparent process window's bytes WCTLA to WCTLC (p. 193). */
	WINDOW_SCREEN_NBG2,
	/** NBG3's window control byte, one of the transparent process window's bytes WCTLA to WCTLC (p. 193). */
	WINDOW_SCREEN_NBG3,
	/** RBG0's window control byte, one of the transparent process window's bytes WCTLA to WCTLC (p. 193). */
	WINDOW_SCREEN_RBG0,
	/**
	 * The sprite layer's window control byte, one of the transparent process window's bytes WCTLA to WCTLC (p.
	 * 193).
	 */
	WINDOW_SCREEN_SPRITE,
	/// Not a screen: the rotation parameter window (WCTLD's lower byte, p. 193), where RBG0 in rotation parameter
	/// mode 3 shows parameter B's image (rotation_plane.h); W0 and W1 only, no sprite window (RPW0E to RPLOG, p.
	/// 193).
	WINDOW_SCREEN_ROTATION,
	/// How many window_screen_t values there are; not one of them.
	WINDOW_SCREEN_COUNT
} window_screen_t;

/// Which side of a window is its area (xxW0A, xxW1A, xxSWA, pp. 195-197: 0 the inside, 1 the outside). For a
/// transparent process window the area is where the screen is hidden.
typedef enum window_area {
	/** The window's area is where the screen is hidden inside the window's rectangle or lines. */
	WINDOW_AREA_INSIDE = 0,
	/** The window's area is where the screen is hidden outside the window's rectangle or lines. */
	WINDOW_AREA_OUTSIDE = 1
} window_area_t;

/// How the areas of the windows a screen uses are joined (xxLOG, p. 193): OR hides the screen in any of them,
/// AND only where they all are.
typedef enum window_logic {
	/** Hides the screen in any of the windows it uses. */
	WINDOW_LOGIC_OR = 0,
	/** Hides the screen only where all the windows it uses overlap. */
	WINDOW_LOGIC_AND = 1
} window_logic_t;

/// What hides one screen.
typedef struct window_use {
	/** Whether window W0 is one of the windows this screen uses. */
	bool w0;
	/** Whether window W1 is one of the windows this screen uses. */
	bool w1;
	/** Whether the sprite window is one of the windows this screen uses. */
	bool sprite;
	/** Which side of W0 is its area (inside or outside). */
	window_area_t w0_area;
	/** Which side of W1 is its area (inside or outside). */
	window_area_t w1_area;
	/** Which side of the sprite window is its area (inside or outside). */
	window_area_t sprite_area;
	/** How the areas of the windows are joined: OR hides in any, AND only where all are. */
	window_logic_t logic;
} window_use_t;

/// One line of a line window: its first and last dot.
typedef struct window_span {
	/** The first dot of the span, in display dots. */
	int16_t x0;
	/** The last dot of the span, in display dots. */
	int16_t x1;
} window_span_t;

/// A rectangle, the corners included: (x0, y0) the upper left, (x1, y1) the lower right. Turns the window's line
/// table off.
///
/// @param window W0 or W1, the window to set.
/// @param x0 The upper left corner's x, in display dots.
/// @param y0 The upper left corner's y, in display dots.
/// @param x1 The lower right corner's x, in display dots.
/// @param y1 The lower right corner's y, in display dots.
///
/// ### Example
/// @code{.c}
/// window_rect_set(WINDOW_W0, 40, 30, 119, 89);
/// @endcode
void window_rect_set(window_t window, int16_t x0, int16_t y0, int16_t x1, int16_t y1);

/// A line window over lines y0 to y0 + count - 1: spans[i] is line y0 + i's. The table is written in the VDP2's
/// form into table (2 * count words, the program's, kept until window_lines_sync has sent it) and goes to VRAM at
/// vram, a multiple of 4, with window_lines_sync. The VDP2 reads the table from the display's line 0 (Figure 8.4,
/// p. 185), so its lead address is vram - 4 * y0, which must still be in VRAM.
///
/// @param window W0 or W1, the window to set.
/// @param vram Where the table goes in VRAM, a multiple of 4.
/// @param table The program's buffer for the line table, 2 * count words.
/// @param spans Each line's horizontal span, spans[i] for line y0 + i.
/// @param y0 The first line of the window, on the display.
/// @param count How many lines the table holds.
///
/// ### Example
/// @code{.c}
/// static uint16_t table[2 * 2]; // two words a line, kept until it is sent
/// static const window_span_t spans[2] = { { 0, 15 }, { 16, 31 } };
/// extern const vdp2_vram_t place; // the table's place in VRAM, a multiple of 4
/// window_lines_set(WINDOW_W0, place, table, spans, 0, 2);
/// window_lines_sync();
/// @endcode
void window_lines_set(window_t window, vdp2_vram_t vram, uint16_t *table, const window_span_t *spans, int16_t y0,
    uint16_t count);

/// Queues the line tables set since the last call on Janus's VBLANK-IN DMA queue. A table the queue has no room
/// for stays pending, and the next call queues it (#823).
///
/// ### Example
/// @code{.c}
/// window_lines_sync();
/// @endcode
void window_lines_sync(void);

/// Which windows hide screen; NULL, or a use with no window, shows it whole (the screen's byte at 0).
///
/// @param screen Which screen to mask: NBG0-NBG3, RBG0, the sprite or the rotation parameter window.
/// @param use Which windows apply and how they combine, or NULL to show the screen whole.
///
/// ### Example
/// @code{.c}
/// const window_use_t use = {
/// 	.w0 = true, .w0_area = WINDOW_AREA_INSIDE,
/// 	.logic = WINDOW_LOGIC_OR
/// };
/// window_screen_set(WINDOW_SCREEN_NBG0, &use);
/// @endcode
void window_screen_set(window_screen_t screen, const window_use_t *use);

/// The sprite window on or off (SPCTL SPWINEN, p. 188). It is obtained only when the sprite data is all palette
/// (SPCLMD 0) and the sprite type is 2 to 7 (p. 187): SPCTL must already say so, and since Janus's vdp1_env_set
/// rewrites SPCTL's bits 5-0, SPWINEN among them, this goes after it. Each sprite dot with its MSB
/// (SD) set is inside the window; to keep a mask dot from showing, give it a priority number of 0, read as
/// transparent (p. 224).
///
/// @param on true to enable the sprite window, false to disable it.
///
/// ### Example
/// @code{.c}
/// // vdp1_env_set must already have set SPCLMD 0 and a sprite type 2 to 7
/// window_sprite_mask_set(true);
/// @endcode
void window_sprite_mask_set(bool on);

__END_DECLS

#endif /* !_LAYER2D_WINDOW_H_ */
