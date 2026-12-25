/**
 *    Name:         vdp2_access.c
 *    Description:  A placement of the normal scroll screens' VRAM reads in the cycle pattern registers, within the
 *                  VDP2's access rules (vdp2/access.h, ST-058-R2 3.2), as an option beside the patterns a program
 *                  writes by hand (#484, #616)
 *    Version:      0.5.0
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.5.0: #1040 and #1039 joined);
 *                  25-12-2026 (0.4.0: each screen's reads in the banks its data is in, one search over the four halves,
 *                  #1040);
 *                  25-12-2026 (0.3.0: a split VRAM's other half has no CPU timing where the row reads, #1039);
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
 *    A placement by bank (vdp2_access_halves_place, vdp2_access_place_data, #1040) has a row for each half: a screen's
 *    reads go in the row of the bank its data is in, NBG0's first and NBG3's last, all of them in one search, since a
 *    character read answers to a pattern name read in another bank too (Table 3.4 is of timings, p. 34).
 *
 *    vdp2_access_place and vdp2_access_place_data alone check what the VDP2 would not show: a color count a screen's
 *    reduction doesn't allow (p. 129) and a screen another's reduction hides (Table 5.2, p. 130). The steps place what
 *    they are given, as libsgl gives it: SGL places those screens too.
 */

#include <assert.h>
#include <stddef.h>

#include <vdp2/access.h>
#include <vdp2/fields.h>
#include <vdp2/map.h>

#include "vdp-internal.h"

/* A read that answers to no pattern name read: a pattern name read, or a character read of a bit map. */
#define ANY_PND		(-1)

/* The bit map's size in a character control byte laid out as NBG0's (vdp2/fields.h: bits 3 and 2). */
#define BITMAP_SIZE_SHIFT	2

/* A half and the one a cycle can't read pattern names from beside it are this far apart: A0 and B0, A1 and B1
 * (p. 33, Figure 3.3). */
#define PND_RIVAL	2

/* The screen as CHCTLA's, CHCTLB's and ZMCTL's values code it. NBG2 and NBG3 have 16 or 256 colors and no
 * reduction; NBG0's codes 5 to 7 are reserved and come back as they are. //ok, 09-12-2026 */
static void
_screen_from(uint32_t nbg, uint16_t chctla, uint16_t chctlb, uint16_t zmctl, vdp2_access_screen_t *screen)
{
	bool half = false;
	bool quarter = false;

	screen->nbg = (uint8_t)nbg;
	screen->bitmap = false;
	screen->size = (uint8_t)((vdp2_fields_char_control_get(nbg, vdp2_fields_char_control_in_b(nbg) ? chctlb : chctla)
	    >> BITMAP_SIZE_SHIFT) & VDP2_ACCESS_BITMAP_SIZE_MASK);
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

/* A read to place, in the screens' order. */
typedef struct access_read {
	uint32_t where;		/* its halves: bit VDP2_ACCESS_TIMINGS * h for half h, so << t is timing t in them all */
	uint8_t halves;		/* the same, bit h for half h */
	uint8_t code;		/* its access command */
	uint8_t group;		/* reads of one group may change places: the search keeps them in order */
	int8_t answers;		/* the pattern name read it answers to, or ANY_PND */
	const uint8_t *after;	/* its screen's table */
} access_read_t;

/* The most reads a placement has: up to 4 pattern name reads and a half's timings of character reads a screen. */
#define PND_READS_MAX	(1 << VDP2_ACCESS_REDUCTION_QUARTER)
#define READS_MAX	(VDP2_ACCESS_NBG_COUNT * (PND_READS_MAX + VDP2_ACCESS_TIMINGS))
#define NO_STEP_LIMIT	UINT32_MAX

static void
_pattern_free(vdp2_access_pattern_t *pattern)
{
	for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
		for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
			pattern->half[h][t] = VDP2_VRAM_CYCP_CPU_RW;
		}
	}
}

static void
_pattern_put(vdp2_access_pattern_t *pattern, const access_read_t *read, uint32_t t)
{
	for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
		if ((read->halves & (1U << h)) != 0) {
			pattern->half[h][t] = read->code;
		}
	}
}

/* The first placement in the order of the timings, at[] each read's: false when there is none.
 *
 * With tried NULL it goes back from a read without a timing to the last read that keeps one from it (its pattern name
 * read, the one before it in its group, or one that has a timing it could take), as no other can change that; and
 * reads that may change places (a screen's pattern name reads with their blocks, a block's character reads) are kept
 * in order. Both skip placements that fail or come later, never the first one. Measured on the PC over 247,295 random
 * layouts of four screens, the same placement as trying them all, in 103 steps on average where that takes 7196; 913
 * of the layouts took over 5000, and one 1,250,624.
 *
 * With tried, every timing one by one from the last read back, as SGL's slScrAutoDisp does (spec/sgl/scroll.md, #934),
 * so tried ends with the codes it leaves; false too past the limit of steps. */
