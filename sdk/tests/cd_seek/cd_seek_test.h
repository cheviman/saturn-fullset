/**
 *    Name:         cd_seek_test.h
 *    Description:  #833's probe: a Play from a pause, polled as a file loader polls it, Get Sector Number at each SCDQ
 *                  the block raises, until the play's sectors are in; its cases, the counts and the record. The one
 *                  source for main.c and sdk/tests/cd_seek.py, which reads it; what the CD block probes share is in
 *                  ../cd_probe/cd_probe.h.
 *    Version:      0.3.0
 *    Created:      16-12-2026
 *    Modified:     22-12-2026 (0.3.0: SK_W_SWITCH, the hand-over to the console's own drive)
 *    Author:       Sebastian Toyos
 */

#ifndef CD_SEEK_TEST_H
#define CD_SEEK_TEST_H

// PAT.BIN's sectors (cd_probe.h's pattern), then SK_FILL_SECTORS of zeros (ZFILL.BIN) for the pickup to go far. S is
// PAT.BIN's first sector. Only CTL needs them: B265 and F2813 read Virtua Cop's own FADs, which lie in this disc's data
// track and in Daytona USA's (0096H-1109H, cd_play 0.1.2 on the console, 16-12-2026), so the disc runs from SAROO's SD
// with either in the drive. A disc with no PAT.BIN in its root (a game's) runs B265 and F2813 only.
#define SK_SECTORS			48
#define SK_FILL_SECTORS			12800

// The cases. Each starts from a paused drive with every partition and filter reset (cd_probe.c's cp_between), and
// ends with the Play it measures, its answer kept, then up to SK_EVENTS polls from that answer on.
//	CTL	cd_replay 0.2.0's FAR, the same commands at the same pace: Play S+SK_CTL_BACK count SK_CTL_AWAY_COUNT, PEND,
//		cp_between, Set CD Device Connection 0, Play S count SK_CTL_COUNT, then Get Sector Number once a field
//		(SK_CTL_POLLS of them). The console's own block answered it on 16-12-2026 (a CD-R, SAROO CTRL 3000): BUSY
//		0, BUSY 0, then SEEK 0 for the other 14. That answer is the control. Here each poll also keeps whether SCDQ
//		came since the one before.
//	B265	a loader's Play 265 sectors back from where its last play ended (the bus traffic of Virtua Cop's boot on
//		the native, #833: Play SK_B265_AWAY_FAD count SK_B265_AWAY_COUNT read to its end, 0C88H, and PEND, then
//		Set CD Device Connection to none, Reset Selector twice, SK_B265_PAUSE_FIELDS after PEND the loader's
//		filter commands, Set CD Device Connection 0, SK_LOADER_GAP_FIELDS, Play SK_B265_FAD count SK_B265_COUNT).
//		0.1.0 started the first play at the measured Play's FAD + 265 and so measured a seek of 481 sectors.
//	F2813	a loader's Play 2813 sectors ahead after a one-sector read paused by Seek FFFFFFH (Virtua Cop's boot
//		again: Play of one sector at SK_F2813_READ_FAD, the sector, Reset Selector, Seek FFFFFFH, Reset
//		Selector, SK_F2813_PAUSE_FIELDS, the filter commands, Set CD Device Connection 0, SK_LOADER_GAP_FIELDS,
//		Play SK_F2813_FAD count SK_F2813_COUNT).
// B265 and F2813 poll as that loader did: three Get Sector Number at once (SK_QUICK_POLLS), then one each time SCDQ
// comes, SCDQ cleared before each; with no SCDQ for SK_SCDQ_WAIT_FIELDS fields the poll goes anyway, marked. Between
// them, as the loader did, Get CD Status over and over: each answer whose status byte or FAD differs from the one kept
// before it is kept (SK_CHANGES at most), with when it came. On the native (16-12-2026, #833) the loader took its
// sectors when the FAD reported during the seek was the Play's and went another way when it was the one the pickup
// left: what the console's block reports there is the question. Their sectors are left in the buffer (the play's count
// fits it) and the polls end when every one is in or after SK_EVENTS.
#define SK_CASE_CTL			0
#define SK_CASE_B265			1
#define SK_CASE_F2813			2
#define SK_CASES			3
#define SK_CTL_BACK			12762	// cd_replay's RP_FAR_BACK: 347CH - 2A2H, Daytona USA's race load
#define SK_CTL_AWAY_COUNT		4
#define SK_CTL_COUNT			19
#define SK_CTL_POLLS			16
#define SK_B265_AWAY_FAD		0x0BB0UL
#define SK_B265_AWAY_COUNT		216	// D8H: 0BB0H to 0C88H
#define SK_B265_FAD			0x0B7FUL	// 0C88H - 265
#define SK_B265_COUNT			43	// 2BH
#define SK_B265_PAUSE_FIELDS		13	// PEND to the Play, about 13 fields on the native
#define SK_F2813_READ_FAD		0x00ACUL	// its last one-sector read: the pickup stops at 00ADH
#define SK_F2813_FAD			0x0BAAUL	// 00ADH + 2813
#define SK_F2813_COUNT			6
#define SK_F2813_PAUSE_FIELDS		30	// Seek FFFFFFH to the Play, about 30 fields on the native
#define SK_LOADER_GAP_FIELDS		1	// Set CD Device Connection 0 to the Play
#define SK_QUICK_POLLS			3
#define SK_SCDQ_WAIT_FIELDS		3
#define SK_EVENTS			24
#define SK_CHANGES			20

