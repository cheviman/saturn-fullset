/**
 *    Name:         vdp1_erase_cover_test.h
 *    Description:  The erase cover discs' frames and record (#924): a list synced with vdp1_sync alone in Janus's
 *                  variable mode, drawing a square that moves along a band of the screen's top rows and another along
 *                  its bottom rows, and what the frame buffer drawn holds in each band when the list ends: the square
 *                  where it was drawn, and dots of its colour anywhere else, left from the frames before. Shared by
 *                  main.c and sdk/tests/vdp1_erase_cover.py, which parses this file.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The variable mode's change erases the buffer it changes to in the V blank, and the blank reaches only the top
 *    rows: 179 of 224 at 320 x 224 on NTSC (vdp1_sync_erase_rows_get(), VDP1 User's Manual ST-013-R3 4.4, Table 4.5,
 *    p. 50). The bottom band is under them: what a frame drew there is still in its buffer two frames later unless the
 *    list covers those rows (vdp1_sync_erase_cover_set()). The top band is inside them on every console: the erase
 *    clears it, cover or not, which tells that the read sees stale dots only where nothing erased them.
 */

#ifndef VDP1_ERASE_COVER_TEST_H
#define VDP1_ERASE_COVER_TEST_H

// ---------- The discs ----------
// EC_COVER, each disc's:
//	EC_COVER_POLYGON	vdp1_erase_cover: the list's first drawing command is vdp1_sync_erase_cover_set()'s polygon,
//				the erase area the default's (the whole screen). No stale dot anywhere, on the console and
//				on the emulators.
//	EC_COVER_NONE		vdp1_erase_cover_none: the same table skipped (CMDCTRL's JP), the erase area the default's:
//				the OutRunners port's list before #924. On the console the bottom band keeps the squares of
//				the frames before (a trail). The emulators erase the whole area at once (saturn-chevoz#315)
//				and show none: until chevoz erases at the console's reach, this disc doesn't fail there.
//	EC_COVER_AREA		vdp1_erase_cover_area, the check's control: the table skipped and the erase area cut to the
//				rows vdp1_sync_erase_rows_get() gives, as libgame2d's is (frame.c). Nothing erases the bottom
//				band on any machine, so its stale dots must be seen everywhere, or the read can't see them.
#define EC_COVER_NONE		0
#define EC_COVER_POLYGON	1
#define EC_COVER_AREA		2

// ---------- The frames ----------
// Frames drawn before the counted ones, so the first counted frame's buffer has been drawn and changed at least once.
#define EC_SETTLE		4
// The frames counted.
#define EC_FRAMES		60
// A square's side, in dots, and the step it moves by each frame along its band: positions 0 to 288, EC_POSITIONS of
// them, an odd count, so the square two frames before (the same buffer's) is never where it is now.
#define EC_SQUARE		16
#define EC_STEP			24
#define EC_POSITIONS		13
// The bands' first rows: the top's inside the erase's 179 rows, the bottom's under them, and under the ~190 the
// console's erase reached in the OutRunners port (the bottom ~15% of 224, 21-12-2026).
#define EC_TOP_Y		16
#define EC_BOTTOM_Y		200
// The screen: 320 x 224 without interlace, the OutRunners port's mode.
#define EC_SCREEN_WIDTH		320
#define EC_SCREEN_HEIGHT	224
// The frame buffer is 512 x 256 dots of 16 bits (ST-013-R3 Table 4.2, p. 36), from VDP1_FB(0), the one being drawn.
#define EC_FB_WIDTH		512

// ---------- The record ----------
// In VDP2 VRAM at EC_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it), vdp1_change's place;
// 32-bit words, big-endian.
#define EC_RECORD_OFFSET	0x5C000
// "ECVR" first and "DONE" last, so a record cut short has no done mark.
#define EC_MAGIC		0x45435652
#define EC_DONE			0x444F4E45
// What a frame that didn't come is recorded as.
#define EC_NONE			0xFFFFFFFF

#define EC_W_MAGIC		0
// The disc's EC_COVER_*.
#define EC_W_COVER		1
// vdp1_sync_erase_rows_get().
#define EC_W_ROWS		2
// What vdp1_sync_erase_cover_set() returned (1: rows to cover), written on every disc: the table is the same, skipped
// on two of them.
#define EC_W_COVERS		3
// The counted frames whose draw ended (the sprite draw end interrupt).
#define EC_W_FRAMES		4
// The counted frames whose square was whole in its band (EC_SQUARE x EC_SQUARE dots of its colour where it was
// drawn), and those with any dot of its colour elsewhere in the band (stale).
#define EC_W_TOP_FOUND		5
#define EC_W_TOP_STALE		6
#define EC_W_BOTTOM_FOUND	7
#define EC_W_BOTTOM_STALE	8
// The first counted frame (from 0) with a stale dot in the bottom band, EC_NONE if none.
#define EC_W_STALE_FIRST	9
// The stale dots in the bottom band of the last counted frame.
#define EC_W_STALE_LAST		10
#define EC_W_DONE		11
#define EC_RECORD_WORDS		(EC_W_DONE + 1)

#endif /* !VDP1_ERASE_COVER_TEST_H */
