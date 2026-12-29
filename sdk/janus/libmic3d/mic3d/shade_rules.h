/**
 *    Name:         shade_rules.h
 *    Description:  libmic3d's rules for a face's light level and depth level that are a function of their inputs
 *                  alone (#580): render_mesh_xform calls them for RENDER_FLAGS_FLAT_LIGHTING with
 *                  LIGHT_FLAT_RULE_ONE_LEVEL and for RENDER_FLAGS_DEPTH_CUE after render_depth_cue_shift_set
 *                  (mic3d.h), and a program that works its faces out itself calls them on its own. They read no
 *                  state of libmic3d's and need nothing but gamemath's fix16 vectors and matrices.
 *    Version:      0.5.1
 *    Created:      08-12-2026
 *    Modified:     29-12-2026 (0.5.1: compiles in C++, #1151);
 *                  25-12-2026 (0.5.0: light_level_turned, light_level_turned_color's level alone, #508);
 *                  24-12-2026 (0.4.0: light_level_color moves its three channels at once, #1030);
 *                  21-12-2026 (0.3.1: the depth level in 32 bits, #928);
 *                  21-12-2026 (0.3.0: light_entry_color, a colour moved by an entry of three channels, which
 *                  light_level_color and the faces lit flat go through; the light level in 32 bits, #928);
 *                  18-12-2026 (0.2.1: an example for every function, #44);
 *                  15-12-2026 (0.2.0: light_level_turned_color, the light of a face whose normal is turned as the front
 *                  test turns it, #820);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief libmic3d's rules for a face's light level and depth level that are a function of their inputs alone (#580):
 * render_mesh_xform calls them for RENDER_FLAGS_FLAT_LIGHTING with LIGHT_FLAT_RULE_ONE_LEVEL and for
 * RENDER_FLAGS_DEPTH_CUE after render_depth_cue_shift_set (mic3d.h), and a program that works its faces out itself
 * calls them on its own. They read no state of libmic3d's and need nothing but gamemath's fix16 vectors and matrices.
 */

#ifndef _MIC3D_SHADE_RULES_H_
#define _MIC3D_SHADE_RULES_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

/// A Gouraud table's entry, and so a light level: 5 bits a channel, red in bits 4-0, green 9-5, blue 14-10; the
/// VDP1 adds the entry less 10H to the part's colour and keeps the sum in 00H..1FH, so 10H leaves a channel as it is
/// (VDP1 User's Manual ST-013-R3, Gouraud Shading Processing, page 64, Table 5.3). Bit 15 set is an RGB code (§6.4
/// Color Calculation, page 93).
#define SHADE_RULES_CHANNELS		3
/** Number of bits in one colour channel of a Gouraud entry, 5. */
#define SHADE_RULES_CHANNEL_BITS	5
/** The largest value a single 5-bit channel of a Gouraud entry can hold, 0x1F. */
#define SHADE_RULES_CHANNEL_MAX		0x1F
/**
 * The Gouraud entry value that leaves a channel unchanged: the VDP1 adds the entry less 10H to the part's colour (VDP1
 * User's Manual ST-013-R3, Table 5.3).
 */
#define SHADE_RULES_ENTRY_NEUTRAL	0x10
/**
 * Bit 15 of a Gouraud entry, which marks the entry as an RGB code (VDP1 User's Manual ST-013-R3, §6.4 Color
 * Calculation, page 93).
 */
#define SHADE_RULES_RGB_CODE		0x8000

/// The same bits over each of a colour's channels, in a word with red at bit 0, blue at bit 10 and green at bit 21, so
/// that each has bits free over it: a colour and itself in the upper half, masked.
#define SHADE_RULES_SPREAD(bits)	((uint32_t)(bits) * 0x00200401UL)

/// The light level's arithmetic: 1.0 in fix16, and 1000H, a sixteenth of it, one level.
#define SHADE_RULES_FIX16_ONE		0x10000
/**
 * Right-shift in bits to divide a fix16 dot product by 1000H and obtain a light level; 12, which is one sixteenth of
 * fix16's one.
 */
#define SHADE_RULES_LEVEL_SHIFT		12

/// A shift past these moves every bit of a 64-bit number out: C leaves a shift by 64 or more undefined, so the
/// depth level stops there (the result is already 0 or the top by then).
#define SHADE_RULES_SHIFT_RIGHT_MAX	63
/**
 * Largest shift of a depth level's 32 bits, 31: C leaves one by 32 or more undefined. Past it, to the right, every
 * bit is out and the level is 0; to the left, it is past every top and render_depth_shift_grda returns the top.
 */
#define SHADE_RULES_SHIFT_LEFT_MAX	31
/// Levels of 32 bits or more: no top is kept but the 32 bits of the level.
#define SHADE_RULES_LEVELS_LOG2_MAX	32

