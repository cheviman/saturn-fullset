/**
 *    Name:         corners.h
 *    Description:  A four-corner VDP1 command's corners (#484, #526): where they are in its table, which are inside
 *                  a rectangle, and how the command can start at another corner and draw the same, from ST-013-R3,
 *                  as pure functions of a table's words.
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     18-12-2026 (0.1.1: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The hardware's rules alone: which corner a program puts first is the program's (libsgl's list.c has SGL's,
 *    spec/sgl/sprite.md). Nothing here keeps state or writes VDP1. Only <stdint.h> and <stdbool.h> are included,
 *    so the PC builds it too (sdk/tests/sgl_list.py compiles libsgl's list module against it).
 */

#ifndef _JANUS_VDP1_CORNERS_H_
#define _JANUS_VDP1_CORNERS_H_

/// @file
/// @brief Pure functions on a VDP1 four-corner command's table: corner coordinates, inside-rectangle
/// test,
/// corner swap, and starting the command at another corner with the same picture.

#include <stdbool.h>
#include <stdint.h>

/// @defgroup VDP1_CORNERS VDP1 four-corner commands' corners
/// @{

/// A command table's words: CMDCTRL at +00H, and the corners' x and y from +0CH, A, B, C and D in turn, each a word
/// (ST-013-R3 7.6, Distorted Sprite Draw Command, p.124; the polygon's table has them in the same place, 7.7).
#define VDP1_CORNERS_COUNT		4
/// @brief Word index 0 in the command table: CMDCTRL.
#define VDP1_CORNERS_CTRL_WORD		0
/// @brief Word index 6 in the command table: corner A's x (+0CH).
#define VDP1_CORNERS_XA_WORD		6	/* +0CH */
/// @brief Words per corner in the command table: x and y.
#define VDP1_CORNERS_WORDS		2	/* a corner's x and y */

/// CMDCTRL's Dir, the character read direction: bit 4 reverses it across, bit 5 down (ST-013-R3 chapter 6, Character
/// Read Direction, Figure 6.4, p.77; 7.6, CMDCTRL).
#define VDP1_CORNERS_DIR_ACROSS		0x0010
/// @brief CMDCTRL bit 5: reverses the character read direction down.
#define VDP1_CORNERS_DIR_DOWN		0x0020

/// The corner numbers: A, B, C, D.
#define VDP1_CORNERS_A			0
/// @brief Corner number 1: B.
#define VDP1_CORNERS_B			1
/// @brief Corner number 2: C.
#define VDP1_CORNERS_C			2
/// @brief Corner number 3: D.
#define VDP1_CORNERS_D			3

/// Corner k's x, as the signed word the table holds (its y is the next word).
/// @param table  The command table's words.
/// @param k    Corner number (0-3).
/// @return Corner k's x as a signed 16-bit value.
///
/// ### Example
/// @code{.c}
/// extern const uint16_t table[]; // a command table's words
/// int32_t x = vdp1_corners_x(table, VDP1_CORNERS_C);
/// @endcode
static inline int32_t
vdp1_corners_x(const uint16_t *table, uint32_t k)
{
	return (int16_t)table[VDP1_CORNERS_XA_WORD + k * VDP1_CORNERS_WORDS];
}

/// @brief Returns corner k's y from the command table as a signed 16-bit value.
/// @param table  The command table's words.
/// @param k      Corner number (0-3).
/// @return Corner k's y as a signed 16-bit value.
///
/// ### Example
/// @code{.c}
/// uint16_t table[14] = {0};
/// int32_t y = vdp1_corners_y(table, VDP1_CORNERS_A);
/// @endcode
static inline int32_t
vdp1_corners_y(const uint16_t *table, uint32_t k)
{
	return (int16_t)table[VDP1_CORNERS_XA_WORD + k * VDP1_CORNERS_WORDS + 1];
}

/// Whether a point is inside a rectangle, its edges included.
/// @param x      Point's x coordinate.
/// @param y      Point's y coordinate.
/// @param left   Left edge of the rectangle.
/// @param top    Top edge of the rectangle.
/// @param right  Right edge of the rectangle.
/// @param bottom Bottom edge of the rectangle.
/// @return true when the point is inside the rectangle, edges included.
///
/// ### Example
/// @code{.c}
/// bool inside = vdp1_corners_inside(100, 120, 0, 0, 319, 223); // in a 320 by 224 screen
/// @endcode
static inline bool
vdp1_corners_inside(int32_t x, int32_t y, int32_t left, int32_t top, int32_t right, int32_t bottom)
{
	return (x >= left) && (x <= right) && (y >= top) && (y <= bottom);
}

/// @brief Swaps the x and y words of two corners in the command table.
/// @param table  The command table's words.
/// @param a      First corner number to swap.
/// @param b      Second corner number to swap.
///
/// ### Example
/// @code{.c}
/// uint16_t table[14] = {0};
/// vdp1_corners_swap(table, VDP1_CORNERS_A, VDP1_CORNERS_B);
/// @endcode
static inline void
vdp1_corners_swap(uint16_t *table, uint32_t a, uint32_t b)
{
	for (uint32_t k = 0; k < VDP1_CORNERS_WORDS; k++) {
		const uint32_t wa = VDP1_CORNERS_XA_WORD + a * VDP1_CORNERS_WORDS + k;
		const uint32_t wb = VDP1_CORNERS_XA_WORD + b * VDP1_CORNERS_WORDS + k;
		const uint16_t word = table[wa];

		table[wa] = table[wb];
		table[wb] = word;
	}
}

/// The command started at corner first draws what it drew: the corners change places, B with A for a corner
/// across (B first: B A D C), D with A for one down (D first: D C B A), both for C (C D A B), and Dir turns over
/// with each, since "the inversions cancel each other out" (ST-013-R3 7.6, p.124: Dir and the order of the
/// vertices both invert the character).
/// @param table  The command table's words, modified in place.
/// @param first  The corner to start at: VDP1_CORNERS_A, B, C, or D.
///
/// ### Example
/// @code{.c}
/// extern uint16_t table[]; // a command table's words
/// vdp1_corners_start_at(table, VDP1_CORNERS_C); // C D A B, Dir turned over both ways
/// @endcode
static inline void
vdp1_corners_start_at(uint16_t *table, uint32_t first)
{
	if ((first == VDP1_CORNERS_B) || (first == VDP1_CORNERS_C)) {
		vdp1_corners_swap(table, VDP1_CORNERS_A, VDP1_CORNERS_B);
		vdp1_corners_swap(table, VDP1_CORNERS_D, VDP1_CORNERS_C);
		table[VDP1_CORNERS_CTRL_WORD] ^= VDP1_CORNERS_DIR_ACROSS;
	}
	if ((first == VDP1_CORNERS_C) || (first == VDP1_CORNERS_D)) {
		vdp1_corners_swap(table, VDP1_CORNERS_A, VDP1_CORNERS_D);
		vdp1_corners_swap(table, VDP1_CORNERS_B, VDP1_CORNERS_C);
		table[VDP1_CORNERS_CTRL_WORD] ^= VDP1_CORNERS_DIR_DOWN;
	}
}

/// @}

#endif /* !_JANUS_VDP1_CORNERS_H_ */
