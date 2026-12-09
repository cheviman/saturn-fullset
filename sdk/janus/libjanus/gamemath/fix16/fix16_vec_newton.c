/**
 *    Name:         fix16_vec_newton.c
 *    Description:  The table of first guesses of gamemath's fast unit vector (#588), shared by fix16_vec2.c and
 *                  fix16_vec3.c: 88 entries of 2^42 / sqrt(S), one for each value of the scaled vector's squared
 *                  length S >> 21, written by gen_vec_newton.py from the rule it states.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "fix16_vec-internal.h"

//ok, 09-12-2026
#include "fix16_vec_newton.inc"
