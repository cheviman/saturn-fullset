/**
 *    Name:         polygon.c
 *    Description:  SGL's models (#18, #271): slPutPolygon, slPutPolygonS, slPutPolygonX and slDispPolygon, and the
 *                  options of a face, slLight, slSetDepthLimit (#508) and slSetDepthTbl (#544), from spec/sgl/polygon.md, with each rule's
 *                  records in spec/sgl/records/, over libmic3d's model (mic3d/model_draw.h, #586)
 *    Version:      0.7.1
 *    Created:      30-11-2026
 *    Modified:     06-12-2026 (0.2.0: in libsgl.a, with Single_Plane's value and only the flag's bit 0, #386)
 *                  07-12-2026 (0.2.1: each face drawn in its SpriteBuf entry, the words it doesn't write kept, #509)
 *                  07-12-2026 (0.3.0: the projection with the distance's fraction cleared, through Janus's
 *                  math3d_view_point_project, and near and far by the key alone, #507)
 *                  07-12-2026 (0.4.0: UseTexture, UseLight and UseDepth, slLight and slSetDepthLimit, #508)
 *                  07-12-2026 (0.4.1: #509's entries and #507/#508's faces joined)
 *                  08-12-2026 (0.4.2: the polygons' corner put first with all four outside, #526)
 *                  08-12-2026 (0.5.0: slLight's colour and slSetDepthLimit's level are libmic3d's rules,
 *                  mic3d/shade_rules.h, with SGL's values, #580)
 *                  09-12-2026 (0.6.0: the model is drawn by libmic3d's model_draw, mic3d/model_draw.h, with SGL's choices
 *                  as its options and SGL's layouts and work area as its arguments; libsgl computes nothing, #586)
 *                  15-12-2026 (0.7.0: the near plane's whole part, UseNearClip's key with its fraction and its four
 *                  corners against the window, #543, #545; slSetDepthTbl, #544; slInitSystem's light, #546)
 *                  15-12-2026 (0.7.1: slLight's rule is polygon.md 0.3.5's, model_draw's turned normal, #820)
 *    Author:       Sebastian Toyos
 *
 *    A model is drawn by libmic3d's model_draw (mic3d/model_draw.h, #586, #484): the points through the matrix and the
 *    projection, a face's side, its key and its limits, its command's words. What stays here is SGL's: its types
 *    and their layouts handed to model_draw as they are (a POLYGON is a model_face_t, an ATTR's fields where
 *    _sgl_attribute_layout says, a TEXTURE's CGadr and HVsize), its work area (Pbuffer for the points, SpriteBuf's
 *    entries through list.c), and its choices among model_draw's options, each with the measurement that chose it.
 *    No difference against spec/ is left to mark as an SGL exception: every rule polygon.md states is one of
 *    model_draw's options. The one SGL exception of a face's command, the corner put first with all four outside the
 *    window, is list.c's (_sgl_list_corners_turn), called for each face as model_draw's put.
 *
 *    A face's plane is ATTR's flag: Single_Plane 0 and Dual_Plane 1 (interface.json), and only its bit 0 counts
 *    (polygon.md, "The ATTR's flag").
 *
 *    A call keeps the matrix, the near plane and the screen's distance, and SGL reads the model after it returns
 *    (sprite.md, "When SGL reads a model"): here slSynch does, with the points transformed in Pbuffer, 16
 *    bytes each (MaxVertices of them, system.md), model_point_t's size. Each face drawn takes its entry of SpriteBuf
 *    then, slPutPolygon's from the half's start and slDispPolygon's from its end, and CMDLINK, CMDSRCA and CMDSIZE
 *    keep what the entry held (sprite.md, "Where a command is built", #386 item 12). //? slDispPolygon's faces take
 *    their entries after all the frame's sprites here: whether SGL gives them theirs among the sprites in call
 *    order isn't in spec/.
 *
 *    SGL's choices among model_draw's options (polygon.md since #386):
 *    - The projection: with perspective (slPutPolygon, slPutPolygonS, slPutPolygonX), MODEL_PROJECTION_PERSPECTIVE
 *      with the screen's distance and its fraction cleared, distance_whole (polygon.md, "The projection", #543: the
 *      1024 quads of records/list_projection.txt; with the fraction kept 447 miss: after slPerspective(DEGtoANG(60.0))
 *      the distance is 01150000 where MsScreenDist holds 011535DB); each point after the matrix keeps its 16.16
 *      fraction. Without (slDispPolygon), MODEL_PROJECTION_SHIFT.
 *    - Which side is the front: with perspective, MODEL_CULL_NORMAL_POINT (the normal and the point its Vertices[0]
 *      names, both after the matrix); without, MODEL_CULL_NORMAL_Z (600 of 600 faces each).
 *    - The key's depth: ATTR's sort byte under SGL_SORT_MASK, SORT_BFR, SORT_MIN, SORT_MAX and SORT_CEN, which
 *      are MODEL_DEPTH_PREVIOUS, _LEAST, _GREATEST and _MEAN in that order (polygon.md, "The depth of the key").
 *    - Near and far are the key's (polygon.md, "Near and far are the key's", #543, and slNearClipFlag's "The rule at
 *      every level", #545): the key's whole part at least the near plane's whole part (near_whole), or with
 *      UseNearClip the key with its fraction (near_clip_fraction) above half the near plane's whole part
 *      (SGL_NEAR_CLIP_SHIFT) and not with its four corners outside the window (near_clip_window); and not past the
 *      near plane plus slWindow's fifth argument (list.c's far plane). Its corners are never moved to a plane.
 *    - The options in ATTR's sort byte (polygon.md, "Options in a model", slLight and slSetDepthLimit, #386): the
 *      command's words are the ATTR's (CMDCTRL its dir, CMDPMOD its atrb, CMDCOLR its color, CMDGRDA its gstb), and
 *      UseTexture adds the texture table entry's CGadr and HVsize in CMDSRCA and CMDSIZE; UseGouraud and
 *      UseNearClip change no word (UseNearClip changes the near plane, above). UseLight changes CMDCOLR by the
 *      light, and UseDepth puts Gouraud's bit in CMDPMOD and the depth's level in CMDGRDA: model_draw's light and
 *      depth cue, libmic3d's rules (mic3d/shade_rules.h, #580), with SGL's light, its limits and its table number.
 *      //? Lit and UseDepth faces were measured one quad at a time: in a model of several faces, and with a
 *      texture or Gouraud, they aren't (polygon.md). //? Only atrb with the colour calculation bits at 0
 *      (CL_Replace) was measured with UseDepth: the quad's CMDPMOD 0028 became 002C, and model_draw ORs the bit in.
 *    - slDispPolygon's second argument 0 gives every face the first ATTR: model_t's attribute_bytes 0.
 *    //? A point further than 512 dots from the center isn't brought closer, as SGL does by a rule spec/ doesn't
 *    have. //? A point at z 0 or behind the eye in a face that is drawn isn't measured: it is divided like the
 *    others.
 */

