/**
 *    Name:         fs_load_test.h
 *    Description:  What the fs_load disc (#34) and sdk/tests/fs_load.py share: the controls, the guard and the
 *                  record's layout in VDP2 VRAM.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     21-12-2026 (0.2.0: the OTHER control, #34); 29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    fs_load.py reads every FSLOAD_ define here with compress.py's reader, so each is one integer, an expression of
 *    integers and earlier FSLOAD_ names, on one line.
 */

#ifndef FSLOAD_TEST_H
#define FSLOAD_TEST_H

// The disc: every corpus file (compress.py's corpus, corpus.h) packed by the build (COMPRESSED) in the root by its
// name, the same file as it is in PLAIN/ (the reference the output is compared with byte for byte, as well as by
// the CRC corpus.h gives), and the controls in CTL/, which fs_load.py makes from the first corpus file's packed file
// with the same satpack the build runs.

// Past each output, FSLOAD_GUARD bytes of FSLOAD_GUARD_BYTE: fs_load() writing past the file changes them.
#define FSLOAD_GUARD			64
#define FSLOAD_GUARD_BYTE		0xA5

// The controls, in the record's order. Each is one call of fs_load() whose status must be the one named below
// (fs_load.h's enum, in fs_load.py by name):
#define FSLOAD_CTL_SIZE			0	// CTL/SIZE.BIN: the header's unpacked size one byte more: FS_LOAD_SIZE_MISMATCH
#define FSLOAD_CTL_LONG			1	// CTL/LONG.BIN: the file one byte longer than its header says: FS_LOAD_SIZE_MISMATCH
#define FSLOAD_CTL_FLIP			2	// CTL/FLIP.BIN: the stream's middle byte inverted: FS_LOAD_BROKEN
#define FSLOAD_CTL_SMALL		3	// the first file into a destination one byte short: FS_LOAD_DESTINATION_TOO_SMALL
#define FSLOAD_CTL_PLAIN		4	// PLAIN/<first file>, not packed: FS_LOAD_NOT_PACKED
#define FSLOAD_CTL_MISSING		5	// a path the disc doesn't have: FS_LOAD_NOT_FOUND
#define FSLOAD_CTL_OTHER		6	// CTL/OTHER.BIN: the first file packed as LZSA2, whole and right: FS_LOAD_OTHER_FORMAT
#define FSLOAD_CTLS			7

// The flipped byte is inverted (XOR 0xFF), as sdk/tests/compress's.
#define FSLOAD_FLIP_XOR			0xFF

// ---------- The record: 32-bit words in VDP2 VRAM, at the end of bank B0, as sdk/tests/compress's ----------

#define FSLOAD_RECORD_OFFSET		0x50000
#define FSLOAD_MAGIC			0x46534C44	// "FSLD"
#define FSLOAD_DONE			0x444F4E45	// "DONE", written last

#define FSLOAD_W_MAGIC			0
#define FSLOAD_W_FILES			1	// how many corpus files the disc loaded
#define FSLOAD_W_FAILURES		2	// checks that failed: the files' and the controls'
#define FSLOAD_W_CTL			3	// per control, the fs_load_status_t fs_load() returned
#define FSLOAD_W_FILE0			(FSLOAD_W_CTL + FSLOAD_CTLS)

// Per corpus file: fs_load()'s status, the bytes it wrote, fs_load_size()'s status and size, the output's CRC-8,
// and the failed checks' bits.
#define FSLOAD_F_STATUS			0
#define FSLOAD_F_SIZE			1
#define FSLOAD_F_SIZE_STATUS		2
#define FSLOAD_F_SIZE_SIZE		3
#define FSLOAD_F_CRC			4
#define FSLOAD_F_BITS			5
#define FSLOAD_FILE_WORDS		6
#define FSLOAD_FILES_MAX		16
#define FSLOAD_W_DONE			(FSLOAD_W_FILE0 + FSLOAD_FILES_MAX * FSLOAD_FILE_WORDS)
#define FSLOAD_RECORD_WORDS		(FSLOAD_W_DONE + 1)

// The failed checks' bits of a corpus file.
#define FSLOAD_B_STATUS			0x01	// fs_load() didn't return FS_LOAD_OK
#define FSLOAD_B_SIZE			0x02	// fs_load() wrote other than the file's size (corpus.h)
#define FSLOAD_B_SIZE_CALL		0x04	// fs_load_size() didn't return FS_LOAD_OK and the file's size
#define FSLOAD_B_CRC			0x08	// the output's CRC-8 is not the file's (corpus.h)
#define FSLOAD_B_BYTES			0x10	// the output differs from PLAIN/<name>, byte for byte
#define FSLOAD_B_GUARD			0x20	// fs_load() wrote past the file
#define FSLOAD_B_PLAIN			0x40	// PLAIN/<name> couldn't be read, or isn't the file's size

#endif /* FSLOAD_TEST_H */
