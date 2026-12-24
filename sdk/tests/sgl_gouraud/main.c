/**
 *    Name:         main.c
 *    Description:  slPutPolygonX's Gouraud shading on libsgl (#933): the drawings of spec/sgl/records/gouraud.txt, whose
 *                  numbers sdk/tests/sgl_gouraud.py writes in gouraud_cases.h, each one's colors printed as the record
 *                  has them; and spec/sgl/print.md's slDec2Hex values
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A drawing is quads of one face each, 40 units square, centered at their origin at z 200, seen from both sides,
 *    with a normal for each vertex and gstb GOURAUD_FIRST and on. The program's table holds FILL before each "vertex"
 *    and "color" one, and VDP1 VRAM before each "shot". The controls (CONTROL_) leave out one function's call each.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <sgl.h>

#include "gouraud_cases.h"

/* slInitSystem's TV_320x224: 0 (spec/sgl/system.md's tv bits). */
#define TEST_TV_320X224		0x0000

#ifdef CONTROL_slInitGouraud
#define slInitGouraud(t, n, f, w)	((void)(t), (void)(n), (void)(f), (void)(w))
#endif
#ifdef CONTROL_slSetGouraudTbl
#define slSetGouraudTbl(t)		((void)(t))
#endif
#ifdef CONTROL_slSetGouraudColor
#define slSetGouraudColor(c)		((void)(c))
#endif
#ifdef CONTROL_slGouraudTblCopy
#define slGouraudTblCopy()		((void)0)
#endif
#ifdef CONTROL_slPutPolygonX
#define slPutPolygonX(m, l)		((void)(l), (void)slPutPolygon((PDATA *)(void *)(m)))
#endif
#ifdef CONTROL_slDec2Hex
#define slDec2Hex(v)			(v)
#endif

/* gouraud.txt's: the tables' number, VDP1 VRAM's address of the first, and what the memory holds before. */
#define GOURAUD_FIRST		0xE000
#define GOURAUD_VRAM		(0x25C00000UL + (GOURAUD_FIRST * 8UL))
#define FILL			0x5A5A

#define QUADS			8
#define CORNERS			4
#define SHOT_TABLES		3
#define COLORS			32
/* The test's table of colors: entry i is COLOR_BASE + i. */
#define COLOR_BASE		0x8000
#define QUAD_Z			(200L << 16)
#define QUAD_SIDE		(20L << 16)
/* One level of d: 1000H (polygon.md, slInitGouraud). */
#define LEVEL			0x1000L
#define ONE			0x10000L

static POINT _points[] = {
	{ -QUAD_SIDE, -QUAD_SIDE, 0 }, { QUAD_SIDE, -QUAD_SIDE, 0 }, { QUAD_SIDE, QUAD_SIDE, 0 }, { -QUAD_SIDE, QUAD_SIDE, 0 }
};
static POLYGON _face[] = { { { 0, 0, -ONE }, { 0, 1, 2, 3 } } };

static ATTR _attributes[QUADS];
static VECTOR _normals[QUADS][CORNERS];
static XPDATA _quads[QUADS];
static GOURAUDTBL _tables[QUADS];
static uint8_t _work[CORNERS];
static uint16_t _colors[COLORS];

static void
_quad_set(uint32_t quad, uint16_t table, bool shaded, const FIXED *normals)
{
	for (uint32_t k = 0; k < (CORNERS * 3); k++) {
		_normals[quad][k / 3][k % 3] = normals[k];
	}
	_attributes[quad] = (ATTR){
		.flag = Dual_Plane,
		.sort = SORT_CEN | (shaded ? UseGouraud : 0),
		.texno = No_Texture,
		.atrb = CL32KRGB | CL_Gouraud,
		.colno = 0xFFFF,
		.gstb = table,
		.dir = sprPolygon & 0x3F
	};
	_quads[quad] = (XPDATA){ _points, CORNERS, _face, 1, &_attributes[quad], _normals[quad] };
}

static void
_tables_fill(void)
{
	for (uint32_t k = 0; k < (QUADS * CORNERS); k++) {
		_tables[k / CORNERS][k % CORNERS] = FILL;
	}
}

