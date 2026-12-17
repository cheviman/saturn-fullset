/**
 *    Name:         save_test.h
 *    Description:  The save test's files and its record (#35): the one source for main.c, for sdk/tests/save.py,
 *                  which runs the disc, and for sdk/tests/save_image.py, which reads the backup images on its
 *                  own and compares them with what is defined here.
 *    Version:      0.1.2
 *    Created:      29-11-2026
 *    Modified:     16-12-2026 (0.1.1: the internal backup memory read for B's name, #789; 0.1.2: frames counted
 *                  from power on with the console drive's boot, #832), 29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The Python side reads the #defines below by name: each one is a plain number or a string, one per line.
 */

#ifndef SAVE_TEST_H
#define SAVE_TEST_H

// ---- The files -------------------------------------------------------------------------------------------------

// The three files run 1 writes. A's name is the longest that fits (SAVE_NAME_MAX, 11 characters), so writing it
// is the "longest name passes" control; SAVE_TEST_LONG_NAME is one character more.
#define SAVE_TEST_A_NAME	"SAVE_A_1234"
#define SAVE_TEST_A_COMMENT	"FIRST FILE"
#define SAVE_TEST_A_BYTES	1000
#define SAVE_TEST_A_SEED	0x11

#define SAVE_TEST_B_NAME	"SAVE_B"
#define SAVE_TEST_B_COMMENT	"SECOND"
#define SAVE_TEST_B_BYTES	3000
#define SAVE_TEST_B_SEED	0x5C

// The file that fills the free space exactly: its size is the largest the library's status call says one file
// fits in (save_fits gives 1), found by bisection after A and B are written.
#define SAVE_TEST_FILL_NAME	"SAVE_FILL"
#define SAVE_TEST_FILL_COMMENT	"FILL"
#define SAVE_TEST_FILL_SEED	0xA7

// Pad files, for a device whose free space is larger than the program's buffer holds (the 32 Mbit cartridge
// gives 4,162,572 bytes free after A and B, measured 29-11-2026; the console has 2 MB of work RAM): before the
// fill file is sized, files of SAVE_TEST_PAD_BYTES, named SAVE_TEST_PAD_NAME then two digits from 00 and with
// seed SAVE_TEST_PAD_SEED plus that number, are written until the fill file fits the buffer. They
// are under 480 KB each, the most the SAROO's library can list for one cartridge file (docs/decisions.md), though
// the program doesn't fill a memory whose library answers as the SAROO's does (SAVE_TEST_TAG_SIZED).
#define SAVE_TEST_PAD_NAME	"SAVE_PAD"
#define SAVE_TEST_PAD_COMMENT	"PAD"
#define SAVE_TEST_PAD_SEED	0x61
#define SAVE_TEST_PAD_BYTES	0x60000
#define SAVE_TEST_PAD_MAX	20

// The "one block less passes" control: written, checked and deleted before the fill file.
#define SAVE_TEST_LESS_NAME	"SAVE_LESS"
#define SAVE_TEST_LESS_SEED	0x3E

// One character longer than the longest name: refused before the BIOS sees it.
#define SAVE_TEST_LONG_NAME	"SAVE_A_12345"

// The comments' language: English (bup_language_t's 1).
#define SAVE_TEST_LANGUAGE	1

// Without X held the program writes only A and B, deletes A and leaves B: a console's memories hold the player's
// saves. X held is the whole test: the character sweep, the pad files and the fill file, which takes every free
// block. C held first deletes the test's own files, by name and comment both; without X, or when the library
// ignores the size asked for, only those of up to this many bytes, since deleting a file that is too large for the
// SAROO's list can free blocks that are another file's (docs/decisions.md).
#define SAVE_TEST_CLEAN_MAX	0x10000

// Whose backup library answered (#789): after the run on the internal memory the program looks for B's name in
// the console's own internal backup memory, read directly, not through any library. That memory is 256 Kbit of
// battery backup RAM (SMPC User's Manual ST-169-R1, p. 29) in the 64 Kbyte region at 0x00180000 (SCU User's
// Manual, third version, Figure 1.3, p. 4): one byte of the memory at each odd address, read here through the
// SH-2's cache-through area (0x20000000 up), so the read is the memory and not a cached copy. The BIOS's library
// writes there; the SAROO's writes to its SD card and leaves it alone (docs/decisions.md, 29-11-2026).
//? The odd addresses are what the native emulator lays out (system_bus.cpp's formatBackup); the run on the
//? native, where the BIOS's library writes B there, is the control that the read finds it.
#define SAVE_TEST_BACKUP_RAM		0x20180000UL
#define SAVE_TEST_BACKUP_RAM_BYTES	0x10000

