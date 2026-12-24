/**
 *    Name:         main.c
 *    Description:  The test program of #741: a setter of a handler that an interrupt calls, the last thing before an
 *                  idle loop, under LTO. TEST_SETTER chooses the setter; each disc prints "set", calls it, prints
 *                  "idle" and idles in a loop that reads nothing the compiler can see. The handler prints "called"
 *                  the first time the interrupt calls it. Before #741 GCC's LTO could find the setter's store
 *                  dead: nothing after it reads the storage, as the compiler sees the program, so the interrupt
 *                  called the old handler. sdk/tests/isr_setters.py reads what the disc writes to its debug port.
 *    Version:      0.1.2
 *    Created:      13-12-2026
 *    Modified:     24-12-2026 (0.1.2: main is flatten, so FRT's compare setters are lost before #741 too, #763)
 *                  15-12-2026 (0.1.1: DMA_BYTES its own 4 KB, VDP_DMA_XFER_MAX being 100000H since #796)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>

//ok, 13-12-2026
/* The setters, one disc each (CMakeLists.txt). The first six store a callback_t (callback_set), the last five one
 * handler in a table of their own */
#define TEST_SETTER_VBLANK_IN       (1)  /* vdp_sync_vblank_in_set */
#define TEST_SETTER_VBLANK_OUT      (2)  /* vdp_sync_vblank_out_set */
#define TEST_SETTER_VBLANK_IN_AFTER (3)  /* vdp_sync_vblank_in_after_set */
#define TEST_SETTER_VDP1_RENDER     (4)  /* vdp1_sync_render_set, the list already asked for */
#define TEST_SETTER_VDP_DMA         (5)  /* vdp_dma_callback_add, the transfer already queued */
#define TEST_SETTER_SCU_DMA_END     (6)  /* scu_dma_level_end_set, then the level started */
#define TEST_SETTER_CPU_DMAC        (7)  /* cpu_dmac_channel_config_set with ihr, then the channel started */
#define TEST_SETTER_FRT_OVI         (8)  /* cpu_frt_ovi_set */
#define TEST_SETTER_FRT_OCA         (9)  /* cpu_frt_oca_set */
#define TEST_SETTER_FRT_OCB         (10) /* cpu_frt_ocb_set */
#define TEST_SETTER_WDT             (11) /* cpu_wdt_timer_mode_set, then the timer started */
#define TEST_SETTER_DIVU            (12) /* cpu_divu_ovfi_set, then a division by 0 in the loop */

#ifndef TEST_SETTER
#error "TEST_SETTER is not set: CMakeLists.txt gives each disc one"
#endif

/* The byte port the native emulator's --mednafen-debug writes to a file, the one Janus's mednafen-debug dbgio device
 * writes (sdk/tests/vdp_sync/main.c's) */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)

/* The screen's visible area, the render disc's polygon */
#define SCREEN_WIDTH  (320)
#define SCREEN_HEIGHT (240)
/* RGB1555's white */
#define POLYGON_COLOR RGB1555(1, 31, 31, 31)
/* The render disc's list: the preamble vdp1_env_preamble_populate() writes (system clip, user clip, local coords),
 * a polygon and an end */
#define PREAMBLE_COUNT (3)
#define LIST_COUNT     (PREAMBLE_COUNT + 1 + 1)

/* The bytes the DMA discs move: 4 KB, the most a direct transfer of levels 1 and 2 moves, their byte count having 12
 * bits in direct mode (Sega Saturn Technical Bulletin #39, Figure 1), which the end disc's level 2 transfer is. Until
 * #796 it was VDP_DMA_XFER_MAX, then 4 KB too; the queue's transfers, indirect, now go to 100000H */
#define DMA_BYTES (0x1000)
/* Where they go: VDP2 VRAM bank B1's last 4 KB, which no plane of this program shows (it shows only the back colour,
 * user_init) */
#define DMA_VDP2_DST VDP2_VRAM_ADDR(3, 0x01E000)
/* Where the CPU-DMAC's go: low work RAM's first 4 KB, which Janus leaves to the program */
#define DMAC_DST (0x20200000UL)
/* The SCU-DMA level the end disc uses: 2, as pcm_dma_end's, not Janus's queue's (SCU_DMA_LEVEL_QUEUE, 0) */
#define SCU_DMA_LEVEL (2)
/* The CPU-DMAC channel the DMAC disc uses */
#define CPU_DMAC_CHANNEL (0)

