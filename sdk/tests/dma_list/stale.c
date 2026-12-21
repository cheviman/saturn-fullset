/**
 *    Name:         stale.c
 *    Description:  A level's end request taken after the level's next transfer has started (#851). On each level,
 *                  200 passes, one a field just after the V-blank-out, so that no V-blank-in comes in a pass: with
 *                  SR's mask at 15, main code copies 16 bytes with scu_dma_config_start, waits for the level
 *                  (scu_dma_level_wait, by DSTA), sees the copy's end request standing in IST, and starts a 2 KB
 *                  copy on the same level with an end callback; then it puts its mask back, which lets the first
 *                  copy's end request in, and waits for the level again. Each pass is wrong if that wait returns
 *                  with DSTA giving the level busy or the copy's last longword not arrived, if the callback runs
 *                  with the level busy, or if it hasn't run exactly once once the level has stopped and its own end
 *                  has had time to be taken. The callback's calls are counted as 0, 1 and 2+, the calls are read
 *                  again a field later for a callback that ran late, IMS is read at the first copy's start, and a
 *                  control loop starts the first copy with the level's end unmasked in IMS, to tell whether IST
 *                  shows the end with the level unmasked in IMS (#863). The raw probe counts how many times the
 *                  level's end interrupt is taken for one copy.
 *                  The control, dma_stale_old, links old_scu_dma_stale.c: the level handlers as they were at
 *                  da3bd122, which take every end as the level's.
 *                  sdk/tests/dma_list.py reads what the disc writes to its debug port; built with DMA_LIST_SCREEN
 *                  (dma_stale_screen, dma_stale_old_screen) the lines go on the screen at the end, for a console.
 *    Version:      0.4.1
 *    Created:      17-12-2026
 *    Modified:     21-12-2026 (0.4.1: pending reported, not judged, #863), 21-12-2026 (0.4.0: the raw end probe, #863), 21-12-2026 (0.3.0: the callback's calls as 0, 1 and 2+, again a field later, IMS at the first copy's start, and an IST control with the level's end unmasked in IMS, #863; 0.2.0: the screen build, #863), 17-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include "check.h"

#if defined(DMA_STALE_OLD)
#define DISC_NAME "dma_stale_old"
#else
#define DISC_NAME "dma_stale"
#endif

/* The passes of each level */
#define STALE_PASSES (200)
/* The control's passes on each level: the first copy with its end unmasked in IMS (#863) */
#define STALE_CONTROL_PASSES (20)
/* The first copy: short, so that it ends well inside the pass */
#define FIRST_BYTES (16)
#define FIRST_DST VDP2_VRAM_ADDR(2, 0x01000)
/* The second copy: 2 KB, under the 4 KB levels 1 and 2 copy at most (scu_dma_config_buffer's note), long enough to
 * still run when the first copy's end request is taken (16 KB took 5 lines on the native, s10-dma's notes) */
#define LONG_BYTES (0x800)
#define LONG_LONGS (LONG_BYTES / 4)
#define LONG_DST VDP2_VRAM_ADDR(2, 0x00000)
#define LONG_LAST (*(volatile uint32_t *)(LONG_DST + LONG_BYTES - 4))
/* Reads of IST while the first copy's end request rises, at most: a few instructions take it on the native */
#define PENDING_TRIES (0x1000)
/* Passes of an empty loop after the level has stopped, for its end request to be taken: the handler is a few dozen
 * instructions */
#define SETTLE_TRIES (0x400)

static uint32_t _src[LONG_LONGS] __aligned(16);
static uint32_t _first_src[FIRST_BYTES / 4] __aligned(16);

/* The level of the pass, and what the second copy's end callback saw */
static volatile scu_dma_level_t _level;
static volatile uint32_t _calls;
static volatile uint32_t _calls_busy;

/* IST's end bit of each level */
static const uint32_t _ist_end[SCU_DMA_LEVEL_COUNT] = {
	SCU_IC_IST_LEVEL_0_DMA_END,
	SCU_IC_IST_LEVEL_1_DMA_END,
	SCU_IC_IST_LEVEL_2_DMA_END
};

/* IMS's end bit of each level */
static const uint32_t _ims_end[SCU_DMA_LEVEL_COUNT] = {
	SCU_IC_MASK_LEVEL_0_DMA_END,
	SCU_IC_MASK_LEVEL_1_DMA_END,
	SCU_IC_MASK_LEVEL_2_DMA_END
};

/* The raw probe's passes on each level and SR state (0.4.0, #863) */
#define RAW_PASSES (20)

