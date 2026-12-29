/**
 *    Name:         polygon.c
 *    Description:  SGL's models (#18, #271): slPutPolygon, slPutPolygonS, slPutPolygonX and slDispPolygon, and the
 *                  options of a face, slLight, slSetDepthLimit (#508) and slSetDepthTbl (#544), and slPutPolygonX's Gouraud
 *                  tables (#933), from spec/sgl/polygon.md, with each rule's records in spec/sgl/records/, over
 *                  libmic3d's model (mic3d/model_draw.h, #586)
 *    Version:      0.13.0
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
 *                  22-12-2026 (0.8.0: the current matrix copied as libsgl holds it, in gamemath's rows, with no
 *                  transpose at the call or at the draw, #670)
 *                  24-12-2026 (0.9.0: slInitGouraud, slSetGouraudTbl, slSetGouraudColor and slGouraudTblCopy, and
 *                  slPutPolygonX's light, #933)
 *                  24-12-2026 (0.9.1: the lights in memory of their own, which only a program with slInitGouraud
 *                  links, #933)
 *                  24-12-2026 (0.9.2: slGouraudTblCopy by the SCU's DMA, #933)
 *                  25-12-2026 (0.10.0: a lit face with a texture, by slInitSystem's 32 greys, #508)
 *                  25-12-2026 (0.10.1: slSetDepthLimit's last key with depth below step, #626)
 *                  25-12-2026 (0.11.0: the points far out brought closer, and slNearClipFlag, #386)
 *                  25-12-2026 (0.12.0: the points placed in the call, #1043, and the faces drawn by the two SH-2s, #1044)
 *                  29-12-2026 (0.13.0: after slNearClipFlag(0), a UseNearClip face with a corner out of the VDP1's
 *                  range isn't drawn; the least z is polygon.md's, #1056)
 *    Author:       Sebastian Toyos
 *
 *    A model is drawn by libmic3d's model_draw (mic3d/model_draw.h, #586, #484): the points through the matrix and the
 *    projection, a face's side, its key and its limits, its command's words. What stays here is SGL's: its types
 *    and their layouts handed to model_draw as they are (a POLYGON is a model_face_t, an ATTR's fields where
 *    _sgl_attribute_layout says, a TEXTURE's CGadr and HVsize), its work area (Pbuffer for the points, SpriteBuf's
 *    entries through list.c), and its choices among model_draw's options, each with the measurement that chose it.
 *    Every rule polygon.md states of a face is one of model_draw's options but two, which are SGL exceptions: the
 *    points far out, moved between placing the points and drawing the faces (_sgl_point_bring), and the corner put
 *    first with all four outside the window, list.c's (_sgl_list_corners_turn), called for each face as model_draw's
 *    put.
 *
 *    A face's plane is ATTR's flag: Single_Plane 0 and Dual_Plane 1 (interface.json), and only its bit 0 counts
 *    (polygon.md, "The ATTR's flag").
 *
 *    A call places the model's points in Pbuffer, 16 bytes each (MaxVertices of them, system.md), model_point_t's size,
 *    and keeps the matrix's rotation, the near plane, the light and the depth's limits: a point changed after the call
 *    isn't seen in the frame. The faces and their ATTRs are read after it returns, by the slave SH-2 from then on and by
 *    slSynch if some are left (sprite.md, "When SGL reads a model", #1043, #1044). Each face drawn takes its entry of
 *    SpriteBuf then, slPutPolygon's from the half's start and slDispPolygon's from its end, and CMDLINK, CMDSRCA and CMDSIZE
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
 *      near plane plus slWindow's fifth argument (list.c's far plane). Its corners are never moved to a plane. After
 *      slNearClipFlag(0), UseNearClip also leaves out a face with a corner the VDP1's command can't hold
 *      (near_clip_within, SGL_CORNER_MIN and SGL_CORNER_MAX).
 *    - The options in ATTR's sort byte (polygon.md, "Options in a model", slLight and slSetDepthLimit, #386): the
 *      command's words are the ATTR's (CMDCTRL its dir, CMDPMOD its atrb, CMDCOLR its color, CMDGRDA its gstb), and
 *      UseTexture adds the texture table entry's CGadr and HVsize in CMDSRCA and CMDSIZE; UseGouraud and
 *      UseNearClip change no word (UseNearClip changes the near plane, above). UseLight changes CMDCOLR by the
 *      light, and UseDepth puts Gouraud's bit in CMDPMOD and the depth's level in CMDGRDA: model_draw's light and
 *      depth cue, libmic3d's rules (mic3d/shade_rules.h, #580), with SGL's light, its limits and its table number.
 *      A lit face with a texture keeps its CMDCOLR and takes one of slInitSystem's 32 greys (SGL_LIGHT_TABLES, #508).
 *      UseDepth's level wins over the gstb of a face with UseGouraud, and UseGouraud alone puts no bit in CMDPMOD
 *      (polygon.md, "The other mixes", #934). //? Lit and UseDepth faces were measured one quad at a time: in a model
 *      of several faces they aren't (polygon.md).
 *    - slPutPolygonX's faces with UseGouraud get their colours in the program's table: model_draw's model_gouraud_t
 *      (slInitGouraud, below).
 *    - slDispPolygon's second argument 0 gives every face the first ATTR: model_t's attribute_bytes 0.
 *    - A point nearer than a quarter of the near plane, or behind the eye, is taken at that z (SGL_LEAST_Z_SHIFT):
 *      model_draw's least_z.
 */

