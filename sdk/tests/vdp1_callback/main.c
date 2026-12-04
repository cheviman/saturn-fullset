/**
 *    Name:         main.c
 *    Description:  The test program of #79 and #437: how many times the VDP1 render callback runs for each synced
 *                  list, in an interval mode. The callback counts, and in the long discs (#437) it also takes
 *                  CALLBACK_LINES lines, longer than the V blank, while the loop reads the pad at each list and,
 *                  after the counted lists, syncs more until it reads the pad's Down released; the V blank disc
 *                  syncs every list inside the V blank, after VBLANK-IN. The counts are written out through the
 *                  native emulator's debug port.
 *    Version:      0.3.0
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
/* The lines the render callback takes, 0 for none: the long discs' 190 is the blend sample's on the native, longer
 * than the V blank's 23 lines at 240 (NTSC's 263 lines a field less the display's) */
#ifndef CALLBACK_LINES
#define CALLBACK_LINES (0)
#endif
/* The lists synced */
#define PASSES       (20)
/* The VBLANK-INs the mode is given to settle before the first list */
#define SETTLE_FIELDS (4)
/* A list that has not finished in this many fields is stuck: the slowest mode here takes 3, 4 with a long callback */
#define STUCK_FIELDS (16)
/* The fields the long discs wait for the pad's Down, which the test holds from before the first list, before they
 * start: read with no list synced, as it is in every SDK */
#define PAD_WAIT_FIELDS (300)
/* The lists the long discs sync after the counted ones, at most, until they read Down released, which the test
 * does after the counted lists end in every mode: Down read held is not enough, since a collection that stops
 * leaves the last one's buttons as they were (before #437 -1's VBLANK-OUT held the SMPC's interrupt past the
 * INTBACK's time, and no INTBACK went out again) */
#define RELEASE_LISTS (100)
/* The screen's visible area: the sample's */
#define SCREEN_WIDTH  (320)
#define SCREEN_HEIGHT (240)
/* The byte port the native emulator's --mednafen-debug writes to a file, the one Janus's mednafen-debug dbgio device
 * writes */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)
/* TVSTAT's HBLANK, bit 2: 1 in the H blank (VDP2 User's Manual ST-058-R2, TVSTAT, p.21) */
#define TVSTAT_HBLANK (0x0004)

/* The preamble's commands: system clip, user clip, local coords and an end, which vdp1_env_preamble_populate()
 * writes (vdp1_env.c) */
#define VDP1_CMDT_ORDER_DRAW_END_INDEX (3)
#define VDP1_CMDT_ORDER_COUNT          (VDP1_CMDT_ORDER_DRAW_END_INDEX + 1)

static vdp1_cmdt_list_t *_cmdt_list = NULL;

static volatile uint32_t _callbacks;

#if CALLBACK_LINES > 0
static smpc_peripheral_digital_t _digital;
#endif

static void _print(const char *text);

static void _sync_render_handler(void *work);

static void _cmdt_list_init(void);

static bool _list_sync(void);

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

#if CALLBACK_LINES > 0
/* Waits for count H blanks to begin */
static void
_lines_wait(uint32_t count)
{
	for (uint32_t line = 0; line < count; line++) {
		while ((vdp2_tvmd_tvstat_get() & TVSTAT_HBLANK) != 0) {
		}

		while ((vdp2_tvmd_tvstat_get() & TVSTAT_HBLANK) == 0) {
		}
	}
}

/* Whether the last complete collection had Down pressed on port 1 */
static bool
_down_read(void)
{
	smpc_peripheral_process();
	smpc_peripheral_digital_port(1, &_digital);

	return (_digital.pressed.button.down != 0);
}
#endif

static void
_sync_render_handler(void *work)
{
	(void)work;

	_callbacks++;

#if CALLBACK_LINES > 0
	_lines_wait(CALLBACK_LINES);
#endif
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

#if CALLBACK_LINES > 0
	for (uint32_t field = 0; (field < PAD_WAIT_FIELDS) && !_down_read(); field++) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
#endif

	/* The other discs sync each list in the active display: in the automatic mode (0) a list synced inside the V
	 * blank completed at the VBLANK-OUT that followed without calling the callback (19 calls for 20 lists here, with
	 * only the first in the V blank), which the V blank disc checks (#437) */
	vdp2_tvmd_vblank_out_wait();

	_callbacks = 0;

	uint32_t passes = 0;
	uint32_t pad = 0;

	while (passes < PASSES) {
#if CALLBACK_LINES > 0
		pad += _down_read() ? 1 : 0;
#endif

		if (!_list_sync()) {
			break;
		}

		passes++;
	}

	char line[96];

#if CALLBACK_LINES > 0
	/* The callbacks of the counted lists: the release lists call it too */
	const uint32_t callbacks = _callbacks;

	/* The lists synced until Down read released, the one that read it included; 0, never */
	uint32_t release = 0;

	if (passes == PASSES) {
		for (uint32_t list = 1; list <= RELEASE_LISTS; list++) {
			if (!_down_read()) {
				release = list;

				break;
			}

			if (!_list_sync()) {
				break;
			}
		}
	}

	snprintf(line, sizeof(line), "interval %d passes %lu callbacks %lu pad %lu release %lu\n",
	    (int)CALLBACK_INTERVAL, (unsigned long)passes, (unsigned long)callbacks, (unsigned long)pad,
	    (unsigned long)release);
#else
	(void)pad;

	snprintf(line, sizeof(line), "interval %d passes %lu callbacks %lu\n", (int)CALLBACK_INTERVAL,
	    (unsigned long)passes, (unsigned long)_callbacks);
#endif
	_print(line);

	_print("done\n");

	while (true) {
	}

	return 0;
}

/* Syncs the list and waits for it to finish. Returns false if it stays unfinished */
static bool
_list_sync(void)
{
#ifdef SYNC_IN_VBLANK
	/* VBLANK-IN's handler has run when TVSTAT's VBLANK reads 1: its interrupt comes with it, and the loop takes it
	 * before its next read */
	vdp2_tvmd_vblank_in_next_wait(1);
#endif

	vdp1_sync_cmdt_list_put(_cmdt_list, 0);
	vdp1_sync_render();
	vdp1_sync();

	/* Not vdp1_sync_wait(): before #79 a list could stay unfinished for ever in a capped mode, and before #437 in
	 * the automatic one with a long callback */
	for (uint32_t field = 0; (field < STUCK_FIELDS) && vdp1_sync_busy(); field++) {
		vdp2_tvmd_vblank_in_next_wait(1);
#ifndef SYNC_IN_VBLANK
		vdp2_tvmd_vblank_out_wait();
#endif
	}

	return !vdp1_sync_busy();
}

void
user_init(void)
{
#if CALLBACK_LINES > 0
	smpc_peripheral_init();
#endif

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
