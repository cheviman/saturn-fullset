/**
 *    Name:         main.c
 *    Description:  The test program of #79: how many times the VDP1 render callback runs for each synced list, in
 *                  an interval mode. The callback only counts; the count is written out through the
 *                  native emulator's debug port.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

//ok, 03-12-2026
/* The interval mode under test, vdp1_sync_interval_set()'s: CMakeLists.txt builds a disc for each */
#ifndef CALLBACK_INTERVAL
#define CALLBACK_INTERVAL (0)
#endif
/* The lists synced */
#define PASSES       (20)
/* The VBLANK-INs the mode is given to settle before the first list */
#define SETTLE_FIELDS (4)
/* A list that has not finished in this many fields is stuck: the slowest mode here takes 3 */
#define STUCK_FIELDS (16)
/* The screen's visible area: the sample's */
#define SCREEN_WIDTH  (320)
#define SCREEN_HEIGHT (240)
/* The byte port the native emulator's --mednafen-debug writes to a file, the one Janus's mednafen-debug dbgio device
 * writes */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)

/* The preamble's commands: system clip, user clip, local coords and an end, which vdp1_env_preamble_populate()
 * writes (vdp1_env.c) */
#define VDP1_CMDT_ORDER_DRAW_END_INDEX (3)
#define VDP1_CMDT_ORDER_COUNT          (VDP1_CMDT_ORDER_DRAW_END_INDEX + 1)

static vdp1_cmdt_list_t *_cmdt_list = NULL;

static volatile uint32_t _callbacks;

static void _print(const char *text);

static void _sync_render_handler(void *work);

static void _cmdt_list_init(void);

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

static void
_sync_render_handler(void *work)
{
	(void)work;

	_callbacks++;
}

int
main(void)
{
	_cmdt_list_init();

	vdp1_sync_render_set(_sync_render_handler, NULL);

	vdp2_sync();
	vdp2_sync_wait();

	vdp1_sync_interval_set(CALLBACK_INTERVAL);
	vdp2_tvmd_vblank_in_next_wait(SETTLE_FIELDS);
	/* The first list is synced in the active display, as the others are: one synced inside the V blank in the
	 * automatic mode (0) completes at the VBLANK-OUT that follows without calling the callback (measured here: 19
	 * calls for 20 lists), which #79 does not change */
	vdp2_tvmd_vblank_out_wait();

	_callbacks = 0;

	uint32_t passes = 0;

	while (passes < PASSES) {
		vdp1_sync_cmdt_list_put(_cmdt_list, 0);
		vdp1_sync_render();
		vdp1_sync();

		/* Not vdp1_sync_wait(): before #79 a list could stay unfinished for ever in a capped mode */
		for (uint32_t field = 0; (field < STUCK_FIELDS) && vdp1_sync_busy(); field++) {
			vdp2_tvmd_vblank_in_next_wait(1);
			vdp2_tvmd_vblank_out_wait();
		}

		if (vdp1_sync_busy()) {
			break;
		}

		passes++;
	}

	char line[64];

	snprintf(line, sizeof(line), "interval %d passes %lu callbacks %lu\n", (int)CALLBACK_INTERVAL,
	    (unsigned long)passes, (unsigned long)_callbacks);
	_print(line);

	_print("done\n");

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE),
	    RGB1555(1, 0, 0, 0));

	vdp1_env_default_set();

	vdp2_tvmd_display_set();
}

static void
_cmdt_list_init(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2)
	};

	_cmdt_list = vdp1_cmdt_list_alloc(VDP1_CMDT_ORDER_COUNT);

	vdp1_env_preamble_populate(_cmdt_list->cmdts, &env_coords);

	vdp1_cmdt_end_set(&_cmdt_list->cmdts[VDP1_CMDT_ORDER_DRAW_END_INDEX]);

	_cmdt_list->count = VDP1_CMDT_ORDER_COUNT;
}
