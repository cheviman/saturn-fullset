/**
 *    Name:         back_lines.c
 *    Description:  A back colour a line (#127): the gradient table back_gradient_fill writes.
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>

#include "back_lines.h"

static uint16_t _channel(uint16_t top, uint16_t bottom, uint16_t k, uint16_t last);

void
back_gradient_fill(rgb1555_t *table, uint16_t count, rgb1555_t top, rgb1555_t bottom)
{
	assert((table != NULL) && (count >= 1));

	const uint16_t last = count - 1;

	for (uint16_t k = 0; k < count; k++) {
		table[k] = RGB1555(1, _channel(top.r, bottom.r, k, last), _channel(top.g, bottom.g, k, last),
		    _channel(top.b, bottom.b, k, last));
	}
}

// C99's division truncates toward 0, so entry last is bottom exactly.
static uint16_t
_channel(uint16_t top, uint16_t bottom, uint16_t k, uint16_t last)
{
	if (last == 0) {
		return top;
	}

	const int32_t delta = (int32_t)bottom - (int32_t)top;

	return (uint16_t)((int32_t)top + (delta * (int32_t)k) / (int32_t)last);
}
