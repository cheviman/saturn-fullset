/**
 *    Name:         model_draw.h
 *    Description:  A model of points and faces drawn through a matrix into the caller's command list (#586): the
 *                  points turned and moved by the matrix and projected by perspective or by a shift, a face culled
 *                  by its normal, its depth the least, the greatest or the mean of its corners, kept or left out by
 *                  a near and a far limit on its key, and its command written in the memory the caller's list
 *                  gives. Each choice is an option stated by its arithmetic. The rules are functions of their inputs
 *                  alone, so a program that works its faces out itself calls them on its own; model_draw
 *                  (model_draw.c) walks a model with them.
 *    Version:      0.8.0
 *    Created:      09-12-2026
 *    Modified:     29-12-2026 (0.8.0: a face with the near clip bit left out for one corner outside a window,
 *                  near_clip_within, #1056);
 *                  29-12-2026 (0.7.1: compiles in C++, #1151);
 *                  25-12-2026 (0.7.0: model_points_place says whether a point is far out; a list that gives the faces to
 *                  draw in parts and their commands in a row, model_list_t's next and row, and whose put is only for a
 *                  corner A outside its window, #1044);
 *                  25-12-2026 (0.6.0: a lit face with a texture shaded by a table of one grey, light_tables, #508; a
 *                  depth cue whose range's last key takes the last level, last_key_top, #626; model_faces_draw,
 *                  model_draw's faces from points already placed, and least_z, the nearest z a point is taken at,
 *                  #386);
 *                  24-12-2026 (0.5.0: a face shaded by its corners' normals into Gouraud tables of the caller's,
 *                  model_gouraud_t, #933);
 *                  22-12-2026 (0.4.0: the matrix's rotation given transposed, rotation_transposed, #670);
 *                  21-12-2026 (0.3.2: model_face_depth goes through the corners once, for its rule alone, #928);
 *                  18-12-2026 (0.3.1: an example for every function, #44);
 *                  15-12-2026 (0.3.0: a lit face by its normal turned as the front test turns it, #820)
 *                  15-12-2026 (0.2.0: the near limit's whole part, a near-clip face's depth with its fraction and its
 *                  corners against a window, model_depth_drawn for model_key_drawn, #543, #545; a depth cue's table
 *                  of one colour, model_depth_cue_table, #544);
 *                  14-12-2026 (0.1.1: which functions divide with the DIVU, #782);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    This is a second way to draw, beside render_mesh_xform, for a program that keeps its own matrix and its own
 *    list (liblayer2d's draw_list_work, #579): it reads no state of libmic3d's, render_mesh_xform doesn't call it,
 *    and nothing here changes what render_mesh_xform does. Only gamemath's fix16 vectors and matrices and the shade
 *    rules (mic3d/shade_rules.h, #580) are included, so the PC builds it too.
 *
 *    The caller's records are read where the caller says they are: a face's normal and corners at the start of
 *    a record of face_bytes, an attribute's fields at the offsets of a model_attribute_layout_t, a texture's two
 *    command words at an offset of a record of texture_bytes. The memory the placed points go to is the caller's.
 *
 *    Its name isn't model.h: libmic3d's headers are installed in janus/include/mic3d/, which is on a mic3d
 *    program's include path by itself, before the program's assets, so a program's own model.h (samples/viewer's
 *    asset) would find this one.
 */

/**
 * @file
 * @brief A model of points and faces drawn through a matrix into the caller's command list (#586): the points turned
 * and moved by the matrix and projected by perspective or by a shift, a face culled by its normal, its depth the least,
 * the greatest or the mean of its corners, kept or left out by a near and a far limit on its key, and its command
 * written in the memory the caller's list gives. Each choice is an option stated by its arithmetic. The rules are
 * functions of their inputs alone, so a program that works its faces out itself calls them on its own; model_draw
 * (model_draw.c) walks a model with them.
 */

#ifndef _MIC3D_MODEL_DRAW_H_
#define _MIC3D_MODEL_DRAW_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

#include <mic3d/shade_rules.h>

