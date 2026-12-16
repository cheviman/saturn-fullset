/**
 *    Name:         cd_replay_test.h
 *    Description:  #652's probe: a Play with the same start while that play still reads it (Daytona USA's loader,
 *                  #365), its cases, the counts and the record. The one source for main.c and sdk/tests/cd_replay.py,
 *                  which reads it; what the CD block probes share is in ../cd_probe/cd_probe.h.
 *    Version:      0.2.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026 (0.2.0: FAR, Daytona's race load after a far pause)
 *    Author:       Sebastian Toyos
 */

#ifndef CD_REPLAY_TEST_H
#define CD_REPLAY_TEST_H

// PAT.BIN's sectors (cd_probe.h's pattern). Every case plays from its first sector; the most a case can take is
// RP_INDEX_SLOTS.
#define RP_SECTORS			48

// The cases, each from a paused drive with every partition and filter reset (cd_probe.c's cp_between), the drive
// connected to filter 0 and Play FAD S count N:
//	CTL	cd_reads' pass R, the same commands: Get Sector Number until it holds RP_CTL_FIRST, Play S for N less what
//		it held, the count waited for until it stops moving, then the partition's sectors by Get Then Delete
//		Sector Data. The console's own block answered it on 15-12-2026 (cd_reads 0.1.0 on a CD-R, SAROO CTRL
//		3000): sectors 0-8, then 0-23. That answer is the control: this disc's CTL must give it again.
//	D8, D4,	Daytona USA's loader as #652 has it (US disc MK-81200, FAD 2A2H, RP_D_COUNT sectors): Get Sector Number
//	D1	until it holds k (8, 4, 1), Get CD Status, Set CD Device Connection 0, Play S count N-k with the k
//		sectors not deleted, then each sector as it comes by Get Sector Data, End Data Transfer, Delete Sector
//		Data, until none has come for RP_SETTLE_FIELDS.
//	D0	the same with the second Play sent right after the first's answer: k is what one Get Sector Number held.
//	NEXT	the same as D4 with the second Play from the sector after the k (S+k, count N-k): a play that is not the
//		same start, to set its pause beside the others'.
//	FAR	Daytona's race load as the native ran it (16-12-2026, #652): the drive paused RP_FAR_BACK sectors past S
//		(the race's CDDA at FAD 347CH, its file at 2A2H), Play S count N, Get Sector Number once a field
//		(RP_TIMELINE_POLLS of them, each kept: its status byte and count), and at the first that holds k > 0 the
//		loader's Get CD Status, Set CD Device Connection 0 and Play S count N-k; then each sector as it comes. On
//		the native the polls read BUSY 0, BUSY 0, PLAY 2, the loader played again with k = 2, and under the
//		console's rule (cd_replay 0.1.0) the race's textures came out shifted; the console draws them, so what it
//		answers before that Play is the question. The drive goes there by a Play of RP_FAR_COUNT sectors in
//		ZFILL.BIN, RP_FILL_SECTORS of zeros the disc holds after PAT.BIN, and a pause.
// cd_replay 0.1.0 on the console (16-12-2026): CTL 00-07 00-17, D8 00-09 00-0A, D4 00-03 00-0E, D1 00 00-11, D0 00-12,
// NEXT 00-12; every second Play answered BUSY with the FAD the pickup had reached.
#define RP_CTL_COUNT			32
#define RP_CTL_FIRST			8
#define RP_D_COUNT			19
#define RP_CASE_CTL			0
#define RP_CASE_D8			1
#define RP_CASE_D4			2
#define RP_CASE_D1			3
#define RP_CASE_D0			4
#define RP_CASE_NEXT			5
#define RP_CASE_FAR			6
#define RP_CASES			7
#define RP_FAR_BACK			12762	// 347CH - 2A2H
#define RP_FAR_COUNT			4
#define RP_FILL_SECTORS			12800
#define RP_TIMELINE_POLLS		16
#define RP_TIMELINE_FIELDS		1	// the loader's polls came about a field apart
#define RP_K_D8				8
#define RP_K_D4				4
#define RP_K_D1				1
#define RP_K_D0				0

// The waits, in fields (cd_reads_test.h's): the count stopped moving for RP_SETTLE_FIELDS, at most
// RP_SETTLE_WAIT_FIELDS; the first sector after the second Play, at most RP_GAP_FIELDS.
#define RP_SETTLE_FIELDS		30
#define RP_SETTLE_WAIT_FIELDS		600
#define RP_GAP_FIELDS			60
// A command answered WAIT (#834) is sent again, at most this many times in a row (stream.c's bound, 16).
#define RP_RETRY_MAX			16

// The index the record keeps for a sector: which of the file's sectors it is, RP_INDEX_BAD when its words aren't one
// of the file's sectors whole, RP_INDEX_NONE where no sector was taken.
#define RP_INDEX_BAD			0xFFUL
#define RP_INDEX_NONE			0xFEUL
#define RP_INDEX_SLOTS			48
#define RP_INDEX_WORDS			(RP_INDEX_SLOTS / 4)

// A case (RP_CASE_WORDS): the sectors taken, those not whole, the waits that ran out, the commands answered WAIT, what
// the poll held before the second Play, Get CD Status's CR1 before it (Daytona's), the FRT ticks from the second
// Play's answer to the next CSCT (RP_GAP_FIELDS at most, else CP_TIMEOUT), the second Play's command slot
// (cd_probe.h's CP_CMD_WORDS: fields, CR1-CR4) and each sector's index in the order taken, four to a word, the
// first in the upper byte.
#define RP_C_GOT			0
#define RP_C_BAD			1
#define RP_C_TIMEOUTS			2
#define RP_C_WAITS			3
#define RP_C_HELD			4
#define RP_C_STATUS			5
#define RP_C_GAP			6
#define RP_C_PLAY2			7
#define RP_C_INDEX			(RP_C_PLAY2 + 5)
#define RP_CASE_WORDS			(RP_C_INDEX + RP_INDEX_WORDS)

// The record (cd_probe.h's): its first CP_W_PROBE words are the start's, the cases after them.
#define RP_W_CASE			5
// Then FAR's polls (RP_TIMELINE_POLLS words: the status byte << RP_TIMELINE_SHIFT | the count, CP_TIMEOUT where Get
// Sector Number didn't come back) and which poll its second Play followed (CP_NOT_WAITED when none held a sector).
#define RP_TIMELINE_SHIFT		16
#define RP_W_TIMELINE			(RP_W_CASE + RP_CASES * RP_CASE_WORDS)
#define RP_W_REPLAY_AT			(RP_W_TIMELINE + RP_TIMELINE_POLLS)
#define RP_W_DONE			(RP_W_REPLAY_AT + 1)
#define RP_RECORD_WORDS			(RP_W_DONE + 1)

#endif /* !CD_REPLAY_TEST_H */
