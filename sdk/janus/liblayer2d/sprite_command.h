/**
 *    Name:         sprite_command.h
 *    Description:  A sprite's command table words from what the program gives (#587, #484): its character from an
 *                  entry of the program's texture table, a 16.16 position's dot, a scaled size, a four-corner, a
 *                  scaled and a turned sprite's words, and the limits a corner must be inside, each a pure function
 *                  of the words, stated by its arithmetic and ST-013-R3. Only <stdbool.h>, <stdint.h>,
 *                  vdp1/corners.h and sprite_turn_fine.h (plain C, both) are included, so a program, or a test on
 *                  any machine, can compile it alone.
 *    Version:      0.1.2
 *    Created:      09-12-2026
 *    Modified:     18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The words are a command table's, in VDP1 VRAM's order: the 15 the VDP1 reads, +00H to +1CH (ST-013-R3 3.1,
 *    p. 24: a table is 1EH bytes on a 20H boundary; chapter 6, p. 69). A call writes only the words it names, so
 *    a command built in an entry draw_list_work gave keeps what the entry held in the others (draw_list_work.h).
 *    Nothing here keeps state, writes VDP1 or takes an entry: the program takes the entry (draw_list_work_take)
 *    and checks the limits first.
 *
 *    The units. A position, a corner and a scale are 16.16 (fix16_t's: 1/65536 of a dot, SPRITE_TURN_FINE_SHIFT);
 *    a turned corner is sprite_turn_fine.h's, the same unit in 64 bits. Positions and corners are from the
 *    window's local coordinates (ST-013-R3 7.3, p. 117: the VDP1 adds them to every vertex).
 *
 *    A position's dot. A dot n covers [n, n + 1), so the dot a 16.16 position p falls in is floor(p / 2^16); the
 *    word is its low 16 bits, the two's complement a coordinate field holds (6.7, p. 105). A turned corner's dot
 *    is sprite_turn_fine_dot's, by its corners' rule.
 *
 *    A scaled size. A scaled sprite from a zoom point draws XB + 1 dots across, from its left side to its right
 *    side, both drawn (6.1, Figure 6.2, p. 75: the left zoom point's left side is XA, its right side XA + XB), so
 *    its display width XB is the dots drawn less one. A texture of size dots at a scale s draws size times |s|
 *    dots, rounded down: XB = floor(size * |s| / 2^16) - 1. With less than one dot, XB is 0, one dot: the display
 *    width is never below zero (p. 74). The sign of the scale is the program's mirror (below). //? A width past
 *    what the field holds isn't measured: the word is the low 16 bits.
 *
 *    The limits. A window's dots are left to right and top to bottom, edges included (a user clip, 7.2,
 *    p. 112); as an area of the screen it runs from the first dot's near edge, left, to the last dot's far edge,
 *    right + 1. From the local coordinates, widened by a margin the program gives on each side, a point (x, y)
 *    in 16.16 is inside when
 *
 *        (left - local_x - margin_x) * 2^16 <= x <= (right + 1 - local_x + margin_x) * 2^16
 *        (top - local_y - margin_y) * 2^16  <= y <= (bottom + 1 - local_y + margin_y) * 2^16
 *
 *    both ends included, worked out in 64 bits so no edge or margin overflows. The margin is how far past the
 *    window the program lets a corner go before it leaves the sprite out (a corner further out than the VDP1's
 *    range, 6.7, p. 105, would draw elsewhere).
 *
 *    CMDCTRL (6.1, p. 70) holds END (bit 15), JP (14-12), ZP (11-8), Dir (5-4) and Comm (3-0). A sprite's ctrl
 *    (sprite_command_look_t) is the word of its four-corner form: its Comm, 0010B for a distorted sprite (6.1,
 *    Table 6.1, p. 71), its Dir, and in ZP its zoom point, which the scaled and the turned forms use:
 *
 *    - A zoom point's code (Figure 6.1, p. 73): bits 1-0 its column (1 left, 2 middle, 3 right), bits 3-2 its row
 *      (1 top, 2 middle, 3 bottom). The nine with both from 1 to 3 are the zoom points; 0 is the scaled sprite's
 *      two-point form (7.5, p. 120), and with the others "drawing cannot be guaranteed" (p. 73). Where a code
 *      isn't one of the nine, the forms take the one the program gives in its place (otherwise).
 *    - The four-corner sprite: CMDCTRL is the ctrl as it is: the program chooses its command, a distorted sprite,
 *      a polygon or a polyline (7.6 to 7.8, pp. 124-128, the corners in the same words).
 *    - The scaled sprite from a zoom point (7.5, p. 122): the ctrl's low byte with Comm 0001B, the scaled sprite
 *      (Table 6.1), ZP the zoom point, END and JP 0 (the next table in the list, 6.1, Jump Mode, p. 72); Dir
 *      turned over across for a negative scale across and down for a negative scale down: a negative scale
 *      mirrors the character, as reading it the other way does (Character Read Direction, Figure 6.4, p. 77).
 *    - The turned sprite: the ctrl's low byte, its command and Dir as they are, ZP the zoom point, END and JP 0.
 *
 *    The corner a turned sprite starts at. sprite_turn_fine gives the corners A, B, C and D as the character's
 *    upper left, upper right, lower right and lower left. The command can start at any of them and draw the
 *    same (vdp1_corners_start_at: the order of the vertices and Dir both invert the character, 7.6, p. 124), so
 *    which one goes first is the program's (sprite_command_start_t): A, or the corner on the zoom point's side,
 *    B for a zoom point on the right, D for one at the bottom, C for both. What it changes is only which
 *    corner a later rule looks at first (draw_list_work_corners_start).
 */

