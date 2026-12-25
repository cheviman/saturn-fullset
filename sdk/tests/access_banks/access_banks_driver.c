/**
 *    Name:         access_banks_driver.c
 *    Description:  Janus's placement of the cycle patterns by bank (vdp2/access.h, #1040) on random screens with their
 *                  data in any bank; built and run by sdk/tests/access_banks.py
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Three parts, each printing a line for each thing wrong ("BAD") and, at the end, its counts:
 *
 *    - PLAIN: vdp2_access_halves_place against a search of the test's own that tries every timing one by one from the
 *      last read back: whether there is a placement, the placement, and the codes the reads tried leave. The search's
 *      way back in Janus's skips most of what this one tries (vdp2_access.c), and must not change what is found.
 *      vdp2_access_row_place is the same search with every screen in one half.
 *    - LIMITS: a pattern vdp2_access_place_data writes, against the VDP2's limits (ST-058-R2 3.2, p. 32-35): each
 *      screen's reads, as many as Tables 3.2 and 3.3 give, in every bank its data is in and in no other, in the
 *      registers the VDP2 reads; each block of character reads where Table 3.4 allows it after the pattern name read
 *      it answers to; the pattern names in no two banks a cycle can't read together (Figure 3.3); and no CPU timing
 *      where the other half of a split VRAM reads (docs/decisions.md, #348). Screens the VDP2 wouldn't show
 *      as set must have no pattern, and a call without one must write nothing.
 *    - SIZES: vdp2_access_bitmap_halves against Table 4.11's sizes (p. 95), in 128 KB banks.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vdp2/access.h>
#include <vdp2/map.h>

#include "vdp-internal.h"

#define LAYOUTS		60000
#define LAYOUTS_CALLS	120000
#define PLAIN_STEPS	400000	/* where the plain search gives up: such a layout isn't compared */
#define CANARY		0x5A5A	/* no pattern has it: a reserved command (Table 3.5) */
#define CYC_WORDS	8
#define FREE		VDP2_VRAM_CYCP_CPU_RW
#define READS		64
#define BAD_SHOWN	20
#define NBGS		VDP2_ACCESS_NBG_COUNT
#define HALVES		VDP2_ACCESS_HALVES
#define BANK_KB		128

struct state_vdp2 __state_vdp2;
uint64_t vdp2_test_ioregs[VDP2_TEST_IOREGS_WORDS];

static uint64_t state = 88172645463325252ULL;	/* xorshift64's start: any but 0 */
static uint32_t bad;

void
vdp2_test_assert_failed(const char *file, int line, const char *expression)
{
	fprintf(stderr, "%s:%d: assert failed: %s\n", file, line, expression);
	exit(2);
}

void
vdp2_test_bus_write16(uint32_t address, uint16_t value)
{
	fprintf(stderr, "a write to VDP2 VRAM at %08lX (%04X)\n", (unsigned long)address, value);
	exit(2);
}

static uint32_t
below(uint32_t n)
{
	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;

	return (uint32_t)((state >> 20) % n);
}

static void
report(const char *part, uint32_t layout, const char *what)
{
	if (bad < BAD_SHOWN) {
		printf("BAD %s %lu: %s\n", part, (unsigned long)layout, what);
	}
	bad++;
}

/* The reads of the manual's tables, written here apart from access.h's. */
static uint32_t
names_of(const vdp2_access_screen_t *s)
{
	return s->bitmap ? 0 : (1U << s->reduction);	/* Table 3.2 */
}

static uint32_t
characters_of(const vdp2_access_screen_t *s)
{
	static const uint8_t reads[] = { 1, 2, 4, 4, 8 };	/* Table 3.3 */

	return (uint32_t)reads[s->chcn] << s->reduction;
}

typedef struct {
	uint8_t code;
	uint8_t halves;
	int32_t answers;
	const uint8_t *after;
} plain_read_t;