#include <stddef.h>
#include <stdint.h>

#include "sgl_internal.h"
#include "list_internal.h"

#include <gamemath/fix16/fix16_mat43.h>
#include <mic3d/model_draw.h>

/* ATTR's sort byte: its SORT_ value (interface.json), the bits under UseTexture. */
#define SGL_SORT_MASK		(UseTexture - 1)

/* SGL's sort values are model_draw's depth rules in the same order (SGL_SORT_MASK's comment). */
_Static_assert(((int)SORT_BFR == (int)MODEL_DEPTH_PREVIOUS) && ((int)SORT_MIN == (int)MODEL_DEPTH_LEAST) &&
    ((int)SORT_MAX == (int)MODEL_DEPTH_GREATEST) && ((int)SORT_CEN == (int)MODEL_DEPTH_MEAN),
    "SGL's sort values aren't model_depth_t's");

/* SGL's types as libmic3d's model reads them: a POLYGON is a model_face_t (its normal, then its four corners), a
 * POINT a fix16_vec3_t, an entry of Pbuffer a model_point_t (16 bytes, system.md), and a TEXTURE's CGadr and
 * HVsize CMDSRCA's and CMDSIZE's words one after the other. */
_Static_assert((sizeof(POLYGON) == sizeof(model_face_t)) && (offsetof(POLYGON, norm) == offsetof(model_face_t, normal)) &&
    (offsetof(POLYGON, Vertices) == offsetof(model_face_t, corners)), "a POLYGON isn't a model_face_t");
_Static_assert(sizeof(POINT) == sizeof(fix16_vec3_t), "a POINT isn't a fix16_vec3_t");
_Static_assert(offsetof(TEXTURE, HVsize) == (offsetof(TEXTURE, CGadr) + sizeof(uint16_t)),
    "a TEXTURE's HVsize doesn't follow its CGadr");
/* CMDPMOD's Gouraud code is the hardware's (ST-013-R3, CMDPMOD's colour calculation bits): SGL's CL_Gouraud and
 * the bit model_draw ORs in for UseDepth are the same. */
