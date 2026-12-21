/**
 *    Name:         main.c
 *    Description:  The VDP1 draws a flare at the screen's centre, and from the render callback the CPU draws a grey
 *                  box at the top left of the frame buffer and adds a second flare to it, channel by channel with
 *                  saturation, where the pad puts it; libyaul-examples' vdp1-software-blending (Israel Jacquez)
 *                  ported to Janus (#79). The pad moves the second flare; sdk/tests/blend_sample.py checks the
 *                  frame dot by dot.
 *    Version:      0.1.2
 *    Created:      03-12-2026
 *    Modified:     21-12-2026 (0.1.2: CHANGE_WAIT_FIELDS settable by the build, #79), 03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <gamemath/defs.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

//ok, 03-12-2026
/* The screen's visible area: the example's */
#define SCREEN_WIDTH  (320)
#define SCREEN_HEIGHT (240)
/* The frame buffer's dots at 16 bits a dot, not rotated or high resolution: 512 x 256, 256 KB at 25C80000H to
 * 25CBFFFFH (VDP1 User's Manual ST-013-R3, Figure 2.1's address map and TVMR's table of frame buffer sizes) */
#define FB_WIDTH      (512)
#define FB_HEIGHT     (256)
/* The flare's side in dots */
#define FLARE_SIZE    (64)
/* The flare's radius squared with the coordinates doubled, so its centre falls between four dots: ours, the
 * example's texture is not carried over */
#define FLARE_RADIUS_SQUARED (FLARE_SIZE * FLARE_SIZE)
/* The largest value of an RGB555 channel */
#define CHANNEL_MAX   (31)
/* The pad's move per loop */
#define FLARE_STEP    (5)
/* The VBLANK-INs the loop waits after a frame buffer change before it syncs the next list: see main(). A build may
 * set it: the console run with 0 tells whether the console needs the wait (#79) */
#ifndef CHANGE_WAIT_FIELDS
#define CHANGE_WAIT_FIELDS (1)
#endif /* CHANGE_WAIT_FIELDS */
/* The grey of the box: RGB555 15, 15, 15 with the MSB set */
#define GREY_BOX      (0xBDEF)

#define VDP1_CMDT_ORDER_SYSTEM_CLIP_COORDS_INDEX (0)
#define VDP1_CMDT_ORDER_USER_CLIP_INDEX          (1)
#define VDP1_CMDT_ORDER_LOCAL_COORDS_INDEX       (2)
#define VDP1_CMDT_ORDER_CLEAR_POLYGON_INDEX      (3)
#define VDP1_CMDT_ORDER_SPRITE_INDEX             (4)
#define VDP1_CMDT_ORDER_DRAW_END_INDEX           (5)
#define VDP1_CMDT_ORDER_COUNT                    (VDP1_CMDT_ORDER_DRAW_END_INDEX + 1)

typedef struct {
	int16_vec2_t coords;
} render_state_t;

static vdp1_cmdt_list_t *_cmdt_list = NULL;
static vdp1_vram_partitions_t _vdp1_vram_partitions;

static smpc_peripheral_digital_t _digital;

/* The flare's texture, computed at start and written through the cache, which on the SH-2 is write-through, so no
 * flush is needed */
static uint16_t _flare[FLARE_SIZE * FLARE_SIZE];

static void _flare_compute(void);

static void _sync_render_handler(void *work);

static void _cmdt_list_init(void);
static void _cmdt_list_populate(void);

static inline uint16_t *_fb_offset_calc(uint32_t x, uint32_t y) __always_inline;

static void _flare_blend(int16_t flare_x, int16_t flare_y);

static void
_flare_compute(void)
{
	for (uint32_t y = 0; y < FLARE_SIZE; y++) {
		for (uint32_t x = 0; x < FLARE_SIZE; x++) {
			const int32_t dx = 2 * (int32_t)x - (FLARE_SIZE - 1);
			const int32_t dy = 2 * (int32_t)y - (FLARE_SIZE - 1);
			const int32_t d2 = dx * dx + dy * dy;

			const int32_t level = (d2 < FLARE_RADIUS_SQUARED) ?
			    (((FLARE_RADIUS_SQUARED - d2) * CHANNEL_MAX) / FLARE_RADIUS_SQUARED) : 0;
			/* Green, whiter towards the centre */
			const int32_t white = (level * level) / CHANNEL_MAX;

			/* A texel 0 is transparent */
			_flare[(y * FLARE_SIZE) + x] = (level == 0) ? 0 : RGB1555(1, white, level, white).raw;
		}
	}
}

