/**
 *    Name:         main.c
 *    Description:  libbcl's packers on the console (#1259): state_make.h's map of 128 KB packed and unpacked by the master
 *                  SH-2, the whole state by the slave, and the map by bcl_lz4_compress(), each timed. The packed bytes stay
 *                  in VDP1 VRAM, where state_pack.py takes them to hold them to the PC's; the rest is said through stdout
 *                  (the master's SCI).
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A time is the FRT's count of the SH-2 that did the work, from a purged cache, with the display on and no interrupt
 *    taken but the timer's.
 */

#include <janus.h>
#include <stdio.h>
#include <string.h>

#include "bcl.h"
#include "state_pack.h"
#include "state_make.h"

// state_pack_test.c's.
#define SEED		1259

// Where each packed block is left, away from the VDP1's first command table. state_pack.py has the same three.
#define WHOLE_OFFSET	0x10000
#define MAP_OFFSET	0x20000
#define LZ4_OFFSET	0x30000

// Only the FRT's interrupt, which counts its wraps.
#define MASK_FRT_ONLY	14

typedef struct {
	const char *name;
	bool whole;
	size_t size;
	bool same;
	uint32_t pack_ticks;
	uint32_t unpack_ticks;
} round_t;

static uint32_t _work[STATE_PACK_WORK_SIZE / 4];
static uint8_t _packed[64 * 1024];
static state_t _state;
static state_t _back;

static uint32_t
_ticks_since(cpu_perf_t *perf)
{
	cpu_perf_stop(perf);
	return cpu_perf_ticks_get(perf);
}

static void
_ticks_start(cpu_perf_t *perf)
{
	cpu_cache_purge();
	cpu_perf_clear(perf);
	cpu_perf_start(perf);
}

// On either SH-2. The purge at its start is also what the slave needs to see what the master wrote.
static void
_round_run(void *arg)
{
	round_t * const round = arg;
	cpu_perf_t perf;

	_ticks_start(&perf);

	state_pack_t *pack = state_pack_write_start(_work, _packed, sizeof _packed);

	state_code(pack, &_state, round->whole);
	round->size = state_pack_end(pack);
	round->pack_ticks = _ticks_since(&perf);

	(void)memset(&_back, 0, sizeof _back);
	_ticks_start(&perf);
	pack = state_pack_read_start(_work, _packed, round->size);
	state_code(pack, &_back, round->whole);

	const size_t size = state_pack_end(pack);

	round->unpack_ticks = _ticks_since(&perf);
	round->same = size != 0 && size == round->size &&
	    memcmp(&_back, &_state, round->whole ? sizeof _state : MAP_BYTES) == 0;
}

static void
_round_end(const round_t *round, uint32_t offset)
{
	// The slave wrote it: what the master has of it in its cache is old.
	cpu_cache_purge();
	(void)memcpy((void *)VDP1_VRAM(offset), _packed, round->size);
	printf("%s: size %lu pack %lu unpack %lu %s\n", round->name, (unsigned long)round->size,
	    (unsigned long)round->pack_ticks, (unsigned long)round->unpack_ticks, round->same ? "same" : "DIFFERENT");
}

static void
_lz4(void)
{
	round_t round = { .name = "lz4", .whole = false };
	cpu_perf_t perf;

	_ticks_start(&perf);

	const int32_t size = bcl_lz4_compress(&_state, _packed, MAP_BYTES, sizeof _packed, _work);

	round.pack_ticks = _ticks_since(&perf);
	round.size = (size > 0) ? (size_t)size : 0;
	(void)memset(&_back, 0, sizeof _back);
	_ticks_start(&perf);

	const int32_t bytes = bcl_lz4_decompress(_packed, &_back, round.size, sizeof _back);

	round.unpack_ticks = _ticks_since(&perf);
	round.same = bytes == MAP_BYTES && memcmp(&_back, &_state, MAP_BYTES) == 0;
	_round_end(&round, LZ4_OFFSET);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 8, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	static round_t whole = { .name = "whole", .whole = true };
	round_t map = { .name = "map", .whole = false };

	vdp2_sync();
	vdp2_sync_wait();

	state_make(&_state, SEED);

	// The FRT's own clock: 8 cycles a count.
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();
	cpu_jobs_init();
	cpu_jobs_perf_set(true);

	const cpu_job_t job = {
		.run = _round_run, .arg = &whole, .arg_size = sizeof whole, .out = &whole, .out_size = sizeof whole,
		.where = CPU_JOB_SLAVE
	};

	cpu_jobs_job_wait(cpu_jobs_post(&job));
	_round_end(&whole, WHOLE_OFFSET);

	const uint8_t mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK_FRT_ONLY);
	_round_run(&map);
	_round_end(&map, MAP_OFFSET);

	// A bit of it changed, in the backup memory say.
	_packed[map.size / 2] ^= 4;
	printf("damaged: %s\n", (state_pack_read_start(_work, _packed, map.size) == NULL) ? "refused" : "TAKEN");

	_lz4();
	cpu_intc_mask_set(mask);
	scu_ic_mask_set(scu_mask);
	printf("state_pack: done\n");
	// main must not return: the program would exit to the BIOS.
	for (;;) {
	}
}
