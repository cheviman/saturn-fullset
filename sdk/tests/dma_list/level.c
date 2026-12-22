/**
 *    Name:         level.c
 *    Description:  scu_dma_level_unused_get (#828), and libmic3d's gst_put, which takes the level it gives. A level is
 *                  made busy two ways: started through the library, so its flag says working, and written to its
 *                  registers past the library, its flag idle and DSTA busy. Interrupts are masked throughout, so no
 *                  end interrupt moves a flag while a check reads it. The control, dma_level_old, has the function as
 *                  it was before (old_scu_dma.c): it gave a level whose flag was idle and whose DSTA bits were set,
 *                  and -1 when every level was idle. dma_level_held and dma_level_unmasked (gst_held.c) hold gst_put's
 *                  start over a V-blank-in, which runs the frame's list on level 1: with gst_put's interrupt mask the
 *                  put arrives, without it, the control, it is lost. sdk/tests/dma_list.py reads what the disc writes
 *                  to its debug port.
 *    Version:      0.1.1
 *    Created:      16-12-2026
 *    Modified:     22-12-2026 (0.1.1: the workarea has no z_values, #955);
 *                  16-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>

#include "check.h"

#if defined(DMA_LEVEL_OLD)
#define DISC_NAME "dma_level_old"
#elif defined(DMA_LEVEL_HELD)
#define DISC_NAME "dma_level_held"
#elif defined(DMA_LEVEL_UNMASKED)
#define DISC_NAME "dma_level_unmasked"
#else
#define DISC_NAME "dma_level"
#endif

/* The copy that keeps a level busy while the checks run: 128 KB from work RAM-H into VDP2 VRAM's bank A0, which this
 * program doesn't show. Level 0's byte count has 20 bits (SCU User's Manual p. 42) */
#define BUSY_SRC ((const void *)HWRAM(0x00000))
#define BUSY_DST VDP2_VRAM_ADDR(0, 0x00000)
#define BUSY_BYTES (0x20000)
/* The last longword the copy writes, and what it holds before */
#define BUSY_LAST (*(volatile uint32_t *)(BUSY_DST + BUSY_BYTES - 4))
#define GUARD32 (0xEEEEEEEEUL)

/* gst_put's tables: a small put, and one past the 1000H of a level 1 or 2 count in direct mode (Sega Saturn Technical
 * Bulletin #39) */
#define GST_SMALL 32
#define GST_LONG 600
/* VDP1 VRAM the tables go to: nothing is drawn, so any region does */
#define GST_VRAM VDP1_VRAM(0x40000)

/* Where the held part's frame list goes: VDP2 VRAM's bank A1, apart from the busy copy's */
#define LIST_DST VDP2_VRAM_ADDR(1, 0x00000)

static vdp1_gouraud_table_t _tables[GST_LONG] __aligned(16);

static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;

static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values,
	.screen_points = &_screen_points,
	.sort_singles = &_sort_singles,
	.cmdts = &_cmdts,
	.render_matrices = &_render_matrices,
	.light_matrices = &_light_matrices,
	.colors = &_colors,
	.work = &_work
};

/* The library's flag says working until a wait or the end interrupt */
static void
_busy_start(void)
{
	scu_dma_transfer(0, (void *)BUSY_DST, BUSY_SRC, BUSY_BYTES);
}

/* A level written to its registers, which the library's flags don't know: DSTA alone says it is busy */
static void
_past_library_start(void)
{
	volatile scu_ioregs_t * const regs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

	regs->levels[0].dnr = CPU_CACHE_THROUGH | (uintptr_t)BUSY_SRC;
	regs->levels[0].dnw = BUSY_DST;
	regs->levels[0].dnc = BUSY_BYTES;
	regs->levels[0].dnad = SCU_DMA_DNAD_RA | SCU_DMA_STRIDE_2_BYTES;
	regs->levels[0].dnmd = SCU_DMA_START_FACTOR_ENABLE;
	regs->levels[0].dnen = SCU_DMA_DNEN_EN | SCU_DMA_DNEN_GO;
}

static void
_unused_check(const char *name, uint32_t want)
{
	const uint32_t got = (uint32_t)scu_dma_level_unused_get();

	_check(got == want, name, "got", got);
}

