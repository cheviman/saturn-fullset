/**
 *    Name:         fade.c
 *    Description:  Fades (#127): the colour offset of the screens chosen stepped from one offset to another,
 *                  through Janus's vdp2_scrn_coff_set and vdp2_scrn_coff_rgb_set. And fades by mix (#1161): the line
 *                  colour screen under each screen that fades, at the screen's colour calculation ratio.
 *    Version:      0.3.0
 *    Created:      23-11-2026
 *    Modified:     29-12-2026 (0.3.0: three places for the back screen of a fade by mix, #1186);
 *                  29-12-2026 (0.2.0: the fade by mix, #1161);
 *                  23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>

#include <vdp2/cram.h>
#include <vdp2/map.h>
#include <vdp2/scrn.h>
#include <vdp2/sprite.h>

#include "fade.h"

// The screens CLOFEN has an enable bit for (p. 251), as vdp2_scrn_t bits.
#define FADE_SCREENS (VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1 | VDP2_SCRN_NBG2 | VDP2_SCRN_NBG3 | \
    VDP2_SCRN_RBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK)

// The screens that mix by their own colour calculation and have one ratio: vdp2_scrn_t's bits 0 to 4.
#define FADE_PLANES (VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1 | VDP2_SCRN_NBG2 | VDP2_SCRN_NBG3 | VDP2_SCRN_RBG0)

// CCCTL (ST-058-R2 pp. 240-241): the planes' enable bits are bits 0 to 4, as vdp2_scrn_t's; the sprite's is bit 6.
// CCMD (8), CCRTMD (9), EXCCEN (10) and BOKEN (15) must be 0: ratio by the top image, two images.
#define CCCTL_PLANES		0x001F
#define CCCTL_SPCCEN		0x0040
#define CCCTL_OTHER_MODES	0x8700
// LNCLEN (p. 231): bits 0 to 4 are the planes', bit 5 the sprite's, as vdp2_scrn_t's.
#define LNCLEN_SCREENS		0x003F
// CLOFEN and CLOFSL (pp. 251-252): the back screen's bit is 5.
#define CLOF_BACK		0x0020
// SPCTL (p. 207): SPCCCS bits 13-12 and SPCCN bits 10-8.
#define SPCTL_CONDITION		0x3700
// The sprite's condition that takes every dot: priority number <= 7, the largest (p. 205).
#define SPRITE_CONDITION_NUMBER	7
#define SPRITE_REGISTERS	8
// Colour RAM's entries (p. 43): 1024 in modes 0 and 2, 2048 in mode 1; mode 2's are two words.
#define CRAM_ENTRIES		1024
#define CRAM_ENTRIES_MODE_1	2048
// A colour calculation ratio n is n + 1 of 32 parts of the second image (pp. 243-244), and the parts of a channel a
// 5-bit word holds: its high 5 bits (p. 43).
#define CHANNELS		3
#define CHANNEL_HIGH		0xF8
#define CHANNEL_LOW		0x07

const vdp2_scrn_coff_rgb_t FADE_RGB_NONE = { .r = 0, .g = 0, .b = 0 };
const vdp2_scrn_coff_rgb_t FADE_RGB_BLACK = { .r = FADE_TO_BLACK, .g = FADE_TO_BLACK, .b = FADE_TO_BLACK };
const vdp2_scrn_coff_rgb_t FADE_RGB_WHITE = { .r = FADE_TO_WHITE, .g = FADE_TO_WHITE, .b = FADE_TO_WHITE };

static bool _rgb_in_range(const vdp2_scrn_coff_rgb_t *rgb);
static void _mix_check(const fade_mix_t *mix);
static void _mix_sprite_put(const fade_mix_t *mix, const uint8_t *amounts, vdp2_scrn_t *lines);
static void _mix_back_put(fade_mix_t *mix, uint8_t amount);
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
	fade->mix = NULL;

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

	if (fade->mix != NULL) {
		fade_mix_put(fade->mix, fade_mix_amount_get(fade, 0, fade->step),
		    fade_mix_amount_get(fade, 1, fade->step));
		return true;
	}

	const vdp2_scrn_coff_rgb_t offset = fade_offset_get(fade, fade->step);
	vdp2_scrn_coff_rgb_set(fade->select, &offset);

	return true;
}

vdp2_scrn_coff_rgb_t
fade_offset_get(const fade_t *fade, uint16_t step)
{
	assert(fade != NULL);
	assert((fade->mix == NULL) && "fade: a fade by mix has amounts, not offsets (fade_mix_amount_get)");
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

	if (fade->mix != NULL) {
		fade_mix_end(fade->mix);
		return;
	}

	for (uint16_t bit = 1; bit <= VDP2_SCRN_BACK; bit <<= 1) {
		if ((fade->screens & bit) != 0) {
			vdp2_scrn_coff_unset((vdp2_scrn_t)bit);
		}
	}
}

void
fade_mix_begin(fade_mix_t *mix)
{
	_mix_check(mix);

	const vdp2_cram_mode_t mode = vdp2_cram_mode_get();

	assert((mix->line_cram < ((mode == VDP2_CRAM_MODE_1) ? CRAM_ENTRIES_MODE_1 : CRAM_ENTRIES)) &&
	    "fade_mix: line_cram is past colour RAM's entries in this mode");

	// The target as the chip reads it: a 5-bit colour RAM adds three 0 bits below (p. 43).
	const uint8_t mask = (mode == VDP2_CRAM_MODE_2) ? (CHANNEL_HIGH | CHANNEL_LOW) : CHANNEL_HIGH;

	mix->target[0] = mix->color.r & mask;
	mix->target[1] = mix->color.g & mask;
	mix->target[2] = mix->color.b & mask;

	if (mode == VDP2_CRAM_MODE_2) {
		rgb888_t entry = mix->color;
		entry.cc = 0;
		// An entry is two words (Figure 3.10, p. 44), and VDP2_CRAM_ADDR counts words.
		*(volatile uint32_t *)VDP2_CRAM_ADDR(mix->line_cram * 2) = entry.raw;
	} else {
		*(volatile uint16_t *)VDP2_CRAM_ADDR(mix->line_cram) =
		    RGB888_RGB1555(0, mix->color.r, mix->color.g, mix->color.b).raw;
	}

	vdp2_scrn_lncl_color_set(mix->line_vram, mix->line_cram);

	const uint16_t screens = mix->groups[0].screens | mix->groups[1].screens;

	if ((screens & VDP2_SCRN_SPRITE) != 0) {
		mix->sprite_condition = vdp2_regs_get()->spctl & SPCTL_CONDITION;
		vdp2_sprite_cc_condition_set(VDP2_SPRITE_CC_PRIORITY_LE, SPRITE_CONDITION_NUMBER);
	}

	// Not reset: after fade_mix_end and a vdp2_sync this is the place that isn't shown.
	mix->back_place %= FADE_MIX_BACK_PLACES;
	fade_mix_put(mix, mix->groups[0].from, mix->groups[1].from);
}

void
fade_mix_put(fade_mix_t *mix, uint8_t first, uint8_t second)
{
	assert(mix != NULL);
	assert((first <= FADE_MIX_WHOLE) && (second <= FADE_MIX_WHOLE) && "fade_mix: an amount is 0 to 32");

	const uint8_t amounts[FADE_MIX_GROUPS] = { first, second };
	vdp2_scrn_t lines = VDP2_SCRN_NONE;

	for (uint32_t i = 0; i < FADE_MIX_GROUPS; i++) {
		for (uint16_t bit = 1; bit <= VDP2_SCRN_RBG0; bit <<= 1) {
			if ((mix->groups[i].screens & bit) == 0) {
				continue;
			}
			if (amounts[i] == 0) {
				vdp2_scrn_cc_unset((vdp2_scrn_t)bit);
				continue;
			}
			vdp2_scrn_cc_ratio_set((vdp2_scrn_t)bit, amounts[i] - 1);
			vdp2_scrn_cc_set((vdp2_scrn_t)bit);
			lines = (vdp2_scrn_t)(lines | bit);
		}
	}

	_mix_sprite_put(mix, amounts, &lines);
	vdp2_scrn_lncl_set(lines);

	for (uint32_t i = 0; i < FADE_MIX_GROUPS; i++) {
		if ((mix->groups[i].screens & VDP2_SCRN_BACK) != 0) {
			_mix_back_put(mix, amounts[i]);
		}
	}
}

void
fade_mix_end(fade_mix_t *mix)
{
	assert(mix != NULL);

	const uint16_t screens = mix->groups[0].screens | mix->groups[1].screens;

	for (uint16_t bit = 1; bit <= VDP2_SCRN_SPRITE; bit <<= 1) {
		if ((screens & bit) != 0) {
			vdp2_scrn_cc_unset((vdp2_scrn_t)bit);
		}
	}
	vdp2_scrn_lncl_set(VDP2_SCRN_NONE);

	if ((screens & VDP2_SCRN_SPRITE) != 0) {
		vdp2_ioregs_t * const regs = vdp2_regs_get();
		regs->spctl = (uint16_t)((regs->spctl & (uint16_t)~SPCTL_CONDITION) | mix->sprite_condition);
	}
	if ((screens & VDP2_SCRN_BACK) != 0) {
		_mix_back_put(mix, 0);
		vdp2_scrn_coff_unset(VDP2_SCRN_BACK);
	}
}

void
fade_mix_start(fade_t *fade, fade_mix_t *mix, uint16_t steps)
{
	assert(fade != NULL);
	assert((steps >= 1) && "fade: at least one step");

	fade_mix_begin(mix);

	*fade = (fade_t){
		.screens = mix->groups[0].screens | mix->groups[1].screens,
		.steps = steps,
		.mix = mix
	};
}

uint8_t
fade_mix_amount_get(const fade_t *fade, uint32_t group, uint16_t step)
{
	assert((fade != NULL) && (fade->mix != NULL));
	assert((group < FADE_MIX_GROUPS) && "fade_mix: groups are 0 and 1");
	assert((step <= fade->steps) && "fade: step beyond the last");

	return (uint8_t)_channel(fade->mix->groups[group].from, fade->mix->groups[group].to, step, fade->steps);
}

// What a fade by mix takes must be free: the screens' colour calculation, the line colour screen, the two-image
// ratio-by-top mode and the back screen's offset.
static void
_mix_check(const fade_mix_t *mix)
{
	assert(mix != NULL);

	const uint16_t first = mix->groups[0].screens;
	const uint16_t second = mix->groups[1].screens;
	const uint16_t screens = first | second;

	assert((first != 0) && ((screens & ~FADE_SCREENS) == 0) &&
	    "fade_mix: the first group names a screen; NBG0-NBG3, RBG0, the sprite and the back screen");
	assert(((first & second & ~VDP2_SCRN_SPRITE) == 0) && "fade_mix: a screen but the sprite is in one group");

	for (uint32_t i = 0; i < FADE_MIX_GROUPS; i++) {
		const fade_mix_group_t * const group __unused = &mix->groups[i];

		assert((((group->screens & VDP2_SCRN_SPRITE) != 0) == (group->sprite_ratios != 0)) &&
		    "fade_mix: sprite_ratios names registers when the sprite is in screens, and only then");
		assert((group->from <= FADE_MIX_WHOLE) && (group->to <= FADE_MIX_WHOLE) &&
		    "fade_mix: an amount is 0 to 32");
	}
	assert(((mix->groups[0].sprite_ratios & mix->groups[1].sprite_ratios) == 0) &&
	    "fade_mix: a sprite ratio register is in one group");

	const vdp2_ioregs_t * const regs = vdp2_regs_get();
	const uint16_t mixed = (regs->ccctl & CCCTL_PLANES) |
	    (((regs->ccctl & CCCTL_SPCCEN) != 0) ? VDP2_SCRN_SPRITE : 0);
	const uint16_t taken __unused = mixed & screens;

	assert(((taken & VDP2_SCRN_NBG0) == 0) && "fade_mix: NBG0 already has a mix (its colour calculation is on)");
	assert(((taken & VDP2_SCRN_NBG1) == 0) && "fade_mix: NBG1 already has a mix (its colour calculation is on)");
	assert(((taken & VDP2_SCRN_NBG2) == 0) && "fade_mix: NBG2 already has a mix (its colour calculation is on)");
	assert(((taken & VDP2_SCRN_NBG3) == 0) && "fade_mix: NBG3 already has a mix (its colour calculation is on)");
	assert(((taken & VDP2_SCRN_RBG0) == 0) && "fade_mix: RBG0 already has a mix (its colour calculation is on)");
	assert(((taken & VDP2_SCRN_SPRITE) == 0) &&
	    "fade_mix: the sprite already has a mix (its colour calculation is on)");
	assert(((regs->lnclen & LNCLEN_SCREENS) == 0) &&
	    "fade_mix: the line colour screen is already inserted under a screen (LNCLEN)");
	assert(((regs->ccctl & CCCTL_OTHER_MODES) == 0) &&
	    "fade_mix: colour calculation by ratio of the top image only, without extended or gradation");

	if ((screens & VDP2_SCRN_BACK) != 0) {
		assert(((mix->back_offset == VDP2_SCRN_COFF_A) || (mix->back_offset == VDP2_SCRN_COFF_B)) &&
		    "fade_mix: offset A or B");
		// A place left at 0, as by an initializer of two, is no VDP2 VRAM address.
		assert(((mix->back_vram[2] != 0) && (mix->back_vram[0] != mix->back_vram[1]) &&
		    (mix->back_vram[1] != mix->back_vram[2]) && (mix->back_vram[0] != mix->back_vram[2])) &&
		    "fade_mix: three places for the back screen");

		const uint16_t selected __unused = (mix->back_offset == VDP2_SCRN_COFF_B) ? regs->clofsl : (uint16_t)~regs->clofsl;

		assert(((regs->clofen & selected & ~CLOF_BACK) == 0) &&
		    "fade_mix: another screen selects back_offset, whose registers the fade writes");
	}
}

// The eight ratio registers: a group's amount in those it names, ratio 0 in the rest, as they are the sprites that
// don't fade. A ratio of 0 is one part of 32 (p. 243), so with no amount the sprite doesn't mix at all.
static void
_mix_sprite_put(const fade_mix_t *mix, const uint8_t *amounts, vdp2_scrn_t *lines)
{
	bool used = false;
	bool mixes = false;

	for (uint32_t i = 0; i < FADE_MIX_GROUPS; i++) {
		if ((mix->groups[i].screens & VDP2_SCRN_SPRITE) != 0) {
			used = true;
			mixes = mixes || (amounts[i] != 0);
		}
	}
	if (!used) {
		return;
	}
	if (!mixes) {
		vdp2_scrn_cc_unset(VDP2_SCRN_SPRITE);
		return;
	}

	for (uint32_t i = 0; i < SPRITE_REGISTERS; i++) {
		uint8_t amount = 0;

		for (uint32_t j = 0; j < FADE_MIX_GROUPS; j++) {
			if ((mix->groups[j].sprite_ratios & (1U << i)) != 0) {
				amount = amounts[j];
			}
		}
		vdp2_sprite_cc_ratio_set((vdp2_sprite_register_t)i, (amount != 0) ? (amount - 1) : 0);
	}
	vdp2_scrn_cc_set(VDP2_SCRN_SPRITE);
	*lines = (vdp2_scrn_t)(*lines | VDP2_SCRN_SPRITE);
}

// The back screen's colour mixed here in the 8 bits the chip mixes the rest in: the word takes each channel's high 5
// and the offset its low 3, so it is the planes' result to the bit.
static void
_mix_back_put(fade_mix_t *mix, uint8_t amount)
{
	const uint8_t from[CHANNELS] = {
		(uint8_t)(mix->back_color.r << 3), (uint8_t)(mix->back_color.g << 3), (uint8_t)(mix->back_color.b << 3)
	};
	uint8_t channels[CHANNELS];

	for (uint32_t i = 0; i < CHANNELS; i++) {
		channels[i] = (uint8_t)((from[i] * (FADE_MIX_WHOLE - amount) + mix->target[i] * amount) / FADE_MIX_WHOLE);
	}

	const vdp2_scrn_coff_rgb_t rest = {
		.r = channels[0] & CHANNEL_LOW, .g = channels[1] & CHANNEL_LOW, .b = channels[2] & CHANNEL_LOW
	};
	vdp2_scrn_coff_rgb_set(mix->back_offset, &rest);
	vdp2_scrn_coff_set(VDP2_SCRN_BACK, mix->back_offset);

	vdp2_scrn_back_color_set(mix->back_vram[mix->back_place],
	    RGB888_RGB1555(1, channels[0], channels[1], channels[2]));
	mix->back_place = (uint8_t)((mix->back_place + 1) % FADE_MIX_BACK_PLACES);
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