static bool
_reads_search(const access_read_t *reads, uint32_t n, uint32_t timings, uint32_t limit, int8_t *at,
    vdp2_access_pattern_t *tried)
{
	uint64_t keeps[READS_MAX];	/* bit k: read k keeps a timing from this one */
	uint32_t taken = 0;		/* a byte for each half, a bit for each timing */
	uint32_t from = 0;
	uint32_t steps = 0;
	uint32_t i = 0;

	keeps[0] = 0;
	while (i < n) {
		const access_read_t * const read = &reads[i];
		const uint32_t every = (1UL << timings) - 1;
		uint32_t allowed = every;
		uint32_t t;

		if (read->answers != ANY_PND) {
			allowed &= read->after[at[read->answers]];
			if (allowed != every) {
				keeps[i] |= 1ULL << read->answers;
			}
		}
		if ((tried == NULL) && (i > 0) && (read->group == reads[i - 1].group)) {
			keeps[i] |= 1ULL << (i - 1);
			if (from <= (uint32_t)at[i - 1]) {
				from = (uint32_t)at[i - 1] + 1;
			}
		}

		for (t = from; t < timings; t++) {
			if (((allowed & (1UL << t)) != 0) && ((taken & (read->where << t)) == 0)) {
				break;
			}
		}

		if (t < timings) {
			if (steps++ >= limit) {
				return false;
			}
			at[i] = (int8_t)t;
			taken |= read->where << t;
			if (tried != NULL) {
				_pattern_put(tried, read, t);
			}
			i++;
			if (i < n) {
				keeps[i] = 0;
			}
			from = 0;
			continue;
		}

		uint32_t back = i;

		if (tried == NULL) {
			for (uint32_t k = 0; k < i; k++) {
				if (((reads[k].halves & read->halves) != 0) && ((allowed & (1UL << at[k])) != 0)) {
					keeps[i] |= 1ULL << k;
				}
			}
			while ((back > 0) && ((keeps[i] & (1ULL << (back - 1))) == 0)) {
				back--;
			}
		}
		if (back == 0) {
			return false;
		}
		back--;
		/* What kept the read without a timing keeps the one it goes back to, if it has none left either. */
		if (tried == NULL) {
			keeps[back] |= keeps[i] & ~(1ULL << back);
		}
		for (uint32_t k = back; k < i; k++) {
			taken &= ~(reads[k].where << at[k]);
		}
		from = (uint32_t)at[back] + 1;
		i = back;
	}

	return true;
}

bool
vdp2_access_halves_place(const vdp2_access_screen_t *screens, const vdp2_access_data_t *data, uint32_t count,
    uint32_t timings, const uint8_t *const *after, vdp2_access_pattern_t *pattern, vdp2_access_pattern_t *tried)
{
	static const uint32_t every_half = (1UL << VDP2_ACCESS_HALVES) - 1;
	uint8_t manual[VDP2_ACCESS_TIMINGS];
	access_read_t reads[READS_MAX];
	int8_t at[READS_MAX];
	uint32_t in_half[VDP2_ACCESS_HALVES] = { 0 };
	uint32_t n = 0;
	uint8_t group = 0;

	assert(screens != NULL);
	assert(data != NULL);
	assert(pattern != NULL);
	assert(count <= VDP2_ACCESS_NBG_COUNT);
	assert((timings == VDP2_ACCESS_TIMINGS) || (timings == VDP2_ACCESS_TIMINGS_HIRES));

	vdp2_access_after_get(timings, manual);
	_pattern_free(pattern);
	if (tried != NULL) {
		_pattern_free(tried);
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
		/* The blocks: cpd / pnd character reads to each pattern name read, in order. */
		const uint32_t block = screen->bitmap ? cpd : (cpd / pnd);
		const uint32_t first_pnd = n;

		if (((data[s].cpd & every_half) == 0) || ((pnd != 0) && ((data[s].pnd & every_half) == 0))) {
			return false;
		}
		/* Each read takes a timing of its own in a half, so more reads there than timings have no pattern: the
		 * search would find none either, only later. */
		for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
			in_half[h] += ((data[s].pnd >> h) & 1U) * pnd;
			in_half[h] += ((data[s].cpd >> h) & 1U) * cpd;
			if (in_half[h] > timings) {
				return false;
			}
		}

		group++;
		for (uint32_t k = 0; k < pnd + cpd; k++) {
			access_read_t * const read = &reads[n++];
			const bool name = (k < pnd);
			const uint32_t rank = name ? 0 : ((k - pnd) / block);

			if (!name && (((k - pnd) % block) == 0)) {
				group++;
			}
			read->halves = (uint8_t)((name ? data[s].pnd : data[s].cpd) & every_half);
			read->where = 0;
			for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
				read->where |= ((uint32_t)(read->halves >> h) & 1) << (h * VDP2_ACCESS_TIMINGS);
			}
			read->code = (uint8_t)(name ? VDP2_VRAM_CYCP_PNDR(screen->nbg) : VDP2_VRAM_CYCP_CHPNDR(screen->nbg));
			read->group = group;
			read->answers = (int8_t)((name || screen->bitmap) ? ANY_PND : (int32_t)(first_pnd + rank));
			read->after = ((after != NULL) && (after[s] != NULL)) ? after[s] : manual;
		}
	}

	if (n == 0) {
		return true;
	}
	if (!_reads_search(reads, n, timings, NO_STEP_LIMIT, at, NULL)) {
		return false;
	}
	for (uint32_t k = 0; k < n; k++) {
		_pattern_put(pattern, &reads[k], (uint32_t)at[k]);
	}
	if ((tried != NULL) && !_reads_search(reads, n, timings, VDP2_ACCESS_TRIED_STEPS, at, tried)) {
		*tried = *pattern;
	}

	return true;
}