_Static_assert(CL_Gouraud == MODEL_PMOD_GOURAUD, "CL_Gouraud isn't CMDPMOD's Gouraud code");

/* The near plane N is the screen's distance shifted right by slZdspLevel's level (list.c). Without UseNearClip a
 * face is drawn when its key's whole part is at least N's whole part; with UseNearClip when its key, fraction
 * included, is above N's whole part halved, in 16.16 (69 gives 34.5), and not when its four corners are all outside
 * the window (polygon.md, slNearClipFlag, "The rule at every level", #545: the 8338 faces of
 * records/list_near_levels.txt at every level from 1 to 7 and both distances; N with its fraction misses 161 with
 * UseNearClip and 14 without, the key's whole part with UseNearClip 556, the corners left out 238; and "Near and far
 * are the key's", #543: the 828 faces of records/list_near_far.txt). Level 3's 25 and 20 of slNearClipFlag's first
 * measurement are the corners': at z 20 its four are outside.
 *
 * The far limit is the near plane plus slWindow's fifth argument (list.c), compared with the key's whole part, or
 * with UseNearClip with the key's fraction: SORT_CEN's 180.75 is drawn without UseNearClip and not with it, with
 * the limit 180 (polygon.md, "Near and far are the key's"). //? With a near plane that has a fraction, whether the
 * far limit takes its whole part isn't measured: the far faces were measured with the near plane 80.
 *
 * //? What an earlier frame changes in what is drawn nearer than the near plane isn't known (polygon.md,
 * slNearClipFlag, #818): here a face is drawn or not by the frame it is drawn in alone. */
#define SGL_NEAR_CLIP_SHIFT	1

/* slLight's rule (polygon.md 0.3.5, slLight, "The rule", #386, #546) is libmic3d's model_draw light
 * (light_level_turned_color, light_level_color): the face's normal turned by the matrix as the front test turns it,
 * negated for a face seen from the back, times the light negated, the three products added and floored by 2^16, is
 * d; the level is (10000H + d) / 1000H, floored and kept from 0 to 31, and each 5-bit channel c of the color becomes
 * c + level - 16, kept from 0 to 31, with bit 15 set whatever the color's is (300 quads with random colors, normals,
 * turns and lights; bit 15 by #508's 960 quads in four color modes; the roundings by records/list_light_turned.txt's
 * 960 quads under turned matrices, of which #386's text, the light turned into the model's axes times the normal,
 * misses 197).
 *
 * The light before any slLight is slInitSystem's, (0, 0, 10000H) exactly (polygon.md, slLight, "The light before any
 * slLight", #546): 783 UseLight faces drawn with no slLight call follow the rule with it, and it is the only light
 * with x and y from -1 to 1 and z within 256 of 10000H that gives all their CMDCOLR (records/list_light_start.txt). */
#define SGL_LIGHT_START_Z	SGL_FIXED_ONE

/* slSetDepthLimit's rule (polygon.md, slSetDepthLimit, #386) is libmic3d's depth level by a shift
 * (render_depth_shift_grda), model_draw's depth cue: 2^step levels over 2^depth keys from near, so the key minus
 * near shifted right by depth - step, kept from 0 to 2 to the step minus 1, and added to the table number; before
 * any call the levels are (0, 10, 5)'s, z / 32 up to 31 (127 depths after each of 14 calls). */
#define SGL_DEPTH_START_NEAR	0
#define SGL_DEPTH_START_DEPTH	10
#define SGL_DEPTH_START_STEP	5

/* The light slLight leaves, in the program's axes, and slSetDepthLimit's three values, as SGL gives them. Both are
 * read when slSynch draws the model, as SGL reads the model itself after the call (sprite.md, "When SGL reads a
 * model"). //? Whether SGL takes them in the call, as it takes the near plane, isn't measured: the light and the
 * limits were set in every frame before the drawing (polygon.md). */
static FIXED _sgl_light[SGL_MATRIX_COLS] = { 0, 0, SGL_LIGHT_START_Z };

static struct {
	uint32_t near;		/* in whole units, not 16.16 (polygon.md) */
	uint16_t depth;
	uint16_t step;
} _sgl_depth_limit = { SGL_DEPTH_START_NEAR, SGL_DEPTH_START_DEPTH, SGL_DEPTH_START_STEP };

/* The table number before any slSetDepthTbl: 0, a UseDepth face's CMDGRDA its level alone (polygon.md,
 * slSetDepthLimit: 0006 for the quad at z 200 with no call). */
