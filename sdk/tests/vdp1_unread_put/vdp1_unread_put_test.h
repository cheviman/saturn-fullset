/**
 *    Name:         vdp1_unread_put_test.h
 *    Description:  The unread put discs' cases and record (#1106): shared by main.c and sdk/tests/vdp1_unread_put.py,
 *                  which parses this file.
 *    Version:      0.2.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026 (0.2.0: vdp1_sync_put_wait() after the sync's end, #1126)
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_UNREAD_PUT_TEST_H
#define VDP1_UNREAD_PUT_TEST_H

// ---------- The discs ----------
// How each picture's list gets to VRAM while the one before is drawn:
// VU_DISC_UNREAD	vdp1_sync_cmdt_unread_put(), into the other of two places.
// VU_DISC_BEFORE	the control of the wait: vdp1_sync_cmdt_put(), into the other of two places, as before #1106.
// VU_DISC_OVER		the control of the pictures: vdp1_sync_cmdt_unread_put() over the list being drawn.
#define VU_DISC_UNREAD		0
#define VU_DISC_BEFORE		1
#define VU_DISC_OVER		2

#define VU_SCREEN_WIDTH		320
#define VU_SCREEN_HEIGHT	224

// A picture's list: VU_STRIPES stripes of VU_STRIPE_ROWS rows from the top down, each drawn VU_LAYERS times, all in
// the picture's colour, and the end. It takes over a field to draw, and the VDP1 goes down the screen as it does, so
// commands changed under it show as stripes of another picture.
#define VU_STRIPES		28
#define VU_STRIPE_ROWS		8
#define VU_LAYERS		8
#define VU_LIST_COUNT		((VU_STRIPES * VU_LAYERS) + 1)

// The command tables in VRAM: the preamble's three, the one that jumps to the list of the moment, and two places
#define VU_JUMP_INDEX		3
#define VU_PLACE_0		64
#define VU_PLACE_1		(VU_PLACE_0 + 256)

// The pictures of each step, and the FRT's ticks (phi/32) from a list's start to the next one's put: some 6 ms, the
// drawing about a third down
#define VU_PICTURES		20
#define VU_DELAY_TICKS		5000

// The wait of a put across a sync's end (#1126), in the automatic interval: VU_WAIT_TRIALS puts of VU_WAIT_COUNT tables,
// some four lines long, to a place nothing draws, each VU_WAIT_TICKS (some two lines) later in the V blank than the last,
// so one of them is still going when the VBLANK-OUT ends the sync before it.
#define VU_WAIT_TRIALS		24
#define VU_WAIT_TICKS		100
#define VU_WAIT_COUNT		(2 * VU_LIST_COUNT)
#define VU_WAIT_PLACE		1024

// ---------- The steps ----------
// VU_STEP_VARIABLE	the variable interval (-1).
// VU_STEP_COMMIT	the same with the change held for the VDP2 commit (VDP1_SYNC_CHANGE_COMMIT).
// VU_STEP_FIXED	the fixed interval 2.
// VU_STEP_AROUND	the variable interval, with the puts and the render back to back: vdp1_sync_cmdt_put() of the
//			jump, the list's put right after it, vdp1_sync_render() right after that.
// VU_STEP_AFTER	the same with the two puts the other way round: the list's, the jump's vdp1_sync_cmdt_put() right
//			after it, vdp1_sync_render().
#define VU_STEP_VARIABLE	0
#define VU_STEP_COMMIT		1
#define VU_STEP_FIXED		2
#define VU_STEP_AROUND		3
#define VU_STEP_AFTER		4
#define VU_STEPS		5

// ---------- The record ----------
// In VDP2 VRAM at VU_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it), 32-bit words, big-endian.
#define VU_RECORD_OFFSET	0x5C000
// "VUPR" first and "DONE" last, so a record cut short has no done mark.
#define VU_MAGIC		0x56555052
#define VU_DONE			0x444F4E45

#define VU_W_MAGIC		0
#define VU_W_DISC		1
// vdp2_sync_busy(): before any vdp2_sync(), right after one asked for in the display, the turns of the loop on it, the
// V-blank-ins during the loop, and after it
#define VU_W_VDP2_IDLE		2
#define VU_W_VDP2_ASKED		3
#define VU_W_VDP2_TURNS		4
#define VU_W_VDP2_FIELDS	5
#define VU_W_VDP2_DONE		6
// the puts still going after the sync they were made in ended, and of those, the ones vdp1_sync_put_wait() left going
#define VU_W_WAIT_ACROSS	7
#define VU_W_WAIT_EARLY		8
#define VU_W_STEPS		9

// A step's words:
// the pictures read back from a frame buffer, those not wholly their own colour, and of those the ones with two colours
#define VU_S_CHECKED		0
#define VU_S_WRONG		1
#define VU_S_TORN		2
// the list's puts made with the list before still being drawn (CEF at 0)
#define VU_S_DRAWING		3
// the list's put, in FRT ticks: the least, the most and the sum of VU_PICTURES - 1
#define VU_S_PUT_MIN		4
#define VU_S_PUT_MAX		5
#define VU_S_PUT_SUM		6
// the vdp1_sync_cmdt_put() of the jump: the most
#define VU_S_JUMP_MAX		7
// the fields of the step, the render callbacks and the put callbacks
#define VU_S_FIELDS		8
#define VU_S_RENDERS		9
#define VU_S_PUTS		10
#define VU_STEP_WORDS		11

#define VU_W_DONE		(VU_W_STEPS + (VU_STEPS * VU_STEP_WORDS))
#define VU_RECORD_WORDS		(VU_W_DONE + 1)

#endif /* !VDP1_UNREAD_PUT_TEST_H */