/* The priority each CPU module's interrupt gets, above the main loop's mask of 0: the program's own, so that the
 * disc doesn't depend on what Janus's start leaves there */
#define MODULE_PRIORITY (8)
/* Compare match A and B at this count of the FRT's 16 bits: any count but 0 sets them (cpu_frt_oca_set) */
#define FRT_COMPARE (0x8000)
/* The divisor that overflows: a division by 0 sets OVF (SH7604 hardware manual, the DIVU's overflow) */
#define DIVU_DIVIDEND (1)
#define DIVU_DIVISOR  (0)

static volatile uint32_t _called;

#if (TEST_SETTER == TEST_SETTER_VDP1_RENDER) || (TEST_SETTER == TEST_SETTER_SCU_DMA_END) || \
    (TEST_SETTER == TEST_SETTER_CPU_DMAC) || (TEST_SETTER == TEST_SETTER_VDP_DMA)
static uint8_t _dma_src[DMA_BYTES] __aligned(16);
#endif

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

/* What every handler does: says so the first time */
static void
_mark(void)
{
	if (_called == 0) {
		_print("called\n");
	}

	_called++;
}

static void __unused
_handler(void *work)
{
	(void)work;

	_mark();
}

static void __unused
_ihr(void)
{
	_mark();
}

#if TEST_SETTER == TEST_SETTER_VDP1_RENDER
/* One polygon over the screen, as vdp_sync's late lists */
static vdp1_cmdt_list_t *
_cmdt_list_init(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, 0),
		INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		INT16_VEC2_INITIALIZER(0, SCREEN_HEIGHT - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };

	vdp1_cmdt_list_t * const cmdt_list = vdp1_cmdt_list_alloc(LIST_COUNT);

	vdp1_env_preamble_populate(cmdt_list->cmdts, &env_coords);

	vdp1_cmdt_t * const cmdt = &cmdt_list->cmdts[PREAMBLE_COUNT];

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_color_set(cmdt, POLYGON_COLOR);
	vdp1_cmdt_vtx_set(cmdt, points);

	vdp1_cmdt_end_set(&cmdt_list->cmdts[LIST_COUNT - 1]);

	cmdt_list->count = LIST_COUNT;

	return cmdt_list;
}
#endif

/* flatten: every setter goes inside main, as LTO's choice may be in any program. Left as a call of its own, a setter
 * keeps its store, since whoever calls it could read the table: that hid cpu_frt_oca_set's and _ocb_set's, whose store
 * was the last thing they did, and GCC drops both here on the build before #741 (#763) */
int __attribute__((flatten))
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	/* What comes before the setter, and the setter. After it nothing but the idle loop (the DMA discs start their
	 * transfer after it, as a program would) */
#if TEST_SETTER == TEST_SETTER_VBLANK_IN
	_print("set vblank_in\n");
	vdp_sync_vblank_in_set(_handler, NULL);
#elif TEST_SETTER == TEST_SETTER_VBLANK_OUT
	_print("set vblank_out\n");
	vdp_sync_vblank_out_set(_handler, NULL);
#elif TEST_SETTER == TEST_SETTER_VBLANK_IN_AFTER
	_print("set vblank_in_after\n");
	vdp_sync_vblank_in_after_set(_handler, NULL);
#elif TEST_SETTER == TEST_SETTER_VDP1_RENDER
	vdp1_cmdt_list_t * const cmdt_list = _cmdt_list_init();

	vdp1_sync_cmdt_list_put(cmdt_list, 0);
	vdp1_sync_render();
	vdp1_sync();

	_print("set vdp1_render\n");
	vdp1_sync_render_set(_handler, NULL);
#elif TEST_SETTER == TEST_SETTER_VDP_DMA
	vdp_dma_enqueue((void *)DMA_VDP2_DST, _dma_src, DMA_BYTES);

	_print("set vdp_dma\n");
	(void)vdp_dma_callback_add(_handler, NULL);
