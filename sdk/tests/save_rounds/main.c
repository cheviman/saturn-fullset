/**
 *    Name:         main.c
 *    Description:  A program that lends the backup library its 24 KB only while it saves (#1027): in each round
 *                  save_init in another memory, the file of the round before read back, a new one written, save_end,
 *                  every call asked again, and the memory filled over, as the heap's next owner would.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Lines over the master's SCI: "ok <round> <case>" or "FAIL <round> <case>", then "done". Without save_end
 *    (SAVE_ROUNDS_NO_END) the second round's save_init does nothing and the library is still in the first one's memory.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>
#include <save.h>

#ifndef SAVE_ROUNDS_NO_END
#define SAVE_ROUNDS_NO_END	0
#endif

#define ROUNDS		3
#define MEMORIES	2
#define DEVICE		SAVE_DEVICE_INTERNAL
#define NAME		"ROUNDS"
#define DATA_WORDS	32
/* Not a value any of the library's pointers has: an odd address faults on the SH-2 */
#define OVER		0xA5
/* Where the BIOS leaves the address of the library's table of calls (bup.c, BUP_VECTOR_ADDRESS) */
#define VECTOR		(*(volatile uint32_t *)0x06000354UL)
/* Frames for the SMPC's clock to come with the first INTBACK */
#define CLOCK_FRAMES	8

static save_work_t _memory[MEMORIES];
static uint32_t _data[DATA_WORDS];
static uint32_t _back[DATA_WORDS];

static void
_line(uint32_t round, bool good, const char *what)
{
	printf("%s %lu %s\n", good ? "ok" : "FAIL", (unsigned long)round, what);
}

static void
_data_make(uint32_t round)
{
	for (uint32_t i = 0; i < DATA_WORDS; i++) {
		_data[i] = (round << 24) | (i * 0x010203);
	}
}

static bool
_all_refused(void)
{
	save_space_t space;
	save_file_t file;
	uint32_t fits;
	uint16_t count;

	return !save_connected(DEVICE) &&
	       (save_partitions(DEVICE) == 0) &&
	       (save_space(DEVICE, &space) == SAVE_NOT_STARTED) &&
	       (save_fits(DEVICE, 1, &fits) == SAVE_NOT_STARTED) &&
	       (save_list(DEVICE, &file, 1, &count) == SAVE_NOT_STARTED) &&
	       (save_find(DEVICE, NAME, &file) == SAVE_NOT_STARTED) &&
	       (save_write(DEVICE, NAME, NULL, BUP_LANG_ENGLISH, _data, sizeof(_data), true) == SAVE_NOT_STARTED) &&
	       (save_read(DEVICE, NAME, _back, sizeof(_back), NULL) == SAVE_NOT_STARTED) &&
	       (save_verify(DEVICE, NAME, _data) == SAVE_NOT_STARTED) &&
	       (save_delete(DEVICE, NAME) == SAVE_NOT_STARTED) &&
	       (save_format(DEVICE) == SAVE_NOT_STARTED);
}

static void
_round(uint32_t round)
{
	save_work_t * const work = &_memory[round % MEMORIES];
	save_file_t file;
	save_date_t date;

	save_init(work);

	const uint32_t vector = VECTOR;

	_line(round, (vector >= (uint32_t)work) && (vector < (uint32_t)(work + 1)), "the library is in this memory");
	_line(round, save_connected(DEVICE) && (save_partitions(DEVICE) != 0), "the device is there");

	if (round != 0) {
		_data_make(round - 1);
		memset(_back, 0, sizeof(_back));
		_line(round, (save_read(DEVICE, NAME, _back, sizeof(_back), NULL) == SAVE_OK) &&
		    (memcmp(_back, _data, sizeof(_data)) == 0), "the round before's file");
	}
	_data_make(round);
	_line(round, (save_write(DEVICE, NAME, NULL, BUP_LANG_ENGLISH, _data, sizeof(_data), true) == SAVE_OK) &&
	    (save_verify(DEVICE, NAME, _data) == SAVE_OK), "written");
	(void)save_find(DEVICE, NAME, &file);

#if !SAVE_ROUNDS_NO_END
	save_end();
	_line(round, _all_refused(), "every call refused after the end");
	memset(&date, 0xFF, sizeof(date));
	save_file_date(&file, &date);
	_line(round, (date.year == 0) && (date.month == 0) && (date.day == 0), "no date after the end");
#else
	(void)_all_refused;
	(void)date;
#endif
	memset(work, OVER, sizeof(*work));
}

int
main(void)
{
	input_init();
	for (uint32_t i = 0; i < CLOCK_FRAMES; i++) {
		input_update();
		vdp2_sync();
		vdp2_sync_wait();
	}
	for (uint32_t round = 0; round < ROUNDS; round++) {
		_round(round);
		vdp2_sync();
		vdp2_sync_wait();
	}
	printf("done\n");
	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 16));
	vdp2_tvmd_display_set();
}
