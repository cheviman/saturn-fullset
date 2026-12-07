/**
 *    Name:         polygon.c
 *    Description:  SGL's flat models (#18, #271): slPutPolygon, slPutPolygonS, slPutPolygonX and slDispPolygon, from
 *                  spec/sgl/polygon.md, with each rule's records in spec/sgl/records/
 *    Version:      0.2.1
 *    Created:      30-11-2026
 *    Modified:     06-12-2026 (0.2.0: in libsgl.a, with Single_Plane's value and only the flag's bit 0, #386)
 *                  07-12-2026 (0.2.1: each face drawn in its SpriteBuf entry, the words it doesn't write kept, #509)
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
 *    Two rules every flat model of the records follows, which polygon.md states since #386:
 *    - The projection: the scale is the screen's distance over z, cut to 16.16, and each coordinate times it is
 *      rounded down. At z 100 a quad of 40 by 40 goes from -32 to 31, and the exact division would give 32.
 *      //? polygon.md clears the distance's fraction first: the same while the distance is slInitSystem's 160.0,
 *      the only one libsgl has, since slPerspective isn't written (#386).
 *    - Which side is the front: a Single_Plane face with perspective is drawn when its normal points at the eye,
 *      the dot product of the normal and the point its Vertices[0] names, both after the matrix, negative.
 *      Without perspective it is the normal's z.
 *    //? Textured, lit, shaded and depth-shaded faces, and UseNearClip: their options in ATTR's sort byte aren't
 *    looked at, and the command is the flat one; polygon.md's "Options in a model" (#386) isn't followed yet. A
 *    point further than 512 dots from the center isn't brought closer, as SGL does by a rule spec/ doesn't have.
 */

#include <stddef.h>
#include <stdint.h>

#include "sgl_internal.h"
#include "list_internal.h"

#ifndef SGL_HOST_TEST
#include <cpu/divu.h>
#endif

/* ATTR's sort byte: its SORT_ value (interface.json), the bits under UseTexture. */
#define SGL_SORT_MASK		(UseTexture - 1)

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

/* a / b in 16.16, cut towards zero. */
static FIXED
_sgl_ratio_fixed(FIXED a, FIXED b)
{
#ifdef SGL_HOST_TEST
	return (FIXED)(((int64_t)a * SGL_FIXED_ONE) / b);
#else
	cpu_divu_fix16_set(a, b);

	return (FIXED)cpu_divu_quotient_get();
#endif
}

static void
_sgl_vector_turn(FIXED *out, const FIXED *in, sgl_model_t *model)
{
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		out[j] = _sgl_dot3(in[SGL_X], model->matrix[SGL_X][j], in[SGL_Y], model->matrix[SGL_Y][j],
		    in[SGL_Z], model->matrix[SGL_Z][j]);
	}
}

static void
_sgl_points_place(sgl_point_t *points, const PDATA *data, sgl_model_t *model)
{
	for (uint32_t k = 0; k < data->nbPoint; k++) {
		sgl_point_t * const point = &points[k];

		_sgl_vector_turn(point->view, data->pntbl[k], model);
		for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
			point->view[j] += model->matrix[SGL_MATRIX_ROW_T][j];
		}

		/* A point at the near plane or nearer keeps its face from being drawn, so it needs no place. */
		if (point->view[SGL_Z] <= model->near) {
			point->x = 0;
			point->y = 0;
			continue;
		}

		const FIXED scale = model->perspective ?
		    _sgl_ratio_fixed(model->screen_dist, point->view[SGL_Z]) : SGL_FIXED_ONE;

		point->x = (int16_t)(_sgl_mul(point->view[SGL_X], scale) >> SGL_FIXED_SHIFT);
		point->y = (int16_t)(_sgl_mul(point->view[SGL_Y], scale) >> SGL_FIXED_SHIFT);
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

/* The face's corners and the z its key comes from, or false when a corner is out of the depths that are drawn.
 * //? Only models wholly nearer than the near plane are measured, and one quad past slWindow's depth: a face
 * with some of its corners out isn't drawn here. */
static bool
_sgl_face_depths(FIXED depths[SGL_CORNERS], const sgl_point_t *corners[SGL_CORNERS], FIXED near, int64_t far)
{
	for (uint32_t k = 0; k < SGL_CORNERS; k++) {
		depths[k] = corners[k]->view[SGL_Z];
		if ((depths[k] <= near) || (depths[k] > far)) {
			return false;
		}
	}

	return true;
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
		}

		/* SORT_BFR has no key of its own: it takes the last drawn face's, and without one isn't drawn. */
		if (((sort == SORT_BFR) && !drawn) || !_sgl_face_depths(depths, corners, model.near, far) ||
		    (((attr->flag & SGL_PLANE_MASK) == Single_Plane) && _sgl_face_away(face, corners[0], &model))) {
			continue;
		}
		if (sort != SORT_BFR) {
			key = (uint16_t)(_sgl_face_depth(depths, sort) >> SGL_FIXED_SHIFT);
		}
		drawn = true;

		uint16_t * const command = _sgl_list_face(&model, key);

		command[SGL_CMD_CTRL] = attr->dir;
		command[SGL_CMD_PMOD] = attr->atrb;
		command[SGL_CMD_COLR] = attr->colno;
		command[SGL_CMD_GRDA] = attr->gstb;
		for (uint32_t c = 0; c < SGL_CORNERS; c++) {
			command[SGL_CMD_XA + c * 2] = (uint16_t)corners[c]->x;
			command[SGL_CMD_YA + c * 2] = (uint16_t)corners[c]->y;
		}
		_sgl_list_corners_turn(command, window);
	}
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
