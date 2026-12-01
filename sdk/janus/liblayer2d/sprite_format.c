/**
 *    Name:         sprite_format.c
 *    Description:  Sprites over planes (#126): the sprite type picked from a request, the priority registers, the
 *                  sprites' palettes in colour RAM, each sprite's colour word and the shadows' words and SDCTL
 *                  (sprite_format.h).
 *    Version:      0.1.1
 *    Created:      26-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page or figure.
 */

#include <assert.h>
#include <stddef.h>

#include <dbgio/dbgio.h>

#include <vdp2/cram.h>
#include <vdp2/map.h>
#include <vdp2/scrn.h>
#include <vdp2/sprite.h>

#include "sprite_format.h"

// The sprite types' fields (Figure 9.1, pp. 200-202): priority bits and their lowest bit, colour calculation ratio
// bits and theirs, the shadow bit's position (none: 0xFF), the dot colour data's bits. 16-bit words for 0 to 7, the
// word's low byte for 8 to F. Types C to F share SP and SC with the colour RAM address: their dot colour reaches
// the address's bit 7 (shared bits counted in dc_bits).
typedef struct _layout {
	uint8_t pr_bits;
	uint8_t pr_shift;
	uint8_t cc_bits;
	uint8_t cc_shift;
	uint8_t sd_shift;
	uint8_t dc_bits;
	bool shared;
} _layout_t;

#define _NO_SD			0xFF
#define _TYPES			16
#define _FIRST_BYTE_TYPE	8

static const _layout_t _LAYOUT[_TYPES] = {
	{ 2, 14, 3, 11, _NO_SD, 11, false },	// 0: PR1-0 15-14, CC2-0 13-11, DC10-0
	{ 3, 13, 2, 11, _NO_SD, 11, false },	// 1: PR2-0 15-13, CC1-0 12-11, DC10-0
	{ 1, 14, 3, 11, 15, 11, false },	// 2: SD 15, PR0 14, CC2-0 13-11, DC10-0
	{ 2, 13, 2, 11, 15, 11, false },	// 3: SD 15, PR1-0 14-13, CC1-0 12-11, DC10-0
	{ 2, 13, 3, 10, 15, 10, false },	// 4: SD 15, PR1-0 14-13, CC2-0 12-10, DC9-0
	{ 3, 12, 1, 11, 15, 11, false },	// 5: SD 15, PR2-0 14-12, CC0 11, DC10-0
	{ 3, 12, 2, 10, 15, 10, false },	// 6: SD 15, PR2-0 14-12, CC1-0 11-10, DC9-0
	{ 3, 12, 3, 9, 15, 9, false },		// 7: SD 15, PR2-0 14-12, CC2-0 11-9, DC8-0
	{ 1, 7, 0, 0, _NO_SD, 7, false },	// 8: PR0 7, DC6-0
	{ 1, 7, 1, 6, _NO_SD, 6, false },	// 9: PR0 7, CC0 6, DC5-0
	{ 2, 6, 0, 0, _NO_SD, 6, false },	// A: PR1-0 7-6, DC5-0
	{ 0, 0, 2, 6, _NO_SD, 6, false },	// B: CC1-0 7-6, DC5-0
	{ 1, 7, 0, 0, _NO_SD, 8, true },	// C: SP0 7, DC6-0
	{ 1, 7, 1, 6, _NO_SD, 8, true },	// D: SP0 7, SC0 6, DC5-0
	{ 2, 6, 0, 0, _NO_SD, 8, true },	// E: SP1-0 7-6, DC5-0
	{ 0, 0, 2, 6, _NO_SD, 8, true },	// F: SC1-0 7-6, DC5-0
};

