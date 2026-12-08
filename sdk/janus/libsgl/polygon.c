/**
 *    Name:         polygon.c
 *    Description:  SGL's models (#18, #271): slPutPolygon, slPutPolygonS, slPutPolygonX and slDispPolygon, and the
 *                  options of a face, slLight and slSetDepthLimit (#508), from spec/sgl/polygon.md, with each rule's
 *                  records in spec/sgl/records/
 *    Version:      0.4.2
 *    Created:      30-11-2026
 *    Modified:     06-12-2026 (0.2.0: in libsgl.a, with Single_Plane's value and only the flag's bit 0, #386)
 *                  07-12-2026 (0.2.1: each face drawn in its SpriteBuf entry, the words it doesn't write kept, #509)
 *                  07-12-2026 (0.3.0: the projection with the distance's fraction cleared, through Janus's
 *                  math3d_view_point_project, and near and far by the key alone, #507)
 *                  07-12-2026 (0.4.0: UseTexture, UseLight and UseDepth, slLight and slSetDepthLimit, #508)
 *                  07-12-2026 (0.4.1: #509's entries and #507/#508's faces joined)
 *                  08-12-2026 (0.4.2: the polygons' corner put first with all four outside, #526)
 *    Author:       Sebastian Toyos
 *
 *    A face's plane is ATTR's flag: Single_Plane 0 and Dual_Plane 1 (interface.json), and only its bit 0 counts
 *    (polygon.md, "The ATTR's flag").
 *
 *    A call keeps the matrix, the near plane and the screen's distance, and SGL reads the model after it returns
 *    (sprite.md, "When SGL reads a model"): here slSynch does, with the points transformed in Pbuffer, 16
 *    bytes each (MaxVertices of them, system.md). Each face drawn takes its entry of SpriteBuf then, slPutPolygon's
 *    from the half's start and slDispPolygon's from its end, and CMDLINK, CMDSRCA and CMDSIZE keep what the entry
 *    held (sprite.md, "Where a command is built", #386 item 12). //? slDispPolygon's faces take their entries
 *    after all the frame's sprites here: whether SGL gives them theirs among the sprites in call order isn't in
 *    spec/.
 *
 *    The rules polygon.md states since #386:
 *    - The projection: each point after the matrix keeps its 16.16 fraction; the scale f is the screen's distance
 *      with its fraction cleared, times 65536, over z, and each corner is x and y times f, divided by 2^32 and
 *      rounded down (735 of 735 quads). At z 100 a quad of 40 by 40 goes from -32 to 31, and the exact division
 *      would give 32. The division and the products are Janus's math3d_view_point_project (#484): only the
 *      distance's fraction cleared and the matrix's layout are SGL's.
 *    - Which side is the front: a Single_Plane face with perspective is drawn when its normal points at the eye,
 *      the dot product of the normal and the point its Vertices[0] names, both after the matrix, negative.
 *      Without perspective it is the normal's z.
 *    - Near and far are the key's: a face is drawn or not by its key alone, at least the near plane, or above 40
 *      with UseNearClip, and not past the near plane plus slWindow's fifth argument; its corners are never moved
 *      to a plane (576 faces).
 *    - The options in ATTR's sort byte (polygon.md, "Options in a model", slLight and slSetDepthLimit, #386): the
 *      command's words are the ATTR's (CMDCTRL its dir, CMDPMOD its atrb, CMDCOLR its color, CMDGRDA its gstb), and
 *      UseTexture adds the texture table entry's CGadr and HVsize in CMDSRCA and CMDSIZE; UseGouraud and
 *      UseNearClip change no word (UseNearClip changes the near plane, above). UseLight changes CMDCOLR by the
 *      light, and UseDepth puts Gouraud's bit in CMDPMOD and the depth's level in CMDGRDA. All of it is SGL's: the
 *      one hardware fact, CMDPMOD's Gouraud code (ST-013-R3, CMDPMOD's color calculation bits), is CL_Gouraud.
 *      //? Lit and UseDepth faces were measured one quad at a time: in a model of several faces, and with a
 *      texture or Gouraud, they aren't (polygon.md).
 *    //? A point further than 512 dots from the center isn't brought closer, as SGL does by a rule spec/ doesn't
 *    have.
 */

