/**
 *    Name:         callers.c
 *    Description:  The library's own callers of vdp_dma_enqueue against a full frame list (#823): a window's line
 *                  table, the back screen's and line colour's tables and dbgio's text, refused, are sent by a later
 *                  call. The list is filled with interrupts masked, so the V-blank-in doesn't run it meanwhile; once it
 *                  has run, what was refused must still not have gone, and the next call sends it. The control,
 *                  dma_callers_old, takes the queue's answer as yes, as before (old_window.c, old_dbgio.c). The back
 *                  and line colour tables were already sent again by every call, and their checks say so for the
 *                  headers' claim. sdk/tests/dma_list.py reads what the disc writes to its debug port.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <window.h>

#include "check.h"
#include "list.h"

#if defined(DMA_CALLERS_OLD)
#define DISC_NAME "dma_callers_old"
#else
#define DISC_NAME "dma_callers"
#endif

/* The tables' regions of VDP2 VRAM, bank A0, apart from the fill's */
#define WINDOW_VRAM VDP2_VRAM_ADDR(0, 0x00000)
#define BACK_VRAM   VDP2_VRAM_ADDR(0, 0x01000)
#define LNCL_VRAM   VDP2_VRAM_ADDR(0, 0x02000)

/* The window's lines, and its span on each: x0 and x1 */
#define LINES 16
#define SPAN_X1 200
/* The back screen's and line colour's table entries */
#define TABLE_COUNT 16

/* dbgio's default pattern name page, vdp2.c's DEFAULT_NBGX_MAP_PLANE_A: one page of 64 by 64 names of 2 bytes */
#define DBGIO_PAGE VDP2_VRAM_ADDR(DBGIO_VDP2_DEFAULT_BANK, 0x1E000)
#define DBGIO_PAGE_BYTES (64 * 64 * 2)

static uint16_t _window_table[2 * LINES] __aligned(4);
static rgb1555_t _back_table[TABLE_COUNT] __aligned(4);
static uint16_t _lncl_table[TABLE_COUNT] __aligned(4);

/* The call under test with the list full, its own refusal the only one: the list full before it, and the V-blank-in
 * runs what filled it afterwards */
static void
_call_full(void (*call)(void), const char *full_name)
{
	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	_list_fill(0);
	_check(vdp_dma_count_get() == vdp_dma_capacity_get(), full_name, "count", vdp_dma_count_get());
	call();

	cpu_intc_mask_set(sr_mask);
	_frame_end();
}

static void
_part_window(void)
{
	window_span_t spans[LINES];

	for (uint16_t i = 0; i < LINES; i++) {
		spans[i].x0 = (int16_t)(i + 1);
		spans[i].x1 = (int16_t)(SPAN_X1 + i);
	}

	_vram_guard(WINDOW_VRAM, sizeof(_window_table));
	window_lines_set(WINDOW_W0, WINDOW_VRAM, _window_table, spans, 0, LINES);

	_call_full(window_lines_sync, "window: list full");
	_check(_vram_guarded(WINDOW_VRAM, sizeof(_window_table)), "window: not sent while full", "full", 1);

	window_lines_sync();
	_frame_end();
	_check(_vram_same(WINDOW_VRAM, _window_table, sizeof(_window_table)), "window: sent later", "first",
	    *(volatile uint32_t *)WINDOW_VRAM);
}

static void
_part_back(void)
{
	for (uint32_t i = 0; i < TABLE_COUNT; i++) {
		_back_table[i] = RGB1555(1, i, 0, 0);
	}

	_vram_guard(BACK_VRAM, sizeof(_back_table));
	vdp2_scrn_back_buffer_set(BACK_VRAM, _back_table, TABLE_COUNT);

	_call_full(vdp2_scrn_back_sync, "back: list full");
	_check(_vram_guarded(BACK_VRAM, sizeof(_back_table)), "back: not sent while full", "full", 1);

	vdp2_scrn_back_sync();
	_frame_end();
	_check(_vram_same(BACK_VRAM, _back_table, sizeof(_back_table)), "back: sent by the next call", "first",
	    *(volatile uint32_t *)BACK_VRAM);
}

static void
_part_lncl(void)
{
	for (uint32_t i = 0; i < TABLE_COUNT; i++) {
		_lncl_table[i] = (uint16_t)(i + 1);
	}

	_vram_guard(LNCL_VRAM, sizeof(_lncl_table));
	vdp2_scrn_lncl_buffer_set(LNCL_VRAM, _lncl_table, TABLE_COUNT);

	_call_full(vdp2_scrn_lncl_sync, "lncl: list full");
	_check(_vram_guarded(LNCL_VRAM, sizeof(_lncl_table)), "lncl: not sent while full", "full", 1);

	vdp2_scrn_lncl_sync();
	_frame_end();
	_check(_vram_same(LNCL_VRAM, _lncl_table, sizeof(_lncl_table)), "lncl: sent by the next call", "first",
	    *(volatile uint32_t *)LNCL_VRAM);
}

static void
_part_dbgio(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_flush();
	_frame_end();

	_vram_guard(DBGIO_PAGE, DBGIO_PAGE_BYTES);
	dbgio_printf("dma");

	_call_full(dbgio_flush, "dbgio: list full");
	_check(_vram_guarded(DBGIO_PAGE, DBGIO_PAGE_BYTES), "dbgio: not sent while full", "full", 1);

	dbgio_flush();
	_frame_end();
	/* The whole page goes, its blank names too */
	_check(*(volatile uint32_t *)DBGIO_PAGE != GUARD32, "dbgio: sent later", "first",
	    *(volatile uint32_t *)DBGIO_PAGE);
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
	/* Whatever Janus's start queued goes out first, so the list is empty here */
	_frame_end();

	_print("start " DISC_NAME "\n");

	_part_window();
	_part_back();
	_part_lncl();
	_part_dbgio();

	_print("end ");
	_print_dec(_bad);
	_print("\n");

	while (true) {
	}

	return 0;
}