// The waits, in fields: a play's PEND at most SK_PEND_WAIT_FIELDS.
#define SK_PEND_WAIT_FIELDS		600
// A command answered WAIT (#834) is sent again, at most this many times in a row (stream.c's bound, 16).
#define SK_RETRY_MAX			16

// The loader's filter commands before its Play, CR1-CR4 each, filter 0 and partition 0 (the bus traffic, #833):
// Set Filter Mode 01H, Set Filter Subheader Conditions all zero, Set Filter Connection true to partition 0 and false
// to none, Set Filter Mode 41H, Set Filter Subheader Conditions channel FFH masks FFFFH, Set Filter Range (the play's
// FAD and count, main.c's), Get Sector Number, Set Filter Connection again.
#define SK_FILTER_MODE_1		0x4401UL
#define SK_FILTER_SUBHEADER_ZERO	0x4200UL
#define SK_FILTER_CONNECTION		0x4603UL
#define SK_FILTER_CONNECTION_CR2	0x00FFUL
#define SK_FILTER_MODE_41		0x4441UL
#define SK_FILTER_SUBHEADER_ALL		0x42FFUL
#define SK_FILTER_SUBHEADER_ALL_CR2	0xFFFFUL
#define SK_FILTER_SUBHEADER_ALL_CR4	0xFFFFUL
#define SK_FILTER_RANGE			0x4000UL
#define SK_DISCONNECT_CR3		0xFF00UL	// Set CD Device Connection to no filter
#define SK_SEEK_PAUSE_CR1		0x11FFUL	// Seek FFFFFFH: pause where the pickup is
#define SK_SEEK_PAUSE_CR2		0xFFFFUL

// An event: the FRT ticks (phi/32) from the Play's answer to the poll's answer, below SK_E_FLAGS_SHIFT, and the flags
// above it; then the poll's status byte << SK_E_STATUS_SHIFT | its count (CR4). CP_TIMEOUT where the poll didn't
// come back. Flags: SK_E_SCDQ when SCDQ came before the poll (since the one before, CTL; waited for, B265 and F2813),
// SK_E_CSCT when CSCT did.
#define SK_E_FLAGS_SHIFT		24
#define SK_E_TICKS_MASK			0xFFFFFFUL
#define SK_E_SCDQ			0x01UL
#define SK_E_CSCT			0x02UL
#define SK_E_STATUS_SHIFT		16
#define SK_E_COUNT_MASK			0xFFFFUL
#define SK_E_WORDS			2

// A change of Get CD Status's answer: the status byte << SK_E_FLAGS_SHIFT | the FRT ticks from the Play's answer,
// then the FAD (CR3's low byte, CR4).
#define SK_G_FAD_MASK			0xFFFFFFUL
#define SK_G_WORDS			2

// A case (SK_CASE_WORDS): the commands answered WAIT, the waits that ran out, the SCDQs that came while the loader
// paused before its Play (B265's SK_B265_PAUSE_FIELDS from Set CD Device Connection to none, F2813's
// SK_F2813_PAUSE_FIELDS after its Seek; CTL keeps none: CP_NOT_WAITED), the Play's command slot (cd_probe.h's
// CP_CMD_WORDS: fields, CR1-CR4), the events kept, the events, the changes kept (CTL sends no Get CD Status: 0) and the
// changes.
#define SK_C_WAITS			0
#define SK_C_TIMEOUTS			1
#define SK_C_PAUSE_SCDQ			2
#define SK_C_PLAY			3
#define SK_C_EVENTS			(SK_C_PLAY + 5)
#define SK_C_EVENT			(SK_C_EVENTS + 1)
#define SK_C_CHANGES			(SK_C_EVENT + SK_EVENTS * SK_E_WORDS)
#define SK_C_CHANGE			(SK_C_CHANGES + 1)
#define SK_CASE_WORDS			(SK_C_CHANGE + SK_CHANGES * SK_G_WORDS)

// The record (cd_probe.h's): its first CP_W_PROBE words are the start's, the cases after them, then what
// saroo_cd_block_console() returned (SK_SWITCH_NONE: not called, the console's own block already had the bus).
#define SK_W_CASE			5
#define SK_W_SWITCH			(SK_W_CASE + SK_CASES * SK_CASE_WORDS)
#define SK_W_DONE			(SK_W_SWITCH + 1)
#define SK_RECORD_WORDS			(SK_W_DONE + 1)
#define SK_SWITCH_NONE			0x7FFFFFFFUL	// no return of saroo_cd_block_console()'s: those are 0 or negative

#endif /* !CD_SEEK_TEST_H */
