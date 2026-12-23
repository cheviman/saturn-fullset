/**
 *    Name:         main.c
 *    Description:  The codecs disc (#50): reads each clip from the disc, has the decoder this disc links decode it
 *                  whole and time it (run_sh2.c, or run_m68k.c on the SCSP's 68000), writes the times, the samples'
 *                  hash, and the heap and the stack it took to VDP2 VRAM for sdk/tests/audio_codecs.py, and shows them on
 *                  the screen for a console.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     22-12-2026 (0.2.0: the hash reads ok or BAD, for a console's photo, #50)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "codecs_test.h"
#include "run.h"
// Written by audio_codecs.py: CLIPS, and each clip's name, its path on the disc and the hash the host's decoder gave.
#include "clips.h"
#ifdef CODECS_LINKED
// The sound saturn_add_asset's FORMAT qoa links (CMakeLists.txt): the clip with no path.
#include "linked.h"
#endif

#define TITLE		"codecs 0.2.0 (#50): " CODECS_DECODER

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, CODECS_RECORD_OFFSET))
// The back screen's colour word, the last word of bank B1 (tests/jobs's BACK_VRAM).
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

_Static_assert(CLIPS <= CODECS_CLIPS_MAX, "the record has room for every clip");

// The screen's rows: the first clip's, three a clip, and the notes'.
#define CLIP_ROW	3
#define CLIP_ROWS	3
#define NOTES_ROW	25
// 1% of a CPU is this many microseconds in a second of sound.
#define US_PERCENT	10000
#define US_MS		1000

#define BYTES_A_KB	1024

// The time counter's clock and divisor, for the script and for the microseconds on the screen.
static cpu_perf_t _perf;

// The clip's file, whole, in work RAM; NULL when it can't be read.
static uint8_t *
_clip_read(const clip_t *clip, uint32_t *size)
{
	FILE * const f = fopen(clip->path, "rb");
	uint8_t *data = NULL;

	if (f == NULL) {
		return NULL;
	}
	if (fseek(f, 0, SEEK_END) == 0) {
		*size = (uint32_t)ftell(f);
		if (fseek(f, 0, SEEK_SET) == 0) {
			data = malloc(*size);
			if (data != NULL && fread(data, 1, *size, f) != *size) {
				free(data);
				data = NULL;
			}
		}
	}
	fclose(f);
	return data;
}

// A count of ticks in microseconds, by cpu_perf's own conversion.
static uint32_t
_us(uint32_t ticks)
{
	_perf.ticks = ticks;
	cpu_cache_purge();
	return cpu_perf_us_get(&_perf);
}

static uint32_t
_kb(uint32_t bytes)
{
	return (bytes + BYTES_A_KB - 1) / BYTES_A_KB;
}

static void
_show(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" TITLE);
	for (uint32_t n = 0; n < CLIPS; n++) {
		volatile uint32_t * const w = &RECORD[CODECS_W_CLIP + n * CODECS_CLIP_WORDS];
		const uint32_t row = CLIP_ROW + n * CLIP_ROWS;
		const uint32_t rate = w[CODECS_C_RATE];
		// What the time of the rest decoded: the whole clip on the 68000, all but the first piece on the SH-2.
		const uint32_t samples = w[CODECS_C_SAMPLES] - ((w[CODECS_C_START] != 0) ? CODECS_PIECE : 0);

		if (w[CODECS_C_OK] == 0) {
			dbgio_printf("\x1b[%lu;1H%-6s could not be decoded", (unsigned long)row, _clips[n].name);
			continue;
		}

		const uint32_t us = (uint32_t)((uint64_t)_us(w[CODECS_C_DECODE]) * rate / samples);

		dbgio_printf("\x1b[%lu;1H%-6s %7lu us/s  %3lu.%lu%%", (unsigned long)row, _clips[n].name, (unsigned long)us,
		    (unsigned long)(us / US_PERCENT), (unsigned long)((us % US_PERCENT) / (US_PERCENT / 10)));
		dbgio_printf("\x1b[%lu;1H %5lu Hz x%lu %08lX %s", (unsigned long)(row + 1), (unsigned long)rate,
		    (unsigned long)w[CODECS_C_CHANNELS], (unsigned long)w[CODECS_C_HASH],
		    (w[CODECS_C_HASH] == _clips[n].hash) ? "ok" : "BAD");
		dbgio_printf("\x1b[%lu;1H start %lu piece %lu heap %luK stk %luK", (unsigned long)(row + 2),
		    (unsigned long)(_us(w[CODECS_C_START]) / US_MS), (unsigned long)_us(w[CODECS_C_PIECE]),
		    (unsigned long)_kb(w[CODECS_C_HEAP]), (unsigned long)_kb(w[CODECS_C_STACK]));
	}
	dbgio_printf("\x1b[%d;1Hus/s: for a second of sound; start: ms", NOTES_ROW);
	dbgio_printf("\x1b[%d;1Hpiece: the longest %d samples, in us", NOTES_ROW + 1, CODECS_PIECE);
	dbgio_printf("\x1b[%d;1Hok: the PC's samples    complete!", NOTES_ROW + 2);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	cpu_perf_init();
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
	cpu_perf_stop(&_perf);

	codecs_run_init();
	for (uint32_t i = 0; i < CODECS_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	for (uint32_t n = 0; n < CLIPS; n++) {
		volatile uint32_t * const words = &RECORD[CODECS_W_CLIP + n * CODECS_CLIP_WORDS];
		uint32_t size = 0;

#ifdef CODECS_LINKED
		if (_clips[n].path == NULL) {
			codecs_run(linked, LINKED_SIZE, words);
			continue;
		}
#endif
		uint8_t * const data = _clip_read(&_clips[n], &size);

		if (data != NULL) {
			codecs_run(data, size, words);
			free(data);
		}
	}

	RECORD[CODECS_W_MAGIC] = CODECS_MAGIC;
	RECORD[CODECS_W_CLIPS] = CLIPS;
	RECORD[CODECS_W_CLOCK] = cpu_perf_clock_get();
	RECORD[CODECS_W_CLOCK_DIV] = _perf.clock_div;
	RECORD[CODECS_W_DONE] = CODECS_DONE;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	_show();
	dbgio_flush();
	vdp2_sync();

	while (true) {
		vdp2_sync_wait();
		vdp2_sync();
	}
}
