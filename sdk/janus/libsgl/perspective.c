/**
 *    Name:         perspective.c
 *    Description:  SGL's slPerspective (#506): the screen's distance from the angle of view, by spec/sgl/polygon.md's
 *                  rule and the tangent table gen_tan.py writes from spec/sgl/records/slPerspective.txt
 *    Version:      0.1.0
 *    Created:      07-12-2026
 *    Modified:     07-12-2026
 *    Author:       Sebastian Toyos
 *
 *    All of it is SGL's own (#484): the half angle taken in steps of 8, a tangent that is the true one only up to
 *    45 degrees and a record's above it, and the 7FFFFFFFH it stops at. No library of ours gives these values:
 *    Janus's math3d_view_distance_calc takes the half angle's sine and cosine from its own table of 1024 points and
 *    is clamped to 20 to 120 degrees, where SGL gives 277.2104 for 60 degrees with 320 dots (MsScreenDist
 *    011535DB, the true tangent 277.128). So it stays here.
 *
 *    Its own file, so that the 32 KB of the table come only into a program that calls slPerspective: libsgl.a
 *    links an object file only for the names a program uses.
 */

#include <stdint.h>

#include "sgl_internal.h"
#include "math_internal.h"

/* T(j) for j from 0 to 8192, 16.16 (polygon.md, slPerspective; gen_tan.py). */
#include "tan_table.inc"

/* j = (a + 4) / 8, rounded down: the half angle 4j in steps of 8 (polygon.md, slPerspective, #386: every a from
 * 0001H to FFFFH read with TV_320x224, the rule and the record give all 65793 readings). The angle is taken as
 * the 16 bits it has, 0 to FFFFH: FFFFH gives j = 8192, the table's last. */
#define SGL_PERSPECTIVE_HALF_ROUND	4
#define SGL_PERSPECTIVE_HALF_SHIFT	3

/* MsScreenDist = (W << 32) / |T|, and 7FFFFFFFH when that is larger or T is 0 (polygon.md). */
#define SGL_PERSPECTIVE_DIVIDEND_SHIFT	32
#define SGL_PERSPECTIVE_DIST_MAX	0x7FFFFFFF

/* Sets the screen's distance from the angle of view: MsScreenDist, which slSynch puts back (system.md), the
 * near plane it gives (sprite.md: MsScreenDist shifted right by slZdspLevel's level, its fraction kept), and the
 * projection's distance (polygon.md: its fraction cleared, polygon.c). The calls before it keep the distance
 * they were made with (sprite.md, "The order": the key is taken in the call).
 *
 * W is half the screen's width in dots: 160 with TV_320x224 and TV_320x240, 352 with TV_704x480 (polygon.md).
 * //? The other widths aren't measured: half of them too, as slInitSystem's distance (system.c). //? What the
 * projection does with 7FFFFFFFH isn't measured (polygon.md: after slPerspective(0) the next slSynch didn't
 * return, once): here it is a distance like any other. */
void
slPerspective(ANGLE angle)
{
	const uint32_t j = ((uint32_t)(uint16_t)angle + SGL_PERSPECTIVE_HALF_ROUND) >> SGL_PERSPECTIVE_HALF_SHIFT;
	const FIXED t = _sgl_tan_table[j];
	const uint32_t magnitude = (t < 0) ? (0U - (uint32_t)t) : (uint32_t)t;
	const uint64_t dividend = (uint64_t)(_sgl_system.width / 2) << SGL_PERSPECTIVE_DIVIDEND_SHIFT;
	FIXED dist = SGL_PERSPECTIVE_DIST_MAX;

	if (magnitude != 0) {
		const uint64_t quotient = dividend / magnitude;

		if (quotient < SGL_PERSPECTIVE_DIST_MAX) {
			dist = (FIXED)quotient;
		}
	}

	_sgl_system.screen_dist = dist;
	MsScreenDist = dist;
}
