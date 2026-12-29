/**
 *    Name:         view_distance.h
 *    Description:  The record of the view distance's test (#1210): shared by main.c and sdk/tests/mic3d_view_distance.py,
 *                  which parses this file.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VIEW_DISTANCE_H
#define VIEW_DISTANCE_H

// The angles the distances are worked out for, all of them: math3d_view_distance_calc clamps to 20..120 degrees
#define VD_ANGLE_FIRST		0x0E38
#define VD_ANGLE_LAST		0x5555
#define VD_ANGLES		(VD_ANGLE_LAST - VD_ANGLE_FIRST + 1)
// The widths, in the mode's units: VD_WIDTHS of them, VD_WIDTH_0 and VD_WIDTH_1
#define VD_WIDTHS		2
#define VD_WIDTH_0		320
#define VD_WIDTH_1		352

// The distance render_view_distance_set is asked for, a port's (#1210), and the angle of its 73.0578 degrees
#define VD_GIVEN		216
#define VD_GIVEN_ANGLE		13300
// Distances past what the angle gives: render_view_distance_set holds them to its ends
#define VD_PAST_NEAREST		10
#define VD_PAST_FARTHEST	5000

// The point put VD_GIVEN units ahead, VD_POINT_X right and VD_POINT_Y up of the eye's axis
#define VD_POINT_X		100
#define VD_POINT_Y		60

// The cases whose screen point is recorded, VD_W_POINTS on: x and y, as int32_t
#define VD_CASE_GIVEN		0	// render_view_distance_set(VD_GIVEN)
#define VD_CASE_ANGLE		1	// render_perspective_set(VD_GIVEN_ANGLE)
#define VD_CASE_90		2	// render_perspective_set(90 degrees)
#define VD_CASE_90_GIVEN	3	// render_view_distance_set of 90 degrees' distance
#define VD_CASE_NEAREST		4	// render_view_distance_set(VD_PAST_NEAREST)
#define VD_CASE_120		5	// render_perspective_set(120 degrees)
#define VD_CASE_FARTHEST	6	// render_view_distance_set(VD_PAST_FARTHEST)
#define VD_CASE_20		7	// render_perspective_set(20 degrees)
#define VD_CASE_BACK		8	// render_view_distance_set, then render_perspective_set(90 degrees)
#define VD_CASES		9

// The record, in VDP2 VRAM at VD_RECORD_OFFSET (from VRAM's start, as the emulator's --dump writes it), 32-bit words,
// big-endian; the distances at VD_TABLE_OFFSET, VD_ANGLES words for each width in turn
#define VD_RECORD_OFFSET	0x5C000
#define VD_TABLE_OFFSET		0x20000
#define VD_MAGIC		0x56445354
#define VD_DONE			0x444F4E45

#define VD_W_MAGIC		0
#define VD_W_POINTS		1
#define VD_W_DONE		(VD_W_POINTS + (2 * VD_CASES))

#endif /* !VIEW_DISTANCE_H */
