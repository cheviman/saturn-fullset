/**
 *    Name:         gst_wait.c
 *    Description:  gst_put_wait's test (#113): arms CPU DMAC channel 0 with a transfer that never ends and
 *                  calls gst_put_wait. Before any gst_put (GST_WAIT_CASE SCENE_CASE_BEFORE) there is no
 *                  transfer of libmic3d's to wait on, and it must return; after a gst_put from low work RAM
 *                  (SCENE_CASE_AFTER), whose transfer goes on channel 0, it must wait on that channel, and
 *                  does not return. The back screen colour says which happened; gst_wait.py reads it, and
 *                  the tables the "after" case leaves in VDP1 VRAM.
 *    Version:      0.1.1
 *    Created:      21-11-2026
 *    Modified:     22-12-2026 (0.1.1: the workarea has no z_values, #955);
 *                  21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "gst_wait.h"

// The back screen's colour word, the last word of bank B1, as in main.c: nothing else uses the VDP2's VRAM.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// The "after" case's tables go in low work RAM, so gst_put sends them with the CPU's DMAC, channel 0
// (gst.c: the SCU's DMA does not reach low work RAM). Its start is free: janus.x links the program in high
// work RAM (0x06004000 on) and nothing in Janus uses low work RAM.
#define TABLES_LWRAM LWRAM(0x00000)

// The channel this test holds: the one gst.c uses for low work RAM.
#define HELD_CHANNEL 0

// SH7604 Hardware Manual, 9.2.4, pages 239-241, CHCR0/CHCR1: bit 0 DE (DMA enable), bit 1 TE (transfer
// end), bit 9 AR (selects auto-request when set, module request when clear).
#define CHCR_DE 0x00000001
#define CHCR_TE 0x00000002
// SH7604 Hardware Manual, 9.2.6, page 242, DRCR0/DRCR1: RS1/RS0 = 00 takes the request from the DREQ pin.
#define DRCR_RS_DREQ 0x00
// One long: should the channel ever be started, it moves one word of this program's into another.
#define HELD_COUNT 1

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

static volatile uint32_t _held_src;
static volatile uint32_t _held_dst;

static void _back_set(rgb1555_t color);
static void _channel_hold(void);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	mic3d_init(&_workarea);

#if GST_WAIT_CASE == SCENE_CASE_AFTER
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	vdp1_gouraud_table_t * const tables = (vdp1_gouraud_table_t *)TABLES_LWRAM;

	for (uint32_t i = 0; i < SCENE_GST_COUNT; i++) {
		for (uint32_t j = 0; j < 4; j++) {
			tables[i].colors[j].raw = scene_gouraud[i * 4 + j];
		}
	}

	gst_set(VDP1_VRAM(SCENE_GST_VRAM));
	gst_put(tables, SCENE_GST_COUNT);

	// The channel is armed again only once gst_put's transfer has ended (its TE), so the transfer is
	// whole: a CHCR written in the middle of one would cut it. This is the program's own wait, not
	// gst_put_wait's.
	while ((cpu_ioregs->channels[HELD_CHANNEL].chcrn & CHCR_TE) == 0) {
	}
#endif /* GST_WAIT_CASE == SCENE_CASE_AFTER */

	_channel_hold();

	_back_set(RGB1555(1, SCENE_WAITING_R, SCENE_WAITING_G, SCENE_WAITING_B));

	gst_put_wait();

	cpu_dmac_channel_stop(HELD_CHANNEL);

	_back_set(RGB1555(1, SCENE_RETURNED_R, SCENE_RETURNED_G, SCENE_RETURNED_B));

	while (true) {
	}
}

static void
_back_set(rgb1555_t color)
{
	vdp2_scrn_back_color_set(BACK_VRAM, color);
	vdp2_sync();
	vdp2_sync_wait();
}

// Arms channel 0 with a transfer that does not end: module request mode (AR = 0) with its request from the
// DREQ pin, DE = 1, TE = 0 and the DMAC enabled (DMAOR's DME). In that mode the transfer starts only when the
// request comes (SH7604 Hardware Manual, 9.2.4, page 241, the DE bit; 9.3.2, page 247, Table 9.3), so the
// channel stays DE = 1, TE = 0, which is what cpu_dmac_channel_wait waits on.
//? That the SH-2's DREQ0 is never asserted on the Saturn is htmlsaturn's reading (sh2.js, _dmaExecute: no
//? record of the pin being wired), not a measurement on the console.
static void
_channel_hold(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	cpu_dmac_channel_stop(HELD_CHANNEL);

	// The request source is changed with DE = 0 (SH7604 Hardware Manual, 9.2.6, page 242).
	cpu_ioregs->drcrn[HELD_CHANNEL] = DRCR_RS_DREQ;
	cpu_ioregs->channels[HELD_CHANNEL].sarn = (uint32_t)&_held_src;
	cpu_ioregs->channels[HELD_CHANNEL].darn = (uint32_t)&_held_dst;
	cpu_ioregs->channels[HELD_CHANNEL].tcrn = HELD_COUNT;
	// TE is cleared by writing 0 after reading it (page 240); writing the whole register with only DE set
	// leaves AR = 0 and TE = 0.
	(void)cpu_ioregs->channels[HELD_CHANNEL].chcrn;
	cpu_ioregs->channels[HELD_CHANNEL].chcrn = CHCR_DE;

	cpu_dmac_enable();
}
