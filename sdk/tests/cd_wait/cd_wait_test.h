/**
 *    Name:         cd_wait_test.h
 *    Description:  #834's probe: when the CD block answers WAIT to Get Then Delete Sector Data (0x63) and End Data
 *                  Transfer (0x06), its cases, the counts and the record. The one source for main.c and
 *                  sdk/tests/cd_wait.py, which reads it; what the CD block probes share is in ../cd_probe/cd_probe.h.
 *    Version:      0.2.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026 (0.2.0: B2, R1, R2 and BE, stream.c's pace and ranges; END's and PEND's ticks from
 *                  the last CSCT to PEND)
 *    Author:       Sebastian Toyos
 */

#ifndef CD_WAIT_TEST_H
#define CD_WAIT_TEST_H

// PAT.BIN's sectors (cd_probe.h's pattern). Every play starts at its first sector; the longest is CW_POLL_COUNT.
#define CW_SECTORS			160

// What the block answered WAIT to on the console (#834, #821's music 0.1.3 and 0.1.4 on a CD-R through SAROO's switch,
// CTRL 3000): 0x63 while the drive played, 103 WAITs, at most 4 in a row; cd_reads' Janus pass, which transferred
// after its play had ended, got none. Each case takes its sectors one at a time: DRDY cleared, 0x63 of one sector sent
// again while it is answered WAIT (at most CW_RETRY_MAX times in a row), DRDY, the words, 0x06 sent again the same way,
// DRDY cleared. The cases, each from a paused drive with every partition and filter reset and the drive connected to
// filter 0:
//	EMPTY	one 0x63 with nothing in the partition, no play: what the block answers to a sector that isn't there.
//	END	Play CW_END_COUNT, PEND and the drive's pause waited for, then the sectors: the control, the case the
//		console answered with no WAIT (cd_reads' Janus pass).
//	PEND	the same, the sectors taken as soon as PEND is up, the drive maybe still stopping.
//	POLL	Play CW_POLL_COUNT, each sector as stream.c takes it: Get Sector Number until it holds one, 0x63 at once.
//	P0-P7	for each phase i, a Play of CW_PHASE_COUNT and CW_PHASE_TAKES sectors, each 0x63 sent CW_C_DELAY FRT
//		ticks after a CSCT: i/CW_PHASES of the sector period the disc measured itself just before (CW_W_PERIOD,
//		the mean of CW_PERIOD_EDGES intervals between CSCTs of a play of CW_PERIOD_COUNT, nothing taken). Before
//		each CSCT is waited for, the sectors the partition holds are deleted (Delete Sector Data, 0x62), so the
//		0x63 finds the sector that CSCT announced alone: a take longer than the rest of the period would
//		otherwise leave one more sector behind each time until the buffer filled (the native's run, 16-12-2026).
//		A take that runs past the next CSCT spends two sectors, a third is room: CW_PHASE_COUNT is three per take.
//		One play of all the phases ran out of sectors that way on the native at P5.
//	B2	Play CW_POLL_COUNT, the partition let fill to CW_DEEP_HELD, then at most CW_PAIR sectors back to back each
//		field until all are taken: stream.c's two an update with its partition deep, the drive still playing for
//		the first ~64 fields.
//	R1, R2	stream.c's ranges (_drive_service): Play CW_RANGE_FIRST; when a range has all come and the partition holds
//		CW_DEEP_HELD or fewer, Set CD Device Connection and Play the sectors after it, as many as bring the
//		partition to CW_RANGE_FIRST, with those still held; one sector a field (R1) or at most CW_PAIR back to back
//		(R2), Get Sector Number each field, until CW_POLL_COUNT are taken.
//	BE	Play CW_POLL_COUNT, PEND waited for, then every sector back to back: a control, cd_reads' Janus pass, which
//		took its sectors so after the play had ended and got no WAIT on the console.
// END and PEND also keep, in CW_C_DELAY, the FRT ticks from the play's last CSCT to PEND: at cd_wait 0.1.0's EMPTY the
// console had no PEND up (HIRQ 0DC5) where the native had (0DD5), its PEND one sector after cp_start's last CSCT and
// 0.3 ms before cp_between's pause.
// What 0.1.0 found on the console (16-12-2026): no WAIT in any case, EMPTY 8180 like the native, the period 5595
// (5593-5599). Its takes were one a field, each after a frame's wait (cp_step), and the partition was empty or filling
// from empty; stream.c, which met 103 (music 0.1.4) and 117 (0.1.5) WAITs, takes two back to back and plays its next
// range with 32 sectors still held. Those are what 0.2.0 adds.
// //? What makes the block answer WAIT isn't known: the sector being written to the buffer at that moment (the phase
// //? after CSCT), a 0x63 right after the last one's 0x06 (B2, R2, BE), a Play with sectors still held (R1, R2), the
// //? play still running (BE against B2).
#define CW_END_COUNT			16
#define CW_POLL_COUNT			160
#define CW_PHASES			8
#define CW_PHASE_TAKES			40
#define CW_PHASE_COUNT			(3 * CW_PHASE_TAKES)
#define CW_PERIOD_COUNT			24
#define CW_PERIOD_EDGES			16
#define CW_RETRY_MAX			64	// four times the 16 stream.c allows: room past the console's 4
#define CW_CASE_END			0
#define CW_CASE_PEND			1
#define CW_CASE_POLL			2
#define CW_DEEP_HELD			32	// stream.h's CODEC_STREAM_SECTORS_LOW
#define CW_RANGE_FIRST			64	// stream.h's CODEC_STREAM_SECTORS_AHEAD
#define CW_PAIR				2	// stream.c's UPDATE_SECTORS
#define CW_SINGLE			1	// R1: one sector a field, as POLL
#define CW_CASE_PHASE			3
#define CW_CASE_B2			(CW_CASE_PHASE + CW_PHASES)
#define CW_CASE_R1			(CW_CASE_B2 + 1)
#define CW_CASE_R2			(CW_CASE_B2 + 2)
#define CW_CASE_BE			(CW_CASE_B2 + 3)
#define CW_CASES			(CW_CASE_BE + 1)