#include <stddef.h>
#include <stdint.h>

#include "sgl_internal.h"
#include "list_internal.h"
#include "math_internal.h"

#include <gamemath/fix16/fix16_mat43.h>
#include <mic3d/model_draw.h>
#ifndef SGL_HOST_TEST
#include <scu/dma.h>
#include <scu/map.h>
#include <cpu/cache.h>
/* Written by one SH-2 and read by the other: in the cache-through partition. */
#include <cpu/dual.h>
#define SGL_BOTH_CPUS		__uncached
#define SGL_CPU()		((uint32_t)cpu_dual_executor_get())
/* An address through the cache-through partition: what the other SH-2 writes is read from memory. */
#define SGL_UNCACHED(address)	((uint8_t *)((uintptr_t)(address) | CPU_CACHE_THROUGH))
#else
#define SGL_BOTH_CPUS
#define SGL_CPU()		UINT32_C(0)
#define SGL_UNCACHED(address)	(address)
#endif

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

/* The least z a point is projected with, the near plane shifted right by this, with its fraction: 20.0 after
 * slInitSystem (polygon.md, "The least z of a point", #1056: the quarter of records/list_least_z.txt's quads at the
 * seven levels and both distances; a half in its place misses 2560 of 3008 corners, an eighth 1120). Points behind the
 * eye too. The points far out are brought closer after it. slDispPolygon's points have no projection to limit.
 * A face's key takes it as this z as well: records/near_clip.txt's quad at z 60 turned 2400H is drawn, its mean past
 * 80 with the two near corners at 20.0 and not with their own. //? polygon.md says the key isn't changed by it, but
 * with the z of the matrix in the key near_clip.txt misses 15 faces; list_least_z.txt's quads use SORT_MAX, where
 * neither shows. */
#define SGL_LEAST_Z_SHIFT	2

/* After slNearClipFlag(0) a UseNearClip face with a corner outside these, in dots from the projection's origin, isn't
 * drawn (polygon.md, slNearClipFlag, "With 0, UseNearClip and a corner very far out", #1056: records/list_near_out.txt).
 * They are the VDP1's vertex range (ST-013-R3, 6.7, page 105). With the flag at 1 the point is brought inside
 * SGL_REACH first, and without UseNearClip SGL draws it as it is. //? Two or more corners out, another window or
 * resolution than slInitSystem's, and slDispPolygon aren't measured: the same here, slDispPolygon without the limit. */
#define SGL_CORNER_MIN		(-1024)
#define SGL_CORNER_MAX		1023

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

/* A lit face with a texture (polygon.md, slLight, "A lit face with a texture", #934; the 288 faces of
 * records/lit_texture.txt): CMDCOLR as the ATTR has it, and in CL16Look and CL32KRGB the light's level in CMDGRDA, from
 * the first of the 32 greys slInitSystem writes at 0x25C7FF00 (system.md, "Beyond the tables"; Janus's
 * first_state_base_vdp1_greys), with Gouraud's bit in CMDPMOD, over UseDepth's level and UseGouraud's gstb; in CL16Bnk
 * and CL256Bnk nothing. It is model_draw's light_tables, whose two colour modes are those two. //? CL64Bnk and
 * CL128Bnk aren't measured: palette codes, so no light, as in the other two banks. */
#define SGL_LIGHT_TABLES	0xFFE0
_Static_assert((CL16Look == MODEL_PMOD_MODE_LOOKUP) && (CL32KRGB == MODEL_PMOD_MODE_RGB),
    "CL16Look and CL32KRGB aren't CMDPMOD's colour modes 1 and 5");