#define SGL_DEPTH_TABLE_START	0

/* VDP1 VRAM's address on the bus (Janus's VDP1_VRAM(0), scu/map.h): slSetDepthTbl's tables go there, as the hardware
 * reads a Gouraud table from CMDGRDA times 8 bytes into it (ST-013-R3, 6.8, page 106). */
#define SGL_VDP1_VRAM		0x25C00000UL

/* slSetDepthTbl's table number, the one a UseDepth face's level is added to (polygon.md, slSetDepthTbl, #544). */
static uint16_t _sgl_depth_table = SGL_DEPTH_TABLE_START;

/* slDispPolygon's second argument: 0 uses the first ATTR for every face, and 1, 2, 3, 5 and 6 each face's own.
 * //? The other values aren't measured: each face's own. */
#define SGL_DISP_FIRST_ATTR	0

/* An ATTR as model_draw reads it. ATTR's flag: only bit 0 counts, 1 drawn from both sides and 0 from the front
 * only; bits 1 to 7 changed nothing (polygon.md, "The ATTR's flag", 1024 faces), so Dual_Plane is that bit. Its
 * sort byte: the SORT_ value under SGL_SORT_MASK and the Use bits (interface.json). */
static const model_attribute_layout_t _sgl_attribute_layout = {
	.plane_at = offsetof(ATTR, flag),
	.plane_double = Dual_Plane,
	.options_at = offsetof(ATTR, sort),
	.depth_mask = SGL_SORT_MASK,
	.texture = UseTexture,
	.light = UseLight,
	.depth_cue = UseDepth,
	.near_clip = UseNearClip,
	.texture_at = offsetof(ATTR, texno),
	.ctrl_at = offsetof(ATTR, dir),
	.pmod_at = offsetof(ATTR, atrb),
	.colr_at = offsetof(ATTR, colno),
	.grda_at = offsetof(ATTR, gstb)
};

/* SGL's layouts as gamemath's: a FIXED[3] vector is a fix16_vec3_t, three 32-bit words in the same order, and a
 * fix16_mat43_t's twelve words are a MATRIX's (its rotation's rows SGL's first three, transposed, math_internal.h). */
#define SGL_AS_VEC3(v)		((const fix16_vec3_t *)(const void *)(v))
#define SGL_MAT43_AS_MATRIX(m)	((FIXED (*)[SGL_MATRIX_COLS])(void *)(m))

_Static_assert(sizeof(fix16_mat43_t) == sizeof(sgl_matrix_t), "a fix16_mat43_t isn't a MATRIX's twelve words");

/* What model_draw's list is here: the model's faces go to its entries (list.c), in its window. */
typedef struct {
	const sgl_model_t *model;
	const sgl_window_t *window;
} sgl_faces_t;

static uint16_t *
_sgl_face_take(void *list, uint16_t key)
{
	const sgl_faces_t * const faces = list;

	return _sgl_list_face(faces->model, key);
}

/* The corner a polygon's command starts at, with SGL's exception for all four outside (list.c). */
static void
_sgl_face_put(void *list, uint16_t *command)
{
	const sgl_faces_t * const faces = list;

	_sgl_list_corners_turn(command, faces->window, true);
}