#include <stddef.h>
#include <stdint.h>

#include "sgl_internal.h"
#include "list_internal.h"

#ifndef SGL_HOST_TEST
#include <gamemath/math3d.h>
#endif

/* ATTR's sort byte: its SORT_ value (interface.json), the bits under UseTexture. */
#define SGL_SORT_MASK		(UseTexture - 1)

/* The projection takes the screen's distance with its fraction cleared (polygon.md, "The projection": after
 * slPerspective(DEGtoANG(60.0)) the distance is 01150000 where MsScreenDist holds 011535DB; with the fraction kept
 * 5 of the 735 quads miss). */
#define SGL_DIST_WHOLE_MASK	((FIXED)0xFFFF0000)

/* With UseNearClip a face is drawn when its key is above half the near plane (polygon.md, "Near and far are the
 * key's": above 40 with the near plane 80, 576 faces). Half is chosen over a fixed 40 because it also gives
 * slNearClipFlag's level 2 (polygon.md: a flat quad, whose key is its z, drawn at 25 and not at 20, near plane
 * 40). //? Level 3 isn't half (drawn at 25 and not at 20 where half is 10), and what UseNearClip's 40 follows
 * with another level isn't measured (polygon.md). */
#define SGL_NEAR_CLIP_SHIFT	1

/* slLight's rule (polygon.md, slLight, #386): d is the light turned into the model's axes times the face's normal,
 * and the index is (10000H - d) / 1000H from the front, (10000H + d) / 1000H from the back, rounded down and kept
 * from 0 to 31; each 5-bit channel c of the color becomes c + index - 16, kept from 0 to 31, and bit 15 stays
 * (300 quads with random colors, normals, turns and lights). */
#define SGL_LIGHT_ONE		0x10000
#define SGL_LIGHT_STEP_SHIFT	12
#define SGL_LIGHT_INDEX_MAX	31
#define SGL_LIGHT_INDEX_MIDDLE	16
#define SGL_CHANNEL_BITS	5
#define SGL_CHANNEL_MAX		0x1F
#define SGL_CHANNELS		3
#define SGL_COLOR_MSB		0x8000

/* The light before any slLight: //? slInitSystem's vector isn't in spec/. The quad facing the eye (normal (0, 0,
 * -1)) had CMDCOLR BDFF without the call, the same as after slLight((0, 0, 1)) (polygon.md, slLight): this is that
 * vector, which gives that index (31) to that face. */
#define SGL_LIGHT_START_Z	SGL_LIGHT_ONE

/* slSetDepthLimit's rule (polygon.md, slSetDepthLimit, #386): the level is the key minus near, shifted right by
 * depth - step, kept from 0 to 2 to the step minus 1, and before any call the levels are (0, 10, 5)'s, z / 32 up to
 * 31 (127 depths after each of 14 calls). */
#define SGL_DEPTH_START_NEAR	0
#define SGL_DEPTH_START_DEPTH	10
#define SGL_DEPTH_START_STEP	5
/* A shift of 32 or more is undefined in C: the key, 16 bits, is all shifted out by then. That is C's limit. */
#define SGL_DEPTH_SHIFT_MAX	32

/* The light slLight leaves, in the program's axes, and slSetDepthLimit's three values. Both are read when slSynch
 * draws the model, as SGL reads the model itself after the call (sprite.md, "When SGL reads a model"). //? Whether
 * SGL takes them in the call, as it takes the near plane, isn't measured: the light and the limits were set in
 * every frame before the drawing (polygon.md). */
static FIXED _sgl_light[SGL_MATRIX_COLS] = { 0, 0, SGL_LIGHT_START_Z };

static struct {
	uint32_t near;		/* in whole units, not 16.16 (polygon.md) */
	uint16_t depth;
	uint16_t step;
} _sgl_depth_limit = { SGL_DEPTH_START_NEAR, SGL_DEPTH_START_DEPTH, SGL_DEPTH_START_STEP };

