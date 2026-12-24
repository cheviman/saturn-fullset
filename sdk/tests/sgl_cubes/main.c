/**
 *    Name:         main.c
 *    Description:  libsgl's options in a model for the judge (#508, #259): three cubes of six Dual_Plane faces at
 *                  z 300, turned three ways, drawn with slPutPolygon every frame with one option in every face's
 *                  sort byte, UseLight, UseDepth or UseTexture, or with two or more, other ones in each face. The spec
 *                  side links this same file with SGL and compares the two discs frame by frame (spec/README.md,
 *                  "Asking for a verdict").
 *    Version:      0.2.0
 *    Created:      07-12-2026
 *    Modified:     24-12-2026 (0.2.0: SGL_CUBES_MIXED, the options together, which polygon.md leaves unmeasured, #508)
 *                  15-12-2026 (0.1.1: sl_def.h's CL16Look, interface.json's since #546, in place of the local copy)
 *                  07-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The cubes are polygon.md's "Options in a model": each face its own texno (0 to 3), color mode (CL16Bnk,
 *    CL16Look, CL256Bnk and CL32KRGB in turn), color, and gstb E000 plus the face. The picture is the same in every
 *    frame (the cubes don't move), so the comparison doesn't depend on the frame the program starts at.
 *
 *    SGL_CUBES_OPTION is the option (CMakeLists.txt builds one disc per option): SGL_CUBES_LIGHT, SGL_CUBES_DEPTH,
 *    SGL_CUBES_TEXTURE or SGL_CUBES_MIXED. The mixed cubes' faces are what polygon.md marks "Not measured: lit or
 *    UseDepth faces in a model with several faces, either of them with a texture or Gouraud": lit and textured, lit
 *    and Gouraud, depth and textured, depth and Gouraud, lit and depth, and the four at once. SGL_CUBES_CONTROL builds the same disc without the option in the sort byte (and, for
 *    light, depth and mixed, without their calls): against SGL's disc with it, the judge must answer DIFFER, or it doesn't
 *    see the option.
 */

#include <stdint.h>

#include <sgl.h>

#define SGL_CUBES_LIGHT		1
#define SGL_CUBES_DEPTH		2
#define SGL_CUBES_TEXTURE	3
#define SGL_CUBES_MIXED		4

#ifndef SGL_CUBES_OPTION
#error "SGL_CUBES_OPTION is set by CMakeLists.txt: SGL_CUBES_LIGHT, _DEPTH, _TEXTURE or _MIXED"
#endif

/* The records' control program (event.md: slInitSystem(TV_320x224, NULL, 1)), with the texture table: TV_320x224
 * is 0 in slInitSystem's first argument (system.md's bits), and a frame count of 1. */
#define TEST_TV_320X224		0x0000
#define TEST_FRAMES		1

/* FIXED from whole units (FIXED is 16.16: system.md). */
#define TEST_FIXED_SHIFT	16
#define TEST_FIXED(units)	((FIXED)((int32_t)(units) * ((int32_t)1 << TEST_FIXED_SHIFT)))

/* The records' texture table (records/list_sort.txt's head), four-aligned: SGL reads it 32 bits at a time
 * (system.md, "The texture table"). */
#define TEST_TEXTURES		4
static TEXTURE _textures[TEST_TEXTURES] __attribute__((aligned(4))) = {
	{ 16, 16, 0x4000, 0x0210 }, { 32, 8, 0x4040, 0x0408 }, { 8, 24, 0x4080, 0x0118 }, { 64, 32, 0x40C0, 0x0820 }
};

/* The textures' bytes and the lookup tables: from CGadr 0x4000 (VDP1 VRAM's 0x20000, CGadr counts 8 bytes,
 * ST-013-R3 chapter 6, CMDSRCA) up to 0x24000, filled with a pattern of the program's own, the same in both builds:
 * texture 3 at 16 bits a dot ends at 0x21600, and the faces' lookup tables (TEST_LOOKUP) are inside it. */
#define TEST_VRAM_TEXTURES	0x20000
#define TEST_VRAM_TEXTURES_END	0x24000
#define TEST_PATTERN_STEP	0x9E37
#define TEST_PATTERN_BASE	0x1234
/* The Gouraud tables gstb E000 to E005 point at: 8 bytes each from 0x70000 (CMDGRDA counts 8 bytes, ST-013-R3
 * chapter 6), filled with the same pattern. */
#define TEST_VRAM_GOURAUD	0x70000
#define TEST_VRAM_GOURAUD_END	0x70030
#define TEST_GOURAUD		0xE000

/* A lookup table's address in 8-byte units, in the textures' range: 0x22000 and 0x22020. */
#define TEST_LOOKUP0		0x4400
#define TEST_LOOKUP1		0x4404

