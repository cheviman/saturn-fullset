/**
 *    Name:         sources.c
 *    Description:  gst_put from each memory it takes (#1195): work RAM-H, low work RAM and the 4 MB RAM cartridge,
 *                  each cached and cache-through, and more than one transfer of SCU levels 1 and 2 holds from the
 *                  cartridge. Each put must leave the source's tables in VDP1 VRAM. Then a put from VDP2 VRAM, which
 *                  neither of libmic3d's DMAs takes, must stop with an assert that names the address.
 *                  mic3d_gst_cart.py reads what the asserts send out.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <janus.h>
#include <mic3d.h>

#define CART_SIZE	0x00400000
#define GST_VRAM	VDP1_VRAM(0x00070000)
#define TABLES		4
// Past the 1000H of SCU levels 1 and 2 (SCU User's Manual, Figure 3.4, p. 42)
#define TABLES_LONG	600
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x01FFFE)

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

static vdp1_gouraud_table_t _high[TABLES] __aligned(4);

/* Whether count tables put from source are in VDP1 VRAM. The words hang on seed, so what an earlier put left doesn't
 * pass for this one's */
static bool
_put(const vdp1_gouraud_table_t *source, uint32_t count, uint16_t seed)
{
	volatile uint16_t * const through = (volatile uint16_t *)((uintptr_t)source | CPU_CACHE_THROUGH);
	volatile uint16_t * const vram = (volatile uint16_t *)GST_VRAM;
	const uint32_t words = count * (sizeof(vdp1_gouraud_table_t) / sizeof(uint16_t));

	for (uint32_t i = 0; i < words; i++) {
		through[i] = (uint16_t)(seed + i);
		vram[i] = 0;
	}

	gst_put(source, count);
	gst_put_wait();

	for (uint32_t i = 0; i < words; i++) {
		if (vram[i] != (uint16_t)(seed + i)) {
			return false;
		}
	}

	return true;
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
	mic3d_init(&_workarea);
	gst_set(GST_VRAM);

	dram_cart_init();
	assert(dram_cart_size_get() == CART_SIZE);

	/* The cartridge's area is in the cache-through partition; without the bit, the same memory cached */
	const void * const area = dram_cart_area_get();
	const uintptr_t cart = (uintptr_t)area;
	const uintptr_t cart_cached = cart & ~(uintptr_t)CPU_CACHE_THROUGH;

	assert(_put(_high, TABLES, 0x1000) || !"gst_sources: work RAM-H cached didn't arrive");
	assert(_put((const vdp1_gouraud_table_t *)((uintptr_t)_high | CPU_CACHE_THROUGH), TABLES, 0x2000) ||
	    !"gst_sources: work RAM-H cache-through didn't arrive");
	assert(_put((const vdp1_gouraud_table_t *)LWRAM(0), TABLES, 0x3000) ||
	    !"gst_sources: low work RAM cached didn't arrive");
	assert(_put((const vdp1_gouraud_table_t *)(LWRAM(0) | CPU_CACHE_THROUGH), TABLES, 0x4000) ||
	    !"gst_sources: low work RAM cache-through didn't arrive");
	assert(_put((const vdp1_gouraud_table_t *)cart, TABLES, 0x5000) ||
	    !"gst_sources: the cartridge cache-through didn't arrive");
	assert(_put((const vdp1_gouraud_table_t *)cart_cached, TABLES, 0x6000) ||
	    !"gst_sources: the cartridge cached didn't arrive");
	assert(_put((const vdp1_gouraud_table_t *)cart, TABLES_LONG, 0x7000) ||
	    !"gst_sources: the cartridge's long put didn't arrive");

	/* VDP2 VRAM: the VDP1's bus */
	gst_put((const vdp1_gouraud_table_t *)VDP2_VRAM_ADDR(0, 0), TABLES);

	assert(!"gst_sources: the put from VDP2 VRAM returned");

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}