/* slSetDepthLimit's rule (polygon.md, slSetDepthLimit, #386) is libmic3d's depth level by a shift
 * (render_depth_shift_grda), model_draw's depth cue: 2^step levels over 2^depth keys from near, so the key minus
 * near shifted right by depth - step, kept from 0 to 2 to the step minus 1, and added to the table number; before
 * any call the levels are (0, 10, 5)'s, z / 32 up to 31 (127 depths after each of 14 calls).
 *
 * With depth below step (polygon.md, "Depth below step", #626) SGL has two answers: 0 up to near, and the top level from
 * the range's last key, near + 2^depth - 1, on, which is model_draw's last_key_top. In between SGL has none: the
 * slSynch after the face never returns. Here the shift goes on there, to the left, so the program doesn't stop: the
 * levels between 0 and the top one, evenly spread (records/depth_near.txt: the 81 levels it has; the 20 faces that stop
 * aren't compared). */
#define SGL_DEPTH_START_NEAR	0
#define SGL_DEPTH_START_DEPTH	10
#define SGL_DEPTH_START_STEP	5

/* The light slLight leaves, in the program's axes, and slSetDepthLimit's three values, as SGL gives them. Both are
 * taken in the model's call, as the near plane and the matrix are: the faces are drawn by the slave from then on, so
 * the values a later call leaves can't be theirs. //? Whether SGL takes them in the call isn't measured: the light and
 * the limits were set in every frame before the drawing (polygon.md). */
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
/* slGouraudTblCopy's SCU DMA level, and an address without the SH-2's three cache bits (SH7604 Hardware Manual 8.1). */
#define SGL_GOURAUD_DMA_LEVEL	0
#define SGL_PHYSICAL_MASK	0x1FFFFFFFUL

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
	.grda_at = offsetof(ATTR, gstb),
	.gouraud = UseGouraud
};

/* slPutPolygonX's Gouraud shading (polygon.md, slInitGouraud, "How a polygon gets its colors", #250: the 960 words of
 * records/gouraud.txt's 240 cases) is model_draw's model_gouraud_t: the light turned into the model's axes, a level for
 * each vertex, and the colours by level in the entry (gstb less slInitGouraud's third argument) of the program's
 * table. What is SGL's here: the 32 colours by default, one step a level from the brightest down, bit 15 at 0, and
 * whose table and levels they are. */
#define SGL_GOURAUD_COLORS	32
/* slSetGouraudColor(C_RGB(31, 31, 31)), the table slInitGouraud goes back to. */
#define SGL_GOURAUD_START	0x7FFF
#define SGL_CHANNEL_BITS	5
#define SGL_CHANNEL_MAX		0x1F
#define SGL_CHANNELS		3

/* A GOURAUDTBL is a table of model_gouraud_t's, the VDP1's four colours. */
_Static_assert(sizeof(GOURAUDTBL) == (MODEL_DEPTH_CUE_TABLE_WORDS * sizeof(uint16_t)), "a GOURAUDTBL isn't 4 colours");

/* slSetGouraudColor's 32 colours, and what the shading is worked out with: its light is each model's. No table before
 * slInitGouraud. */
static uint16_t _sgl_gouraud_made[SGL_GOURAUD_COLORS];
static model_gouraud_t _sgl_gouraud = { .colors = _sgl_gouraud_made };
/* The light and the colours of each of the frame's models, by its place in the frame. Reached only through _sgl_lights,
 * which slInitGouraud alone sets, so the linker leaves these 8 KB out of a program that shades nothing: in sgl_model_t
 * every program had them in its .bss, and one of sgl_list.py's no longer ended below SGL's system area. */
typedef struct {
	FIXED light[SGL_MATRIX_COLS];
	const uint16_t *colors;
} sgl_shade_t;
static sgl_shade_t _sgl_lights_kept[SGL_MODELS];
static sgl_shade_t *_sgl_lights;

/* The count of the program's tables a frame's drawing gave colours to, and the frame's number (list.c's count of
 * closes), by each SH-2: the last one drawn and the one being drawn. */
#define SGL_SHADED_FRAMES	2
#define SGL_CPUS		2
typedef struct {
	uint32_t frame;
	uint32_t count;
} sgl_shaded_t;
static volatile sgl_shaded_t _sgl_shaded[SGL_SHADED_FRAMES][SGL_CPUS] SGL_BOTH_CPUS;

/* The points whose levels a part of a shaded model works out: some 60 cycles each, about a part of faces' work. */
#define SGL_PART_POINTS		48