/* //? slSetDepthTbl's second argument is the table number the level is added to (polygon.md: 8000H gave 8006 where 0
 * gave 0006), but what the call writes to VDP1 VRAM (252 bytes from 0x25C40002 for 32 colors) has no rule in spec/,
 * so slSetDepthTbl isn't written and the table number is always 0. */
#define SGL_DEPTH_TABLE		0

/* ATTR's flag: only bit 0 counts, 1 drawn from both sides and 0 from the front only; bits 1 to 7 changed nothing
 * (polygon.md, "The ATTR's flag", 1024 faces). Dual_Plane is that bit. */
#define SGL_PLANE_MASK		Dual_Plane

/* slDispPolygon's second argument: 0 uses the first ATTR for every face, and 1, 2, 3, 5 and 6 each face's own.
 * //? The other values aren't measured: each face's own. */
#define SGL_DISP_FIRST_ATTR	0

#define SGL_X	0
#define SGL_Y	1
#define SGL_Z	2

/* A point of the model being drawn, after the matrix: 16 bytes of Pbuffer. */
typedef struct {
	FIXED view[SGL_MATRIX_COLS];
	int16_t x;
	int16_t y;
} sgl_point_t;

#ifdef SGL_HOST_TEST
/* math3d_view_point_project's division and products on the PC (sdk/tests/sgl_list.py), whose divider is C's: the
 * quotient cut towards zero as the SH-2's. //? The divider's overflow, z 0 or a quotient past 32 bits, isn't
 * measured on the console (#519): here it is held at the end the quotient's sign gives. */
static void
_sgl_point_project(FIXED dist, sgl_point_t *point)
{
	const FIXED z = point->view[SGL_Z];
	const int64_t dividend = (int64_t)dist * SGL_FIXED_ONE;
	int64_t scale = (z == 0) ? ((dividend < 0) ? INT32_MIN : INT32_MAX) : (dividend / z);

	scale = (scale > INT32_MAX) ? INT32_MAX : ((scale < INT32_MIN) ? INT32_MIN : scale);
	point->x = (int16_t)(((int64_t)point->view[SGL_X] * scale) >> 32);
	point->y = (int16_t)(((int64_t)point->view[SGL_Y] * scale) >> 32);
}
#else
static void
_sgl_point_project(FIXED dist, sgl_point_t *point)
{
	const fix16_vec3_t view = {
		.x = point->view[SGL_X],
		.y = point->view[SGL_Y],
		.z = point->view[SGL_Z]
	};
	xform_t screen;

	math3d_view_point_project(dist, &view, &screen);
	point->x = screen.screen_point.x;
	point->y = screen.screen_point.y;
}
#endif

static void
_sgl_vector_turn(FIXED *out, const FIXED *in, sgl_model_t *model)
{
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		out[j] = _sgl_dot3(in[SGL_X], model->matrix[SGL_X][j], in[SGL_Y], model->matrix[SGL_Y][j],
		    in[SGL_Z], model->matrix[SGL_Z][j]);
	}
}

/* Each point after the matrix, in 16.16 (polygon.md, "The projection": its component k is the point times column k,
 * the products added in 64 bits with the translation times 65536, then divided by 65536 and rounded down, which is
 * _sgl_dot3 plus the translation), and where the projection puts it. Every point gets its place, the ones nearer
 * than the near plane too: a face drawn by its key keeps its corners where the projection puts them (polygon.md,
 * "Near and far are the key's"). //? A point at z 0 or behind the eye in a face that is drawn isn't measured: it
 * is divided like the others. */
static void
_sgl_points_place(sgl_point_t *points, const PDATA *data, sgl_model_t *model)
{
	const FIXED dist = model->screen_dist & SGL_DIST_WHOLE_MASK;

	for (uint32_t k = 0; k < data->nbPoint; k++) {
		sgl_point_t * const point = &points[k];

		_sgl_vector_turn(point->view, data->pntbl[k], model);
		for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
			point->view[j] += model->matrix[SGL_MATRIX_ROW_T][j];
		}

		if (model->perspective) {
			_sgl_point_project(dist, point);
		} else {
			point->x = (int16_t)(point->view[SGL_X] >> SGL_FIXED_SHIFT);
			point->y = (int16_t)(point->view[SGL_Y] >> SGL_FIXED_SHIFT);
		}
	}
}

