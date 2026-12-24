/**
 *    Name:         load.c
 *    Description:  The benchmark's load scene (#698): files the build packed (saturn_add_disc's COMPRESSED) read from the
 *                  disc and unpacked with fs_load(), each one's whole time, and the hash of what came.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: every load begins at the same place of the drive's step, #698)
 *    Author:       Sebastian Toyos
 *
 *    The files are #34's sources (sdk/tests/compress.py's CORPUS) but its A.BIN, which is hello's program and changes
 *    with the SDK: each converted by satasset as a file for the disc, so a picture's cells, map and palette, or a
 *    model's points and characters, are one file here where the corpus has an array a file. Packed, each of those is one
 *    sector: they measure what a file costs however small it is. The last three are a game's own (Ember Tide's title and
 *    its water, the music sample's voice), of several sectors each: they measure the read and the unpacking.
 */

#include <stdint.h>
#include <stdlib.h>

#include <cd-block.h>
#include <fs/cd/cdfs.h>
#include <cpu/perf.h>
#include <fs_load.h>
#include <janus.h>

#include "bench.h"
#include "scene.h"

// CMakeLists.txt's names, in the order they lie on the disc.
static const char * const _names[BENCH_LOAD_FILES] = {
	"SPR4.BIN", "SPR8.BIN", "SPR16.BIN", "TIL4.BIN", "TIL8.BIN", "PCM8.BIN", "PCM16.BIN", "MESH.BIN",
	"TITLE.BIN", "WATER.BIN", "VOICE.BIN"
};

// The largest file is the water's, 91 KB.
#define BUFFER_BYTES	0x18000

// The CD block's HIRQ, its offset from 0x25890000, and its bit for a sector read, which Play clears (cd-block/cmd.h).
#define CD_HIRQ		0x0008UL
#define CD_HIRQ_CSCT	0x0004
// The longest wait for that sector, a second and more at 8 cycles a tick: a guard, not a time of the drive.
#define STEP_WAIT_TICKS	4000000UL

static uint32_t *_buffer;

uint32_t
bench_load_init(void)
{
	_buffer = malloc(BUFFER_BYTES);

	// _step_wait's guard counts past FRC's 16 bits: the benchmark's meter started the counter, bench_still has none
	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}

	// The first path looked up reads the disc's folders; the scene's times don't have it.
	size_t size;

	return ((_buffer == NULL) || (cd_block_init() != 0) ||
	    (fs_load(_names[0], _buffer, BUFFER_BYTES, &size) != FS_LOAD_OK)) ? 1 : 0;
}

// The sector before a file's first, read into the block and left there (the load's Reset Selector empties the partition):
// true as it comes, which is where the drive's step begins (bench.h).
static bool
_step_wait(uint32_t file)
{
	cdfs_path_entry_t entry;

	if ((cdfs_path_find(_names[file], &entry) != 0) || (cd_block_cmd_selector_reset(0, 0) != 0) ||
	    (cd_block_cmd_cd_dev_connection_set(0) != 0) || (cd_block_cmd_disk_play(0, entry.starting_fad - 1, 1) != 0)) {
		return false;
	}

	const uint32_t from = cpu_perf_count_get();

	while ((MEMORY_READ(16, CD_BLOCK(CD_HIRQ)) & CD_HIRQ_CSCT) == 0) {
		if ((cpu_perf_count_get() - from) > STEP_WAIT_TICKS) {
			return false;
		}
	}
	return true;
}

void
bench_load_file(uint32_t file, volatile uint32_t *row)
{
	size_t size = 0;
	cpu_perf_t time;

	if (!_step_wait(file)) {
		row[BENCH_LOAD_STATUS] = FS_LOAD_READ_FAILED;
		return;
	}

	cpu_perf_clear(&time);
	cpu_perf_start(&time);
	const fs_load_status_t status = fs_load(_names[file], _buffer, BUFFER_BYTES, &size);
	bench_slow();
	cpu_perf_stop(&time);

	row[BENCH_LOAD_TICKS] = cpu_perf_ticks_get(&time);
	row[BENCH_LOAD_BYTES] = size;
	row[BENCH_LOAD_STATUS] = status;
	row[BENCH_LOAD_HASH] = bench_hash(_buffer, size);
}

const char *
bench_load_name(uint32_t file)
{
	return _names[file];
}