// Y held writes this many lines on the screen before the run, more than it shows: the control that the result is
// still seen (on 29-11-2026 a console run's last lines fell past the 28th row and it looked hung).
#define SAVE_TEST_SCREEN_LINES	40

// The pad is read for this many frames once main() runs, and a button held in any of them counts: a button held
// from power-on changes the BIOS's own boot (measured 29-11-2026 with the ODE: A held from frame 0 with the memories
// unformatted left the BIOS in a loop at 0x06032CCA with the display off, and the disc never ran), so save.py
// presses it only from SAVE_TEST_PAD_FROM_FRAME, after the BIOS has handed over (main() runs from near frame
// 855 on the native emulator).
#define SAVE_TEST_PAD_FRAMES	300
#define SAVE_TEST_PAD_FROM_FRAME	880

// Run 1 deletes A; run 2 reads B and the fill file. Between the runs save.py flips SAVE_TEST_FLIP_MASK into the
// data byte SAVE_TEST_FLIP_INDEX of B in the image, so run 2's verify must report B and pass the fill file.
#define SAVE_TEST_FLIP_INDEX	1234
#define SAVE_TEST_FLIP_MASK	0x01

// A file's byte i, from its seed: i * 7 + (i >> 8) * 13 + (i >> 16) * 29 + seed, its low 8 bits. The terms of
// i >> 8 and i >> 16 make the bytes differ from one 64-byte block to the next and from one 64 KB to the next, so a
// block written in the wrong place or order is a difference, not the same bytes again.
#define SAVE_TEST_BYTE(i, seed)	((uint8_t)((uint32_t)(i) * 7u + ((uint32_t)(i) >> 8) * 13u \
	+ ((uint32_t)(i) >> 16) * 29u + (uint32_t)(seed)))

// Whether the library's directory call takes a name as a prefix: with A and B written, bup_dir is asked for this
// (the start both names share, and neither whole).
#define SAVE_TEST_PREFIX	"SAVE_"

// ---- The character sweep (the BIOS's own answer to which name characters it takes) -----------------------------

// On the internal memory in run 1, before A, a 1-byte file is written for every byte value from 0x01 to 0xFF
// in its name (SAVE_TEST_SWEEP_PREFIX then the byte) and in its comment (SAVE_TEST_SWEEP_COMMENT then the byte),
// straight through bup_write, not save_write: what the BIOS does with it is the measurement. The program lists
// it, records whether the listing gives the name and the comment back, and deletes it.
#define SAVE_TEST_SWEEP_PREFIX	"CH"
#define SAVE_TEST_SWEEP_COMMENT	"C"
#define SAVE_TEST_SWEEP_FIRST	0x01
#define SAVE_TEST_SWEEP_LAST	0xFF

// ---- The record ------------------------------------------------------------------------------------------------

// Where the program leaves what it did: VDP2 VRAM from this offset (bank B1, 64 KB in), which the emulator's
// --dump writes as vdp2-vram.bin. The program draws nothing; Janus's back screen colour is at bank A0's end
// (libjanus/kernel/reset-internal.c), and the SMEM test's record at 0x7FFC0 is another disc's.
#define SAVE_TEST_RECORD_OFFSET	0x70000
// The record's room, in entries: up to 0x7C000, where dbgio's page starts (the top 16 KB of bank B1, the screen
// the program writes for the console).
#define SAVE_TEST_RECORD_MAX	3072

// Each entry is 16 bytes, big-endian as the SH-2 writes them:
//	0-1	tag (below)
//	2	device (save_device_t), 0xFF when none
//	3	status (save_status_t), 0xFF when none
//	4-7	a
//	8-11	b
//	12-15	c
// An entry with SAVE_TEST_TAG_END is the last: a record without one is a program that never got there.
#define SAVE_TEST_ENTRY_BYTES	16

