/**
 *    Name:         cd_ahead_test.h
 *    Description:  A file read in pieces in one trip of the drive (#1023): the files, the pieces and the cases' marks,
 *                  shared by main.c and sdk/tests/cd_ahead.py.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    cd_ahead.py reads every CA_ number of this file (sh2_cache.read_header), so they are plain numbers or expressions
 *    of them.
 */

#ifndef CD_AHEAD_TEST_H
#define CD_AHEAD_TEST_H

// The files, FILE.BIN and OTHER.BIN in the disc's root, written by cd_ahead.py. Word i of a file's sector k is its tag |
// k << CA_TAG_SECTOR_SHIFT | i, 32 bits big-endian: every word names its file and its place in it.
#define CA_SECTOR_BYTES			2048
#define CA_TAG_SECTOR_SHIFT		12
// FILE.BIN: more sectors than the CD block holds (200), the last one not whole. SaturnRingLib's COPTER.WAV, whose pieces
// #1023 was found with, has 304.
#define CA_FILE_TAG			0x5A000000
#define CA_FILE_SIZE			(304 * 2048 + 100)
#define CA_FILE_SECTORS			305
#define CA_OTHER_TAG			0x3C000000
#define CA_OTHER_SIZE			(40 * 2048)

// A piece's sectors, as many as SaturnRingLib's Cd::File asks for at once.
#define CA_PIECE			5
#define CA_PIECES			61
// What the program does with each piece, in microseconds: more than a sector's time at 2x (6.7 ms), so a Play that ended
// with the piece has left the drive paused when the next one goes. A piece takes 33 ms of the drive.
#define CA_WORK_US			10000
// How long the case "slow" waits after its first piece, in fields: the drive reads 150 sectors a second, so it fills the
// CD block's 200 in 80 fields.
#define CA_SLOW_FIELDS			150
// The case "own": the sectors of OTHER.BIN the program keeps in a partition of its own.
#define CA_OWN_PARTITION		5
#define CA_OWN_SECTORS			4

// The cases, in main.c's order. Before each one it sends Get Filter Mode (CA_GET_MODE) for the filter of the case's
// number, which nothing else asks for: cd_ahead.py counts the Plays (CA_PLAY, CR1's high byte) from a mark to the next in
// the native's --events. Each prints "case <number> <ok> <us>", the time from its first command to its last piece's work.
#define CA_WHOLE			1
#define CA_PLAIN			2
#define CA_PIECED			3
#define CA_FREAD			4
#define CA_HANDLER			5
#define CA_SLOW				6
#define CA_STOPPED			7
#define CA_BACK				8
#define CA_READ				9
#define CA_PLAYED			10
#define CA_OWN				11
#define CA_FOPEN			12
#define CA_BACKGROUND			13
#define CA_INIT				14
#define CA_CROSSED			15
#define CA_CASES			15
#define CA_GET_MODE			0x4500
#define CA_PLAY				0x10

#endif /* CD_AHEAD_TEST_H */