/* Every timing one by one from the last read back: 1 found, 0 none, -1 given up. */
static int32_t
plain_place(const vdp2_access_screen_t *screens, const vdp2_access_data_t *data, uint32_t timings,
    const uint8_t *const *after, vdp2_access_pattern_t *pattern, vdp2_access_pattern_t *tried, uint32_t *steps)
{
	plain_read_t reads[READS];
	uint32_t at[READS];
	bool taken[HALVES][VDP2_ACCESS_TIMINGS] = { { false } };
	uint32_t in_half[HALVES] = { 0 };
	uint32_t n = 0;
	uint32_t i = 0;
	uint32_t from = 0;

	*steps = 0;
	memset(pattern, FREE, sizeof(*pattern));
	memset(tried, FREE, sizeof(*tried));
	for (uint32_t s = 0; s < NBGS; s++) {
		if (!screens[s].on) {
			continue;
		}
		if (screens[s].chcn >= VDP2_ACCESS_CHCN_COUNT) {
			return 0;
		}
		const uint32_t names = names_of(&screens[s]);
		const uint32_t characters = characters_of(&screens[s]);
		const uint32_t first = n;

		for (uint32_t k = 0; k < names + characters; k++) {
			plain_read_t * const read = &reads[n++];

			read->code = (uint8_t)(screens[s].nbg + ((k < names) ? 0 : 4));
			read->halves = (k < names) ? data[s].pnd : data[s].cpd;
			read->answers = ((k < names) || (names == 0)) ? -1 :
			    (int32_t)(first + ((k - names) / (characters / names)));
			read->after = after[s];
			for (uint32_t h = 0; h < HALVES; h++) {
				in_half[h] += (read->halves >> h) & 1;
			}
		}
	}
	for (uint32_t h = 0; h < HALVES; h++) {
		if (in_half[h] > timings) {
			return 0;
		}
	}
	while (i < n) {
		uint32_t t;

		for (t = from; t < timings; t++) {
			bool may = (reads[i].answers < 0) || (((reads[i].after[at[reads[i].answers]] >> t) & 1) != 0);

			for (uint32_t h = 0; h < HALVES; h++) {
				may = may && !((((reads[i].halves >> h) & 1) != 0) && taken[h][t]);
			}
			if (may) {
				break;
			}
		}
		if (t < timings) {
			if (++*steps > PLAIN_STEPS) {
				return -1;
			}
			at[i] = t;
			from = 0;
		} else {
			if (i == 0) {
				return 0;
			}
			i--;
			from = at[i] + 1;
		}
		for (uint32_t h = 0; h < HALVES; h++) {
			if (((reads[i].halves >> h) & 1) != 0) {
				taken[h][at[i]] = (t < timings);
				if (t < timings) {
					tried->half[h][t] = reads[i].code;
				}
			}
		}
		if (t < timings) {
			i++;
		}
	}
	for (uint32_t k = 0; k < n; k++) {
		for (uint32_t h = 0; h < HALVES; h++) {
			if (((reads[k].halves >> h) & 1) != 0) {
				pattern->half[h][at[k]] = reads[k].code;
			}
		}
	}

	return 1;
}

static void
random_screens(vdp2_access_screen_t *screens, vdp2_access_data_t *data)
{
	for (uint32_t s = 0; s < NBGS; s++) {
		vdp2_access_screen_t * const screen = &screens[s];

		screen->nbg = (uint8_t)s;
		screen->on = (below(4) != 0);
		screen->bitmap = (s < 2) && (below(3) == 0);
		/* NBG0's codes 5 to 7 are reserved (4.5); NBG1 has 0 to 3, NBG2 and NBG3 16 or 256 colors. */
		screen->chcn = (uint8_t)((s == 0) ? below(6) : below((s == 1) ? 4 : 2));
		screen->reduction = (uint8_t)(((s < 2) && (below(3) == 0)) ? (1 + below(2)) : 0);
		screen->size = (uint8_t)below(4);
		data[s].pnd = (uint8_t)(1U << below(HALVES));
		if (below(6) == 0) {
			data[s].pnd |= (uint8_t)(1U << below(HALVES));
		}
		data[s].cpd = (uint8_t)(screen->bitmap ? vdp2_access_bitmap_halves(below(HALVES), screen->chcn,
		    screen->size) : (1U << below(HALVES)));
	}
}

