/**
 *    Name:         compress_test.h
 *    Description:  What the compression disc (#34) and sdk/tests/compress.py share: the candidates, the
 *                  destinations, the reps, the memcpy control's figures and the record's layout in VDP2 VRAM.
 *    Version:      0.1.4
 *    Created:      29-11-2026
 *    Modified:     18-12-2026 (0.1.4: the wrap tolerance placed between both machines' pairs, from the console's
 *                  --old-mask run, #850),
 *                  18-12-2026 (0.1.3: the memcpy control's reference is the console's run of this disc, #850),
 *                  17-12-2026 (0.1.2: the memcpy control's windows run at SR mask 15 and a wrap control proves the FRT's
 *                  overflow handler is out of them, #850),
 *                  08-12-2026 (0.1.1: the memcpy control's reference is the console's run of 08-12-2026)
 *    Author:       Sebastian Toyos
 *
 *    compress.py reads every COMPRESS_ define here with its own reader, so each is one integer, an expression of
 *    integers and earlier COMPRESS_ names, on one line.
 */

#ifndef COMPRESS_TEST_H
#define COMPRESS_TEST_H

// The candidates, in the record's order. The copy is the baseline: the file as it is, moved with memcpy. The
// disc holds each corpus file once per candidate, by the extension compress.py gives it (COPY's is the file as
// it is). Each decoder is the SDK's: libbcl's (bcl.h).
#define COMPRESS_CAND_COPY		0
#define COMPRESS_CAND_RLE		1
#define COMPRESS_CAND_LZ77		2
#define COMPRESS_CAND_HUFFMAN		3
#define COMPRESS_CAND_PRS		4
#define COMPRESS_CAND_LZ4		5
#define COMPRESS_CAND_LZSA2		6
#define COMPRESS_CANDS			7

// Where each file is unpacked to: high work RAM through the cache (the program's own memory), VDP1 VRAM and VDP2
// VRAM through the cache-through partition, as Janus's VDP1_VRAM() and VDP2_VRAM_ADDR() give them. An LZ decoder
// reads back what it wrote, so the destination's read cost counts as much as its write cost: VRAM reads are 40
// to 46 cycles against high work RAM's 8 (docs/decisions.md, #117's figures).
#define COMPRESS_DEST_HWRAM		0
#define COMPRESS_DEST_VDP1		1
#define COMPRESS_DEST_VDP2		2
#define COMPRESS_DESTS			3

// One rep times every candidate once, in an order rotated by the rep (candidate (i + rep) % COMPRESS_CANDS takes
// position i), so with as many reps as candidates each candidate takes every position once: counterbalanced,
// and compress.py reads the sign rep by rep (CLAUDE.md's measurement method).
#define COMPRESS_REPS			COMPRESS_CANDS

// The destinations' areas: VDP1 VRAM from 128 KB on (the command table Janus leaves at 0 is not touched), VDP2
// VRAM from bank A0's start (the text is in bank B1 and the record at the end of bank B0). A corpus file must
// fit in each: COMPRESS_FILE_MAX.
#define COMPRESS_VDP1_OFFSET		0x20000
#define COMPRESS_VDP2_BANK		0
#define COMPRESS_FILE_MAX		0x30000

// Past each output, COMPRESS_GUARD bytes of COMPRESS_GUARD_BYTE: a decoder that writes past the file changes
// them, and the check says so.
#define COMPRESS_GUARD			64
#define COMPRESS_GUARD_BYTE		0xA5

// ---------- The progress on the screen, for a console with no link ----------

