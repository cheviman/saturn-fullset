/**
 *    Name:         main.c
 *    Description:  The discs of #1154: a transfer the SCU's DMA doesn't take stops at the call that asks for it, with
 *                  the rule, the source, the destination and the size. Each disc breaks one rule in one call
 *                  (DMA_REFUSED_CASE); the control makes the same calls from work RAM-H and from the cartridge's
 *                  addresses, and must get to its end. sdk/tests/dma_refused.py reads what the assert sends out.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <janus.h>

/* The cases, one disc each (CMakeLists.txt) */
#define CASE_CONTROL		0
#define CASE_SOURCE		1
#define CASE_DESTINATION	2
#define CASE_A_BUS		3
#define CASE_WORK_RAM		4
#define CASE_B_BUS		5
#define CASE_LENGTH_0		6
#define CASE_LENGTH_LEVEL_1	7
#define CASE_TABLE_ALIGN	8
#define CASE_TABLE		9
#define CASE_ENQUEUE		10
#define CASE_XFER_ENQUEUE	11
#define CASE_CMDT_PUT		12
#define CASE_UNREAD_PUT		13

#ifndef DMA_REFUSED_CASE
#define DMA_REFUSED_CASE CASE_CONTROL
#endif

#define BYTES		64
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x01FFFE)
/* VDP2 VRAM's bank A0, which this program doesn't show */
#define V2_DST		VDP2_VRAM_ADDR(0, 0x00000)
#define V2_DST_2	VDP2_VRAM_ADDR(0, 0x00100)
/* The cartridge's space: a source the SCU reaches, with a cartridge in or not */
#define CARTRIDGE	CS0(0x00000000)
/* A command table past the ones the VDP1 draws: what comes from the cartridge is never run */
#define CMDT_UNDRAWN	100
/* One transfer past the 1000H of levels 1 and 2 (SCU User's Manual, Figure 3.4, p. 42) */
#define LEVEL_1_PAST	(SCU_DMA_DIRECT_LEN_MAX_LEVEL_1_2 + 4)
/* A table 16 bytes past a 32-byte boundary */
#define TABLE_OFF_LONGS	4

static uint32_t _source[LEVEL_1_PAST / 4] __aligned(32);
static uint32_t _copy[BYTES / 4] __aligned(32) __unused;
static uint32_t _table[2 * 3 + TABLE_OFF_LONGS] __aligned(32) __unused;
static vdp1_cmdt_t _cmdts[1] __aligned(32);

/* An indirect table at table, of one entry from work RAM-H into VDP2 VRAM, started on level 0 */
static void __unused
_table_start(uint32_t *table)
{
	scu_dma_xfer_t * const xfer = (scu_dma_xfer_t *)table;

	xfer->len = BYTES;
	xfer->dst = V2_DST;
	xfer->src = SCU_DMA_INDIRECT_TABLE_END | (uint32_t)_source;

	const scu_dma_level_cfg_t cfg = {
		.mode = SCU_DMA_MODE_INDIRECT,
		.xfer.indirect = xfer,
		.space = SCU_DMA_SPACE_BUS_B,
		.stride = SCU_DMA_STRIDE_2_BYTES,
		.update = SCU_DMA_UPDATE_NONE
	};
	scu_dma_handle_t handle = { 0 };

	scu_dma_config_buffer(&handle, &cfg);
	scu_dma_config_start(0, &handle, NULL, NULL);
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
	for (uint32_t i = 0; i < (BYTES / 4); i++) {
		_source[i] = 0x12340000UL + i;
	}

	vdp1_cmdt_end_set(&_cmdts[0]);

#if DMA_REFUSED_CASE == CASE_SOURCE
	scu_dma_transfer(1, (void *)V2_DST, (const void *)LWRAM(0), BYTES);
#elif DMA_REFUSED_CASE == CASE_DESTINATION
	scu_dma_transfer(1, (void *)LWRAM(0), (const void *)V2_DST, BYTES);
#elif DMA_REFUSED_CASE == CASE_A_BUS
	scu_dma_transfer(1, (void *)CARTRIDGE, _source, BYTES);
#elif DMA_REFUSED_CASE == CASE_WORK_RAM
	scu_dma_transfer(1, _copy, _source, BYTES);
#elif DMA_REFUSED_CASE == CASE_B_BUS
	scu_dma_transfer(1, (void *)V2_DST, (const void *)VDP1_VRAM(0), BYTES);
#elif DMA_REFUSED_CASE == CASE_LENGTH_0
	scu_dma_transfer(1, (void *)V2_DST, _source, 0);
#elif DMA_REFUSED_CASE == CASE_LENGTH_LEVEL_1
	scu_dma_transfer(1, (void *)V2_DST, _source, LEVEL_1_PAST);
#elif DMA_REFUSED_CASE == CASE_TABLE_ALIGN
	_table_start(&_table[TABLE_OFF_LONGS]);
#elif DMA_REFUSED_CASE == CASE_TABLE
	_table_start((uint32_t *)LWRAM(0));
#elif DMA_REFUSED_CASE == CASE_ENQUEUE
	(void)vdp_dma_enqueue((void *)V2_DST, (const void *)LWRAM(0), BYTES);
#elif DMA_REFUSED_CASE == CASE_XFER_ENQUEUE
	(void)vdp_dma_xfer_enqueue((void *)V2_DST, (const void *)LWRAM(0), BYTES);
#elif DMA_REFUSED_CASE == CASE_CMDT_PUT
	vdp1_sync_cmdt_put((const vdp1_cmdt_t *)LWRAM(0), 1, 0);
#elif DMA_REFUSED_CASE == CASE_UNREAD_PUT
	vdp1_sync_cmdt_unread_put((const vdp1_cmdt_t *)LWRAM(0), 1, CMDT_UNDRAWN);
#else
	/* The same calls with what the SCU takes */
	volatile uint32_t * const back = (volatile uint32_t *)((uint32_t)_copy | CPU_CACHE_THROUGH);

	scu_dma_transfer(1, (void *)V2_DST, _source, BYTES);
	scu_dma_transfer_wait(1);
	scu_dma_transfer(1, _copy, (const void *)V2_DST, BYTES);
	scu_dma_transfer_wait(1);
	assert(back[(BYTES / 4) - 1] == _source[(BYTES / 4) - 1]);
	scu_dma_transfer(0, (void *)V2_DST_2, (const void *)CARTRIDGE, BYTES);
	scu_dma_transfer_wait(0);

	_table_start(&_table[0]);
	scu_dma_transfer_wait(0);

	bool queued = vdp_dma_enqueue((void *)V2_DST, _source, BYTES);
	queued = vdp_dma_enqueue((void *)V2_DST_2, (const void *)CARTRIDGE, BYTES) && queued;
	queued = vdp_dma_xfer_enqueue((void *)V2_DST, _source, BYTES) && queued;
	queued = vdp_dma_xfer_enqueue((void *)V2_DST_2, (const void *)CARTRIDGE, BYTES) && queued;
	assert(queued);
	vdp2_sync();
	vdp2_sync_wait();

	vdp1_sync_cmdt_unread_put((const vdp1_cmdt_t *)CARTRIDGE, 1, CMDT_UNDRAWN);
	vdp1_sync_cmdt_put(_cmdts, 1, 0);
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
#endif

	/* The control's end. A broken case only gets here if its call didn't assert */
	assert(!"dma_refused: every call returned");

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}
