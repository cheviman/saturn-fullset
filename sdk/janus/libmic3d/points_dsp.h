/**
 *    Name:         points_dsp.h
 *    Description:  A mesh's points through its matrix on the SCU DSP (#701), what render.c calls of it. Only in a
 *                  libmic3d built with CONFIG_MIC3D_POINTS_DSP; <mic3d/points_dsp.h> is a program's side.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_POINTS_DSP_INTERNAL_H_
#define _MIC3D_POINTS_DSP_INTERNAL_H_

#include <stdbool.h>

#include "mic3d/config.h"
#include "points.h"

#if CONFIG_MIC3D_POINTS_DSP

// The master's job on the DSP: what __points_xform(job) leaves, bit for bit. false, with nothing done, for a job the
// DSP isn't for (off, few points, colours, points where the SCU doesn't reach): __points_xform's then.
bool __points_dsp_xform(const points_job_t *job);

// render.c's _point_past: a point that is past something, and its outcode.
void __point_past(const points_job_t *job, const fix16_vec3_t *p, int32_t x, int32_t y, int32_t list,
	screen_point_t *screen_point, depth_value_t *depth_value);

#endif /* CONFIG_MIC3D_POINTS_DSP */

#endif /* !_MIC3D_POINTS_DSP_INTERNAL_H_ */
