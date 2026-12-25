/**
 *    Name:         vdp2_access.c
 *    Description:  A placement of the normal scroll screens' VRAM reads in the cycle pattern registers, within the
 *                  VDP2's access rules (vdp2/access.h, ST-058-R2 3.2), as an option beside the patterns a program
 *                  writes by hand (#484, #616)
 *    Version:      0.3.0
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.3.0: a split VRAM's other half has no CPU timing where the row reads, #1039);
 *                  22-12-2026 (0.2.0: vdp2_access_place refuses a color count a reduction doesn't allow and a screen
 *                  a reduction hides, #673);
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The rules it keeps are the hardware's, as access.h gives them; the way it chooses within them is a choice, the
 *    one SGL's slScrAutoDisp makes (spec/sgl/scroll.md, "How it chooses the patterns", #522), which libsgl calls
 *    with SGL's errors on top (libsgl/scroll.c):
 *
 *    - the screens' settings from Janus's copy of the registers: NBG0's and NBG1's bit map enable, color count and
 *      reduction, both reduction bits of a screen being "up to 1/4" as the quarter bit alone is (5, Reduction
 *      Enable Register, p. 129); NBG2's and NBG3's 16 or 256 colors (4.5, Character Control Register);
 *    - each VRAM a row of its own: VRAM-A NBG2's reads and then NBG3's, VRAM-B NBG0's and then NBG1's, a screen's
 *      only when it is on;
 *    - a screen's pattern name reads (Table 3.2; none for a bit map), then its character reads (Table 3.3), cut
 *      into as many equal blocks as it has pattern name reads, block k answering to pattern name read k;
 *    - each read in the earliest free timing it may take, a character read of a cell screen only one the table
 *      allows after its pattern name read (Table 3.4, or the caller's table); with none, the read before it leaves
 *      its timing and takes the next one it may take, and the reads after it are placed again from T0; with none
 *      for the first read, there is no pattern;
 *    - a VRAM's row in its first half's register, or in its second's when the VRAM is split and the caller says
 *      so; a VRAM that isn't split is read through its first half's register (p. 33), so its row goes there
 *      whatever the caller says. The other half's timings are the CPU's or as vdp2_access_fill_t says, but where
 *      the row reads they have no access: on the console a CPU timing in one half of a split VRAM takes the other
 *      half's read, and that screen isn't displayed (docs/decisions.md, #348, #1039).
 *      //? Measured with B0's CPU timings taking B1's reads. The other way round and VRAM-A are held to the same.
 *
 *    vdp2_access_place alone checks what the VDP2 would not show: a color count a screen's reduction doesn't allow
 *    (p. 129) and a screen another's reduction hides (Table 5.2, p. 130). The steps place what they are given, as
 *    libsgl gives it: SGL places those screens too.
 */

#include <assert.h>
#include <stddef.h>

#include <vdp2/access.h>
#include <vdp2/fields.h>
#include <vdp2/map.h>

#include "vdp-internal.h"

/* A read that answers to no pattern name read: a pattern name read, or a character read of a bit map. */
#define ANY_PND		(-1)

/* The screen as CHCTLA's, CHCTLB's and ZMCTL's values code it. NBG2 and NBG3 have 16 or 256 colors and no
 * reduction; NBG0's codes 5 to 7 are reserved and come back as they are. //ok, 09-12-2026 */
static void
_screen_from(uint32_t nbg, uint16_t chctla, uint16_t chctlb, uint16_t zmctl, vdp2_access_screen_t *screen)
{
	bool half = false;
	bool quarter = false;

	screen->nbg = (uint8_t)nbg;
	screen->bitmap = false;
	switch (nbg) {
	case 0:
		screen->bitmap = (chctla & VDP2_FIELDS_CHCTLA_N0BMEN) != 0;
		screen->chcn = (uint8_t)((chctla >> VDP2_FIELDS_CHCTLA_N0CHCN_SHIFT) & VDP2_FIELDS_CHCTLA_N0CHCN_MASK);
		half = (zmctl & VDP2_FIELDS_ZMCTL_N0ZMHF) != 0;
		quarter = (zmctl & VDP2_FIELDS_ZMCTL_N0ZMQT) != 0;
		break;
	case 1:
		screen->bitmap = (chctla & VDP2_FIELDS_CHCTLA_N1BMEN) != 0;
		screen->chcn = (uint8_t)((chctla >> VDP2_FIELDS_CHCTLA_N1CHCN_SHIFT) & VDP2_FIELDS_CHCTLA_N1CHCN_MASK);
		half = (zmctl & VDP2_FIELDS_ZMCTL_N1ZMHF) != 0;
		quarter = (zmctl & VDP2_FIELDS_ZMCTL_N1ZMQT) != 0;
		break;
	case 2:
		screen->chcn = ((chctlb & VDP2_FIELDS_CHCTLB_N2CHCN) != 0) ? VDP2_ACCESS_CHCN_256 : VDP2_ACCESS_CHCN_16;
		break;
	default:
		screen->chcn = ((chctlb & VDP2_FIELDS_CHCTLB_N3CHCN) != 0) ? VDP2_ACCESS_CHCN_256 : VDP2_ACCESS_CHCN_16;
		break;
	}

	/* Both bits set is "up to 1/4", as the quarter bit alone (p. 129). */
	screen->reduction = quarter ? VDP2_ACCESS_REDUCTION_QUARTER : (half ? VDP2_ACCESS_REDUCTION_HALF :
	    VDP2_ACCESS_REDUCTION_NONE);
}

