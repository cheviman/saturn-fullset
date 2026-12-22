/**
 *    Name:         main.c
 *    Description:  libbcl's LZ4 decoder on the SH-2 (#950): lz4_cases.h's blocks against LZ4_decompress_safe() run
 *                  beside it, and, built with a corpus, the cycles both take over the same streams into high work RAM,
 *                  VDP1 VRAM and VDP2 VRAM. Prints through stdout (the master's SCI), which sdk/tests/unpack.py checks.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The reference is lz4/lz4.c as libbcl built it until #950, with lz4_copy.h's copies (#942): its best measured
 *    configuration. The timed windows are the master's FRT with the cache purged before each, the SCU's interrupts
 *    masked and the display off; the candidates take turns at being first (CLAUDE.md's measurement method).
 */

#include <assert.h>
#include <janus.h>
#include <bcl.h>
#include <crc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lz4/lz4.h"
#include "lz4_cases.h"

#define SEED			950
// Every how many of the grid's cases, a prime past every dimension so that all of them are taken, and the random ones.
#define GRID_STRIDE		1009
#define RANDOM_CASES		2000
#define CONTROL_CASE		1000

#ifdef UNPACK_CORPUS
// Written by sdk/tests/unpack.py: CORPUS_FILES, and each file's name, size, CRC-8 and LZ4 stream.
#include "corpus_lz4.h"

#define REPS			9
// The FRT's interrupt only, so that its overflow handler counts the wraps of a long window.
#define MASK_FRT_ONLY		14
#define VDP1_OFFSET		0x20000
#define SERVICE_STEP		2048

enum {
	CAND_REFERENCE,
	CAND_OURS,
	CAND_SERVICE,
	CANDS
};

enum {
	DEST_HWRAM,
	DEST_VDP1,
	DEST_VDP2,
	DESTS
};
#endif

static lz4_cases_work_t _work;

static int32_t
_reference(const void *in, void *out, uint32_t in_size, uint32_t out_size)
{
	return LZ4_decompress_safe(in, out, (int)in_size, (int)out_size);
}

static const void *
_input(const uint8_t *in, uint32_t in_size __unused)
{
	return in;
}

static void
_cases(void)
{
	lz4_cases_result_t result;
	const lz4_cases_t cases = {
		&_work, &result, _reference, bcl_lz4_decompress, bcl_lz4_decompress_service, _input
	};
	uint8_t byte;

#ifdef UNPACK_CONTROL
	_work.control_case = CONTROL_CASE;
#endif
	lz4_cases_run(&cases, SEED, GRID_STRIDE, RANDOM_CASES);

	const int null_ok = (_reference(NULL, &byte, 1, 1) < 0 && bcl_lz4_decompress(NULL, &byte, 1, 1) == -1);

	printf("lz4: cases %lu decoded %lu refused %lu differ %lu first %lu past %lu unserviced %lu null %d\n",
	    (unsigned long)result.cases, (unsigned long)result.decoded, (unsigned long)result.refused,
	    (unsigned long)result.differ, (unsigned long)result.first, (unsigned long)result.past,
	    (unsigned long)result.unserviced, null_ok);
}

#ifdef UNPACK_CORPUS
static cpu_perf_t _perf;

static void
_service(void)
{
}

static int32_t
_unpack(uint32_t cand, const corpus_file_t *file, void *out)
{
	switch (cand) {
	case CAND_REFERENCE:
		return _reference(file->stream, out, file->stream_size, file->size);
	case CAND_OURS:
		return bcl_lz4_decompress(file->stream, out, file->stream_size, file->size);
	default:
		return bcl_lz4_decompress_service(file->stream, out, file->stream_size, file->size, _service,
		    SERVICE_STEP);
	}
}

static uint32_t
_timed(uint32_t cand, const corpus_file_t *file, uint8_t *out)
{
	(void)memset(out, 0, file->size);

	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);

	const uint8_t cpu_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_FRT_ONLY);
	cpu_cache_purge();
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);

	const int32_t written = _unpack(cand, file, out);

	cpu_perf_stop(&_perf);
	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	if (written != (int32_t)file->size || crc_calculate(out, file->size) != file->crc) {
		printf("bench: BAD %s candidate %lu\n", file->name, (unsigned long)cand);
	}
	return cpu_perf_ticks_get(&_perf);
}

static void
_bench(void)
{
	uint8_t * const hwram = malloc(CORPUS_SIZE_MAX);

	assert(hwram != NULL);
	// The display off, so that VRAM's access timing is the CPU's alone.
	vdp2_tvmd_display_clear();
	vdp2_sync();
	vdp2_sync_wait();
	while (vdp2_tvmd_display()) {
	}

	for (uint32_t f = 0; f < CORPUS_FILES; f++) {
		const corpus_file_t * const file = &corpus[f];

		for (uint32_t d = 0; d < DESTS; d++) {
			uint8_t * const out = (d == DEST_HWRAM) ? hwram :
			    (d == DEST_VDP1) ? (uint8_t *)VDP1_VRAM(VDP1_OFFSET) : (uint8_t *)VDP2_VRAM_ADDR(0, 0);

			for (uint32_t rep = 0; rep < REPS; rep++) {
				uint32_t ticks[CANDS];

				for (uint32_t k = 0; k < CANDS; k++) {
					const uint32_t cand = (rep + k) % CANDS;

					ticks[cand] = _timed(cand, file, out);
				}
				printf("bench %s %lu %lu %lu %lu %lu %lu\n", file->name, (unsigned long)file->size,
				    (unsigned long)d, (unsigned long)rep, (unsigned long)ticks[CAND_REFERENCE],
				    (unsigned long)ticks[CAND_OURS], (unsigned long)ticks[CAND_SERVICE]);
			}
		}
	}
	free(hwram);
}
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	_cases();
#ifdef UNPACK_CORPUS
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();
	_bench();
#endif
	printf("unpack: done\n");
	// main must not return: the program would exit to the BIOS.
	for (;;) {
	}
}
