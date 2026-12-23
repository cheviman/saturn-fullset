/**
 *    Name:         vdp1_first_list_test.h
 *    Description:  The first list disc's forms and record (#983): a list whose draw starts as soon as the variable mode
 *                  is set, and whether its draw ends. Shared by main.c and sdk/tests/vdp1_first_list.py, which parses
 *                  this file.
 *    Version:      0.1.1
 *    Created:      23-12-2026
 *    Modified:     23-12-2026 (0.1.1: LINE_0 is a control when any list is cut, as on the console)
 *    Author:       Sebastian Toyos
 *
 *    Setting the mode asks for a frame buffer change, which comes within the H-blank-in after VBLANK-OUT (#604). A list
 *    being drawn at the change is cut: no draw end, CEF never set (#527). So the mode's setter must return after it.
 */

#ifndef VDP1_FIRST_LIST_TEST_H
#define VDP1_FIRST_LIST_TEST_H

// ---------- The forms ----------
// What sets the mode before each trial's list:
//	FL_FORM_JANUS	vdp1_sync_interval_set(-1). Every list must end.
//	FL_FORM_HELD	the same, with a V-blank-in callback that lasts until the display, once a trial: the setter misses that
//			blank and takes the next. Every list must end.
//?			An interrupt between the setter's sight of the blank and its write, which leaves the write in the
//			display, is covered in vdp_sync.c and not reached here: this form passes without that part too.
//	FL_FORM_LINE_0	the control: the same registers written here, and the wait for line 0 that vdp1_sync_interval_set()
//			had before #983. Not every list may end: none does on the native, and 5 of 16 did on the console (US Model 2,
//			23-12-2026).
//	FL_FORM_LATE	the second control: the change written in the display, and the wait for its line without looking at
//			where it was written. No list may end.
#define FL_FORM_JANUS		0
#define FL_FORM_HELD		1
#define FL_FORM_LINE_0		2
#define FL_FORM_LATE		3
#define FL_FORMS		4

// ---------- The trials ----------
#define FL_TRIALS		16
// The fields a list gets to end: it takes under two (FL_POLYGONS polygons of the whole screen).
#define FL_FIELDS		6
// Whole-screen polygons, 71,680 dots each: over a field's drawing together, so a change at the end of the field the list
// starts in finds it drawing.
#define FL_POLYGONS		10
#define FL_SCREEN_WIDTH		320
#define FL_SCREEN_HEIGHT	224

// ---------- The record ----------
// In VDP2 VRAM at FL_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it), 32-bit words, big-endian.
#define FL_RECORD_OFFSET	0x5C000
// "FLVR" first and "DONE" last, so a record cut short has no done mark.
#define FL_MAGIC		0x464C5652
#define FL_DONE			0x444F4E45

#define FL_W_MAGIC		0
#define FL_W_TRIALS		1
// Each form's lists that ended, by the sprite draw end interrupt, then each form's by EDSR's CEF.
#define FL_W_ENDS		2
#define FL_W_CEF		6
#define FL_W_DONE		10
#define FL_RECORD_WORDS		(FL_W_DONE + 1)

#endif /* !VDP1_FIRST_LIST_TEST_H */