#elif TEST_SETTER == TEST_SETTER_SCU_DMA_END
	scu_dma_handle_t handle = { 0 };
	const scu_dma_level_cfg_t cfg = {
		.mode            = SCU_DMA_MODE_DIRECT,
		.xfer.direct.len = DMA_BYTES,
		.xfer.direct.dst = DMA_VDP2_DST,
		.xfer.direct.src = (uint32_t)_dma_src,
		.space           = SCU_DMA_SPACE_BUS_B,
		.stride          = SCU_DMA_STRIDE_2_BYTES,
		.update          = SCU_DMA_UPDATE_NONE
	};

	scu_dma_config_buffer(&handle, &cfg);
	scu_dma_config_set(SCU_DMA_LEVEL, SCU_DMA_START_FACTOR_ENABLE, &handle, NULL);

	_print("set scu_dma_end\n");
	scu_dma_level_end_set(SCU_DMA_LEVEL, _handler, NULL);
	scu_dma_level_fast_start(SCU_DMA_LEVEL);
#elif TEST_SETTER == TEST_SETTER_CPU_DMAC
	const cpu_dmac_cfg_t cfg = {
		.channel  = CPU_DMAC_CHANNEL,
		.src_mode = CPU_DMAC_SOURCE_INCREMENT,
		.dst_mode = CPU_DMAC_DESTINATION_INCREMENT,
		.stride   = CPU_DMAC_STRIDE_4_BYTES,
		.bus_mode = CPU_DMAC_BUS_MODE_CYCLE_STEAL,
		.src      = (uint32_t)_dma_src,
		.dst      = DMAC_DST,
		.len      = DMA_BYTES,
		.ihr      = _handler,
		.ihr_work = NULL
	};

	cpu_dmac_interrupt_priority_set(MODULE_PRIORITY);
	cpu_dmac_channel_wait(CPU_DMAC_CHANNEL);
	cpu_dmac_channel_stop(CPU_DMAC_CHANNEL);

	_print("set cpu_dmac\n");
	cpu_dmac_channel_config_set(&cfg);
	cpu_dmac_channel_start(CPU_DMAC_CHANNEL);
	cpu_dmac_enable();
#elif TEST_SETTER == TEST_SETTER_FRT_OVI
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_frt_interrupt_priority_set(MODULE_PRIORITY);

	_print("set frt_ovi\n");
	cpu_frt_ovi_set(_ihr);
#elif TEST_SETTER == TEST_SETTER_FRT_OCA
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_frt_interrupt_priority_set(MODULE_PRIORITY);

	_print("set frt_oca\n");
	cpu_frt_oca_set(FRT_COMPARE, _ihr);
#elif TEST_SETTER == TEST_SETTER_FRT_OCB
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_frt_interrupt_priority_set(MODULE_PRIORITY);

	_print("set frt_ocb\n");
	cpu_frt_ocb_set(FRT_COMPARE, _ihr);
#elif TEST_SETTER == TEST_SETTER_WDT
	cpu_wdt_init(CPU_WDT_CLOCK_DIV_4096);
	cpu_wdt_interrupt_priority_set(MODULE_PRIORITY);

	_print("set wdt\n");
	cpu_wdt_timer_mode_set(CPU_WDT_MODE_INTERVAL, _ihr);
	cpu_wdt_enable();
#elif TEST_SETTER == TEST_SETTER_DIVU
	cpu_divu_interrupt_priority_set(MODULE_PRIORITY);

	_print("set divu\n");
	cpu_divu_ovfi_set(_ihr);
#else
#error "TEST_SETTER is not one of the setters"
#endif

	/* Something between the store and the idle loop that reads nothing the compiler sees, as vdp_sync's callback
	 * disc had: there GCC's LTO dropped the store (13-12-2026), where a store right before the idle loop stayed
	 * (this disc's first shape, on the build before #741: all twelve called). The handler may print in the middle
	 * of this line: isr_setters.py looks for "called" anywhere in the log */
	_print("idle\n");

	/* Nothing the compiler sees reads the handler's storage after the setter: only the interrupt does */
#if TEST_SETTER == TEST_SETTER_DIVU
	/* The loop asks for the overflow: volatile writes to the DIVU, which order nothing else */
	while (true) {
		cpu_divu_32_32_set(DIVU_DIVIDEND, DIVU_DIVISOR);
	}
#else
	while (true) {
	}
#endif

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));

	vdp1_env_default_set();

	vdp2_tvmd_display_set();
}