/// The light level of one light (LIGHT_FLAT_RULE_ONE_LEVEL): d is the light's direction, in the face's axes, dotted
/// with the face's normal (fix16_vec3_dot: the 64-bit sum of the three products floored by 2^16), and
///
///   level = (10000H - d) / 1000H, floored, for a face seen from its front
///   level = (10000H + d) / 1000H, floored, for a face seen from its back
///
/// kept from 0 to 31: a Gouraud entry, 16 for a light at a right angle to the normal, 31 for a normal against it
/// seen from the front, 0 for one along it. The floor is the arithmetic shift of a 64-bit number, so a negative one
/// goes down too. It is worked out in 32 bits: what a 64-bit sum would hold and 32 bits don't is past either end, and
/// d is told against both ends first.
///
/// @param d The light's direction in the face's axes dotted with the face's normal, the 64-bit sum of the three
/// 	        products floored by 2^16.
/// @param back true for a face seen from its back, false for one seen from its front.
/// @return The light level kept from 0 to 31.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t light = FIX16_VEC3_INITIALIZER(0.0, -1.0, 0.0); // in the face's axes
/// const fix16_vec3_t normal = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0);
/// uint32_t level = light_level_one(fix16_vec3_dot(&light, &normal), false); // 31
/// @endcode
static inline uint32_t
light_level_one(int32_t d, bool back)
{
	// From here on the level is 31 or more: 31 * 1000H - 10000H
	const int32_t top = (SHADE_RULES_CHANNEL_MAX << SHADE_RULES_LEVEL_SHIFT) - SHADE_RULES_FIX16_ONE;

	if (back) {
		if (d >= top) {
			return SHADE_RULES_CHANNEL_MAX;
		}

		return (d < -SHADE_RULES_FIX16_ONE) ? 0 : ((uint32_t)(SHADE_RULES_FIX16_ONE + d) >> SHADE_RULES_LEVEL_SHIFT);
	}

	if (d <= -top) {
		return SHADE_RULES_CHANNEL_MAX;
	}

	return (d > SHADE_RULES_FIX16_ONE) ? 0 : ((uint32_t)(SHADE_RULES_FIX16_ONE - d) >> SHADE_RULES_LEVEL_SHIFT);
}

/// A colour moved by a Gouraud entry, as the VDP1 moves a part's colour (Table 5.3): each 5-bit channel c of color
/// becomes c + entry - 16, kept from 0 to 31, and bit 15 is set, whatever color's is, so the result is an RGB code.
///
/// @param color The colour to move, its 5-bit channels.
/// @param red The entry's red channel, 0 to 31, 16 neutral.
/// @param green The entry's green channel, 0 to 31, 16 neutral.
/// @param blue The entry's blue channel, 0 to 31, 16 neutral.
/// @return The colour with each channel moved by its entry - 16, kept from 0 to 31, and bit 15 set.
///
/// ### Example
/// @code{.c}
/// uint16_t lit = light_entry_color(RGB1555(1, 20, 4, 4).raw, 16, 20, 0); // red 20, green 8, blue 0
/// @endcode
static inline uint16_t
light_entry_color(uint16_t color, uint32_t red, uint32_t green, uint32_t blue)
{
	const uint32_t high = (uint32_t)color >> SHADE_RULES_CHANNEL_BITS;

	uint32_t r = (color & SHADE_RULES_CHANNEL_MAX) + red - SHADE_RULES_ENTRY_NEUTRAL;
	uint32_t g = (high & SHADE_RULES_CHANNEL_MAX) + green - SHADE_RULES_ENTRY_NEUTRAL;
	uint32_t b = ((high >> SHADE_RULES_CHANNEL_BITS) & SHADE_RULES_CHANNEL_MAX) + blue - SHADE_RULES_ENTRY_NEUTRAL;

	// One test for both ends: a channel below 0 is past 31 as an unsigned number
	if (r > SHADE_RULES_CHANNEL_MAX) {
		r = ((int32_t)r < 0) ? 0 : SHADE_RULES_CHANNEL_MAX;
	}

	if (g > SHADE_RULES_CHANNEL_MAX) {
		g = ((int32_t)g < 0) ? 0 : SHADE_RULES_CHANNEL_MAX;
	}

	if (b > SHADE_RULES_CHANNEL_MAX) {
		b = ((int32_t)b < 0) ? 0 : SHADE_RULES_CHANNEL_MAX;
	}

	return (uint16_t)(SHADE_RULES_RGB_CODE |
	    (((b << SHADE_RULES_CHANNEL_BITS) | g) << SHADE_RULES_CHANNEL_BITS) | r);
}

