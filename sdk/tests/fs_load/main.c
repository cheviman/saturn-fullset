/**
 *    Name:         main.c
 *    Description:  The fs_load disc (#34): loads every corpus file the build packed (COMPRESSED) with fs_load(),
 *                  checks each output against the same file as it is on the disc (byte for byte, and by corpus.h's
 *                  CRC), the guard after it and fs_load_size(), runs the controls, each of which must give its named
 *                  status, writes it all to VDP2 VRAM for sdk/tests/fs_load.py and shows it on the screen for a
 *                  console with no link.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     21-12-2026 (0.2.0: the OTHER control, a file packed in the other format, #34); 29-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <crc.h>
#include <fs_load.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs_load_test.h"
// Written by fs_load.py: CORPUS_FILES and each file's name, size and CRC-8 as it is.
#include "corpus.h"

#define RECORD			((volatile uint32_t *)VDP2_VRAM_ADDR(0, FSLOAD_RECORD_OFFSET))
#define PATH_MAX_LENGTH		32
// The disc's names (fs_load.py and CMakeLists.txt): the packed files in the root, the same files as they are in
// PLAIN/, the controls in CTL/.
#define FILE_EXT		"BIN"
#define PLAIN_FOLDER		"PLAIN"
#define CTL_FOLDER		"CTL"
#define MISSING_PATH		"NOFILE.BIN"

static uint32_t _failures;

static volatile uint32_t *
_file_record(uint32_t f)
{
	return &RECORD[FSLOAD_W_FILE0 + f * FSLOAD_FILE_WORDS];
}

// Loads corpus file f into out (its size and the guard after it) and checks it; plain takes the file as it is.
static void
_file_check(uint32_t f, uint8_t *out, uint8_t *plain)
{
	const corpus_file_t * const file = &corpus[f];
	volatile uint32_t * const rec = _file_record(f);
	char path[PATH_MAX_LENGTH];
	char plain_path[PATH_MAX_LENGTH];
	uint32_t bits = 0;

	(void)snprintf(path, sizeof(path), "%s.%s", file->name, FILE_EXT);
	(void)snprintf(plain_path, sizeof(plain_path), "%s/%s.%s", PLAIN_FOLDER, file->name, FILE_EXT);

	(void)memset(out, FSLOAD_GUARD_BYTE, file->size + FSLOAD_GUARD);

	// The destination is the file's size exactly: one byte less is the SMALL control.
	size_t size = 0;
	const fs_load_status_t status = fs_load(path, out, file->size, &size);

	rec[FSLOAD_F_STATUS] = status;
	rec[FSLOAD_F_SIZE] = size;
	if (status != FS_LOAD_OK) {
		bits |= FSLOAD_B_STATUS;
	}
	if (size != file->size) {
		bits |= FSLOAD_B_SIZE;
	}

	size_t header_size = 0;
	const fs_load_status_t header_status = fs_load_size(path, &header_size);

	rec[FSLOAD_F_SIZE_STATUS] = header_status;
	rec[FSLOAD_F_SIZE_SIZE] = header_size;
	if (header_status != FS_LOAD_OK || header_size != file->size) {
		bits |= FSLOAD_B_SIZE_CALL;
	}

	const crc_t crc = crc_calculate(out, file->size);

	rec[FSLOAD_F_CRC] = crc;
	if (crc != file->crc) {
		bits |= FSLOAD_B_CRC;
	}
	for (uint32_t i = 0; i < FSLOAD_GUARD; i++) {
		if (out[file->size + i] != FSLOAD_GUARD_BYTE) {
			bits |= FSLOAD_B_GUARD;
			break;
		}
	}

	// A CRC-8 misses one damage in 256: the file as it is, read with the same cdfs calls, is the reference.
	cdfs_path_entry_t entry;

	if (cdfs_path_find(plain_path, &entry) != 0 || entry.type != CDFS_ENTRY_TYPE_FILE ||
	    entry.size != file->size || cd_block_sectors_read(entry.starting_fad, plain, file->size) != 0) {
		bits |= FSLOAD_B_PLAIN;
	} else if (memcmp(out, plain, file->size) != 0) {
		bits |= FSLOAD_B_BYTES;
	}

	rec[FSLOAD_F_BITS] = bits;
	if (bits != 0) {
		_failures++;
	}
}

static void
_control(uint32_t c, fs_load_status_t got, fs_load_status_t expected)
{
	RECORD[FSLOAD_W_CTL + c] = got;
	if (got != expected) {
		_failures++;
	}
}

// The controls (fs_load_test.h's FSLOAD_CTL_), with out of the first file's size and the guard: room for the SIZE
// control's byte more, so what fails there is the size, not the destination.
static void
_controls(uint8_t *out)
{
	const uint32_t room = corpus[0].size + FSLOAD_GUARD;
	char path[PATH_MAX_LENGTH];
	size_t size;

	(void)snprintf(path, sizeof(path), "%s/%s", CTL_FOLDER, "SIZE.BIN");
	_control(FSLOAD_CTL_SIZE, fs_load(path, out, room, &size), FS_LOAD_SIZE_MISMATCH);

	(void)snprintf(path, sizeof(path), "%s/%s", CTL_FOLDER, "LONG.BIN");
	_control(FSLOAD_CTL_LONG, fs_load(path, out, room, &size), FS_LOAD_SIZE_MISMATCH);

	(void)snprintf(path, sizeof(path), "%s/%s", CTL_FOLDER, "FLIP.BIN");
	_control(FSLOAD_CTL_FLIP, fs_load(path, out, room, &size), FS_LOAD_BROKEN);

	(void)snprintf(path, sizeof(path), "%s.%s", corpus[0].name, FILE_EXT);
	_control(FSLOAD_CTL_SMALL, fs_load(path, out, corpus[0].size - 1, &size), FS_LOAD_DESTINATION_TOO_SMALL);

	(void)snprintf(path, sizeof(path), "%s/%s.%s", PLAIN_FOLDER, corpus[0].name, FILE_EXT);
	_control(FSLOAD_CTL_PLAIN, fs_load(path, out, room, &size), FS_LOAD_NOT_PACKED);

	_control(FSLOAD_CTL_MISSING, fs_load(MISSING_PATH, out, room, &size), FS_LOAD_NOT_FOUND);

	(void)snprintf(path, sizeof(path), "%s/%s", CTL_FOLDER, "OTHER.BIN");
	_control(FSLOAD_CTL_OTHER, fs_load(path, out, room, &size), FS_LOAD_OTHER_FORMAT);
}

// ---------- The screen, for a console ----------

#define VERSION			"fs_load 0.2.0 (#34)"
#define PAGE_FIELDS		60	// the page is drawn again every second; it all fits in one
#define ROW_CONTROLS		3
#define ROW_FILES		(ROW_CONTROLS + FSLOAD_CTLS + 1)

static const char * const _ctl_names[FSLOAD_CTLS] = { "SIZE", "LONG", "FLIP", "SMALL", "PLAIN", "MISSING",
    "OTHER" };

static void
_page(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION);
	dbgio_printf("\x1b[2;1Hfiles %lu failures %lu", (unsigned long)RECORD[FSLOAD_W_FILES],
	    (unsigned long)RECORD[FSLOAD_W_FAILURES]);
	for (uint32_t c = 0; c < FSLOAD_CTLS; c++) {
		dbgio_printf("\x1b[%lu;1H%-7s %s", (unsigned long)(ROW_CONTROLS + c), _ctl_names[c],
		    fs_load_status_name((fs_load_status_t)RECORD[FSLOAD_W_CTL + c]));
	}
	for (uint32_t f = 0; f < CORPUS_FILES; f++) {
		volatile const uint32_t * const rec = _file_record(f);

		dbgio_printf("\x1b[%lu;1H%-6s %s %02lX", (unsigned long)(ROW_FILES + f), corpus[f].name,
		    fs_load_status_name((fs_load_status_t)rec[FSLOAD_F_STATUS]), (unsigned long)rec[FSLOAD_F_BITS]);
	}
}

// ---------- Main ----------

void
main(void)
{
	for (uint32_t i = 0; i < FSLOAD_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	RECORD[FSLOAD_W_MAGIC] = FSLOAD_MAGIC;

	assert(CORPUS_FILES <= FSLOAD_FILES_MAX);
	if (cd_block_init() != 0) {
		_failures++;
	}

	uint32_t biggest = 0;
	for (uint32_t f = 0; f < CORPUS_FILES; f++) {
		biggest = (corpus[f].size > biggest) ? corpus[f].size : biggest;
	}
	uint8_t * const out = malloc(biggest + FSLOAD_GUARD);
	uint8_t * const plain = malloc(biggest);
	assert(out != NULL && plain != NULL);

	for (uint32_t f = 0; f < CORPUS_FILES; f++) {
		_file_check(f, out, plain);
		RECORD[FSLOAD_W_FILES] = f + 1;
	}
	_controls(out);

	RECORD[FSLOAD_W_FAILURES] = _failures;
	RECORD[FSLOAD_W_DONE] = FSLOAD_DONE;
	printf("fs_load: done, %lu files, %lu failures\n", (unsigned long)CORPUS_FILES, (unsigned long)_failures);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	while (true) {
		_page();
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
