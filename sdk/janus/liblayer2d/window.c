/**
 *    Name:         window.c
 *    Description:  Windows (#127): W0 and W1 as rectangles or line tables, the sprite window, and each screen's
 *                  transparent process window byte, written to Janus's VDP2 register shadow (vdp2_regs_get).
 *    Version:      0.1.1
 *    Created:      23-11-2026
 *    Modified:     24-11-2026
 *                  16-12-2026 (0.1.1: a line table the frame's list has no room for stays pending, #823)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>

#include <vdp.h>
#include <vdp2/map.h>
#include <vdp2/vram.h>

#include "window.h"

// The VDP2 VRAM's first address and its size (Janus's vdp2/vram.h, 4 Mbits a VDP2, p. 3).
#define WINDOW_VRAM_BASE VDP2_VRAM_ADDR(0, 0)

// TVMD's HRESO2-0 (bits 2-0, p. 16): bit 1 hi-res, bit 2 the exclusive monitor.
#define WINDOW_TVMD_HRESO_MASK 0x0007
#define WINDOW_HRESO_HIRES 0x0002
#define WINDOW_HRESO_EXCLUSIVE 0x0004
// TVMD's LSMD1-0 (bits 7-6, p. 16): 11B is double-density interlace.
#define WINDOW_TVMD_LSMD_SHIFT 6
#define WINDOW_TVMD_LSMD_MASK 0x3
#define WINDOW_LSMD_DOUBLE_DENSITY 0x3

// Table 8.1 (p. 182; its copy on p. 369): the horizontal coordinate bits by display mode. Normal: bits 9-1 are
// H8-H0, bit 0 invalid. Hi-res: bits 9-0 are H9-H0. Exclusive normal: bits 8-0 are H8-H0, bit 9 invalid.
// Exclusive hi-res: bits 9-1 are H9-H1, bit 0 invalid.
#define WINDOW_X_NORMAL_SHIFT 1
#define WINDOW_X_NORMAL_MAX 0x1FF
#define WINDOW_X_HIRES_MAX 0x3FF
#define WINDOW_X_EXCLUSIVE_NORMAL_MAX 0x1FF
#define WINDOW_X_EXCLUSIVE_HIRES_MASK 0x3FE
// Table 8.2 (p. 183): the vertical coordinate is V8-V0, bits 8-0; in double-density interlace of the normal
// and hi-res modes bit 0 is invalid and bits 8-1 are the field's line, the frame's line shifted right by one, so
// the frame's line with bit 0 clear.
#define WINDOW_Y_MAX 0x1FF
#define WINDOW_Y_DOUBLE_DENSITY_MASK 0x1FE

// A transparent process window byte (WCTLA to WCTLC, pp. 193-197): the same bits in each.
#define WINDOW_WCTL_W0A 0x01
#define WINDOW_WCTL_W0E 0x02
#define WINDOW_WCTL_W1A 0x04
#define WINDOW_WCTL_W1E 0x08
#define WINDOW_WCTL_SWA 0x10
#define WINDOW_WCTL_SWE 0x20
#define WINDOW_WCTL_LOG 0x80
#define WINDOW_WCTL_HIGH_SHIFT 8
#define WINDOW_WCTL_LOW_MASK 0x00FF

// The line window table address registers (LWTA0, LWTA1, p. 186): bit 15 of the upper word is the line window
// enable (W0LWE, W1LWE), bits 2-0 the address's bits 18-16 (in words), the lower word its bits 15-1; the lead
// address is the 18-bit value times 4, so a multiple of 4.
#define WINDOW_LWTA_ENABLE 0x8000
#define WINDOW_LWTA_UPPER_MASK 0x0007
#define WINDOW_LWTA_UPPER_SHIFT 17
#define WINDOW_LWTA_LOWER_MASK 0xFFFE
#define WINDOW_LWTA_ALIGN 4
// Each line of the table is two words, its start and end coordinates (Figure 8.4, p. 185).
#define WINDOW_LINE_WORDS 2
#define WINDOW_LINE_BYTES 4

// SPCTL (p. 188): the sprite type in bits 3-0, SPWINEN bit 4, SPCLMD bit 5. The sprite window needs SPCLMD 0
// and a type from 2 to 7 (p. 187).
#define WINDOW_SPCTL_TYPE_MASK 0x000F
#define WINDOW_SPCTL_SPWINEN 0x0010
#define WINDOW_SPCTL_SPCLMD 0x0020
#define WINDOW_SPRITE_TYPE_FIRST 2
#define WINDOW_SPRITE_TYPE_LAST 7

// The line tables window_lines_sync sends.
static struct {
	vdp2_vram_t vram;
	const uint16_t *table;
	uint32_t bytes;
} _lines[WINDOW_COUNT];

static uint16_t _x_encode(int16_t x);
static uint16_t _y_encode(int16_t y);
static uint16_t *_position(window_t window);
static void _lines_off(window_t window);

void
window_rect_set(window_t window, int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
	assert((window < WINDOW_COUNT) && "window: W0 or W1");
	assert((x0 <= x1) && (y0 <= y1) && "window: the start is up and left of the end");

	uint16_t * const position = _position(window);
	position[0] = _x_encode(x0);
	position[1] = _y_encode(y0);
	position[2] = _x_encode(x1);
	position[3] = _y_encode(y1);

	_lines_off(window);
}

void
window_lines_set(window_t window, vdp2_vram_t vram, uint16_t *table, const window_span_t *spans, int16_t y0,
    uint16_t count)
{
	assert((window < WINDOW_COUNT) && "window: W0 or W1");
	assert((table != NULL) && (spans != NULL) && (count >= 1));
	assert(((vram % WINDOW_LWTA_ALIGN) == 0) && "window: a line table's address is a multiple of 4 (p. 186)");
	assert((y0 >= 0) && "window: the first line is on the display");
	assert((vram >= WINDOW_VRAM_BASE + (uint32_t)y0 * WINDOW_LINE_BYTES) &&
	    "window: the table's lead address, vram - 4 * y0, is before VRAM");
	assert((vram + (uint32_t)count * WINDOW_LINE_BYTES <= WINDOW_VRAM_BASE + VDP2_VRAM_SIZE) &&
	    "window: the table runs past VRAM");

	for (uint16_t i = 0; i < count; i++) {
		assert((spans[i].x0 <= spans[i].x1) && "window: a span's start is left of its end");
		table[WINDOW_LINE_WORDS * i] = _x_encode(spans[i].x0);
		table[WINDOW_LINE_WORDS * i + 1] = _x_encode(spans[i].x1);
	}

	// The vertical extent is still the window position's: the table holds only horizontal coordinates (Figure
	// 8.4); the horizontal position registers are not read with the table on.
	//? Read from Figure 8.4: p. 184, where the normal line window is described, is a figure our copy lost. So the
	//? table's lines outside y0..y0 + count - 1, which this function does not write, are taken as never used; the
	//? native emulator reads them and keeps them outside by WPSY/WPEY. Not measured on a console.
	uint16_t * const position = _position(window);
	position[0] = 0;
	position[1] = _y_encode(y0);
	position[2] = 0;
	position[3] = _y_encode((int16_t)(y0 + count - 1));

	const uint32_t lead = (vram - WINDOW_VRAM_BASE) - (uint32_t)y0 * WINDOW_LINE_BYTES;
	const uint16_t upper = WINDOW_LWTA_ENABLE | ((lead >> WINDOW_LWTA_UPPER_SHIFT) & WINDOW_LWTA_UPPER_MASK);
	const uint16_t lower = (lead >> 1) & WINDOW_LWTA_LOWER_MASK;

	vdp2_ioregs_t * const regs = vdp2_regs_get();
	if (window == WINDOW_W0) {
		regs->lwta0u = upper;
		regs->lwta0l = lower;
	} else {
		regs->lwta1u = upper;
		regs->lwta1l = lower;
	}

	_lines[window].vram = vram;
	_lines[window].table = table;
	_lines[window].bytes = (uint32_t)count * WINDOW_LINE_BYTES;
}

void
window_lines_sync(void)
{
	for (uint32_t w = 0; w < WINDOW_COUNT; w++) {
		if (_lines[w].bytes == 0) {
			continue;
		}

		// Refused, the list without room (#809): the table stays pending, and a later call queues it (#823)
		if (vdp_dma_enqueue((void *)_lines[w].vram, _lines[w].table, _lines[w].bytes)) {
			_lines[w].bytes = 0;
		}
	}
}

void
window_screen_set(window_screen_t screen, const window_use_t *use)
{
	assert((screen < WINDOW_SCREEN_COUNT) && "window: NBG0-NBG3, RBG0, the sprite or the rotation parameter window");
	assert(((screen != WINDOW_SCREEN_ROTATION) || (use == NULL) || !use->sprite) ||
	    !"window: the rotation parameter window takes W0 and W1, not the sprite window (p. 193)");

	uint16_t byte = 0;

	if ((use != NULL) && (use->w0 || use->w1 || use->sprite)) {
		if (use->w0) {
			byte |= WINDOW_WCTL_W0E | ((use->w0_area == WINDOW_AREA_OUTSIDE) ? WINDOW_WCTL_W0A : 0);
		}
		if (use->w1) {
			byte |= WINDOW_WCTL_W1E | ((use->w1_area == WINDOW_AREA_OUTSIDE) ? WINDOW_WCTL_W1A : 0);
		}
		if (use->sprite) {
			byte |= WINDOW_WCTL_SWE | ((use->sprite_area == WINDOW_AREA_OUTSIDE) ? WINDOW_WCTL_SWA : 0);
		}
		if (use->logic == WINDOW_LOGIC_AND) {
			byte |= WINDOW_WCTL_LOG;
		}
	}

	// NBG0, NBG2 and RBG0 have the lower byte of WCTLA, WCTLB and WCTLC, NBG1, NBG3 and the sprite the upper one.
	vdp2_ioregs_t * const regs = vdp2_regs_get();
	// The rotation parameter window has WCTLD's lower byte, its bits laid out as the others' (p. 193).
	uint16_t * const wctl = (screen <= WINDOW_SCREEN_NBG1) ? &regs->wctla :
	    ((screen <= WINDOW_SCREEN_NBG3) ? &regs->wctlb :
	    ((screen == WINDOW_SCREEN_ROTATION) ? &regs->wctld : &regs->wctlc));

	if ((screen == WINDOW_SCREEN_NBG1) || (screen == WINDOW_SCREEN_NBG3) || (screen == WINDOW_SCREEN_SPRITE)) {
		*wctl = (uint16_t)((*wctl & WINDOW_WCTL_LOW_MASK) | (byte << WINDOW_WCTL_HIGH_SHIFT));
	} else {
		*wctl = (uint16_t)((*wctl & ~WINDOW_WCTL_LOW_MASK) | byte);
	}
}

void
window_sprite_mask_set(bool on)
{
	vdp2_ioregs_t * const regs = vdp2_regs_get();

	if (!on) {
		regs->spctl &= ~WINDOW_SPCTL_SPWINEN;
		return;
	}

	const uint16_t type = regs->spctl & WINDOW_SPCTL_TYPE_MASK;
	assert(((regs->spctl & WINDOW_SPCTL_SPCLMD) == 0) &&
	    "window: the sprite window needs the sprite data all palette, SPCLMD 0 (p. 187)");
	assert((type >= WINDOW_SPRITE_TYPE_FIRST) && (type <= WINDOW_SPRITE_TYPE_LAST) &&
	    "window: the sprite window needs a sprite type from 2 to 7 (p. 187)");
	(void)type;

	regs->spctl |= WINDOW_SPCTL_SPWINEN;
}

static uint16_t
_x_encode(int16_t x)
{
	const uint16_t hreso = vdp2_regs_get()->tvmd & WINDOW_TVMD_HRESO_MASK;

	assert((x >= 0) && "window: a coordinate is on the display");

	if ((hreso & WINDOW_HRESO_EXCLUSIVE) != 0) {
		if ((hreso & WINDOW_HRESO_HIRES) != 0) {
			assert((x <= WINDOW_X_HIRES_MAX) && "window: x beyond H9");
			//? Bit 0 is invalid: H0 cannot be set, so an odd x is the even one below it (Table 8.1).
			return (uint16_t)x & WINDOW_X_EXCLUSIVE_HIRES_MASK;
		}
		assert((x <= WINDOW_X_EXCLUSIVE_NORMAL_MAX) && "window: x beyond H8");
		return (uint16_t)x;
	}

	if ((hreso & WINDOW_HRESO_HIRES) != 0) {
		assert((x <= WINDOW_X_HIRES_MAX) && "window: x beyond H9");
		return (uint16_t)x;
	}

	assert((x <= WINDOW_X_NORMAL_MAX) && "window: x beyond H8");
	return (uint16_t)((uint16_t)x << WINDOW_X_NORMAL_SHIFT);
}

static uint16_t
_y_encode(int16_t y)
{
	const uint16_t tvmd = vdp2_regs_get()->tvmd;
	const uint16_t lsmd = (tvmd >> WINDOW_TVMD_LSMD_SHIFT) & WINDOW_TVMD_LSMD_MASK;

	assert((y >= 0) && (y <= WINDOW_Y_MAX) && "window: y beyond V8");

	if ((lsmd == WINDOW_LSMD_DOUBLE_DENSITY) && ((tvmd & WINDOW_HRESO_EXCLUSIVE) == 0)) {
		return (uint16_t)y & WINDOW_Y_DOUBLE_DENSITY_MASK;
	}

	return (uint16_t)y;
}

// WPSX0, WPSY0, WPEX0, WPEY0 or the same four of W1: consecutive in the register map (p. 181).
static uint16_t *
_position(window_t window)
{
	vdp2_ioregs_t * const regs = vdp2_regs_get();

	return (window == WINDOW_W0) ? &regs->wpsx0 : &regs->wpsx1;
}

static void
_lines_off(window_t window)
{
	vdp2_ioregs_t * const regs = vdp2_regs_get();

	if (window == WINDOW_W0) {
		regs->lwta0u &= ~WINDOW_LWTA_ENABLE;
	} else {
		regs->lwta1u &= ~WINDOW_LWTA_ENABLE;
	}

	_lines[window].bytes = 0;
}
