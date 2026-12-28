/**
 *    Name:         vdp1_sync_order_test.h
 *    Description:  The sync order disc's numbers (#1137), read by main.c and by sdk/tests/vdp1_sync_order.py, which
 *                  parses the #define lines.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_SYNC_ORDER_TEST_H
#define VDP1_SYNC_ORDER_TEST_H

#define SO_SCREEN_WIDTH		320
#define SO_SCREEN_HEIGHT	224

// Where the record is left in VDP2 VRAM, past dbgio's
#define SO_RECORD_OFFSET	0x00060000
#define SO_MAGIC		0x534F5244
#define SO_DONE			0x444F4E45

// The interval modes, in this order: automatic, fixed 2, variable
#define SO_MODES		3
#define SO_MODE_AUTO		0
#define SO_MODE_FIXED		1

// The cases, in this order
#define SO_CASE_NORMAL		0	// put, render, sync: the control
#define SO_CASE_NO_RENDER	1	// put, sync
#define SO_CASE_RENDER_AFTER	2	// put, sync, render
#define SO_CASE_STREAM		3	// put and sync, again and again, with no wait
#define SO_CASE_WINDOW		4	// put and sync between the V-blank-in that ends the synced list and VBLANK-OUT
#define SO_CASE_TWICE		5	// two puts in that window, then render and sync
#define SO_CASE_ACROSS		6	// a long put in the window, a second one after VBLANK-OUT while the first is sent
#define SO_CASES		7

#define SO_TRIALS		4
#define SO_STREAM_PICTURES	12
// The V-blank-ins from the one that finds the list ended to the one of its change, in the fixed interval of 2
#define SO_FIXED_CHANGE_FIELDS	2
// The fields a sync is given to end before it is taken as hung
#define SO_LIMIT_FIELDS		30

// A short list: the preamble's three, the polygon and the end
#define SO_LIST_COUNT		5
// A long list: what the SCU's DMA is still sending at VBLANK-OUT, when put at the V-blank-in (the native sends 107
// tables a line, vdp_sync.c, and the blank of 224 lines is under 40 of them)
#define SO_LONG_COUNT		6000

// The record's words
#define SO_W_MAGIC		0
#define SO_W_CASES		1
// A case's words
#define SO_CASE_WORDS		10
#define SO_S_ASKED		0	// render callbacks the case should have
#define SO_S_RENDERS		1	// render callbacks it had
#define SO_S_PUTS		2	// puts made
#define SO_S_SENT		3	// put callbacks
#define SO_S_HUNG		4	// syncs still running after SO_LIMIT_FIELDS
#define SO_S_LOST		5	// lists not in their frame buffer
#define SO_S_CHECKED		6	// lists looked for
#define SO_S_PARTIAL		7	// vdp1_sync_render() returned with the put's transfer still going
#define SO_S_INSIDE		8	// the case's condition held: put while a sync ran, or with the first put still sent
#define SO_S_FIELDS		9

// After the cases, the render callbacks of a vdp1_sync() alone in the variable interval, after a list the automatic one
// synced with no render: none is due
#define SO_W_LEFTOVER		(SO_W_CASES + (SO_MODES * SO_CASES * SO_CASE_WORDS))

#define SO_RECORD_WORDS		(SO_W_LEFTOVER + 2)

#endif /* !VDP1_SYNC_ORDER_TEST_H */
