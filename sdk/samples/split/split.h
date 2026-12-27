/**
 *    Name:         split.h
 *    Description:  The split sample's numbers (#1097), which main.c shows and sdk/tests/split.py works out apart.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SPLIT_H
#define SPLIT_H

#define SPLIT_WIDTH 320
#define SPLIT_HEIGHT 224

// The water goes from the first line to the last and back, so many lines a frame.
#define SPLIT_FAST_STEP 3
// The same with frames of SPLIT_LONG_FIELDS fields, so many lines each.
#define SPLIT_LONG_STEP 12
#define SPLIT_LONG_FIELDS 3
// Frames with no split between one part and the next.
#define SPLIT_NONE_FRAMES 8

// The back plane under the water moves this far to the left.
#define SPLIT_WATER_SHIFT 5
// The status bar: its first line, and the map's row it shows there.
#define SPLIT_BAR_LINE 200
#define SPLIT_BAR_ROW 56

// Where the water's palettes are in colour RAM: the planes' are at 0 and 256.
#define SPLIT_GROUND_WATER 512
#define SPLIT_BACK_WATER 768

// The colour offset the back plane has under the water, of 255.
#define SPLIT_WATER_R (-48)
#define SPLIT_WATER_G (-16)
#define SPLIT_WATER_B 32

#endif // !SPLIT_H
