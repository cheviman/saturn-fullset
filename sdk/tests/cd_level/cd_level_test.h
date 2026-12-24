/**
 *    Name:         cd_level_test.h
 *    Description:  The test of the CD's sound level (#1005): the bands asked for, the disc's tracks, when each is measured
 *                  and where the program leaves what it read. The one source for main.c and sdk/tests/cd_level.py, which
 *                  reads it and writes the tracks from it.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CD_LEVEL_TEST_H
#define CD_LEVEL_TEST_H

// The bands: as many as scsp_cd_level_start() takes, with its lowest and its highest centres among them, each an octave wide
// (a width of 0.7071 of the centre, in 10000ths here).
#define CLT_BANDS			10
#define CLT_CENTRE_0			40
#define CLT_CENTRE_1			80
#define CLT_CENTRE_2			160
#define CLT_CENTRE_3			320
#define CLT_CENTRE_4			640
#define CLT_CENTRE_5			1000
#define CLT_CENTRE_6			2000
#define CLT_CENTRE_7			4000
#define CLT_CENTRE_8			5600
#define CLT_CENTRE_9			7300
#define CLT_WIDTH_10000			7071
// The slowest mean: a 40 Hz sine's level shakes the least, and what the DSP's products drop is the most.
#define CLT_TIME			93

// The tracks, 2 on, a sine each: its frequency in Hz, and the amplitude of its left and its right. The last is silence.
#define CLT_TRACKS			5
#define CLT_TRACK_FIRST			2
#define CLT_FREQ_0			1000
#define CLT_LEFT_0			12000
#define CLT_RIGHT_0			6000
#define CLT_FREQ_1			4000
#define CLT_LEFT_1			12000
#define CLT_RIGHT_1			0
#define CLT_FREQ_2			40
#define CLT_LEFT_2			8000
#define CLT_RIGHT_2			8000
#define CLT_FREQ_3			7300
#define CLT_LEFT_3			32767
#define CLT_RIGHT_3			32767
#define CLT_FREQ_4			0
#define CLT_LEFT_4			0
#define CLT_RIGHT_4			0
#define CLT_TRACK_SECONDS		4

// Fields from a track's play: the drive goes there and the mean of 93 ms settles; then a read each field.
#define CLT_SETTLE_FIELDS		100
#define CLT_READ_FIELDS			60

// The record, 32-bit words from here in VDP2 VRAM: the end of bank B0, away from dbgio's bank B1.
#define CLT_RECORD_OFFSET		0x5F800
#define CLT_W_DONE			0	// CLT_DONE, written last
#define CLT_W_START			1	// what scsp_cd_level_start() returned
#define CLT_W_START_TICKS		2	// its time, in FRT counts of 8 cycles
#define CLT_W_GET_TICKS			3	// scsp_cd_level_get()'s
#define CLT_W_BORROWED			4	// 1 when the sound RAM word it borrows is as it was
#define CLT_W_LEVELS			8	// each track's levels: left, right and the bands, three words each
#define CLT_LEVELS			(2 + CLT_BANDS)
#define CLT_LEVEL_WORDS			3	// the least, the most and the sum of its reads
#define CLT_RECORD_WORDS		(CLT_W_LEVELS + (CLT_TRACKS * CLT_LEVELS * CLT_LEVEL_WORDS))

#define CLT_DONE			0x43444C56UL	// "CDLV"

#endif // !CD_LEVEL_TEST_H
