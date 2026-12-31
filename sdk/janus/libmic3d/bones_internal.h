/**
 *    Name:         bones_internal.h
 *    Description:  What bones.c, bones_scene.c and bones_faces.sx share of a model of bones (#1162)
 *    Version:      0.4.0
 *    Created:      29-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_BONES_INTERNAL_H_
#define _MIC3D_BONES_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp1/cmdt.h>

#include <mic3d/bones.h>

#define TURN_SHIFT		14
#define SCALE_SHIFT		12
#define BLEND_SHIFT		12
// A turned point is in 1/16 of a dot, and a place in 1/256.
#define DOT_SHIFT		4
#define PLACE_SHIFT		8
#define FINER			(PLACE_SHIFT - DOT_SHIFT)
// A point's part of the shift up that leaves a row's sum in MACH.
#define POINT_UP		4
#define RATIO_SHIFT		13
#define DOT_MOST		(BONES_DOTS_MAX << DOT_SHIFT)
#define NORMAL_NUMBERS		4
#define CORNERS			4

// CMDCTRL and CMDPMOD (ST-013-R3, 6.2 and 6.3): a command, its jump to CMDLINK, and end codes off. A polygon has no
// character, so its transparent dots are drawn; of a texture, colour 0 is no dot.
#define CTRL_SCALED		0x0001
#define CTRL_DISTORTED		0x0002
#define CTRL_POLYGON		0x0004
#define CTRL_JUMP		0x1000
#define CTRL_SKIP		0x5000
// What a loose sprite keeps of the program's CMDCTRL: END, the jump and the flips. Not the zoom point, at 0 for a
// scaled sprite given by two corners (ST-013-R3, 7.5, p.120).
#define CTRL_KEPT		0xF030
#define PMOD_POLYGON		0x00C0
#define PMOD_TEXTURE		0x0080
// CMDLINK counts 8 bytes, and a command table is 4 of them.
#define LINK_SHIFT		2

// A point on the screen, from its centre in 1/16 of a dot, and how far it is.
typedef struct dot {
	int16_t x, y;
	int32_t z;
} dot_t;

static_assert(sizeof(dot_t) == 8);
static_assert(sizeof(bones_face_t) == 16);
static_assert(sizeof(bones_bone_t) == 56);

// The points nearer than the near side, whose dot's x is their number here: where they are before the perspective.
typedef struct behind {
	uint32_t count;
	uint32_t most;
	int32_t (*places)[2];
} behind_t;

// What a CPU turns a model in: the program's memory.
typedef struct turning {
	int32_t *point;		// three
	bones_bone_t *bones;
	dot_t *dots;
} turning_t;

// The bones as the eye sees them, and the light in each bone's axes.
void __bones_turn(bones_bone_t *bones, const bones_camera_t *camera, const bones_pose_t *pose);
// The points on the screen: the part's, or all if it has none. True if one is nearer than the near side; behind, unless
// it is NULL, gets those.
bool __bones_points_turn(const turning_t *t, const bones_camera_t *camera, const bones_mesh_t *mesh,
	const bones_part_t *part, behind_t *behind);

// A command's words two by two: a bus access for each and not two.
typedef uint32_t __attribute__((may_alias)) pair_t;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define PAIR(first, second)	(((uint32_t)(first) << 16) | (uint16_t)(second))
#else
#define PAIR(first, second)	(((uint32_t)(second) << 16) | (uint16_t)(first))
#endif

// The VDP1 takes 11 bits, and a dot 16 with its fraction: a big model's points go out of both.
static inline int32_t __always_inline
_dot_clamp(int32_t v)
{
	return ((uint32_t)(v + DOT_MOST) <= (2 * DOT_MOST)) ? v : (v < 0) ? -DOT_MOST : DOT_MOST;
}

// The same as (across * ratio) >> RATIO_SHIFT, which on an SH-2 is a call to shift: 8 places up, and the high word of its
// product with a ratio that is the rest of them up.
static inline int32_t __always_inline
_perspective_get(int32_t across, int32_t ratio)
{
	return ((int64_t)(across << 8) * ratio) >> 32;
}

// All its points past one side of the screen, in one of its two directions: a sign that the four sums share.
static inline bool
_is_out(int32_t a, int32_t b, int32_t c, int32_t d, int32_t half)
{
	return (((a + half) & (b + half) & (c + half) & (d + half)) | ((half - a) & (half - b) & (half - c) & (half - d))) < 0;
}

static inline bool
_is_face_out(const bones_camera_t *camera, const dot_t *a, const dot_t *b, const dot_t *c, const dot_t *d)
{
	return (_is_out(a->x, b->x, c->x, d->x, camera->half_width << DOT_SHIFT) ||
	    _is_out(a->y, b->y, c->y, d->y, camera->half_height << DOT_SHIFT));
}

// A corner's two halves, x and y in 1/16 of a dot on a longword's address, in dots from the camera's centre: together, as
// bones_faces.sx does it.
static inline uint32_t __always_inline
_corner_get(const int16_t *at, int32_t centre_x, int32_t centre_y)
{
#if defined(__sh__)
	// Made positive they don't mix as they are shifted; what made them so goes away with the centre
	const uint32_t up = ((*(const pair_t *)at ^ 0x80008000UL) >> DOT_SHIFT) & 0x0FFF0FFFUL;
	const uint32_t from = ((uint32_t)(centre_x - (0x8000 >> DOT_SHIFT) - 1) << 16) +
	    (uint16_t)(centre_y - (0x8000 >> DOT_SHIFT));
	const uint32_t dots = up + from;

	// The lower half's carry, that the centre counts on, isn't there when it is less than 0
	return ((int16_t)dots < 0) ? (dots + 0x10000UL) : dots;
#else
	return PAIR((at[0] >> DOT_SHIFT) + centre_x, (at[1] >> DOT_SHIFT) + centre_y);
#endif
}

static inline int32_t __always_inline
_shade_get(int32_t base, int32_t darkest, const int16_t *light, const int8_t *n, bool from_behind)
{
	const int32_t lit = (light[0] * n[0]) + (light[1] * n[1]) + (light[2] * n[2]);
	// 15 places down, but 16 are one instruction. A two-sided face seen from behind is lit on the side it shows.
	const int32_t shade = (((base << 7) + (from_behind ? -lit : lit)) << 1) >> 16;

	return (shade < darkest) ? darkest : (shade >= BONES_SHADES) ? (BONES_SHADES - 1) : shade;
}

// Four times the dots nearer that a face's flags say (BONES_FACE_NEARER), in 1/16 of a dot: what comes off the sum of its
// four corners' distances, or off four times a ground's furthest. bones_faces.sx does the same.
static inline int32_t __always_inline
_nearer_get(const bones_face_t *f)
{
	return (f->flags & BONES_FACE_NEARER(~0)) << (1 + DOT_SHIFT);
}

static inline uint16_t
_code_get(const bones_pose_t *pose, const bones_face_t *f, int32_t shade)
{
	const int32_t darkest = pose->darkest;

	return (f->texture == 0) ? (pose->code + (f->color * (BONES_SHADES - darkest)) + shade - darkest) :
	    (pose->bank + ((f->color + (int32_t)((uint32_t)(shade - darkest) / BONES_TEXTURE_SHADES)) * 16));
}

// ---- A scene's faces: bones_scene.c gives them to bones_faces.sx, which reads these by their offsets.

typedef struct bones_faces {
	int32_t half_width, width;	// the camera's half and twice that, in 1/16 of a dot
	int32_t half_height, height;
	const bones_face_t *end;	// the one after the last
	void *command_end;
	uint32_t count;			// the commands'
	int16_t *chain;			// the nearest
	int32_t near;			// a corner before it is __bones_faces_near_add's; INT32_MIN if there is none
	uint32_t lit;			// 0: all have shade
	uint32_t ground;		// by its furthest corner, and not by the four
	const int16_t *lights;		// the first bone's, one in each sizeof(bones_bone_t) bytes
	int32_t base;			// the light's, 128 times
	int32_t darkest;
	int32_t shade;
	uint32_t number;		// the item's
	// From here on, by a second register: for what is drawn. A command's halves are in the upper 16 bits
	uint32_t textured, textured_mode, bank, character;
	const bones_texture_t *textures;	// the one before the first
	uint32_t flat, flat_mode, code, shades;
	// And once
	const bones_face_t *face;
	const dot_t *dots;
	const int8_t *normal;
	void *command;
	uint32_t centre;		// _centre_get's
	bones_scene_work_t *work;
	const bones_pose_t *pose;
} bones_faces_t;

// Turned faces to commands, each in its depth's chain, from count on: bones_faces.sx, or bones_scene.c's on the PC.
void __bones_faces_add(bones_faces_t *faces);
// One with a corner nearer than near. bones_faces.sx calls it, where the linker's optimizer doesn't look.
__attribute__((used, externally_visible)) void __bones_faces_near_add(bones_faces_t *faces, const bones_face_t *face,
	const int8_t *normal);

#endif /* !_MIC3D_BONES_INTERNAL_H_ */
