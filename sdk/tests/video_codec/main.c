/**
 *    Name:         main.c
 *    Description:  The video codec disc (#50): decodes each video of the disc with libcodec (codec/video.h) a chunk at
 *                  a time, read before it, and times each frame with the FRT twice, on the master SH-2 alone and
 *                  split between the two, and its copy to the VDP2's bitmap by the CPU and by the SCU's DMA; the
 *                  video shows as it goes. Every frame's hash is checked against the PC's decoder. The figures end on
 *                  the screen, for a photo of a console, and in VDP2 VRAM for sdk/tests/video_codec.py.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <codec/video.h>

#include "video_codec_test.h"
// Written by video_codec.py: CLIPS, and each video's name, path, frames and their hashes.
#include "clips.h"

#define TITLE		"video codec 0.1.0 (#50)"

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, VC_RECORD_OFFSET))
// The back screen's colour word, the last word of bank B1.
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
// The bitmap: VRAM-A, 512x256, and its palette at the start of colour RAM.
#define BITMAP_VRAM	VDP2_VRAM_ADDR(0, 0)
#define BITMAP_WIDTH	512
#define BITMAP_CRAM	VDP2_CRAM_ADDR(0)

_Static_assert(CLIPS <= VC_CLIPS_MAX, "the record has room for every video");

// The FRT's interrupt only, while a frame is timed.
#define MASK_FRT_ONLY	14
#define DMA_LEVEL	0

#define CLIP_ROW	3
// Three lines a clip and a blank one, for a photo of the screen.
#define CLIP_ROWS	4
#define NOTES_ROW	27
#define US_MS		1000
#define US_SECOND	1000000
#define PERCENT		100

static cpu_perf_t _perf;
static codec_video_decoder_t _decoder;
static codec_video_frame_t _frame;

// What the slave is asked for, read uncached: its half_decode purges its cache before it reads the rest.
static volatile uintptr_t _slave_current __uncached;
static volatile uintptr_t _slave_previous __uncached;
static volatile uint32_t _slave_done __uncached;
static volatile int32_t _slave_result __uncached;

static void
_slave_entry(void)
{
	_slave_result = codec_video_half_decode(&_decoder, &_frame, 1, (void *)_slave_current, (void *)_slave_previous);
	_slave_done = 1;
}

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

// A count of ticks in microseconds, by cpu_perf's own conversion, whose counter is read from memory.
static uint32_t
_us(uint32_t ticks)
{
	((volatile cpu_perf_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_perf))->ticks = ticks;
	return cpu_perf_us_get(&_perf);
}

// One frame, its header and both halves: on the master alone, or the bottom half on the slave. The ticks it took,
// or 0 when the decoder refused it.
static uint32_t
_frame_decode(const uint8_t *data, uint32_t size, uint8_t *current, uint8_t *previous, bool split, int32_t *bytes)
{
	const uint32_t scu_mask = scu_ic_mask_get();
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	const uint8_t cpu_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(MASK_FRT_ONLY);

	int32_t result = 0;

	_time_begin();
	*bytes = codec_video_frame_begin(&_decoder, data, size, &_frame);
	if (*bytes != CODEC_VIDEO_ERROR) {
		if (split) {
			_slave_current = (uintptr_t)current;
			_slave_previous = (uintptr_t)previous;
			_slave_done = 0;
			cpu_dual_slave_notify();
			result = codec_video_half_decode(&_decoder, &_frame, 0, current, previous);
			while (_slave_done == 0) {
			}
			result |= _slave_result;
		} else {
			result = codec_video_half_decode(&_decoder, &_frame, 0, current, previous);
			result |= codec_video_half_decode(&_decoder, &_frame, 1, current, previous);
		}
	}
	const uint32_t ticks = _time_end();

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	return (*bytes != CODEC_VIDEO_ERROR && result == 0) ? ticks : 0;
}

// The frame into the bitmap, row by row: by the CPU, or by the SCU's DMA.
static uint32_t
_frame_copy(const uint8_t *frame, uint32_t width, uint32_t height, uint32_t pixel, bool dma)
{
	const uint32_t row = width * pixel;
	const uint32_t stride = BITMAP_WIDTH * pixel;

	_time_begin();
	for (uint32_t y = 0; y < height; y++) {
		if (dma) {
			scu_dma_transfer(DMA_LEVEL, (void *)(BITMAP_VRAM + y * stride), frame + y * row, row);
			scu_dma_level_wait(DMA_LEVEL);
		} else {
			memcpy((void *)(BITMAP_VRAM + y * stride), frame + y * row, row);
		}
	}
	return _time_end();
}

static uint32_t
_frame_hash(const uint8_t *frame, uint32_t bytes)
{
	uint32_t hash = VC_FNV_OFFSET;

	for (uint32_t i = 0; i < bytes; i++) {
		hash = (hash ^ frame[i]) * VC_FNV_PRIME;
	}
	return hash;
}

// The bitmap screen of the video's format, its cycle patterns in VRAM-A: 2 reads a cycle for 256 colours, 4 for
// 32,768, in each bank the bitmap is in (ST-058-R2 table 3.3); the rest for the CPU. A 256-colour bitmap is in A0
// alone, but A1 takes no CPU access at A0's read timings: a CPU access there takes A0's read (#136, the console).
static void
_screen_set(const codec_video_info_t *info)
{
	const bool rgb = info->format == CODEC_VIDEO_RGB555;
	const vdp2_scrn_bitmap_format_t format = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = rgb ? VDP2_SCRN_CCC_RGB_32768 : VDP2_SCRN_CCC_PALETTE_256,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
		.palette_base = BITMAP_CRAM,
		.bitmap_base = BITMAP_VRAM
	};
	vdp2_vram_cycp_bank_t reads;

	reads.raw = 0;
	reads.t0 = VDP2_VRAM_CYCP_CHPNDR_NBG0;
	reads.t1 = VDP2_VRAM_CYCP_CHPNDR_NBG0;
	reads.t2 = rgb ? VDP2_VRAM_CYCP_CHPNDR_NBG0 : VDP2_VRAM_CYCP_CPU_RW;
	reads.t3 = rgb ? VDP2_VRAM_CYCP_CHPNDR_NBG0 : VDP2_VRAM_CYCP_CPU_RW;
	reads.t4 = reads.t5 = reads.t6 = reads.t7 = VDP2_VRAM_CYCP_CPU_RW;

	vdp2_vram_cycp_bank_t beside = reads;

	beside.t0 = beside.t1 = VDP2_VRAM_CYCP_NO_ACCESS;

	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NONE);
	vdp2_scrn_bitmap_format_set(&format);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 7);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &reads);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, rgb ? &reads : &beside);
	// The display bit with its transparent one (BGON N0TPON): a 256-colour frame's dot 0 is a colour like the rest.
	vdp2_scrn_display_set(VDP2_SCRN_DISP_NBG0);
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_clip_run(const clip_t *clip, volatile uint32_t *words)
{
	static uint8_t header[CODEC_VIDEO_SECTOR] __aligned(4);
	codec_video_info_t info;
	FILE * const f = fopen(clip->path, "rb");
	uint8_t *chunk_data = NULL;
	uint8_t *buffers[2] = { NULL, NULL };

	if (f == NULL || fread(header, 1, sizeof(header), f) != sizeof(header) ||
	    codec_video_info_get(header, sizeof(header), &info) == CODEC_VIDEO_ERROR) {
		goto done;
	}

	const uint32_t pixel = CODEC_VIDEO_PIXEL_SIZE(info.format);
	const uint32_t bytes = CODEC_VIDEO_BUFFER_SIZE(info.width, info.height, info.format);

	chunk_data = malloc(info.sectors_max * CODEC_VIDEO_SECTOR);
	buffers[0] = malloc(bytes);
	buffers[1] = malloc(bytes);
	if (chunk_data == NULL || buffers[0] == NULL || buffers[1] == NULL || info.frames > VC_FRAMES_MAX) {
		goto done;
	}
	memset(buffers[0], 0, bytes);
	memset(buffers[1], 0, bytes);
	codec_video_decoder_init(&_decoder, &info);
	words[VC_C_WIDTH] = info.width;
	words[VC_C_HEIGHT] = info.height;
	words[VC_C_FORMAT] = info.format;
	_screen_set(&info);

	uint32_t sectors = info.first_sectors;
	uint32_t number = 0;

	for (uint32_t c = 0; c < info.chunks; c++) {
		codec_video_chunk_t chunk;
		const uint32_t size = sectors * CODEC_VIDEO_SECTOR;

		if (sectors == 0 || sectors > info.sectors_max || fread(chunk_data, 1, size, f) != size ||
		    codec_video_chunk_get(chunk_data, size, &chunk) == CODEC_VIDEO_ERROR) {
			goto done;
		}
		sectors = chunk.next_sectors;

		uint32_t offset = 0;

		for (uint32_t k = 0; k < chunk.frames; k++, number++) {
			uint8_t * const current = buffers[number & 1];
			uint8_t * const previous = buffers[(number + 1) & 1];
			int32_t used = 0;

			// The same frame both ways: a frame decoded again gives the same frame. The order turns with each frame.
			for (uint32_t turn = 0; turn < 2; turn++) {
				const bool split = ((number + turn) & 1) != 0;
				const uint32_t ticks = _frame_decode(chunk.video + offset, chunk.video_size - offset, current,
				    previous, split, &used);

				if (ticks == 0) {
					goto done;
				}

				const uint32_t sum = split ? VC_C_SPLIT : VC_C_ALONE;

				words[sum] += ticks;
				if (ticks > words[sum + 1]) {
					words[sum + 1] = ticks;
				}
				// The other SH-2 wrote part of the frame: what this one has of it in its cache is old.
				cpu_cache_purge();
			}
			offset += (uint32_t)used;

			if ((_frame.flags & CODEC_VIDEO_FLAG_PALETTE) != 0) {
				memcpy((void *)BITMAP_CRAM, _decoder.palette, sizeof(_decoder.palette));
			}
			for (uint32_t turn = 0; turn < 2; turn++) {
				const bool dma = ((number + turn) & 1) != 0;

				words[dma ? VC_C_COPY_DMA : VC_C_COPY_CPU] += _frame_copy(current, info.width, info.height, pixel, dma);
			}

			const uint32_t hash = _frame_hash(current, bytes);

			words[VC_C_HASHES + number] = hash;
			if (number >= clip->frames || hash != clip->hashes[number]) {
				if (words[VC_C_WRONG] == 0) {
					words[VC_C_FIRST_WRONG] = number;
				}
				words[VC_C_WRONG]++;
			}
			words[VC_C_FRAMES] = number + 1;
		}
	}
	words[VC_C_OK] = (number == clip->frames) ? 1 : 0;

done:
	free(chunk_data);
	free(buffers[0]);
	free(buffers[1]);
	if (f != NULL) {
		fclose(f);
	}
}

// Tenths of a millisecond a frame, from a sum of ticks.
static uint32_t
_tenths(uint32_t ticks, uint32_t frames)
{
	return _us(ticks / ((frames == 0) ? 1 : frames)) / (US_MS / 10);
}

static void
_show(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" TITLE ": ms a frame");
	for (uint32_t n = 0; n < CLIPS; n++) {
		volatile uint32_t * const w = &RECORD[VC_W_CLIP + n * VC_CLIP_WORDS];
		const uint32_t row = CLIP_ROW + n * CLIP_ROWS;
		const uint32_t frames = w[VC_C_FRAMES];
		const uint32_t alone = _tenths(w[VC_C_ALONE], frames);
		const uint32_t split = _tenths(w[VC_C_SPLIT], frames);

		dbgio_printf("\x1b[%lu;1H%-9s %lux%lu %s %lu fr", (unsigned long)row, _clips[n].name,
		    (unsigned long)w[VC_C_WIDTH], (unsigned long)w[VC_C_HEIGHT],
		    (w[VC_C_FORMAT] == CODEC_VIDEO_RGB555) ? "RGB" : "P8 ", (unsigned long)frames);
		dbgio_printf("\x1b[%lu;1H 1cpu %lu.%lu/%lu 2cpu %lu.%lu/%lu", (unsigned long)(row + 1),
		    (unsigned long)(alone / 10), (unsigned long)(alone % 10),
		    (unsigned long)(_us(w[VC_C_ALONE_LONGEST]) / US_MS), (unsigned long)(split / 10),
		    (unsigned long)(split % 10), (unsigned long)(_us(w[VC_C_SPLIT_LONGEST]) / US_MS));

		const uint32_t cpu = _tenths(w[VC_C_COPY_CPU], frames);
		const uint32_t dma = _tenths(w[VC_C_COPY_DMA], frames);
		const uint32_t hash = (frames == 0) ? 0 : w[VC_C_HASHES + frames - 1];

		dbgio_printf("\x1b[%lu;1H copy %lu.%lu dma %lu.%lu %08lX %s", (unsigned long)(row + 2),
		    (unsigned long)(cpu / 10), (unsigned long)(cpu % 10), (unsigned long)(dma / 10),
		    (unsigned long)(dma % 10), (unsigned long)hash,
		    (w[VC_C_OK] == 1 && w[VC_C_WRONG] == 0) ? "=PC" : "!PC");
	}
	dbgio_printf("\x1b[%d;1Hmean/longest. complete!", NOTES_ROW);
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
	cpu_dual_slave_set(_slave_entry);

	for (uint32_t i = 0; i < VC_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	for (uint32_t n = 0; n < CLIPS; n++) {
		_clip_run(&_clips[n], &RECORD[VC_W_CLIP + n * VC_CLIP_WORDS]);
	}

	RECORD[VC_W_MAGIC] = VC_MAGIC;
	RECORD[VC_W_CLIPS] = CLIPS;
	RECORD[VC_W_CLOCK] = cpu_perf_clock_get();
	RECORD[VC_W_CLOCK_DIV] = _perf.clock_div;
	RECORD[VC_W_DONE] = VC_DONE;

	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NONE);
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