/* The end interrupt's vector of each level */
static const scu_ic_interrupt_t _end_vector[SCU_DMA_LEVEL_COUNT] = {
	SCU_IC_INTERRUPT_LEVEL_0_DMA_END,
	SCU_IC_INTERRUPT_LEVEL_1_DMA_END,
	SCU_IC_INTERRUPT_LEVEL_2_DMA_END
};

/* Janus's handler of the level under the probe, which the test's own calls after counting */
static scu_ic_ihr_t _raw_janus;
static volatile uint32_t _raw_entries;
static volatile uint32_t _raw_busy;

static void
_end(void *work __unused)
{
	_calls++;

	if (scu_dma_level_busy(_level) != 0) {
		_calls_busy++;
	}
}

/* A copy's handle, as scu_dma_transfer makes it */
static void
_handle_make(scu_dma_handle_t *handle, void *dst, const void *src, size_t len)
{
	handle->dnr = CPU_CACHE_THROUGH | (uintptr_t)src;
	handle->dnw = (uintptr_t)dst;
	handle->dnc = len;
	handle->dnad = SCU_DMA_DNAD_RA | scu_dma_write_stride_get((uintptr_t)dst);
	handle->dnmd = SCU_DMA_DNMD_RUP | SCU_DMA_DNMD_WUP;
}

/* The test's end handler: counts the delivery and whether DSTA still shows the level busy, then calls Janus's, so
 * Janus's flags and the V-blank-in's own transfers go on as before */
static void
_raw_handler(void)
{
	_raw_entries++;

	if (scu_dma_level_busy(_level) != 0) {
		_raw_busy++;
	}

	_raw_janus();
}

static void
_stale(scu_dma_level_t level, const char *name)
{
	scu_dma_handle_t first;
	scu_dma_handle_t second;

	_handle_make(&first, (void *)FIRST_DST, _first_src, FIRST_BYTES);
	_handle_make(&second, (void *)LONG_DST, _src, LONG_BYTES);

	uint32_t pending = 0;
	uint32_t wrong = 0;
	uint32_t early = 0;
	uint32_t short_copies = 0;
	uint32_t callback_busy = 0;
	uint32_t calls_zero = 0;
	uint32_t calls_one = 0;
	uint32_t calls_more = 0;
	uint32_t late = 0;
	uint32_t ims_first = 0;

	for (uint32_t pass = 0; pass < STALE_PASSES; pass++) {
		/* Every pass's copy different from the one before, so one that didn't arrive shows */
		for (uint32_t i = 0; i < LONG_LONGS; i++) {
			_src[i] = (pass << 16) | (level << 12) | i;
		}

		vdp2_tvmd_vblank_out_wait();

		_level = level;
		_calls = 0;
		_calls_busy = 0;

		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);

		if (pass == 0) {
			ims_first = scu_ic_mask_get();
		}

		scu_dma_config_start(level, &first, NULL, NULL);
		scu_dma_level_wait(level);

		bool seen = false;

		for (uint32_t i = 0; i < PENDING_TRIES; i++) {
			if ((scu_ic_status_get() & _ist_end[level]) != 0) {
				seen = true;

				break;
			}
		}

		scu_dma_config_start(level, &second, _end, NULL);

		cpu_intc_mask_set(mask);

		scu_dma_level_wait(level);

		const bool busy = (scu_dma_level_busy(level) != 0);
		const bool arrived = (LONG_LAST == _src[LONG_LONGS - 1]);

		while (scu_dma_level_busy(level) != 0) {
		}

		for (uint32_t i = 0; i < SETTLE_TRIES; i++) {
			cpu_instr_nop();
		}

		const uint32_t calls = _calls;
		const uint32_t calls_busy = _calls_busy;

		vdp2_tvmd_vblank_in_next_wait(1);

		/* A callback that the settle loop was too short for shows a field later */
		const uint32_t calls_late = _calls;

		pending += seen ? 1 : 0;
		early += busy ? 1 : 0;
		short_copies += arrived ? 0 : 1;
		callback_busy += (calls_busy != 0) ? 1 : 0;
		calls_zero += (calls == 0) ? 1 : 0;
		calls_one += (calls == 1) ? 1 : 0;
		calls_more += (calls >= 2) ? 1 : 0;
		late += (calls_late != calls) ? 1 : 0;

		if (busy || !arrived || (calls_busy != 0) || (calls != 1)) {
			wrong++;
		}
	}

	_print("info ");
	_print(name);
	_print(" passes ");
	_print_dec(STALE_PASSES);
	_print(" pending ");
	_print_dec(pending);
	_print(" early ");
	_print_dec(early);
	_print(" short ");
	_print_dec(short_copies);
	_print(" callback_busy ");
	_print_dec(callback_busy);
	_print(" callback_not_once ");
	_print_dec(calls_zero + calls_more);
	_print(" calls0 ");
	_print_dec(calls_zero);
	_print(" calls1 ");
	_print_dec(calls_one);
	_print(" calls2 ");
	_print_dec(calls_more);
	_print(" late ");
	_print_dec(late);
	_print(" ims ");
	_print_hex(ims_first, 8);
	_print("\n");

	/* SR at 15 keeps the CPU from taking the end, so unmasking the level in IMS only lets IST show it; a 0
	 * written to IST's bit withdraws it (SCU User's Manual Table 3.8, p. 59) before IMS is put back */
	uint32_t control_seen = 0;

	for (uint32_t pass = 0; pass < STALE_CONTROL_PASSES; pass++) {
		vdp2_tvmd_vblank_out_wait();

		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);

		const scu_ic_mask_t ims = scu_ic_mask_get();

		scu_ic_mask_set(ims & ~_ims_end[level]);

		scu_dma_config_start(level, &first, NULL, NULL);
		scu_dma_level_wait(level);

		for (uint32_t i = 0; i < PENDING_TRIES; i++) {
			if ((scu_ic_status_get() & _ist_end[level]) != 0) {
				control_seen++;

				break;
			}
		}

		scu_ic_status_set((scu_ic_status_reg_t)~_ist_end[level]);
		scu_ic_mask_set(ims);
		cpu_intc_mask_set(mask);
	}

	_print("info ");
	_print(name);
	_print(" control pending ");
	_print_dec(control_seen);
	_print("/");
	_print_dec(STALE_CONTROL_PASSES);
	_print("\n");

	/* pending, the first copy's end seen in IST before the second starts, is shown and not judged: the native shows it
	 * in every pass, the console in none, its held request kept out of IST (US Model 2, 0.3.0 and 0.4.0, 21-12-2026,
	 * 0/600 and control 0/60), while dma_stale_old's wrong 200 on every level shows the race set up there all the same
	 * (chevoz#314) */
	_check(wrong == 0, name, "wrong", wrong);
}