// The back screen with a colour a line (BKCLMD 1: the back screen table, one word a line, ST-058-R2 p.267's bit
// map and vdp2_scrn_back_buffer_set), in VDP2 B0 past the record: nothing else is there (the VDP2 destination
// ends at COMPRESS_FILE_MAX + COMPRESS_GUARD, the record at COMPRESS_RECORD_OFFSET + COMPRESS_RECORD_WORDS * 4,
// dbgio's font and map are in B1). The CPU writes it between the phases, out of every timed window.
// On top the phase's colour; below, a bar a corpus file: white when done, the phase's colour for the one in hand,
// grey for those to come.
#define COMPRESS_BACK_OFFSET		0x58000
#define COMPRESS_BACK_LINES		224	// VDP2_TVMD_VERT_224, user_init's
#define COMPRESS_BACK_PHASE_LINES	64
#define COMPRESS_BACK_SLOT0		72
#define COMPRESS_BACK_SLOT_LINES	12	// a file's bar and the black between two
#define COMPRESS_BACK_SLOT_BAR		10
// The fields the display stays on at the start, before anything is timed, with the boot bars: the control that
// the bars show at all, display on, before the display goes off (3 s at 60 Hz).
#define COMPRESS_BOOT_FIELDS		180

// ---------- The memcpy control (#34's Done when) ----------

// The control's copy, control_copy (control_copy.sx), is the loop of newlib's memcpy (libc_machine_sh_memcpy.S, what
// the discs linked until #926) for source and destination on longwords, from the end down, four instructions
// (L_al4both_loop):
//	mov.l @(r0,r5),r1 / cmp/hs r7,r0 / bt.s loop / mov.l r1,@-r0
// It is the test's own since Janus has its memcpy (#926): the console measured that loop, not the library's.
void control_copy(void *to, const void *from, uint32_t size);

// The first reference was the console's run of this disc (0.2.0, `N-34 compress a75929a6`, SAROO 0.9, 29-11-2026, the
// controls page): 6.16, 12.16 and 6.22 cycles an iteration to high work RAM, VDP1 VRAM and VDP2 VRAM (display
// off), in hundredths below. 0.1.0 predicted them from the manual and #117 instead: the SH7604's 1 + 1 + 2
// (BT/S taken) + 1 = 5 states, a cached read 1.48 cycles, a spaced write 2.00, 2.06 and 2.09, back to back 3.60,
// 11.70 and 5.57, the larger of 1.48 + 1 + 2 + the spaced write and the back-to-back write: 6.48, 11.70 and 6.57.
// The console is 4.9%, 3.9% and 5.3% off that (under it to high work RAM and VDP2 VRAM, over it to VDP1 VRAM) and
// the native within 0.7% of the console: the sum of figures measured apart was what was wrong, and the console's
// figures became the reference. Why each differs isn't known (//?); #325 asks about stores closer than these.
// The figures move with the program around the copy, so the reference is the console's run of the program as it
// is: since 18-12-2026 the disc built from 89a037f4 (`K-850 compress 89a037f`, SAROO), 6.12, 12.15 and 6.19.
// Before it, compress 0.2.1 built from 904837ad (`I-392 compress 904837a`, 08-12-2026) gave 6.15, 12.15 and 6.15.
// The same disc built before #389 gave 6.16, 12.16/12.17 and 6.22 (29-11 and 30-11-2026). #389's RAMCTL change
// isn't the cause: sdk/tests/rdbs_cpu on the console (`E-34 rdbs 50e59d8`, 08-12-2026) gives one figure under
// all four combinations of its two fields (A0 6.18-6.19, high work RAM 6.12), and its own program puts VDP2 VRAM
// 0.06 over high work RAM where compress's puts it level. The memcpy is at the same 16-byte alignment in all
// three programs (060043A0H, 060045C0H, 060045C0H); what else in the program moves it isn't known (//?), and a
// change to this program that moves the control past 1% on the native wants a console run before its reference
// is touched.
// With the overflow handler out of the windows (#850) the native gave 6.09, 12.20 and 6.22 for this program, the VDP2
// line 1.10% over 0.2.1's 6.15. The console's run of this disc settled it: the program around the copy had moved
// (VDP2 6.15 to 6.19 on the console too), and the native is within 0.5% of the console on all three.
// The source is COMPRESS_CTL_SIZE bytes, copied once before so all of it is in the cache (2 KB of the 4 KB
// cache: 128 lines, two of the four ways of each set), and the time is that of COMPRESS_CTL_COPIES copies of the
// whole less as many of its first half: the call's and the loop's ends cancel, and what is left is
// COMPRESS_CTL_COPIES * COMPRESS_CTL_SIZE / 8 iterations (a longword each, half the size).
#define COMPRESS_CTL_SIZE		2048
#define COMPRESS_CTL_COPIES		32
#define COMPRESS_CTL_ITERATIONS		(COMPRESS_CTL_COPIES * COMPRESS_CTL_SIZE / 8)
#define COMPRESS_CTL_CYCLES_X100_HWRAM	612
#define COMPRESS_CTL_CYCLES_X100_VDP1	1215
#define COMPRESS_CTL_CYCLES_X100_VDP2	619
// Within 1% (#34), in hundredths of a percent.
#define COMPRESS_CTL_TOLERANCE_X100	100