void
vdp2_access_setup_get(uint32_t screens, vdp2_access_setup_t *setup)
{
	const uint16_t chctla = vdp2_regs_word_get(CHCTLA);
	const uint16_t chctlb = vdp2_regs_word_get(CHCTLB);
	const uint16_t zmctl = vdp2_regs_word_get(ZMCTL);
	const uint16_t ramctl = vdp2_regs_word_get(RAMCTL);

	assert(setup != NULL);

	setup->timings = vdp2_access_timings(vdp2_regs_word_get(TVMD));
	setup->split[VDP2_ACCESS_VRAM_A] = (ramctl & VDP2_FIELDS_RAMCTL_VRAMD) != 0;
	setup->split[VDP2_ACCESS_VRAM_B] = (ramctl & VDP2_FIELDS_RAMCTL_VRBMD) != 0;
	for (uint32_t nbg = 0; nbg < VDP2_ACCESS_NBG_COUNT; nbg++) {
		_screen_from(nbg, chctla, chctlb, zmctl, &setup->screen[nbg]);
		setup->screen[nbg].on = (screens & (1UL << nbg)) != 0;
	}
}

bool
vdp2_access_row_place(const vdp2_access_screen_t *screens, uint32_t count, uint32_t timings, const uint8_t *after,
    uint8_t *row, uint8_t *tried)
{
	uint8_t manual[VDP2_ACCESS_TIMINGS];
	uint8_t code[VDP2_ACCESS_TIMINGS];
	int8_t answers[VDP2_ACCESS_TIMINGS];
	int8_t at[VDP2_ACCESS_TIMINGS];
	uint32_t n = 0;

	assert(screens != NULL);
	assert(row != NULL);
	assert((timings == VDP2_ACCESS_TIMINGS) || (timings == VDP2_ACCESS_TIMINGS_HIRES));

	if (after == NULL) {
		vdp2_access_after_get(timings, manual);
		after = manual;
	}
	for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
		row[t] = VDP2_VRAM_CYCP_CPU_RW;
		if (tried != NULL) {
			tried[t] = VDP2_VRAM_CYCP_CPU_RW;
		}
	}

	/* The reads in order. */
	for (uint32_t s = 0; s < count; s++) {
		const vdp2_access_screen_t * const screen = &screens[s];

		if (!screen->on) {
			continue;
		}
		/* A reserved color count has no reads to place. */
		if (screen->chcn >= VDP2_ACCESS_CHCN_COUNT) {
			return false;
		}

		const uint32_t pnd = screen->bitmap ? 0 : vdp2_access_pnd_reads(screen->reduction);
		const uint32_t cpd = vdp2_access_cpd_reads(screen->chcn, screen->reduction);

		/* Each read takes a timing of its own, so more reads than timings have no pattern: the search below
		 * would find none either, only later. */
		if (n + pnd + cpd > timings) {
			return false;
		}

		const int32_t first_pnd = (int32_t)n;

		for (uint32_t k = 0; k < pnd; k++) {
			code[n] = (uint8_t)VDP2_VRAM_CYCP_PNDR(screen->nbg);
			answers[n++] = ANY_PND;
		}
		for (uint32_t k = 0; k < cpd; k++) {
			code[n] = (uint8_t)VDP2_VRAM_CYCP_CHPNDR(screen->nbg);
			/* The blocks: cpd / pnd character reads to each pattern name read, in order. */
			answers[n++] = (int8_t)(screen->bitmap ? ANY_PND : first_pnd + (int32_t)(k / (cpd / pnd)));
		}
	}

	/* The search: each read in the earliest free timing it may take, from `from` on. */
	uint32_t taken = 0;
	uint32_t from = 0;
	int32_t i = 0;

	while (i < (int32_t)n) {
		uint32_t allowed = (1UL << timings) - 1;

		if (answers[i] != ANY_PND) {
			allowed &= after[at[answers[i]]];
		}
		allowed &= ~taken & ~((1UL << from) - 1);

		if (allowed != 0) {
			uint32_t t = 0;

			while ((allowed & (1UL << t)) == 0) {
				t++;
			}
			at[i] = (int8_t)t;
			taken |= 1UL << t;
			if (tried != NULL) {
				tried[t] = code[i];
			}
			i++;
			from = 0;
		} else {
			/* The read before leaves its timing and takes its next one; the first has none to leave. */
			i--;
			if (i < 0) {
				return false;
			}
			taken &= ~(1UL << at[i]);
			from = (uint32_t)at[i] + 1;
		}
	}

	for (uint32_t k = 0; k < n; k++) {
		row[at[k]] = code[k];
	}

	return true;
}

