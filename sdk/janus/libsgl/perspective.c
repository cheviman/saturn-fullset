/**
 *    Name:         perspective.c
 *    Description:  SGL's slPerspective (#506): the screen's distance from the angle of view, by gamemath's
 *                  math3d_view_distance_fov_calc with SGL's exceptions over it (#576)
 *    Version:      0.2.1
 *    Created:      07-12-2026
 *    Modified:     09-12-2026 (0.2.1: the tangent from gamemath's 16 KB table of every 4th angle, #623; 0.2.0:
 *                  gamemath computes it, SGL's wrong tangents kept as exceptions, #576)
 *    Author:       Sebastian Toyos
 *
 *    The distance is gamemath's (#484, #576): math3d_view_distance_fov_calc takes the angle in steps of 8, the
 *    nearest one (an option of ours: libsgl passes 3, polygon.md's rule j = (a + 4) / 8), its half's tangent
 *    truncated toward zero (fix16_tan_trunc_step4: 4j is a multiple of 4, so its 16 KB table, not the 64 KB one,
 *    #623), and (W << 32) / |T| stopped at 7FFFFFFFH (polygon.md). Up to 45
 *    degrees that is SGL's tangent exactly; above it SGL's T(j) is a record's value that isn't the true tangent
 *    truncated in 5622 of the 8193 steps: SGL's error, kept below as an exception and counted (tan_table.inc,
 *    gen_tan.py).
 *
 *    Its own file, so that the 24 KB of the exceptions come only into a program that calls slPerspective:
 *    libsgl.a links an object file only for the names a program uses.
 */

#include <stdint.h>

#include <gamemath/fix16/fix16_trig_trunc.h>
#include <gamemath/math3d.h>

#include "sgl_internal.h"
#include "math_internal.h"

/* SGL exception: SGL's T(j) where it isn't gamemath's (gen_tan.py). */
#include "tan_table.inc"

/* The angle in steps of 8, the nearest (polygon.md, slPerspective, #386: every a from 0001H to FFFFH read with
 * TV_320x224, the rule and the record give all 65793 readings). An option of math3d_view_distance_fov_calc's:
 * its half angle is 4j. */
#define SGL_PERSPECTIVE_STEP_SHIFT	3

/* Sets the screen's distance from the angle of view: MsScreenDist, which slSynch puts back (system.md), the
 * near plane it gives (sprite.md: MsScreenDist shifted right by slZdspLevel's level, its fraction kept), and the
 * projection's distance (polygon.md: its fraction cleared, polygon.c). The calls before it keep the distance
 * they were made with (sprite.md, "The order": the key is taken in the call).
 *
 * The width is the screen's in dots, half of it W: 160 with TV_320x224 and TV_320x240, 352 with TV_704x480
 * (polygon.md). //? The other widths aren't measured: half of them too, as slInitSystem's distance (system.c).
 * //? What the projection does with 7FFFFFFFH isn't measured (polygon.md: after slPerspective(0) the next
 * slSynch didn't return, once): here it is a distance like any other. */
void
slPerspective(ANGLE angle)
{
	const int16_t width = (int16_t)_sgl_system.width;
	FIXED dist = math3d_view_distance_fov_calc(width, (angle_t)angle, SGL_PERSPECTIVE_STEP_SHIFT);

	/* SGL exception: the step's T(j) where SGL's isn't the true tangent truncated (gen_tan.py, 5622 of them).
	 * j is the step math3d_view_distance_fov_calc took. */
	const uint32_t j = ((uint32_t)(uint16_t)angle + ((1UL << SGL_PERSPECTIVE_STEP_SHIFT) >> 1))
	    >> SGL_PERSPECTIVE_STEP_SHIFT;

	if ((j >= SGL_TAN_EXCEPTION_FIRST) && (j < (SGL_TAN_EXCEPTION_FIRST + SGL_TAN_EXCEPTION_COUNT))) {
		const FIXED t = _sgl_tan_exception[j - SGL_TAN_EXCEPTION_FIRST];

		if (t != 0) {
			dist = math3d_view_distance_tan_calc(width, t);
		}
	}

	_sgl_system.screen_dist = dist;
	MsScreenDist = dist;
}
