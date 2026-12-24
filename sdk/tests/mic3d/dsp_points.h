/**
 *    Name:         dsp_points.h
 *    Description:  The values of the disc that times libmic3d's points on the SCU DSP (#701), for dsp_points.c and
 *                  dsp_points.py, which reads this file: the meshes, the runs and the record in VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DSP_POINTS_TEST_H
#define DSP_POINTS_TEST_H

#define DP_VERSION		1

// The meshes: the first points of one grid, so each size has the smaller ones' work and its own.
#define DP_SIZES		8
#define DP_COLUMNS		24
#define DP_ROWS			20
#define DP_POINTS		(DP_COLUMNS * DP_ROWS)

// Two grids: one whose points are all on the screen, which is timed, and one ten times wider that surrounds the
// camera, with points past every side, the near plane and the far one, which is only compared.
#define DP_SPREAD		4
#define DP_SPREAD_WIDE		40

// Each size's runs: the SH-2, the DSP, the DSP, the SH-2, this many times, with one CPU and then with both.
#define DP_REPS			8
#define DP_ORDER		4

// Comparisons: every size's two grids, with one CPU and with both.
#define DP_COMPARED		(DP_SIZES * 2 * 2)

// ---------- The record ----------
// 32-bit words, big-endian, at DP_RECORD_OFFSET of VDP2 VRAM, which the text doesn't use.
#define DP_RECORD_OFFSET	0x5F000
#define DP_MAGIC		0x44535054UL	// "DSPT"
#define DP_DONE			0x444F4E45UL	// "DONE", written last
#define DP_W_MAGIC		0
#define DP_W_DONE		1
#define DP_W_VERSION		2
#define DP_W_EQUAL		3	// of DP_COMPARED
#define DP_W_MESHES		4	// the meshes the DSP did
#define DP_W_CLOCK		5	// cpu_perf_clock_t
// Then for each size: its points, and in ticks of 8 cycles the sum of its runs by the SH-2 and with the DSP, with one
// CPU and with both, how many of DP_REPS the DSP won with one CPU, and the DSP's own time with nobody using its results.
#define DP_W_SIZES		8
#define DP_SIZE_WORDS		8
#define DP_S_POINTS		0
#define DP_S_ALONE		1	// the SH-2's, then the DSP's
#define DP_S_SPLIT		3	// the SH-2's, then the DSP's
#define DP_S_WINS		5
#define DP_S_OWN		6

#endif /* !DSP_POINTS_TEST_H */