// SPCTL (p. 207): SPTYPE bits 3-0, SPCLMD bit 5.
#define _SPCTL_TYPE_MASK	0x000FU
#define _SPCTL_SPCLMD		0x0020U
// CRAOFB (p. 217): SPCAOS bits 6-4, in 256-entry steps.
#define _CRAOFB_SPCAOS_SHIFT	4
#define _CRAOFB_SPCAOS_MASK	0x7U
#define _CRAM_BLOCK		256
// The priority numbers: 0 to 7 (p. 209); a request is 1 to 8 levels.
#define _PRIORITY_MAX		7
// The word's top bit, which SPCLMD 1 reads as RGB (Figure 9.2, p. 203).
#define _WORD_MSB		15
// The request's allowed dot colours: 2^4 to 2^11.
#define _DC_MIN_BITS		4
#define _DC_MAX_BITS		11
// A request's type: picked by the layer.
#define _PICK			0xFF
// The transparent shadow's word: the MSB alone (Figure 14.5, p. 259).
#define _TRANSPARENT_SHADOW	0x8000U
// SDCTL (p. 259): N0SDEN to R0SDEN, bits 0 to 4, are vdp2_scrn_t's NBG0 to RBG0 bits; BKSDEN is bit 5; TPSDSL bit 8.
#define _SDCTL_SCROLLS		(VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1 | VDP2_SCRN_NBG2 | VDP2_SCRN_NBG3 | VDP2_SCRN_RBG0)
#define _SDCTL_BKSDEN		0x0020U
#define _SDCTL_TPSDSL		0x0100U

static uint8_t
_bits_for(uint16_t count)
{
	uint8_t bits = 0;

	while ((1U << bits) < count) {
		bits++;
	}
	return bits;
}

// The type's fields as the request reads them: with RGB beside palette the word's top bit is the format's, so the
// field holding it loses that bit (Figure 9.2, p. 203).
static _layout_t
_usable(uint8_t type, bool rgb)
{
	_layout_t l = _LAYOUT[type];

	if (rgb) {
		if (l.sd_shift == _WORD_MSB) {
			l.sd_shift = _NO_SD;
		} else if ((l.pr_bits > 0) && ((l.pr_shift + l.pr_bits - 1) == _WORD_MSB)) {
			l.pr_bits--;
		}
	}
	return l;
}

static bool
_fits(uint8_t type, const sprite_format_request_t *r)
{
	const _layout_t l = _usable(type, r->rgb);

	if ((type >= _FIRST_BYTE_TYPE) != r->byte_dots) {
		return false;
	}
	return ((1U << l.pr_bits) >= r->priorities) && ((1U << l.cc_bits) >= r->ratios) &&
	    (l.dc_bits >= _bits_for(r->colours)) && (!r->shadow || (l.sd_shift != _NO_SD));
}

void
sprite_format_set(sprite_format_t *format, const sprite_format_request_t *request, const uint8_t *numbers,
    const uint16_t *palettes, uint16_t palette_words, uint16_t cram_region)
{
	assert((format != NULL) && (request != NULL) && (numbers != NULL));
	assert(((request->priorities >= 1) && (request->priorities <= SPRITE_FORMAT_LEVELS)) ||
	    !"sprite_format: 1 to 8 priority levels (S0PRIN to S7PRIN)");
	assert(((request->ratios >= 1) && (request->ratios <= SPRITE_FORMAT_LEVELS)) ||
	    !"sprite_format: 1 to 8 ratios (CCRSA to CCRSD)");
	assert(((_bits_for(request->colours) >= _DC_MIN_BITS) && (_bits_for(request->colours) <= _DC_MAX_BITS)) ||
	    !"sprite_format: palette colours from 16 to 2048");
	assert(!(request->byte_dots && request->rgb) ||
	    !"sprite_format: RGB dots in an 8-bit frame buffer (SPCLMD, p. 207)");
	assert(((cram_region % _CRAM_BLOCK) == 0) || !"sprite_format: the colour RAM region not on 256 entries");

	uint8_t type = _TYPES;

	for (uint8_t t = 0; t < _TYPES; t++) {
		if (_fits(t, request)) {
			type = t;
			break;
		}
	}
	assert((type < _TYPES) ||
	    !"sprite_format: no sprite type holds these priority levels, ratios, colours and shadow (Figure 9.1)");
	sprite_format_force(format, request, type, numbers, palettes, palette_words, cram_region);
}

