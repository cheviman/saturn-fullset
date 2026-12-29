/**
 *    Name:         main.c
 *    Description:  A background read whose window always meets the V blank (#1207): the program's frame is one field, and
 *                  it says it is idle 300 us before the V blank, less than a sector's take. A read of low priority into
 *                  sound RAM, whose take has no cost measured, and one of high priority into work RAM queued behind it:
 *                  both must end. Built with CD_READ_BLANK_OLD, the starving rule that doesn't see a sector waiting for
 *                  the blank, the control: the first stops at 0 bytes and the second stays queued.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines, on the master's SCI (and the screen), numbers decimal:
 *      "read <low|high> <state> <bytes> <right>"  the read's state (cd_read_state_t) once both ended or FRAMES_MAX
 *                  frames went by, its bytes, and whether the buffer holds the sectors'
 *      "frames <frames> <fields> <starved>"  the frames that took, their fields, and the sectors taken with no window
 *      "done"
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef CD_READ_BLANK_OLD
#define VERSION		"cd_read_blank old 0.1.0 (#1207)"
#else
#define VERSION		"cd_read_blank 0.1.0 (#1207)"
#endif

// An NTSC field, 263 lines of 1708 cycles (#197), and what is left of it when the program says it is idle: less than
// the 1,200 us a take is taken to last before one is measured (cd-block_read.c's BLANK_TAKE_US).
#define FIELD_US	16715U
#define IDLE_LEFT_US	300U
// The disc's sectors from its 16th on: the port's speech (13,032 bytes, 7 sectors), and 4 behind it.
#define FIRST_FAD	(150U + 16U)
#define LOW_BYTES	13032U
#define HIGH_BYTES	(4U * CDFS_SECTOR_SIZE)
// Sound RAM past the sound driver's (the port's was at 0x25A68980).
#define LOW_AT		((volatile uint16_t *)0x25A40000UL)
// Eleven sectors at one every 60 ms are 40 frames: a read that hasn't ended by these never will.
#define FRAMES_MAX	300U

static uint8_t _right[HIGH_BYTES + LOW_BYTES] __aligned(4);
static uint8_t _high[HIGH_BYTES] __aligned(4);

static volatile uint32_t _fields;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_print(const char *line)
{
	printf("%s", line);
	dbgio_puts(line);
	dbgio_flush();
}

// One field: the update at its start, work until IDLE_LEFT_US before its end, and the wait for the V blank.
static void
_frame(uint32_t work)
{
	const uint32_t start = _fields;
	uint16_t at = cpu_frt_count_get();
	uint32_t worked = 0;

	cd_read_update();

	while (worked < work) {
		const uint16_t now = cpu_frt_count_get();

		worked += (uint16_t)(now - at);
		at = now;
	}

	cd_read_idle();
	while (_fields == start) {
	}
}

static void
_read_line(const char *name, const cd_read_t *read, bool right)
{
	char line[64];

	snprintf(line, sizeof(line), "read %s %u %lu %u\n", name, (unsigned int)read->state, (unsigned long)read->bytes,
	    right ? 1U : 0U);
	_print(line);
}

int
main(void)
{
	char line[64];

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	_print(VERSION "\n");
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	// Both reads' bytes: the low one's from FIRST_FAD, the high one's from the sector after it.
	const fad_t high_fad = FIRST_FAD + ((LOW_BYTES + CDFS_SECTOR_SIZE - 1) / CDFS_SECTOR_SIZE);

	if (cd_block_init() != 0 || cd_block_sectors_read(FIRST_FAD, _right, LOW_BYTES) != 0 ||
	    cd_block_sectors_read(high_fad, _right + LOW_BYTES, HIGH_BYTES) != 0) {
		_print("no disc\ndone\n");
		while (true) {
		}
	}

	static cd_read_t low = {
		.fad = FIRST_FAD, .length = LOW_BYTES, .buffer = (void *)0x25A40000UL, .priority = CD_READ_PRIORITY_LOW
	};
	static cd_read_t high = { .length = HIGH_BYTES, .buffer = _high, .priority = CD_READ_PRIORITY_HIGH };

	high.fad = high_fad;

	const uint32_t work = (FIELD_US - IDLE_LEFT_US) * cpu_frt_count_1ms_get() / 1000;

	// A frame's length is measured before the read, as in a game.
	_fields = 0;
	while (_fields == 0) {
	}

	(void)cd_read_start(&low);

	const uint32_t from = _fields;
	uint32_t frames = 0;

	// The high one once the low one is under way, so it waits behind it.
	_frame(work);
	frames++;
	(void)cd_read_start(&high);

	while (frames < FRAMES_MAX && (low.state != CD_READ_STATE_DONE || high.state != CD_READ_STATE_DONE)) {
		_frame(work);
		frames++;
	}

	// The reads as the last frame left them: with no more updates its window goes on, and the sectors come after all.
	const uint32_t fields = _fields - from;
	const cd_read_t low_end = low;
	const cd_read_t high_end = high;
	cd_read_stats_t stats;

	cd_read_stats_get(&stats);

	bool low_right = true;

	for (uint32_t i = 0; i < LOW_BYTES / 2; i++) {
		low_right = low_right && (LOW_AT[i] == (uint16_t)((_right[2 * i] << 8) | _right[(2 * i) + 1]));
	}

	_read_line("low", &low_end, low_right && low_end.state == CD_READ_STATE_DONE);
	_read_line("high", &high_end, high_end.state == CD_READ_STATE_DONE &&
	    memcmp(_high, _right + LOW_BYTES, HIGH_BYTES) == 0);
	snprintf(line, sizeof(line), "frames %lu %lu %lu\n", (unsigned long)frames, (unsigned long)fields,
	    (unsigned long)stats.starved);
	_print(line);
	_print("done\n");

	cd_read_cancel(&low);
	cd_read_cancel(&high);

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
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
}
