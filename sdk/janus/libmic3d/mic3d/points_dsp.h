/**
 *    Name:         mic3d/points_dsp.h
 *    Description:  libmic3d's points on the SCU DSP (#701), for a program that has a libmic3d built with
 *                  CONFIG_MIC3D_POINTS_DSP (config.h): without it these don't link.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_POINTS_DSP_H_
#define _MIC3D_POINTS_DSP_H_

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

__BEGIN_DECLS

/// @brief Has the SCU DSP turn the points of the meshes drawn from now on, or leaves them to the SH-2 (the start).
///
/// @details The DSP works out where a point is before the eye and its depth's sort list; the SH-2 divides, puts it on
/// the screen and cuts, meanwhile. The command list is the same, bit for bit. A mesh stays the SH-2's when it has fewer
/// points than render_points_dsp_min_set's, when it is lit, or when its points aren't in high work RAM, the one the
/// SCU's DMA is given. With RENDER_CPUS_SPLIT the DSP has the master's part.
///
/// While it is on the DSP is libmic3d's: its program is loaded with the first mesh after this call, and the program
/// starts none of its own, nor gives the job system jobs for the DSP (cpu/job.h). To use the DSP in between, turn it
/// off and then on again, which loads it again; so does a program after a change of width between 320 and 352 dots, as
/// the clock change leaves the SCU at its power-on (ST-169-R1, CKCHG352, p.30): without it the next mesh waits forever.
extern void render_points_dsp_set(bool on);

/// @brief The fewest points of a mesh the DSP is given (CONFIG_MIC3D_POINTS_DSP_MIN to start with; at least 1).
extern void render_points_dsp_min_set(uint32_t count);

/// @brief The meshes the DSP has worked out since the last call.
extern uint32_t render_points_dsp_count_get(void);

__END_DECLS

#endif /* !_MIC3D_POINTS_DSP_H_ */