static void
check_plain(void)
{
	uint32_t compared = 0;
	uint32_t found = 0;
	uint32_t rows = 0;
	uint32_t left = 0;

	for (uint32_t k = 0; k < LAYOUTS; k++) {
		vdp2_access_screen_t screens[NBGS];
		vdp2_access_data_t data[NBGS];
		const uint8_t *after[NBGS];
		uint8_t manual[VDP2_ACCESS_TIMINGS];
		uint8_t t0_free[VDP2_ACCESS_TIMINGS];
		vdp2_access_pattern_t want, want_tried, got, got_tried;
		const uint32_t timings = (below(3) != 0) ? VDP2_ACCESS_TIMINGS : VDP2_ACCESS_TIMINGS_HIRES;
		const bool one_row = (below(4) == 0);
		uint32_t steps;

		random_screens(screens, data);
		vdp2_access_after_get(timings, manual);
		vdp2_access_after_t0_free_get(timings, t0_free);
		for (uint32_t s = 0; s < NBGS; s++) {
			after[s] = (!one_row && (s < 2) && (below(2) != 0)) ? t0_free : manual;
			if (one_row) {
				data[s].pnd = 1;
				data[s].cpd = 1;
			}
		}

		const int32_t plain = plain_place(screens, data, timings, after, &want, &want_tried, &steps);

		if (plain < 0) {
			left++;
			continue;
		}
		compared++;
		if (vdp2_access_halves_place(screens, data, NBGS, timings, after, &got, &got_tried) != (plain == 1)) {
			report("PLAIN", k, "a placement found where there is none, or none where there is one");
			continue;
		}
		if (one_row) {
			uint8_t row[VDP2_ACCESS_TIMINGS];
			uint8_t row_tried[VDP2_ACCESS_TIMINGS];

			rows++;
			if ((vdp2_access_row_place(screens, NBGS, timings, NULL, row, row_tried) != (plain == 1)) ||
			    ((plain == 1) && ((memcmp(row, want.half[0], sizeof(row)) != 0) ||
			    ((steps <= VDP2_ACCESS_TRIED_STEPS) &&
			    (memcmp(row_tried, want_tried.half[0], sizeof(row)) != 0))))) {
				report("PLAIN", k, "a row not the plain search's");
			}
		}
		if (plain == 0) {
			continue;
		}
		found++;
		if (memcmp(&got, &want, sizeof(got)) != 0) {
			report("PLAIN", k, "a placement that isn't the first one");
		}
		if (memcmp(&got_tried, (steps <= VDP2_ACCESS_TRIED_STEPS) ? &want_tried : &want, sizeof(got)) != 0) {
			report("PLAIN", k, "not the codes the reads tried leave");
		}
	}
	printf("PLAIN %lu %lu %lu %lu\n", (unsigned long)compared, (unsigned long)found, (unsigned long)rows,
	    (unsigned long)left);
}

/* The registers of these screens, by the bits of ST-058-R2 4.5 and 5. */
static void
registers_set(const vdp2_access_screen_t *s, uint32_t hreso, const bool *split)
{
	vdp2_regs_word_set(TVMD, (uint16_t)hreso);
	vdp2_regs_word_set(RAMCTL, (uint16_t)((split[0] ? 0x0100 : 0) | (split[1] ? 0x0200 : 0)));
	vdp2_regs_word_set(CHCTLA, (uint16_t)((s[0].chcn << 4) | (s[0].size << 2) | (s[0].bitmap ? 2 : 0) |
	    (((s[1].chcn << 4) | (s[1].size << 2) | (s[1].bitmap ? 2 : 0)) << 8)));
	vdp2_regs_word_set(CHCTLB, (uint16_t)((s[2].chcn << 1) | (s[3].chcn << 5)));
	vdp2_regs_word_set(ZMCTL, (uint16_t)(s[0].reduction | (s[1].reduction << 8)));
}

/* Whether the VDP2 wouldn't show the screens as they are set: a reserved color count, one a reduction doesn't allow
 * (p. 129: 1/2 at 16 and 256 colors, 1/4 at 16), or a screen another's reduction hides (Table 5.2, p. 130). */
static bool
not_shown(const vdp2_access_screen_t *s)
{
	for (uint32_t nbg = 0; nbg < 2; nbg++) {
		if (!s[nbg].on) {
			continue;
		}
		if ((s[nbg].chcn >= VDP2_ACCESS_CHCN_COUNT) || ((s[nbg].reduction + s[nbg].chcn > 2) &&
		    (s[nbg].reduction != 0))) {
			return true;
		}
		if ((s[nbg].reduction != 0) && (s[nbg].reduction + s[nbg].chcn == 2) && s[nbg + 2].on) {
			return true;
		}
	}

	return false;
}

