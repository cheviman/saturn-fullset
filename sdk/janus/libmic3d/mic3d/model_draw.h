/**
 *    Name:         model_draw.h
 *    Description:  A model of points and faces drawn through a matrix into the caller's command list (#586): the
 *                  points turned and moved by the matrix and projected by perspective or by a shift, a face culled
 *                  by its normal, its depth the least, the greatest or the mean of its corners, kept or left out by
 *                  a near and a far limit on its key, and its command written in the memory the caller's list
 *                  gives. Each choice is an option stated by its arithmetic. The rules are functions of their inputs
 *                  alone, so a program that works its faces out itself calls them on its own; model_draw
 *                  (model_draw.c) walks a model with them.
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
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

#ifndef _MIC3D_MODEL_DRAW_H_
#define _MIC3D_MODEL_DRAW_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

#include <mic3d/shade_rules.h>

#ifdef __cplusplus
extern "C" {
#endif

// A face is a quad: the VDP1 draws a polygon command from its four vertices, A to D (VDP1 User's Manual ST-013-R3,
// 6.3, Polygon Draw).
#define MODEL_CORNERS			4

// 16.16 fixed point: the whole part above bit 16.
#define MODEL_FIX16_SHIFT		16
// A distance's fraction, its low 16 bits: cleared when model_view_t's distance_whole is set.
#define MODEL_FIX16_FRACTION		0x0000FFFF

// A VDP1 command table's words (ST-013-R3, chapter 6, the command table): CMDCTRL at +00H, CMDPMOD +04H, CMDCOLR
// +06H, CMDSRCA +08H, CMDSIZE +0AH, CMDXA to CMDYD +0CH to +1AH, CMDGRDA +1CH, as words from the table's start.
#define MODEL_WORD_CTRL			0
#define MODEL_WORD_PMOD			2
#define MODEL_WORD_COLR			3
#define MODEL_WORD_SRCA			4
#define MODEL_WORD_SIZE			5
#define MODEL_WORD_XA			6
#define MODEL_WORD_GRDA			14
// A corner's two words, x then y.
#define MODEL_CORNER_WORDS		2

// CMDPMOD's colour calculation bits at 100B, Gouraud shading (ST-013-R3, 6.3, CMDPMOD, bits 2-0): bit 2, which the
// depth cue ORs in.
#define MODEL_PMOD_GOURAUD		0x0004

// A point after the matrix, in 16.16, and where the projection puts it, in whole dots: 16 bytes.
typedef struct model_point {
	fix16_vec3_t view;
	int16_t x;
	int16_t y;
} model_point_t;

// A face: its normal in the model's axes, then the numbers of its four corners in the model's points, A to D. A
// record of the caller's may be longer (model_t's face_bytes): the rest isn't read.
typedef struct model_face {
	fix16_vec3_t normal;
	uint16_t corners[MODEL_CORNERS];
} model_face_t;

// How the points after the matrix are put on the screen (model_view_t's projection):
//
//   MODEL_PROJECTION_PERSPECTIVE  gamemath's math3d_view_point_project(distance, view): the scale the distance
//                                 times 2^16 over z, cut towards zero by the CPU's divider, and x and y each times
//                                 the scale, divided by 2^32 and rounded down, their low 16 bits
//   MODEL_PROJECTION_SHIFT        x and y shifted right by 16, rounded down, their low 16 bits: one unit one dot,
//                                 with no perspective
//
// y is the view's, down the screen positive (math3d_view_point_project's): render_mesh_xform's -y is its own.
typedef enum model_projection {
	MODEL_PROJECTION_PERSPECTIVE,
	MODEL_PROJECTION_SHIFT
} model_projection_t;

// Which side of a face is seen (model_view_t's cull), from its normal n turned by the matrix's rotation, each
// component a row of the rotation dotted with the normal (fix16_mat33_vec3_mul: the 64-bit sum of the three
// products floored by 2^16):
//
//   MODEL_CULL_NORMAL_POINT  its back when n . p >= 0, p its corner A after the matrix (model_point_t's view): the
//                            64-bit sum of the three products, its sign alone. With perspective, the eye is at the
//                            origin, so the face is seen from the side its normal points to the eye
//   MODEL_CULL_NORMAL_Z      its back when n's z >= 0: the side seen along z, for a view with no perspective
//
// A face drawn from one side only (model_attribute_layout_t's plane_double clear) is left out when its back is
// seen; one drawn from both sides is drawn, and its side read by the light.
typedef enum model_cull {
	MODEL_CULL_NORMAL_POINT,
	MODEL_CULL_NORMAL_Z
} model_cull_t;

// A face's depth, from its four corners' z after the matrix (16.16), in sort_type_t's order:
//
//   MODEL_DEPTH_PREVIOUS  no depth of its own: the key of the face drawn before it in the model, and with none
//                         drawn before it the face isn't drawn
//   MODEL_DEPTH_LEAST     the least of the four
//   MODEL_DEPTH_GREATEST  the greatest of the four
//   MODEL_DEPTH_MEAN      the mean of the four: their 64-bit sum shifted right by 2, rounded down
//
// The key the face is sorted and kept by is the depth's whole part, rounded down, its low 16 bits
// (model_face_key). render_mesh_xform's SORT_TYPE_CENTER is the mean of corners A and C in its sort lists, not
// this one.
typedef enum model_depth {
	MODEL_DEPTH_PREVIOUS,
	MODEL_DEPTH_LEAST,
	MODEL_DEPTH_GREATEST,
	MODEL_DEPTH_MEAN
} model_depth_t;

// Where an attribute record's fields are, in bytes from its start, and which bits of its two bytes say what. Each
// word field is a uint16_t at an even offset.
typedef struct model_attribute_layout {
	// A byte whose plane_double bits, any of them set, draw the face from both sides.
	uint8_t plane_at;
	uint8_t plane_double;
	// A byte whose bits under depth_mask, which starts at bit 0, are the face's model_depth_t, and whose bits
	// texture, light, depth_cue and near_clip, each set, turn on what model_draw says of them.
	uint8_t options_at;
	uint8_t depth_mask;
	uint8_t texture;
	uint8_t light;
	uint8_t depth_cue;
	uint8_t near_clip;
	// The texture's number in the texture table (model_t's textures).
	uint8_t texture_at;
	// The words the face's command takes as they are: CMDCTRL, CMDPMOD, CMDCOLR and CMDGRDA.
	uint8_t ctrl_at;
	uint8_t pmod_at;
	uint8_t colr_at;
	uint8_t grda_at;
} model_attribute_layout_t;

// What a model is: its points (model's axes, 16.16), its faces and their attributes, in the caller's records.
typedef struct model {
	const fix16_vec3_t *points;
	uint32_t points_count;
	// faces_count records of face_bytes, a model_face_t at the start of each.
	const void *faces;
	uint32_t faces_count;
	uint32_t face_bytes;
	// One record of attribute_bytes for each face, laid out as layout says; with attribute_bytes 0 every face
	// takes the first.
	const void *attributes;
	uint32_t attribute_bytes;
	const model_attribute_layout_t *layout;
	// The textures, for a face with the texture bit: records of texture_bytes, the face's the one its texture
	// number gives, with CMDSRCA's word and then CMDSIZE's at texture_words_at. NULL when no face has the bit.
	const void *textures;
	uint32_t texture_bytes;
	uint32_t texture_words_at;
} model_t;

// The depth cue a face with the depth_cue bit takes (render_depth_shift_grda, mic3d/shade_rules.h, #580): its
// level from its key, 2^levels_log2 levels over 2^range_log2 keys from near (whole units), added to table, in
// CMDGRDA, and MODEL_PMOD_GOURAUD ORed into CMDPMOD.
typedef struct model_depth_cue {
	int64_t near;
	uint32_t range_log2;
	uint32_t levels_log2;
	uint16_t table;
} model_depth_cue_t;

// How a model is drawn.
typedef struct model_view {
	// The model's axes into the view's: a point p becomes R p + t, R the matrix's rotation and t its translation,
	// each component the 64-bit sum of a row's three products floored by 2^16, plus t's (fix16_mat43_pos3_mul).
	const fix16_mat43_t *matrix;
	model_projection_t projection;
	// MODEL_PROJECTION_PERSPECTIVE's distance from the eye to the screen, 16.16; with distance_whole its fraction
	// is cleared first (the distance & ~MODEL_FIX16_FRACTION: rounded down, for a distance above 0), so every
	// point is scaled by a whole number of units over its z.
	fix16_t distance;
	bool distance_whole;
	model_cull_t cull;
	// A face is kept when its key k, a whole number, has k * 2^16 >= near, or with the face's near_clip bit
	// k * 2^16 > (near >> near_clip_shift), and k * 2^16 <= far (model_key_drawn). near and far are 16.16, far 64
	// bits so near plus a far distance can't overflow; near_clip_shift 1 halves the near limit.
	fix16_t near;
	uint32_t near_clip_shift;
	int64_t far;
	// The light's direction for a face with the light bit, in the view's axes before the matrix (the program's):
	// turned into the model's by the rotation transposed and the face coloured by its one level
	// (light_level_one_color, mic3d/shade_rules.h), from the back for a face whose back is seen. NULL: no face is
	// lit.
	const fix16_vec3_t *light;
	// NULL: no face takes a depth cue.
	const model_depth_cue_t *depth_cue;
	// The caller's memory for the model's points after the matrix, points_count of them.
	model_point_t *placed;
} model_view_t;

// Where the faces' commands go: take gives the words of the next command for a face of that key, in the order the
// faces are drawn (draw_list_work_drawn, liblayer2d), never NULL; model_draw writes the words it says and leaves
// the others as take gave them. put, unless NULL, is called once they are written (draw_list_work_corners_start's
// corner turned first, say). list is the caller's, given back to both.
typedef uint16_t *(*model_take_t)(void *list, uint16_t key);
typedef void (*model_put_t)(void *list, uint16_t *command);

typedef struct model_list {
	model_take_t take;
	model_put_t put;
	void *list;
} model_list_t;

// A face's depth by its rule (MODEL_DEPTH_LEAST, _GREATEST or _MEAN; any other is taken as _MEAN), 16.16.
static inline fix16_t
model_face_depth(model_depth_t rule, const fix16_t depths[MODEL_CORNERS])
{
	int64_t sum = 0;
	fix16_t least = depths[0];
	fix16_t greatest = depths[0];

	for (uint32_t c = 0; c < MODEL_CORNERS; c++) {
		sum += depths[c];
		least = (depths[c] < least) ? depths[c] : least;
		greatest = (depths[c] > greatest) ? depths[c] : greatest;
	}

	switch (rule) {
	case MODEL_DEPTH_LEAST:
		return least;
	case MODEL_DEPTH_GREATEST:
		return greatest;
	default:
		return (fix16_t)(sum >> 2);
	}
}

// A depth's key: its whole part, rounded down, its low 16 bits.
static inline uint16_t
model_face_key(fix16_t depth)
{
	return (uint16_t)(depth >> MODEL_FIX16_SHIFT);
}

// Whether a face of key is kept by the near and far limits (model_view_t's near, near_clip_shift and far): the key
// is a whole number and the limits keep their fraction, so a key of 46 isn't at least a near of 46.175.
static inline bool
model_key_drawn(uint16_t key, bool near_clip, fix16_t near, uint32_t near_clip_shift, int64_t far)
{
	const int64_t depth = (int64_t)key << MODEL_FIX16_SHIFT;

	if (near_clip) {
		if (depth <= (int64_t)(near >> near_clip_shift)) {
			return false;
		}
	} else if (depth < near) {
		return false;
	}

	return (depth <= far);
}

// Whether a face's back is seen, by the cull's rule, from its normal turned by the matrix's rotation and its
// corner A after the matrix.
static inline bool
model_face_back(model_cull_t cull, const fix16_vec3_t *normal, const fix16_vec3_t *corner_a)
{
	if (cull == MODEL_CULL_NORMAL_Z) {
		return (normal->z >= 0);
	}

	const int64_t dot = (int64_t)normal->x * corner_a->x + (int64_t)normal->y * corner_a->y +
	    (int64_t)normal->z * corner_a->z;

	return (dot >= 0);
}

// A point's screen coordinate by MODEL_PROJECTION_SHIFT.
static inline int16_t
model_shift_coord(fix16_t v)
{
	return (int16_t)(v >> MODEL_FIX16_SHIFT);
}

// The model's points through view's matrix and projection, into view's placed.
extern void model_points_place(const model_t *model, const model_view_t *view);

// The model drawn: its points placed (model_points_place), then each face in order, kept or left out by its depth,
// its key's limits and its side, and each face kept written in a command list's take gives, with its key:
//
//   CMDCTRL, CMDPMOD, CMDCOLR, CMDGRDA  the attribute's words, as they are
//   CMDCOLR                             with the light bit and a light, the attribute's colour lit by the face's
//                                       level (model_view_t's light)
//   CMDSRCA, CMDSIZE                    with the texture bit, the texture's two words
//   CMDPMOD, CMDGRDA                    with the depth cue bit and a depth cue, MODEL_PMOD_GOURAUD ORed in and the
//                                       cue's table and level (model_depth_cue_t)
//   CMDXA to CMDYD                      the corners A to D where the projection put them
//
// and then list's put. The other words are what take gave. A face's back is looked at when it is drawn from one
// side only or lit, and a face drawn from one side only whose back is seen is left out. A face left out, by its
// limits or its side, leaves the key a later MODEL_DEPTH_PREVIOUS face takes as it was.
extern void model_draw(const model_t *model, const model_view_t *view, const model_list_t *list);

#ifdef __cplusplus
}
#endif

#endif /* _MIC3D_MODEL_DRAW_H_ */
