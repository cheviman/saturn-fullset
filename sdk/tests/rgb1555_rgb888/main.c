/**
 *    Name:         main.c
 *    Description:  gamemath's 5-bit to 8-bit colour widening on the SH-2 (#44): RGB1555_RGB888 and
 *                  rgb1555_rgb888_conv for every 5-bit value of each channel, printed over the master's SCI;
 *                  rgb1555_rgb888.py reads them from --sci-out and checks each channel against x << 3 | x >> 2.
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A line is "<v> <rgb1555> <macro> <conv>": v in decimal, the 1555 colour's raw word in four hex digits, and the
 *    raw 888 words that RGB1555_RGB888 and rgb1555_rgb888_conv gave, in eight. Line v has red v, green 31 - v and
 *    blue 7v modulo 32: each channel goes through all 32 values over the 32 lines (7 is odd, so 7v modulo 32 is a
 *    permutation). Green never equals another channel on a line, and red equals blue only at v = 0 and 16, so a
 *    swapped channel shows.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

/* A 5-bit channel's values, 0 to 31. */
#define TEST_CHANNEL_VALUES	32
/* The blue channel's step, odd so that v times it modulo 32 visits every value once. */
#define TEST_BLUE_STEP		7

int
main(void)
{
	for (uint32_t v = 0; v < TEST_CHANNEL_VALUES; v++) {
		/* volatile: the widening is computed by the SH-2 from values it reads, not folded by the compiler. */
		volatile uint32_t r = v;
		volatile uint32_t g = (TEST_CHANNEL_VALUES - 1) - v;
		volatile uint32_t b = (v * TEST_BLUE_STEP) % TEST_CHANNEL_VALUES;

		const rgb1555_t c1555 = RGB1555(1, r, g, b);
		const rgb888_t by_macro = RGB1555_RGB888(1, r, g, b, 0);
		rgb888_t by_conv;

		rgb1555_rgb888_conv(&c1555, &by_conv);

		printf("%lu %04X %08lX %08lX\n", (unsigned long)v, (unsigned int)c1555.raw,
		    (unsigned long)by_macro.raw, (unsigned long)by_conv.raw);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