#ifdef __cplusplus
extern "C" {
#endif

/// A face is a quad: the VDP1 draws a polygon command from its four vertices, A to D (VDP1 User's Manual ST-013-R3,
/// 6.3, Polygon Draw).
#define MODEL_CORNERS			4

/// 16.16 fixed point: the whole part above bit 16.
#define MODEL_FIX16_SHIFT		16
/// A distance's fraction, its low 16 bits: cleared when model_view_t's distance_whole is set.
#define MODEL_FIX16_FRACTION		0x0000FFFF

/// A VDP1 command table's words (ST-013-R3, chapter 6, the command table): CMDCTRL at +00H, CMDPMOD +04H, CMDCOLR
/// +06H, CMDSRCA +08H, CMDSIZE +0AH, CMDXA to CMDYD +0CH to +1AH, CMDGRDA +1CH, as words from the table's start.
#define MODEL_WORD_CTRL			0
/** Word index of CMDPMOD in a VDP1 command table. */
#define MODEL_WORD_PMOD			2
/** Word index of CMDCOLR in a VDP1 command table. */
#define MODEL_WORD_COLR			3
/** Word index of CMDSRCA in a VDP1 command table. */
#define MODEL_WORD_SRCA			4
/** Word index of CMDSIZE in a VDP1 command table. */
#define MODEL_WORD_SIZE			5
/** Word index of CMDXA in a VDP1 command table. */
#define MODEL_WORD_XA			6
/** Word index of CMDGRDA in a VDP1 command table. */
#define MODEL_WORD_GRDA			14
/// A corner's two words, x then y.
#define MODEL_CORNER_WORDS		2

/// CMDPMOD's colour calculation bits at 100B, Gouraud shading (ST-013-R3, 6.3, CMDPMOD, bits 2-0): bit 2, which the
/// depth cue ORs in.
#define MODEL_PMOD_GOURAUD		0x0004

/// CMDPMOD's colour mode, bits 5-3 (ST-013-R3, 6.3, CMDPMOD, "Color Mode Bits").
#define MODEL_PMOD_MODE_MASK		0x0038
/** CMDPMOD's colour mode 1, a 16-colour lookup table, whose entries can be RGB codes. */
#define MODEL_PMOD_MODE_LOOKUP		0x0008
/** CMDPMOD's colour mode 5, 32,768 colours, each dot an RGB code. */
#define MODEL_PMOD_MODE_RGB		0x0028

/// A light's levels, 0 to 31, and so its tables of one grey (model_view_t's light_tables).
#define MODEL_LIGHT_LEVELS		32

/// What model_points_place tells of: a point this many dots from the projection's origin or more, across or down. A power
/// of 2, for a test of its bits.
#define MODEL_PLACED_REACH		512

/// A point after the matrix, in 16.16, and where the projection puts it, in whole dots: 16 bytes.
typedef struct model_point {
	/** The point's position after the model's matrix, in 16.16 fixed point. */
	fix16_vec3_t view;
	/** The point's horizontal screen coordinate after projection, in whole dots. */
	int16_t x;
	/** The point's vertical screen coordinate after projection, in whole dots. */
	int16_t y;
} model_point_t;

/// A face: its normal in the model's axes, then the numbers of its four corners in the model's points, A to D. A
/// record of the caller's may be longer (model_t's face_bytes): the rest isn't read.
typedef struct model_face {
	/** The face's normal vector in the model's axes. */
	fix16_vec3_t normal;
	/** The indices of the face's four corner points in the model's point array, ordered A to D. */
	uint16_t corners[MODEL_CORNERS];
} model_face_t;

/// How the points after the matrix are put on the screen (model_view_t's projection):
///
///   MODEL_PROJECTION_PERSPECTIVE  gamemath's math3d_view_point_project(distance, view): the scale the distance
///                                 times 2^16 over z, cut towards zero by the CPU's divider, and x and y each times
///                                 the scale, divided by 2^32 and rounded down, their low 16 bits
///   MODEL_PROJECTION_SHIFT        x and y shifted right by 16, rounded down, their low 16 bits: one unit one dot,
///                                 with no perspective
///
/// y is the view's, down the screen positive (math3d_view_point_project's): render_mesh_xform's -y is its own.
typedef enum model_projection {
	/** Projects points with perspective division by z, scaling by distance times 2^16 over z. */
	MODEL_PROJECTION_PERSPECTIVE,
	/** Projects points by shifting x and y right by 16 bits, with no perspective division. */
	MODEL_PROJECTION_SHIFT
} model_projection_t;

/// Which side of a face is seen (model_view_t's cull), from its normal n turned by the matrix's rotation, each
/// component a row of the rotation dotted with the normal (fix16_mat33_vec3_mul: the 64-bit sum of the three
/// products floored by 2^16):
///
///   MODEL_CULL_NORMAL_POINT  its back when n . p >= 0, p its corner A after the matrix (model_point_t's view): the
///                            64-bit sum of the three products, its sign alone. With perspective, the eye is at the
///                            origin, so the face is seen from the side its normal points to the eye
///   MODEL_CULL_NORMAL_Z      its back when n's z >= 0: the side seen along z, for a view with no perspective
///
/// A face drawn from one side only (model_attribute_layout_t's plane_double clear) is left out when its back is
/// seen; one drawn from both sides is drawn, and its side read by the light.
typedef enum model_cull {
	/**
	 * Identifies a face's back side using the dot product of the turned normal with corner A's position; a
	 * one-sided face is left out when its back is seen.
	 */
	MODEL_CULL_NORMAL_POINT,
	/**
	 * Identifies a face's back side when its turned normal's z component is non-negative; a one-sided face is left
	 * out when its back is seen.
	 */
	MODEL_CULL_NORMAL_Z
} model_cull_t;

/// A face's depth, from its four corners' z after the matrix (16.16), in sort_type_t's order:
///
///   MODEL_DEPTH_PREVIOUS  no depth of its own: the key of the face drawn before it in the model, and with none
///                         drawn before it the face isn't drawn
///   MODEL_DEPTH_LEAST     the least of the four
///   MODEL_DEPTH_GREATEST  the greatest of the four
///   MODEL_DEPTH_MEAN      the mean of the four: their 64-bit sum shifted right by 2, rounded down
///
/// The key the face is sorted and kept by is the depth's whole part, rounded down, its low 16 bits
/// (model_face_key). render_mesh_xform's SORT_TYPE_CENTER is the mean of corners A and C in its sort lists, not
/// this one.
typedef enum model_depth {
	/** Uses the depth key of the face drawn before this one in the model. */
	MODEL_DEPTH_PREVIOUS,
	/** Uses the minimum z value among the face's four corners. */
	MODEL_DEPTH_LEAST,
	/** Uses the maximum z value among the face's four corners. */
	MODEL_DEPTH_GREATEST,
	/** Uses the average z value of the face's four corners. */
	MODEL_DEPTH_MEAN
} model_depth_t;

/// Where an attribute record's fields are, in bytes from its start, and which bits of its two bytes say what. Each
/// word field is a uint16_t at an even offset.
typedef struct model_attribute_layout {
	/// A byte whose plane_double bits, any of them set, draw the face from both sides.
	uint8_t plane_at;
	/** A bitmask; any set bit draws the face from both sides. */
	uint8_t plane_double;
	/// A byte whose bits under depth_mask, which starts at bit 0, are the face's model_depth_t, and whose bits
	/// texture, light, depth_cue and near_clip, each set, turn on what model_draw says of them.
	uint8_t options_at;
	/** A bitmask starting at bit 0 that selects the depth rule bits from the options byte. */
	uint8_t depth_mask;
	/** A bit mask; when set, the face uses a texture from the texture table. */
	uint8_t texture;
	/** A bit mask; when set, the face is lit by the view's light direction. */
	uint8_t light;
	/** A bit mask; when set, the face gets a depth cue applied to CMDGRDA. */
	uint8_t depth_cue;
	/** A bit mask; when set, the face uses a shifted near clipping limit. */
	uint8_t near_clip;
	/// The texture's number in the texture table (model_t's textures).
	uint8_t texture_at;
	/// The words the face's command takes as they are: CMDCTRL, CMDPMOD, CMDCOLR and CMDGRDA.
	uint8_t ctrl_at;
	/** Byte offset from the attribute record's start to the CMDPMOD word. */
	uint8_t pmod_at;
	/** Byte offset from the attribute record's start to the CMDCOLR word. */
	uint8_t colr_at;
	/** Byte offset from the attribute record's start to the CMDGRDA word. */
	uint8_t grda_at;
	/** A bit mask of the options byte; when set, the face's Gouraud table is worked out (model_gouraud_t). */
	uint8_t gouraud;
} model_attribute_layout_t;

/// What a model is: its points (model's axes, 16.16), its faces and their attributes, in the caller's records.
typedef struct model {
	/** The model's points in its own axes, in 16.16 fixed point. */
	const fix16_vec3_t *points;
	/** How many points the model has. */
	uint32_t points_count;
	/// faces_count records of face_bytes, a model_face_t at the start of each.
	const void *faces;
	/** How many faces the model has. */
	uint32_t faces_count;
	/**
	 * The size in bytes of one face record; a model_face_t sits at the start of each record and the rest is not
	 * read.
	 */
	uint32_t face_bytes;
	/// One record of attribute_bytes for each face, laid out as layout says; with attribute_bytes 0 every face
	/// takes the first.
	const void *attributes;
	/** The size in bytes of one attribute record; when 0 every face takes the first attribute record. */
	uint32_t attribute_bytes;
	/**
	 * Where the attribute record's fields are, in bytes from its start, and which bits of its two bytes say what.
	 */
	const model_attribute_layout_t *layout;
	/// The textures, for a face with the texture bit: records of texture_bytes, the face's the one its texture
	/// number gives, with CMDSRCA's word and then CMDSIZE's at texture_words_at. NULL when no face has the bit.
	const void *textures;
	/** The size in bytes of one texture record. */
	uint32_t texture_bytes;
	/** The offset in bytes from a texture record's start to its two command words, CMDSRCA's then CMDSIZE's. */
	uint32_t texture_words_at;
	/** One normal for each point, in the model's axes, for the faces with the gouraud bit; NULL when none has it. */
	const fix16_vec3_t *normals;
} model_t;

/// The depth cue a face with the depth_cue bit takes (render_depth_shift_grda, mic3d/shade_rules.h, #580): its
/// level from its key, 2^levels_log2 levels over 2^range_log2 keys from near (whole units), added to table, in
/// CMDGRDA, and MODEL_PMOD_GOURAUD ORed into CMDPMOD.
typedef struct model_depth_cue {
	/**
	 * The near limit for the depth cue's level: 2^levels_log2 levels over 2^range_log2 keys from this whole-unit
	 * distance.
	 */
	int64_t near;
	/** The log2 of the number of keys the depth cue's levels span. */
	uint32_t range_log2;
	/** The log2 of the number of levels the depth cue has. */
	uint32_t levels_log2;
	/** The base CMDGRDA value the depth cue's level is added to. */
	uint16_t table;
	/**
	 * When true, a key of near + 2^range_log2 - 1, the range's last one, or more takes the last level, 2^levels_log2
	 * - 1. With range_log2 at levels_log2 or more it does so anyway, and this changes nothing; with fewer keys than
	 * levels the shift alone gives that key 2^levels_log2 - 2^(levels_log2 - range_log2), and the next key the last
	 * level.
	 */
	bool last_key_top;
} model_depth_cue_t;

/// A Gouraud table's colours: the VDP1 reads four from CMDGRDA * 8, one for each corner A to D (VDP1 User's Manual
/// ST-013-R3, §6.8, page 106), so a table is 8 bytes.
#define MODEL_DEPTH_CUE_TABLE_WORDS	4
/** The bytes of one Gouraud table, MODEL_DEPTH_CUE_TABLE_WORDS colours of 16 bits. */
#define MODEL_DEPTH_CUE_TABLE_BYTES	(MODEL_DEPTH_CUE_TABLE_WORDS * 2)

/// A depth cue level's Gouraud table that shades a face evenly in one colour: the colour at all four corners (one
/// with four equal entries shades the face evenly, mic3d.h's render_depth_cue_set). The words are written as they
/// are, bit 15 included.
///
/// @param color The level's colour.
/// @param words The table's four words, corner A's first.
///
/// ### Example
/// @code{.c}
/// uint16_t words[MODEL_DEPTH_CUE_TABLE_WORDS];
/// model_depth_cue_table(RGB1555(1, 8, 8, 16).raw, words);
/// @endcode
static inline void
model_depth_cue_table(uint16_t color, uint16_t words[MODEL_DEPTH_CUE_TABLE_WORDS])
{
	for (uint32_t c = 0; c < MODEL_DEPTH_CUE_TABLE_WORDS; c++) {
		words[c] = color;
	}
}

/// The light of a model's points, for its faces with the gouraud bit: a level for each point, from its normal, and in
/// each such face's Gouraud table the colours its corners' levels name, corner A's first.
///
///   L     = the rotation's transpose times light: the light turned into the model's axes
///   d     = L . n, n the point's normal: each of the two the 64-bit sum of three products floored by 2^16
///   level = (10000H - d) / 1000H, floored and kept from 0 to 31 (light_level_one): 0 for a normal along the light,
///           31 for one against it
///
/// The levels are worked out once a model, at its first drawn face with the bit. A face's table is the one its
/// attribute's CMDGRDA word numbers (ST-013-R3, 6.8, page 106: an address divided by 8), and model_draw writes it in
/// the caller's copy, tables, never in VDP1 VRAM: the caller sends the first `count` of them when the VDP1 isn't
/// drawing. With two faces of one table the last one's colours stay.
typedef struct model_gouraud {
	/** The light's direction in the view's axes before the matrix, as model_view_t's light. */
	const fix16_vec3_t *light;
	/** The 32 colours by level (0 to 31), written as they are. */
	const uint16_t *colors;
	/** The caller's memory for the levels, one byte for each point of the model. */
	uint8_t *levels;
	/** The caller's copy of the tables, MODEL_DEPTH_CUE_TABLE_WORDS colours each, the one numbered first at its start. */
	uint16_t *tables;
	/** The number of the first table of tables; a face whose CMDGRDA is below it gets no colours. */
	uint16_t first;
	/** Kept by model_draw: the tables from the first to the last one written. The caller sets it to 0 for a frame. */
	uint32_t count;
} model_gouraud_t;

/// A rectangle of the screen in the corners' frame (model_point_t's x and y: whole dots from the projection's
/// origin), its edges included: a corner is inside when left <= x <= right and top <= y <= bottom.
typedef struct model_window {
	/** The leftmost x inside. */
	int16_t left;
	/** The topmost y inside. */
	int16_t top;
	/** The rightmost x inside. */
	int16_t right;
	/** The bottommost y inside. */
	int16_t bottom;
} model_window_t;

/// How a model is drawn.
typedef struct model_view {
	/// The model's axes into the view's: a point p becomes R p + t, R the matrix's rotation and t its translation,
	/// each component the 64-bit sum of a row's three products floored by 2^16, plus t's (fix16_mat43_pos3_mul).
	/// With rotation_transposed, the matrix's rotation is R's transpose: R's rows are the matrix's columns.
	const fix16_mat43_t *matrix;
	/** How the points after the matrix are put on the screen, by perspective or by a shift. */
	model_projection_t projection;
	/// MODEL_PROJECTION_PERSPECTIVE's distance from the eye to the screen, 16.16; with distance_whole its fraction
	/// is cleared first (the distance & ~MODEL_FIX16_FRACTION: rounded down, for a distance above 0), so every
	/// point is scaled by a whole number of units over its z.
	fix16_t distance;
	/**
	 * When true, clears the fraction of distance before scaling, so every point is scaled by a whole number of
	 * units over its z.
	 */
	bool distance_whole;
	/** Which side of a face is seen, from its normal turned by the matrix's rotation. */
	model_cull_t cull;
	/// A face is kept when its depth d, as model_depth_drawn takes it, has d >= n, or with the face's near_clip bit
	/// d > (n >> near_clip_shift), and d <= far: n is near, or with near_whole near's whole part (near &
	/// ~MODEL_FIX16_FRACTION); d is the face's key, a whole number times 2^16, or with near_clip_fraction and the
	/// face's near_clip bit the key with its depth's fraction under it. near and far are 16.16, far 64 bits so near
	/// plus a far distance can't overflow; near_clip_shift 1 halves the near limit.
	fix16_t near;
	/** Shifts the near limit right for a face with the near_clip bit; 1 halves the near limit. */
	uint32_t near_clip_shift;
	/** When true, the near limit is near's whole part, its fraction cleared before it is shifted. */
	bool near_whole;
	/** When true, a face with the near_clip bit compares its key with its depth's fraction, not the whole key. */
	bool near_clip_fraction;
	/** The far limit on a face's key depth, in 16.16, as 64 bits so near plus a far distance can't overflow. */
	int64_t far;
	/// A face with the near_clip bit whose four corners, where the projection put them, are all outside this
	/// rectangle isn't drawn (model_corners_outside). NULL: no face is left out by its corners.
	const model_window_t *near_clip_window;
	/// A face with the near_clip bit with any of its four corners outside this rectangle isn't drawn
	/// (model_corners_within): with the VDP1's vertex range, -1024 to 1023 (ST-013-R3, 6.7, page 105), no face
	/// reaches the list with a corner its command can't hold. NULL: no face is left out for one corner.
	const model_window_t *near_clip_within;
	/// The light's direction for a face with the light bit, in the view's axes before the matrix (the program's): the
	/// face coloured by its normal turned by the rotation as the front test turns it, negated for a face whose back
	/// is seen, times the light negated (light_level_turned_color, mic3d/shade_rules.h). NULL: no face is lit.
	const fix16_vec3_t *light;
	/// The light of a face with the texture bit and the light bit. Its CMDCOLR isn't a colour but where the texture's
	/// colours are (a lookup table's or a colour bank's, ST-013-R3, 6.3, CMDCOLR), so it is never lit. With
	/// light_tables other than 0, the first of MODEL_LIGHT_LEVELS Gouraud tables in a row in VDP1 VRAM, an address
	/// divided by 8 as CMDGRDA holds it, table i the grey i at its four corners (i in the three channels, 10H changing
	/// nothing), a face whose dots are RGB codes, by CMDPMOD's colour mode MODEL_PMOD_MODE_LOOKUP or
	/// MODEL_PMOD_MODE_RGB, gets light_tables plus its light's level in CMDGRDA and MODEL_PMOD_GOURAUD ORed into
	/// CMDPMOD, over its depth cue's. In the other modes the VDP1 adds a table's colour to the bits of a palette code,
	/// which is no light (ST-013-R3, 6.4), so those faces aren't lit, and with 0 no textured face is.
	uint16_t light_tables;
	/// NULL: no face takes a depth cue.
	const model_depth_cue_t *depth_cue;
	/// NULL: no face's Gouraud table is worked out, and its command's words are the attribute's either way.
	model_gouraud_t *gouraud;
	/// The caller's memory for the model's points after the matrix, points_count of them.
	model_point_t *placed;
	/// MODEL_PROJECTION_PERSPECTIVE's least z, 16.16: a point nearer than it after the matrix, or behind the eye, is
	/// taken at it, for the projection, the face's depth and its side, so a face that reaches past the eye keeps its
	/// other corners and no point is divided by a z of 0 or less. 0: every point at the z the matrix gives.
	fix16_t least_z;
	/// The matrix's rotation is given transposed, as a program that keeps row vectors holds it: a point's component
	/// k is column k of the given rotation dotted with the point, plus the translation's component k, and a face's
	/// normal turns the same way. It is turned back once a model, into a copy of the model's own.
	bool rotation_transposed;
} model_view_t;

/// Where the faces' commands go: take gives the words of the next command for a face of that key, in the order the
/// faces are drawn (draw_list_work_drawn, liblayer2d), never NULL and on a longword's address, as the VDP1's tables are;
/// model_draw writes the words it says and leaves
/// the others as take gave them. put, unless NULL, is called once they are written (draw_list_work_corners_start's
/// corner turned first, say). list is the caller's, given back to both.
typedef uint16_t *(*model_take_t)(void *list, uint16_t key);
/** A callback called after a face's command words are written, for example to set the corner that is turned first. */
typedef void (*model_put_t)(void *list, uint16_t *command);

/// The faces a part has at most.
#define MODEL_PART_FACES		24

/// A part of a model, one CPU's to draw: a range of its faces, or of its points, whose levels it works out
/// (model_gouraud_t). With a view that shades and a model with normals, the program gives every point in the parts
/// before the faces'; without, none.
typedef struct model_part {
	/** The number of the part's first point. */
	uint32_t points_first;
	/** How many points' levels it works out. */
	uint32_t points_count;
	/** The number of the part's first face. */
	uint32_t faces_first;
	/** How many faces it draws, MODEL_PART_FACES at most. */
	uint32_t faces_count;
} model_part_t;

/**
 * Gives this CPU's next part, and false when none is left: called before the first part and after each one is drawn.
 */
typedef bool (*model_next_t)(void *list, model_part_t *part);
/// The places of a part's commands, one after another in memory, so that none is asked for by a call: command k's words
/// start at command plus k times bytes, on a longword's address, and, past the ones model_draw says, its word key_word
/// gets the face's key and the word after it the low 16 bits of number plus k + 1. key_word is even.
typedef struct model_row {
	/** The first command's words. */
	uint16_t *command;
	/** The bytes from one command to the next. */
	uint32_t bytes;
	/** The word a command's key goes in, and its number in the next one. */
	uint32_t key_word;
	/** The first command's number: each gets the one of the command after it, for a list that links them. */
	uint32_t number;
} model_row_t;

/// Called in each part between its tests and its commands, with how many there are. It fills row with their places and
/// returns true, or returns false for them to be asked for one by one (model_take_t).
typedef bool (*model_row_get_t)(void *list, uint32_t commands, model_row_t *row);

/**
 * Where the faces' commands go: take gives the words for a face's key, put is called after they are written, and list
 * is the caller's memory given to both.
 */
typedef struct model_list {
	/**
	 * Gives the words of the next command for a face of the given key, in the order the faces are drawn; never
	 * NULL.
	 */
	model_take_t take;
	/**
	 * Called once a face's command words are written, unless NULL; for example to set the corner that is turned
	 * first.
	 */
	model_put_t put;
	/** The caller's memory, given back to both take and put. */
	void *list;
	/// Two CPUs drawing one model: each calls model_faces_draw with the same model and view, and lists whose next gives
	/// each part to one of them (model_part_t). NULL: every face, by this call.
	model_next_t next;
	/// With next, called once in each part, after the levels of its points are written and its faces tested, with how
	/// many commands are drawn in it, for their places. It returns after the calls of the parts before it: the levels a face
	/// reads are written by then, and the commands' places can go in the parts' order.
	model_row_get_t row;
	/// Unless NULL, put is called only for a face whose corner A is outside this rectangle: a program whose put starts
	/// the command at its first corner inside a window has nothing to do for the others, most of a model's.
	const model_window_t *window;
} model_list_t;

/// A face's depth by its rule (MODEL_DEPTH_LEAST, _GREATEST or _MEAN; any other is taken as _MEAN), 16.16.
///
/// @param rule Which corner depth to pick: least, greatest or mean (any other rule is taken as mean).
/// @param depths The four corner depths of the face, each 16.16.
/// @return The face's depth by the rule, 16.16.
///
/// ### Example
/// @code{.c}
/// const fix16_t depths[MODEL_CORNERS] = { FIX16(3.0), FIX16(4.0), FIX16(5.0), FIX16(6.0) };
/// fix16_t depth = model_face_depth(MODEL_DEPTH_MEAN, depths); // 4.5
/// @endcode
static inline fix16_t
model_face_depth(model_depth_t rule, const fix16_t depths[MODEL_CORNERS])
{
	fix16_t least = depths[0];
	fix16_t greatest = depths[0];
	int64_t sum = fix16_raw_to(depths[0]);

	// Each rule goes through the corners for its own number alone (#928).
	switch (rule) {
	case MODEL_DEPTH_LEAST:
		for (uint32_t c = 1; c < MODEL_CORNERS; c++) {
			least = (depths[c] < least) ? depths[c] : least;
		}
		return least;
	case MODEL_DEPTH_GREATEST:
		for (uint32_t c = 1; c < MODEL_CORNERS; c++) {
			greatest = (depths[c] > greatest) ? depths[c] : greatest;
		}
		return greatest;
	default:
		for (uint32_t c = 1; c < MODEL_CORNERS; c++) {
			sum += fix16_raw_to(depths[c]);
		}
		return fix16_raw_from((int32_t)(sum >> 2));
	}
}

/// A depth's key: its whole part, rounded down, its low 16 bits.
///
/// @param depth A depth, 16.16.
/// @return The depth's key: its whole part, rounded down, as a uint16_t.
///
/// ### Example
/// @code{.c}
/// uint16_t key = model_face_key(FIX16(46.5)); // 46
/// @endcode
static inline uint16_t
model_face_key(fix16_t depth)
{
	return (uint16_t)(fix16_raw_to(depth) >> MODEL_FIX16_SHIFT);
}

/// The near limit a face is compared with (model_view_t's near, near_whole and near_clip_shift): near, or its whole
/// part with near_whole, shifted right by near_clip_shift for a face with the near clip bit. With near_whole the
/// whole part is shifted in 16.16, so an odd one halved keeps its half: 69 gives 34.5.
///
/// @param view The view with the near limit and its options.
/// @param near_clip Whether the face has the near clip bit.
/// @return The near limit, 16.16.
///
/// ### Example
/// @code{.c}
/// model_view_t view = { .near = FIX16(69.0), .near_clip_shift = 1, .near_whole = true };
/// int64_t limit = model_near_limit(&view, true); // 34.5, in 16.16
/// @endcode
static inline int64_t
model_near_limit(const model_view_t *view, bool near_clip)
{
	const int32_t plane = fix16_raw_to(view->near);
	const int64_t near = view->near_whole ? (int64_t)(plane & ~MODEL_FIX16_FRACTION) : (int64_t)plane;

	return near_clip ? (near >> view->near_clip_shift) : near;
}

/// Whether a face of this depth is kept by the near and far limits (model_view_t's near, near_clip_shift,
/// near_whole, near_clip_fraction and far). The depth is taken as its key, the low 16 bits of its whole part, times
/// 2^16, and with near_clip_fraction and near_clip with its fraction under the key: so without them a key of 46
/// isn't at least a near of 46.175, and with near_whole it is.
///
/// @param depth The face's depth, 16.16 (model_face_depth).
/// @param near_clip Whether the face has the near clip bit.
/// @param view The view with the limits and their options.
/// @return true when the face's depth falls between the near and far limits.
///
/// ### Example
/// @code{.c}
/// const model_view_t view = { .near = FIX16(46.0), .far = FIX16(200.0) };
/// if (model_depth_drawn(FIX16(46.5), false, &view)) {
/// 	// the face is between the limits: draw it
/// }
/// @endcode
static inline bool
model_depth_drawn(fix16_t depth, bool near_clip, const model_view_t *view)
{
	const int64_t fraction = (near_clip && view->near_clip_fraction) ? (int64_t)(fix16_raw_to(depth) & MODEL_FIX16_FRACTION) : 0;
	const int64_t at = ((int64_t)model_face_key(depth) << MODEL_FIX16_SHIFT) | fraction;
	const int64_t near = model_near_limit(view, near_clip);

	if (near_clip) {
		if (at <= near) {
			return false;
		}
	} else if (at < near) {
		return false;
	}

	return (at <= view->far);
}

/// Whether all four corners of a face are outside a window (model_window_t, edges inside).
///
/// @param corners The face's four placed points, A to D.
/// @param window The rectangle, in the corners' frame.
/// @return true when no corner is inside.
///
/// ### Example
/// @code{.c}
/// extern const model_point_t *const corners[MODEL_CORNERS]; // a face's placed points, A to D
/// const model_window_t screen = { .left = 0, .top = 0, .right = 319, .bottom = 223 };
/// if (model_corners_outside(corners, &screen)) {
/// 	// no corner is on the screen
/// }
/// @endcode
static inline bool
model_corners_outside(const model_point_t *const corners[MODEL_CORNERS], const model_window_t *window)
{
	for (uint32_t c = 0; c < MODEL_CORNERS; c++) {
		if ((corners[c]->x >= window->left) && (corners[c]->x <= window->right) && (corners[c]->y >= window->top) &&
		    (corners[c]->y <= window->bottom)) {
			return false;
		}
	}

	return true;
}

/// Whether all four corners of a face are inside a window (model_window_t, edges inside).
///
/// @param corners The face's four placed points, A to D.
/// @param window The rectangle, in the corners' frame.
/// @return true when no corner is outside.
///
/// ### Example
/// @code{.c}
/// extern const model_point_t *const corners[MODEL_CORNERS]; // a face's placed points, A to D
/// const model_window_t vertices = { .left = -1024, .top = -1024, .right = 1023, .bottom = 1023 };
/// if (!model_corners_within(corners, &vertices)) {
/// 	// a corner the VDP1's command can't hold
/// }
/// @endcode
static inline bool
model_corners_within(const model_point_t *const corners[MODEL_CORNERS], const model_window_t *window)
{
	for (uint32_t c = 0; c < MODEL_CORNERS; c++) {
		if ((corners[c]->x < window->left) || (corners[c]->x > window->right) || (corners[c]->y < window->top) ||
		    (corners[c]->y > window->bottom)) {
			return false;
		}
	}

	return true;
}

/// Whether a face's back is seen, by the cull's rule, from its normal turned by the matrix's rotation and its
/// corner A after the matrix.
///
/// @param cull The culling rule: MODEL_CULL_NORMAL_Z or the dot-product rule.
/// @param normal The face's normal after the matrix's rotation.
/// @param corner_a The face's corner A after the matrix.
/// @return true when the face's back is seen and should be culled or lit differently.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t normal = FIX16_VEC3_INITIALIZER(0.0, 0.0, 1.0);
/// const fix16_vec3_t corner_a = FIX16_VEC3_INITIALIZER(10.0, 20.0, 30.0);
/// if (model_face_back(MODEL_CULL_NORMAL_POINT, &normal, &corner_a)) {
/// 	// the face's back is seen: cull it
/// }
/// @endcode
static inline bool
model_face_back(model_cull_t cull, const fix16_vec3_t *normal, const fix16_vec3_t *corner_a)
{
	if (cull == MODEL_CULL_NORMAL_Z) {
		return (normal->z >= 0);
	}

	const int64_t dot = (int64_t)fix16_raw_to(normal->x) * fix16_raw_to(corner_a->x) +
	    (int64_t)fix16_raw_to(normal->y) * fix16_raw_to(corner_a->y) +
	    (int64_t)fix16_raw_to(normal->z) * fix16_raw_to(corner_a->z);

	return (dot >= 0);
}

/// A point's screen coordinate by MODEL_PROJECTION_SHIFT.
///
/// @param v A coordinate, 16.16.
/// @return The coordinate shifted right by MODEL_FIX16_SHIFT, truncated to int16_t.
///
/// ### Example
/// @code{.c}
/// int16_t screen_x = model_shift_coord(FIX16(3.75)); // 3
/// @endcode
static inline int16_t
model_shift_coord(fix16_t v)
{
	return (int16_t)(fix16_raw_to(v) >> MODEL_FIX16_SHIFT);
}

/// The model's points through view's matrix and projection, into view's placed.
///
/// With MODEL_PROJECTION_PERSPECTIVE it divides with the DIVU: not from an interrupt handler (cpu/divu.h).
///
/// @param model The model whose points are to be placed.
/// @param view The view with its matrix and projection; the placed points are written into view->placed.
/// @return false: every point is within MODEL_PLACED_REACH dots of the projection's origin, across and down (from
///   -MODEL_PLACED_REACH to MODEL_PLACED_REACH - 1). true: some may not be, for a program that looks through them.
///
/// ### Example
/// @code{.c}
/// extern const model_t ship; // the program's model
/// static model_point_t placed[64]; // one per point of ship
/// fix16_mat43_t matrix;
/// fix16_mat43_identity(&matrix);
/// const model_view_t view = { .matrix = &matrix, .projection = MODEL_PROJECTION_SHIFT, .placed = placed };
/// if (model_points_place(&ship, &view)) {
/// 	// some point is far out: the program goes through placed
/// }
/// @endcode
extern bool model_points_place(const model_t *model, const model_view_t *view);

/// The model's faces drawn from the points view's placed holds already, model_draw's second half: a program that places
/// the points itself, moves some of them after model_points_place, or places them on one CPU and draws the faces on
/// the other, calls the two halves.
///
/// @param model The model to draw.
/// @param view The view with its matrix, its placed points, depth limits, cull rule, light and depth cue.
/// @param list The command list: take allocates each face's commands, put receives them when written.
///
/// ### Example
/// @code{.c}
/// extern const model_t ship; // the program's model
/// extern const model_view_t ship_view; // its matrix, projection, limits and placed points
/// extern uint16_t *commands_take(void *list, uint16_t key); // the program's command list
/// const model_list_t commands = { .take = commands_take };
/// model_points_place(&ship, &ship_view);
/// ship_view.placed[0].x += 8; // the program's own change to a corner on the screen
/// model_faces_draw(&ship, &ship_view, &commands);
/// @endcode
extern void model_faces_draw(const model_t *model, const model_view_t *view, const model_list_t *list);

/// The model drawn: its points placed (model_points_place), then each face in order, kept or left out by its depth,
/// its limits (model_depth_drawn), with the near clip bit its corners (near_clip_window) and its side, and each face
/// kept written in a command list's take gives, with its key:
///
///   CMDCTRL, CMDPMOD, CMDCOLR, CMDGRDA  the attribute's words, as they are
///   CMDCOLR                             with the light bit and a light, the attribute's colour lit by the face's
///                                       level (model_view_t's light)
///   CMDSRCA, CMDSIZE                    with the texture bit, the texture's two words
///   CMDPMOD, CMDGRDA                    with the depth cue bit and a depth cue, MODEL_PMOD_GOURAUD ORed in and the
///                                       cue's table and level (model_depth_cue_t)
///   CMDXA to CMDYD                      the corners A to D where the projection put them
///
/// and then list's put. The other words are what take gave. A face's back is looked at when it is drawn from one
/// side only or lit, and a face drawn from one side only whose back is seen is left out. A face left out, by its
/// limits or its side, leaves the key a later MODEL_DEPTH_PREVIOUS face takes as it was.
///
/// With MODEL_PROJECTION_PERSPECTIVE it divides with the DIVU: not from an interrupt handler (cpu/divu.h).
///
/// @param model The model to draw.
/// @param view The view with its matrix, projection, depth limits, cull rule, light and depth cue.
/// @param list The command list: take allocates each face's commands, put receives them when written.
///
/// ### Example
/// @code{.c}
/// extern const model_t ship; // the program's model
/// extern const model_view_t ship_view; // its matrix, projection, limits and placed points
/// extern uint16_t *commands_take(void *list, uint16_t key); // the program's command list
/// const model_list_t commands = { .take = commands_take };
/// model_draw(&ship, &ship_view, &commands);
/// @endcode
extern void model_draw(const model_t *model, const model_view_t *view, const model_list_t *list);

#ifdef __cplusplus
}
#endif

#endif /* _MIC3D_MODEL_DRAW_H_ */
