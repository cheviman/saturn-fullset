/**
 *    Name:         scsp_dsp_test.h
 *    Description:  The test of the SCSP's DSP stopped by scsp_init() (#973): the pattern sound RAM is filled with, the
 *                  BIOS's ring buffer, how long the program waits and where it leaves what it found. The one source for
 *                  main.c and sdk/tests/scsp_dsp.py, which reads it.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SCSP_DSP_TEST_H
#define SCSP_DSP_TEST_H

// Sound RAM, whole: 512 KB (ST-077-R2 p. 89, Figure 4.58, MEM4MB at 1).
#define SDT_RAM_BYTES			0x80000UL
#define SDT_RAM_WORDS			(SDT_RAM_BYTES / 2)

// What the BIOS's DSP program writes: its ring buffer, 64 KB from RBP 0x30000 (scsp_dsp.c's measure with BIOS 1.00a (U),
// #973's with 1.01a (U)). //? The European and Japanese BIOSes' are not measured.
#define SDT_RING_FIRST			0x30000UL
#define SDT_RING_END			0x40000UL

// The pattern: word w is the high half of w * SDT_PATTERN_STEP (odd, 2^32 over the golden ratio: neighbouring words
// differ) with bit 0 of both bytes set, so no byte of it is 0 and a 0 the DSP writes is seen wherever it falls.
#define SDT_PATTERN_STEP		0x9E3779B1UL
#define SDT_PATTERN_SHIFT		16
#define SDT_PATTERN_ODD			0x0101

// The fields the filled memory is left alone, 5 s at 60 Hz: the ring moves one word a sample, so its 32K words are
// written over in 32,768 samples at 44.1 kHz, 45 fields, and 300 give it six turns.
#define SDT_FIELDS			300

// The DSP's program: 128 steps of 4 words at $800 (ST-077-R2 p. 32), read and written (p. 107).
#define SDT_MPRO			0x800
#define SDT_MPRO_STEPS			128
#define SDT_MPRO_STEP_WORDS		4

// The record, 32-bit words from here in VDP2 VRAM: the end of bank B0, away from dbgio's bank B1.
#define SDT_RECORD_OFFSET		0x5FE00
#define SDT_W_STEPS_BEFORE		0	// the DSP's steps that aren't zero, before scsp_init()
#define SDT_W_STEPS_AFTER		1	// and after it
#define SDT_W_CHANGED			2	// the bytes of sound RAM that aren't the pattern's
#define SDT_W_IN_RING			3	// those of them in SDT_RING_FIRST to SDT_RING_END
#define SDT_W_FIRST			4	// the first one's address, SDT_NONE with none
#define SDT_W_LAST			5	// the last one's, SDT_NONE with none
#define SDT_W_DONE			6	// SDT_DONE, written last
#define SDT_RECORD_WORDS		7

#define SDT_NONE			0xFFFFFFFFUL
#define SDT_DONE			0x53445350UL	// "SDSP"

#endif // !SCSP_DSP_TEST_H