/* The cube: 40 units across, as list_models' (records/list_models.txt, poly 0). */
#define TEST_HALF		20
#define TEST_FACES		6
#define TEST_POINTS		8
/* The cubes' places: three across the screen at z 300 (polygon.md's cubes were at z 300). */
#define TEST_CUBES		3
#define TEST_CUBE_X		90
#define TEST_CUBE_Z		300

/* slLight's direction: (1, 1, 1) of length 1, 0.57735 each in 16.16 (polygon.md's quads had (0.7071, 0, 0.7071)),
 * so the faces of a cube turned three ways get different indices. */
#define TEST_LIGHT_X		0x000093CD
#define TEST_LIGHT_Y		0x000093CD
#define TEST_LIGHT_Z		0x000093CD
/* slSetDepthLimit's near, depth and step: the cubes' keys, 300 less and more than about 35, go over the levels
 * 0 to 15 four units a level (polygon.md's rule: (key - near) >> (depth - step)). */
#define TEST_DEPTH_NEAR		260
#define TEST_DEPTH_DEPTH	6
#define TEST_DEPTH_STEP		4

/* Whether the disc has a light, and slSetDepthLimit's call. */
#define TEST_LIT		((SGL_CUBES_OPTION == SGL_CUBES_LIGHT) || (SGL_CUBES_OPTION == SGL_CUBES_MIXED))
#define TEST_CUED		((SGL_CUBES_OPTION == SGL_CUBES_DEPTH) || (SGL_CUBES_OPTION == SGL_CUBES_MIXED))

/* Face k's options: the disc's one, or the mixed cubes' k-th. */
#if SGL_CUBES_OPTION == SGL_CUBES_LIGHT
#define TEST_OPTION(k)		UseLight
#elif SGL_CUBES_OPTION == SGL_CUBES_DEPTH
#define TEST_OPTION(k)		UseDepth
#elif SGL_CUBES_OPTION == SGL_CUBES_TEXTURE
#define TEST_OPTION(k)		UseTexture
#elif SGL_CUBES_OPTION == SGL_CUBES_MIXED
#define TEST_OPTION(k)		TEST_MIXED_ ## k
#define TEST_MIXED_0		(UseLight | UseTexture)
#define TEST_MIXED_1		(UseLight | UseGouraud)
#define TEST_MIXED_2		(UseDepth | UseTexture)
#define TEST_MIXED_3		(UseDepth | UseGouraud)
#define TEST_MIXED_4		(UseLight | UseDepth)
#define TEST_MIXED_5		(UseLight | UseDepth | UseTexture | UseGouraud)
#else
#error "SGL_CUBES_OPTION: SGL_CUBES_LIGHT, _DEPTH, _TEXTURE or _MIXED"
#endif

#ifdef SGL_CUBES_CONTROL
#define TEST_SORT(k)		SORT_CEN
#else
#define TEST_SORT(k)		(SORT_CEN | TEST_OPTION(k))
#endif

/* A textured face is a distorted sprite (polygon.md, "Options in a model": sprNoflip), the others polygons; and one
 * with UseGouraud has CL_Gouraud in its atrb, as polygon.md's do. The control's words are the disc's own, so that what
 * differs is the sort byte alone. */
#define TEST_DIR(k)		((uint16_t)(((TEST_OPTION(k) & UseTexture) != 0) ? sprNoflip : sprPolygon))
#define TEST_ATRB(k, mode)	((uint16_t)((mode) | (((TEST_OPTION(k) & UseGouraud) != 0) ? CL_Gouraud : 0)))

static POINT _points[TEST_POINTS] = {
	{ TEST_FIXED(-TEST_HALF), TEST_FIXED(-TEST_HALF), TEST_FIXED(-TEST_HALF) },
	{ TEST_FIXED(TEST_HALF), TEST_FIXED(-TEST_HALF), TEST_FIXED(-TEST_HALF) },
	{ TEST_FIXED(TEST_HALF), TEST_FIXED(TEST_HALF), TEST_FIXED(-TEST_HALF) },
	{ TEST_FIXED(-TEST_HALF), TEST_FIXED(TEST_HALF), TEST_FIXED(-TEST_HALF) },
	{ TEST_FIXED(-TEST_HALF), TEST_FIXED(-TEST_HALF), TEST_FIXED(TEST_HALF) },
	{ TEST_FIXED(TEST_HALF), TEST_FIXED(-TEST_HALF), TEST_FIXED(TEST_HALF) },
	{ TEST_FIXED(TEST_HALF), TEST_FIXED(TEST_HALF), TEST_FIXED(TEST_HALF) },
	{ TEST_FIXED(-TEST_HALF), TEST_FIXED(TEST_HALF), TEST_FIXED(TEST_HALF) }
};