int
main(void)
{
	render_state_t render_state;

	render_state.coords.x = 0;
	render_state.coords.y = 0;

	_flare_compute();

	_cmdt_list_init();

	/* Copy flare to VDP1 */
	scu_dma_transfer(0, _vdp1_vram_partitions.texture_base, _flare, sizeof(_flare));
	scu_dma_transfer_wait(0);

	vdp1_sync_render_set(_sync_render_handler, &render_state);

	uint32_t frame_count;
	frame_count = 0;

	while (true) {
		smpc_peripheral_process();
		smpc_peripheral_digital_port(1, &_digital);

		if ((_digital.pressed.raw & PERIPHERAL_DIGITAL_LEFT) != 0) {
			render_state.coords.x -= FLARE_STEP;
		} else if ((_digital.pressed.raw & PERIPHERAL_DIGITAL_RIGHT) != 0) {
			render_state.coords.x += FLARE_STEP;
		}

		if ((_digital.pressed.raw & PERIPHERAL_DIGITAL_UP) != 0) {
			render_state.coords.y -= FLARE_STEP;
		} else if ((_digital.pressed.raw & PERIPHERAL_DIGITAL_DOWN) != 0) {
			render_state.coords.y += FLARE_STEP;
		}

		/* The example clamps both to 512 - 64, so y reaches 448 and _flare_blend() writes past the frame buffer's
		 * 256 lines (#79): on the native emulator those writes come back 256 lines up, and the flare shows near
		 * the bottom of the screen while it should be off it.
		 * //? what the console does with a write to 25CC0000H-25CFFFFFH, which ST-013-R3's map gives nothing, is
		 * not measured. The sample keeps the flare on screen; the test's control is the example's own clamp */
#ifdef BLEND_CONTROL_EXAMPLE_CLAMP
		render_state.coords.x = clamp(render_state.coords.x, 0, FB_WIDTH - FLARE_SIZE);
		render_state.coords.y = clamp(render_state.coords.y, 0, FB_WIDTH - FLARE_SIZE);
#else
		render_state.coords.x = clamp(render_state.coords.x, 0, SCREEN_WIDTH - FLARE_SIZE);
		render_state.coords.y = clamp(render_state.coords.y, 0, SCREEN_HEIGHT - FLARE_SIZE);
#endif /* BLEND_CONTROL_EXAMPLE_CLAMP */

		vdp1_sync_cmdt_list_put(_cmdt_list, 0);
		vdp1_sync_render();

		if (frame_count == 0) {
			vdp2_sync();
		}

		vdp1_sync();
		vdp1_sync_wait();
		/* //? The native emulator changes the frame buffers at the end of the frame, after drawing a list written
		 * to PTMR since the VBLANK-OUT, and its manual erase falls on the buffer being drawn: the next list would
		 * wipe what the render callback blended before it is shown (proposed issue, #79). One more field lets the
		 * change go first. ST-013-R3 p.38-39 erases the buffer being displayed and changes in the next field, so the
		 * console needs no wait; not measured on one */
		vdp2_tvmd_vblank_in_next_wait(CHANGE_WAIT_FIELDS);
		frame_count++;
	}

	return 0;
}

void
user_init(void)
{
	smpc_peripheral_init();

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE),
	    RGB1555(1, 0, 0, 0));

	vdp2_sprite_priority_set(0, 7);

	vdp1_env_default_set();
	vdp1_vram_partitions_get(&_vdp1_vram_partitions);

	/* The example's: variable rate, capped at one frame every two fields. _flare_blend() runs in the render callback,
	 * from VBLANK-IN, and takes ~190 lines on the native emulator. Until #79 Janus ran that callback twice a frame
	 * here, adding the flare to itself. Until #437 the others were worse with it: with 0 the VBLANK-OUT handler
	 * waited for line 0 for ever and vdp1_sync_wait() never returned, and with -1 the pad was not read (Down held
	 * from 1000 to 1500 left the frame at 1600 as it was). Since #437 -1 moves the flare with it, and 0 returns in
	 * tests/vdp1_callback's long discs, not tried with this sample (vdp1.h, before vdp1_sync_render_set) */
	vdp1_sync_interval_set(-2);

	vdp2_tvmd_display_set();
}

static void
_cmdt_list_init(void)
{
	_cmdt_list = vdp1_cmdt_list_alloc(VDP1_CMDT_ORDER_COUNT);
	assert(_cmdt_list != NULL);

	_cmdt_list_populate();
}

