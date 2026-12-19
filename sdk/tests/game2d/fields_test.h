/**
 *    Name:         fields_test.h
 *    Description:  The fields probe's record (#46, #554): how many fields each libgame2d frame takes, and at the
 *                  VBLANK-OUT after each change Janus asked for whether the VDP1 had changed its frame buffers yet.
 *                  Shared by fields.c and sdk/tests/game2d/fields.py, which parses this file.
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FIELDS_TEST_H
#define FIELDS_TEST_H

// Where the record goes: the last 4 KB of VDP2 VRAM-B0, which libgame2d leaves alone without tile maps (it keeps
// its back screen's tables at the end of B1, frame.c), and which the native's --dump writes whole.
#define FIELDS_RECORD_BANK	2
#define FIELDS_RECORD_OFFSET	0x1F000

// "FILD", written last, so a record cut short has none.
#define FIELDS_MAGIC		0x46494C44

// The record's 32-bit words.
#define FIELDS_W_MAGIC		0
// 1 on the control disc (EXTRA_FIELD), 0 on the probe.
#define FIELDS_W_CONTROL	1
// The frames endFrame ended while measuring, and the VBLANK-INs and VBLANK-OUTs in that time.
#define FIELDS_W_FRAMES		2
#define FIELDS_W_INS		3
#define FIELDS_W_OUTS		4
// The frames that took one field, two, and three or more: the VBLANK-OUTs between two returns of endFrame.
#define FIELDS_W_ONE		5
#define FIELDS_W_TWO		6
#define FIELDS_W_MORE		7
// The VBLANK-INs that came while the program was inside endFrame, its list drawn: where Janus asks for the change.
#define FIELDS_W_ASKED		8
// Of the VBLANK-OUTs after one of those, the ones where EDSR's CEF still read 1 (the change not made yet: "CEF is
// reset to 0 when the frame buffers are changed", ST-013-R3 4.6, p.52) and the ones where it read 0.
#define FIELDS_W_LATE		9
#define FIELDS_W_ON_TIME	10
// The VBLANK-INs whose callback read TVSTAT's VBLANK 0 (ST-058-R2 p.21): Janus's _vdp1_change_requested then takes
// the change for one written in the display (#437) and keeps the sync a field more.
#define FIELDS_W_VBLANK_0	11
// VCNT (EXTEN's latch, ST-058-R2 p.19 and 24) in the VBLANK-IN and VBLANK-OUT callbacks and right before endFrame:
// least and most.
#define FIELDS_W_VCNT_IN_MIN	12
#define FIELDS_W_VCNT_IN_MAX	13
#define FIELDS_W_VCNT_OUT_MIN	14
#define FIELDS_W_VCNT_OUT_MAX	15
#define FIELDS_W_VCNT_CALL_MIN	16
#define FIELDS_W_VCNT_CALL_MAX	17
// Every VBLANK-OUT whose callback read CEF 1, a change asked for or not. With libgame2d's VBE erase (discs up to
// 26a67146) the control's list, started after its VBLANK-IN, was drawn in the blank, and CEF read 1 at one VBLANK-OUT
// a frame; its clear by a 320 x 224 polygon since (#46) doesn't fit in the blank on the native, and reads 0 there.
#define FIELDS_W_CEF_OUT	18
// Of the VBLANK-OUTs after a change asked for, the ones whose EDSR read BEF 1: the change copies CEF, 1 with the list
// ended, to BEF (BEF is set to the CEF value upon a frame buffer change, ST-013-R3 4.6, p. 52), so
// one a frame reads 1 and shows that the read sees a 1. A change not made yet by that VBLANK-OUT (LATE) reads the BEF
// the change before it wrote, also 1: Janus asks for a change only with the list ended (vdp_sync.c).
#define FIELDS_W_BEF_OUT	19
#define FIELDS_RECORD_WORDS	20

// The frames run before measuring (initGame takes up to three fields, game2d.h), and the VBLANK-INs measured: ten
// seconds on NTSC.
#define FIELDS_WARMUP_FRAMES	60
#define FIELDS_MEASURED		600

#endif /* FIELDS_TEST_H */
