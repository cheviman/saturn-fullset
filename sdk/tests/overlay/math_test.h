/**
 *    Name:         math_test.h
 *    Description:  What sdk/tests/overlay's programs with libjanus's gamemath in their overlays (#1172) share: the overlays'
 *                  entries.
 *    Version:      0.1.1
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MATH_TEST_H
#define MATH_TEST_H

#include <stdint.h>

#include <mic3d.h>

// STAGE's: draws a quad turned by fix16_sin() and fix16_cos(), seen by a camera, on the program's work area, and gives
// the CRC of the command tables of its faces and their count.
extern uint32_t stage_run(workarea_mic3d_t *workarea, uint32_t *commands);
// MATHA's and MATHB's: the sine of 30 degrees, each by its own call of fix16_sin().
extern fix16_t matha_run(void);
extern fix16_t mathb_run(void);

#endif /* MATH_TEST_H */
