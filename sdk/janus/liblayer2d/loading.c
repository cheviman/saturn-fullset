/**
 *    Name:         loading.c
 *    Description:  The loading screen that moves by itself (#914): the pieces' step at each V-blank-in, written to
 *                  the VDP2's own registers over Janus's shadow, and the screen put back at the stop. A fade (#1187)
 *                  writes its colour offset to both.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.2.0: LOADING_FADE, loading_fade_to and loading_fade_done, #1187)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>

#include <cpu/intc.h>
#include <vdp.h>
#include <vdp2/fields.h>

#include "fade.h"
#include "loading.h"

// SR's interrupt mask that keeps every handler out (SH7604 Hardware Manual, SR's I3-I0): V-blank-in is level 15.
#define _MASK_ALL		15

// The VDP2's registers themselves (ST-058-R2, 1.3, p. 4: 25F80000H), beside their shadow vdp2_regs_shadow.
#define _REGS			((volatile vdp2_ioregs_t *)VDP2(0x0000))

// BGON's enable bits (p. 48), a scroll screen's at its number and RBG0's.
#define _BGON_RBG0		(1 << 4)
#define _SCROLL_SCREENS		(VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1 | VDP2_SCRN_NBG2 | VDP2_SCRN_NBG3)
#define _BLINK_SCREENS		(_SCROLL_SCREENS | VDP2_SCRN_RBG0 | VDP2_SCRN_SPRITE)
static_assert((VDP2_SCRN_NBG0 == (1 << 0)) && (VDP2_SCRN_NBG1 == (1 << 1)) && (VDP2_SCRN_NBG2 == (1 << 2)) &&
    (VDP2_SCRN_NBG3 == (1 << 3)), "BGON's bits are vdp2_scrn_t's");

// The pieces on, NULL when none are: the V-blank-in's while they are.
static loading_piece_t * volatile _pieces;
static uint32_t _count;
// loading_stop's, until the V-blank-in that gives the screen back.
static volatile bool _stopping;
static volatile uint32_t _fields;

static void
_scroll_write(const loading_piece_t *piece)
{
	const vdp2_ioregs_t * const shadow = &vdp2_regs_shadow;
	const fix16_t x = piece->scroll.at_x;
	const fix16_t y = piece->scroll.at_y;

	// A whole number and a fraction for NBG0 and NBG1, together a fix16_t as the shadow has them (sc0, p. 122), and
	// whole dots for the other two (p. 123).
	switch (piece->scroll.screen) {
	case VDP2_SCRN_NBG0: {
		const uint32_t at_x = (uint32_t)(shadow->sc0.x + x);
		const uint32_t at_y = (uint32_t)(shadow->sc0.y + y);

		_REGS->scxin0 = (uint16_t)(at_x >> 16);
		_REGS->scxdn0 = (uint16_t)at_x;
		_REGS->scyin0 = (uint16_t)(at_y >> 16);
		_REGS->scydn0 = (uint16_t)at_y;
		break;
	}
	case VDP2_SCRN_NBG1: {
		const uint32_t at_x = (uint32_t)(shadow->sc1.x + x);
		const uint32_t at_y = (uint32_t)(shadow->sc1.y + y);

		_REGS->scxin1 = (uint16_t)(at_x >> 16);
		_REGS->scxdn1 = (uint16_t)at_x;
		_REGS->scyin1 = (uint16_t)(at_y >> 16);
		_REGS->scydn1 = (uint16_t)at_y;
		break;
	}
	case VDP2_SCRN_NBG2:
		_REGS->scxn2 = (uint16_t)(shadow->scxn2 + (uint16_t)((uint32_t)x >> 16));
		_REGS->scyn2 = (uint16_t)(shadow->scyn2 + (uint16_t)((uint32_t)y >> 16));
		break;
	default:
		_REGS->scxn3 = (uint16_t)(shadow->scxn3 + (uint16_t)((uint32_t)x >> 16));
		_REGS->scyn3 = (uint16_t)(shadow->scyn3 + (uint16_t)((uint32_t)y >> 16));
		break;
	}
}

// BGON and the sprites' priority numbers as the shadow has them, but for the hidden screens. A priority of 0 doesn't
// show (PRISA to PRISD, p. 201), all eight of the sprites' at once: BGON has no bit for them.
static void
_hidden_write(uint32_t blinking, uint32_t hidden)
{
	const vdp2_ioregs_t * const shadow = &vdp2_regs_shadow;

	if ((blinking & ~VDP2_SCRN_SPRITE) != 0) {
		const uint32_t off = (hidden & _SCROLL_SCREENS) | (((hidden & VDP2_SCRN_RBG0) != 0) ? _BGON_RBG0 : 0);

		_REGS->bgon = (uint16_t)(shadow->bgon & ~off);
	}
	if ((blinking & VDP2_SCRN_SPRITE) != 0) {
		const bool off = ((hidden & VDP2_SCRN_SPRITE) != 0);

		_REGS->prisa = off ? 0 : shadow->prisa;
		_REGS->prisb = off ? 0 : shadow->prisb;
		_REGS->prisc = off ? 0 : shadow->prisc;
		_REGS->prisd = off ? 0 : shadow->prisd;
	}
}

// A fade's offset on the three channels, in the VDP2 and in the shadow, so a commit of the program's puts the same one
// there and it stays when the piece goes (#1187). COAR, COAG, COAB and COBR, COBG, COBB: 180114H to 18011EH, 9 bits,
// two's complement (ST-058-R2 13.1, Color Offset Register, p. 253).
static void
_fade_write(const loading_piece_t *piece)
{
	const uint16_t value = (uint16_t)piece->fade.at & VDP2_FIELDS_COLOR_OFFSET;

	if (piece->fade.select == VDP2_SCRN_COFF_A) {
		vdp2_regs_shadow.coar = value;
		vdp2_regs_shadow.coag = value;
		vdp2_regs_shadow.coab = value;
		_REGS->coar = value;
		_REGS->coag = value;
		_REGS->coab = value;
	} else {
		vdp2_regs_shadow.cobr = value;
		vdp2_regs_shadow.cobg = value;
		vdp2_regs_shadow.cobb = value;
		_REGS->cobr = value;
		_REGS->cobg = value;
		_REGS->cobb = value;
	}
}

// The next field's offset, on the line from at_from to at_to: each is worked out from the ends, so the last is at_to
// whatever the division leaves. The division is libgcc's, by the CPU's steps and not by the DIVU, which the code the
// V-blank-in stopped may be in the middle of.
static void
_fade_step(loading_piece_t *piece)
{
	if (piece->step >= piece->fade.at_steps) {
		return;
	}
	piece->step++;

	const int32_t way = (int32_t)piece->fade.at_to - piece->fade.at_from;

	piece->fade.at = (int16_t)(piece->fade.at_from + ((way * (int32_t)piece->step) / (int32_t)piece->fade.at_steps));
}

// A colour is a word in colour RAM modes 0 and 1 and a longword in mode 2, which the CPU reads and writes by words
// too (ST-058-R2, 1.2, p. 3): size words each.
static uint32_t
_colour_words(void)
{
	return (vdp2_cram_mode_get() == VDP2_CRAM_MODE_2) ? 2 : 1;
}

// The colours from first to last, in the other order.
static void
_colours_reverse(volatile uint16_t *cram, uint32_t size, uint32_t first, uint32_t last)
{
	for (; first < last; first++, last--) {
		for (uint32_t w = 0; w < size; w++) {
			const uint16_t kept = cram[(first * size) + w];

			cram[(first * size) + w] = cram[(last * size) + w];
			cram[(last * size) + w] = kept;
		}
	}
}

// Each colour to the place before it, places times, and the first ones to the end: a turn is three reversals.
static void
_colours_turn(const loading_piece_t *piece, uint32_t places)
{
	volatile uint16_t * const cram = (volatile uint16_t *)piece->colours.first;
	const uint32_t size = _colour_words();
	const uint32_t last = (uint32_t)piece->colours.count - 1;

	if (places == 0) {
		return;
	}
	_colours_reverse(cram, size, 0, places - 1);
	_colours_reverse(cram, size, places, last);
	_colours_reverse(cram, size, 0, last);
}

static void
_colours_step(const loading_piece_t *piece)
{
	volatile uint16_t *to = (volatile uint16_t *)piece->colours.first;
	const uint32_t size = _colour_words();
	uint16_t first[2];

	for (uint32_t w = 0; w < size; w++) {
		first[w] = to[w];
	}
	for (uint32_t words = ((uint32_t)piece->colours.count - 1) * size; words > 0; words--, to++) {
		to[0] = to[size];
	}
	for (uint32_t w = 0; w < size; w++) {
		to[w] = first[w];
	}
}

static void
_words_write(uintptr_t address, const uint16_t *from, uint32_t words)
{
	volatile uint16_t *to = (volatile uint16_t *)address;

	for (; words > 0; words--) {
		*to++ = *from++;
	}
}

static void
_step(loading_piece_t *piece)
{
	switch (piece->kind) {
	case LOADING_KIND_SCROLL:
		piece->scroll.at_x += piece->scroll.x;
		piece->scroll.at_y += piece->scroll.y;
		break;
	case LOADING_KIND_COLOURS:
		_colours_step(piece);
		piece->step = (uint16_t)((piece->step + 1U == piece->colours.count) ? 0 : (piece->step + 1U));
		break;
	case LOADING_KIND_BLINK:
		piece->step ^= 1;
		break;
	case LOADING_KIND_FADE:
		_fade_step(piece);
		break;
	default:
		_words_write(piece->words.address, &piece->words.values[(uint32_t)piece->step * piece->words.words],
		    piece->words.words);
		piece->step = (uint16_t)((piece->step + 1U == piece->words.frames) ? 0 : (piece->step + 1U));
		break;
	}
}

// What a piece moved, as it was: a scroll's registers are the shadow's again, and a turn of the colours goes on to
// where it began.
static void
_give_back(loading_piece_t *piece)
{
	switch (piece->kind) {
	case LOADING_KIND_SCROLL:
		piece->scroll.at_x = 0;
		piece->scroll.at_y = 0;
		_scroll_write(piece);
		break;
	case LOADING_KIND_COLOURS:
		if (piece->step != 0) {
			_colours_turn(piece, (uint32_t)piece->colours.count - piece->step);
			piece->step = 0;
		}
		break;
	case LOADING_KIND_BLINK:
		piece->step = 0;
		break;
	// It stays: the screen it left is what the program goes on from.
	case LOADING_KIND_FADE:
		break;
	default:
		_words_write(piece->words.address, piece->words.saved, piece->words.words);
		break;
	}
}

// Janus's V-blank-in handler calls it in every field, after the VDP2 registers' commit (vdp_sync.c). The registers
// go in every field, moved or not: a commit of the program's has just put the shadow's there.
void
__loading_vblank_in(void)
{
	loading_piece_t * const pieces = _pieces;
	uint32_t blinking = 0;
	uint32_t hidden = 0;

	if (pieces == NULL) {
		return;
	}

	const bool stopping = _stopping;

	for (uint32_t k = 0; k < _count; k++) {
		loading_piece_t * const piece = &pieces[k];

		if (stopping) {
			_give_back(piece);
		} else if (--piece->fields_left == 0) {
			piece->fields_left = piece->fields;
			_step(piece);
		}

		if (piece->kind == LOADING_KIND_SCROLL) {
			_scroll_write(piece);
		} else if (piece->kind == LOADING_KIND_BLINK) {
			blinking |= piece->blink.screens;
			hidden |= (piece->step != 0) ? piece->blink.screens : 0;
		} else if (piece->kind == LOADING_KIND_FADE) {
			_fade_write(piece);
		}
	}
	_hidden_write(blinking, hidden);

	if (stopping) {
		_pieces = NULL;
		_stopping = false;
	} else {
		_fields++;
	}
}

// Whether a LOADING_WORDS's words are all in the memory of size bytes at base.
static bool
_inside(const loading_piece_t *piece, uintptr_t base, uint32_t size)
{
	return (piece->words.address >= base) &&
	    ((piece->words.address + (piece->words.words * sizeof(uint16_t))) <= (base + size));
}

static void
_piece_check(const loading_piece_t *piece)
{
	assert((piece->fields >= 1) && "loading_start: a step of 0 fields");
	switch (piece->kind) {
	case LOADING_KIND_SCROLL:
		assert(((piece->scroll.screen == VDP2_SCRN_NBG0) || (piece->scroll.screen == VDP2_SCRN_NBG1) ||
		    (piece->scroll.screen == VDP2_SCRN_NBG2) || (piece->scroll.screen == VDP2_SCRN_NBG3)) &&
		    "loading_start: a scroll of a screen that isn't NBG0 to NBG3");
		break;
	case LOADING_KIND_COLOURS:
		assert((piece->colours.count >= 2) && (piece->colours.count <= LOADING_COLOURS_MAX) &&
		    "loading_start: 2 to LOADING_COLOURS_MAX colours turn");
		assert((piece->colours.first >= VDP2_CRAM_ADDR(0)) &&
		    ((piece->colours.first + ((uint32_t)piece->colours.count * _colour_words() * sizeof(uint16_t))) <=
		    (VDP2_CRAM_ADDR(0) + VDP2_CRAM_SIZE)) &&
		    ((piece->colours.first % (_colour_words() * sizeof(uint16_t))) == 0) &&
		    "loading_start: the colours are outside colour RAM");
		break;
	case LOADING_KIND_BLINK:
		assert((piece->blink.screens != 0) && ((piece->blink.screens & ~_BLINK_SCREENS) == 0) &&
		    "loading_start: a blink of a screen that isn't NBG0 to NBG3, RBG0 or the sprites");
		break;
	case LOADING_KIND_WORDS:
		assert((piece->words.words >= 1) && (piece->words.words <= LOADING_WORDS_MAX) && (piece->words.frames >= 1) &&
		    "loading_start: 1 to LOADING_WORDS_MAX words, of a frame at least");
		// An offset, or an address without its chip's base, would write somewhere else in every V blank.
		assert((_inside(piece, VDP1_VRAM(0), VDP1_VRAM_SIZE) || _inside(piece, VDP2_VRAM_ADDR(0, 0), VDP2_VRAM_SIZE)) &&
		    "loading_start: the words are outside VDP1's VRAM and VDP2's");
		assert((piece->words.values != NULL) && (piece->words.saved != NULL) &&
		    ((piece->words.address % sizeof(uint16_t)) == 0) && "loading_start: the words' memory");
		break;
	case LOADING_KIND_FADE:
		assert((piece->fields == 1) && "loading_start: a fade steps every field, its length is its steps");
		assert(((piece->fade.select == VDP2_SCRN_COFF_A) || (piece->fade.select == VDP2_SCRN_COFF_B)) &&
		    "loading_start: a fade of neither colour offset");
		assert((piece->fade.from >= FADE_OFFSET_MIN) && (piece->fade.from <= FADE_OFFSET_MAX) &&
		    (piece->fade.to >= FADE_OFFSET_MIN) && (piece->fade.to <= FADE_OFFSET_MAX) &&
		    (piece->fade.steps >= 1) && "loading_start: a fade of -256 to 255, in a field at least");
		break;
	default:
		assert(false && "loading_start: a piece of no kind");
	}
}

void
loading_start(loading_piece_t *pieces, uint32_t count)
{
	assert((pieces != NULL) && (count >= 1));
	assert((_pieces == NULL) && "loading_start: the pieces before are on, loading_stop first");

	for (uint32_t k = 0; k < count; k++) {
		loading_piece_t * const piece = &pieces[k];

		_piece_check(piece);
		// The first step at the next V-blank-in.
		piece->fields_left = 1;
		piece->step = 0;
		if (piece->kind == LOADING_KIND_SCROLL) {
			piece->scroll.at_x = 0;
			piece->scroll.at_y = 0;
		} else if (piece->kind == LOADING_KIND_WORDS) {
			const volatile uint16_t * const from = (const volatile uint16_t *)piece->words.address;

			for (uint32_t w = 0; w < piece->words.words; w++) {
				piece->words.saved[w] = from[w];
			}
		} else if (piece->kind == LOADING_KIND_FADE) {
			piece->fade.at_from = piece->fade.from;
			piece->fade.at_to = piece->fade.to;
			piece->fade.at_steps = piece->fade.steps;
			piece->fade.at = piece->fade.from;
			// The first V-blank-in writes from, and the steps begin at the one after it.
			piece->fields_left = 2;
		}
	}

	_fields = 0;
	_stopping = false;
	_count = count;
	// The interrupt reads the pieces once this is set: what is written above is in memory by then.
	__asm__ volatile ("" : : : "memory");
	_pieces = pieces;
}

void
loading_stop(void)
{
	if (_pieces == NULL) {
		return;
	}
	assert((cpu_intc_mask_get() < _MASK_ALL) && "loading_stop: the V-blank-in's interrupt is masked");

	_stopping = true;
	while (_pieces != NULL) {
	}
	// The pieces and their words are the program's again, as the interrupt left them.
	__asm__ volatile ("" : : : "memory");
}

bool
loading_on(void)
{
	return (_pieces != NULL);
}

uint32_t
loading_fields_get(void)
{
	return _fields;
}

void
loading_fade_to(loading_piece_t *piece, int16_t to, uint16_t field_count)
{
	assert((_pieces != NULL) && (piece >= _pieces) && (piece < &_pieces[_count]) &&
	    (piece->kind == LOADING_KIND_FADE) && "loading_fade_to: not a fade that is on");
	assert((to >= FADE_OFFSET_MIN) && (to <= FADE_OFFSET_MAX) && (field_count >= 1) &&
	    "loading_fade_to: an offset of -256 to 255, in a field at least");

	// The V-blank-in reads the four together. fields_left stays: it says whether from has been written.
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(_MASK_ALL);
	piece->fade.at_from = piece->fade.at;
	piece->fade.at_to = to;
	piece->fade.at_steps = field_count;
	piece->step = 0;
	cpu_intc_mask_set(mask);
}

bool
loading_fade_done(const loading_piece_t *piece)
{
	assert((piece != NULL) && (piece->kind == LOADING_KIND_FADE) && "loading_fade_done: not a fade");

	// The V-blank-in's to count: read from memory at each call, for a loop that waits on it.
	return (*(const volatile uint16_t *)&piece->step >= piece->fade.at_steps);
}
