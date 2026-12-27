/**
 *    Name:         fixed.h
 *    Description:  The places mic3d_fixed looks at the walker from, and the record it leaves in VDP2 VRAM (#1048): fixed.c
 *                  includes it and fixed.py reads it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FIXED_H
#define FIXED_H

// The camera's places in the model's axes: every one of these distances, heights and turns with the others.
#define FIXED_DISTANCES 5
#define FIXED_DISTANCE_LIST { 100, 119, 120, 121, 140 }
#define FIXED_HEIGHTS 6
#define FIXED_HEIGHT_LIST { 30, 39, 41, 56, 71, 73 }
// Turns of FIXED_TURN_STEP degrees from FIXED_TURN_FIRST: none is on an end of a range.
#define FIXED_TURNS 36
#define FIXED_TURN_FIRST 4
#define FIXED_TURN_STEP 10

// The model's places in the world, the last two turned and moved: the test is by its axes, so they change nothing.
#define FIXED_WORLDS 3
// The ranges: walk.view's, and one of the same distance and height that goes more than half way round, from 300 to 500.
#define FIXED_RANGES 2
#define FIXED_WIDE_FIRST 300
#define FIXED_WIDE_LAST 500

// 32-bit words from FIXED_RECORD_OFFSET of VDP2 VRAM: FIXED_DONE, how many places were drawn from the list and how many of
// those lists had another count of commands than the frame's list, and then a byte a place, 1 where the camera is in the
// range: by range, world, distance, height and turn.
#define FIXED_RECORD_OFFSET 0
#define FIXED_DONE 0x46495845
#define FIXED_WORDS 3

#endif /* !FIXED_H */
