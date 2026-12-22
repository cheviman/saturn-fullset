/**
 *    Name:         divu.h
 *    Description:  What libmic3d's model_draw.c takes from Janus's cpu/divu.h, for building it on the PC (#928)
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The SH-2's divider as Janus drives it for fix16: a division set, and its quotient read later. This folder stands
 *    first on the PC's include path, so <cpu/divu.h> is this file there. gamemath_host.c has the bodies, the divider
 *    as C's and its overflow as it says beside math3d_view_point_project.
 */

#ifndef GAMEMATH_HOST_CPU_DIVU_H
#define GAMEMATH_HOST_CPU_DIVU_H

#include <stdint.h>

void cpu_divu_fix16_set(int32_t dividend, int32_t divisor);
uint32_t cpu_divu_quotient_get(void);

#endif /* !GAMEMATH_HOST_CPU_DIVU_H */
