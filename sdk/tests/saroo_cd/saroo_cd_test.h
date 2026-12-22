/**
 *    Name:         saroo_cd_test.h
 *    Description:  The SAROO's switch to the console's own drive and an audio CD's track 1 (#902): the paths, the
 *                  steps, the waits, the file the disc reads and the record it leaves. The one source for main.c and
 *                  sdk/tests/saroo_cd.py, which reads it.
 *    Version:      0.1.4
 *    Created:      20-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SAROO_CD_TEST_H
#define SAROO_CD_TEST_H

// The paths, by what saroo_detect() finds:
//	console	a SAROO in the slot (US Model 2, a music CD in the console's own drive): the run sheet's, photographed
//	native	no SAROO (the native emulator): Janus's refusal, and track 1 against the disc's own TOC
#define SC_PATH_NATIVE			0
#define SC_PATH_SAROO			1

// The steps on the console path (#902's run sheet; 0.1.2 adds the trace, B while the drive plays and the second round,
// #903):
//	F0	the file read from the SAROO's disc image before anything: the control for F1
//	P0	cd_block_cdda_play(1, 1, 0) on the SAROO's disc image, whose track 1 is this program: refused, the control for P
//	C	saroo_cd_block_console(): its return, the fields it took, the control register after, Get Status, and the
//		trace's marks (below)
//	T	the console's disc's TOC: track 1's longword, the first track's, the last track's, the lead-out's
//	P	both CD channels' level up, cd_block_cdda_play(1, 1, 0), then Get Status every field for SC_PLAY_FIELDS:
//		the field it first reads PLAY, the FAD then and at the end, the track and status at the end
//	B	saroo_cd_block_saroo() with the drive still playing (no stop): its return, the fields it took, the control
//		register after, and HIRQ after (CMOK: the SAROO's block answered, saroo.c's _cmok_raise())
//	L	SC_LISTEN_FIELDS of nothing: the music has stopped reaching the SCSP, and the ear tells whether the
//		console's drive still spins after CDOFF
//	F1	the same file read again, from the SD
//	C2	saroo_cd_block_console() again, from a block held while it played: as C, with its own trace
//	S	cd_block_cdda_stop(), Get Status SC_STOP_FIELDS later
//	B2	saroo_cd_block_saroo() after the stop: as B
//	F2	the same file read a third time, from the SD
// With no disc in the console's drive, or the lid open, C and C2 fail, T, P and S are not run, and B, F1, B2 and F2
// still are. With a game disc in it P is refused (its track 1 is data) and the rest runs.
//
// The watch (0.1.3): when C or C2 returns CD_BLOCK_ERROR_TIMEOUT, Get Status once a field for at most
// SC_WATCH_FIELDS more: the fields until the drive reads neither BUSY, SEEK nor RETRY (SC_TIMEOUT if it never does),
// and Get Status then. It measures how long the drive really takes where cd_block_on()'s bound cut it.
//
// The trace: while saroo_cd_block_console() (C, C2) or cd_block_on() (E) runs, the VBLANK-IN handler keeps HIRQ and
// CR1 once a field, read only (no command, no write; a command masks the interrupt while it runs, cd-block_execute.c).
// From it, each in fields since the call, SC_NONE if never seen:
//	sig	the first field CR1 reads the block's signature, SC_SIGNATURE_CR1 (CDON's end, #280)
//	pause	the first field after it CR1's status is PAUSE or STANDBY (the drive settled, before Auth Device)
//	efls	the last field HIRQ's EFLS rises (Auth Device's end: the call clears EFLS when it sends it)
// CR1 holds the drive's status in its high byte between commands (the periodic report) and in Get Status's answer.
//
// The steps on the native path:
//	N	saroo_detect(), saroo_cd_block_console() and saroo_cd_block_saroo(): no SAROO, both refused
//	F0	the file read after the refusals: refusing touched nothing
//	T	the disc's own TOC: track 1 data, track 2 audio
//	A	cd_block_cdda_play(0, 1, 0): out of range; cd_block_cdda_play(1, 1, 0): track 1 is data; the control,
//		cd_block_cdda_play(2, 2, 0): plays, the field Get Status first reads PLAY; then cd_block_cdda_stop()
//	O	cd_block_off(): CR1-CR4 and HIRQ read held (FFFF), the control for E
//	E	cd_block_on(): its return, the fields it took, Get Status after; a second cd_block_on() with the block up
//		(no CDON: one would wait for a signature that never comes, #280)
//	F1	the same file read again, after cd_block_on()
//	D	the disc in the drive after O and E (0.1.4, chevoz#299): its TOC, both CD channels' level up,
//		cd_block_cdda_play(1, 1, 0), Get Status every field for SC_D_PLAY_FIELDS (the field it first reads PLAY),
//		then cd_block_cdda_stop(). With the native's --drive-disc an audio CD is in the drive from cd_block_off() on,
//		as the console's drive holds one while a SAROO boots the program: its track 1 plays. Without it the drive
//		still holds this disc, whose track 1 is data: the control.
#define SC_PLAY_FIELDS			900	// 15 s of track 1 at 60 Hz: long enough to hear it and photograph it
#define SC_STOP_FIELDS			60
#define SC_LISTEN_FIELDS		300	// 5 s to hear whether the drive still spins after B's CDOFF
#define SC_WATCH_FIELDS			1800	// 30 s past cd_block_on()'s bound
#define SC_STATUS_BUSY			0x00UL
#define SC_STATUS_SEEK			0x04UL
#define SC_STATUS_RETRY			0x08UL
#define SC_TRACE_FIELDS			2048	// the trace's room: C took 660 fields with a music CD (0.1.1, #903)
#define SC_SIGNATURE_CR1		0x0043UL	// CR1 of the signature "\0CDBLOCK" (cd-block_power.c)
#define SC_HIRQ_EFLS			0x0200UL	// HIRQ's EFLS (cd-block-internal.h)
#define SC_STATUS_PAUSE			0x01UL
#define SC_STATUS_STANDBY		0x02UL
#define SC_PLAY_WAIT_FIELDS		600	// the native's control: a bound on the first PLAY after cd_block_cdda_play()
#define SC_D_PLAY_FIELDS		360	// D: 6 s, the drive's audio CD's 4 s track 1 (saroo_cd.py) and its start
// While P plays, the CD audio is in stereo at its loudest: each channel at SCSP_SOUND_CDDA_LEVEL_MAX on its own
// side (scsp.h, as sdk/README.md's "The CD's audio" sets it).

// The file the disc reads, on its own data track: SC_FILE_BYTES of SAROO_CD_FILE_NAME, written by saroo_cd.py. Its
// 32-bit big-endian words are their own index times SC_FILE_MUL plus SC_FILE_ADD (mod 2^32), so a word from
// anywhere else in the disc, or a shifted one, reads wrong. The name is outside the SC_ prefix: saroo_cd.py reads
// the SC_ defines as numbers (sh2_cache.read_header) and this one apart.
#define SAROO_CD_FILE_NAME		"PATTERN.BIN"
#define SC_FILE_BYTES			65536
#define SC_FILE_MUL			0x9E3779B1UL
#define SC_FILE_ADD			0x0902C0DEUL

// The CD block's registers as Janus's scu/map.h places them, offsets from 0x25890000, for the held snapshot (O).
#define SC_HIRQ				0x0008UL
#define SC_CR1				0x0018UL
#define SC_CR2				0x001CUL
#define SC_CR3				0x0020UL
#define SC_CR4				0x0024UL
#define SC_HELD_READ			0xFFFFUL	// every register of a held block (#280)

// A TOC longword's data bit, CONTROL's 0100B (cd-block.h's CD_BLOCK_TOC_DATA), and the entries a TOC has after
// tracks 1-99: the first track's, the last track's and the lead-out's (cd-block.h).
#define SC_TOC_DATA			0x40000000UL
#define SC_TOC_FIRST			99
#define SC_TOC_LAST			100
#define SC_TOC_LEADOUT			101

// Get Status as a record word: the status byte in bits 31-24 and the FAD in bits 23-0; SC_NONE when Get Status
// itself failed.
#define SC_STATUS_SHIFT			24
#define SC_FAD_MASK			0x00FFFFFFUL
#define SC_STATUS_PLAY			0x03UL
#define SC_STATUS_CODE_MASK		0x0FUL

// A record word with no value: a step not run, a wait that ran out.
#define SC_NONE				0xFFFFFFFFUL
#define SC_TIMEOUT			0xFFFFFFFEUL

// The record, in VDP2 VRAM bank B0's last 512 bytes, which the emulator's --dump writes as vdp2-vram.bin (as
// cd_onoff's). 32-bit words, big-endian. A return is the int as a 32-bit word (two's complement), fields are
// counted by a VBLANK-IN handler (vdp_sync_vblank_in_set), and a file read is three words:
//	the bytes fread() returned (or SC_NONE when fopen() failed), the words that differ from the pattern, the first
//	word read.
#define SC_RECORD_OFFSET		0x5FE00
#define SC_FILE_WORDS			3
#define SC_F_BYTES			0
#define SC_F_BAD			1
#define SC_F_FIRST			2

#define SC_W_PATH			0
#define SC_W_ID				1	// the ID register's raw read (saroo.h's SAROO_ID_ADDR)
#define SC_W_DETECT			2	// saroo_detect(): 1 or 0
#define SC_W_CTRL_START			3	// the control register's raw read at the start (console path)
#define SC_W_F0				4
#define SC_W_P0_RET			7
#define SC_W_C_RET			8
#define SC_W_C_FIELDS			9
#define SC_W_C_CTRL			10
#define SC_W_C_STATUS			11
#define SC_W_T_RET			12
#define SC_W_T_TRACK1			13
#define SC_W_T_TRACK2			14
#define SC_W_T_FIRST			15
#define SC_W_T_LAST			16
#define SC_W_T_LEADOUT			17
#define SC_W_P_RET			18
#define SC_W_P_PLAY_FIELDS		19	// fields from the play to the first PLAY, or SC_TIMEOUT
#define SC_W_P_STATUS_FIRST		20	// Get Status at that first PLAY
#define SC_W_P_STATUS_END		21	// Get Status at the end of SC_PLAY_FIELDS
#define SC_W_P_TRACK_END		22	// the track and index Get Status gave then, track << 8 | index
#define SC_W_S_RET			23
#define SC_W_S_STATUS			24
#define SC_W_B_RET			25
#define SC_W_B_FIELDS			26
#define SC_W_B_CTRL			27
#define SC_W_N_CONSOLE_RET		28
#define SC_W_N_SAROO_RET		29
#define SC_W_A_PLAY0_RET		30
#define SC_W_A_PLAY1_RET		31
#define SC_W_A_PLAY2_RET		32
#define SC_W_A_PLAY2_FIELDS		33
#define SC_W_A_STOP_RET			34
#define SC_W_O_SNAP			35	// CR1, CR2, CR3, CR4, HIRQ after cd_block_off()
#define SC_SNAP_WORDS			5
#define SC_W_E_RET			40
#define SC_W_E_FIELDS			41
#define SC_W_E_STATUS			42
#define SC_W_E2_RET			43
#define SC_W_E2_FIELDS			44
#define SC_W_F1				45
#define SC_W_B_HIRQ			48	// HIRQ's raw read after saroo_cd_block_saroo() (#903)
// The trace's marks, three words each (sig, pause, efls; 0.1.2).
#define SC_MARK_WORDS			3
#define SC_M_SIG			0
#define SC_M_PAUSE			1
#define SC_M_EFLS			2
#define SC_W_C_MARKS			49
#define SC_W_C2_RET			52
#define SC_W_C2_FIELDS			53
#define SC_W_C2_CTRL			54
#define SC_W_C2_STATUS			55
#define SC_W_C2_MARKS			56
#define SC_W_B2_RET			59
#define SC_W_B2_FIELDS			60
#define SC_W_B2_CTRL			61
#define SC_W_B2_HIRQ			62
#define SC_W_F2				63
#define SC_W_E_MARKS			66
#define SC_W_C_WATCH_FIELDS		69	// the watch after C (0.1.3), SC_NONE when C didn't time out
#define SC_W_C_WATCH_STATUS		70
#define SC_W_C2_WATCH_FIELDS		71
#define SC_W_C2_WATCH_STATUS		72
// D (0.1.4): the drive's TOC as T's six words (the return, track 1, track 2, the first, the last, the lead-out), the
// play's return, the fields to the first PLAY (SC_TIMEOUT if it never came), the stop's return.
#define SC_TOC_WORDS			6
#define SC_W_D_T			73
#define SC_W_D_PLAY_RET			79
#define SC_W_D_PLAY_FIELDS		80
#define SC_W_D_STOP_RET			81
#define SC_W_DONE			82
#define SC_RECORD_WORDS			(SC_W_DONE + 1)
#define SC_DONE				0x53524344UL	/* "SRCD" */

#endif /* !SAROO_CD_TEST_H */