static bool
_sgl_face_away(const POLYGON *face, const sgl_point_t *point, sgl_model_t *model)
{
	FIXED normal[SGL_MATRIX_COLS];

	_sgl_vector_turn(normal, face->norm, model);
	if (!model->perspective) {
		return (normal[SGL_Z] >= 0);
	}

	const int64_t dot = (int64_t)normal[SGL_X] * point->view[SGL_X] + (int64_t)normal[SGL_Y] * point->view[SGL_Y] +
	    (int64_t)normal[SGL_Z] * point->view[SGL_Z];

	return (dot >= 0);
}

/* The light's index for a face (SGL_LIGHT_ONE's rule): the light turned into the model's axes, component k row k of
 * the matrix times the light, then times the face's normal, each sum of three products divided by 65536 and rounded
 * down. Rounding each product on its own gives the same index in all 300 quads, so polygon.md doesn't tell them
 * apart: these are the sums polygon.md writes. */
static int32_t
_sgl_light_index(const POLYGON *face, bool away, const sgl_model_t *model)
{
	FIXED light[SGL_MATRIX_COLS];

	for (uint32_t k = 0; k < SGL_MATRIX_COLS; k++) {
		light[k] = _sgl_dot3(model->matrix[k][SGL_X], _sgl_light[SGL_X], model->matrix[k][SGL_Y], _sgl_light[SGL_Y],
		    model->matrix[k][SGL_Z], _sgl_light[SGL_Z]);
	}

	const FIXED d = _sgl_dot3(light[SGL_X], face->norm[SGL_X], light[SGL_Y], face->norm[SGL_Y], light[SGL_Z],
	    face->norm[SGL_Z]);
	/* Rounded down: an arithmetic shift of a 64-bit value, so a negative one goes down too. */
	const int64_t index = ((int64_t)SGL_LIGHT_ONE + (away ? d : -(int64_t)d)) >> SGL_LIGHT_STEP_SHIFT;

	return (index < 0) ? 0 : ((index > SGL_LIGHT_INDEX_MAX) ? SGL_LIGHT_INDEX_MAX : (int32_t)index);
}

/* The color with each of its three 5-bit channels moved by the light's index, kept from 0 to 31, and bit 15 as it
 * is. //? Measured with CL32KRGB and bit 15 at 1 only (polygon.md): the other color modes take the same rule here. */
static uint16_t
_sgl_light_color(uint16_t color, int32_t index)
{
	uint16_t lit = color & SGL_COLOR_MSB;

	for (uint32_t k = 0; k < SGL_CHANNELS; k++) {
		const uint32_t shift = k * SGL_CHANNEL_BITS;
		int32_t c = (int32_t)((color >> shift) & SGL_CHANNEL_MAX) + index - SGL_LIGHT_INDEX_MIDDLE;

		c = (c < 0) ? 0 : ((c > SGL_CHANNEL_MAX) ? SGL_CHANNEL_MAX : c);
		lit |= (uint16_t)((uint32_t)c << shift);
	}

	return lit;
}

/* The depth's level for a key (slSetDepthLimit's rule). //? Whether SGL takes the face's key or another z isn't
 * measured (the quads were flat: their corners and key agree). With depth below step every z measured, from 86 up,
 * gave the top level: here every key does. */
static uint16_t
_sgl_depth_level(uint16_t key)
{
	/* //? A step of 32 or more isn't measured: no top is taken (the level goes to CMDGRDA's 16 bits as it is), and
	 * the shift stays inside 64 bits. */
	const int64_t top = (_sgl_depth_limit.step >= SGL_DEPTH_SHIFT_MAX) ? (int64_t)UINT32_MAX :
	    ((int64_t)1 << _sgl_depth_limit.step) - 1;

	if (_sgl_depth_limit.depth < _sgl_depth_limit.step) {
		return (uint16_t)top;
	}

	const uint32_t shift = (uint32_t)(_sgl_depth_limit.depth - _sgl_depth_limit.step);
	const int64_t over = (int64_t)key - (int64_t)_sgl_depth_limit.near;
	const int64_t level = (over < 0) ? 0 : ((shift >= SGL_DEPTH_SHIFT_MAX) ? 0 : (over >> shift));

	return (uint16_t)((level > top) ? top : level);
}