// A tick is 8 cycles: the FRT at CKS 0 (TCR's CKS1-0, SH7604 manual 11.2.6, p.302), the divisor cpu_frt_init
// is given.
#define COMPRESS_TICK_CYCLES		8

// ---------- The wrap control (#850) ----------

// FRC is 16 bits and its wrap, H'FFFF to H'0000, sets FTCSR's OVF and raises the FRT's overflow interrupt (SH7604
// manual 11.2.1 p.298 and 11.2.5 p.301); cpu_perf counts the wraps in that interrupt's handler, which is the FRT's
// own level 15. The SR's mask at 14 lets it in, and its ticks (the exception, the BIOS's dispatch, the handler, RTE)
// went into whichever window the wrap fell in: the VDP2 windows sat on the wrap, and the figure moved with where it
// fell, 0.82% to 1.39% over the console's on the same code with the windows a few ticks apart (#850, round sdk01-r9's
// join).
// The memcpy control's windows now run at mask 15: the handler can't run inside, and cpu_perf_count_get counts a wrap
// that is pending through OVF (cpu_perf.c's _count_read), at most one, which holds while a window is under
// COMPRESS_FRC_TICKS. The disc proves it with the same window twice, one with FRC set to 0 (the wrap is past the
// window) and one with FRC set so that the wrap falls in the window's middle: the two are within
// COMPRESS_WRAP_TOLERANCE_TICKS of each other. With the windows at mask 14 (COMPRESS_CTL_MASK 14, compress.py
// --old-mask) the second is a handler's ticks longer and the control must fail: a control that passes both ways
// proves nothing.
// Measured on the native (emu-join's chevoz_headless): on 17-12-2026, 12,658 ticks a window, the wrapped one 2 longer
// at mask 15 (the extra FRC read cpu_perf's _count_read makes once it sees OVF: the stop lands that much later) and 24
// at mask 14 (the 2 and the handler's 22); on 18-12-2026, with main.c 0.2.4, 12,657 and 12,660 at mask 15 (3) and
// 12,660 and 12,676 at mask 14 (16).
// Measured on the console (18-12-2026, a Model 2 through the SAROO): the disc built from 89a037f4 gives 12,710 and
// 12,718 ticks, 8 longer at mask 15; the --old-mask disc (cue sha256 0e711669...) gives 12,713 and 12,739, 26 longer
// at mask 14. So a pass is at most 8 (the console) and a fail at least 16 (the native's last run): the tolerance sits
// at 12, 4 ticks from each, 0.19% of a 6,370-tick difference of windows.
// //? The console's 8 at mask 15 against the native's 2 or 3, and the native's mask-14 figure moving from 24 to 16
// between two builds: neither is explained; the native's to answer, not this tolerance's.
#define COMPRESS_FRC_TICKS		65536
#ifndef COMPRESS_CTL_MASK
#define COMPRESS_CTL_MASK		15
#endif
#define COMPRESS_WRAP_TOLERANCE_TICKS	12

