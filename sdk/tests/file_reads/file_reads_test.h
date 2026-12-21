/**
 *    Name:         file_reads_test.h
 *    Description:  fread of a pattern file through Janus's read() (#911): the pattern, the reads and their places,
 *                  the marks the script finds in the native's --events, shared by main.c and file_reads.py.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    file_reads.py reads every FR_ number of this file (sh2_cache.read_header), so they are plain numbers or
 *    expressions of them.
 */

#ifndef FILE_READS_TEST_H
#define FILE_READS_TEST_H

// The pattern file, PATTERN.BIN in the disc's root, written by file_reads.py (FILE_READS_DATA): cd_reads' pattern
// (cd_reads_test.h, #821) over a file of PROGRAM.PAK's size, 1,384 whole sectors and 208 bytes, the OutRunners pack
// #911 was found with. Word i of sector k is FR_TAG | k << FR_TAG_SECTOR_SHIFT | i, 32 bits big-endian, so every
// byte of a sector is told from the others, and a sector by its number.
#define FR_FILE_SIZE			2834640
#define FR_SECTOR_BYTES			2048
#define FR_SECTOR_WORDS			512
#define FR_TAG				0x5A000000
#define FR_TAG_SECTOR_SHIFT		12

// The control disc's file: the same, with the byte at FR_ALTERED_OFFSET XORed with FR_ALTERED_XOR, inside the
// record's read (FR_RECORD) and the whole file's, and any place's that covers it (file_reads.py works them out).
#define FR_ALTERED_OFFSET		(30 * 2048 + 2000)
#define FR_ALTERED_XOR			0xFF

// The reads, in the order main.c makes them, each one a check, one line on stdout (the master's SCI) and on the
// screen: "ok N name" or "FAIL N name: why". Every read's bytes are checked against the pattern, and ftell after it.
// Each read's place in the file and its length; a destination 1 is the read into an odd address (dst + 1).
// FR_ONE: one byte.
#define FR_ONE_AT			12345
#define FR_ONE_LENGTH			1
// FR_PART: part of a sector, inside it.
#define FR_PART_AT			(2 * 2048 + 100)
#define FR_PART_LENGTH			1000
// FR_ACROSS: across a sector's end, 7 bytes on each side.
#define FR_ACROSS_AT			(5 * 2048 - 7)
#define FR_ACROSS_LENGTH		14
// FR_WHOLE: 16 whole sectors.
#define FR_WHOLE_AT			(10 * 2048)
#define FR_WHOLE_LENGTH			(16 * 2048)
// FR_RECORD: what a game reads in play, starting and ending inside sectors with whole ones between.
#define FR_RECORD_AT			(30 * 2048 + 333)
#define FR_RECORD_LENGTH		(5 * 2048 + 1000)
// FR_ODD: the same shape into an odd address.
#define FR_ODD_AT			(50 * 2048 + 1)
#define FR_ODD_LENGTH			(4 * 2048 + 77)
// FR_ODD_WHOLE: whole sectors into an odd address.
#define FR_ODD_WHOLE_AT			(60 * 2048)
#define FR_ODD_WHOLE_LENGTH		(3 * 2048)
// FR_TURNS: FR_TURNS_COUNT reads of FR_TURNS_LENGTH in a row, each where the last ended.
#define FR_TURNS_AT			(70 * 2048 + 5)
#define FR_TURNS_LENGTH			1000
#define FR_TURNS_COUNT			40
// FR_END: FR_END_ASKED asked FR_END_BEFORE bytes before the file's end: FR_END_BEFORE come, then a read gets none.
#define FR_END_BEFORE			100
#define FR_END_ASKED			1000
// FR_HOOK: a record into an odd address with a read hook set, which counts its calls and reads as the CD block does
// with no hook (cd-block.h, #17).
#define FR_HOOK_AT			(80 * 2048 + 700)
#define FR_HOOK_LENGTH			(3 * 2048 + 500)
// FR_BUFFERED: two reads in one sector, the second FR_BUFFERED_STEP bytes after the first's start: the second is
// the file's buffer's, with no command.
#define FR_BUFFERED_AT			(90 * 2048 + 10)
#define FR_BUFFERED_LENGTH		100
#define FR_BUFFERED_STEP		1000
// FR_ALL: the whole file in one fread, into the 4 MB RAM cartridge, as the port's picture disc reads its pack.
// FR_PLACES: FR_PLACES_COUNT reads of FR_PLACES_LENGTH at places the generator picks (FR_LCG_*), timed each.
#define FR_PLACES_COUNT			8
#define FR_PLACES_LENGTH		5000

// The checks' numbers, as their lines give them, and their marks: before each check main.c sends Get Filter Mode
// (FR_GET_MODE) for the filter of the check's number, which nothing else asks for: the script counts the Plays
// (FR_PLAY, CR1's high byte) from one mark to the next in the --events.
#define FR_CHECK_ONE			1
#define FR_CHECK_PART			2
#define FR_CHECK_ACROSS			3
#define FR_CHECK_WHOLE			4
#define FR_CHECK_RECORD			5
#define FR_CHECK_ODD			6
#define FR_CHECK_ODD_WHOLE		7
#define FR_CHECK_TURNS			8
#define FR_CHECK_END			9
#define FR_CHECK_HOOK			10
#define FR_CHECK_BUFFERED		11
#define FR_CHECK_ALL			12
#define FR_CHECK_PLACES			13
#define FR_CHECKS			13
// The mark after the last check: the end of FR_CHECK_PLACES's commands.
#define FR_MARK_END			14
#define FR_GET_MODE			0x4500
#define FR_PLAY				0x10

// The places' generator: x = x * FR_LCG_A + FR_LCG_C (32 bits) from FR_LCG_SEED, the place x % (FR_FILE_SIZE -
// FR_PLACES_LENGTH), any place, the same on every run.
#define FR_LCG_SEED			0x911
#define FR_LCG_A			1664525
#define FR_LCG_C			1013904223

#endif /* FILE_READS_TEST_H */
