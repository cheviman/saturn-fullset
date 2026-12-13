/**
 *    Name:         main.c
 *    Description:  gamemath's rgb888_hsv_conv on the SH-2 (#734): every grey, a lattice of colors and a known
 *                  sequence of colors, each converted and printed over the master's SCI; color_hsv.py builds the same
 *                  colors and checks each hsv_t against Python's colorsys.
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The colors, in this order (color_hsv.py builds the same list):
 *    - GREY_COUNT greys, (k, k, k) for k from 0 to 255;
 *    - the lattice: each component at 0, LATTICE_STEP, ... 255, red outermost, blue innermost;
 *    - SEQUENCE_COUNT colors from the generator x' = x * 1664525 + 1013904223 modulo 2^32 (Numerical Recipes'
 *      constants) from SEQUENCE_SEED, one draw a color: red its top byte, green the next, blue the next.
 *    Lines: "inputs <count> <hash>", the hash h = h * 31 + c over each color's word c = r << 16 | g << 8 | b in order;
 *    "c <first index> <HHSSVV>..." with COLORS_A_LINE colors, each the hsv_t's h, s and v bytes. Each hsv_t is filled
 *    with UNWRITTEN before its call, so a byte the function doesn't write shows.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/color/hsv.h>
#include <gamemath/color/rgb888.h>

#define GREY_COUNT		256UL
/* The lattice: 0 to 255 in steps of LATTICE_STEP, LATTICE_SIDE values a component. */
#define LATTICE_STEP		51UL
#define LATTICE_SIDE		((255UL / LATTICE_STEP) + 1UL)
#define LATTICE_COUNT		(LATTICE_SIDE * LATTICE_SIDE * LATTICE_SIDE)
/* The sequence: a linear congruential generator (Numerical Recipes, 2nd ed., 7.1). */
#define SEQUENCE_COUNT		2048UL
#define SEQUENCE_SEED		0x2468ACE1UL
#define SEQUENCE_MUL		1664525UL
#define SEQUENCE_ADD		1013904223UL
#define SEQUENCE_R_AT		24U
#define SEQUENCE_G_AT		16U
#define SEQUENCE_B_AT		8U
#define BYTE_MASK		0xFFUL
#define HASH_MUL		31UL
#define COLORS_A_LINE		32UL
/* What each hsv_t byte holds before the call. */
#define UNWRITTEN		0xFFU

#define COLOR_COUNT		(GREY_COUNT + LATTICE_COUNT + SEQUENCE_COUNT)

typedef struct {
	uint8_t r;
	uint8_t g;
	uint8_t b;
} color_t;

/* Not const, and read through a volatile pointer: with -flto the compiler could work a call of constants out, and the
 * result would then not be the SH-2's. */
static color_t _colors[COLOR_COUNT];
static hsv_t _hsvs[COLOR_COUNT];

static void
_colors_build(void)
{
	uint32_t n = 0;

	for (uint32_t k = 0; k < GREY_COUNT; k++) {
		_colors[n++] = (color_t){ k, k, k };
	}

	for (uint32_t r = 0; r < LATTICE_SIDE; r++) {
		for (uint32_t g = 0; g < LATTICE_SIDE; g++) {
			for (uint32_t b = 0; b < LATTICE_SIDE; b++) {
				_colors[n++] = (color_t){ r * LATTICE_STEP, g * LATTICE_STEP, b * LATTICE_STEP };
			}
		}
	}

	uint32_t state = SEQUENCE_SEED;

	for (uint32_t k = 0; k < SEQUENCE_COUNT; k++) {
		state = (state * SEQUENCE_MUL) + SEQUENCE_ADD;

		_colors[n++] = (color_t){ (state >> SEQUENCE_R_AT) & BYTE_MASK, (state >> SEQUENCE_G_AT) & BYTE_MASK,
		    (state >> SEQUENCE_B_AT) & BYTE_MASK };
	}
}

int
main(void)
{
	_colors_build();

	volatile const color_t * const colors = _colors;
	uint32_t hash = 0;

	for (uint32_t i = 0; i < COLOR_COUNT; i++) {
		const rgb888_t rgb = RGB888(0, colors[i].r, colors[i].g, colors[i].b);

		_hsvs[i] = HSV(UNWRITTEN, UNWRITTEN, UNWRITTEN);
		rgb888_hsv_conv(&rgb, &_hsvs[i]);

		hash = (hash * HASH_MUL) + (((uint32_t)colors[i].r << 16) | ((uint32_t)colors[i].g << 8) | colors[i].b);
	}

	printf("inputs %lu %08lX\n", (unsigned long)COLOR_COUNT, (unsigned long)hash);

	for (uint32_t i = 0; i < COLOR_COUNT; i += COLORS_A_LINE) {
		printf("c %lu", (unsigned long)i);
		for (uint32_t j = i; (j < (i + COLORS_A_LINE)) && (j < COLOR_COUNT); j++) {
			printf(" %02X%02X%02X", (unsigned int)_hsvs[j].h, (unsigned int)_hsvs[j].s, (unsigned int)_hsvs[j].v);
		}
		printf("\n");
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