/* SGL's layouts as gamemath's: a FIXED[3] vector is a fix16_vec3_t, three 32-bit words in the same order. */
#define SGL_AS_VEC3(v)		((const fix16_vec3_t *)(const void *)(v))

/* What model_draw's list is here: the model's faces go to its entries (draw_list_work.h), in its window. */
typedef struct {
	const sgl_window_t *window;
	uint32_t slot;
	/* The parts, with perspective the ones the two SH-2s share: the points' of a shaded model first, then the faces'. */
	sgl_model_t *kept;
	draw_list_work_part_t part;
	uint32_t parts;
	uint32_t points;		/* the points the parts work out */
	uint32_t points_parts;
	const model_gouraud_t *gouraud;
	volatile sgl_shaded_t *shaded;
	uint32_t frame;
	uint32_t counted;		/* the count shaded has */
} sgl_faces_t;

/* This SH-2's next part, the one before drawn. */
static bool
_sgl_part_next(void *list, model_part_t *part)
{
	sgl_faces_t * const faces = list;

	/* slDispPolygon's, whose faces slSynch draws alone, in parts of its own count. */
	if (!faces->kept->perspective) {
		const uint32_t first = ++faces->part.number * MODEL_PART_FACES;

		if (first >= faces->kept->record.commands) {
			return false;
		}

		const uint32_t left = faces->kept->record.commands - first;

		*part = (model_part_t){ .faces_first = first, .faces_count = (left < MODEL_PART_FACES) ? left : MODEL_PART_FACES };

		return true;
	}

	/* The tables counted before the part is done: the frame can close once the last one is. */
	if ((faces->shaded != NULL) && (faces->gouraud->count != faces->counted)) {
		faces->counted = faces->gouraud->count;
		faces->shaded->count = faces->counted;
		faces->shaded->frame = faces->frame;
	}
	if (!draw_list_work_part_next(faces->kept, faces->parts, &faces->part)) {
		return false;
	}
	if (faces->part.number < faces->points_parts) {
		const uint32_t first = faces->part.number * SGL_PART_POINTS;
		const uint32_t left = faces->points - first;

		*part = (model_part_t){ .points_first = first, .points_count = (left < SGL_PART_POINTS) ? left : SGL_PART_POINTS };
	} else {
		const uint32_t first = (faces->part.number - faces->points_parts) * MODEL_PART_FACES;
		const uint32_t left = faces->kept->record.commands - first;

		*part = (model_part_t){ .faces_first = first, .faces_count = (left < MODEL_PART_FACES) ? left : MODEL_PART_FACES };
	}

	return true;
}

/* The part's row of entries from the half's first one up, after the parts' before it. */
static bool
_sgl_part_row(void *list, uint32_t commands, model_row_t *row)
{
	const sgl_faces_t * const faces = list;

	if (!faces->kept->perspective) {
		return false;
	}

	const int32_t number = draw_list_work_part_row(faces->kept, &faces->part, commands);

	*row = (model_row_t){
		.command = draw_list_work_entry(number),
		.bytes = SGL_ENTRY_BYTES,
		.key_word = DRAW_LIST_WORK_KEY_WORD,
		.number = (uint32_t)number
	};

	return true;
}

/* slDispPolygon's next entry, from the half's end: the words as it held them. */
static uint16_t *
_sgl_face_take_last(void *list, uint16_t key)
{
	return draw_list_work_drawn(DRAW_LIST_WORK_FROM_LAST, ((const sgl_faces_t *)list)->slot, key);
}

/* The corner a polygon's command starts at, with SGL's exception for all four outside (list.c). */
static void
_sgl_face_put(void *list, uint16_t *command)
{
	const sgl_faces_t * const faces = list;

	_sgl_list_corners_turn(command, faces->window, true);
}

/* SGL exception: slPutPolygon brings a point more than SGL_REACH dots from the center, across or down, closer to it
 * (polygon.md, "Points very far out", #386), each point by itself; ours leaves it where the projection puts it. The
 * result is near the edge of the SGL_REACH dots and its direction from the center changes a little, which no fact of the
 * hardware's asks for: the VDP1 clips the part itself. In records/list_corners_far.txt it changes 4267 of the 4400
 * points. slNearClipFlag(0) turns it off, and slDispPolygon doesn't do it.
 *
 * P is the point divided by 2 to the s, rounded down, s made in four parts, each the least that will do after the ones
 * before it: x at SGL_REACH or less, y the same, x at -SGL_REACH or more (this part even), y the same. The point
 * becomes 2P if it is inside, P if not, and then P/2, P/4 and P/8, rounded down, are added in that order, each one only
 * if the sum stays inside. //? Points past about 10000 dots across or 2600 down aren't measured: the same rule. */
