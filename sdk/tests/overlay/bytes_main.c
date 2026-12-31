/**
 *    Name:         bytes_main.c
 *    Description:  sdk/tests/overlay's program for overlay_load_begin() and overlay_load_end() (#1267): ALPHA loaded from
 *                  its own file by overlay_load(), and then from the program's own files, as it is and packed in LZ4,
 *                  and by a background read, each time the same bytes in the region and the same results from it. And
 *                  what must be refused: a byte changed, another build's and another overlay's, a count that isn't the
 *                  overlay's, and an end with no begin; with the CRC taken at the end and by the poll. And bytes written
 *                  past the cache, and the slave's purge. Built with OVERLAY_TEST_BYTES_CONTROL nothing is changed
 *                  before the refusals' ends: the control, which must fail those checks and no other.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <bcl.h>
#include <cd-block.h>
#include <cd-block/read.h>
#include <cpu/job.h>
#include <fs/cd/cdfs.h>
#include <mm/overlay.h>
#include <mm/overlay_file.h>

#include "overlay_test.h"

// The bytes each of the program's own files may take: ALPHA and BETA are some 200 bytes, a sector holds them.
#define FILE_SIZE_MAX		2048
// The most polls or frames a load is waited for.
#define WAIT_MAX		600
// The SH-2's cache-through area (SH7604 hardware manual, section 8): a write there leaves the cache's lines as they were.
#define CACHE_THROUGH		0x20000000UL

#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_PASSED		RGB1555(1, 0, 20, 0)
#define COLOR_FAILED		RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

#ifdef OVERLAY_TEST_BYTES_CONTROL
#define CHANGED(value)		0
#define OTHER(other, same)	(same)
#define COUNT(wrong, right)	(right)
#else
#define CHANGED(value)		(value)
#define OTHER(other, same)	(other)
#define COUNT(wrong, right)	(wrong)
#endif

// ALPHA.OVL and BETA.OVL as the build made them, from the program's own files; and ALPHA.OVL packed.
static uint8_t _alpha_file[FILE_SIZE_MAX] __aligned(16);
static uint8_t _beta_file[FILE_SIZE_MAX] __aligned(16);
static uint8_t _packed_file[FILE_SIZE_MAX] __aligned(16);
// The region's bytes as overlay_load() left them.
static uint8_t _reference[FILE_SIZE_MAX] __aligned(16);

static const uint32_t _alpha_table[4] = OVERLAY_TEST_ALPHA_TABLE;
static const uint32_t _beta_table[4] = OVERLAY_TEST_BETA_TABLE;

static bool _failed = false;

// Not inlined: the overlays call this one, in the resident code.
uint32_t __noinline
overlay_test_mix(uint32_t a, uint32_t b)
{
	return (a ^ b) + (b >> 3) + 0x9E3779B9UL;
}

static void
_check(const char *name, bool ok, uint32_t value)
{
	printf("overlay: %s %s %08lX\n", name, ok ? "PASS" : "FAIL", (unsigned long)value);
	_failed = _failed || !ok;
}

static void
_load_line(const char *name, int ret)
{
	printf("overlay: load %s %d\n", name, ret);
	_failed = _failed || (ret != 0);
}

// What an overlay's first call with 3 gives after its load: its data as the file has it.
static uint32_t
_expected(const uint32_t table[4], uint32_t count)
{
	return overlay_test_mix(table[3], ((count + 1) << 16) | 3);
}

static bool
_loaded(const char *name)
{
	const char *const in = overlay_loaded();

	if (name == NULL) {
		return (in == NULL);
	}

	return (in != NULL) && (strcmp(in, name) == 0);
}

// The file of that name whole into buffer: its bytes, or 0 when it isn't there or is bigger.
static uint32_t
_file_read(const char *name, uint8_t *buffer, cdfs_path_entry_t *file)
{
	if ((cdfs_path_find(name, file) != 0) || (file->size > FILE_SIZE_MAX) ||
	    (cd_block_sectors_read(file->starting_fad, buffer, file->size) != 0)) {
		return 0;
	}

	return file->size;
}

// The poll until it says something else than busy, a frame each time.
static int
_poll(int ret)
{
	for (uint32_t i = 0; (ret == OVERLAY_BUSY) && (i < WAIT_MAX); i++) {
		ret = overlay_load_poll();
		vdp2_sync();
		vdp2_sync_wait();
	}

	return ret;
}

// ALPHA in the region as overlay_load() leaves it, and giving what it gives then. Its first call, so run once a load.
static void
_alpha_same(const char *name, int ret, const void *region, uint32_t size)
{
	_load_line("ALPHA", ret);

	const bool same = (ret == 0) && _loaded("ALPHA") && (memcmp(region, _reference, size) == 0);
	const uint32_t got = same ? alpha_run(3) : 0;

	_check(name, same && (got == _expected(_alpha_table, OVERLAY_TEST_ALPHA_COUNT)), got);
}

// ALPHA's bytes brought by the program, count of them said, with the byte at changed as flip says: the error it must end
// with, and no overlay in.
static void
_refused(const char *name, const uint8_t *bytes, uint32_t at, uint8_t flip, uint32_t count, int want, bool background)
{
	uint32_t size;
	uint8_t *const region = overlay_load_begin("ALPHA", &size);

	memcpy(region, bytes, size);
	region[at] ^= flip;

	int ret;

	if (background) {
		ret = _poll(overlay_load_end_start("ALPHA", count));
	} else {
		ret = overlay_load_end("ALPHA", count);
	}
	_check(name, (ret == want) && _loaded(NULL) && (overlay_load_poll() == want), (uint32_t)ret);
}

int
main(void)
{
	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set (ST-058-R2, TVSTAT).
	vdp2_sync();
	vdp2_sync_wait();

	// 1. ALPHA as overlay_load() loads it: what every other load must give.
	const uint32_t size = overlay_size_get("ALPHA");

	const int disc = overlay_load("ALPHA");

	uint32_t region_size;
	uint8_t *const region = (uint8_t *)overlay_region_rest_get(NULL, &region_size) - ((size + 15) & ~15UL);

	memcpy(_reference, region, size);
	_alpha_same("disc", disc, region, size);

	// The program's own files.
	cdfs_path_entry_t file;
	cdfs_path_entry_t packed;
	const uint32_t alpha_size = _file_read("ALPHA.RAW", _alpha_file, &file);
	const uint32_t beta_size = _file_read("BETA.RAW", _beta_file, &file);
	const uint32_t packed_size = _file_read("ALPHA.LZ4", _packed_file, &packed);

	_check("files", (alpha_size == size) && (beta_size == overlay_size_get("BETA")) && (packed_size != 0), alpha_size);

	// 2. The bytes as they are, ALPHA's out of the region first: nothing of the load before is left to pass for it.
	overlay_unload();

	uint32_t count;
	uint8_t *to = overlay_load_begin("ALPHA", &count);

	_check("begin", (to == region) && (count == size) && _loaded(NULL) && (overlay_load_poll() == OVERLAY_BUSY),
	    (uint32_t)(uintptr_t)to);
	memset(to, 0, count);
	memcpy(to, _alpha_file, alpha_size);
	_alpha_same("raw", overlay_load_end("ALPHA", alpha_size), region, size);
	// A second end of the same load: there is nothing begun.
	_check("end_again", (overlay_load_end("ALPHA", size) == OVERLAY_ERROR_BEGIN) && _loaded("ALPHA"), 0);

	// 3. Packed, unpacked into the region. With the overlay still in it: begin empties it.
	to = overlay_load_begin("ALPHA", &count);
	_check("begin_loaded", _loaded(NULL), 0);
	memset(to, 0, count);

	const int32_t written = bcl_lz4_decompress(_packed_file, to, packed_size, count);

	_alpha_same("lz4", overlay_load_end("ALPHA", (uint32_t)written), region, size);

	// 4. Read in the background straight into the region, and checked in the background.
	static cd_read_t read;

	to = overlay_load_begin("ALPHA", &count);
	memset(to, 0, count);
	(void)cdfs_path_find("ALPHA.RAW", &file);
	read.fad = file.starting_fad;
	read.offset = 0;
	read.length = count;
	read.buffer = to;
	read.priority = CD_READ_PRIORITY_NORMAL;

	int ret = (cd_read_start(&read) == CD_READ_OK) ? OVERLAY_BUSY : -1;
	uint32_t busy_frames = 0;

	for (uint32_t i = 0; (i < WAIT_MAX) && cd_read_busy(); i++) {
		cd_read_update();
		busy_frames += (overlay_load_poll() == OVERLAY_BUSY) ? 1 : 0;
		cd_read_idle();
		vdp2_sync();
		vdp2_sync_wait();
	}
	ret = (ret == OVERLAY_BUSY) ? overlay_load_end_start("ALPHA", read.bytes) : ret;
	_check("end_start", (ret == OVERLAY_BUSY) && _loaded(NULL) && (busy_frames > 0), busy_frames);
	// A load by name of the same overlay meanwhile goes on with the check, and reads nothing.
	ret = (ret == OVERLAY_BUSY) ? overlay_load_start("ALPHA", CD_READ_PRIORITY_NORMAL) : ret;
	_check("start_waits", (ret == OVERLAY_BUSY) && !cd_read_busy(), (uint32_t)ret);
	_alpha_same("background", _poll(ret), region, size);

	// 5. What must be refused.
	_refused("byte", _alpha_file, size - 1, CHANGED(0x01), size, OVERLAY_ERROR_CRC, false);
	_refused("build", _alpha_file, OVERLAY_FILE_OFFSET_BUILD_ID, CHANGED(0x01), size, OVERLAY_ERROR_BUILD, false);
	_refused("magic", _alpha_file, OVERLAY_FILE_OFFSET_MAGIC, CHANGED(0x01), size, OVERLAY_ERROR_HEADER, false);
	_refused("other", OTHER(_beta_file, _alpha_file), 0, 0, size, OVERLAY_ERROR_HEADER, false);
	_refused("short", _alpha_file, 0, 0, COUNT(size - 4, size), OVERLAY_ERROR_SIZE, false);
	_refused("bg_byte", _alpha_file, size - 1, CHANGED(0x01), size, OVERLAY_ERROR_CRC, true);
	_refused("bg_build", _alpha_file, OVERLAY_FILE_OFFSET_BUILD_ID, CHANGED(0x01), size, OVERLAY_ERROR_BUILD, true);

	// 6. Ends with nothing begun, which change nothing.
	uint32_t none_size = 1;

	_check("unknown", (overlay_load_begin("NOPE", &none_size) == NULL) && (none_size == 0) &&
	    (overlay_load_end("NOPE", 0) == OVERLAY_ERROR_UNKNOWN), none_size);

	(void)overlay_load_begin("ALPHA", &count);
	(void)overlay_load("BETA");
	ret = overlay_load_end("ALPHA", count);
	_check("dropped", (ret == OVERLAY_ERROR_BEGIN) && _loaded("BETA"), (uint32_t)ret);

	(void)overlay_load_begin("ALPHA", &count);
	overlay_unload();
	ret = overlay_load_end_start("ALPHA", count);
	_check("unloaded", (ret == OVERLAY_ERROR_BEGIN) && (overlay_load_poll() == OVERLAY_ERROR_UNLOADED), (uint32_t)ret);

	// A background load of the overlay the program is writing reads it: it doesn't take the program's for its own.
	(void)overlay_load_begin("ALPHA", &count);
	ret = overlay_load_start("ALPHA", CD_READ_PRIORITY_NORMAL);
	for (uint32_t i = 0; (i < WAIT_MAX) && (ret == OVERLAY_BUSY); i++) {
		cd_read_update();
		ret = overlay_load_poll();
		cd_read_idle();
		vdp2_sync();
		vdp2_sync_wait();
	}
	_check("start_over", (ret == 0) && _loaded("ALPHA") && (overlay_load_end("ALPHA", count) == OVERLAY_ERROR_BEGIN),
	    (uint32_t)ret);

	// 7. BETA's bytes written past the cache, which holds ALPHA's where they go: the check must read what was written.
	overlay_unload();
	(void)overlay_load("ALPHA");
	memcpy(_reference, region, overlay_size_get("ALPHA"));
	to = overlay_load_begin("BETA", &count);

	volatile uint8_t *const through = (volatile uint8_t *)((uintptr_t)to | CACHE_THROUGH);

	for (uint32_t i = 0; i < count; i++) {
		through[i] = _beta_file[i];
	}
	ret = overlay_load_end("BETA", count);

	uint32_t got = (ret == 0) ? beta_run(3) : 0;

	_check("past_cache", (ret == 0) && (got == _expected(_beta_table, OVERLAY_TEST_BETA_COUNT)), (uint32_t)ret);

	// 8. The slave's cache purged by these loads too (#1201): a job of the slave's each.
	overlay_slave_purge_set(true);

	uint32_t jobs = cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE);

	to = overlay_load_begin("ALPHA", &count);
	memcpy(to, _alpha_file, count);
	ret = overlay_load_end("ALPHA", count);
	_check("slave", (ret == 0) && (cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE) - jobs == 1), (uint32_t)ret);

	jobs = cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE);
	to = overlay_load_begin("ALPHA", &count);
	memcpy(to, _alpha_file, count);
	ret = _poll(overlay_load_end_start("ALPHA", count));
	_check("slave_poll", (ret == 0) && (cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE) - jobs == 1), (uint32_t)ret);

	printf("overlay: end\n");
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, _failed ? COLOR_FAILED : COLOR_PASSED);

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