/* The timings of these codes in a half, a bit for each. */
static uint32_t
timings_of(const uint8_t codes[HALVES][VDP2_ACCESS_TIMINGS], uint32_t half, uint8_t code)
{
	uint32_t timings = 0;

	for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
		timings |= (codes[half][t] == code) ? (1UL << t) : 0;
	}

	return timings;
}

static uint32_t
bits_of(uint32_t mask)
{
	uint32_t n = 0;

	for (; mask != 0; mask &= mask - 1) {
		n++;
	}

	return n;
}

/* Whether names' pattern name reads can have block character reads each, all of characters', where Table 3.4 allows
 * them: a pattern name read at a time, every choice of its block. */
static bool
answered(uint32_t names, uint32_t characters, uint32_t block, bool hires)
{
	if (names == 0) {
		return characters == 0;
	}

	const uint32_t name = names & (0 - names);
	uint32_t at = 0;

	while ((name >> at) != 1) {
		at++;
	}
	const uint32_t may = characters & vdp2_access_cpd_timings(at, hires);

	for (uint32_t set = may; set != 0; set = (set - 1) & may) {
		if ((bits_of(set) == block) && answered(names & ~name, characters & ~set, block, hires)) {
			return true;
		}
	}

	return false;
}

static void
check_limits(void)
{
	static const uint32_t cyc[CYC_WORDS] = { CYCA0L, CYCA0U, CYCA1L, CYCA1U, CYCB0L, CYCB0U, CYCB1L, CYCB1U };
	uint32_t placed = 0;
	uint32_t refused = 0;
	uint32_t rivals = 0;
	uint32_t none = 0;

	for (uint32_t k = 0; k < LAYOUTS_CALLS; k++) {
		vdp2_access_screen_t screens[NBGS];
		vdp2_access_data_t data[NBGS];
		uint8_t codes[HALVES][VDP2_ACCESS_TIMINGS];
		const uint32_t hreso = (below(4) == 0) ? 2 : 0;	/* 640 dots, four timings, or 320, eight (Figure 3.3) */
		const bool split[VDP2_ACCESS_VRAM_COUNT] = { below(3) != 0, below(3) != 0 };
		uint32_t on = 0;
		uint32_t name_halves = 0;

		random_screens(screens, data);
		registers_set(screens, hreso, split);
		for (uint32_t s = 0; s < NBGS; s++) {
			on |= screens[s].on ? (1U << s) : 0;
			/* Where a register reads the data: a VRAM that isn't split has one, its first half's (p. 33). */
			for (uint32_t v = 0; v < VDP2_ACCESS_VRAM_COUNT; v++) {
				const uint8_t both = (uint8_t)(3U << (v * 2));
				const uint8_t first = (uint8_t)(1U << (v * 2));

				if (!split[v]) {
					data[s].pnd |= ((data[s].pnd & both) != 0) ? first : 0;
					data[s].cpd |= ((data[s].cpd & both) != 0) ? first : 0;
				}
			}
			name_halves |= (screens[s].on && !screens[s].bitmap) ? data[s].pnd : 0;
		}
		if (!split[0]) {
			name_halves &= ~2U;
		}
		if (!split[1]) {
			name_halves &= ~8U;
		}
		for (uint32_t w = 0; w < CYC_WORDS; w++) {
			vdp2_regs_word_set(cyc[w], CANARY);
		}

		const bool ok = vdp2_access_place_data(on, data);
		const bool rival = ((name_halves & 5) == 5) || ((name_halves & 10) == 10);

		if (!ok) {
			for (uint32_t w = 0; w < CYC_WORDS; w++) {
				if (vdp2_regs_word_get(cyc[w]) != CANARY) {
					report("LIMITS", k, "a register written without a pattern");
				}
			}
			refused += not_shown(screens) ? 1 : 0;
			rivals += (!not_shown(screens) && rival) ? 1 : 0;
			none += (!not_shown(screens) && !rival) ? 1 : 0;
			continue;
		}
		placed++;
		if (not_shown(screens)) {
			report("LIMITS", k, "a pattern for screens the VDP2 wouldn't show");
			continue;
		}
		if (rival) {
			report("LIMITS", k, "pattern names in two banks a cycle can't read together");
		}
		for (uint32_t w = 0; w < CYC_WORDS; w++) {
			for (uint32_t t = 0; t < 4; t++) {
				codes[w / 2][((w % 2) * 4) + t] = (vdp2_regs_word_get(cyc[w]) >> (12 - (4 * t))) & 0xF;
			}
		}
		for (uint32_t h = 0; h < HALVES; h++) {
			for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
				const uint8_t code = codes[h][t];
				const bool timing = (t < ((hreso != 0) ? VDP2_ACCESS_TIMINGS_HIRES : VDP2_ACCESS_TIMINGS));

				if ((code < 8) ? (!timing || !screens[code & 3].on) : ((code != 0xE) && (code != 0xF))) {
					report("LIMITS", k, "a code that is no read of a screen that is on, or past the timings");
				}
				if (split[h / 2] && (code == 0xE) && (codes[h ^ 1][t] < 8)) {
					report("LIMITS", k, "a CPU timing where the other half of a split VRAM reads");
				}
			}
		}
		for (uint32_t s = 0; s < NBGS; s++) {
			if (!screens[s].on) {
				continue;
			}
			const uint32_t want_names = names_of(&screens[s]);
			const uint32_t want_characters = characters_of(&screens[s]);
			uint32_t names = 0;
			uint32_t characters = 0;

			for (uint32_t h = 0; h < HALVES; h++) {
				const bool register_read = ((h % 2) == 0) || split[h / 2];
				const bool has_names = !screens[s].bitmap && register_read && (((data[s].pnd >> h) & 1) != 0);
				const bool has_characters = register_read && (((data[s].cpd >> h) & 1) != 0);
				const uint32_t n = timings_of(codes, h, (uint8_t)s);
				const uint32_t c = timings_of(codes, h, (uint8_t)(s + 4));

				if ((bits_of(n) != (has_names ? want_names : 0)) ||
				    (bits_of(c) != (has_characters ? want_characters : 0))) {
					report("LIMITS", k, "not the reads a screen needs in a bank");
				}
				names |= n;
				characters |= c;
			}
			if (!screens[s].bitmap && ((bits_of(names) != want_names) || (bits_of(characters) != want_characters) ||
			    !answered(names, characters, want_characters / want_names, hreso != 0))) {
				report("LIMITS", k, "character reads where Table 3.4 has none after their pattern name reads");
			}
		}
	}
	printf("LIMITS %lu %lu %lu %lu\n", (unsigned long)placed, (unsigned long)refused, (unsigned long)rivals,
	    (unsigned long)none);
}