/* Whether a face of this key is drawn (polygon.md, "Near and far are the key's", 576 faces): at least the near
 * plane, or above half of it with UseNearClip (SGL_NEAR_CLIP_SHIFT), and not past the near plane plus slWindow's
 * fifth argument. The key is a whole number and the planes keep their fraction: 46 isn't at least 46.175, slPerspective
 * (DEGtoANG(120.0))'s near plane. //? That comparison against a plane with a fraction, and a key exactly at the far
 * limit (175 was drawn and 200 wasn't with the limit 180), aren't measured: the far limit is taken as the sprites'
 * (sprite.md: the z equal to it is drawn). */
static bool
_sgl_key_drawn(uint16_t key, bool near_clip, FIXED near, int64_t far)
{
	const int64_t depth = (int64_t)key * SGL_FIXED_ONE;

	if (near_clip) {
		if (depth <= (near >> SGL_NEAR_CLIP_SHIFT)) {
			return false;
		}
	} else if (depth < near) {
		return false;
	}

	return (depth <= far);
}

/* polygon.md, "The depth of the key": the least z of the corners, the greatest, or the mean of the four, the
 * sum divided by 4 and rounded down. */
static FIXED
_sgl_face_depth(const FIXED depths[SGL_CORNERS], uint32_t sort)
{
	int64_t sum = 0;
	FIXED least = depths[0];
	FIXED greatest = depths[0];

	for (uint32_t k = 0; k < SGL_CORNERS; k++) {
		sum += depths[k];
		least = (depths[k] < least) ? depths[k] : least;
		greatest = (depths[k] > greatest) ? depths[k] : greatest;
	}

	switch (sort) {
	case SORT_MIN:
		return least;
	case SORT_MAX:
		return greatest;
	default:
		return (FIXED)(sum >> 2);
	}
}

static void
_sgl_model_draw(sgl_model_t *kept)
{
	sgl_model_t model = *kept;
	const PDATA * const data = model.data;
	const sgl_window_t * const window = _sgl_list_window_at(model.window);
	const int64_t far = _sgl_list_far_plane(window, model.near);
	sgl_point_t * const points = (sgl_point_t *)(uintptr_t)Pbuffer;
	bool drawn = false;
	uint16_t key = 0;

	_sgl_points_place(points, data, &model);

	for (uint32_t k = 0; k < model.faces; k++) {
		const POLYGON * const face = &data->pltbl[k];
		const ATTR * const attr = &data->attbl[model.own_attributes ? k : 0];
		const uint32_t sort = attr->sort & SGL_SORT_MASK;
		const sgl_point_t *corners[SGL_CORNERS];
		FIXED depths[SGL_CORNERS];

		for (uint32_t c = 0; c < SGL_CORNERS; c++) {
			corners[c] = &points[face->Vertices[c]];
			depths[c] = corners[c]->view[SGL_Z];
		}

		/* SORT_BFR has no key of its own: it takes the last drawn face's, and without one isn't drawn. */
		if ((sort == SORT_BFR) && !drawn) {
			continue;
		}

		const uint16_t face_key = (sort == SORT_BFR) ? key : (uint16_t)(_sgl_face_depth(depths, sort) >> SGL_FIXED_SHIFT);

		if (!_sgl_key_drawn(face_key, (attr->sort & UseNearClip) != 0, model.near, far)) {
			continue;
		}

		/* The side is looked at for a Single_Plane face, and for a lit one, whose index counts the normal the other
		 * way from the back (polygon.md, slLight). */
		const bool lit = (attr->sort & UseLight) != 0;
		const bool away = ((((attr->flag & SGL_PLANE_MASK) == Single_Plane) || lit) &&
		    _sgl_face_away(face, corners[0], &model));

		if (away && ((attr->flag & SGL_PLANE_MASK) == Single_Plane)) {
			continue;
		}
		key = face_key;
		drawn = true;

		uint16_t * const command = _sgl_list_face(&model, key);

		command[SGL_CMD_CTRL] = attr->dir;
		command[SGL_CMD_PMOD] = attr->atrb;
		command[SGL_CMD_COLR] = lit ? _sgl_light_color(attr->colno, _sgl_light_index(face, away, &model)) : attr->colno;
		command[SGL_CMD_GRDA] = attr->gstb;
		if ((attr->sort & UseTexture) != 0) {
			const TEXTURE * const texture = &_sgl_system.textures[attr->texno];

			command[SGL_CMD_SRCA] = texture->CGadr;
			command[SGL_CMD_SIZE] = texture->HVsize;
		}
		if ((attr->sort & UseDepth) != 0) {
			/* The quad's CMDPMOD 0028 became 002C: Gouraud's code. //? Only atrb with the color calculation bits
			 * at 0 (CL_Replace) was measured: they are ORed here. */
			command[SGL_CMD_PMOD] |= CL_Gouraud;
			command[SGL_CMD_GRDA] = (uint16_t)(SGL_DEPTH_TABLE + _sgl_depth_level(key));
		}
		for (uint32_t c = 0; c < SGL_CORNERS; c++) {
			command[SGL_CMD_XA + c * 2] = (uint16_t)corners[c]->x;
			command[SGL_CMD_YA + c * 2] = (uint16_t)corners[c]->y;
		}
		_sgl_list_corners_turn(command, window, true);
	}
}