/**
 * @file
 * @brief A sprite's command table words from what the program gives (#587, #484): its character from an entry of the
 * program's texture table, a 16.16 position's dot, a scaled size, a four-corner, a scaled and a turned sprite's words,
 * and the limits a corner must be inside, each a pure function of the words, stated by its arithmetic and ST-013-R3.
 * Only <stdbool.h>, <stdint.h>, vdp1/corners.h and sprite_turn_fine.h (plain C, both) are included, so a program, or a
 * test on any machine, can compile it alone.
 */

#ifndef _LAYER2D_SPRITE_COMMAND_H_
#define _LAYER2D_SPRITE_COMMAND_H_

#include <stdbool.h>
#include <stdint.h>

#include <vdp1/corners.h>

#include "sprite_turn_fine.h"

#ifdef __cplusplus
extern "C" {
#endif

// A command table's words but the corners' (vdp1/corners.h has CMDCTRL's and CMDXA's): +02H to +0AH, +1CH
// (ST-013-R3 6.2 to 6.6, pp. 78-104; 6.8, p. 106).
#define SPRITE_COMMAND_LINK_WORD	1	/**< CMDLINK, 6.2, p. 78 */
#define SPRITE_COMMAND_PMOD_WORD	2	/**< CMDPMOD, 6.3, p. 79 */
#define SPRITE_COMMAND_COLR_WORD	3	/**< CMDCOLR, 6.4, p. 98 */
#define SPRITE_COMMAND_SRCA_WORD	4	/**< CMDSRCA, 6.5, p. 103 */
#define SPRITE_COMMAND_SIZE_WORD	5	/**< CMDSIZE, 6.6, p. 104 */
#define SPRITE_COMMAND_XB_WORD		8	/**< CMDXB: a scaled sprite's display width, 7.5, p. 122 */
#define SPRITE_COMMAND_YB_WORD		9	/**< CMDYB: a scaled sprite's display height, 7.5, p. 122 */
#define SPRITE_COMMAND_GRDA_WORD	14	/**< CMDGRDA, 6.8, p. 106 */
/// A corner's y, the word after its x (CMDXA then CMDYA, 6.7, p. 105), and in an array of corners in their words.
#define SPRITE_COMMAND_Y		1
/// The words the VDP1 reads of a table: its first 1EH bytes (3.1, p. 24).
#define SPRITE_COMMAND_READ_WORDS	15

// CMDCTRL's fields (6.1, p. 70).
#define SPRITE_COMMAND_COMM_MASK	0x000F	/**< Comm, bits 3-0 (Table 6.1, p. 71) */
#define SPRITE_COMMAND_COMM_SCALED	0x0001	/**< 0001B: the scaled sprite */
#define SPRITE_COMMAND_LOW_BYTE		0x00FF	/**< Comm, Dir and bits 7-6: what the forms keep of a sprite's ctrl */
#define SPRITE_COMMAND_ZP_SHIFT		8	/**< ZP, bits 11-8 (Figure 6.1, p. 73) */
#define SPRITE_COMMAND_ZP_MASK		0x0F00	/**< ZP, bits 11-8 */

/// A zoom point's code (Figure 6.1, p. 73): bits 1-0 its column and 3-2 its row, each 1 near, 2 middle, 3 far.
#define SPRITE_COMMAND_ZOOM_CODE_MASK	0xF
/** Bits 1-0 of a zoom point's code: its column, 1 left, 2 middle, 3 right, 0 not a zoom point. */
#define SPRITE_COMMAND_ZOOM_PLACE_MASK	0x3
/** How far to shift a zoom point's code to get its row, bits 3-2. */
#define SPRITE_COMMAND_ZOOM_ROW_SHIFT	2
/** The far place in a zoom point's code: column or row 3, right or bottom. */
#define SPRITE_COMMAND_ZOOM_FAR		3
/// The center, AH: column and row 2.
#define SPRITE_COMMAND_ZOOM_CENTER	0xA

/// The program's type for these may lay the same words out under its own names (libsgl's TEXTURE and SPR_ATTR
/// do): read through may_alias, so the compiler doesn't take the two for different memory (GCC and Clang).
#define SPRITE_COMMAND_MAY_ALIAS	__attribute__((__may_alias__))

/// An entry of the program's texture table: a character in VDP1 VRAM.
typedef struct sprite_command_texture {
	/// Its size in dots: across, a multiple of 8 (CMDSIZE holds width / 8, 6.6, p. 104), and down.
	uint16_t width;
	/** The texture's height in dots. */
	uint16_t height;
	/// CMDSRCA: the character's VDP1 VRAM address / 8 (6.5, p. 103).
	uint16_t address;
	/// CMDSIZE: width / 8 in bits 13-8, height in bits 7-0 (6.6, p. 104).
	uint16_t size;
} SPRITE_COMMAND_MAY_ALIAS sprite_command_texture_t;

/// What a sprite is drawn with.
typedef struct sprite_command_look {
	/// Its texture: an entry's number in the program's table.
	uint16_t texture;
	/// CMDPMOD (6.3, p. 79), CMDCOLR (6.4, p. 98) and CMDGRDA (6.8, p. 106), as they are.
	uint16_t draw_mode;
	/** CMDCOLR (6.4, p. 98), as the program gives it. */
	uint16_t color;
	/** CMDGRDA (6.8, p. 106), as the program gives it. */
	uint16_t gouraud;
	/// The four-corner form's CMDCTRL, with the zoom point in ZP (above).
	uint16_t ctrl;
} SPRITE_COMMAND_MAY_ALIAS sprite_command_look_t;

/// Where a scaled sprite is drawn.
typedef struct sprite_command_place {
	/// The zoom point's position, 16.16 from the local coordinates.
	int32_t x;
	/** The zoom point's y position, 16.16 from the local coordinates. */
	int32_t y;
	/// The scales across and down, 16.16 (1.0 the texture's own size); a negative one mirrors.
	int32_t scale_x;
	/** The scale down, 16.16 (1.0 the texture's own size); a negative one mirrors. */
	int32_t scale_y;
} sprite_command_place_t;

/// The limits a corner must be inside (above).
typedef struct sprite_command_limits {
	/// The window's first and last dots across and down, in the frame buffer's coordinates (7.2, p. 112).
	int16_t left;
	/** The window's first dot down, in the frame buffer's coordinates (7.2, p. 112). */
	int16_t top;
	/** The window's last dot across, in the frame buffer's coordinates (7.2, p. 112). */
	int16_t right;
	/** The window's last dot down, in the frame buffer's coordinates (7.2, p. 112). */
	int16_t bottom;
	/// Its local coordinates (7.3, p. 116), which positions and corners are from.
	int16_t local_x;
	/** The window's local y coordinate (7.3, p. 116), which positions and corners are from. */
	int16_t local_y;
	/// How many dots past the window's edges a corner may be, across and down.
	uint16_t margin_x;
	/**
	 * How many dots past the window's edges a corner may be, down, before it leaves the sprite out; the check
	 * applies it to both the top and bottom edges.
	 */
	uint16_t margin_y;
} sprite_command_limits_t;

/// The corner a turned sprite's command starts at (above).
typedef enum sprite_command_start {
	/// A, the character's upper left (the default).
	SPRITE_COMMAND_START_A = 0,
	/// The corner on the zoom point's side: B on the right, D at the bottom, C at both, A for the others.
	SPRITE_COMMAND_START_ZOOM_SIDE = 1
} sprite_command_start_t;

/// A 16.16 position's dot, as a coordinate field's word: floor(position / 2^16), its low 16 bits.
///
/// @param position The 16.16 position to take the dot of.
/// @return The dot: floor(position / 2^16), its low 16 bits.
///
/// ### Example
/// @code{.c}
/// uint16_t dot = sprite_command_dot(FIX16(100.75)); // 100
/// @endcode
static inline uint16_t
sprite_command_dot(int32_t position)
{
	return (uint16_t)((uint32_t)position >> SPRITE_TURN_FINE_SHIFT);
}

/// Whether code is one of the nine zoom points: its column and its row each 1, 2 or 3.
///
/// @param code The zoom point code to test.
/// @return true when code is one of the nine zoom points: its column and its row each 1, 2 or 3.
///
/// ### Example
/// @code{.c}
/// uint32_t code = SPRITE_COMMAND_ZOOM_CENTER; // AH: column and row 2
/// bool valid = sprite_command_zoom_point_valid(code);
/// @endcode
static inline bool
sprite_command_zoom_point_valid(uint32_t code)
{
	const uint32_t column = code & SPRITE_COMMAND_ZOOM_PLACE_MASK;
	const uint32_t row = (code >> SPRITE_COMMAND_ZOOM_ROW_SHIFT) & SPRITE_COMMAND_ZOOM_PLACE_MASK;

	return (code <= SPRITE_COMMAND_ZOOM_CODE_MASK) && (column != 0) && (row != 0);
}

/// The zoom point ctrl's ZP names, or otherwise where it isn't one of the nine.
///
/// @param ctrl The ctrl whose ZP names the zoom point.
/// @param otherwise The value to return when ZP is not one of the nine.
/// @return The zoom point ZP names, or otherwise.
///
/// ### Example
/// @code{.c}
/// extern const uint16_t ctrl; // a command's CMDCTRL
/// uint32_t zoom_point = sprite_command_zoom_point(ctrl, SPRITE_COMMAND_ZOOM_CENTER);
/// @endcode
static inline uint32_t
sprite_command_zoom_point(uint16_t ctrl, uint32_t otherwise)
{
	const uint32_t code = (ctrl & SPRITE_COMMAND_ZP_MASK) >> SPRITE_COMMAND_ZP_SHIFT;

	return sprite_command_zoom_point_valid(code) ? code : otherwise;
}

/// Whether a 16.16 point is inside the limits (above), both ends included.
///
/// @param limits The limits to test against.
/// @param x The point's x, 16.16.
/// @param y The point's y, 16.16.
/// @return true when the point is inside the limits, both ends included.
///
/// ### Example
/// @code{.c}
/// sprite_command_limits_t limits = {0, 0, 319, 223, 0, 0, 16, 16};
/// int64_t x = 160 * (INT64_C(1) << SPRITE_TURN_FINE_SHIFT);
/// int64_t y = 112 * (INT64_C(1) << SPRITE_TURN_FINE_SHIFT);
/// bool ok = sprite_command_inside(&limits, x, y);
/// @endcode
static inline bool
sprite_command_inside(const sprite_command_limits_t *limits, int64_t x, int64_t y)
{
	const int64_t first_x = (int64_t)limits->left - limits->local_x - limits->margin_x;
	const int64_t last_x = (int64_t)limits->right + 1 - limits->local_x + limits->margin_x;
	const int64_t first_y = (int64_t)limits->top - limits->local_y - limits->margin_y;
	const int64_t last_y = (int64_t)limits->bottom + 1 - limits->local_y + limits->margin_y;

	return (x >= first_x * (INT64_C(1) << SPRITE_TURN_FINE_SHIFT))
	    && (x <= last_x * (INT64_C(1) << SPRITE_TURN_FINE_SHIFT))
	    && (y >= first_y * (INT64_C(1) << SPRITE_TURN_FINE_SHIFT))
	    && (y <= last_y * (INT64_C(1) << SPRITE_TURN_FINE_SHIFT));
}

/// Whether the four corners are inside the limits: corners is A, B, C and D's x and y in turn, 16.16.
///
/// @param limits The limits to test against.
/// @param corners A, B, C and D's x and y in turn, 16.16.
/// @return true when all four corners are inside the limits.
///
/// ### Example
/// @code{.c}
/// sprite_command_limits_t limits = {0, 0, 319, 223, 0, 0, 16, 16};
/// int32_t corners[8] = {
/// 	0, 0, 63 << SPRITE_TURN_FINE_SHIFT, 0,
/// 	63 << SPRITE_TURN_FINE_SHIFT, 31 << SPRITE_TURN_FINE_SHIFT, 0, 31 << SPRITE_TURN_FINE_SHIFT
/// };
/// bool ok = sprite_command_corners_inside(&limits, corners);
/// @endcode
bool sprite_command_corners_inside(const sprite_command_limits_t *limits, const int32_t *corners);

/// The same for four turned corners (sprite_turn_fine_corners's).
///
/// @param limits The limits to test against.
/// @param corners The four turned corners.
/// @return true when all four turned corners are inside the limits.
///
/// ### Example
/// @code{.c}
/// extern const sprite_turn_fine_t turn; // the program's turn
/// sprite_command_limits_t limits = { 0, 0, 319, 223, 0, 0, 16, 16 };
/// sprite_turn_fine_corner_t corners[VDP1_CORNERS_COUNT];
/// fix16_t sine, cosine;
/// fix16_sincos(DEG2ANGLE(30), &sine, &cosine);
/// sprite_turn_fine_corners(&turn, 32, 32, sine, cosine, corners);
/// bool inside = sprite_command_turned_inside(&limits, corners);
/// @endcode
bool sprite_command_turned_inside(const sprite_command_limits_t *limits, const sprite_turn_fine_corner_t *corners);

/// A scaled size: the display width of size dots at scale (above): floor(size * |scale| / 2^16) - 1, at least 0.
///
/// @param size The texture size in dots.
/// @param scale The scale, 16.16; its sign mirrors, its magnitude scales.
/// @return floor(size * |scale| / 2^16) - 1, at least 0.
///
/// ### Example
/// @code{.c}
/// uint16_t xb = sprite_command_scaled_size(64, FIX16(1.5)); // 95: 96 dots across
/// @endcode
uint16_t sprite_command_scaled_size(uint16_t size, int32_t scale);

/// The 15 words the VDP1 reads of a command table the program gives, as they are; the 16th isn't written.
///
/// @param command The command table to write.
/// @param table The 15 words to copy from.
///
/// ### Example
/// @code{.c}
/// extern const uint16_t table[SPRITE_COMMAND_READ_WORDS]; // the program's own words
/// uint16_t command[SPRITE_COMMAND_READ_WORDS + 1];
/// sprite_command_table_set(command, table); // the 16th word kept
/// @endcode
void sprite_command_table_set(uint16_t *command, const uint16_t *table);

/// A sprite's character: CMDPMOD, CMDCOLR and CMDGRDA look's, CMDSRCA and CMDSIZE its texture's, the entry
/// table[look->texture]. Writes nothing else.
///
/// @param command The command table to write.
/// @param look The character's look: draw mode, colour, gouraud and texture index.
/// @param table The entry table; table[look->texture] gives the texture.
///
/// ### Example
/// @code{.c}
/// extern const sprite_command_texture_t textures[]; // the program's textures
/// uint16_t command[SPRITE_COMMAND_READ_WORDS + 1];
/// sprite_command_look_t look = { 0 };
/// look.texture = 3;
/// sprite_command_character_set(command, &look, textures);
/// @endcode
void sprite_command_character_set(uint16_t *command, const sprite_command_look_t *look,
    const sprite_command_texture_t *table);

/// A four-corner sprite: CMDCTRL look's ctrl as it is, the character (sprite_command_character_set), and the
/// corners A to D the dots of corners (x and y in turn, 16.16). CMDLINK and the 16th word aren't written.
///
/// @param command The command table to write.
/// @param look The character's look.
/// @param table The entry table; table[look->texture] gives the texture.
/// @param corners A to D's x and y in turn, 16.16.
///
/// ### Example
/// @code{.c}
/// extern const sprite_command_look_t look; // the program's look
/// extern const sprite_command_texture_t textures[]; // its textures
/// const int32_t corners[8] = { // A, B, C and D, x and y in turn
/// 	FIX16(0.0), FIX16(0.0), FIX16(63.0), FIX16(0.0),
/// 	FIX16(63.0), FIX16(31.0), FIX16(0.0), FIX16(31.0)
/// };
/// uint16_t command[SPRITE_COMMAND_READ_WORDS + 1];
/// sprite_command_corners_set(command, &look, textures, corners);
/// @endcode
void sprite_command_corners_set(uint16_t *command, const sprite_command_look_t *look,
    const sprite_command_texture_t *table, const int32_t *corners);

/// A scaled sprite from its zoom point (above): CMDCTRL from look's ctrl with the zoom point it names or
/// zoom_otherwise, the character, CMDXA and CMDYA the position's dots and CMDXB and CMDYB the texture's width and
/// height scaled. CMDLINK, CMDXC to CMDYD and the 16th word aren't written.
///
/// @param command The command table to write.
/// @param look The character's look.
/// @param table The entry table; table[look->texture] gives the texture.
/// @param place The position and scale.
/// @param zoom_otherwise The zoom point to use when look's ctrl does not name one.
///
/// ### Example
/// @code{.c}
/// extern const sprite_command_look_t look; // the program's look
/// extern const sprite_command_texture_t textures[]; // its textures
/// const sprite_command_place_t place = { FIX16(100.0), FIX16(200.0), FIX16(1.0), FIX16(1.0) };
/// uint16_t command[SPRITE_COMMAND_READ_WORDS + 1];
/// sprite_command_scaled_set(command, &look, textures, &place, SPRITE_COMMAND_ZOOM_CENTER);
/// @endcode
void sprite_command_scaled_set(uint16_t *command, const sprite_command_look_t *look,
    const sprite_command_texture_t *table, const sprite_command_place_t *place, uint32_t zoom_otherwise);

/// A turned sprite: CMDCTRL from look's ctrl with zoom_point in ZP, the character, the corners A to D the dots of
/// corners by rule (sprite_turn_fine_dot), then the command started at the corner start says. CMDLINK and the
/// 16th word aren't written.
///
/// @param command The command table to write.
/// @param look The character's look.
/// @param table The entry table; table[look->texture] gives the texture.
/// @param corners The four turned corners.
/// @param rule The rule sprite_turn_fine_dot applies to each corner's x and y.
/// @param zoom_point The zoom point to put in CMDCTRL's ZP.
/// @param start The corner the command starts at.
///
/// ### Example
/// @code{.c}
/// extern const sprite_command_look_t look; // the program's look
/// extern const sprite_command_texture_t textures[]; // its textures
/// extern const sprite_turn_fine_corner_t corners[VDP1_CORNERS_COUNT]; // from sprite_turn_fine_corners
/// uint16_t command[SPRITE_COMMAND_READ_WORDS + 1];
/// sprite_command_turned_set(command, &look, textures, corners, SPRITE_TURN_CORNERS_EXACT,
/// 	SPRITE_COMMAND_ZOOM_CENTER, SPRITE_COMMAND_START_ZOOM_SIDE);
/// @endcode
void sprite_command_turned_set(uint16_t *command, const sprite_command_look_t *look,
    const sprite_command_texture_t *table, const sprite_turn_fine_corner_t *corners, sprite_turn_corners_rule_t rule,
    uint32_t zoom_point, sprite_command_start_t start);

/// Starts a four-corner command at the corner on zoom_point's side (SPRITE_COMMAND_START_ZOOM_SIDE): across for
/// a zoom point on the right, down for one at the bottom, each turning CMDCTRL's Dir over with it.
///
/// @param command The command table to start.
/// @param zoom_point The zoom point whose side the command starts at.
///
/// ### Example
/// @code{.c}
/// uint16_t command[SPRITE_COMMAND_READ_WORDS] = {0};
/// sprite_command_zoom_start(command, SPRITE_COMMAND_ZOOM_CENTER);
/// @endcode
void sprite_command_zoom_start(uint16_t *command, uint32_t zoom_point);

#ifdef __cplusplus
}
#endif

#endif /* !_LAYER2D_SPRITE_COMMAND_H_ */
