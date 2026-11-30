/**
 *    Name:         main.c
 *    Description:  The video disc (#50): decodes each H.264 baseline clip of the disc whole on the master SH-2 with
 *                  h264bsd (Android's decoder, Apache 2.0), times each frame with the FRT (cpu_perf) with nothing else
 *                  running, and leaves the times, the hash of every frame, the heap and the stack in VDP2 VRAM for
 *                  sdk/tests/video.py, and on the screen for a console. It shows no picture: a frame's colours would
 *                  still be to convert and its pixels to copy, which the times don't count.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "h264bsd_decoder.h"

#include "alloc.h"
#include "video_test.h"
// Written by video.py: CLIPS, and each clip's name, path, frames a second and the hash of ffmpeg's frames.
#include "clips.h"

#define TITLE		"video 0.1.0 (#50): H.264 (h264bsd)"

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, VIDEO_RECORD_OFFSET))
// The back screen's colour word, the last word of bank B1 (tests/jobs's BACK_VRAM).
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

_Static_assert(CLIPS <= VIDEO_CLIPS_MAX, "the record has room for every clip");

// The FRT's interrupt only (tests/compress's _quiet_begin).
#define MASK_FRT_ONLY	14

// What h264bsdInit returns when it worked (HANTRO_OK, of h264bsd_util.h, which declares an abs of its own over
// Janus's macro).
#define H264BSD_INIT_OK	0

// What the stack is filled with, and what is left alone at its two ends (tests/codecs/run_sh2.c).
#define STACK_FILL	0x5AC0DEC5UL
#define STACK_KEEP_END	256
#define STACK_KEEP_TOP	128

// The screen's rows: the first clip's, three a clip, and the notes'.
#define CLIP_ROW	3
#define CLIP_ROWS	3
#define NOTES_ROW	26
#define US_MS		1000
#define US_SECOND	1000000
#define BYTES_A_KB	1024
#define PERCENT		100

static cpu_perf_t _perf;

static void
_time_begin(void)
{
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
}

static uint32_t
_time_end(void)
{
	cpu_perf_stop(&_perf);
	return cpu_perf_ticks_get(&_perf);
}

static inline uintptr_t
_stack_pointer_get(void)
{
	uintptr_t sp;

	__asm__ volatile ("mov r15, %0" : "=r" (sp));
	return sp;
}

static uint32_t *
_stack_fill_begin(void)
{
	uint8_t * const end = cpu_dual_master_stack_end_get();

	return (uint32_t *)(void *)(end + STACK_KEEP_END);
}

static void __attribute__((noinline))
_stack_fill(void)
{
	volatile uint32_t * const end = (uint32_t *)((_stack_pointer_get() - STACK_KEEP_TOP) & ~(uintptr_t)3);

	for (volatile uint32_t *p = _stack_fill_begin(); p < end; p++) {
		*p = STACK_FILL;
	}
}

static uint32_t __attribute__((noinline))
_stack_reach(uintptr_t from)
{
	const volatile uint32_t *p = _stack_fill_begin();

	while ((uintptr_t)p < from && *p == STACK_FILL) {
		p++;
	}
	return from - (uintptr_t)p;
}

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

static void
_clip_run(uint8_t *data, uint32_t size, volatile uint32_t *words)
{
	uint32_t hash = VIDEO_FNV_OFFSET;
	uint32_t frames = 0;
	uint32_t start = 0;
	uint32_t decode = 0;
	uint32_t longest = 0;
	uint32_t frame_ticks = 0;
	uint32_t failed = 0;

	codecs_alloc_peak_clear();
	const uintptr_t sp = _stack_pointer_get();
	_stack_fill();

	const uint32_t scu_mask = scu_ic_mask_get();
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	const uint8_t cpu_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(MASK_FRT_ONLY);

	_time_begin();
	storage_t * const storage = h264bsdAlloc();
	failed = (storage == NULL || h264bsdInit(storage, 1) != H264BSD_INIT_OK) ? 1 : 0;
	frame_ticks = _time_end();

	while (failed == 0 && size != 0) {
		uint32_t used = 0;

		// Each call takes one unit of the stream: headers, or a slice. Its time goes to the frame it ends.
		_time_begin();
		const uint32_t result = h264bsdDecode(storage, data, size, 0, (u32 *)&used);
		u32 picture_id, is_idr, errors;
		const uint8_t * const picture = (result == H264BSD_PIC_RDY) ?
		    h264bsdNextOutputPicture(storage, &picture_id, &is_idr, &errors) : NULL;
		frame_ticks += _time_end();

		if (result >= H264BSD_ERROR) {
			failed = 1;
			break;
		}
		data += used;
		size -= used;

		if (result == H264BSD_PIC_RDY) {
			if (picture == NULL || errors != 0) {
				failed = 1;
				break;
			}
			if (frames == 0) {
				start = frame_ticks;
				words[VIDEO_C_WIDTH] = h264bsdPicWidth(storage) * 16;
				words[VIDEO_C_HEIGHT] = h264bsdPicHeight(storage) * 16;
			} else {
				decode += frame_ticks;
				if (frame_ticks > longest) {
					longest = frame_ticks;
				}
			}
			frame_ticks = 0;
			frames++;

			const uint32_t bytes = words[VIDEO_C_WIDTH] * words[VIDEO_C_HEIGHT] * 3 / 2;
			for (uint32_t i = 0; i < bytes; i++) {
				hash = (hash ^ picture[i]) * VIDEO_FNV_PRIME;
			}
		}
	}

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	words[VIDEO_C_STACK] = _stack_reach(sp);
	words[VIDEO_C_HEAP] = codecs_alloc_peak_get();
	if (storage != NULL) {
		h264bsdShutdown(storage);
		h264bsdFree(storage);
	}
	words[VIDEO_C_FRAMES] = frames;
	words[VIDEO_C_HASH] = hash;
	words[VIDEO_C_START] = start;
	words[VIDEO_C_DECODE] = decode;
	words[VIDEO_C_LONGEST] = longest;
	words[VIDEO_C_OK] = (failed == 0 && frames > 1) ? 1 : 0;
}

// A count of ticks in microseconds, by cpu_perf's own conversion, whose counter is read from memory.
static uint32_t
_us(uint32_t ticks)
{
	((volatile cpu_perf_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_perf))->ticks = ticks;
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
		volatile uint32_t * const w = &RECORD[VIDEO_W_CLIP + n * VIDEO_CLIP_WORDS];
		const uint32_t row = CLIP_ROW + n * CLIP_ROWS;

		if (w[VIDEO_C_OK] == 0) {
			dbgio_printf("\x1b[%lu;1H%-5s could not be decoded", (unsigned long)row, _clips[n].name);
			continue;
		}

		const uint32_t frame_us = _us(w[VIDEO_C_DECODE]) / (w[VIDEO_C_FRAMES] - 1);

		dbgio_printf("\x1b[%lu;1H%-5s %lux%lu %luHz: %lu.%lu ms/f %lu%%", (unsigned long)row, _clips[n].name,
		    (unsigned long)w[VIDEO_C_WIDTH], (unsigned long)w[VIDEO_C_HEIGHT], (unsigned long)_clips[n].rate,
		    (unsigned long)(frame_us / US_MS), (unsigned long)((frame_us % US_MS) / (US_MS / 10)),
		    (unsigned long)((uint64_t)frame_us * _clips[n].rate * PERCENT / US_SECOND));
		dbgio_printf("\x1b[%lu;1H longest %lu ms, start %lu ms", (unsigned long)(row + 1),
		    (unsigned long)(_us(w[VIDEO_C_LONGEST]) / US_MS), (unsigned long)(_us(w[VIDEO_C_START]) / US_MS));
		dbgio_printf("\x1b[%lu;1H %08lX %s heap %luK", (unsigned long)(row + 2),
		    (unsigned long)w[VIDEO_C_HASH], (w[VIDEO_C_HASH] == _clips[n].hash) ? "= ffmpeg" : "! ffmpeg",
		    (unsigned long)_kb(w[VIDEO_C_HEAP]));
	}
	dbgio_printf("\x1b[%d;1H%%: of one SH-2, decoding alone. complete!", NOTES_ROW);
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
	_time_begin();
	(void)_time_end();

	for (uint32_t i = 0; i < VIDEO_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	for (uint32_t n = 0; n < CLIPS; n++) {
		uint32_t size = 0;
		uint8_t * const data = _clip_read(&_clips[n], &size);

		if (data != NULL) {
			_clip_run(data, size, &RECORD[VIDEO_W_CLIP + n * VIDEO_CLIP_WORDS]);
			free(data);
		}
	}

	RECORD[VIDEO_W_MAGIC] = VIDEO_MAGIC;
	RECORD[VIDEO_W_CLIPS] = CLIPS;
	RECORD[VIDEO_W_CLOCK] = cpu_perf_clock_get();
	RECORD[VIDEO_W_CLOCK_DIV] = _perf.clock_div;
	RECORD[VIDEO_W_DONE] = VIDEO_DONE;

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