#define SGL_REACH		512
#define SGL_BRING_PARTS		3	/* P/2, P/4 and P/8 */

static bool _sgl_bring = true;	/* slNearClipFlag's, 1 at the start (polygon.md) */

static bool
_sgl_inside_reach(int32_t x, int32_t y)
{
	return (x >= -SGL_REACH) && (x <= SGL_REACH) && (y >= -SGL_REACH) && (y <= SGL_REACH);
}

static void
_sgl_point_bring(model_point_t *point)
{
	int32_t x = point->x;
	int32_t y = point->y;

	if (_sgl_inside_reach(x, y)) {
		return;
	}
	while (x > SGL_REACH) {
		x >>= 1;
		y >>= 1;
	}
	while (y > SGL_REACH) {
		x >>= 1;
		y >>= 1;
	}
	while (x < -SGL_REACH) {
		x >>= 2;
		y >>= 2;
	}
	while (y < -SGL_REACH) {
		x >>= 1;
		y >>= 1;
	}

	const bool twice = _sgl_inside_reach(2 * x, 2 * y);
	int32_t out_x = twice ? (2 * x) : x;
	int32_t out_y = twice ? (2 * y) : y;

	for (uint32_t k = 0; k < SGL_BRING_PARTS; k++) {
		x >>= 1;
		y >>= 1;
		if (_sgl_inside_reach(out_x + x, out_y + y)) {
			out_x += x;
			out_y += y;
		}
	}
	point->x = (int16_t)out_x;
	point->y = (int16_t)out_y;
}

/* The model's place in Pbuffer, 16 bytes a point: after the frame's points before it. */
static model_point_t *
_sgl_model_placed(const sgl_model_t *kept)
{
	return &((model_point_t *)(uintptr_t)Pbuffer)[kept->record.points];
}

/* The points one SH-2 places at a time: some 6000 cycles, so that a model of several hundred is shared with the slave
 * while it has nothing to draw (#1044) and one of a few dozen isn't worth asking it. */
#define SGL_PLACE_POINTS	64

/* The model's points through the matrix and onto the screen, in the frame's part of Pbuffer the model has: SGL's
 * master reads them in the call or right after it, and a point changed after the call was never seen in the frame
 * (sprite.md, "When SGL reads a model", #386, #1043), so here they are placed when the call returns. */
static void
_sgl_points_place(void *arg, uint32_t part)
{
	const sgl_model_t * const kept = arg;
	const PDATA * const data = kept->data;
	const uint32_t first = part * SGL_PLACE_POINTS;
	const uint32_t left = data->nbPoint - first;
	model_point_t * const placed = &_sgl_model_placed(kept)[first];
	const model_t model = {
		.points = &SGL_AS_VEC3(data->pntbl)[first],
		.points_count = (left < SGL_PLACE_POINTS) ? left : SGL_PLACE_POINTS
	};
	const model_view_t view = {
		.matrix = _sgl_matrix_current(),
		.projection = kept->perspective ? MODEL_PROJECTION_PERSPECTIVE : MODEL_PROJECTION_SHIFT,
		.distance = _sgl_system.screen_dist,
		.distance_whole = true,
		.placed = placed,
		.least_z = kept->near >> SGL_LEAST_Z_SHIFT
	};

	_Static_assert(SGL_REACH >= MODEL_PLACED_REACH, "a point past SGL_REACH that model_points_place doesn't tell");
	/* Only a model with a point out there is looked through. */
	if (model_points_place(&model, &view) && kept->perspective && _sgl_bring) {
		for (uint32_t k = 0; k < model.points_count; k++) {
			_sgl_point_bring(&placed[k]);
		}
	}
}

static void
_sgl_model_place(sgl_model_t *kept)
{
	const uint32_t points = ((const PDATA *)kept->data)->nbPoint;

	draw_list_work_parts_run(_sgl_points_place, kept, (points + SGL_PLACE_POINTS - 1) / SGL_PLACE_POINTS);
}

/* slNearClipFlag(0)'s limit for a UseNearClip face (SGL_CORNER_MIN). */
static const model_window_t _sgl_corner_range = {
	.left = SGL_CORNER_MIN,
	.top = SGL_CORNER_MIN,
	.right = SGL_CORNER_MAX,
	.bottom = SGL_CORNER_MAX
};

/* The model's faces: on the slave, or in slSynch. It reads what the call kept and nothing the program's next calls
 * change. */