static void __unused
_part_unused(void)
{
	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	_unused_check("level: all idle", 0);

	_busy_start();
	_check(scu_dma_level_busy(0) != 0, "level: 0 running", "dsta", scu_dma_status_get());
	_unused_check("level: 0 running, takes 1", 1);
	scu_dma_transfer_wait(0);
	_unused_check("level: 0 ended, takes 0", 0);

	_past_library_start();
	_check(scu_dma_level_busy(0) != 0, "level: 0 running past the library", "dsta", scu_dma_status_get());
	_unused_check("level: 0 past the library, takes 1", 1);
	while (scu_dma_level_busy(0) != 0) {
	}

	/* All three levels armed on a start factor that never comes, the sound request (no sound program runs): their
	 * flags say working. Level 2 first: scu_dma_config_set waits for level 1 before it */
	const scu_dma_handle_t handle = {
		.dnr = CPU_CACHE_THROUGH | (uintptr_t)BUSY_SRC,
		.dnw = BUSY_DST,
		.dnc = 4,
		.dnad = SCU_DMA_DNAD_RA | SCU_DMA_STRIDE_2_BYTES,
		.dnmd = 0
	};
	scu_dma_config_set(2, SCU_DMA_START_FACTOR_SOUND_REQ, &handle, NULL);
	scu_dma_config_set(1, SCU_DMA_START_FACTOR_SOUND_REQ, &handle, NULL);
	scu_dma_config_set(0, SCU_DMA_START_FACTOR_SOUND_REQ, &handle, NULL);
	_unused_check("level: all used", (uint32_t)-1);
	scu_dma_stop();
	_unused_check("level: all stopped, takes 0", 0);

	cpu_intc_mask_set(sr_mask);
}

/* VDP1 VRAM is read a longword at a time: the tables' longwords, count of them */
static bool
_tables_arrived(uint32_t count)
{
	const volatile uint32_t * const vram = (const volatile uint32_t *)GST_VRAM;
	const uint32_t * const source = (const uint32_t *)_tables;

	for (uint32_t i = 0; i < (count * sizeof(vdp1_gouraud_table_t)) / sizeof(uint32_t); i++) {
		if (vram[i] != source[i]) {
			return false;
		}
	}

	return true;
}

static void
_tables_clear(uint32_t count)
{
	volatile uint32_t * const vram = (volatile uint32_t *)GST_VRAM;

	for (uint32_t i = 0; i < (count * sizeof(vdp1_gouraud_table_t)) / sizeof(uint32_t); i++) {
		vram[i] = 0;
	}
}

/* A table's colours tell where it is from, so one that didn't arrive shows */
static void
_gst_setup(void)
{
	for (uint32_t i = 0; i < GST_LONG; i++) {
		for (uint32_t j = 0; j < 4; j++) {
			_tables[i].colors[j].raw = (uint16_t)((i << 2) + j + 1);
		}
	}

	mic3d_init(&_workarea);
	gst_set(GST_VRAM);
}

static void __unused
_part_gst(void)
{
	_gst_setup();

	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	/* While level 0 runs, gst_put takes another level and returns: the copy on level 0 hasn't ended, its last longword
	 * not written yet. On level 0 it waited for the copy to end before it started its own */
	_tables_clear(GST_LONG);
	BUSY_LAST = GUARD32;
	_busy_start();
	gst_put(_tables, GST_SMALL);
	_check(BUSY_LAST == GUARD32, "gst: put leaves level 0 copying", "dsta", scu_dma_status_get());
	gst_put_wait();
	_check(_tables_arrived(GST_SMALL), "gst: put whole", "tables", GST_SMALL);
	scu_dma_transfer_wait(0);
	/* The copy does write it: the check above read it early */
	_check(BUSY_LAST != GUARD32, "gst: level 0's copy ended", "last", BUSY_LAST);

	/* A put past a level 1 or 2 count waits for level 0 and arrives whole */
	_tables_clear(GST_LONG);
	_busy_start();
	gst_put(_tables, GST_LONG);
	gst_put_wait();
	_check(_tables_arrived(GST_LONG), "gst: long put whole", "tables", GST_LONG);
	scu_dma_transfer_wait(0);

	cpu_intc_mask_set(sr_mask);
}

/* gst_put on level 1, level 0 copying, its start held over a V-blank-in by gst_held.c, the frame's list queued for it
 * to run there (#828) */
static void __unused
_part_held(void)
{
	_gst_setup();
	_tables_clear(GST_SMALL);

	(void)vdp_dma_enqueue((void *)LIST_DST, _tables, sizeof(uint32_t));
	_busy_start();
	gst_put(_tables, GST_SMALL);
	gst_put_wait();
	_check(_tables_arrived(GST_SMALL), "gst: held put arrives", "tables", GST_SMALL);
	scu_dma_transfer_wait(0);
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

	_print("start " DISC_NAME "\n");

#if defined(DMA_LEVEL_HELD) || defined(DMA_LEVEL_UNMASKED)
	_part_held();
#else
	_part_unused();
	_part_gst();
#endif

	_print("end ");
	_print_dec(_bad);
	_print("\n");

	while (true) {
	}

	return 0;
}
