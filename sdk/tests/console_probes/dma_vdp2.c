/**
 *    Name:         dma_vdp2.c
 *    Description:  Does the SCU's DMA read the VDP2? (#808) VRAM's 64 bytes the console read right on 06-12-2026
 *                  (scu_dma_illegal's v2r-h) are the control; then 8 KB of VRAM, colour RAM and the registers that can
 *                  be read, level 0 direct into work RAM-H by the long word. Each row: the long words that came as the
 *                  CPU reads them, the ones that didn't, and the ticks from the start to the end interrupt.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "probe.h"

#ifndef CONTROL
#define CONTROL			0
#endif

// The biggest copy, in long words.
#define LONGS_MAX		2048
#define LEVEL			0
#define SCU_ADDRESS(a)		((uint32_t)(a) & SCU_DMA_ADDRESS_MASK)
// What a slot holds before its copy: no source long word is this one.
#define GUARD			0xDEADBEEFUL
// 15 ms of /8 ticks: 8 KB took far less in every measured copy, and the FRT doesn't wrap.
#define TIMEOUT_TICKS		50000
// VDP2 VRAM bank A0, which neither dbgio nor the back colour uses.
#define VRAM_SOURCE		VDP2_VRAM_ADDR(0, 0x8000)
// The registers a program may read (VDP2 User's Manual ST-058-R2, the register map): TVMD, EXTEN, TVSTAT, VRSIZE and
// the two counters are the first 0CH bytes. TVSTAT and the counters change by themselves, so what is compared is
// TVMD, EXTEN and VRSIZE.
#define REGISTER_LONGS		3
#define REGISTER_MASKS		{ 0xFFFFFFFFUL, 0x0000FFFFUL, 0x00000000UL }

typedef struct source {
	const char *name;
	uint32_t address;
	uint16_t longs;
	bool registers;
} source_t;

// Colour RAM is read from its second KB: dbgio's colours are in the first one.
static const source_t _sources[] = {
	{ "vram 64B",  VRAM_SOURCE,       16,             false },
	{ "vram 8KB",  VRAM_SOURCE,       LONGS_MAX,      false },
	{ "cram 64B",  VDP2_CRAM(0x400),  16,             false },
	{ "cram 1KB",  VDP2_CRAM(0x400),  256,            false },
	{ "regs 12B",  VDP2(0),           REGISTER_LONGS, true  }
};

#define SOURCE_COUNT		(sizeof(_sources) / sizeof(_sources[0]))

static uint32_t _copy[LONGS_MAX] __aligned(32);
static uint32_t _expected[LONGS_MAX];
static const uint32_t _register_masks[REGISTER_LONGS] = REGISTER_MASKS;
static volatile uint16_t _end_ticks;
static volatile uint32_t _ends;

static void
_end_handler(void)
{
	_end_ticks = cpu_frt_count_get();
	_ends++;
}

static bool
_source_copy(const source_t *source)
{
	volatile uint32_t * const from = (volatile uint32_t *)source->address;
	volatile uint32_t * const to = (volatile uint32_t *)((uint32_t)_copy | CPU_CACHE_THROUGH);

	for (uint32_t i = 0; i < source->longs; i++) {
		if (!source->registers) {
			from[i] = 0x12340000UL + (i * 0x00010001UL);
		}
		to[i] = GUARD;
	}
	for (uint32_t i = 0; i < source->longs; i++) {
		_expected[i] = from[i];
	}
#if CONTROL
	// The CPU's copy no longer says what the memory holds: every row must count it.
	_expected[1] ^= 0x00010000UL;
#endif

	const scu_dma_level_cfg_t cfg = {
		.space = SCU_DMA_SPACE_BUS_B,
		.mode = SCU_DMA_MODE_DIRECT,
		.stride = SCU_DMA_STRIDE_4_BYTES,
		.update = SCU_DMA_UPDATE_NONE,
		.xfer.direct = SCU_DMA_MODE_XFER_INITIALIZER(source->longs * sizeof(uint32_t), SCU_ADDRESS(_copy),
		    SCU_ADDRESS(source->address))
	};
	scu_dma_handle_t handle;

	scu_dma_config_buffer(&handle, &cfg);
	scu_dma_config_set(LEVEL, SCU_DMA_START_FACTOR_ENABLE, &handle, NULL);

	_ends = 0;
	cpu_frt_count_set(0);
	scu_dma_level_fast_start(LEVEL);
	while ((_ends == 0) && (cpu_frt_count_get() < TIMEOUT_TICKS)) {
	}

	const bool came = (_ends != 0);
	uint32_t same = 0;
	uint32_t kept = 0;

	for (uint32_t i = 0; i < source->longs; i++) {
		const uint32_t mask = source->registers ? _register_masks[i] : 0xFFFFFFFFUL;

		same += ((to[i] & mask) == (_expected[i] & mask)) ? 1 : 0;
		kept += (to[i] == GUARD) ? 1 : 0;
	}
	if (!came) {
		scu_dma_level_stop(LEVEL);
	}
	probe_line("%s %s ok %lu bad %lu kept %lu %lut", source->name, came ? "end" : "NO END", same,
	    source->longs - same, kept, came ? (uint32_t)_end_ticks : 0UL);
	if (source->registers) {
		probe_line(" cpu %08lX %08lX %08lX", _expected[0], _expected[1], _expected[2]);
		probe_line(" dma %08lX %08lX %08lX", to[0], to[1], to[2]);
	}
	probe_show();

	return came && (same == source->longs);
}

int
main(void)
{
	probe_begin("dma_vdp2 0.1.0 (#808)");
	cpu_frt_init(PROBE_FRT_DIV);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_LEVEL_0_DMA_END, _end_handler);
	scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_LEVEL_0_DMA_END, SCU_IC_MASK_NONE);

	const bool control = _source_copy(&_sources[0]);

	for (uint32_t i = 1; i < SOURCE_COUNT; i++) {
		(void)_source_copy(&_sources[i]);
	}
	probe_end(control);
}

void
user_init(void)
{
	probe_video_init();
}
