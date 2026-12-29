/**
 *    Name:         lamp.c
 *    Description:  The baked lamps that change (#1010): a group's level, in the lookup tables its faces are drawn with.
 *                  satasset makes the tables (tools/asset/model.c) and mic3d.h says what a level means.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.1.1: its calls stop while a list is posted, #1140)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include "internal.h"

// CMDCOLR's and CMDSRCA's unit (ST-013-R3 6.4, p. 99) and the lookup table's boundary (5.2, p. 62).
#define TABLE_ADDRESS_UNIT	8
#define TABLE_BOUNDARY		0x20

// 65536 / 31: a channel of the light over its most, in 16 bits of fraction.
#define CHANNEL_INVERSE		2114
#define FRACTION_BITS		16
#define FRACTION_HALF		(1UL << (FRACTION_BITS - 1))

static_assert(LAMP_LEVEL_MAX == (1 << 8));
#define LEVEL_BITS		8

static inline uint32_t __always_inline
_channel_scale(uint32_t color, uint32_t taken)
{
	return (color - (((color * taken) + FRACTION_HALF) >> FRACTION_BITS));
}

void
lamp_group_set(const lamp_table_t *tables, uint32_t count, vdp1_vram_t vram_base, uint32_t level)
{
	POSTED_CHECK();

	assert(tables != NULL);
	assert((vram_base % TABLE_BOUNDARY) == 0);
	assert(level <= LAMP_LEVEL_MAX);

	const uint32_t off = LAMP_LEVEL_MAX - level;

	for (uint32_t t = 0; t < count; t++) {
		const lamp_table_t * const table = &tables[t];
		volatile uint16_t * const words =
		    (volatile uint16_t *)(vram_base + ((uint32_t)table->vram_index * TABLE_ADDRESS_UNIT));

		// What the level takes of each channel, 0 to 65534 of 65536
		const uint32_t red = (table->light.r * off * CHANNEL_INVERSE) >> LEVEL_BITS;
		const uint32_t green = (table->light.g * off * CHANNEL_INVERSE) >> LEVEL_BITS;
		const uint32_t blue = (table->light.b * off * CHANNEL_INVERSE) >> LEVEL_BITS;

		for (uint32_t i = 0; i < (sizeof(table->colors) / sizeof(table->colors[0])); i++) {
			rgb1555_t color = table->colors[i];

			// The transparent code stays: 0 less anything of it is 0, and so is its opaque bit
			color.r = _channel_scale(color.r, red);
			color.g = _channel_scale(color.g, green);
			color.b = _channel_scale(color.b, blue);

			words[i] = color.raw;
		}
	}
}