#define SAVE_TEST_TAG_START	0x0001	/* a: the mode the pad asked for (1: format allowed) */
#define SAVE_TEST_TAG_CLOCK	0x0002	/* a: year (BCD), b: month << 24 | day << 16 | hours << 8 | minutes (BCD), c: week day */
#define SAVE_TEST_TAG_RAW	0x0003	/* 12 bytes of a raw table in a, b, c; device: which table (below), status: its chunk */
#define SAVE_TEST_TAG_INIT	0x0004	/* status: save_init's */
#define SAVE_TEST_TAG_DEVICE	0x0005	/* a: save_connected, b: save_partitions */
#define SAVE_TEST_TAG_SPACE	0x0006	/* status: save_space's; a: total bytes, b: block bytes, c: free blocks */
#define SAVE_TEST_TAG_SPACE2	0x0007	/* a: total blocks, b: free bytes */
#define SAVE_TEST_TAG_UNFORMAT	0x0008	/* status: save_write's on an unformatted device */
#define SAVE_TEST_TAG_FORMAT	0x0009	/* status: save_format's */
#define SAVE_TEST_TAG_LIST	0x000A	/* status: save_list's; a: count */
#define SAVE_TEST_TAG_ENTRY	0x000B	/* one listed file, three entries: this one a, b, c = name bytes 0-11 */
#define SAVE_TEST_TAG_ENTRY2	0x000C	/* a, b, c = comment bytes 0-10 and the language in byte 11 */
#define SAVE_TEST_TAG_ENTRY3	0x000D	/* a: date (packed, as the directory gives it), b: bytes, c: blocks */
#define SAVE_TEST_TAG_SWEEP	0x000E	/* a: the byte, b: bup_write's status, c: bit 0 the listing gave the name
					   back, bit 1 the comment; status: bup_delete's */
#define SAVE_TEST_TAG_NAME	0x000F	/* status: save_name_check's; a: 1 for the long name, 0 for A's */
#define SAVE_TEST_TAG_WRITE	0x0010	/* status: save_write's; a: which file (below), b: bytes */
#define SAVE_TEST_TAG_FITS	0x0011	/* a: the fill size found, b: save_fits's count for it, c: its count for one byte more */
#define SAVE_TEST_TAG_VERIFY	0x0012	/* status: save_verify's; a: which file */
#define SAVE_TEST_TAG_READ	0x0013	/* status: save_read's; a: which file, b: bytes read, c: bytes that differ */
#define SAVE_TEST_TAG_DELETE	0x0014	/* status: save_delete's; a: which file */
#define SAVE_TEST_TAG_RUN	0x0015	/* a: which run the device's files say this is (1 or 2) */
#define SAVE_TEST_TAG_FIRSTDIFF	0x0016	/* a: which file, b: the first byte that differs, c: its value read */
#define SAVE_TEST_TAG_PREFIX	0x0017	/* a: what bup_dir counts for SAVE_TEST_PREFIX with A and B written */
#define SAVE_TEST_TAG_CLEAN	0x0018	/* a: how many of the test's own files C deleted on the device */
#define SAVE_TEST_TAG_SIZED	0x0019	/* a: how many 1-byte files fit, b: how many of the whole memory's size (0 when the
					   library counts with the size), c: 1 when the program takes it as counting */
#define SAVE_TEST_TAG_END	0x00FF	/* a: entries before it, b: the steps that did not give what the program expected */

// RAW's device byte: which table the 12-byte chunks are.
#define SAVE_TEST_RAW_DEVICES	0	/* bup_devices_t as bup_init leaves it, filled with SAVE_TEST_RAW_FILL before */
#define SAVE_TEST_RAW_DIRENTRY	1	/* A's directory entry as the library's directory call writes it */
#define SAVE_TEST_RAW_FILL	0xA5

// The files' numbers in the entries' a.
#define SAVE_TEST_FILE_A	1
#define SAVE_TEST_FILE_B	2
#define SAVE_TEST_FILE_FILL	3
#define SAVE_TEST_FILE_LESS	4
#define SAVE_TEST_FILE_OVER	5	/* the fill file one block larger: must be "no space" */
#define SAVE_TEST_FILE_LONG	6	/* A's data under the name one character too long */
#define SAVE_TEST_FILE_PAD	7	/* a pad file: WRITE's c is its digit */

#endif /* SAVE_TEST_H */
