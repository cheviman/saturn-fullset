/**
 *    Name:         vdp1_window_put_test.h
 *    Description:  The window put disc's cases and record (#1131): shared by main.c and
 *                  sdk/tests/vdp1_window_put.py, which parses this file.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_WINDOW_PUT_TEST_H
#define VDP1_WINDOW_PUT_TEST_H

#define WP_SCREEN_WIDTH		320
#define WP_SCREEN_HEIGHT	224

// A picture's list: the preamble's three tables, a polygon over the whole screen in the picture's colour, and the end.
// WP_LONG_COUNT tables are the same list with tables after its end, that the VDP1 never reads: a transfer long enough
// (some eight lines) to be still going when the sync before it ends.
#define WP_LIST_COUNT		5
#define WP_LONG_COUNT		1024

// ---------- The cases ----------
// Where the list B of a trial is put, and where it is rendered. A was put, rendered and synced just before.
// WP_CASE_NORMAL	the control: put after vdp1_sync_wait(), as the samples do.
// WP_CASE_WINDOW	put and rendered between the V-blank-in that ends A and the VBLANK-OUT that ends its sync.
// WP_CASE_LATE		put there, rendered after vdp1_sync_wait().
// WP_CASE_ACROSS	a long list put there, each trial WP_ACROSS_TICKS later, rendered right after: in some, its
//			transfer is still going when the sync ends.
// WP_CASE_STREAM	WP_STREAM_PICTURES lists, each put, rendered and synced with no wait at all.
#define WP_CASE_NORMAL		0
#define WP_CASE_WINDOW		1
#define WP_CASE_LATE		2
#define WP_CASE_ACROSS		3
#define WP_CASE_STREAM		4
#define WP_CASES		5

// ---------- The modes ----------
// vdp1_sync_interval_set()'s: automatic, fixed 2 and variable with no cap
#define WP_MODES		3
#define WP_MODE_AUTO		0
#define WP_MODE_FIXED		1
#define WP_MODE_VARIABLE	2

#define WP_TRIALS		8
#define WP_ACROSS_TRIALS	24
#define WP_ACROSS_TICKS		100
#define WP_STREAM_PICTURES	20

// ---------- The record ----------
// In VDP2 VRAM at WP_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it), 32-bit words, big-endian.
#define WP_RECORD_OFFSET	0x5C000
// "VWPT" first and "DONE" last, so a record cut short has no done mark
#define WP_MAGIC		0x56575054
#define WP_DONE			0x444F4E45

#define WP_W_MAGIC		0
#define WP_W_CASES		1

// A case's words:
// the lists B (the stream's: all its lists), and of those the ones put while the sync before them still ran
#define WP_S_PUT		0
#define WP_S_INSIDE		1
// the render callbacks, and how many the case's lists ask for
#define WP_S_RENDERS		2
#define WP_S_ASKED		3
// the lists B read back from their frame buffer, and those not there (0 and 0 in the automatic interval, which draws
// every field from VRAM)
#define WP_S_CHECKED		4
#define WP_S_LOST		5
// vdp1_sync_put_wait() returned with the list's transfer still going
#define WP_S_EARLY		6
// the fields the case took
#define WP_S_FIELDS		7
#define WP_CASE_WORDS		8

#define WP_W_DONE		(WP_W_CASES + (WP_MODES * WP_CASES * WP_CASE_WORDS))
#define WP_RECORD_WORDS		(WP_W_DONE + 1)

#endif /* !VDP1_WINDOW_PUT_TEST_H */