/* The first quads of _quads under a matrix, and the frame. */
static void
_draw(uint32_t quads, const FIXED *rotation, const FIXED *light)
{
	FIXED matrix[4][3];
	FIXED direction[3] = { light[0], light[1], light[2] };

	for (uint32_t k = 0; k < 9; k++) {
		matrix[k / 3][k % 3] = rotation[k];
	}
	matrix[3][0] = 0;
	matrix[3][1] = 0;
	matrix[3][2] = QUAD_Z;
	slLoadMatrix(matrix);
	for (uint32_t quad = 0; quad < quads; quad++) {
		slPutPolygonX(&_quads[quad], direction);
	}
	slSynch();
}

static void
_words_print(const volatile uint16_t *words, uint32_t count)
{
	for (uint32_t w = 0; w < count; w++) {
		printf(" %04X", words[w]);
	}
	printf("\n");
}

static const FIXED _unit[9] = { ONE, 0, 0, 0, ONE, 0, 0, 0, ONE };

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	for (uint32_t i = 0; i < COLORS; i++) {
		_colors[i] = (uint16_t)(COLOR_BASE + i);
	}
	printf("start\n");

	slInitGouraud(_tables, 1, GOURAUD_FIRST, _work);
	slSetGouraudTbl(_colors);
	for (uint32_t n = 0; n < (sizeof(_vertex) / sizeof(_vertex[0])); n++) {
		_quad_set(0, GOURAUD_FIRST, true, _vertex[n].normals);
		_tables_fill();
		_draw(1, _vertex[n].matrix, _vertex[n].light);
		printf("vertex ->");
		_words_print(&_tables[0][0], CORNERS);
	}

	/* The 32 colors through 32 vertices: the light along z and the normal of vertex i giving level i. */
	static const FIXED along[3] = { 0, 0, ONE };

	for (uint32_t i = 0; i < QUADS; i++) {
		FIXED normals[CORNERS * 3] = { 0 };

		for (uint32_t c = 0; c < CORNERS; c++) {
			normals[(c * 3) + 2] = ONE - (FIXED)(((i * CORNERS) + c) * LEVEL);
		}
		_quad_set(i, (uint16_t)(GOURAUD_FIRST + i), true, normals);
	}
	slInitGouraud(_tables, QUADS, GOURAUD_FIRST, _work);
	_tables_fill();
	_draw(QUADS, _unit, along);
	printf("color none ->");
	_words_print(&_tables[0][0], COLORS);
	for (uint32_t n = 0; n < (sizeof(_color) / sizeof(_color[0])); n++) {
		slSetGouraudColor(_color[n]);
		_tables_fill();
		_draw(QUADS, _unit, along);
		printf("color %04X ->", _color[n]);
		_words_print(&_tables[0][0], COLORS);
	}

	/* The table isn't filled between these: the record's E001 with the second quad at E002 is what an earlier drawing
	 * left there, 8010 from the light (0, 0, 0). */
	slSetGouraudTbl(_colors);
	for (uint32_t n = 0; n < (sizeof(_shot) / sizeof(_shot[0])); n++) {
		volatile uint16_t * const vram = (volatile uint16_t *)GOURAUD_VRAM;

		_quad_set(0, GOURAUD_FIRST, _shot[n].shaded[0], &_shot_normals[0]);
		_quad_set(1, _shot[n].second, _shot[n].shaded[1], &_shot_normals[CORNERS * 3]);
		for (uint32_t w = 0; w < (SHOT_TABLES * CORNERS); w++) {
			vram[w] = FILL;
		}
		_draw(2, _shot[n].matrix, _shot[n].light);
		slGouraudTblCopy();
		printf("shot %s ->", _shot[n].name);
		_words_print(vram, SHOT_TABLES * CORNERS);
	}

	slCurColor(1);
	for (uint32_t n = 0; n < (sizeof(_digits) / sizeof(_digits[0])); n++) {
		printf("slDec2Hex %08lX -> %08lX\n", (unsigned long)_digits[n], (unsigned long)slDec2Hex(_digits[n]));
	}
	printf("end\n");

	while (true) {
		slSynch();
	}

	return 0;
}
