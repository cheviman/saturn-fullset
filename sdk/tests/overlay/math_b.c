/**
 *    Name:         math_b.c
 *    Description:  The overlay test's overlay MATHB (#1172): a call of fix16_sin(), which another overlay makes too.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include "math_test.h"

fix16_t
mathb_run(void)
{
	return fix16_sin(DEG2ANGLE(30.0f));
}
