/**
 *    Name:         call_mask.h
 *    Description:  The record of render_list_call()'s mask test (#1209): shared by main.c and
 *                  sdk/tests/mic3d_call_mask.py, which parses this file.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CALL_MASK_H
#define CALL_MASK_H

// The trials of each of the three cases
#define CM_TRIALS		8

// The record, in VDP2 VRAM at CM_RECORD_OFFSET (from VRAM's start, as the emulator's --dump writes it), 32-bit words,
// big-endian
#define CM_RECORD_OFFSET	0x5C000
#define CM_MAGIC		0x434D534B
#define CM_DONE			0x444F4E45

#define CM_W_MAGIC		0
// The case being run when the record was last written: 1 idle, 2 sync running, 3 put pending, 4 all done
#define CM_W_STAGE		1
// Each case's sums over its trials: the V-blank-out handlers that ran inside render_list_call(), those that ran when the
// mask came down, the calls that returned with a mask other than 15, and the lists drawn by the two render_list_call()s
// (the masked one and, when the list was left pending, the one after)
#define CM_W_IDLE_INSIDE	2
#define CM_W_IDLE_AFTER		3
#define CM_W_IDLE_MASK		4
#define CM_W_IDLE_DRAWN		5
#define CM_W_BUSY_INSIDE	6
#define CM_W_BUSY_AFTER		7
#define CM_W_BUSY_MASK		8
// The lists drawn when the mask was brought down, before the call after it: the one the sync had running
#define CM_W_BUSY_DRAWN_EARLY	9
#define CM_W_BUSY_DRAWN		10
#define CM_W_PUT_MASK		11
// The lists drawn by the masked call with a put's end pending: 0, the list stays pending
#define CM_W_PUT_DRAWN_EARLY	12
#define CM_W_PUT_DRAWN		13
#define CM_W_DONE		14

#endif /* !CALL_MASK_H */
