/**
 *    Name:         level.h
 *    Description:  What libmic3d's levels of detail (#705) and texture sets (#700) share: how large a model is.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_LEVEL_H_
#define _MIC3D_LEVEL_H_

#include <stdint.h>

#include <gamemath/fix16.h>

// How many times its size a matrix draws a mesh, in fix16 (level.c).
uint32_t __level_scale_calculate(const fix16_mat33_t *rotation);

#endif /* !_MIC3D_LEVEL_H_ */