// A command's answer as kept (CW_ANSWER_WORDS): CR1-CR4, and HIRQ read right after them.
#define CW_ANSWER_WORDS			5
#define CW_A_CR				0
#define CW_A_HIRQ			4

// A case (CW_CASE_WORDS): the sectors taken, those not whole, those not the one after the last taken, the waits that
// ran out, the sectors given up after CW_RETRY_MAX WAITs or a refusal; for 0x63 the WAIT answers, the sectors that
// got one, the most in a row and the most FRT ticks from the first 0x63 to the one carried out; for 0x06 the WAIT
// answers and the most in a row; the WAITs to the 0x62 that empties the partition (P0-P7); the delay after CSCT
// (P0-P7) or the FRT ticks from the last CSCT to PEND (END, PEND; CP_NOT_WAITED elsewhere); the last sector taken; the
// first WAIT to 0x63 and to 0x06 (CW_ANSWER_WORDS each; CR1 CP_NOT_WAITED when none came).
#define CW_C_GOT			0
#define CW_C_BAD			1
#define CW_C_SEQ			2
#define CW_C_TIMEOUTS			3
#define CW_C_GAVE_UP			4
#define CW_C_W63			5
#define CW_C_N63			6
#define CW_C_M63			7
#define CW_C_T63			8
#define CW_C_W06			9
#define CW_C_M06			10
#define CW_C_W62			11
#define CW_C_DELAY			12
#define CW_C_LAST			13
#define CW_C_FIRST63			14
#define CW_C_FIRST06			(CW_C_FIRST63 + CW_ANSWER_WORDS)
#define CW_CASE_WORDS			(CW_C_FIRST06 + CW_ANSWER_WORDS)

// The record (cd_probe.h's): its first CP_W_PROBE words are the start's; then the sector period in FRT ticks (mean,
// least, most), EMPTY's answer, and the cases.
#define CW_W_PERIOD			5
#define CW_W_PERIOD_MIN			6
#define CW_W_PERIOD_MAX			7
#define CW_W_EMPTY			8
#define CW_W_CASE			(CW_W_EMPTY + CW_ANSWER_WORDS)
#define CW_W_DONE			(CW_W_CASE + CW_CASES * CW_CASE_WORDS)
#define CW_RECORD_WORDS			(CW_W_DONE + 1)

#endif /* !CD_WAIT_TEST_H */