void
sprite_format_force(sprite_format_t *format, const sprite_format_request_t *request, uint8_t type,
    const uint8_t *numbers, const uint16_t *palettes, uint16_t palette_words, uint16_t cram_region)
{
	assert((type < _TYPES) || !"sprite_format: a sprite type past F");
	assert(_fits(type, request) || !"sprite_format: the type can't hold what the request asks (Figure 9.1)");
	const _layout_t l = _usable(type, request->rgb);

	format->type = type;
	format->pr_bits = l.pr_bits;
	format->pr_shift = l.pr_shift;
	format->cc_bits = l.cc_bits;
	format->cc_shift = l.cc_shift;
	format->sd = (l.sd_shift != _NO_SD);
	format->sd_shift = format->sd ? l.sd_shift : 0;
	format->dc_bits = l.dc_bits;
	format->rgb = request->rgb;
	format->cram_region = cram_region;

	vdp2_ioregs_t * const regs = vdp2_regs_get();

	regs->spctl = (uint16_t)((regs->spctl & ~(_SPCTL_TYPE_MASK | _SPCTL_SPCLMD)) | type |
	    (request->rgb ? _SPCTL_SPCLMD : 0));
	for (uint8_t i = 0; i < request->priorities; i++) {
		assert((numbers[i] <= _PRIORITY_MAX) || !"sprite_format: a priority number past 7");
		vdp2_sprite_priority_set(i, numbers[i]);
	}
	regs->craofb = (uint16_t)((regs->craofb & ~(_CRAOFB_SPCAOS_MASK << _CRAOFB_SPCAOS_SHIFT)) |
	    (((cram_region / _CRAM_BLOCK) & _CRAOFB_SPCAOS_MASK) << _CRAOFB_SPCAOS_SHIFT));
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(cram_region);

	// The colour RAM the palettes take, told to dbgio before they are written (dbgio.h, #355); none when the
	// program writes its own.
	dbgio_vdp2_cram_claim(DBGIO_VDP2_CRAM_SPRITES, (vdp2_cram_t)VDP2_CRAM_ADDR(cram_region),
	    (vdp2_cram_t)VDP2_CRAM_ADDR(cram_region + ((palettes != NULL) ? palette_words : 0)));
	for (uint16_t i = 0; (palettes != NULL) && (i < palette_words); i++) {
		cram[i] = palettes[i];
	}
}

uint16_t
sprite_format_colour(const sprite_format_t *format, uint8_t priority, uint8_t ratio, uint16_t dot_colour,
    bool shadow)
{
	assert(format != NULL);
	assert((priority < (1U << format->pr_bits)) || !"sprite_format: a priority level past the type's bits");
	assert((ratio < (1U << format->cc_bits)) || !"sprite_format: a ratio past the type's bits");
	assert((!shadow || format->sd) || !"sprite_format: a shadow bit the type doesn't have");
	// Types C to F: the shared bits are the priority's and ratio's, so the dot colour keeps below them.
	const uint8_t dc_own = (format->type >= 0xC) ? (uint8_t)(8 - format->pr_bits - format->cc_bits) : format->dc_bits;

	assert((dot_colour < (1U << dc_own)) || !"sprite_format: a dot colour past the type's bits");

	return (uint16_t)(((uint32_t)priority << format->pr_shift) | ((uint32_t)ratio << format->cc_shift) |
	    ((shadow ? 1U : 0U) << format->sd_shift) | dot_colour);
}

uint16_t
sprite_format_normal_shadow(const sprite_format_t *format)
{
	assert(format != NULL);
	// Types C to F judge all eight bits, the shared ones among them (Figure 14.3: "1111111 0").
	return (uint16_t)(((1U << format->dc_bits) - 1U) & ~1U);
}

uint16_t
sprite_format_transparent_shadow(const sprite_format_t *format)
{
	assert(format != NULL);
	// The SD bit is the MSB on types 2 to 7 only, and only with palette dots alone (format->sd is false otherwise).
	assert((format->sd && (format->sd_shift == _WORD_MSB)) ||
	    !"sprite_format: a transparent shadow needs the shadow bit (types 2 to 7, no RGB, Figure 14.5)");
	return (uint16_t)_TRANSPARENT_SHADOW;
}

void
sprite_format_shadow_set(uint16_t screens, bool transparent)
{
	assert(((screens & ~(_SDCTL_SCROLLS | VDP2_SCRN_BACK)) == 0) ||
	    !"sprite_format: SDCTL names the scroll screens and the back screen only (p. 259)");
	vdp2_ioregs_t * const regs = vdp2_regs_get();

	regs->sdctl = (uint16_t)((screens & _SDCTL_SCROLLS) | (((screens & VDP2_SCRN_BACK) != 0) ? _SDCTL_BKSDEN : 0) |
	    (transparent ? _SDCTL_TPSDSL : 0));
}