static void
_cmdt_list_sprite_init(void)
{
	vdp1_cmdt_t * const cmdt = &_cmdt_list->cmdts[VDP1_CMDT_ORDER_SPRITE_INDEX];

	const vdp1_cmdt_draw_mode_t draw_mode = {
		.color_mode = 5
	};

	vdp1_cmdt_normal_sprite_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_char_size_set(cmdt, FLARE_SIZE, FLARE_SIZE);
	vdp1_cmdt_char_base_set(cmdt, (uint32_t)_vdp1_vram_partitions.texture_base);

	cmdt->cmd_xa = (-FLARE_SIZE / 2) - 1;
	cmdt->cmd_ya = (-FLARE_SIZE / 2) - 1;
}

static void
_cmdt_list_clear_init(void)
{
	static const vdp1_cmdt_draw_mode_t draw_mode = {
		.pre_clipping_disable = true
	};

	static const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(-(SCREEN_WIDTH / 2),     -(SCREEN_HEIGHT / 2)),
		INT16_VEC2_INITIALIZER( (SCREEN_WIDTH / 2) - 1, -(SCREEN_HEIGHT / 2)),
		INT16_VEC2_INITIALIZER( (SCREEN_WIDTH / 2) - 1,  (SCREEN_HEIGHT / 2) - 1),
		INT16_VEC2_INITIALIZER(-(SCREEN_WIDTH / 2),      (SCREEN_HEIGHT / 2) - 1),
	};

	static const rgb1555_t color = RGB1555(0, 0, 0, 0);

	vdp1_cmdt_t * const cmdt =
	    &_cmdt_list->cmdts[VDP1_CMDT_ORDER_CLEAR_POLYGON_INDEX];

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_color_set(cmdt, color);
	vdp1_cmdt_vtx_set(cmdt, points);
}

static void
_cmdt_list_populate(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2)
	};

	vdp1_env_preamble_populate(_cmdt_list->cmdts, &env_coords);

	_cmdt_list_clear_init();
	_cmdt_list_sprite_init();

	vdp1_cmdt_end_set(&_cmdt_list->cmdts[VDP1_CMDT_ORDER_DRAW_END_INDEX]);

	_cmdt_list->count = VDP1_CMDT_ORDER_COUNT;
}

static inline uint16_t * __always_inline
_fb_offset_calc(uint32_t x, uint32_t y)
{
	return (uint16_t *)VDP1_FB(((y * FB_WIDTH) + x) * sizeof(rgb1555_t));
}

static void
_flare_blend(int16_t flare_x, int16_t flare_y)
{
	/* Draw grey box */
	for (int32_t y = 0; y < FLARE_SIZE; y++) {
		volatile rgb1555_t *fb = (volatile rgb1555_t *)_fb_offset_calc(0, y);

		for (int32_t x = 0; x < FLARE_SIZE; x++, fb++) {
			fb->raw = GREY_BOX;
		}
	}

	for (int32_t y = 0; y < FLARE_SIZE; y++) {
		volatile rgb1555_t *fb =
		    (volatile rgb1555_t *)_fb_offset_calc(flare_x, flare_y + y);

		const rgb1555_t *texel =
		    (const rgb1555_t *)&_flare[y * FLARE_SIZE];

		for (int32_t x = 0; x < FLARE_SIZE; x++, fb++, texel++) {
			const rgb1555_t src_pixel = (rgb1555_t)*texel;

			if (src_pixel.raw == 0x0000) {
				continue;
			}

			const rgb1555_t fb_pixel = *fb;

			if (!fb_pixel.msb) {
				*fb = src_pixel;
			} else {
				const uint16_t fb_raw = fb_pixel.raw;
				const uint16_t src_raw = src_pixel.raw;

				const uint16_t fb_r = fb_raw & CHANNEL_MAX;
				const uint16_t fb_g = fb_raw & (CHANNEL_MAX << 5);
				const uint16_t fb_b = fb_raw & (CHANNEL_MAX << 10);

				const uint16_t src_r = src_raw & CHANNEL_MAX;
				const uint16_t src_g = src_raw & (CHANNEL_MAX << 5);
				const uint16_t src_b = src_raw & (CHANNEL_MAX << 10);

				const uint16_t r = min(src_r + fb_r, CHANNEL_MAX);
				const uint16_t g = min(src_g + fb_g, CHANNEL_MAX << 5);
				const uint16_t b = min(src_b + fb_b, CHANNEL_MAX << 10);

				fb->raw = (0x8000 | b | g | r);
			}
		}
	}
}

static void
_sync_render_handler(void *work)
{
	render_state_t * const render_state = work;

	_flare_blend(render_state->coords.x, render_state->coords.y);
}
