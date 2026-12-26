/**
 *    Name:         vdp1_interval_test.h
 *    Description:  The interval discs' cases and record (#1060, #1063, #1066): what vdp1_sync_interval_set() leaves the VDP1
 *                  doing. Shared by main.c and sdk/tests/vdp1_interval.py, which parses this file.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026 (0.2.0: the fixed mode's first list, #1066)
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_INTERVAL_TEST_H
#define VDP1_INTERVAL_TEST_H

// ---------- The discs ----------
// VI_DISC_DOUBLE	320 x 448, double-density interlace. Lists that take most of a field, begun in the middle of one,
//			with the mode set from the automatic one just before. Before #1060 the VBLANK-OUT handler wrote the
//			automatic mode's FBCR over the variable mode's change, and the first list never ended.
// VI_DISC_ERASE	320 x 224. Both frame buffers are filled with a colour, the variable or the fixed mode is set and a list
//			with nothing but the covering polygon is drawn: the colour's dots left in its buffer. Before #1063, and
//			before #1066 in the fixed mode, the rows the polygon doesn't cover kept them all.
// VI_DISC_BUSY		320 x 224. A mode set over another with a list synced and still drawing: the sync must end, its render
//			callback be called once, and the lists after it go on.
#define VI_DISC_DOUBLE		0
#define VI_DISC_ERASE		1
#define VI_DISC_BUSY		2

#define VI_SCREEN_WIDTH		320
#define VI_SCREEN_HEIGHT	224
// The fields a sync gets to end before it is given up
#define VI_STUCK_FIELDS		20

// ---------- The steps ----------
// Each disc's steps, in this order, each with its result: VI_STEP_WORDS words from VI_W_STEPS on.
//
// VI_DISC_DOUBLE:	0 the variable mode, 1 the fixed mode with interval 1, 2 the same with 3, 3 the control: the variable
//			mode, and FBCR written after it as the VBLANK-OUT handler did before #1060. No list of its may end.
#define VI_DOUBLE_STEPS		4
#define VI_DOUBLE_CONTROL	3
// The lists of each step
#define VI_LISTS		60
// The line, in a field's lines, the lists begin at
#define VI_START_LINE		112
// The whole-screen polygons of a list
#define VI_POLYGONS		6
//
// VI_DISC_ERASE:	0 the erase mode, 1 the control: VDP1_SYNC_MODE_CHANGE_ONLY, which erases nothing, so every dot the
//			polygon doesn't cover must be found. 2 the fixed mode with interval 1, set in the display, and 3 set in the
//			V blank, too late for that blank's erase: every dot must be found, and the call mustn't wait for another.
#define VI_ERASE_STEPS		4
#define VI_ERASE_CONTROL	1
#define VI_ERASE_FIXED		2
#define VI_ERASE_FIXED_VBLANK	3
// The line the mode is set at, but in step 3
#define VI_ERASE_CALL_LINE	112
//
// VI_DISC_BUSY:	the interval set from and the one set to, for each step
#define VI_BUSY_STEPS		6
#define VI_BUSY_PAIRS		{ 0, -1 }, { 0, 1 }, { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 }
// The lists after it
#define VI_BUSY_LISTS		4
// The whole-screen polygons of the list being drawn, over a field's drawing
#define VI_BUSY_POLYGONS	10

// ---------- The record ----------
// In VDP2 VRAM at VI_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it), 32-bit words, big-endian.
#define VI_RECORD_OFFSET	0x5C000
// "VIVR" first and "DONE" last, so a record cut short has no done mark.
#define VI_MAGIC		0x56495652
#define VI_DONE			0x444F4E45

#define VI_W_MAGIC		0
#define VI_W_DISC		1
// vdp1_sync_erase_rows_get()
#define VI_W_ROWS		2
#define VI_W_STEPS		3
// A step's words. VI_DISC_DOUBLE: the lists whose sync ended, the least and the most fields one took from the second
// on. VI_DISC_ERASE: the colour's dots found in the first list's buffer over the rows the erase reaches and under them,
// the ones filled, and the V blanks that began during the call. VI_DISC_BUSY: whether the sync found by the setter ended (1), the render callbacks it had, and
// the lists after it that ended.
#define VI_STEP_WORDS		4
#define VI_STEPS_MAX		6
#define VI_W_DONE		27
#define VI_RECORD_WORDS		(VI_W_DONE + 1)

#endif /* !VDP1_INTERVAL_TEST_H */