// ---------- The flipped byte (#34's Done when) ----------

// One byte of each candidate's stream of the first corpus file, the middle one, inverted (XOR 0xFF), then
// unpacked to high work RAM: the output's CRC must differ from the file's, or the decoder must refuse the stream.
// Only the decoders that take the output's size are run (LZ4, LZSA2): libbcl's RLE, LZ77, Huffman and PRS take
// none, so a damaged stream may write past the buffer, over the program, and this one is not tried for them.
#define COMPRESS_FLIP_XOR		0xFF
#define COMPRESS_FLIP_NOT_RUN		0
#define COMPRESS_FLIP_CRC		1	// the CRC differs: seen
#define COMPRESS_FLIP_REFUSED		2	// the decoder returned -1: seen
#define COMPRESS_FLIP_MISSED		3	// the output's CRC is the file's: not seen

// ---------- The record: 32-bit words in VDP2 VRAM, at the end of bank B0 ----------

#define COMPRESS_RECORD_OFFSET		0x50000
#define COMPRESS_MAGIC			0x434D5052	// "CMPR"
#define COMPRESS_DONE			0x444F4E45	// "DONE", written last

#define COMPRESS_W_MAGIC		0
#define COMPRESS_W_FILES		1	// how many corpus files the disc measured
#define COMPRESS_W_FAILURES		2	// checks that failed: reads, outputs, guards, the flipped byte (not the memcpy control)
#define COMPRESS_W_CLOCK		3	// cpu_perf_clock_get(): the clock the ticks are counted at
// Per destination: the ticks of COMPRESS_CTL_COPIES whole copies, then of as many half copies.
#define COMPRESS_W_CTL			4
// The wrap control: the ticks of one whole-copies window to high work RAM with the wrap past it, then with the wrap in
// its middle.
#define COMPRESS_W_WRAP			(COMPRESS_W_CTL + 2 * COMPRESS_DESTS)
#define COMPRESS_W_FLIP			(COMPRESS_W_WRAP + 2)	// per candidate, a COMPRESS_FLIP_ code
#define COMPRESS_W_FILE0		(COMPRESS_W_FLIP + COMPRESS_CANDS)

// Per candidate of a file: its stream's size on the disc, the failed checks' bits, the ticks of each rep's read
// from the disc, and the ticks of each rep's unpacking to each destination.
#define COMPRESS_C_SIZE			0
#define COMPRESS_C_STATUS		1
#define COMPRESS_C_READ			2
#define COMPRESS_C_UNPACK		(COMPRESS_C_READ + COMPRESS_REPS)
#define COMPRESS_CAND_WORDS		(COMPRESS_C_UNPACK + COMPRESS_DESTS * COMPRESS_REPS)
// Per file: its size as it is, then its candidates.
#define COMPRESS_F_SIZE			0
#define COMPRESS_F_CAND0		1
#define COMPRESS_FILE_WORDS		(COMPRESS_F_CAND0 + COMPRESS_CANDS * COMPRESS_CAND_WORDS)
#define COMPRESS_FILES_MAX		16
#define COMPRESS_W_DONE			(COMPRESS_W_FILE0 + COMPRESS_FILES_MAX * COMPRESS_FILE_WORDS)
#define COMPRESS_RECORD_WORDS		(COMPRESS_W_DONE + 1)

// The status bits of a candidate.
#define COMPRESS_S_READ_CRC		0x01	// a read from the disc gave other bytes than the build's (corpus.h's CRC)
#define COMPRESS_S_REFUSED		0x02	// the decoder returned -1 on the file as it is
#define COMPRESS_S_OUT_CRC		0x04	// an output's CRC differs from the file's
#define COMPRESS_S_OUT_BYTES		0x08	// the first rep's output differs from the file, byte for byte
#define COMPRESS_S_GUARD		0x10	// a decoder wrote past the file
#define COMPRESS_S_MISSING		0x20	// cdfs_path_find did not find the file

#endif /* COMPRESS_TEST_H */