static void
check_sizes(void)
{
	/* Table 4.11 (p. 95), KB: 16, 256, 2048, 32768 and 16 million colors by 512x256, 512x512, 1024x256, 1024x512. */
	static const uint16_t kb[VDP2_ACCESS_CHCN_COUNT][4] = {
		{ 64, 128, 128, 256 }, { 128, 256, 256, 512 }, { 256, 512, 512, 1024 }, { 256, 512, 512, 1024 },
		{ 512, 1024, 1024, 2048 }
	};
	uint32_t compared = 0;

	for (uint32_t c = 0; c < VDP2_ACCESS_CHCN_COUNT; c++) {
		for (uint32_t size = 0; size < 4; size++) {
			for (uint32_t first = 0; first < HALVES; first++) {
				uint32_t want = 0;

				for (uint32_t h = first; (h < HALVES) && ((h - first) * BANK_KB < kb[c][size]); h++) {
					want |= 1U << h;
				}
				compared++;
				if (vdp2_access_bitmap_halves(first, c, size) != want) {
					report("SIZES", (c * 100) + (size * 10) + first, "not the banks Table 4.11's size fills");
				}
			}
		}
	}
	printf("SIZES %lu\n", (unsigned long)compared);
}

int
main(void)
{
	check_plain();
	check_limits();
	check_sizes();
	printf("BADS %lu\n", (unsigned long)bad);

	return (bad == 0) ? 0 : 1;
}
