/**
 *    Name:         dma_vblank.c
 *    Description:  When does an SCU DMA level armed with the V-blank-in start factor start? (#814) An indirect table
 *                  as the frame's (libjanus's vdp_frame.c: 288 bytes of registers and two rotation tables of 60H) goes
 *                  to VDP2 VRAM from each level. The CPU watches with every interrupt masked: the ticks of the V blank
 *                  in TVSTAT and in IST, of the level's operation in DSTA and of its end in IST. Then with the
 *                  interrupts open: the V-blank-in handler's tick, what DSTA said in it, and the end handler's; and
 *                  how many of four V blanks a level armed once served. The control is the same level with the factor
 *                  of its enable bit, never set: it must not start.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "probe.h"

#ifndef CONTROL
#define CONTROL			0
#endif

#define SCU_ADDRESS(a)		((uint32_t)(a) & SCU_DMA_ADDRESS_MASK)
// The frame's table: the registers' 288 bytes and 60H of each rotation table (vdp_frame.c).
#define ENTRY_COUNT		3
#define REGS_BYTES		288
#define ROTATION_BYTES		0x60
#define TOTAL_BYTES		(REGS_BYTES + (2 * ROTATION_BYTES))
#define TOTAL_LONGS		(TOTAL_BYTES / 4)
// VDP2 VRAM bank A0, which neither dbgio nor the back colour uses.
#define TARGET			VDP2_VRAM_ADDR(0, 0x8000)
#define TARGET_GUARD		0xA5A5A5A5UL
// The FRT counts from the blank-out, 1/8 of the CPU's clock: a field is 55,900 ticks, so it doesn't wrap by the end
// of the blank after it, and a level that hasn't ended by then never started.
#define WATCH_TICKS		60000
#define NOT_SEEN		0xFFFFU
#define FIELDS			4
#define ALL_MASKED		15

static scu_dma_xfer_t _table[ENTRY_COUNT] __aligned(64);
static uint32_t _source[TOTAL_LONGS] __aligned(32);

// What the CPU saw first, in ticks from the blank-out.
typedef struct watch {
	uint16_t tvstat;
	uint16_t ist_vblank;
	uint16_t busy_first;
	uint16_t busy_last;
	uint16_t ist_end;
	uint32_t reads;
} watch_t;

static volatile uint16_t _vblank_ticks;
static volatile uint32_t _vblank_dsta;
static volatile uint32_t _vblanks;
static volatile uint16_t _end_ticks;
static volatile uint32_t _ends;

static const uint32_t _busy[SCU_DMA_LEVEL_COUNT] = {
	SCU_DMA_DSTA_LEVEL0_BUSY, SCU_DMA_DSTA_LEVEL1_BUSY, SCU_DMA_DSTA_LEVEL2_BUSY
};
static const uint32_t _ist_end[SCU_DMA_LEVEL_COUNT] = {
	SCU_IC_IST_LEVEL_0_DMA_END, SCU_IC_IST_LEVEL_1_DMA_END, SCU_IC_IST_LEVEL_2_DMA_END
};
static const uint32_t _end_masks[SCU_DMA_LEVEL_COUNT] = {
	SCU_IC_MASK_LEVEL_0_DMA_END, SCU_IC_MASK_LEVEL_1_DMA_END, SCU_IC_MASK_LEVEL_2_DMA_END
};
static const uint8_t _end_vectors[SCU_DMA_LEVEL_COUNT] = {
	SCU_IC_INTERRUPT_LEVEL_0_DMA_END, SCU_IC_INTERRUPT_LEVEL_1_DMA_END, SCU_IC_INTERRUPT_LEVEL_2_DMA_END
};

static void
_vblank_handler(void)
{
	const uint16_t now = cpu_frt_count_get();

	if (_vblanks == 0) {
		_vblank_ticks = now;
		_vblank_dsta = scu_dma_status_get();
	}
	_vblanks++;
}

static void
_end_handler(void)
{
	if (_ends == 0) {
		_end_ticks = cpu_frt_count_get();
	}
	_ends++;
}

static void
_target_clear(void)
{
	volatile uint32_t * const target = (volatile uint32_t *)TARGET;

	for (uint32_t i = 0; i < TOTAL_LONGS; i++) {
		target[i] = TARGET_GUARD;
	}
}

static uint32_t
_target_count(void)
{
	const volatile uint32_t * const target = (const volatile uint32_t *)TARGET;
	uint32_t count = 0;

	for (uint32_t i = 0; i < TOTAL_LONGS; i++) {
		count += (target[i] == _source[i]) ? 1 : 0;
	}

	return count;
}

static void
_level_arm(scu_dma_level_t level, scu_dma_start_factor_t factor)
{
	const scu_dma_level_cfg_t cfg = {
		.space = SCU_DMA_SPACE_BUS_CPU,
		.mode = SCU_DMA_MODE_INDIRECT,
		.stride = SCU_DMA_STRIDE_2_BYTES,
		.update = SCU_DMA_UPDATE_NONE,
		.xfer.indirect = _table
	};
	scu_dma_handle_t handle;

	scu_dma_config_buffer(&handle, &cfg);
	scu_dma_config_set(level, factor, &handle, NULL);
}

// The level's enable bit, DxEN: scu_dma_config_set sets it for every factor but the enable bit's own, whose start is
// DxGO. The control sets DxEN alone: its level is on, and starts nothing.
static void
_level_enable(scu_dma_level_t level)
{
	volatile uint32_t * const enable = (volatile uint32_t *)SCU(D0EN + (level * (D1R - D0R)));

	*enable = SCU_DMA_DNEN_EN;
}

static void
_blank_out_wait(void)
{
	while (!vdp2_tvmd_vblank_in()) {
	}
	while (vdp2_tvmd_vblank_in()) {
	}
}

static void
_first(uint16_t *seen, uint16_t now, bool happened)
{
	if (happened && (*seen == NOT_SEEN)) {
		*seen = now;
	}
}

static void
_masked_watch(scu_dma_level_t level, scu_dma_start_factor_t factor, watch_t *watch)
{
	volatile scu_ioregs_t * const scu = (volatile scu_ioregs_t *)SCU_IOREG_BASE;
	volatile vdp2_ioregs_t * const vdp2 = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;
	const uint8_t mask = cpu_intc_mask_get();

	*watch = (watch_t){ NOT_SEEN, NOT_SEEN, NOT_SEEN, NOT_SEEN, NOT_SEEN, 0 };
	_target_clear();
	cpu_intc_mask_set(ALL_MASKED);
	_blank_out_wait();
	cpu_frt_count_set(0);
	_level_arm(level, factor);
	// The bits of this field's blank and of the level's last end, out: written while no interrupt can be lost
	_level_enable(level);
	scu->ist = ~(SCU_IC_IST_VBLANK_IN | _ist_end[level]);

	uint16_t now = 0;

	while (now < WATCH_TICKS) {
		const uint32_t ist = scu->ist;
		const uint32_t dsta = scu->dsta;
		const uint16_t tvstat = vdp2->tvstat;
		const bool busy = (dsta & _busy[level]) != 0;

		now = cpu_frt_count_get();
		_first(&watch->tvstat, now, (tvstat & 0x0008) != 0);
		_first(&watch->ist_vblank, now, (ist & SCU_IC_IST_VBLANK_IN) != 0);
		_first(&watch->busy_first, now, busy);
		_first(&watch->ist_end, now, (ist & _ist_end[level]) != 0);
		if (busy) {
			watch->busy_last = now;
		}
		watch->reads++;
	}
	scu_dma_level_stop(level);
	scu->ist = ~(SCU_IC_IST_VBLANK_IN | _ist_end[level]);
	cpu_intc_mask_set(mask);
}

// The interrupts open, armed once, FIELDS V blanks. What the first one gave, and how many times the level ended.
static void
_open_watch(scu_dma_level_t level, scu_dma_start_factor_t factor)
{
	const scu_ic_ihr_t vblank = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_IN);
	const scu_ic_ihr_t end = scu_ic_ihr_get(_end_vectors[level]);
	const uint32_t scu_mask = scu_ic_mask_get();

	_vblanks = 0;
	_ends = 0;
	_blank_out_wait();
	cpu_frt_count_set(0);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, _vblank_handler);
	scu_ic_ihr_set(_end_vectors[level], _end_handler);
	scu_ic_mask_chg(SCU_IC_MASK_ALL & ~(SCU_IC_MASK_VBLANK_IN | _end_masks[level]), SCU_IC_MASK_NONE);
	_level_arm(level, factor);
	_level_enable(level);
	for (uint32_t i = 0; i < FIELDS; i++) {
		_blank_out_wait();
	}
	scu_dma_level_stop(level);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, vblank);
	scu_ic_ihr_set(_end_vectors[level], end);
	scu_ic_mask_set(scu_mask);
}

static int32_t
_since(uint16_t ticks, uint16_t from)
{
	return (ticks == NOT_SEEN) ? -1 : ((int32_t)ticks - (int32_t)from);
}

static bool
_level_probe(scu_dma_level_t level)
{
	const scu_dma_start_factor_t factor = CONTROL ? SCU_DMA_START_FACTOR_ENABLE : SCU_DMA_START_FACTOR_VBLANK_IN;
	watch_t watch;

	_masked_watch(level, factor, &watch);
	const uint32_t copied = _target_count();

	probe_line("level %lu blank at %u, ticks after it:", level, (unsigned)watch.tvstat);
	probe_line(" ist %ld dma %ld to %ld end %ld", _since(watch.ist_vblank, watch.tvstat),
	    _since(watch.busy_first, watch.tvstat), _since(watch.busy_last, watch.tvstat),
	    _since(watch.ist_end, watch.tvstat));
	probe_line(" copied %lu of %u, a read each %lu", copied, (unsigned)TOTAL_LONGS, WATCH_TICKS / watch.reads);
	probe_show();

	_open_watch(level, factor);
	probe_line(" handler %u dsta %08lX", (unsigned)_vblank_ticks, _vblank_dsta);
	probe_line(" end handler %ld ends %lu of %lu", (_ends == 0) ? -1L : _since(_end_ticks, _vblank_ticks), _ends,
	    _vblanks);
	probe_show();

	return (watch.tvstat != NOT_SEEN) && (watch.ist_vblank != NOT_SEEN) && (_vblanks == FIELDS);
}

int
main(void)
{
	probe_begin("dma_vblank 0.1.0 (#814)");
	cpu_frt_init(PROBE_FRT_DIV);

	uint32_t offset = 0;
	static const uint16_t bytes[ENTRY_COUNT] = { REGS_BYTES, ROTATION_BYTES, ROTATION_BYTES };

	for (uint32_t i = 0; i < TOTAL_LONGS; i++) {
		_source[i] = 0x43210000UL + i;
	}
	for (uint32_t i = 0; i < ENTRY_COUNT; i++) {
		_table[i].len = bytes[i];
		_table[i].dst = SCU_ADDRESS(TARGET + offset);
		_table[i].src = SCU_ADDRESS(&_source[offset / 4]);
		offset += bytes[i];
	}
	_table[ENTRY_COUNT - 1].src |= SCU_DMA_INDIRECT_TABLE_END;
	cpu_cache_purge();

	bool ok = true;

	for (scu_dma_level_t level = 0; level < SCU_DMA_LEVEL_COUNT; level++) {
		ok = _level_probe(level) && ok;
	}

	// The control: the factor of the enable bit and DxGO never written. Nothing may start.
	watch_t watch;

	_masked_watch(0, SCU_DMA_START_FACTOR_ENABLE, &watch);
	const uint32_t copied = _target_count();

	probe_line("control: dma %ld end %ld copied %lu", _since(watch.busy_first, 0), _since(watch.ist_end, 0), copied);
	probe_end(ok && (watch.busy_first == NOT_SEEN) && (watch.ist_end == NOT_SEEN) && (copied == 0));
}

void
user_init(void)
{
	probe_video_init();
}