/* One row: every screen's data in one half. */
bool
vdp2_access_row_place(const vdp2_access_screen_t *screens, uint32_t count, uint32_t timings, const uint8_t *after,
    uint8_t *row, uint8_t *tried)
{
	vdp2_access_data_t data[VDP2_ACCESS_NBG_COUNT];
	const uint8_t *afters[VDP2_ACCESS_NBG_COUNT];
	vdp2_access_pattern_t placed;
	vdp2_access_pattern_t left;

	assert(row != NULL);

	for (uint32_t s = 0; s < VDP2_ACCESS_NBG_COUNT; s++) {
		data[s].pnd = 1U << VDP2_ACCESS_HALF_A0;
		data[s].cpd = 1U << VDP2_ACCESS_HALF_A0;
		afters[s] = after;
	}

	const bool found = vdp2_access_halves_place(screens, data, count, timings, afters, &placed,
	    (tried != NULL) ? &left : NULL);

	for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
		row[t] = placed.half[VDP2_ACCESS_HALF_A0][t];
		if (tried != NULL) {
			tried[t] = left.half[VDP2_ACCESS_HALF_A0][t];
		}
	}

	return found;
}

void
vdp2_access_halves_fill(vdp2_access_pattern_t *pattern, const bool *split, vdp2_access_fill_t fill)
{
	assert(pattern != NULL);
	assert(split != NULL);

	for (uint32_t v = 0; v < VDP2_ACCESS_VRAM_COUNT; v++) {
		uint8_t * const first = pattern->half[v * VDP2_ACCESS_HALVES_PER_VRAM];
		uint8_t * const second = pattern->half[(v * VDP2_ACCESS_HALVES_PER_VRAM) + 1];
		uint32_t after_last = 0;

		if (!split[v]) {
			continue;
		}
		for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
			if ((first[t] == VDP2_VRAM_CYCP_CPU_RW) && (second[t] == VDP2_VRAM_CYCP_CPU_RW)) {
				continue;
			}
			after_last = t + 1;
			if (first[t] == VDP2_VRAM_CYCP_CPU_RW) {
				first[t] = VDP2_VRAM_CYCP_NO_ACCESS;
			} else if (second[t] == VDP2_VRAM_CYCP_CPU_RW) {
				second[t] = VDP2_VRAM_CYCP_NO_ACCESS;
			}
		}
		if ((fill == VDP2_ACCESS_FILL_NO_ACCESS) && (after_last < VDP2_ACCESS_TIMINGS)) {
			first[after_last] = VDP2_VRAM_CYCP_NO_ACCESS;
			second[after_last] = VDP2_VRAM_CYCP_NO_ACCESS;
		}
	}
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

bool
vdp2_access_place_data(uint32_t screens, const vdp2_access_data_t *data)
{
	vdp2_access_setup_t setup;
	vdp2_access_pattern_t pattern;
	vdp2_access_data_t read[VDP2_ACCESS_NBG_COUNT];
	uint32_t names = 0;

	assert(data != NULL);

	vdp2_access_setup_get(screens, &setup);
	if (!_shown(&setup)) {
		return false;
	}
	for (uint32_t nbg = 0; nbg < VDP2_ACCESS_NBG_COUNT; nbg++) {
		read[nbg].pnd = (uint8_t)vdp2_access_halves_read(data[nbg].pnd, setup.split);
		read[nbg].cpd = (uint8_t)vdp2_access_halves_read(data[nbg].cpd, setup.split);
		if (setup.screen[nbg].on && !setup.screen[nbg].bitmap) {
			names |= read[nbg].pnd;
		}
	}
	if (((names & (names >> PND_RIVAL)) != 0) || !vdp2_access_halves_place(setup.screen, read,
	    VDP2_ACCESS_NBG_COUNT, setup.timings, NULL, &pattern, NULL)) {
		return false;
	}
	vdp2_access_halves_fill(&pattern, setup.split, VDP2_ACCESS_FILL_CPU);
	vdp2_access_cycp_write(&pattern);

	return true;
}
