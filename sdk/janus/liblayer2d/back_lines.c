/**
 *    Name:         back_lines.c
 *    Description:  A back colour a line (#127): the gradient table back_gradient_fill writes.
 *    Version:      0.1.1
 *    Created:      23-11-2026
 *    Modified:     21-12-2026 (0.1.1: the channels stepped down the table, without three divisions a line, #929);
 *                  23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#include "back_lines.h"

// A channel down the table: its value moves a unit each time rest, k times the colours' distance less the units moved
// times last, reaches last. The units moved are then distance * k / last truncated, on either side, and at entry last
// they are the distance: bottom exactly (#929; a division a channel a line took 19,306 cycles for 224 on the native).
typedef struct {
	uint32_t distance;
	uint32_t rest;
	uint16_t unit;		// one of the channel in the colour's word, or minus one
} _channel_t;

static _channel_t
_channel(uint16_t top, uint16_t bottom, uint16_t one)
{
	const bool down = (bottom < top);

	return (_channel_t){ .distance = down ? (uint32_t)(top - bottom) : (uint32_t)(bottom - top),
	    .rest = 0, .unit = down ? (uint16_t)-one : one };
}

static inline uint16_t __attribute__((always_inline))
_channel_step(_channel_t *channel, uint32_t last, uint16_t color)
{
	channel->rest += channel->distance;
	while (channel->rest >= last) {
		channel->rest -= last;
		color = (uint16_t)(color + channel->unit);
	}

	return color;
}

void
back_gradient_fill(rgb1555_t *table, uint16_t count, rgb1555_t top, rgb1555_t bottom)
{
	assert((table != NULL) && (count >= 1));

	const uint32_t last = (uint32_t)count - 1;
	_channel_t r = _channel(top.r, bottom.r, RGB1555(0, 1, 0, 0).raw);
	_channel_t g = _channel(top.g, bottom.g, RGB1555(0, 0, 1, 0).raw);
	_channel_t b = _channel(top.b, bottom.b, RGB1555(0, 0, 0, 1).raw);
	uint16_t color = RGB1555(1, top.r, top.g, top.b).raw;

	table[0].raw = color;
	for (uint32_t k = 1; k <= last; k++) {
		color = _channel_step(&r, last, color);
		color = _channel_step(&g, last, color);
		color = _channel_step(&b, last, color);
		table[k].raw = color;
	}
}
