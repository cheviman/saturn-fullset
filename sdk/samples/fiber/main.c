/**
 *    Name:         main.c
 *    Description:  The libfiber sample (#738): the program and two fibers take turns, each painting the next band of
 *                  the back screen in its own colour when its turn comes, so the frame shows the order they ran in:
 *                  red, blue, green, red, blue, green. Red is a fiber that yields to the blue one, blue yields back
 *                  to the program (fiber_yield(NULL)), and the program paints green and yields to red again. The
 *                  control disc (FIBER_CONTROL) never yields, so only the program's bands are painted.
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <fiber.h>

#ifndef FIBER_CONTROL
#define FIBER_CONTROL 0
#endif

// What expected.json checks: change one, change the other. The 224 lines in seven bands of 32; six are painted, the
// seventh keeps the back screen's first colour, grey, as every band does before its turn.
#define SCREEN_LINES		224
#define BAND_LINES		32
#define BANDS_PAINTED		6
#define ROUNDS			(BANDS_PAINTED / 3)
#define COLOUR_UNPAINTED	RGB1555(1, 8, 8, 8)
#define COLOUR_RED		RGB1555(1, 31, 0, 0)
#define COLOUR_BLUE		RGB1555(1, 0, 0, 31)
#define COLOUR_GREEN		RGB1555(1, 0, 31, 0)

// The back screen's table, a colour a line, in VDP2 VRAM bank B1 below the word the samples keep the single colour in.
#define BACK_LINES_VRAM		VDP2_VRAM_ADDR(3, 0x01FC00)

// Each fiber's stack: libfiber rounds it up to a power of two between 16 and 4096 bytes. Painting a band takes a
// call and a loop, far less than this.
#define FIBER_STACK_BYTES	512

static rgb1555_t _lines[SCREEN_LINES];
static uint32_t _band;

static fiber_t _fiber_red;
static fiber_t _fiber_blue;

static void
_band_paint(rgb1555_t colour)
{
	for (uint32_t line = _band * BAND_LINES; line < ((_band + 1) * BAND_LINES); line++) {
		_lines[line] = colour;
	}

	_band++;
}

// A fiber's entry never returns: there is nothing to return to. Each turn it paints its band and gives the CPU away;
// the next fiber_yield that names it resumes it just after its own call.
static void
_red_entry(void)
{
	while (true) {
		_band_paint(COLOUR_RED);
		fiber_yield(&_fiber_blue);
	}
}

static void
_blue_entry(void)
{
	while (true) {
		_band_paint(COLOUR_BLUE);
		// NULL is the program itself: the context fiber_init saved.
		fiber_yield(NULL);
	}
}

void
main(void)
{
	for (uint32_t line = 0; line < SCREEN_LINES; line++) {
		_lines[line] = COLOUR_UNPAINTED;
	}

	fiber_init();

	if ((fiber_fiber_init(&_fiber_red, FIBER_STACK_BYTES, _red_entry) < 0) ||
	    (fiber_fiber_init(&_fiber_blue, FIBER_STACK_BYTES, _blue_entry) < 0)) {
		// No memory for a stack: the frame stays grey, which the check fails on.
		while (true) {
		}
	}

	for (uint32_t round = 0; round < ROUNDS; round++) {
#if !FIBER_CONTROL
		fiber_yield(&_fiber_red);
#else
		_band += 2;
#endif
		_band_paint(COLOUR_GREEN);
	}

	vdp2_scrn_back_buffer_set(BACK_LINES_VRAM, _lines, SCREEN_LINES);
	vdp2_scrn_back_sync();

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