/* Whether a code reads the VRAM for a screen: every access command but the CPU's and no access (Table 3.5, p. 40). */
static bool
_reads(uint8_t code)
{
	return (code != VDP2_VRAM_CYCP_CPU_RW) && (code != VDP2_VRAM_CYCP_NO_ACCESS);
}

void
vdp2_access_vram_rows(vdp2_access_pattern_t *pattern, uint32_t vram, const uint8_t *row, bool split,
    vdp2_access_row_in_t row_in, vdp2_access_fill_t fill)
{
	assert(pattern != NULL);
	assert(row != NULL);
	assert(vram < VDP2_ACCESS_VRAM_COUNT);

	const bool second = split && (row_in == VDP2_ACCESS_ROW_IN_SECOND);
	uint8_t * const first_half = pattern->half[vram * VDP2_ACCESS_HALVES_PER_VRAM];
	uint8_t * const second_half = pattern->half[(vram * VDP2_ACCESS_HALVES_PER_VRAM) + 1];
	uint8_t * const own = second ? second_half : first_half;
	uint8_t * const other = second ? first_half : second_half;
	int32_t last = -1;

	for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
		own[t] = row[t];
		/* The console's rule: a CPU timing here would take the row's read (#1039). */
		other[t] = (split && _reads(row[t])) ? VDP2_VRAM_CYCP_NO_ACCESS : VDP2_VRAM_CYCP_CPU_RW;
		if (row[t] != VDP2_VRAM_CYCP_CPU_RW) {
			last = (int32_t)t;
		}
	}
	if (!split || (fill == VDP2_ACCESS_FILL_CPU)) {
		return;
	}

	/* VDP2_ACCESS_FILL_NO_ACCESS: F right after the row's last code that isn't E, and in the other half wherever
	 * the row then has one. */
	if (last + 1 < VDP2_ACCESS_TIMINGS) {
		own[last + 1] = VDP2_VRAM_CYCP_NO_ACCESS;
	}
	for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
		if (own[t] != VDP2_VRAM_CYCP_CPU_RW) {
			other[t] = VDP2_VRAM_CYCP_NO_ACCESS;
		}
	}
}

void
vdp2_access_cycp_write(const vdp2_access_pattern_t *pattern)
{
	static const uint32_t low[VDP2_ACCESS_HALVES] = { CYCA0L, CYCA1L, CYCB0L, CYCB1L };
	static const uint32_t high[VDP2_ACCESS_HALVES] = { CYCA0U, CYCA1U, CYCB0U, CYCB1U };

	assert(pattern != NULL);

	for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
		vdp2_regs_word_set(low[h], vdp2_access_pack(pattern->half[h], 0));
		vdp2_regs_word_set(high[h], vdp2_access_pack(pattern->half[h], VDP2_ACCESS_TIMINGS_PER_REG));
	}
}

/* Whether the VDP2 shows every screen that is on as it is set (p. 129; Table 5.2, p. 130). */
static bool
_shown(const vdp2_access_setup_t *setup)
{
	uint32_t on = 0;
	uint32_t hidden = 0;

	for (uint32_t nbg = 0; nbg < VDP2_ACCESS_NBG_COUNT; nbg++) {
		const vdp2_access_screen_t * const screen = &setup->screen[nbg];

		if (!screen->on) {
			continue;
		}
		if (!vdp2_access_reduction_allows(screen->chcn, screen->reduction)) {
			return false;
		}
		on |= 1UL << nbg;
		hidden |= vdp2_access_hidden_nbgs(nbg, screen->chcn, screen->reduction);
	}

	return (on & hidden) == 0;
}

bool
vdp2_access_place(uint32_t screens)
{
	static const uint32_t first_nbg[VDP2_ACCESS_VRAM_COUNT] = {
		VDP2_ACCESS_FIRST_NBG_A,
		VDP2_ACCESS_FIRST_NBG_B
	};
	vdp2_access_setup_t setup;
	vdp2_access_pattern_t pattern;
	uint8_t rows[VDP2_ACCESS_VRAM_COUNT][VDP2_ACCESS_TIMINGS];

	vdp2_access_setup_get(screens, &setup);
	if (!_shown(&setup)) {
		return false;
	}
	for (uint32_t v = 0; v < VDP2_ACCESS_VRAM_COUNT; v++) {
		if (!vdp2_access_row_place(&setup.screen[first_nbg[v]], VDP2_ACCESS_NBG_PER_VRAM, setup.timings,
		    NULL, rows[v], NULL)) {
			return false;
		}
	}
	for (uint32_t v = 0; v < VDP2_ACCESS_VRAM_COUNT; v++) {
		vdp2_access_vram_rows(&pattern, v, rows[v], setup.split[v], VDP2_ACCESS_ROW_IN_FIRST,
		    VDP2_ACCESS_FILL_CPU);
	}
	vdp2_access_cycp_write(&pattern);

	return true;
}