/* The light's direction for UseLight faces, in the program's axes: each face turns it into its model's (polygon.md,
 * slLight). //? A light set with a matrix other than the unit one isn't measured (slLight came before slPushMatrix
 * there): the vector is kept as it is given. */
void
slLight(FIXED *direction)
{
	for (uint32_t k = 0; k < SGL_MATRIX_COLS; k++) {
		_sgl_light[k] = direction[k];
	}
}

/* The levels UseDepth faces get (polygon.md, slSetDepthLimit). //? Four calls stopped SGL's program
 * (slSetDepthLimit(0, 0, 5), and the frame after (0, 8, 12) and (1, 8, 20)): why isn't known, and here they don't. */
void
slSetDepthLimit(uint32_t near, uint16_t depth, uint16_t step)
{
	_sgl_depth_limit.near = near;
	_sgl_depth_limit.depth = depth;
	_sgl_depth_limit.step = step;
}

/* Returns 0 for the limits alone (sprite.md, "The limits"): a model whose faces are all turned away, too near or
 * off the screen returns 1. */
static bool
_sgl_model_add(const void *model, bool perspective, bool own_attributes)
{
	const PDATA * const data = model;
	/* slDispPolygon, the one without perspective, takes its faces' entries from the half's end (#509). */
	sgl_model_t * const kept = _sgl_list_model_take(data->nbPolygon, data->nbPoint, !perspective);

	if (kept == NULL) {
		return false;
	}
	if (data->nbPolygon == 0) {
		return true;
	}

	_sgl_list_model_draw_set(_sgl_model_draw);
	_sgl_matrix_copy(kept->matrix, SGL_CURRENT_MATRIX);
	kept->data = data;
	kept->screen_dist = _sgl_system.screen_dist;
	kept->near = _sgl_list_near_plane();
	kept->perspective = perspective;
	kept->own_attributes = own_attributes;

	return true;
}

bool
slPutPolygon(PDATA *model)
{
	return _sgl_model_add(model, true, true);
}

/* slPutPolygon's commands, word for word, in the models measured. //? In what it differs isn't in spec/. */
bool
slPutPolygonS(PDATA *model)
{
	return _sgl_model_add(model, true, true);
}

/* slPutPolygon's commands for flat faces. //? The light and the normals of the points change nothing in them,
 * and what they do to shaded ones isn't in spec/. */
void
slPutPolygonX(XPDATA *model, FIXED *light)
{
	(void)light;
	(void)_sgl_model_add(model, true, true);
}

bool
slDispPolygon(PDATA *model, uint16_t attributes)
{
	return _sgl_model_add(model, false, attributes != SGL_DISP_FIRST_ATTR);
}