static void
_sgl_model_draw(sgl_model_t *kept)
{
	const PDATA * const data = kept->data;
	sgl_faces_t faces = {
		.window = _sgl_list_window_at(kept->record.slot),
		.slot = kept->record.slot,
		.kept = kept,
		.part = { .number = DRAW_LIST_WORK_PART_NONE }
	};
	const model_t model = {
		.points = SGL_AS_VEC3(data->pntbl),
		.points_count = data->nbPoint,
		.faces = data->pltbl,
		.faces_count = kept->record.commands,
		.face_bytes = sizeof(POLYGON),
		.attributes = data->attbl,
		.attribute_bytes = kept->own_attributes ? sizeof(ATTR) : 0,
		.layout = &_sgl_attribute_layout,
		.textures = _sgl_system.textures,
		.texture_bytes = sizeof(TEXTURE),
		.texture_words_at = offsetof(TEXTURE, CGadr),
		.normals = kept->shaded ? SGL_AS_VEC3(((const XPDATA *)kept->data)->vntbl) : NULL
	};
	const model_depth_cue_t depth_cue = {
		.near = kept->depth_near,
		.range_log2 = kept->depth_range,
		.levels_log2 = kept->depth_step,
		.table = kept->depth_table,
		.last_key_top = true
	};
	/* The window as the corners see it: its clip about its center, edges in (sprite.md, "Inside and outside"). */
	const model_window_t window = {
		.left = (int16_t)(faces.window->left - faces.window->center_x),
		.top = (int16_t)(faces.window->top - faces.window->center_y),
		.right = (int16_t)(faces.window->right - faces.window->center_x),
		.bottom = (int16_t)(faces.window->bottom - faces.window->center_y)
	};
	/* The faces need the matrix's rotation alone: the points are placed. */
	const fix16_mat43_t matrix = { .rotation = kept->rotation };
	model_gouraud_t gouraud;
	const model_view_t view = {
		.matrix = &matrix,
		.cull = kept->perspective ? MODEL_CULL_NORMAL_POINT : MODEL_CULL_NORMAL_Z,
		.near = kept->near,
		.near_clip_shift = SGL_NEAR_CLIP_SHIFT,
		.near_whole = true,
		.near_clip_fraction = true,
		.far = _sgl_list_far_plane(faces.window, kept->near),
		.near_clip_window = &window,
		.near_clip_within = (kept->perspective && !kept->bring) ? &_sgl_corner_range : NULL,
		.light = SGL_AS_VEC3(kept->light),
		.light_tables = SGL_LIGHT_TABLES,
		.depth_cue = &depth_cue,
		.gouraud = kept->shaded ? &gouraud : NULL,
		.placed = _sgl_model_placed(kept)
	};
	const model_list_t list = {
		.take = _sgl_face_take_last,
		.put = _sgl_face_put,
		.next = _sgl_part_next,
		.row = _sgl_part_row,
		.list = &faces,
		/* With corner A inside the command starts at it, as it is. */
		.window = &window
	};
	/* The frame being drawn, and where its tables are counted. */
	const uint32_t frame = _sgl_list_frames() + 1;
	volatile sgl_shaded_t * const shaded = &_sgl_shaded[frame % SGL_SHADED_FRAMES][SGL_CPU()];

	if (kept->shaded) {
		const sgl_shade_t * const shade = &_sgl_lights[_sgl_list_model_index(kept)];

		gouraud = _sgl_gouraud;
		gouraud.light = SGL_AS_VEC3(shade->light);
		gouraud.colors = shade->colors;
		gouraud.count = (shaded->frame == frame) ? shaded->count : 0;
		/* The two SH-2s work the levels out, and each reads the other's. */
		gouraud.levels = SGL_UNCACHED(_sgl_gouraud.levels);
		faces.gouraud = &gouraud;
		faces.shaded = shaded;
		faces.frame = frame;
		faces.counted = gouraud.count;
		faces.points = data->nbPoint;
		faces.points_parts = (data->nbPoint + SGL_PART_POINTS - 1) / SGL_PART_POINTS;
	}
	faces.parts = faces.points_parts + ((kept->record.commands + MODEL_PART_FACES - 1U) / MODEL_PART_FACES);
	model_faces_draw(&model, &view, &list);
}

/* Whether slPutPolygon's points far out are brought closer (_sgl_point_bring): 1, as SGL starts, or 0 (polygon.md,
 * slNearClipFlag, #386, #250). With 0 a UseNearClip face with a corner past the VDP1's range isn't drawn
 * (SGL_CORNER_MIN, #1056); it changes nothing else of which faces are drawn (records/near_clip.txt, 626 quads).
 * //? Other values than 0 and 1 aren't measured: as 1. */