/* list_models' cube: the same faces, normals and corners (records/list_models.txt, poly 0). */
static POLYGON _faces[TEST_FACES] = {
	{ { TEST_FIXED(0), TEST_FIXED(0), TEST_FIXED(-1) }, { 0, 1, 2, 3 } },
	{ { TEST_FIXED(1), TEST_FIXED(0), TEST_FIXED(0) }, { 1, 5, 6, 2 } },
	{ { TEST_FIXED(0), TEST_FIXED(0), TEST_FIXED(1) }, { 5, 4, 7, 6 } },
	{ { TEST_FIXED(-1), TEST_FIXED(0), TEST_FIXED(0) }, { 4, 0, 3, 7 } },
	{ { TEST_FIXED(0), TEST_FIXED(-1), TEST_FIXED(0) }, { 4, 5, 1, 0 } },
	{ { TEST_FIXED(0), TEST_FIXED(1), TEST_FIXED(0) }, { 3, 2, 6, 7 } }
};

/* Each face's texno (0 to 3), color mode in turn, color and gstb E000 plus the face (polygon.md). The CL32KRGB
 * colors keep bit 15 set, as polygon.md's quads did. */
static ATTR _attributes[TEST_FACES] = {
	{ Dual_Plane, TEST_SORT(0), 0, TEST_ATRB(0, CL16Bnk), 0x0010, TEST_GOURAUD + 0, TEST_DIR(0) },
	{ Dual_Plane, TEST_SORT(1), 1, TEST_ATRB(1, CL16Look), TEST_LOOKUP0, TEST_GOURAUD + 1, TEST_DIR(1) },
	{ Dual_Plane, TEST_SORT(2), 2, TEST_ATRB(2, CL256Bnk), 0x0100, TEST_GOURAUD + 2, TEST_DIR(2) },
	{ Dual_Plane, TEST_SORT(3), 3, TEST_ATRB(3, CL32KRGB), 0xBDEF, TEST_GOURAUD + 3, TEST_DIR(3) },
	{ Dual_Plane, TEST_SORT(4), 0, TEST_ATRB(4, CL16Bnk), 0x0020, TEST_GOURAUD + 4, TEST_DIR(4) },
	{ Dual_Plane, TEST_SORT(5), 1, TEST_ATRB(5, CL16Look), TEST_LOOKUP1, TEST_GOURAUD + 5, TEST_DIR(5) }
};

static PDATA _cube = { _points, TEST_POINTS, _faces, TEST_FACES, _attributes };

/* The three turns, one per cube: about X and Y as list_models' poly 1, about Y and Z, about all three. */
static const ANGLE _turns[TEST_CUBES][3] = {
	{ 0x1000, 0x1800, 0x0000 }, { 0x0000, 0x2000, 0x0800 }, { (ANGLE)0xE000, 0x0C00, 0x1400 }
};

/* VDP1 VRAM from offset to end, 16 bits at a time, with the pattern: the textures, lookup tables and Gouraud
 * tables the faces read, written after slInitSystem, so whatever it writes there comes first. */
static void
_vram_fill(uint32_t offset, uint32_t end)
{
	volatile uint16_t * const vram = (volatile uint16_t *)SpriteVRAM;

	for (uint32_t k = offset / 2; k < end / 2; k++) {
		vram[k] = (uint16_t)(k * TEST_PATTERN_STEP + TEST_PATTERN_BASE);
	}
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, _textures, TEST_FRAMES);
	_vram_fill(TEST_VRAM_TEXTURES, TEST_VRAM_TEXTURES_END);
	_vram_fill(TEST_VRAM_GOURAUD, TEST_VRAM_GOURAUD_END);

#if !defined(SGL_CUBES_CONTROL) && TEST_LIT
	{
		/* Before slPushMatrix, as polygon.md's slLight quads (the light is in the program's axes). */
		static FIXED light[3] = { TEST_LIGHT_X, TEST_LIGHT_Y, TEST_LIGHT_Z };

		slLight(light);
	}
#endif
#if !defined(SGL_CUBES_CONTROL) && TEST_CUED
	slSetDepthLimit(TEST_DEPTH_NEAR, TEST_DEPTH_DEPTH, TEST_DEPTH_STEP);
#endif

	for (;;) {
		for (int32_t c = 0; c < TEST_CUBES; c++) {
			slPushMatrix();
			slTranslate(TEST_FIXED((c - 1) * TEST_CUBE_X), TEST_FIXED(0), TEST_FIXED(TEST_CUBE_Z));
			slRotX(_turns[c][0]);
			slRotY(_turns[c][1]);
			slRotZ(_turns[c][2]);
			slPutPolygon(&_cube);
			slPopMatrix();
		}
		slSynch();
	}

	return 0;
}