static void
_raw(scu_dma_level_t level)
{
	scu_dma_handle_t copy;
	_handle_make(&copy, (void *)LONG_DST, _src, LONG_BYTES);

	uint32_t split[2][3] = {{0}};
	uint32_t busy = 0;

	_level = level;
	_raw_janus = scu_ic_ihr_get(_end_vector[level]);
	scu_ic_ihr_set(_end_vector[level], _raw_handler);

	for (uint32_t masked = 0; masked < 2; masked++) {
		for (uint32_t pass = 0; pass < RAW_PASSES; pass++) {
			vdp2_tvmd_vblank_out_wait();

			_raw_entries = 0;
			_raw_busy = 0;

			const uint8_t mask = cpu_intc_mask_get();

			if (masked) {
				cpu_intc_mask_set(15);
			}

			scu_dma_config_start(level, &copy, NULL, NULL);
			scu_dma_level_wait(level);

			while (scu_dma_level_busy(level) != 0) {
			}

			cpu_intc_mask_set(mask);

			for (uint32_t i = 0; i < SETTLE_TRIES; i++) {
				cpu_instr_nop();
			}

			const uint32_t entries = _raw_entries;
			split[masked][(entries >= 2) ? 2 : entries]++;
			busy += _raw_busy;
		}
	}

	scu_ic_ihr_set(_end_vector[level], _raw_janus);

	_print("raw L");
	_print_dec(level);
	_print(" u ");
	_print_dec(split[0][0]);
	_print("/");
	_print_dec(split[0][1]);
	_print("/");
	_print_dec(split[0][2]);
	_print(" m ");
	_print_dec(split[1][0]);
	_print("/");
	_print_dec(split[1][1]);
	_print("/");
	_print_dec(split[1][2]);
	_print(" busy ");
	_print_dec(busy);
	_print("\n");
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	/* Whatever Janus's start queued goes out first */
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < (FIRST_BYTES / 4); i++) {
		_first_src[i] = 0xF1F1F100UL | i;
	}

	_print("start " DISC_NAME "\n");

	_stale(0, "stale level 0");
	_stale(1, "stale level 1");
	_stale(2, "stale level 2");

	_raw(0);
	_raw(1);
	_raw(2);

	_print("end ");
	_print_dec(_bad);
	_print("\n");

#if defined(DMA_LIST_SCREEN)
	/* The lines on the screen, after every pass: dbgio starts only now, so its VRAM use can't meet the copies */
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H%s", _screen_text);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
#endif /* DMA_LIST_SCREEN */

	while (true) {
	}

	return 0;
}