/// A colour moved by a light level, as the VDP1 moves a part's colour by a Gouraud entry with the level in each
/// channel (Table 5.3): each 5-bit channel c of color becomes c + level - 16, kept from 0 to 31, and bit 15 is set,
/// whatever color's is, so the result is an RGB code.
///
/// @param color The colour to move, its 5-bit channels.
/// @param level The light level, 0 to 31, 16 neutral, added to each channel.
/// @return The colour with each channel moved by level - 16, kept from 0 to 31, and bit 15 set.
///
/// ### Example
/// @code{.c}
/// uint16_t lit = light_level_color(RGB1555(1, 20, 4, 4).raw, SHADE_RULES_ENTRY_NEUTRAL); // unchanged
/// @endcode
static inline uint16_t
light_level_color(uint16_t color, uint32_t level)
{
	// The three channels in one word, green in the upper half, with room over each: c + level + 16 has 7 bits, its bit 6
	// says that the channel goes past 31, bit 5 that it is in range, and neither that it is under 0 (#1030)
	const uint32_t spread = ((((uint32_t)color << 16) | color) & SHADE_RULES_SPREAD(SHADE_RULES_CHANNEL_MAX)) +
	    ((level + SHADE_RULES_ENTRY_NEUTRAL) * SHADE_RULES_SPREAD(1));
	const uint32_t bits = spread & SHADE_RULES_SPREAD(0x60);

	uint32_t moved = spread & SHADE_RULES_SPREAD(SHADE_RULES_CHANNEL_MAX);

	if (bits != SHADE_RULES_SPREAD(0x20)) {
		// Each bit over a channel into the five below it
		const uint32_t past = (bits >> 1) & SHADE_RULES_SPREAD(0x20);
		const uint32_t kept = past | (bits & SHADE_RULES_SPREAD(0x20));

		moved = (moved | (past - (past >> SHADE_RULES_CHANNEL_BITS))) & (kept - (kept >> SHADE_RULES_CHANNEL_BITS));
	}

	return (uint16_t)(SHADE_RULES_RGB_CODE | (moved >> 16) | moved);
}

/// A face's colour lit by one light's level, for a caller that has a face's normal and the light in its own axes
/// and not libmic3d's lights: the light's direction dir turned into the face's axes, component k row k of turn
/// dotted with dir (fix16_mat33_vec3_mul), d that dotted with normal (fix16_vec3_dot), and color moved by
/// light_level_one(d, back). For a mesh drawn with a world rotation R, turn is R transposed (row k of it R's column
/// k), the turn render_mesh_xform gives the lights (W = L R).
///
/// @param turn The light's direction turned into the face's axes, row k of it the light's column k.
/// @param dir The light's direction in world axes.
/// @param normal The face's normal in its own axes.
/// @param back true for a face seen from its back, false for one seen from its front.
/// @param color The face's colour to move.
/// @return The colour lit by the light's level.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t turn; // the mesh's rotation transposed: none here
/// fix16_mat33_identity(&turn);
/// const fix16_vec3_t dir = FIX16_VEC3_INITIALIZER(0.0, -1.0, 0.0);
/// const fix16_vec3_t normal = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0);
/// uint16_t lit = light_level_one_color(&turn, &dir, &normal, false, RGB1555(1, 20, 4, 4).raw);
/// @endcode
static inline uint16_t
light_level_one_color(const fix16_mat33_t *turn, const fix16_vec3_t *dir, const fix16_vec3_t *normal, bool back,
    uint16_t color)
{
	fix16_vec3_t light;

	fix16_mat33_vec3_mul(turn, dir, &light);

	return light_level_color(color, light_level_one(fix16_raw_to(fix16_vec3_dot(&light, normal)), back));
}

/// The light level of light_level_turned_color, below, which states its rule.
///
/// @param turned The face's normal turned into the light's axes.
/// @param dir The light's direction in the same axes.
/// @param back true for a face seen from its back, false for one seen from its front.
/// @return The light level kept from 0 to 31.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t turned = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0); // the normal in the light's axes
/// const fix16_vec3_t dir = FIX16_VEC3_INITIALIZER(0.0, -1.0, 0.0);
/// uint32_t level = light_level_turned(&turned, &dir, false); // 31
/// @endcode
static inline uint32_t
light_level_turned(const fix16_vec3_t *turned, const fix16_vec3_t *dir, bool back)
{
	const fix16_vec3_t normal = back ? (fix16_vec3_t){ (fix16_t)((uint32_t)0 - (uint32_t)turned->x),
		(fix16_t)((uint32_t)0 - (uint32_t)turned->y), (fix16_t)((uint32_t)0 - (uint32_t)turned->z) } : *turned;
	const fix16_vec3_t toward = { (fix16_t)((uint32_t)0 - (uint32_t)dir->x),
		(fix16_t)((uint32_t)0 - (uint32_t)dir->y), (fix16_t)((uint32_t)0 - (uint32_t)dir->z) };

	return light_level_one(fix16_raw_to(fix16_vec3_dot(&normal, &toward)), true);
}