static void
_sgl_model_draw(sgl_model_t *kept)
{
	const PDATA * const data = kept->data;
	const sgl_faces_t faces = {
		.model = kept,
		.window = _sgl_list_window_at(kept->window)
	};
	const model_t model = {
		.points = SGL_AS_VEC3(data->pntbl),
		.points_count = data->nbPoint,
		.faces = data->pltbl,
		.faces_count = kept->faces,
		.face_bytes = sizeof(POLYGON),
		.attributes = data->attbl,
		.attribute_bytes = kept->own_attributes ? sizeof(ATTR) : 0,
		.layout = &_sgl_attribute_layout,
		.textures = _sgl_system.textures,
		.texture_bytes = sizeof(TEXTURE),
		.texture_words_at = offsetof(TEXTURE, CGadr)
	};
	const model_depth_cue_t depth_cue = {
		.near = _sgl_depth_limit.near,
		.range_log2 = _sgl_depth_limit.depth,
		.levels_log2 = _sgl_depth_limit.step,
		.table = _sgl_depth_table
	};
	/* The window as the corners see it: its clip about its center, edges in (sprite.md, "Inside and outside"). */
	const model_window_t window = {
		.left = (int16_t)(faces.window->left - faces.window->center_x),
		.top = (int16_t)(faces.window->top - faces.window->center_y),
		.right = (int16_t)(faces.window->right - faces.window->center_x),
		.bottom = (int16_t)(faces.window->bottom - faces.window->center_y)
	};
	const model_view_t view = {
		.matrix = &kept->matrix,
		.projection = kept->perspective ? MODEL_PROJECTION_PERSPECTIVE : MODEL_PROJECTION_SHIFT,
		.distance = kept->screen_dist,
		.distance_whole = true,
		.cull = kept->perspective ? MODEL_CULL_NORMAL_POINT : MODEL_CULL_NORMAL_Z,
		.near = kept->near,
		.near_clip_shift = SGL_NEAR_CLIP_SHIFT,
		.near_whole = true,
		.near_clip_fraction = true,
		.far = _sgl_list_far_plane(faces.window, kept->near),
		.near_clip_window = &window,
		.light = SGL_AS_VEC3(_sgl_light),
		.depth_cue = &depth_cue,
		.placed = (model_point_t *)(uintptr_t)Pbuffer
	};
	const model_list_t list = {
		.take = _sgl_face_take,
		.put = _sgl_face_put,
		.list = (void *)(uintptr_t)&faces
	};

	model_draw(&model, &view, &list);
}

/* The light's direction for UseLight faces, in the program's axes, kept as it is given: SGL keeps it negated, the
 * three components exactly, whatever the matrix at the call (polygon.md, "What slLight keeps", #546), and model_draw
 * negates it when it lights a face. //? What the faces get from a light set under a matrix other than the unit one
 * isn't measured (polygon.md, slLight). */
void
slLight(FIXED *direction)
{
	for (uint32_t k = 0; k < SGL_MATRIX_COLS; k++) {
		_sgl_light[k] = direction[k];
	}
}

/* The levels UseDepth faces get (polygon.md, slSetDepthLimit): libmic3d's levels by a shift, 2^step of them over
 * 2^depth keys from near. //? With depth below step the rule takes the key past near times 2^(step - depth): every z
 * measured, from 86 up, gave the top level, and so does that product, kept below 2^step, in all those calls
 * (0, 4, 5), (0, 1, 5), (0, 1, 8), (0, 2, 8) and (0, 4, 10); a key less than 2^depth past near isn't measured. //? Four calls stopped SGL's program (slSetDepthLimit(0, 0, 5), and
 * the frame after (0, 8, 12) and (1, 8, 20)): why isn't known, and here they don't. */
void
slSetDepthLimit(uint32_t near, uint16_t depth, uint16_t step)
{
	_sgl_depth_limit.near = near;
	_sgl_depth_limit.depth = depth;
	_sgl_depth_limit.step = step;
}

/* slSetDepthTbl's rule (polygon.md, slSetDepthTbl, #544): count Gouraud tables written into VDP1 VRAM before it
 * returns, from number * 8 on, table i with table[i] at all four corners as it is (libmic3d's model_depth_cue_table,
 * a level of one colour), and number the table number UseDepth faces add their level to, which isn't kept to count
 * (18 cases: every word and all 108 faces of records/list_depth_tbl.txt). The table is copied by the call, and count
 * isn't kept to 32 (33 and 64 wrote 33 and 64 tables). //? count 0, and tables past VDP1 VRAM's end, aren't
 * measured: here count 0 writes nothing and tables past the end are written at their address as given. */
void
slSetDepthTbl(uint16_t *table, uint16_t number, uint16_t count)
{
	for (uint32_t k = 0; k < count; k++) {
		uint16_t words[MODEL_DEPTH_CUE_TABLE_WORDS];
		const uint32_t address = SGL_VDP1_VRAM + (((uint32_t)number + k) * MODEL_DEPTH_CUE_TABLE_BYTES);

		model_depth_cue_table(table[k], words);
		for (uint32_t w = 0; w < MODEL_DEPTH_CUE_TABLE_WORDS; w++) {
			_sgl_bus_write16(address + (w * (uint32_t)sizeof(uint16_t)), words[w]);
		}
	}
	_sgl_depth_table = number;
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
	/* The current matrix in gamemath's layout: SGL's MATRIX holds the rotation transposed and the translation in
	 * the same twelve words (math_internal.h), so slGetMatrix's words are a fix16_mat43_t whose rotation, turned
	 * back, is the current one. */
	slGetMatrix(SGL_MAT43_AS_MATRIX(&kept->matrix));
	fix16_mat33_inplace_transpose(&kept->matrix.rotation);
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
