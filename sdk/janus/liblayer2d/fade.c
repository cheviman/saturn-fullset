/**
 *    Name:         fade.c
 *    Description:  Fades (#127): the colour offset of the screens chosen stepped from one offset to another,
 *                  through Janus's vdp2_scrn_coff_set and vdp2_scrn_coff_rgb_set.
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>

#include <vdp2/scrn.h>

#include "fade.h"

// The screens CLOFEN has an enable bit for (p. 251), as vdp2_scrn_t bits.
#define FADE_SCREENS (VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1 | VDP2_SCRN_NBG2 | VDP2_SCRN_NBG3 | \
    VDP2_SCRN_RBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK)

const vdp2_scrn_coff_rgb_t FADE_RGB_NONE = { .r = 0, .g = 0, .b = 0 };
const vdp2_scrn_coff_rgb_t FADE_RGB_BLACK = { .r = FADE_TO_BLACK, .g = FADE_TO_BLACK, .b = FADE_TO_BLACK };
const vdp2_scrn_coff_rgb_t FADE_RGB_WHITE = { .r = FADE_TO_WHITE, .g = FADE_TO_WHITE, .b = FADE_TO_WHITE };

static bool _rgb_in_range(const vdp2_scrn_coff_rgb_t *rgb);
static int16_t _channel(int16_t from, int16_t to, uint16_t step, uint16_t steps);

void
fade_start(fade_t *fade, uint16_t screens, vdp2_scrn_coff_t select, const vdp2_scrn_coff_rgb_t *from,
    const vdp2_scrn_coff_rgb_t *to, uint16_t steps)
{
	assert(fade != NULL);
	assert((from != NULL) && (to != NULL));
	assert((screens != 0) && ((screens & ~FADE_SCREENS) == 0) &&
	    "fade: screens other than NBG0-NBG3, RBG0, the sprite and the back screen have no colour offset");
	assert(((select == VDP2_SCRN_COFF_A) || (select == VDP2_SCRN_COFF_B)) && "fade: offset A or B");
	assert(_rgb_in_range(from) && _rgb_in_range(to) && "fade: an offset channel is -256 to +255 (p. 253)");
	assert((steps >= 1) && "fade: at least one step");

	fade->screens = screens;
	fade->select = select;
	fade->from = *from;
	fade->to = *to;
	fade->steps = steps;
	fade->step = 0;

	for (uint16_t bit = 1; bit <= VDP2_SCRN_BACK; bit <<= 1) {
		if ((screens & bit) != 0) {
			vdp2_scrn_coff_set((vdp2_scrn_t)bit, select);
		}
	}

	const vdp2_scrn_coff_rgb_t offset = fade_offset_get(fade, 0);
	vdp2_scrn_coff_rgb_set(select, &offset);
}

bool
fade_step(fade_t *fade)
{
	assert(fade != NULL);

	if (fade->step >= fade->steps) {
		return false;
	}

	fade->step++;

	const vdp2_scrn_coff_rgb_t offset = fade_offset_get(fade, fade->step);
	vdp2_scrn_coff_rgb_set(fade->select, &offset);

	return true;
}

vdp2_scrn_coff_rgb_t
fade_offset_get(const fade_t *fade, uint16_t step)
{
	assert(fade != NULL);
	assert((step <= fade->steps) && "fade: step beyond the last");

	const vdp2_scrn_coff_rgb_t offset = {
		.r = _channel(fade->from.r, fade->to.r, step, fade->steps),
		.g = _channel(fade->from.g, fade->to.g, step, fade->steps),
		.b = _channel(fade->from.b, fade->to.b, step, fade->steps)
	};

	return offset;
}

void
fade_stop(const fade_t *fade)
{
	assert(fade != NULL);

	for (uint16_t bit = 1; bit <= VDP2_SCRN_BACK; bit <<= 1) {
		if ((fade->screens & bit) != 0) {
			vdp2_scrn_coff_unset((vdp2_scrn_t)bit);
		}
	}
}

static bool
_rgb_in_range(const vdp2_scrn_coff_rgb_t *rgb)
{
	return (rgb->r >= FADE_OFFSET_MIN) && (rgb->r <= FADE_OFFSET_MAX) &&
	    (rgb->g >= FADE_OFFSET_MIN) && (rgb->g <= FADE_OFFSET_MAX) &&
	    (rgb->b >= FADE_OFFSET_MIN) && (rgb->b <= FADE_OFFSET_MAX);
}

// C99's division truncates toward 0, so a step's channel never passes the one after it, and step steps is to.
static int16_t
_channel(int16_t from, int16_t to, uint16_t step, uint16_t steps)
{
	const int32_t delta = (int32_t)to - (int32_t)from;

	return (int16_t)(from + (delta * (int32_t)step) / (int32_t)steps);
}