/// A face's colour lit by one light, for a face whose normal is already turned into the light's axes as the front
/// test turns it (model_draw: component k the normal's three components times the rotation's row k, added and
/// floored by 2^16): that turned normal, each component negated in 32 bits for a face seen from its back, d it
/// dotted with dir negated, the direction toward the light (fix16_vec3_dot: the 64-bit sum of the three products
/// floored by 2^16), and
///
///   level = (10000H + d) / 1000H, floored, kept from 0 to 31 (light_level_one's sum for a back)
///
/// and color moved by it. Where the products have no fraction this is light_level_one_color with dir turned into
/// the face's axes; where they have one, d is on the other side of a fraction from it: spec/sgl/polygon.md, "The rule"
/// and "Where the rule rounds" (#546), whose records/list_light_turned.txt has 197 quads of 960 that the other way
/// misses.
///
/// @param turned The face's normal turned into the light's axes.
/// @param dir The light's direction in the same axes.
/// @param back true for a face seen from its back, false for one seen from its front.
/// @param color The face's colour to move.
/// @return The colour lit by the light's level.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t turned = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0); // the normal in the light's axes
/// const fix16_vec3_t dir = FIX16_VEC3_INITIALIZER(0.0, -1.0, 0.0);
/// uint16_t lit = light_level_turned_color(&turned, &dir, false, RGB1555(1, 20, 4, 4).raw);
/// @endcode
static inline uint16_t
light_level_turned_color(const fix16_vec3_t *turned, const fix16_vec3_t *dir, bool back, uint16_t color)
{
	return light_level_color(color, light_level_turned(turned, dir, back));
}

/// A depth level by a shift (render_depth_cue_shift_set): 2^levels_log2 levels over 2^range_log2 keys from near,
/// each level 2^(range_log2 - levels_log2) keys deep,
///
///   level = (key - near) / 2^(range_log2 - levels_log2), floored, kept from 0 to 2^levels_log2 - 1
///   CMDGRDA = table + level, its low 16 bits
///
/// With range_log2 below levels_log2 it is the same arithmetic, (key - near) times 2^(levels_log2 - range_log2),
/// each key that many levels. A key below near takes level 0. With levels_log2 of 32 or more the level keeps its
/// 32 bits.
///
/// @param key The depth key to place between near and the far end of the range.
/// @param near The depth key of the near end of the range.
/// @param range_log2 The log2 of the number of keys in the range.
/// @param levels_log2 The log2 of the number of depth levels, 32 or more keeps the level's 32 bits.
/// @param table The base of the CMDGRDA table the level is added to.
/// @return The low 16 bits of table + level.
///
/// ### Example
/// @code{.c}
/// // 2^4 levels over 2^8 keys from key 10, added to table 1024
/// uint16_t cmdgrda = render_depth_shift_grda(42, 10, 8, 4, 1024);
/// @endcode
static inline uint16_t
render_depth_shift_grda(int32_t key, int64_t near, uint32_t range_log2, uint32_t levels_log2, uint16_t table)
{
	const int64_t over = (int64_t)key - near;

	if (over <= 0) {
		return table;
	}

	const uint32_t top = (levels_log2 >= SHADE_RULES_LEVELS_LOG2_MAX) ? UINT32_MAX : ((1U << levels_log2) - 1);
	// The keys past near in 32 bits, which is all of them but for a near more than 2^32 below key
	const uint32_t keys = (uint32_t)over;
	uint32_t level;

	if (range_log2 >= levels_log2) {
		const uint32_t shift = range_log2 - levels_log2;

		if ((over >> 32) != 0) {
			const int64_t wide = (shift > SHADE_RULES_SHIFT_RIGHT_MAX) ? 0 : (over >> shift);

			level = (wide > (int64_t)top) ? top : (uint32_t)wide;
		} else {
			level = (shift > SHADE_RULES_SHIFT_LEFT_MAX) ? 0 : (keys >> shift);
		}

		level = (level > top) ? top : level;
	} else {
		const uint32_t shift = levels_log2 - range_log2;

		// keys is at least 1, so past 31 places it is past every top
		level = (((over >> 32) != 0) || (shift > SHADE_RULES_SHIFT_LEFT_MAX) || (keys > (top >> shift))) ? top :
		    (keys << shift);
	}

	return (uint16_t)((uint32_t)table + level);
}

#endif /* _MIC3D_SHADE_RULES_H_ */