void
slNearClipFlag(uint32_t flag)
{
	_sgl_bring = (flag != 0);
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
 * 2^depth keys from near, with the last key at the top (SGL_DEPTH_START_NEAR's comment). //? slSetDepthLimit(0, 0, 5)
 * stopped SGL's program inside the call: why isn't known, and here it doesn't, and gives the top from near on. */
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

/* The colours go to the program's table when slSynch draws the model, and to VDP1 VRAM only with slGouraudTblCopy. The
 * third argument is the Gouraud table number of the program's first entry, and the fourth holds the levels, a byte a
 * vertex. //? What the second one, the largest number of polygons, limits isn't known: with 1, two polygons still got
 * their entries and both were copied (polygon.md), so it limits nothing here. //? What SGL keeps in the fourth isn't
 * measured either. */
void
slInitGouraud(GOURAUDTBL *table, uint32_t polygons, uint32_t number, uint8_t *work)
{
	(void)polygons;
	/* The slave draws no model with the table before while it changes. */
	_sgl_list_finish();
	_sgl_lights = _sgl_lights_kept;
	_sgl_gouraud.tables = table[0];
	_sgl_gouraud.first = (uint16_t)number;
	_sgl_gouraud.levels = work;
	/* No frame's tables to copy until one is drawn with these. */
	for (uint32_t k = 0; k < SGL_SHADED_FRAMES; k++) {
		for (uint32_t c = 0; c < SGL_CPUS; c++) {
			_sgl_shaded[k][c].count = 0;
		}
	}
	slSetGouraudColor(SGL_GOURAUD_START);
}

/* The program's 32 colours: which table, taken in a model's call, and its colours, read when the model is drawn. //?
 * Whether SGL copies them in the call isn't measured: the table was the same from the call to the drawing. */
void
slSetGouraudTbl(uint16_t *colors)
{
	_sgl_gouraud.colors = colors;
}

/* Entry i's channels are i + c - 31, 0 below 0, and bit 15 is 0 (polygon.md, slSetGouraudColor: the 256 words of
 * records/gouraud.txt's "color" lines). */
void
slSetGouraudColor(uint16_t color)
{
	/* The models called before keep the colours they were called with. */
	_sgl_list_finish();
	for (int32_t i = 0; i < SGL_GOURAUD_COLORS; i++) {
		uint16_t made = 0;

		for (uint32_t c = 0; c < SGL_CHANNELS; c++) {
			const uint32_t shift = c * SGL_CHANNEL_BITS;
			const int32_t channel = i + (int32_t)((color >> shift) & SGL_CHANNEL_MAX) - SGL_CHANNEL_MAX;

			made |= (uint16_t)(((channel > 0) ? channel : 0) << shift);
		}
		_sgl_gouraud_made[i] = made;
	}
	_sgl_gouraud.colors = _sgl_gouraud_made;
}

/* From the table's first entry to the last one the frame's drawing gave colours, to VDP1 VRAM at slInitGouraud's
 * number times 8, before it returns. By the SCU's DMA from work RAM-H, on level 0, the only one whose count takes a
 * table this long (SCU User's Manual 3.2, p. 42) and the one Janus's V-blank-in doesn't use. SaturnRingLib calls this in
 * slIntFunction's function, which must end before the V-blank-out (system.c, _sgl_frame_init): with its smooth teapot,
 * 1,168 tables, the CPU's writes kept the function past it, the V-blank-out was lost and slSynch never returned (#933).
 * A table in work RAM-L, which the SCU can't read, goes by the CPU. The SCU reads memory, which holds what the CPU
 * wrote: the SH-2's cache writes through (SH7604 Hardware Manual 8.4.2, p. 219). //? How SGL copies isn't in spec/.
 * //? Before slInitGouraud SGL's wrote over the first command table (polygon.md); nothing was drawn with a table then,
 * and here it copies nothing. */
void
slGouraudTblCopy(void)
{
	const uint32_t frame = _sgl_list_frames();
	uint32_t count = 0;

	/* The frame slSynch closed last had no shaded model, or this SH-2 none, when its number isn't the one kept. */
	for (uint32_t c = 0; c < SGL_CPUS; c++) {
		const volatile sgl_shaded_t * const shaded = &_sgl_shaded[frame % SGL_SHADED_FRAMES][c];

		if ((shaded->frame == frame) && (shaded->count > count)) {
			count = shaded->count;
		}
	}
	if ((_sgl_gouraud.tables == NULL) || (count == 0)) {
		return;
	}

	const uint32_t words = count * MODEL_DEPTH_CUE_TABLE_WORDS;
	const uint32_t address = SGL_VDP1_VRAM + ((uint32_t)_sgl_gouraud.first * MODEL_DEPTH_CUE_TABLE_BYTES);

#ifndef SGL_HOST_TEST
	if ((words != 0) && (((uintptr_t)_sgl_gouraud.tables & SGL_PHYSICAL_MASK) >= HWRAM(0))) {
		scu_dma_transfer(SGL_GOURAUD_DMA_LEVEL, (void *)address, _sgl_gouraud.tables, words * sizeof(uint16_t));
		scu_dma_transfer_wait(SGL_GOURAUD_DMA_LEVEL);
		return;
	}
#endif

	for (uint32_t w = 0; w < words; w++) {
		_sgl_bus_write16(address + (w * (uint32_t)sizeof(uint16_t)), _sgl_gouraud.tables[w]);
	}
}

/* Returns 0 for the limits alone (sprite.md, "The limits"): a model whose faces are all turned away, too near or
 * off the screen returns 1. */
static bool
_sgl_model_add(const void *model, bool perspective, bool own_attributes, const FIXED *light)
{
	const PDATA * const data = model;
	sgl_model_t * const kept = _sgl_list_model_take(data->nbPolygon, data->nbPoint);

	if (kept == NULL) {
		return false;
	}
	if (data->nbPolygon == 0) {
		return true;
	}

	_sgl_list_model_draw_set(_sgl_model_draw);
	/* The current matrix as libsgl holds it, gamemath's rows (math_internal.h): copied with no turn to SGL's
	 * layout and back (slGetMatrix turns it), so no transpose at all (#670). */
	kept->rotation = _sgl_matrix_current()->rotation;
	kept->data = data;
	kept->near = _sgl_list_near_plane();
	for (uint32_t k = 0; k < SGL_MATRIX_COLS; k++) {
		kept->light[k] = _sgl_light[k];
	}
	kept->depth_near = _sgl_depth_limit.near;
	kept->depth_range = _sgl_depth_limit.depth;
	kept->depth_step = _sgl_depth_limit.step;
	kept->depth_table = _sgl_depth_table;
	kept->perspective = perspective;
	kept->own_attributes = own_attributes;
	kept->bring = _sgl_bring;
	/* A model whose faces are to be shaded, slPutPolygonX's, once slInitGouraud has said where. Its light is kept as
	 * the call finds it, as the matrix is. //? Whether SGL reads it in the call or when it draws isn't measured: it was
	 * the same at both. */
	kept->shaded = (light != NULL) && (_sgl_gouraud.tables != NULL);
	if (kept->shaded) {
		sgl_shade_t * const shade = &_sgl_lights[_sgl_list_model_index(kept)];

		for (uint32_t k = 0; k < SGL_MATRIX_COLS; k++) {
			shade->light[k] = light[k];
		}
		shade->colors = _sgl_gouraud.colors;
		/* The program's memory for the levels holds one model's. */
		kept->record.alone = true;
	}
	_sgl_model_place(kept);
	/* The slave draws its faces from here on, as SGL's reads them (sprite.md, "When SGL reads a model", #1043, #1044).
	 * slDispPolygon's, the call without perspective, take their entries from the half's end (#509), after the frame's
	 * last sprite's: slSynch draws them. */
	if (perspective) {
		draw_list_work_record_ready(kept);
	}

	return true;
}

bool
slPutPolygon(PDATA *model)
{
	return _sgl_model_add(model, true, true, NULL);
}

/* slPutPolygon's commands, word for word, in the models measured. //? In what it differs isn't in spec/. */
bool
slPutPolygonS(PDATA *model)
{
	return _sgl_model_add(model, true, true, NULL);
}

/* slPutPolygon's commands (CMDPMOD, CMDCOLR and CMDGRDA the ATTR's), and the faces with UseGouraud get their colours
 * from the light and the points' normals in the program's table (slInitGouraud). //? A gstb below slInitGouraud's
 * number (no colours here), a shaded face that is textured, and one turned away or out of the limits (no colours
 * here) aren't measured. */
void
slPutPolygonX(XPDATA *model, FIXED *light)
{
	(void)_sgl_model_add(model, true, true, light);
}

bool
slDispPolygon(PDATA *model, uint16_t attributes)
{
	return _sgl_model_add(model, false, attributes != SGL_DISP_FIRST_ATTR, NULL);
}
