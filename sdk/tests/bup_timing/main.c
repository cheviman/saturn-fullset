/**
 *    Name:         main.c
 *    Description:  The backup RAM timing disc (cheviman/saturn-chevoz#188): what an SH-2's byte read and write of the
 *                  internal backup RAM cost.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The user's saves are in the memory measured, so the write is made this way:
 *
 *    - nothing is written before START is pressed, and the memory is never formatted;
 *    - the disc saves a file of its own through the BIOS (BUSTIMESCR, 64 bytes made from the FRT's count), only if the
 *      memory is formatted, has room and holds no file of that name;
 *    - it looks in the memory for 8 bytes in a row of that file, and every raw write is of one of those bytes, to the
 *      address it was found at: the value that is already there, so no bit of the memory changes;
 *    - the whole memory's 32 KB are hashed before and after the writes and must be the same, the BIOS verifies the
 *      file, and the file is deleted: the free blocks must be what they were.
 *
 *    A library that takes the BIOS's place and keeps the saves elsewhere (a SAROO may) leaves nothing to find: the
 *    file is deleted and the write is not measured.
 *
 *    A figure is cycles an access: ((ticks(2N) - ticks(N)) * 8 / N less DT, BF/S, its slot and the NOPs) over the
 *    body's accesses, the median of 8 runs started at different points of the DRAM refresh (bus_timing 0.3.0). "R"
 *    is 8 reads back to back, "W" 8 writes back to back, "W48" one write and 48 NOPs.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>
#include <bup.h>

#define VERSION			"bup_timing 0.1.0 (#188)"
#define AT(row, column)		"\x1b[" #row ";" #column "H"
#define CLEAR			"\x1b[H\x1b[2J"

#define FILE_NAME		"BUSTIMESCR"
#define FILE_SIZE		64
#define BLOCKS_FREE_MIN		8
// The internal backup RAM: 32 KB, a byte at each odd address from 0x00180001, through the cache-through partition.
#define BACKUP_BYTE(n)		((volatile uint8_t *)(0x20180001 + 2 * (n)))
#define BACKUP_BYTES		32768
#define MATCH_BYTES		8

#define N			256
#define STARTS			8
#define TICK_CYCLES		8
#define FRAME_STATES		4
#define ACCESSES		8
#define SPACED_NOPS		48
#define MASK			15
#define KERNELS			3

typedef void (*kernel_t)(uint32_t iterations, volatile void *addr, uint32_t value);

void bt_read(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_write(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_write_spaced(uint32_t iterations, volatile void *addr, uint32_t value);

static const kernel_t _kernels[KERNELS] = { bt_read, bt_write, bt_write_spaced };
static const uint32_t _accesses[KERNELS] = { ACCESSES, ACCESSES, 1 };
static const uint32_t _nops[KERNELS] = { 0, 0, SPACED_NOPS };
static const char * const _names[KERNELS] = { "R", "W", "W48" };

static smpc_peripheral_digital_t _digital;
static bup_t _bup __aligned(16);
static uint8_t _data[FILE_SIZE] __aligned(4);
static int32_t _x100[KERNELS];
static uint32_t _row = 3;

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_say(const char *text)
{
	dbgio_printf("\x1b[%lu;1H%s", (unsigned long)_row++, text);
	printf("bup_timing: %s\n", text);
	_screen_show();
}

static uint32_t
_hash(void)
{
	uint32_t hash = 0x811C9DC5;

	for (uint32_t n = 0; n < BACKUP_BYTES; n++) {
		hash = (hash ^ *BACKUP_BYTE(n)) * 0x01000193;
	}

	return hash;
}

// Where 8 bytes in a row of the file lie, or BACKUP_BYTES.
static uint32_t
_find(void)
{
	for (uint32_t n = 0; n <= BACKUP_BYTES - MATCH_BYTES; n++) {
		for (uint32_t at = 0; at <= FILE_SIZE - MATCH_BYTES; at++) {
			uint32_t k = 0;

			while ((k < MATCH_BYTES) && (*BACKUP_BYTE(n + k) == _data[at + k])) {
				k++;
			}
			if (k == MATCH_BYTES) {
				return n;
			}
		}
	}

	return BACKUP_BYTES;
}

static uint32_t
_timed(kernel_t kernel, volatile void *addr, uint32_t iterations, uint32_t value, uint32_t delay)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	cpu_perf_t perf;

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK);
	for (volatile uint32_t i = 0; i < delay * 13; i++) {
	}
	cpu_frt_count_set(0);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	kernel(iterations, addr, value);
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	return cpu_perf_ticks_get(&perf);
}

static int32_t
_figure(uint32_t k, volatile void *addr, uint32_t value)
{
	int32_t values[STARTS];

	for (uint32_t s = 0; s < STARTS; s++) {
		const int32_t n = (int32_t)_timed(_kernels[k], addr, N, value, s);
		const int32_t n2 = (int32_t)_timed(_kernels[k], addr, 2 * N, value, s);
		const int32_t v = (n2 - n) * TICK_CYCLES * 100 / N;
		uint32_t j = s;

		for (; (j > 0) && (values[j - 1] > v); j--) {
			values[j] = values[j - 1];
		}
		values[j] = v;
	}

	const int32_t median = (values[STARTS / 2 - 1] + values[STARTS / 2]) / 2;

	return (median - (int32_t)((FRAME_STATES + _nops[k]) * 100)) / (int32_t)_accesses[k];
}

static void
_start_wait(void)
{
	bool released = false;

	while (true) {
		(void)smpc_peripheral_process();
		smpc_peripheral_digital_port(1, &_digital);
		if (_digital.held.button.start && released) {
			return;
		}
		released = released || !_digital.held.button.start;
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static void
_measure(void)
{
	bup_devices_t devices;
	bup_stat_t before;
	bup_stat_t after;
	bup_directory_t entry;
	char line[41];

	bup_init(&_bup, &devices);
	(void)bup_partition_select(BUP_DEVICE_INTERNAL, 0);

	const bup_status_t status = bup_status(BUP_DEVICE_INTERNAL, FILE_SIZE, &before);

	if (status != BUP_OK) {
		snprintf(line, sizeof(line), "NOT MEASURED: status %d", (int)status);
		_say(line);
		return;
	}
	if (before.free_blocks < BLOCKS_FREE_MIN) {
		_say("NOT MEASURED: no room");
		return;
	}
	if (bup_dir(BUP_DEVICE_INTERNAL, FILE_NAME, 1, &entry) != 0) {
		_say("NOT MEASURED: " FILE_NAME " exists,");
		_say("not touched: delete it in the BIOS");
		return;
	}

	uint32_t seed = cpu_frt_count_get() | 0x10000;

	for (uint32_t i = 0; i < FILE_SIZE; i++) {
		seed = seed * 0x41C64E6D + 12345;
		_data[i] = (uint8_t)(seed >> 16);
	}

	(void)memset(&entry, 0, sizeof(entry));
	(void)strncpy(entry.filename, FILE_NAME, sizeof(entry.filename) - 1);
	(void)strncpy(entry.comment, "TIMING", sizeof(entry.comment) - 1);
	entry.language = BUP_LANG_ENGLISH;
	entry.data_size = FILE_SIZE;

	const bup_status_t written = bup_write(BUP_DEVICE_INTERNAL, &entry, _data, BUP_WRITE_MODE_PROTECT);

	if (written != BUP_OK) {
		snprintf(line, sizeof(line), "NOT MEASURED: write %d", (int)written);
		_say(line);
		return;
	}
	_say("own file " FILE_NAME " written");

	const uint32_t at = _find();

	if (at == BACKUP_BYTES) {
		_say("NOT MEASURED: its bytes not in RAM");
	} else {
		// The byte found, read now: what every write writes back.
		volatile uint8_t * const byte = BACKUP_BYTE(at);
		const uint32_t value = *byte;
		const uint32_t hash = _hash();

		for (uint32_t k = 0; k < KERNELS; k++) {
			_x100[k] = _figure(k, byte, value);
		}

		const uint32_t hash_after = _hash();

		snprintf(line, sizeof(line), "at byte %lu value %02lX", (unsigned long)at, (unsigned long)value);
		_say(line);
		snprintf(line, sizeof(line), "RAM unchanged: %s %08lX", (hash == hash_after) ? "OK" : "BAD",
		    (unsigned long)hash_after);
		_say(line);
		_say("cycles a byte access:");
		for (uint32_t k = 0; k < KERNELS; k++) {
			snprintf(line, sizeof(line), "  %-4s %ld.%02ld", _names[k], (long)(_x100[k] / 100),
			    (long)(_x100[k] % 100));
			_say(line);
		}
	}

	snprintf(line, sizeof(line), "file verifies: %s",
	    (bup_verify(BUP_DEVICE_INTERNAL, FILE_NAME, _data) == BUP_OK) ? "OK" : "BAD");
	_say(line);

	const bup_status_t deleted = bup_delete(BUP_DEVICE_INTERNAL, FILE_NAME);

	(void)bup_status(BUP_DEVICE_INTERNAL, FILE_SIZE, &after);
	snprintf(line, sizeof(line), "deleted: %s, free %lu was %lu", (deleted == BUP_OK) ? "OK" : "BAD",
	    (unsigned long)after.free_blocks, (unsigned long)before.free_blocks);
	_say(line);
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	smpc_peripheral_init();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	_say("Writes a file of its own to the");
	_say("internal backup RAM, and deletes it.");
	_say("Press START to measure.");
	printf("bup_timing: waiting\n");
	_start_wait();

	_measure();
	_say("done: one photo of this page");

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
