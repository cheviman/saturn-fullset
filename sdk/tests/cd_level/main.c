/**
 *    Name:         main.c
 *    Description:  The test of the CD's sound level (#1005): the DSP's program started with its ten bands, the disc's five
 *                  tracks played one after another, a sine each and a silence, and every level read once a field for 60
 *                  fields. The least, the most and the sum of each stay in VDP2 VRAM, which sdk/tests/cd_level.py
 *                  judges, and the means on the screen, for a console.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control (CMakeLists.txt, CD_LEVEL_CONTROL) plays the same and never calls scsp_cd_level_*: its sound must be the
 *    test's sample for sample, and none of the meter may be in its program.
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "cd_level_test.h"

#ifndef CD_LEVEL_CONTROL
#define CD_LEVEL_CONTROL	0
#endif

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CLT_RECORD_OFFSET))
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define BACK_COLOR		RGB1555(1, 0, 0, 0)

// The 68000's last vector, the word scsp_cd_level_start() borrows (scsp/cd_level.h).
#define BORROWED		(*(volatile uint16_t *)0x25A003FEUL)

#define BAND(hz)		{ .centre = (hz), .width = (uint16_t)(((hz) * CLT_WIDTH_10000) / 10000) }

typedef struct {
	uint32_t least;
	uint32_t most;
	uint32_t sum;
} found_t;

static found_t _found[CLT_TRACKS][CLT_LEVELS];
static uint32_t _start_ticks;
static uint32_t _get_ticks;
static int32_t _start_error;
static bool _borrowed_kept;

#if !CD_LEVEL_CONTROL
_Static_assert(CLT_BANDS == SCSP_CD_LEVEL_BANDS_MAX, "the test asks for the most bands");

static void
_start(void)
{
	static const scsp_cd_level_band_t bands[CLT_BANDS] = {
		BAND(CLT_CENTRE_0), BAND(CLT_CENTRE_1), BAND(CLT_CENTRE_2), BAND(CLT_CENTRE_3), BAND(CLT_CENTRE_4),
		BAND(CLT_CENTRE_5), BAND(CLT_CENTRE_6), BAND(CLT_CENTRE_7), BAND(CLT_CENTRE_8), BAND(CLT_CENTRE_9)
	};
	const uint16_t borrowed = BORROWED;
	const uint16_t from = cpu_frt_count_get();

	_start_error = scsp_cd_level_start(bands, CLT_BANDS, CLT_TIME);
	_start_ticks = (uint16_t)(cpu_frt_count_get() - from);
	_borrowed_kept = (BORROWED == borrowed);
}

static void
_read(uint32_t levels[CLT_LEVELS])
{
	scsp_cd_level_t level;
	const uint16_t from = cpu_frt_count_get();

	scsp_cd_level_get(&level);
	_get_ticks = (uint16_t)(cpu_frt_count_get() - from);

	levels[0] = level.left;
	levels[1] = level.right;
	for (uint32_t i = 0; i < CLT_BANDS; i++) {
		levels[2 + i] = level.bands[i];
	}
}
#else
static void
_start(void)
{
	_borrowed_kept = true;
}

static void
_read(uint32_t levels[CLT_LEVELS])
{
	for (uint32_t i = 0; i < CLT_LEVELS; i++) {
		levels[i] = 0;
	}
}
#endif

static void
_track_measure(uint32_t track)
{
	cd_block_cdda_play(CLT_TRACK_FIRST + track, CLT_TRACK_FIRST + track, 0);
	vdp2_tvmd_vblank_in_next_wait(CLT_SETTLE_FIELDS);

	for (uint32_t i = 0; i < CLT_LEVELS; i++) {
		_found[track][i] = (found_t){ .least = UINT32_MAX, .most = 0, .sum = 0 };
	}
	for (uint32_t field = 0; field < CLT_READ_FIELDS; field++) {
		uint32_t levels[CLT_LEVELS];

		vdp2_tvmd_vblank_in_next_wait(1);
		_read(levels);
		for (uint32_t i = 0; i < CLT_LEVELS; i++) {
			found_t * const found = &_found[track][i];

			found->least = (levels[i] < found->least) ? levels[i] : found->least;
			found->most = (levels[i] > found->most) ? levels[i] : found->most;
			found->sum += levels[i];
		}
	}
}

static void
_page(void)
{
	static const uint16_t freqs[CLT_TRACKS] = { CLT_FREQ_0, CLT_FREQ_1, CLT_FREQ_2, CLT_FREQ_3, CLT_FREQ_4 };

	dbgio_printf("\x1b[2J\x1b[1;1Hcd_level 0.1.0 (#1005)%s\n", CD_LEVEL_CONTROL ? " CONTROL" : "");
	dbgio_printf("start %ld, %lu us; get %lu us\n\n", (long)_start_error, (unsigned long)((_start_ticks * 8) / 27),
	    (unsigned long)((_get_ticks * 8) / 27));
	for (uint32_t track = 0; track < CLT_TRACKS; track++) {
		dbgio_printf("%4u Hz", freqs[track]);
		for (uint32_t i = 0; i < CLT_LEVELS; i++) {
			dbgio_printf("%s%6lu", (i == 2 || i == 7) ? "\n  " : "",
			    (unsigned long)(_found[track][i].sum / CLT_READ_FIELDS));
		}
		dbgio_printf("\n");
	}
	dbgio_printf("\nleft, right, then the bands at\n%u %u %u %u %u\n%u %u %u %u %u Hz\n", CLT_CENTRE_0, CLT_CENTRE_1,
	    CLT_CENTRE_2, CLT_CENTRE_3, CLT_CENTRE_4, CLT_CENTRE_5, CLT_CENTRE_6, CLT_CENTRE_7, CLT_CENTRE_8, CLT_CENTRE_9);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, BACK_COLOR);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	RECORD[CLT_W_DONE] = 0;
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cd_block_init();
	scsp_sound_init();
	scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_LEFT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_LEFT);
	scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_RIGHT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_RIGHT);
	scsp_sound_sync();
	_start();

	// The control's start takes no time: from a field's start on, both discs play at the same one.
	vdp2_tvmd_vblank_in_next_wait(2);
	for (uint32_t track = 0; track < CLT_TRACKS; track++) {
		_track_measure(track);
	}

	RECORD[CLT_W_START] = (uint32_t)_start_error;
	RECORD[CLT_W_START_TICKS] = _start_ticks;
	RECORD[CLT_W_GET_TICKS] = _get_ticks;
	RECORD[CLT_W_BORROWED] = _borrowed_kept ? 1 : 0;
	for (uint32_t track = 0; track < CLT_TRACKS; track++) {
		for (uint32_t i = 0; i < CLT_LEVELS; i++) {
			const uint32_t at = CLT_W_LEVELS + (((track * CLT_LEVELS) + i) * CLT_LEVEL_WORDS);

			RECORD[at] = _found[track][i].least;
			RECORD[at + 1] = _found[track][i].most;
			RECORD[at + 2] = _found[track][i].sum;
		}
	}
	RECORD[CLT_W_DONE] = CLT_DONE;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	_page();

	while (true) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}
